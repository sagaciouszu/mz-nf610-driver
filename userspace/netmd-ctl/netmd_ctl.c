#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <unistd.h>
#include <libusb-1.0/libusb.h>

#include "netmd_core.h"
#include "netmd_secure.h"

/* The kernel modules claim the USB interface; libusb cannot then open
 * the device, and a module binding mid-session kills transfers. Detect
 * loaded modules up front and say so instead of a cryptic failure. */
static int netmd_kernel_module_loaded(void)
{
	return access("/sys/module/netmd_raw", F_OK) == 0 ||
	       access("/sys/module/netmd_sysfs", F_OK) == 0;
}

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
		"  ff | rew           fast-forward / rewind\n"
		"  playmode <mode>    set play mode\n"
		"  move-track <a> <b> move a track\n"
		"  delete-track <n>   delete one track\n"
		"  wipe --yes         delete every track on the disc\n"
		"  capacity           print recorded/total/available times\n"
		"  track-time <n>     print a track length\n"
		"  cache-toc | sync-toc  TOC cache / sync\n"
		"  rename-disc <title>   set the disc title\n"
		"  rename-track <n> <title>  set a track title\n"
		"  disc-info          print disc title and groups\n"
		"  group-add <name>   create a group\n"
		"  group-delete <idx> delete a group\n"
		"  group-rename <idx> <name>  rename a group (0 = disc)\n"
		"  group-put <track> <group>  move a track into a group\n"
		"  group-move <group> <track>  move a group to a track\n"
		"  goto-time <track> <h:mm:ss>  seek to a position\n"
		"  track-bitrate <n>  print encoding/channel\n"
		"  track-flags <n>    print track flags\n"
		"  record <wav> [title]  record a 44.1kHz 16-bit PCM WAV\n"
		"  download <track> <path>  download raw track frames\n"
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

static unsigned char *read_whole_file(const char *path, size_t *len_out)
{
	FILE *f = fopen(path, "rb");
	unsigned char *buf;
	long size;

	if (!f)
		return NULL;
	if (fseek(f, 0, SEEK_END) != 0 || (size = ftell(f)) < 0 ||
	    fseek(f, 0, SEEK_SET) != 0) {
		fclose(f);
		return NULL;
	}
	buf = malloc((size_t)size);
	if (!buf || fread(buf, 1, (size_t)size, f) != (size_t)size) {
		free(buf);
		fclose(f);
		return NULL;
	}
	fclose(f);
	*len_out = (size_t)size;
	return buf;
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
		"ff", "rew", "playmode", "capacity", "track-time", "move-track",
		"delete-track", "wipe", "cache-toc", "sync-toc",
		"rename-disc", "rename-track", "disc-info", "group-add",
		"group-delete", "group-rename", "group-put", "group-move",
		"goto-time", "track-bitrate", "track-flags", "record", "download",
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
	} else if (strcmp(cmd, "ff") == 0) {
		ret = netmd_fast_forward(dev) ? 1 : 0;
	} else if (strcmp(cmd, "rew") == 0) {
		ret = netmd_rewind(dev) ? 1 : 0;
	} else if (strcmp(cmd, "cache-toc") == 0) {
		ret = netmd_cache_toc(dev) ? 1 : 0;
	} else if (strcmp(cmd, "sync-toc") == 0) {
		ret = netmd_sync_toc(dev) ? 1 : 0;
	} else if (strcmp(cmd, "playmode") == 0) {
		unsigned mode;

		if (argc < 3 || parse_track_arg(argv[2], 65535, &mode)) {
			fprintf(stderr, "netmd-ctl: playmode needs a mode number\n");
			ret = 1;
		} else {
			ret = netmd_set_playmode(dev, mode) ? 1 : 0;
		}
	} else if (strcmp(cmd, "move-track") == 0) {
		unsigned from, to;

		if (argc < 4 || parse_track_arg(argv[2], 65535, &from) ||
		    parse_track_arg(argv[3], 65535, &to)) {
			fprintf(stderr, "netmd-ctl: move-track needs two track numbers\n");
			ret = 1;
		} else {
			ret = netmd_move_track(dev, from, to) ? 1 : 0;
		}
	} else if (strcmp(cmd, "delete-track") == 0) {
		unsigned track;

		if (argc < 3 || parse_track_arg(argv[2], 65535, &track)) {
			fprintf(stderr, "netmd-ctl: delete-track needs a track number\n");
			ret = 1;
		} else {
			ret = netmd_delete_track(dev, track) ? 1 : 0;
		}
	} else if (strcmp(cmd, "wipe") == 0) {
		if (argc < 3 || strcmp(argv[2], "--yes") != 0) {
			fprintf(stderr, "netmd-ctl: wipe deletes every track on the disc;\n"
					"netmd-ctl: re-run as: wipe --yes\n");
			ret = 1;
		} else {
			int n = netmd_wipe_disc(dev);

			if (n < 0) {
				fprintf(stderr, "netmd-ctl: wipe failed\n");
				ret = 1;
			} else {
				printf("deleted %d tracks\n", n);
				ret = 0;
			}
		}
	} else if (strcmp(cmd, "capacity") == 0) {
		struct netmd_disc_capacity cap;

		ret = netmd_get_disc_capacity(dev, &cap);
		if (ret < 0) {
			fprintf(stderr, "netmd-ctl: capacity query failed\n");
			ret = 1;
		} else {
			printf("recorded: %u:%02u:%02u.%02u\n", cap.recorded.hour,
			       cap.recorded.minute, cap.recorded.second, cap.recorded.frame);
			printf("total: %u:%02u:%02u.%02u\n", cap.total.hour,
			       cap.total.minute, cap.total.second, cap.total.frame);
			printf("available: %u:%02u:%02u.%02u\n", cap.available.hour,
			       cap.available.minute, cap.available.second, cap.available.frame);
			ret = 0;
		}
	} else if (strcmp(cmd, "track-time") == 0) {
		struct netmd_track_time tt;
		unsigned track;

		if (argc < 3 || parse_track_arg(argv[2], 65535, &track)) {
			fprintf(stderr, "netmd-ctl: track-time needs a track number\n");
			ret = 1;
		} else {
			ret = netmd_get_track_time(dev, track, &tt);
			if (ret < 0) {
				fprintf(stderr, "netmd-ctl: track time query failed\n");
				ret = 1;
			} else {
				printf("%u:%02u.%01u\n", tt.minute, tt.second, tt.tenth);
				ret = 0;
			}
		}
	} else if (strcmp(cmd, "rename-disc") == 0) {
		if (argc < 3) {
			fprintf(stderr, "netmd-ctl: rename-disc needs a title\n");
			ret = 1;
		} else {
			ret = netmd_set_disc_title(dev, argv[2]) ? 1 : 0;
		}
	} else if (strcmp(cmd, "rename-track") == 0) {
		unsigned track;

		if (argc < 4 || parse_track_arg(argv[2], 65535, &track)) {
			fprintf(stderr, "netmd-ctl: rename-track needs a track and a title\n");
			ret = 1;
		} else {
			ret = netmd_set_track_title(dev, track, argv[3]) ? 1 : 0;
		}
	} else if (strcmp(cmd, "disc-info") == 0) {
		struct netmd_disc_info info;
		int i;

		ret = netmd_get_disc_info(dev, &info);
		if (ret < 0) {
			fprintf(stderr, "netmd-ctl: disc info query failed\n");
			ret = 1;
		} else {
			for (i = 0; i < info.group_count; i++) {
				const struct netmd_group *g = &info.groups[i];

				printf("%d: %s", i, g->name[0] ? g->name : "(untitled)");
				if (g->start) {
					if (g->finish && g->finish != g->start)
						printf(" [%u-%u]", g->start, g->finish);
					else
						printf(" [%u]", g->start);
				}
				printf("\n");
			}
			ret = 0;
		}
	} else if (strcmp(cmd, "group-add") == 0) {
		if (argc < 3) {
			fprintf(stderr, "netmd-ctl: group-add needs a name\n");
			ret = 1;
		} else {
			ret = netmd_create_group(dev, argv[2]) ? 1 : 0;
		}
	} else if (strcmp(cmd, "group-delete") == 0) {
		unsigned group;

		if (argc < 3 || parse_track_arg(argv[2], 65535, &group)) {
			fprintf(stderr, "netmd-ctl: group-delete needs a group index\n");
			ret = 1;
		} else {
			ret = netmd_delete_group(dev, (int)group) ? 1 : 0;
		}
	} else if (strcmp(cmd, "group-rename") == 0) {
		unsigned group;

		if (argc < 4 || parse_track_arg(argv[2], 65535, &group)) {
			fprintf(stderr, "netmd-ctl: group-rename needs an index and a name\n");
			ret = 1;
		} else {
			ret = netmd_rename_group(dev, (int)group, argv[3]) ? 1 : 0;
		}
	} else if (strcmp(cmd, "group-put") == 0) {
		unsigned track, group;

		if (argc < 4 || parse_track_arg(argv[2], 65535, &track) ||
		    parse_track_arg(argv[3], 65535, &group)) {
			fprintf(stderr, "netmd-ctl: group-put needs a track and a group index\n");
			ret = 1;
		} else {
			ret = netmd_put_track_in_group(dev, track, (int)group) ? 1 : 0;
		}
	} else if (strcmp(cmd, "group-move") == 0) {
		unsigned group, track;

		if (argc < 4 || parse_track_arg(argv[2], 65535, &group) ||
		    parse_track_arg(argv[3], 65535, &track)) {
			fprintf(stderr, "netmd-ctl: group-move needs a group index and a track\n");
			ret = 1;
		} else {
			ret = netmd_move_group(dev, (int)group, track) ? 1 : 0;
		}
	} else if (strcmp(cmd, "goto-time") == 0) {
		struct netmd_time tm = {0, 0, 0, 0};
		unsigned track;

		if (argc < 4 || parse_track_arg(argv[2], 65535, &track) ||
		    sscanf(argv[3], "%u:%u:%u", &tm.hour, &tm.minute, &tm.second) != 3) {
			fprintf(stderr, "netmd-ctl: goto-time needs a track and h:mm:ss\n");
			ret = 1;
		} else {
			ret = netmd_set_time(dev, track, &tm) ? 1 : 0;
		}
	} else if (strcmp(cmd, "track-bitrate") == 0) {
		unsigned track, encoding, channel;

		if (argc < 3 || parse_track_arg(argv[2], 65535, &track)) {
			fprintf(stderr, "netmd-ctl: track-bitrate needs a track number\n");
			ret = 1;
		} else {
			ret = netmd_get_track_bitrate(dev, track, &encoding, &channel);
			if (ret < 0) {
				fprintf(stderr, "netmd-ctl: track bitrate query failed\n");
				ret = 1;
			} else {
				printf("encoding=%u channel=%u\n", encoding, channel);
				ret = 0;
			}
		}
	} else if (strcmp(cmd, "track-flags") == 0) {
		unsigned track, flags;

		if (argc < 3 || parse_track_arg(argv[2], 65535, &track)) {
			fprintf(stderr, "netmd-ctl: track-flags needs a track number\n");
			ret = 1;
		} else {
			ret = netmd_get_track_flags(dev, track, &flags);
			if (ret < 0) {
				fprintf(stderr, "netmd-ctl: track flags query failed\n");
				ret = 1;
			} else {
				printf("0x%02x\n", flags);
				ret = 0;
			}
		}
	} else if (strcmp(cmd, "record") == 0) {
		struct netmd_wav_info wi;
		unsigned char *data;
		size_t len;
		unsigned int track;
		const char *title;
		char title_buf[256];

		if (argc < 3) {
			fprintf(stderr, "netmd-ctl: record needs a wav file\n");
			ret = 1;
		} else if (!(data = read_whole_file(argv[2], &len))) {
			fprintf(stderr, "netmd-ctl: cannot read %s\n", argv[2]);
			ret = 1;
		} else if (netmd_wav_info(data, len, &wi) < 0) {
			fprintf(stderr, "netmd-ctl: unsupported wav (need 44.1kHz 16-bit PCM)\n");
			free(data);
			ret = 1;
		} else if (netmd_kernel_module_loaded()) {
			fprintf(stderr, "netmd-ctl: netmd_raw/netmd_sysfs kernel module is loaded and claims the device; unload first: sudo modprobe -r netmd_sysfs netmd_raw\n");
			free(data);
			ret = 1;
		} else {
			if (argc > 3) {
				title = argv[3];
			} else {
				const char *base = strrchr(argv[2], '/');
				const char *dot;
				size_t tlen;

				base = base ? base + 1 : argv[2];
				dot = strrchr(base, '.');
				tlen = dot ? (size_t)(dot - base) : strlen(base);
				if (tlen >= sizeof(title_buf))
					tlen = sizeof(title_buf) - 1;
				memcpy(title_buf, base, tlen);
				title_buf[tlen] = '\0';
				title = title_buf;
			}
			ret = netmd_record_track_fmt(dev, data + wi.data_offset,
						   wi.data_len, wi.channels_mono,
						   title, &track, wi.wireformat,
						   wi.discformat);
			free(data);
			if (ret < 0) {
				fprintf(stderr, "netmd-ctl: recording failed (rerun with NETMD_DEBUG=1 for a stage trace; ensure netmd_raw/netmd_sysfs are unloaded)\n");
				ret = 1;
			} else {
				printf("recorded track %u\n", track);
				ret = 0;
			}
		}
	} else if (strcmp(cmd, "download") == 0) {
		unsigned track, codec = 0;
		uint32_t length = 0;
		FILE *f;

		if (argc < 4 || parse_track_arg(argv[2], 65535, &track)) {
			fprintf(stderr, "netmd-ctl: download needs a track and a path\n");
			ret = 1;
		} else if (!(f = fopen(argv[3], "wb"))) {
			fprintf(stderr, "netmd-ctl: cannot open %s for writing\n", argv[3]);
			ret = 1;
		} else {
			ret = netmd_download_track(dev, track, f, &codec, &length);
			fclose(f);
			if (ret < 0) {
				fprintf(stderr, "netmd-ctl: download failed\n");
				ret = 1;
			} else {
				printf("downloaded track %u: codec=0x%02x length=%u -> %s\n",
				       track, codec, length, argv[3]);
				ret = 0;
			}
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
