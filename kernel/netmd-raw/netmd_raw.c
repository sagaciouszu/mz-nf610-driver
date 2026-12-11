// SPDX-License-Identifier: GPL-2.0
#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/usb.h>
#include <linux/miscdevice.h>
#include <linux/mutex.h>
#include <linux/kref.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/uaccess.h>

#include "netmd_uapi.h"

#define NETMD_RAW_BUF_MAX		4096
#define NETMD_RAW_TIMEOUT_DEFAULT	5000
#define NETMD_RAW_IOCTL_TIMEOUT_DEFAULT	1000
#define NETMD_RAW_IOCTL_TIMEOUT_MAX	60000

struct netmd_raw_dev {
	struct kref kref;
	struct usb_device *udev;
	struct usb_interface *intf;
	struct miscdevice misc;
	struct mutex io_mutex;
	bool disconnected;
	u16 vendor_id;
	u16 product_id;
	u16 bcd_device;
	char product[32];
};

static DEFINE_MUTEX(state_mutex);
static struct netmd_raw_dev *g_dev;

static void netmd_raw_destroy(struct kref *kref)
{
	struct netmd_raw_dev *dev = container_of(kref, struct netmd_raw_dev, kref);

	usb_put_dev(dev->udev);
	mutex_destroy(&dev->io_mutex);
	kfree(dev);
}

static int netmd_raw_open(struct inode *inode, struct file *file)
{
	struct netmd_raw_dev *dev;

	mutex_lock(&state_mutex);
	dev = g_dev;
	if (!dev) {
		mutex_unlock(&state_mutex);
		return -ENODEV;
	}
	kref_get(&dev->kref);
	mutex_unlock(&state_mutex);

	mutex_lock(&dev->io_mutex);
	if (dev->disconnected) {
		mutex_unlock(&dev->io_mutex);
		kref_put(&dev->kref, netmd_raw_destroy);
		return -ENODEV;
	}
	mutex_unlock(&dev->io_mutex);

	file->private_data = dev;
	return 0;
}

static int netmd_raw_release(struct inode *inode, struct file *file)
{
	struct netmd_raw_dev *dev = file->private_data;

	if (dev)
		kref_put(&dev->kref, netmd_raw_destroy);
	return 0;
}

static ssize_t netmd_raw_read(struct file *file, char __user *buf,
			      size_t count, loff_t *ppos)
{
	struct netmd_raw_dev *dev = file->private_data;
	unsigned int pipe;
	int actual;
	void *kbuf;
	int ret;

	if (!dev)
		return -ENODEV;
	if (!count)
		return 0;
	if (count > NETMD_RAW_BUF_MAX)
		count = NETMD_RAW_BUF_MAX;

	kbuf = kmalloc(count, GFP_KERNEL);
	if (!kbuf)
		return -ENOMEM;

	mutex_lock(&dev->io_mutex);
	if (dev->disconnected) {
		mutex_unlock(&dev->io_mutex);
		kfree(kbuf);
		return -ENODEV;
	}
	pipe = usb_rcvbulkpipe(dev->udev, NETMD_BULK_IN & 0x0f);
	ret = usb_bulk_msg(dev->udev, pipe, kbuf, count, &actual,
			   NETMD_RAW_TIMEOUT_DEFAULT);
	mutex_unlock(&dev->io_mutex);

	if (ret)
		goto out;
	if (actual && copy_to_user(buf, kbuf, actual)) {
		ret = -EFAULT;
		goto out;
	}
	ret = actual;
out:
	kfree(kbuf);
	return ret;
}

static ssize_t netmd_raw_write(struct file *file, const char __user *buf,
			       size_t count, loff_t *ppos)
{
	struct netmd_raw_dev *dev = file->private_data;
	unsigned int pipe;
	int actual;
	void *kbuf;
	int ret;

	if (!dev)
		return -ENODEV;
	if (!count)
		return 0;
	if (count > NETMD_RAW_BUF_MAX)
		count = NETMD_RAW_BUF_MAX;

	kbuf = memdup_user(buf, count);
	if (IS_ERR(kbuf))
		return PTR_ERR(kbuf);

	mutex_lock(&dev->io_mutex);
	if (dev->disconnected) {
		mutex_unlock(&dev->io_mutex);
		kfree(kbuf);
		return -ENODEV;
	}
	pipe = usb_sndbulkpipe(dev->udev, NETMD_BULK_OUT & 0x0f);
	ret = usb_bulk_msg(dev->udev, pipe, kbuf, count, &actual,
			   NETMD_RAW_TIMEOUT_DEFAULT);
	mutex_unlock(&dev->io_mutex);
	kfree(kbuf);

	if (ret)
		return ret;
	return actual;
}

static long netmd_raw_ioctl_get_devinfo(struct netmd_raw_dev *dev,
					void __user *argp)
{
	struct netmd_devinfo info = {};

	mutex_lock(&dev->io_mutex);
	if (dev->disconnected) {
		mutex_unlock(&dev->io_mutex);
		return -ENODEV;
	}
	info.vendor_id = dev->vendor_id;
	info.product_id = dev->product_id;
	info.bcd_device = dev->bcd_device;
	strscpy(info.product, dev->product, sizeof(info.product));
	mutex_unlock(&dev->io_mutex);

	if (copy_to_user(argp, &info, sizeof(info)))
		return -EFAULT;
	return 0;
}

static long netmd_raw_ioctl_ctrl(struct netmd_raw_dev *dev, void __user *argp)
{
	struct netmd_ctrl_xfer *x;
	unsigned int pipe;
	u8 bmRequestType;
	int ret;

	x = memdup_user(argp, sizeof(*x));
	if (IS_ERR(x))
		return PTR_ERR(x);

	if (x->length > sizeof(x->data)) {
		ret = -EINVAL;
		goto out_free;
	}
	if (x->timeout_ms == 0)
		x->timeout_ms = NETMD_RAW_IOCTL_TIMEOUT_DEFAULT;
	if (x->timeout_ms > NETMD_RAW_IOCTL_TIMEOUT_MAX)
		x->timeout_ms = NETMD_RAW_IOCTL_TIMEOUT_MAX;

	if (x->direction == NETMD_CTRL_IN) {
		bmRequestType = USB_DIR_IN | USB_TYPE_VENDOR | USB_RECIP_INTERFACE;
		pipe = usb_rcvctrlpipe(dev->udev, 0);
	} else if (x->direction == NETMD_CTRL_OUT) {
		bmRequestType = USB_TYPE_VENDOR | USB_RECIP_INTERFACE;
		pipe = usb_sndctrlpipe(dev->udev, 0);
	} else {
		ret = -EINVAL;
		goto out_free;
	}

	mutex_lock(&dev->io_mutex);
	if (dev->disconnected) {
		mutex_unlock(&dev->io_mutex);
		ret = -ENODEV;
		goto out_free;
	}
	/* wValue and wIndex are 0, matching the libnetmd reference transport */
	ret = usb_control_msg(dev->udev, pipe, x->bRequest, bmRequestType,
			      0, 0, x->data, x->length, x->timeout_ms);
	mutex_unlock(&dev->io_mutex);

	if (ret < 0)
		goto out_free;
	x->length = ret;
	if (copy_to_user(argp, x, sizeof(*x)))
		ret = -EFAULT;
	else
		ret = 0;
out_free:
	kfree(x);
	return ret;
}

static long netmd_raw_ioctl_bulk(struct netmd_raw_dev *dev, void __user *argp)
{
	struct netmd_bulk_xfer *x;
	unsigned int pipe;
	int actual;
	int ret;

	x = memdup_user(argp, sizeof(*x));
	if (IS_ERR(x))
		return PTR_ERR(x);

	if (x->length > sizeof(x->data) ||
	    (x->endpoint != NETMD_BULK_IN && x->endpoint != NETMD_BULK_OUT)) {
		ret = -EINVAL;
		goto out_free;
	}
	if (x->timeout_ms == 0)
		x->timeout_ms = NETMD_RAW_IOCTL_TIMEOUT_DEFAULT;
	if (x->timeout_ms > NETMD_RAW_IOCTL_TIMEOUT_MAX)
		x->timeout_ms = NETMD_RAW_IOCTL_TIMEOUT_MAX;

	if (x->endpoint == NETMD_BULK_IN)
		pipe = usb_rcvbulkpipe(dev->udev, NETMD_BULK_IN & 0x0f);
	else
		pipe = usb_sndbulkpipe(dev->udev, NETMD_BULK_OUT & 0x0f);

	mutex_lock(&dev->io_mutex);
	if (dev->disconnected) {
		mutex_unlock(&dev->io_mutex);
		ret = -ENODEV;
		goto out_free;
	}
	ret = usb_bulk_msg(dev->udev, pipe, x->data, x->length, &actual,
			   x->timeout_ms);
	mutex_unlock(&dev->io_mutex);

	if (ret < 0)
		goto out_free;
	x->length = actual;
	if (copy_to_user(argp, x, sizeof(*x)))
		ret = -EFAULT;
	else
		ret = 0;
out_free:
	kfree(x);
	return ret;
}

static long netmd_raw_ioctl(struct file *file, unsigned int cmd,
			    unsigned long arg)
{
	struct netmd_raw_dev *dev = file->private_data;
	void __user *argp = (void __user *)arg;

	if (!dev)
		return -ENODEV;

	switch (cmd) {
	case NETMD_IOCTL_GET_DEVINFO:
		return netmd_raw_ioctl_get_devinfo(dev, argp);
	case NETMD_IOCTL_CONTROL_TRANSFER:
		return netmd_raw_ioctl_ctrl(dev, argp);
	case NETMD_IOCTL_BULK_TRANSFER:
		return netmd_raw_ioctl_bulk(dev, argp);
	default:
		return -ENOTTY;
	}
}

static ssize_t vendor_id_show(struct device *d, struct device_attribute *attr,
			      char *buf)
{
	struct netmd_raw_dev *dev = dev_get_drvdata(d);

	if (!dev)
		return -ENODEV;
	return sysfs_emit(buf, "0x%04x\n", dev->vendor_id);
}

static ssize_t product_id_show(struct device *d, struct device_attribute *attr,
			       char *buf)
{
	struct netmd_raw_dev *dev = dev_get_drvdata(d);

	if (!dev)
		return -ENODEV;
	return sysfs_emit(buf, "0x%04x\n", dev->product_id);
}

static ssize_t status_show(struct device *d, struct device_attribute *attr,
			   char *buf)
{
	return sysfs_emit(buf, "connected\n");
}
static DEVICE_ATTR_RO(vendor_id);
static DEVICE_ATTR_RO(product_id);
static DEVICE_ATTR_RO(status);

static struct attribute *netmd_raw_attrs[] = {
	&dev_attr_vendor_id.attr,
	&dev_attr_product_id.attr,
	&dev_attr_status.attr,
	NULL,
};
ATTRIBUTE_GROUPS(netmd_raw);

static const struct file_operations netmd_raw_fops = {
	.owner = THIS_MODULE,
	.read = netmd_raw_read,
	.write = netmd_raw_write,
	.unlocked_ioctl = netmd_raw_ioctl,
	.open = netmd_raw_open,
	.release = netmd_raw_release,
};

static int netmd_raw_probe(struct usb_interface *intf,
			   const struct usb_device_id *id)
{
	struct usb_device *udev = interface_to_usbdev(intf);
	struct netmd_raw_dev *dev;
	int ret;

	dev = kzalloc(sizeof(*dev), GFP_KERNEL);
	if (!dev)
		return -ENOMEM;

	kref_init(&dev->kref);
	mutex_init(&dev->io_mutex);
	dev->udev = usb_get_dev(udev);
	dev->intf = intf;
	dev->vendor_id = le16_to_cpu(udev->descriptor.idVendor);
	dev->product_id = le16_to_cpu(udev->descriptor.idProduct);
	dev->bcd_device = le16_to_cpu(udev->descriptor.bcdDevice);
	ret = usb_string(udev, udev->descriptor.iProduct, dev->product,
			 sizeof(dev->product));
	if (ret <= 0)
		strscpy(dev->product, "unknown", sizeof(dev->product));

	dev->misc.minor = MISC_DYNAMIC_MINOR;
	dev->misc.name = "netmd-raw";
	dev->misc.fops = &netmd_raw_fops;
	dev->misc.groups = netmd_raw_groups;

	mutex_lock(&state_mutex);
	if (g_dev) {
		mutex_unlock(&state_mutex);
		ret = -EBUSY;
		goto err_free;
	}
	g_dev = dev;
	mutex_unlock(&state_mutex);

	ret = misc_register(&dev->misc);
	if (ret) {
		pr_err("misc_register failed: %d\n", ret);
		goto err_free;
	}
	dev_set_drvdata(dev->misc.this_device, dev);

	usb_set_intfdata(intf, dev);
	dev_info(&intf->dev, "NetMD recorder attached as /dev/netmd-raw (%04x:%04x %s)\n",
		 dev->vendor_id, dev->product_id, dev->product);
	return 0;

err_free:
	mutex_lock(&state_mutex);
	if (g_dev == dev)
		g_dev = NULL;
	mutex_unlock(&state_mutex);
	usb_put_dev(dev->udev);
	mutex_destroy(&dev->io_mutex);
	kfree(dev);
	return ret;
}

static void netmd_raw_disconnect(struct usb_interface *intf)
{
	struct netmd_raw_dev *dev = usb_get_intfdata(intf);

	usb_set_intfdata(intf, NULL);

	mutex_lock(&state_mutex);
	if (g_dev == dev)
		g_dev = NULL;
	mutex_unlock(&state_mutex);

	mutex_lock(&dev->io_mutex);
	dev->disconnected = true;
	mutex_unlock(&dev->io_mutex);

	misc_deregister(&dev->misc);
	kref_put(&dev->kref, netmd_raw_destroy);
}

static const struct usb_device_id netmd_raw_id_table[] = {
	{ USB_DEVICE(0x054c, 0x00c9) },
	{ }
};
MODULE_DEVICE_TABLE(usb, netmd_raw_id_table);

static struct usb_driver netmd_raw_driver = {
	.name = "netmd-raw",
	.probe = netmd_raw_probe,
	.disconnect = netmd_raw_disconnect,
	.id_table = netmd_raw_id_table,
};

module_usb_driver(netmd_raw_driver);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Sony NetMD raw USB access (MZ-NF610)");
MODULE_AUTHOR("Storey Redshaw");
