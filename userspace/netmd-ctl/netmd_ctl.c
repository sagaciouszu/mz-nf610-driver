#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <libusb-1.0/libusb.h>

#include "netmd_core.h"

static void usage(FILE *out, const char *prog)
{
	fprintf(out,
		"usage: %s <command> [args]\n"
		"\n"
		"commands:\n"
		"  list                 list NetMD devices\n"
		"  info                 show device info\n"
		"  status               show operating status, track and position\n"
		"  play | pause | stop  transport controls\n"
		"  next | prev | restart  track stepping\n"
		"  goto <track>         jump to a track\n"
		"  disc-title           print the disc title\n"
		"  track-title <track>  print a track title\n"
		"  track-count          print the track count\n"
		"  send-raw <hex bytes> send one frame, print the reply in hex\n",
		prog);
}

static int need_device(struct netmd_context *ctx, struct netmd_dev_handle **dev)
{
	int ret = netmd_open(ctx, 0, dev);

	if (ret) {
		fprintf(stderr, "netmd-ctl: cannot open device 0 (%s)\n",
			libusb_error_name(ret));
		return -1;
	}
	return 0;
}

static int cmd_list(struct netmd_context *ctx)
{
	struct netmd_device_info infos[16];
	int n = netmd_device_list(ctx, infos, 16);
	int i;

	if (n < 0) {
		fprintf(stderr, "netmd-ctl: usb enumeration failed\n");
		return 1;
	}
	if (n == 0) {
		printf("no NetMD devices found\n");
		return 0;
	}
	for (i = 0; i < n; i++)
		printf("%d: %04x:%04x %s %s %s\n", i, infos[i].vendor_id,
		       infos[i].product_id,
		       infos[i].vendor_name[0] ? infos[i].vendor_name : "-",
		       infos[i].product_name[0] ? infos[i].product_name : "-",
		       infos[i].serial[0] ? infos[i].serial : "-");
	return 0;
}

static int cmd_info(struct netmd_context *ctx)
{
	struct netmd_device_info infos[16];
	int n = netmd_device_list(ctx, infos, 16);

	if (n < 1) {
		fprintf(stderr, "netmd-ctl: no NetMD devices found\n");
		return 1;
	}
	printf("vendor: %04x (%s)\n", infos[0].vendor_id,
	       infos[0].vendor_name[0] ? infos[0].vendor_name : "unknown");
	printf("product: %04x (%s)\n", infos[0].product_id,
	       infos[0].product_name[0] ? infos[0].product_name : "unknown");
	printf("serial: %s\n",
	       infos[0].serial[0] ? infos[0].serial : "unknown");
	return 0;
}

static int cmd_status(struct netmd_dev_handle *dev)
{
	struct netmd_status st;
	int ret = netmd_get_status(dev, &st);

	if (ret) {
		fprintf(stderr, "netmd-ctl: status query failed\n");
		return 1;
	}
	printf("status: %s\n", netmd_status_name(st.operating_status));
	printf("track: %u\n", st.track);
	printf("position: %u:%02u:%02u.%02u\n", st.hour, st.minute,
	       st.second, st.frame);
	return 0;
}

static int hex_nibble(char c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

static int parse_hex(const char *s, unsigned char *out, size_t outsz, size_t *outlen)
{
	size_t n = 0;
	int hi = -1;

	for (; *s; s++) {
		int v = hex_nibble(*s);

		if (v < 0) {
			if (*s == ' ' || *s == ':' || *s == ',')
				continue;
			return -1;
		}
		if (hi < 0) {
			hi = v;
		} else {
			if (n == outsz)
				return -1;
			out[n++] = (unsigned char)((hi << 4) | v);
			hi = -1;
		}
	}
	if (hi >= 0 || n == 0)
		return -1;
	*outlen = n;
	return 0;
}

static int cmd_send_raw(struct netmd_dev_handle *dev, const char *arg)
{
	unsigned char cmd[64], rsp[256];
	size_t cmd_len;
	int ret, i;

	if (parse_hex(arg, cmd, sizeof(cmd), &cmd_len)) {
		fprintf(stderr, "netmd-ctl: bad hex string\n");
		return 1;
	}
	ret = netmd_send_raw(dev, cmd, cmd_len, rsp, sizeof(rsp));
	if (ret < 0) {
		fprintf(stderr, "netmd-ctl: exchange failed (%d)\n", ret);
		return 1;
	}
	for (i = 0; i < ret; i++)
		printf("%02x%c", rsp[i], (i + 1 == ret) ? '\n' : ' ');
	return 0;
}

static int parse_track_arg(const char *s, long max, unsigned *out)
{
	char *end;
	long v;

	errno = 0;
	v = strtol(s, &end, 10);
	if (errno || end == s || *end != '\0' || v < 0 || v > max)
		return -1;
	*out = (unsigned)v;
	return 0;
}

static int is_device_command(const char *cmd)
{
	static const char *const cmds[] = {
		"status", "play", "pause", "stop", "next", "prev", "restart",
		"goto", "disc-title", "track-title", "track-count", "send-raw",
	};
	size_t i;

	for (i = 0; i < sizeof(cmds) / sizeof(cmds[0]); i++)
		if (strcmp(cmd, cmds[i]) == 0)
			return 1;
	return 0;
}

int main(int argc, char **argv)
{
	struct netmd_context *ctx;
	struct netmd_dev_handle *dev = NULL;
	const char *cmd;
	int ret = 0;

	if (argc < 2) {
		usage(stderr, argv[0]);
		return 1;
	}
	cmd = argv[1];

	if (netmd_context_init(&ctx)) {
		fprintf(stderr, "netmd-ctl: libusb init failed\n");
		return 1;
	}

	if (strcmp(cmd, "list") == 0) {
		ret = cmd_list(ctx);
		goto out;
	}
	if (strcmp(cmd, "info") == 0) {
		ret = cmd_info(ctx);
		goto out;
	}

	if (!is_device_command(cmd)) {
		usage(stderr, argv[0]);
		ret = 1;
		goto out;
	}

	if (need_device(ctx, &dev)) {
		ret = 1;
		goto err;
	}

	if (strcmp(cmd, "status") == 0) {
		ret = cmd_status(dev);
	} else if (strcmp(cmd, "play") == 0) {
		ret = netmd_play(dev) ? 1 : 0;
	} else if (strcmp(cmd, "pause") == 0) {
		ret = netmd_pause(dev) ? 1 : 0;
	} else if (strcmp(cmd, "stop") == 0) {
		ret = netmd_stop(dev) ? 1 : 0;
	} else if (strcmp(cmd, "next") == 0) {
		ret = netmd_next(dev) ? 1 : 0;
	} else if (strcmp(cmd, "prev") == 0) {
		ret = netmd_prev(dev) ? 1 : 0;
	} else if (strcmp(cmd, "restart") == 0) {
		ret = netmd_restart(dev) ? 1 : 0;
	} else if (strcmp(cmd, "goto") == 0) {
		unsigned track;

		if (argc < 3 || parse_track_arg(argv[2], 255, &track)) {
			fprintf(stderr, "netmd-ctl: goto needs a track number 0-255\n");
			ret = 1;
		} else {
			ret = netmd_goto(dev, track) ? 1 : 0;
		}
	} else if (strcmp(cmd, "disc-title") == 0) {
		char title[256];

		ret = netmd_get_disc_title(dev, title, sizeof(title));
		if (ret < 0) {
			fprintf(stderr, "netmd-ctl: disc title query failed\n");
			ret = 1;
		} else {
			printf("%s\n", title);
			ret = 0;
		}
	} else if (strcmp(cmd, "track-title") == 0) {
		char title[256];

		unsigned track;

		if (argc < 3 || parse_track_arg(argv[2], 65535, &track)) {
			fprintf(stderr, "netmd-ctl: track-title needs a track number\n");
			ret = 1;
		} else {
			ret = netmd_get_track_title(dev, track,
						    title, sizeof(title));
			if (ret < 0) {
				fprintf(stderr, "netmd-ctl: track title query failed\n");
				ret = 1;
			} else {
				printf("%s\n", title);
				ret = 0;
			}
		}
	} else if (strcmp(cmd, "track-count") == 0) {
		ret = netmd_get_track_count(dev);
		if (ret < 0) {
			fprintf(stderr, "netmd-ctl: track count query failed\n");
			ret = 1;
		} else {
			printf("%d\n", ret);
			ret = 0;
		}
	} else if (strcmp(cmd, "send-raw") == 0) {
		if (argc < 3) {
			fprintf(stderr, "netmd-ctl: send-raw needs hex bytes\n");
			ret = 1;
		} else {
			ret = cmd_send_raw(dev, argv[2]);
		}
	} else {
		usage(stderr, argv[0]);
		ret = 1;
	}

err:
	if (dev)
		netmd_close(dev);
out:
	netmd_context_deinit(ctx);
	return ret;
}
