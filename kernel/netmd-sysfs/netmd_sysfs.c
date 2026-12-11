// SPDX-License-Identifier: GPL-2.0
#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/usb.h>
#include <linux/miscdevice.h>
#include <linux/mutex.h>
#include <linux/kref.h>
#include <linux/idr.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/version.h>

#define NETMD_POLL_TRIES	30
#define NETMD_POLL_TIMEOUT	1000
#define NETMD_CTRL_TIMEOUT	1000
#define NETMD_RSP_MAX		256
#define NETMD_INST_MAX		32

/* NetMD frames, from the reference transport in linux-minidisc libnetmd */
static const u8 netmd_frame_play[] = {
	0x00, 0x18, 0xc3, 0xff, 0x75, 0x00, 0x00, 0x00 };
static const u8 netmd_frame_pause[] = {
	0x00, 0x18, 0xc3, 0xff, 0x7d, 0x00, 0x00, 0x00 };
static const u8 netmd_frame_stop[] = {
	0x00, 0x18, 0xc5, 0xff, 0x00, 0x00, 0x00, 0x00 };
static const u8 netmd_frame_next[] = {
	0x00, 0x18, 0x50, 0xff, 0x10, 0x00, 0x00, 0x00, 0x00, 0x80, 0x01 };
static const u8 netmd_frame_prev[] = {
	0x00, 0x18, 0x50, 0xff, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02 };
static const u8 netmd_frame_restart[] = {
	0x00, 0x18, 0x50, 0xff, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01 };
static const u8 netmd_frame_status[] = {
	0x00, 0x18, 0x09, 0x80, 0x01, 0x04, 0x30, 0x88, 0x02, 0x00,
	0x30, 0x88, 0x05, 0x00, 0x30, 0x00, 0x03, 0x00, 0x30, 0x00,
	0x02, 0x00, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00 };
static const u8 netmd_frame_ff[] = {
	0x00, 0x18, 0xc3, 0xff, 0x39, 0x00, 0x00, 0x00 };
static const u8 netmd_frame_rew[] = {
	0x00, 0x18, 0xc3, 0xff, 0x49, 0x00, 0x00, 0x00 };
static const u8 netmd_frame_cache_toc[] = {
	0x00, 0x18, 0x08, 0x10, 0x18, 0x02, 0x03, 0x00 };
static const u8 netmd_frame_sync_toc[] = {
	0x00, 0x18, 0x08, 0x10, 0x18, 0x02, 0x00, 0x00 };
static const u8 netmd_frame_capacity_query[] = {
	0x00, 0x18, 0x06, 0x02, 0x10, 0x10, 0x00, 0x30, 0x80, 0x03,
	0x00, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00 };
static const u8 netmd_frame_disc_title[] = {
	0x00, 0x18, 0x06, 0x02, 0x20, 0x18, 0x01, 0x00, 0x00, 0x30,
	0x00, 0x0a, 0x00, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00 };

struct netmd_sysfs_dev {
	struct kref kref;
	struct usb_device *udev;
	struct usb_interface *intf;
	struct mutex lock;
	struct miscdevice misc;
	struct device *cldev;
	char name[16];
	int id;
	struct list_head node;
	bool disconnected;
	char last_control[64];
};

static DEFINE_MUTEX(netmd_state_mutex);
static LIST_HEAD(netmd_dev_list);

static void netmd_sysfs_destroy(struct kref *kref);
static int netmd_sysfs_open(struct inode *inode, struct file *file);

static struct ida netmd_ida;
static struct class *netmd_class;

/* Poll the device status endpoint. Returns the announced reply length,
 * 0 when the device has nothing to say yet, negative on USB error. */
static int netmd_poll(struct usb_device *udev, u8 *pollbuf, int tries)
{
	int ret, i;

	for (i = 0; i < tries; i++) {
		ret = usb_control_msg(udev, usb_rcvctrlpipe(udev, 0), 0x01,
				      USB_DIR_IN | USB_TYPE_VENDOR | USB_RECIP_INTERFACE,
				      0, 0, pollbuf, 4, NETMD_POLL_TIMEOUT);
		if (ret < 0)
			return ret;
		if (ret != 4)
			return -EIO;
		if (pollbuf[0] != 0)
			return pollbuf[2];
		/* pace retries 1s apart like the reference transport: the
		 * device answers "not ready" immediately */
		if (i + 1 < tries)
			msleep(1000);
	}
	return 0;
}

static int netmd_send(struct usb_device *udev, const u8 *cmd, size_t len)
{
	u8 *pollbuf;
	int ret;

	pollbuf = kmalloc(4, GFP_KERNEL);
	if (!pollbuf)
		return -ENOMEM;
	ret = netmd_poll(udev, pollbuf, 1);
	kfree(pollbuf);
	if (ret != 0)
		return (ret < 0) ? ret : -EBUSY;

	ret = usb_control_msg(udev, usb_sndctrlpipe(udev, 0), 0x80,
			      USB_TYPE_VENDOR | USB_RECIP_INTERFACE,
			      0, 0, (void *)cmd, len, NETMD_CTRL_TIMEOUT);
	return ret < 0 ? ret : 0;
}

static int netmd_recv_msg(struct usb_device *udev, u8 *rsp, size_t rsp_max)
{
	u8 *pollbuf;
	int len, ret;

	pollbuf = kmalloc(4, GFP_KERNEL);
	if (!pollbuf)
		return -ENOMEM;

	len = netmd_poll(udev, pollbuf, NETMD_POLL_TRIES);
	if (len <= 0) {
		kfree(pollbuf);
		return (len < 0) ? len : -ETIMEDOUT;
	}
	if (len > rsp_max)
		len = rsp_max;

	ret = usb_control_msg(udev, usb_rcvctrlpipe(udev, 0), pollbuf[1],
			      USB_DIR_IN | USB_TYPE_VENDOR | USB_RECIP_INTERFACE,
			      0, 0, rsp, len, NETMD_CTRL_TIMEOUT);
	kfree(pollbuf);
	if (ret < 0)
		return ret;
	return ret;
}

/* Send one frame and collect the reply. Returns the reply length,
 * negative on error. The first reply frame is the response, as in the
 * reference transport (MZ-NF610 replies start with 0x09, not 0x0c). */
static int netmd_exch(struct netmd_sysfs_dev *dev, const u8 *cmd, size_t cmd_len,
		      u8 *rsp, size_t rsp_max)
{
	u8 *kcmd, *krsp;
	int ret;

	if (cmd_len > NETMD_RSP_MAX)
		return -EINVAL;
	kcmd = kmalloc(cmd_len, GFP_KERNEL);
	krsp = kmalloc(NETMD_RSP_MAX, GFP_KERNEL);
	if (!kcmd || !krsp) {
		kfree(kcmd);
		kfree(krsp);
		return -ENOMEM;
	}
	memcpy(kcmd, cmd, cmd_len);

	mutex_lock(&dev->lock);
	if (dev->disconnected) {
		mutex_unlock(&dev->lock);
		ret = -ENODEV;
		goto done;
	}
	ret = netmd_send(dev->udev, kcmd, cmd_len);
	if (ret)
		goto out;
	ret = netmd_recv_msg(dev->udev, krsp, NETMD_RSP_MAX);
	if (ret > 0) {
		if (ret > rsp_max)
			ret = rsp_max;
		memcpy(rsp, krsp, ret);
	}
out:
	mutex_unlock(&dev->lock);
done:
	kfree(kcmd);
	kfree(krsp);
	return ret;
}

static int netmd_build_goto(unsigned int track, u8 *out)
{
	static const u8 base[] = { 0x00, 0x18, 0x50, 0xff, 0x01, 0x00,
				   0x00, 0x00, 0x00, 0x00 };

	memcpy(out, base, sizeof(base));
	out[10] = (u8)track;
	return sizeof(base) + 1;
}

static int netmd_build_delete_track(unsigned int track, u8 *out)
{
	static const u8 base[] = { 0x00, 0x18, 0x40, 0xff, 0x01, 0x00,
				   0x20, 0x10, 0x01, 0x00, 0x00 };

	memcpy(out, base, sizeof(base));
	out[9] = (track >> 8) & 0xff;
	out[10] = track & 0xff;
	return sizeof(base);
}

static int netmd_build_playmode(unsigned int mode, u8 *out)
{
	static const u8 base[] = { 0x00, 0x18, 0xd1, 0xff, 0x01, 0x00,
				   0x00, 0x00, 0x88, 0x08, 0x00, 0x00, 0x00 };

	memcpy(out, base, sizeof(base));
	out[10] = (mode >> 8) & 0xff;
	out[11] = mode & 0xff;
	return sizeof(base);
}

static int netmd_build_move_track(unsigned int start, unsigned int finish, u8 *out)
{
	static const u8 base[] = { 0x00, 0x18, 0x43, 0xff, 0x00, 0x00,
				   0x20, 0x10, 0x01, 0x00, 0x00, 0x20,
				   0x10, 0x01, 0x00, 0x00 };

	memcpy(out, base, sizeof(base));
	out[9] = (start >> 8) & 0xff;
	out[10] = start & 0xff;
	out[14] = (finish >> 8) & 0xff;
	out[15] = finish & 0xff;
	return sizeof(base);
}

static int netmd_build_track_time_query(unsigned int track, u8 *out)
{
	static const u8 base[] = { 0x00, 0x18, 0x06, 0x02, 0x20, 0x10,
				   0x01, 0x00, 0x00, 0x30, 0x00, 0x01,
				   0x00, 0xff, 0x00, 0x00, 0x00, 0x00,
				   0x00 };

	memcpy(out, base, sizeof(base));
	out[7] = (track >> 8) & 0xff;
	out[8] = track & 0xff;
	return sizeof(base);
}

static int netmd_build_set_title(int is_disc, unsigned int track,
				   const char *title, size_t title_len,
				   unsigned int old_size, u8 *out)
{
	static const u8 base_disc[] = {
		0x00, 0x18, 0x07, 0x02, 0x20, 0x18, 0x01, 0x00, 0x00, 0x30,
		0x00, 0x0a, 0x00, 0x50, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
	static const u8 base_track[] = {
		0x00, 0x18, 0x07, 0x02, 0x20, 0x18, 0x02, 0x00, 0x00, 0x30,
		0x00, 0x0a, 0x00, 0x50, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };

	memcpy(out, is_disc ? base_disc : base_track, 21);
	if (!is_disc) {
		out[7] = (track >> 8) & 0xff;
		out[8] = track & 0xff;
	}
	out[16] = (u8)title_len;
	out[20] = (u8)old_size;
	memcpy(out + 21, title, title_len);
	return 21 + title_len;
}

static int netmd_build_track_title_query_k(unsigned int track, u8 *out)
{
	static const u8 base[] = { 0x00, 0x18, 0x06, 0x02, 0x20, 0x18, 0x02,
				   0x00, 0x00, 0x30, 0x00, 0x0a, 0x00,
				   0xff, 0x00, 0x00, 0x00, 0x00, 0x00 };

	memcpy(out, base, sizeof(base));
	out[7] = (track >> 8) & 0xff;
	out[8] = track & 0xff;
	return sizeof(base);
}

static u8 netmd_to_bcd_single(unsigned int value)
{
	return (u8)(((value / 10) % 10) * 16 + (value % 10));
}

static int netmd_build_set_time_k(unsigned int track, unsigned int hour,
				  unsigned int minute, unsigned int second,
				  u8 *out)
{
	static const u8 base[] = { 0x00, 0x18, 0x50, 0xff, 0x00, 0x00,
				   0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
				   0x00, 0x00, 0x00 };

	memcpy(out, base, sizeof(base));
	/* mirrors the reference proper_to_bcd(..., 2) byte order */
	out[10] = netmd_to_bcd_single(track & 0xff);
	if (track / 100)
		out[9] = netmd_to_bcd_single((track / 100) & 0xff);
	out[11] = netmd_to_bcd_single(hour);
	out[12] = netmd_to_bcd_single(minute);
	out[13] = netmd_to_bcd_single(second);
	out[14] = 0;
	return sizeof(base);
}

static u8 netmd_bcd(u8 v)
{
	return (u8)((v >> 4) * 10 + (v & 0x0f));
}

static const char *netmd_status_name(u16 w)
{
	switch (w) {
	case 0xc375: return "playing";
	case 0xc37d: return "paused";
	case 0xc5ff: return "stopped";
	case 0xc275: return "recording";
	case 0xc27d: return "recording-paused";
	case 0xc33f: return "fast-forwarding";
	case 0xc34f: return "rewinding";
	default: return "unknown";
	}
}

/* Track count comes from the disc header token: "0-23;" means 23 tracks,
 * "0;" means none; fall back to counting "//" separated track names. */
static int netmd_parse_track_count(const char *title)
{
	const char *semi = strchr(title, ';');
	unsigned int n;
	int span;

	if (!semi)
		return -EINVAL;
	if (title[0] == '0' && title[1] == '-' &&
	    kstrtouint(title + 2, 10, &n) == 0) {
		span = (int)strspn(title + 2, "0123456789");
		if (span > 0 && title + 2 + span == semi)
			return (int)n;
	}
	if (title[0] == '0') {
		int count = -1;
		const char *p = title;

		while ((p = strstr(p, "//")) != NULL) {
			count++;
			p += 2;
		}
		return count;
	}
	return -EINVAL;
}

static ssize_t control_show(struct device *d, struct device_attribute *attr,
			    char *buf)
{
	struct netmd_sysfs_dev *dev = dev_get_drvdata(d);
	int ret;

	mutex_lock(&dev->lock);
	ret = sysfs_emit(buf, "%s", dev->last_control);
	mutex_unlock(&dev->lock);
	return ret;
}

static ssize_t control_store(struct device *d, struct device_attribute *attr,
			     const char *buf, size_t count)
{
	struct netmd_sysfs_dev *dev = dev_get_drvdata(d);
	const u8 *frame = NULL;
	u8 framebuf[16];
	size_t frame_len = 0;
	char token[32];
	char note[48];
	size_t n = min(count, sizeof(token) - 1);
	u8 rsp[NETMD_RSP_MAX];
	unsigned int track;
	int ret;

	memcpy(token, buf, n);
	token[n] = '\0';
	strim(token);

	if (sysfs_streq(token, "play")) {
		frame = netmd_frame_play;
		frame_len = sizeof(netmd_frame_play);
	} else if (sysfs_streq(token, "pause")) {
		frame = netmd_frame_pause;
		frame_len = sizeof(netmd_frame_pause);
	} else if (sysfs_streq(token, "stop")) {
		frame = netmd_frame_stop;
		frame_len = sizeof(netmd_frame_stop);
	} else if (sysfs_streq(token, "next")) {
		frame = netmd_frame_next;
		frame_len = sizeof(netmd_frame_next);
	} else if (sysfs_streq(token, "prev")) {
		frame = netmd_frame_prev;
		frame_len = sizeof(netmd_frame_prev);
	} else if (sysfs_streq(token, "ff")) {
		frame = netmd_frame_ff;
		frame_len = sizeof(netmd_frame_ff);
	} else if (sysfs_streq(token, "rew")) {
		frame = netmd_frame_rew;
		frame_len = sizeof(netmd_frame_rew);
	} else if (sysfs_streq(token, "cache-toc")) {
		frame = netmd_frame_cache_toc;
		frame_len = sizeof(netmd_frame_cache_toc);
	} else if (sysfs_streq(token, "sync-toc")) {
		frame = netmd_frame_sync_toc;
		frame_len = sizeof(netmd_frame_sync_toc);
	} else if (sysfs_streq(token, "restart")) {
		frame = netmd_frame_restart;
		frame_len = sizeof(netmd_frame_restart);
	} else if (kstrtouint(token, 10, &track) == 0 && track <= 255) {
		frame_len = netmd_build_goto(track, framebuf);
		frame = framebuf;
	} else {
		return -EINVAL;
	}

	ret = netmd_exch(dev, frame, frame_len, rsp, sizeof(rsp));
	if (ret < 0)
		scnprintf(note, sizeof(note), "error %s\n", token);
	else
		scnprintf(note, sizeof(note), "ok %s\n", token);

	mutex_lock(&dev->lock);
	strscpy(dev->last_control, note, sizeof(dev->last_control));
	mutex_unlock(&dev->lock);

	return ret < 0 ? ret : count;
}

static ssize_t status_show(struct device *d, struct device_attribute *attr,
			   char *buf)
{
	struct netmd_sysfs_dev *dev = dev_get_drvdata(d);
	u8 rsp[NETMD_RSP_MAX];
	int ret;

	ret = netmd_exch(dev, netmd_frame_status, sizeof(netmd_frame_status),
			 rsp, sizeof(rsp));
	if (ret < 0)
		return ret;
	if (ret < 41)
		return -EIO;
	/* this query's reply carries no operating-status field on the
	 * MZ-NF610 (verified on hardware across play/pause/stop) */
	return sysfs_emit(buf, "%s\n", netmd_status_name(0));
}

static ssize_t position_show(struct device *d, struct device_attribute *attr,
			     char *buf)
{
	struct netmd_sysfs_dev *dev = dev_get_drvdata(d);
	u8 rsp[NETMD_RSP_MAX];
	int ret;

	ret = netmd_exch(dev, netmd_frame_status, sizeof(netmd_frame_status),
			 rsp, sizeof(rsp));
	if (ret < 0)
		return ret;
	if (ret < 41)
		return -EIO;
	return sysfs_emit(buf, "%d:%02d:%02d\n", netmd_bcd(rsp[37]),
			  netmd_bcd(rsp[38]), netmd_bcd(rsp[39]));
}

static ssize_t current_track_show(struct device *d, struct device_attribute *attr,
				  char *buf)
{
	struct netmd_sysfs_dev *dev = dev_get_drvdata(d);
	u8 rsp[NETMD_RSP_MAX];
	int ret;

	ret = netmd_exch(dev, netmd_frame_status, sizeof(netmd_frame_status),
			 rsp, sizeof(rsp));
	if (ret < 0)
		return ret;
	if (ret < 41)
		return -EIO;
	return sysfs_emit(buf, "%d\n", netmd_bcd(rsp[35]) * 100 + netmd_bcd(rsp[36]));
}

static ssize_t current_track_store(struct device *d, struct device_attribute *attr,
				   const char *buf, size_t count)
{
	struct netmd_sysfs_dev *dev = dev_get_drvdata(d);
	u8 frame[16], rsp[NETMD_RSP_MAX];
	size_t frame_len;
	unsigned int track;
	int ret;

	if (kstrtouint(buf, 10, &track) || track > 255)
		return -EINVAL;
	frame_len = netmd_build_goto(track, frame);
	ret = netmd_exch(dev, frame, frame_len, rsp, sizeof(rsp));
	return ret < 0 ? ret : count;
}

static ssize_t disc_title_show(struct device *d, struct device_attribute *attr,
			       char *buf)
{
	struct netmd_sysfs_dev *dev = dev_get_drvdata(d);
	u8 rsp[NETMD_RSP_MAX];
	int ret;

	ret = netmd_exch(dev, netmd_frame_disc_title, sizeof(netmd_frame_disc_title),
			 rsp, sizeof(rsp));
	if (ret < 0)
		return ret;
	if (ret < 25)
		return -EIO;
	/* title text runs from offset 25 to the end of the reply */
	return sysfs_emit(buf, "%.*s\n", ret - 25, (char *)rsp + 25);
}

static ssize_t track_count_show(struct device *d, struct device_attribute *attr,
				char *buf)
{
	struct netmd_sysfs_dev *dev = dev_get_drvdata(d);
	u8 rsp[NETMD_RSP_MAX];
	char title[192];
	int ret;

	ret = netmd_exch(dev, netmd_frame_disc_title, sizeof(netmd_frame_disc_title),
			 rsp, sizeof(rsp));
	if (ret < 0)
		return ret;
	if (ret < 25)
		return -EIO;
	memcpy(title, rsp + 25, min(ret - 25, (int)sizeof(title) - 1));
	title[min(ret - 25, (int)sizeof(title) - 1)] = '\0';
	ret = netmd_parse_track_count(title);
	if (ret < 0)
		return ret;
	return sysfs_emit(buf, "%d\n", ret);
}


static ssize_t delete_track_store(struct device *d, struct device_attribute *attr,
				  const char *buf, size_t count)
{
	struct netmd_sysfs_dev *dev = dev_get_drvdata(d);
	u8 frame[16], rsp[NETMD_RSP_MAX];
	size_t frame_len;
	unsigned int track;
	int ret;

	if (kstrtouint(buf, 10, &track) || track > 65535)
		return -EINVAL;
	frame_len = netmd_build_delete_track(track, frame);
	ret = netmd_exch(dev, frame, frame_len, rsp, sizeof(rsp));
	return ret < 0 ? ret : count;
}

static ssize_t move_track_store(struct device *d, struct device_attribute *attr,
				const char *buf, size_t count)
{
	struct netmd_sysfs_dev *dev = dev_get_drvdata(d);
	u8 frame[16], rsp[NETMD_RSP_MAX];
	size_t frame_len;
	unsigned int start, finish;
	int ret;

	if (sscanf(buf, "%u %u", &start, &finish) != 2 ||
	    start > 65535 || finish > 65535)
		return -EINVAL;
	/* same-position moves wedge this firmware (observed on hardware) */
	if (start == finish)
		return count;
	frame_len = netmd_build_move_track(start, finish, frame);
	ret = netmd_exch(dev, frame, frame_len, rsp, sizeof(rsp));
	return ret < 0 ? ret : count;
}

static ssize_t playmode_store(struct device *d, struct device_attribute *attr,
			      const char *buf, size_t count)
{
	struct netmd_sysfs_dev *dev = dev_get_drvdata(d);
	u8 frame[16], rsp[NETMD_RSP_MAX];
	size_t frame_len;
	unsigned int mode;
	int ret;

	if (kstrtouint(buf, 10, &mode) || mode > 65535)
		return -EINVAL;
	frame_len = netmd_build_playmode(mode, frame);
	ret = netmd_exch(dev, frame, frame_len, rsp, sizeof(rsp));
	return ret < 0 ? ret : count;
}

static void netmd_parse_time_at(const u8 *src, unsigned int *h,
				unsigned int *m, unsigned int *s,
				unsigned int *f)
{
	*h = netmd_bcd(src[0]) * 100 + netmd_bcd(src[1]);
	*m = netmd_bcd(src[2]);
	*s = netmd_bcd(src[3]);
	*f = netmd_bcd(src[4]);
}

static ssize_t capacity_show(struct device *d, struct device_attribute *attr,
			     char *buf)
{
	struct netmd_sysfs_dev *dev = dev_get_drvdata(d);
	u8 rsp[NETMD_RSP_MAX];
	unsigned int h, m, s, f;
	int ret, len = 0;

	ret = netmd_exch(dev, netmd_frame_capacity_query,
			 sizeof(netmd_frame_capacity_query), rsp, sizeof(rsp));
	if (ret < 0)
		return ret;
	if (ret < 46)
		return -EIO;
	netmd_parse_time_at(rsp + 27, &h, &m, &s, &f);
	len += sysfs_emit_at(buf, len, "recorded %u:%02u:%02u.%02u\n", h, m, s, f);
	netmd_parse_time_at(rsp + 34, &h, &m, &s, &f);
	len += sysfs_emit_at(buf, len, "total %u:%02u:%02u.%02u\n", h, m, s, f);
	netmd_parse_time_at(rsp + 41, &h, &m, &s, &f);
	len += sysfs_emit_at(buf, len, "available %u:%02u:%02u.%02u\n", h, m, s, f);
	return len;
}

static ssize_t track_time_show(struct device *d, struct device_attribute *attr,
			       char *buf)
{
	struct netmd_sysfs_dev *dev = dev_get_drvdata(d);
	u8 frame[19], rsp[NETMD_RSP_MAX];
	size_t frame_len;
	unsigned int track;
	int ret;

	ret = netmd_exch(dev, netmd_frame_status, sizeof(netmd_frame_status),
			 rsp, sizeof(rsp));
	if (ret < 0)
		return ret;
	if (ret < 41)
		return -EIO;
	track = netmd_bcd(rsp[35]) * 100 + netmd_bcd(rsp[36]);
	if (!track)
		return -ENODEV;
	frame_len = netmd_build_track_time_query(track, frame);
	ret = netmd_exch(dev, frame, frame_len, rsp, sizeof(rsp));
	if (ret < 0)
		return ret;
	if (ret < 31)
		return -EIO;
	return sysfs_emit(buf, "%u:%02u.%u\n", netmd_bcd(rsp[28]),
			  netmd_bcd(rsp[29]), netmd_bcd(rsp[30]));
}


static int netmd_exch_set_title(struct netmd_sysfs_dev *dev, int is_disc,
				unsigned int track, const char *title,
				size_t title_len, unsigned int old_size)
{
	u8 *frame, rsp[NETMD_RSP_MAX];
	size_t frame_len;
	int ret;

	frame = kmalloc(21 + title_len, GFP_KERNEL);
	if (!frame)
		return -ENOMEM;
	frame_len = netmd_build_set_title(is_disc, track, title, title_len,
					  old_size, frame);
	ret = netmd_exch(dev, frame, frame_len, rsp, sizeof(rsp));
	kfree(frame);
	return ret < 0 ? ret : 0;
}

static int netmd_current_track(struct netmd_sysfs_dev *dev, unsigned int *track)
{
	u8 rsp[NETMD_RSP_MAX];
	int ret;

	ret = netmd_exch(dev, netmd_frame_status, sizeof(netmd_frame_status),
			 rsp, sizeof(rsp));
	if (ret < 0)
		return ret;
	if (ret < 41)
		return -EIO;
	*track = netmd_bcd(rsp[35]) * 100 + netmd_bcd(rsp[36]);
	return 0;
}

static size_t netmd_copy_title_arg(const char *buf, size_t count, char *out, size_t outsz)
{
	size_t len = min(count, outsz - 1);

	memcpy(out, buf, len);
	while (len > 0 && (out[len - 1] == '\n' || out[len - 1] == '\r'))
		len--;
	out[len] = '\0';
	return len;
}

static ssize_t disc_title_store(struct device *d, struct device_attribute *attr,
				const char *buf, size_t count)
{
	struct netmd_sysfs_dev *dev = dev_get_drvdata(d);
	char title[201];
	u8 rsp[NETMD_RSP_MAX];
	size_t len;
	unsigned int old_size = 0;
	int ret;

	len = netmd_copy_title_arg(buf, count, title, sizeof(title));
	ret = netmd_exch(dev, netmd_frame_disc_title, sizeof(netmd_frame_disc_title),
			 rsp, sizeof(rsp));
	if (ret >= 25)
		old_size = ret - 25;
	ret = netmd_exch_set_title(dev, 1, 0, title, len, old_size);
	return ret < 0 ? ret : count;
}

static ssize_t track_title_show(struct device *d, struct device_attribute *attr,
				char *buf)
{
	struct netmd_sysfs_dev *dev = dev_get_drvdata(d);
	u8 frame[19], rsp[NETMD_RSP_MAX];
	size_t frame_len;
	unsigned int track;
	int ret;

	ret = netmd_current_track(dev, &track);
	if (ret < 0)
		return ret;
	if (!track)
		return -ENODEV;
	frame_len = netmd_build_track_title_query_k(track, frame);
	ret = netmd_exch(dev, frame, frame_len, rsp, sizeof(rsp));
	if (ret < 0)
		return ret;
	if (ret < 25)
		return -EIO;
	return sysfs_emit(buf, "%.*s\n", ret - 25, (char *)rsp + 25);
}

static ssize_t track_title_store(struct device *d, struct device_attribute *attr,
				 const char *buf, size_t count)
{
	struct netmd_sysfs_dev *dev = dev_get_drvdata(d);
	char title[201];
	u8 frame[19], rsp[NETMD_RSP_MAX];
	size_t len, frame_len;
	unsigned int track, old_size = 0;
	int ret;

	ret = netmd_current_track(dev, &track);
	if (ret < 0)
		return ret;
	if (!track)
		return -ENODEV;
	len = netmd_copy_title_arg(buf, count, title, sizeof(title));
	frame_len = netmd_build_track_title_query_k(track, frame);
	ret = netmd_exch(dev, frame, frame_len, rsp, sizeof(rsp));
	if (ret >= 25)
		old_size = ret - 25;
	ret = netmd_exch_set_title(dev, 0, track, title, len, old_size);
	return ret < 0 ? ret : count;
}

static ssize_t goto_time_store(struct device *d, struct device_attribute *attr,
			       const char *buf, size_t count)
{
	struct netmd_sysfs_dev *dev = dev_get_drvdata(d);
	u8 frame[16], rsp[NETMD_RSP_MAX];
	size_t frame_len;
	unsigned int track, hour, minute, second;
	int ret;

	if (sscanf(buf, "%u %u:%u:%u", &track, &hour, &minute, &second) != 4)
		return -EINVAL;
	frame_len = netmd_build_set_time_k(track, hour, minute, second, frame);
	ret = netmd_exch(dev, frame, frame_len, rsp, sizeof(rsp));
	return ret < 0 ? ret : count;
}

static DEVICE_ATTR_RW(control);
static DEVICE_ATTR_RO(status);
static DEVICE_ATTR_RO(position);
static DEVICE_ATTR_RW(current_track);
static DEVICE_ATTR_RW(disc_title);
static DEVICE_ATTR_RW(track_title);
static DEVICE_ATTR_WO(goto_time);
static DEVICE_ATTR_RO(track_count);
static DEVICE_ATTR_WO(delete_track);
static DEVICE_ATTR_WO(move_track);
static DEVICE_ATTR_WO(playmode);
static DEVICE_ATTR_RO(capacity);
static DEVICE_ATTR_RO(track_time);

static struct attribute *netmd_attrs[] = {
	&dev_attr_control.attr,
	&dev_attr_status.attr,
	&dev_attr_position.attr,
	&dev_attr_current_track.attr,
	&dev_attr_disc_title.attr,
	&dev_attr_track_count.attr,
	&dev_attr_delete_track.attr,
	&dev_attr_move_track.attr,
	&dev_attr_playmode.attr,
	&dev_attr_capacity.attr,
	&dev_attr_track_time.attr,
	&dev_attr_track_title.attr,
	&dev_attr_goto_time.attr,
	NULL,
};
ATTRIBUTE_GROUPS(netmd);

static void netmd_sysfs_destroy(struct kref *kref)
{
	struct netmd_sysfs_dev *dev = container_of(kref, struct netmd_sysfs_dev, kref);

	usb_put_dev(dev->udev);
	mutex_destroy(&dev->lock);
	kfree(dev);
}

static int netmd_sysfs_open(struct inode *inode, struct file *file)
{
	struct netmd_sysfs_dev *dev;
	int minor = iminor(inode);

	mutex_lock(&netmd_state_mutex);
	list_for_each_entry(dev, &netmd_dev_list, node) {
		if (dev->misc.minor == minor) {
			kref_get(&dev->kref);
			mutex_unlock(&netmd_state_mutex);
			mutex_lock(&dev->lock);
			if (dev->disconnected) {
				mutex_unlock(&dev->lock);
				kref_put(&dev->kref, netmd_sysfs_destroy);
				return -ENODEV;
			}
			mutex_unlock(&dev->lock);
			file->private_data = dev;
			return 0;
		}
	}
	mutex_unlock(&netmd_state_mutex);
	return -ENODEV;
}

static int netmd_sysfs_release(struct inode *inode, struct file *file)
{
	struct netmd_sysfs_dev *dev = file->private_data;

	if (dev)
		kref_put(&dev->kref, netmd_sysfs_destroy);
	return 0;
}

static const struct file_operations netmd_sysfs_fops = {
	.owner = THIS_MODULE,
	.open = netmd_sysfs_open,
	.release = netmd_sysfs_release,
	.llseek = noop_llseek,
};

static int netmd_sysfs_probe(struct usb_interface *intf,
			     const struct usb_device_id *id)
{
	struct usb_device *udev = interface_to_usbdev(intf);
	struct netmd_sysfs_dev *dev;
	int ret;

	dev = kzalloc(sizeof(*dev), GFP_KERNEL);
	if (!dev)
		return -ENOMEM;

	kref_init(&dev->kref);
	mutex_init(&dev->lock);
	dev->udev = usb_get_dev(udev);
	dev->intf = intf;
	scnprintf(dev->last_control, sizeof(dev->last_control), "none\n");

	dev->id = ida_alloc_range(&netmd_ida, 0, NETMD_INST_MAX - 1, GFP_KERNEL);
	if (dev->id < 0) {
		ret = dev->id;
		goto err_free;
	}
	scnprintf(dev->name, sizeof(dev->name), "netmd%d", dev->id);

	dev->misc.minor = MISC_DYNAMIC_MINOR;
	dev->misc.name = dev->name;
	dev->misc.fops = &netmd_sysfs_fops;
	ret = misc_register(&dev->misc);
	if (ret)
		goto err_ida;

	mutex_lock(&netmd_state_mutex);
	INIT_LIST_HEAD(&dev->node);
	list_add_tail(&dev->node, &netmd_dev_list);
	mutex_unlock(&netmd_state_mutex);

	dev->cldev = device_create_with_groups(netmd_class, &intf->dev,
					       MKDEV(0, 0), dev, netmd_groups,
					       "%s", dev->name);
	if (IS_ERR(dev->cldev)) {
		ret = PTR_ERR(dev->cldev);
		dev->cldev = NULL;
		mutex_lock(&netmd_state_mutex);
		list_del(&dev->node);
		mutex_unlock(&netmd_state_mutex);
		goto err_misc;
	}

	usb_set_intfdata(intf, dev);
	dev_info(&intf->dev, "NetMD recorder attached as /sys/class/netmd/%s\n",
		 dev->name);
	return 0;

err_misc:
	misc_deregister(&dev->misc);
err_ida:
	ida_free(&netmd_ida, dev->id);
err_free:
	usb_put_dev(dev->udev);
	mutex_destroy(&dev->lock);
	kfree(dev);
	return ret;
}

static void netmd_sysfs_disconnect(struct usb_interface *intf)
{
	struct netmd_sysfs_dev *dev = usb_get_intfdata(intf);

	usb_set_intfdata(intf, NULL);

	if (dev->cldev) {
		device_unregister(dev->cldev);
		dev->cldev = NULL;
	}

	mutex_lock(&dev->lock);
	dev->disconnected = true;
	mutex_unlock(&dev->lock);

	mutex_lock(&netmd_state_mutex);
	list_del(&dev->node);
	mutex_unlock(&netmd_state_mutex);

	misc_deregister(&dev->misc);
	ida_free(&netmd_ida, dev->id);
	kref_put(&dev->kref, netmd_sysfs_destroy);
}

static const struct usb_device_id netmd_sysfs_id_table[] = {
	{ USB_DEVICE(0x054c, 0x00c9) },
	{ }
};
MODULE_DEVICE_TABLE(usb, netmd_sysfs_id_table);

static struct usb_driver netmd_sysfs_driver = {
	.name = "netmd-sysfs",
	.probe = netmd_sysfs_probe,
	.disconnect = netmd_sysfs_disconnect,
	.id_table = netmd_sysfs_id_table,
};

static int __init netmd_sysfs_init(void)
{
	int ret;

#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 4, 0)
	netmd_class = class_create("netmd");
#else
	netmd_class = class_create(THIS_MODULE, "netmd");
#endif
	if (IS_ERR(netmd_class))
		return PTR_ERR(netmd_class);
	ida_init(&netmd_ida);
	ret = usb_register(&netmd_sysfs_driver);
	if (ret) {
		ida_destroy(&netmd_ida);
		class_destroy(netmd_class);
		return ret;
	}
	return 0;
}

static void __exit netmd_sysfs_exit(void)
{
	usb_deregister(&netmd_sysfs_driver);
	ida_destroy(&netmd_ida);
	class_destroy(netmd_class);
}

module_init(netmd_sysfs_init);
module_exit(netmd_sysfs_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Sony NetMD protocol driver with sysfs controls (MZ-NF610)");
MODULE_AUTHOR("Storey Redshaw");
