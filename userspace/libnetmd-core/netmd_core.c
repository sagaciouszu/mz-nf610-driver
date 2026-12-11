#include <string.h>
#include <stdlib.h>

#include <libusb-1.0/libusb.h>

#include "netmd_core.h"

#define NETMD_POLL_TRIES	30
#define NETMD_POLL_TIMEOUT_MS	1000
#define NETMD_CTRL_TIMEOUT_MS	1000
#define NETMD_RSP_MAX		256

struct netmd_context {
	libusb_context *usb;
};

struct netmd_dev_handle {
	libusb_device_handle *usb;
	libusb_context *usb_ctx;
};

/* known NetMD devices, from linux-minidisc libnetmd netmd_dev.c */
static const struct { uint16_t vendor; uint16_t product; } netmd_ids[] = {
	{ 0x054c, 0x0034 }, { 0x054c, 0x0036 }, { 0x054c, 0x0075 },
	{ 0x054c, 0x007c }, { 0x054c, 0x0080 }, { 0x054c, 0x0081 },
	{ 0x054c, 0x0084 }, { 0x054c, 0x0085 }, { 0x054c, 0x0086 },
	{ 0x054c, 0x008e }, { 0x054c, 0x0097 }, { 0x054c, 0x00ad },
	{ 0x054c, 0x00c6 }, { 0x054c, 0x00c7 }, { 0x054c, 0x00c8 },
	{ 0x054c, 0x00c9 }, /* Sony MZ-N510/NF610 */
	{ 0x054c, 0x00ca }, { 0x054c, 0x00eb }, { 0x054c, 0x00e7 },
	{ 0x054c, 0x0101 }, { 0x054c, 0x0113 }, { 0x054c, 0x014c },
	{ 0x054c, 0x017e }, { 0x054c, 0x0180 }, { 0x054c, 0x0182 },
	{ 0x054c, 0x0184 }, { 0x054c, 0x0186 }, { 0x054c, 0x0188 },
	{ 0x054c, 0x018a }, { 0x054c, 0x01e9 }, { 0x054c, 0x0219 },
	{ 0x054c, 0x021b }, { 0x054c, 0x021d }, { 0x054c, 0x022c },
	{ 0x054c, 0x023c }, { 0x054c, 0x0286 },
	{ 0x04dd, 0x7202 }, { 0x04dd, 0x9013 }, { 0x04dd, 0x9014 },
	{ 0, 0 },
};

static int is_netmd(uint16_t vendor, uint16_t product)
{
	int i;

	for (i = 0; netmd_ids[i].vendor; i++)
		if (netmd_ids[i].vendor == vendor && netmd_ids[i].product == product)
			return 1;
	return 0;
}

static int netmd_poll(libusb_device_handle *usb, unsigned char *pollbuf, int tries)
{
	int ret, i;

	for (i = 0; i < tries; i++) {
		ret = libusb_control_transfer(usb, LIBUSB_ENDPOINT_IN | LIBUSB_REQUEST_TYPE_VENDOR | LIBUSB_RECIPIENT_INTERFACE,
					      0x01, 0, 0, pollbuf, 4, NETMD_POLL_TIMEOUT_MS);
		if (ret < 0)
			return ret;
		if (ret != 4)
			return -1;
		if (pollbuf[0] != 0)
			return pollbuf[2];
	}
	return 0;
}

static int netmd_send_msg(libusb_device_handle *usb, const unsigned char *cmd, size_t len)
{
	unsigned char pollbuf[4];
	int ret;

	if (len > 65535)
		return -1;
	ret = netmd_poll(usb, pollbuf, 1);
	if (ret != 0)
		return (ret < 0) ? ret : -1;

	ret = libusb_control_transfer(usb, LIBUSB_ENDPOINT_OUT | LIBUSB_REQUEST_TYPE_VENDOR | LIBUSB_RECIPIENT_INTERFACE,
				      0x80, 0, 0, (unsigned char *)cmd, (uint16_t)len, NETMD_CTRL_TIMEOUT_MS);
	return ret < 0 ? ret : 0;
}

static int netmd_recv_msg(libusb_device_handle *usb, unsigned char *rsp, size_t rsp_max)
{
	unsigned char pollbuf[4];
	int len, ret;

	len = netmd_poll(usb, pollbuf, NETMD_POLL_TRIES);
	if (len <= 0)
		return (len < 0) ? len : -1;
	if (len > (int)rsp_max)
		len = (int)rsp_max;

	ret = libusb_control_transfer(usb, LIBUSB_ENDPOINT_IN | LIBUSB_REQUEST_TYPE_VENDOR | LIBUSB_RECIPIENT_INTERFACE,
				      pollbuf[1], 0, 0, rsp, (uint16_t)len, NETMD_CTRL_TIMEOUT_MS);
	return ret;
}

int netmd_context_init(struct netmd_context **ctx)
{
	struct netmd_context *c;
	int ret;

	if (!ctx)
		return -1;
	c = calloc(1, sizeof(*c));
	if (!c)
		return -1;
	ret = libusb_init(&c->usb);
	if (ret) {
		free(c);
		return ret;
	}
	*ctx = c;
	return 0;
}

void netmd_context_deinit(struct netmd_context *ctx)
{
	if (!ctx)
		return;
	libusb_exit(ctx->usb);
	free(ctx);
}

static void fill_string(libusb_device_handle *usb, uint8_t index, char *out, size_t outsz)
{
	out[0] = '\0';
	if (index && usb)
		libusb_get_string_descriptor_ascii(usb, index, (unsigned char *)out, (int)outsz);
}

int netmd_device_list(struct netmd_context *ctx, struct netmd_device_info *out, int max)
{
	libusb_device **list;
	ssize_t n, i;
	int count = 0;

	if (!ctx || !out || max <= 0)
		return -1;
	n = libusb_get_device_list(ctx->usb, &list);
	if (n < 0)
		return (int)n;

	for (i = 0; i < n && count < max; i++) {
		struct libusb_device_descriptor desc;
		libusb_device_handle *usb = NULL;
		struct netmd_device_info *info;

		if (libusb_get_device_descriptor(list[i], &desc) != 0)
			continue;
		if (!is_netmd(desc.idVendor, desc.idProduct))
			continue;

		info = &out[count];
		memset(info, 0, sizeof(*info));
		info->vendor_id = desc.idVendor;
		info->product_id = desc.idProduct;
		if (libusb_open(list[i], &usb) == 0) {
			fill_string(usb, desc.iManufacturer, info->vendor_name, sizeof(info->vendor_name));
			fill_string(usb, desc.iProduct, info->product_name, sizeof(info->product_name));
			fill_string(usb, desc.iSerialNumber, info->serial, sizeof(info->serial));
			libusb_close(usb);
		}
		count++;
	}
	libusb_free_device_list(list, 1);
	return count;
}

int netmd_open(struct netmd_context *ctx, int index, struct netmd_dev_handle **out)
{
	struct netmd_device_info infos[16];
	libusb_device **list;
	ssize_t n, i;
	int ret, count = 0;

	if (!out || !ctx)
		return -1;
	*out = NULL;
	if (index < 0 || index >= 16)
		return LIBUSB_ERROR_INVALID_PARAM;
	ret = netmd_device_list(ctx, infos, 16);
	if (ret <= index)
		return LIBUSB_ERROR_NO_DEVICE;

	n = libusb_get_device_list(ctx->usb, &list);
	if (n < 0)
		return (int)n;

	for (i = 0; i < n; i++) {
		struct libusb_device_descriptor desc;
		libusb_device_handle *usb;

		if (libusb_get_device_descriptor(list[i], &desc) != 0)
			continue;
		if (!is_netmd(desc.idVendor, desc.idProduct))
			continue;
		if (index != count++)
			continue;

		ret = libusb_open(list[i], &usb);
		if (ret) {
			libusb_free_device_list(list, 1);
			return ret;
		}
		ret = libusb_claim_interface(usb, 0);
		if (ret) {
			libusb_close(usb);
			libusb_free_device_list(list, 1);
			return ret;
		}
		*out = calloc(1, sizeof(**out));
		if (!*out) {
			libusb_release_interface(usb, 0);
			libusb_close(usb);
			libusb_free_device_list(list, 1);
			return -1;
		}
		(*out)->usb = usb;
		(*out)->usb_ctx = ctx->usb;
		break;
	}
	libusb_free_device_list(list, 1);
	return *out ? 0 : LIBUSB_ERROR_NO_DEVICE;
}

void netmd_close(struct netmd_dev_handle *dev)
{
	if (!dev)
		return;
	libusb_release_interface(dev->usb, 0);
	libusb_close(dev->usb);
	free(dev);
}

int netmd_exchange(struct netmd_dev_handle *dev, const unsigned char *cmd,
		   size_t cmd_len, unsigned char *rsp, size_t rsp_max)
{
	int ret;

	if (!dev)
		return -1;
	ret = netmd_send_msg(dev->usb, cmd, cmd_len);
	if (ret)
		return ret;
	ret = netmd_recv_msg(dev->usb, rsp, rsp_max);
	return ret;
}

int netmd_send_raw(struct netmd_dev_handle *dev, const unsigned char *cmd,
		   size_t cmd_len, unsigned char *rsp, size_t rsp_max)
{
	return netmd_exchange(dev, cmd, cmd_len, rsp, rsp_max);
}

static int exch_status(struct netmd_dev_handle *dev, struct netmd_status *st)
{
	unsigned char cmd[28], rsp[NETMD_RSP_MAX];
	int ret;

	ret = netmd_build_status_query(cmd);
	if (ret < 0)
		return ret;
	ret = netmd_exchange(dev, cmd, (size_t)ret, rsp, sizeof(rsp));
	if (ret < 0)
		return ret;
	return netmd_parse_status(rsp, ret, st);
}

int netmd_play(struct netmd_dev_handle *dev)
{
	unsigned char cmd[8], rsp[NETMD_RSP_MAX];
	int n = netmd_build_playback(NETMD_PLAY_PLAY, cmd);

	return netmd_exchange(dev, cmd, (size_t)n, rsp, sizeof(rsp)) < 0 ? -1 : 0;
}

int netmd_pause(struct netmd_dev_handle *dev)
{
	unsigned char cmd[8], rsp[NETMD_RSP_MAX];
	int n = netmd_build_playback(NETMD_PLAY_PAUSE, cmd);

	return netmd_exchange(dev, cmd, (size_t)n, rsp, sizeof(rsp)) < 0 ? -1 : 0;
}

int netmd_stop(struct netmd_dev_handle *dev)
{
	unsigned char cmd[8], rsp[NETMD_RSP_MAX];
	int n = netmd_build_stop(cmd);

	return netmd_exchange(dev, cmd, (size_t)n, rsp, sizeof(rsp)) < 0 ? -1 : 0;
}

static int change_track(struct netmd_dev_handle *dev, int dir)
{
	unsigned char cmd[11], rsp[NETMD_RSP_MAX];
	int n = netmd_build_change_track(dir, cmd);

	if (n < 0)
		return -1;
	return netmd_exchange(dev, cmd, (size_t)n, rsp, sizeof(rsp)) < 0 ? -1 : 0;
}

int netmd_next(struct netmd_dev_handle *dev) { return change_track(dev, NETMD_TRACK_NEXT); }
int netmd_prev(struct netmd_dev_handle *dev) { return change_track(dev, NETMD_TRACK_PREV); }
int netmd_restart(struct netmd_dev_handle *dev) { return change_track(dev, NETMD_TRACK_RESTART); }

int netmd_goto(struct netmd_dev_handle *dev, unsigned track)
{
	unsigned char cmd[11], rsp[NETMD_RSP_MAX];
	int n = netmd_build_goto(track, cmd);

	if (n < 0)
		return -1;
	return netmd_exchange(dev, cmd, (size_t)n, rsp, sizeof(rsp)) < 0 ? -1 : 0;
}

int netmd_get_status(struct netmd_dev_handle *dev, struct netmd_status *st)
{
	return exch_status(dev, st);
}

int netmd_get_track(struct netmd_dev_handle *dev, unsigned *track)
{
	struct netmd_status st;
	int ret = exch_status(dev, &st);

	if (ret)
		return ret;
	*track = st.track;
	return 0;
}

int netmd_get_position(struct netmd_dev_handle *dev, struct netmd_status *st)
{
	return exch_status(dev, st);
}

static int exch_title(struct netmd_dev_handle *dev, const unsigned char *cmd, size_t len,
		      char *out, size_t outsz)
{
	unsigned char rsp[NETMD_RSP_MAX];
	int ret;

	ret = netmd_exchange(dev, cmd, len, rsp, sizeof(rsp));
	if (ret < 0)
		return ret;
	return netmd_parse_title(rsp, ret, out, outsz);
}

int netmd_get_disc_title(struct netmd_dev_handle *dev, char *out, size_t outsz)
{
	unsigned char cmd[19];

	return exch_title(dev, cmd, (size_t)netmd_build_disc_title_query(cmd), out, outsz);
}

int netmd_get_track_title(struct netmd_dev_handle *dev, unsigned track, char *out, size_t outsz)
{
	unsigned char cmd[19];

	return exch_title(dev, cmd, (size_t)netmd_build_track_title_query(track, cmd), out, outsz);
}

static int exch_simple(struct netmd_dev_handle *dev, const unsigned char *cmd, int len)
{
	unsigned char rsp[NETMD_RSP_MAX];

	if (len < 0)
		return -1;
	return netmd_exchange(dev, cmd, (size_t)len, rsp, sizeof(rsp)) < 0 ? -1 : 0;
}

static int playback_code(struct netmd_dev_handle *dev, unsigned char code)
{
	unsigned char cmd[8];
	int n = netmd_build_playback(code, cmd);

	return exch_simple(dev, cmd, n);
}

int netmd_fast_forward(struct netmd_dev_handle *dev)
{
	return playback_code(dev, NETMD_PLAY_FFWD);
}

int netmd_rewind(struct netmd_dev_handle *dev)
{
	return playback_code(dev, NETMD_PLAY_REWIND);
}

int netmd_set_playmode(struct netmd_dev_handle *dev, unsigned mode)
{
	unsigned char cmd[13];
	int n = netmd_build_set_playmode(mode, cmd);

	return exch_simple(dev, cmd, n);
}

int netmd_move_track(struct netmd_dev_handle *dev, unsigned start, unsigned finish)
{
	unsigned char cmd[16];
	int n = netmd_build_move_track(start, finish, cmd);

	return exch_simple(dev, cmd, n);
}

int netmd_delete_track(struct netmd_dev_handle *dev, unsigned track)
{
	unsigned char cmd[11];
	int n = netmd_build_delete_track(track, cmd);

	return exch_simple(dev, cmd, n);
}

int netmd_wipe_disc(struct netmd_dev_handle *dev)
{
	char title[256];
	int count = 0;

	if (!dev)
		return -1;
	while (count < 999) {
		if (netmd_get_track_title(dev, 1, title, sizeof(title)) < 0)
			break;
		if (netmd_delete_track(dev, 1) < 0)
			return -1;
		count++;
	}
	return count;
}

int netmd_cache_toc(struct netmd_dev_handle *dev)
{
	unsigned char cmd[8];
	int n = netmd_build_cache_toc(cmd);

	return exch_simple(dev, cmd, n);
}

int netmd_sync_toc(struct netmd_dev_handle *dev)
{
	unsigned char cmd[8];
	int n = netmd_build_sync_toc(cmd);

	return exch_simple(dev, cmd, n);
}

int netmd_get_disc_capacity(struct netmd_dev_handle *dev, struct netmd_disc_capacity *cap)
{
	unsigned char cmd[17], rsp[NETMD_RSP_MAX];
	int n = netmd_build_disc_capacity_query(cmd);
	int ret;

	if (n < 0)
		return -1;
	ret = netmd_exchange(dev, cmd, (size_t)n, rsp, sizeof(rsp));
	if (ret < 0)
		return ret;
	return netmd_parse_disc_capacity(rsp, ret, cap);
}

int netmd_get_track_time(struct netmd_dev_handle *dev, unsigned track, struct netmd_track_time *tt)
{
	unsigned char cmd[19], rsp[NETMD_RSP_MAX];
	int n = netmd_build_track_time_query(track, cmd);
	int ret;

	if (n < 0)
		return -1;
	ret = netmd_exchange(dev, cmd, (size_t)n, rsp, sizeof(rsp));
	if (ret < 0)
		return ret;
	return netmd_parse_track_time(rsp, ret, tt);
}


static int set_title_common(struct netmd_dev_handle *dev, int is_disc,
			    unsigned track, const char *title, size_t title_len,
			    unsigned old_size)
{
	unsigned char frame[21 + 255];
	int n = netmd_build_set_title(is_disc, track, title, title_len,
				      old_size, frame, sizeof(frame));

	return exch_simple(dev, frame, n);
}

int netmd_set_track_title(struct netmd_dev_handle *dev, unsigned track, const char *title)
{
	char cur[256];
	int old_size;

	if (!title)
		return -1;
	old_size = netmd_get_track_title(dev, track, cur, sizeof(cur));
	if (old_size < 0)
		old_size = 0;
	return set_title_common(dev, 0, track, title, strlen(title),
				(unsigned int)old_size);
}

int netmd_set_disc_title(struct netmd_dev_handle *dev, const char *title)
{
	char cur[256];
	int old_size;

	if (!title)
		return -1;
	old_size = netmd_get_disc_title(dev, cur, sizeof(cur));
	if (old_size < 0)
		old_size = 0;
	return set_title_common(dev, 1, 0, title, strlen(title),
				(unsigned int)old_size);
}

int netmd_set_time(struct netmd_dev_handle *dev, unsigned track, const struct netmd_time *tm)
{
	unsigned char cmd[15];
	int n = netmd_build_set_time(track, tm, cmd);

	return exch_simple(dev, cmd, n);
}

int netmd_get_track_bitrate(struct netmd_dev_handle *dev, unsigned track,
			    unsigned int *encoding, unsigned int *channel)
{
	unsigned char cmd[19], rsp[NETMD_RSP_MAX], info[8];
	int n = netmd_build_track_info_query(track, 0x3080, 0x0700, cmd);
	int ret;

	if (n < 0 || !encoding || !channel)
		return -1;
	ret = netmd_exchange(dev, cmd, (size_t)n, rsp, sizeof(rsp));
	if (ret < 0)
		return ret;
	ret = netmd_parse_track_info(rsp, ret, info, sizeof(info));
	if (ret < 8)
		return -1;
	*encoding = info[6];
	*channel = info[7];
	return 0;
}

int netmd_get_track_flags(struct netmd_dev_handle *dev, unsigned track, unsigned int *flags)
{
	unsigned char cmd[15], rsp[NETMD_RSP_MAX];
	int n = netmd_build_track_flags_query(track, cmd);
	int ret;

	if (n < 0)
		return -1;
	ret = netmd_exchange(dev, cmd, (size_t)n, rsp, sizeof(rsp));
	if (ret < 0)
		return ret;
	return netmd_parse_track_flags(rsp, ret, flags);
}

int netmd_get_disc_info(struct netmd_dev_handle *dev, struct netmd_disc_info *info)
{
	char title[256];
	int ret = netmd_get_disc_title(dev, title, sizeof(title));

	if (ret < 0)
		return ret;
	return netmd_parse_disc_info(title, info);
}

int netmd_write_disc_info(struct netmd_dev_handle *dev, const struct netmd_disc_info *info)
{
	char header[256];
	int len = netmd_serialize_disc_info(info, header, sizeof(header));

	if (len < 0)
		return -1;
	return netmd_set_disc_title(dev, header);
}

static unsigned int disc_total_tracks(const struct netmd_disc_info *info)
{
	unsigned int total = info->disc_track_count;
	int i;

	for (i = 1; i < info->group_count; i++) {
		unsigned int f = info->groups[i].finish ? info->groups[i].finish
							: info->groups[i].start;

		if (f > total)
			total = f;
	}
	return total;
}

int netmd_create_group(struct netmd_dev_handle *dev, const char *name)
{
	struct netmd_disc_info info;
	int ret = netmd_get_disc_info(dev, &info);

	if (ret < 0)
		return ret;
	if (netmd_disc_info_create_group(&info, name) < 0)
		return -1;
	return netmd_write_disc_info(dev, &info);
}

int netmd_delete_group(struct netmd_dev_handle *dev, int group)
{
	struct netmd_disc_info info;
	int ret = netmd_get_disc_info(dev, &info);

	if (ret < 0)
		return ret;
	if (netmd_disc_info_delete_group(&info, group) < 0)
		return -1;
	return netmd_write_disc_info(dev, &info);
}

int netmd_rename_group(struct netmd_dev_handle *dev, int group, const char *name)
{
	struct netmd_disc_info info;
	int ret = netmd_get_disc_info(dev, &info);

	if (ret < 0)
		return ret;
	if (netmd_disc_info_rename_group(&info, group, name) < 0)
		return -1;
	return netmd_write_disc_info(dev, &info);
}

int netmd_put_track_in_group(struct netmd_dev_handle *dev, unsigned track, int group)
{
	struct netmd_disc_info info;
	unsigned int total, target_pos, phys;
	int ret = netmd_get_disc_info(dev, &info);

	if (ret < 0)
		return ret;
	if (group < 0 || group >= info.group_count)
		return -1;
	total = disc_total_tracks(&info);
	if (track < 1 || track > total)
		return -1;
	target_pos = group == 0 ? 1
		     : (info.groups[group].start ? info.groups[group].start : total + 1);
	phys = target_pos > total ? total : target_pos;
	if (phys < 1)
		phys = 1;
	if (netmd_move_track(dev, track, phys) < 0)
		return -1;
	if (netmd_disc_info_put_track(&info, track, group) < 0)
		return -1;
	return netmd_write_disc_info(dev, &info);
}

int netmd_move_group(struct netmd_dev_handle *dev, int group, unsigned new_track)
{
	struct netmd_disc_info info;
	unsigned int total, i, insert_at, block_len = 0, n = 0;
	int *owner = NULL, *order = NULL, *block = NULL, *final_order = NULL;
	int ret = -1;

	ret = netmd_get_disc_info(dev, &info);
	if (ret < 0)
		return ret;
	if (group < 1 || group >= info.group_count ||
	    info.groups[group].start == 0 || new_track < 1)
		return -1;
	total = disc_total_tracks(&info);
	if (total == 0 || total > 4096)
		return -1;
	owner = calloc(total + 1, sizeof(int));
	order = malloc(total * sizeof(int));
	block = malloc(total * sizeof(int));
	final_order = malloc(total * sizeof(int));
	if (!owner || !order || !block || !final_order)
		goto out;
	for (i = 1; i < (unsigned int)info.group_count; i++) {
		unsigned int s = info.groups[i].start;
		unsigned int f = info.groups[i].finish ? info.groups[i].finish : s;
		unsigned int t;

		for (t = s; t <= f && t <= total; t++)
			owner[t] = (int)i;
	}
	for (i = 0; i < total; i++) {
		int id = (int)i + 1;

		if (owner[id] == group)
			block[block_len++] = id;
		else
			order[n++] = id;
	}
	if (block_len == 0)
		goto out;
	insert_at = new_track - 1;
	if (insert_at > total - block_len)
		insert_at = total - block_len;
	memmove(&order[insert_at + block_len], &order[insert_at],
		(total - block_len - insert_at) * sizeof(int));
	memcpy(&order[insert_at], block, block_len * sizeof(int));
	memcpy(final_order, order, total * sizeof(int));

	/* physical moves, last final position first so placed suffixes
	 * are never disturbed; order[] tracks current positions */
	for (i = 0; i < total; i++)
		order[i] = (int)i + 1;
	for (i = total; i >= 1; i--) {
		int id = final_order[i - 1];
		unsigned int cur = 0, j;

		for (j = 0; j < total; j++)
			if (order[j] == id)
				cur = j + 1;
		if (cur == 0)
			goto out;
		if (cur != i) {
			if (netmd_move_track(dev, cur, i) < 0)
				goto out;
			memmove(&order[cur - 1], &order[cur], (total - cur) * sizeof(int));
			memmove(&order[i], &order[i - 1], (total - i) * sizeof(int));
			order[i - 1] = id;
		}
	}
	if (netmd_disc_info_move_group(&info, group, new_track) < 0)
		goto out;
	ret = netmd_write_disc_info(dev, &info);
out:
	free(owner);
	free(order);
	free(block);
	free(final_order);
	return ret;
}
int netmd_get_track_count(struct netmd_dev_handle *dev)
{
	char title[256];
	int ret = netmd_get_disc_title(dev, title, sizeof(title));

	if (ret < 0)
		return ret;
	return netmd_parse_track_count(title);
}
