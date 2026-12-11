#ifndef _NETMD_UAPI_H
#define _NETMD_UAPI_H

#ifdef __KERNEL__
#include <linux/types.h>
#include <linux/ioctl.h>
#else
#include <sys/ioctl.h>
#include <stdint.h>
typedef uint8_t __u8;
typedef uint16_t __u16;
typedef uint32_t __u32;
#endif

#define NETMD_IOC_MAGIC 'n'

struct netmd_devinfo {
	__u16 vendor_id;
	__u16 product_id;
	__u16 bcd_device;
	char product[32];
};

struct netmd_ctrl_xfer {
	__u8 bRequest;
	__u8 direction;
	__u16 length;
	__u32 timeout_ms;
	__u8 data[256];
};

struct netmd_bulk_xfer {
	__u8 endpoint;
	__u16 length;
	__u32 timeout_ms;
	__u8 data[4096];
};

#define NETMD_CTRL_IN  0
#define NETMD_CTRL_OUT 1
#define NETMD_BULK_IN  0x81
#define NETMD_BULK_OUT 0x02

#define NETMD_IOCTL_GET_DEVINFO      _IOR(NETMD_IOC_MAGIC, 1, struct netmd_devinfo)
#define NETMD_IOCTL_CONTROL_TRANSFER _IOWR(NETMD_IOC_MAGIC, 2, struct netmd_ctrl_xfer)
#define NETMD_IOCTL_BULK_TRANSFER    _IOWR(NETMD_IOC_MAGIC, 3, struct netmd_bulk_xfer)

#endif
