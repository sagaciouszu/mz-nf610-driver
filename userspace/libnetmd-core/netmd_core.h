#ifndef _NETMD_CORE_H
#define _NETMD_CORE_H
#ifdef __cplusplus
extern "C" {
#endif

#include <stddef.h>
#include <stdint.h>

#include "netmd_frames.h"

struct netmd_context;
struct netmd_dev_handle;

struct netmd_device_info {
	uint16_t vendor_id;
	uint16_t product_id;
	char vendor_name[64];
	char product_name[64];
	char serial[64];
};

int netmd_context_init(struct netmd_context **ctx);
void netmd_context_deinit(struct netmd_context *ctx);

/* fill up to max entries, returns the count found; names are filled only
 * when the device node is readable, so an unprivileged list still works */
int netmd_device_list(struct netmd_context *ctx, struct netmd_device_info *out, int max);

/* index refers to netmd_device_list output */
int netmd_open(struct netmd_context *ctx, int index, struct netmd_dev_handle **out);
void netmd_close(struct netmd_dev_handle *dev);

/* full poll, send, receive round trip; returns the reply length or a
 * negative error value. The first reply frame is the response, as in the
 * reference transport (MZ-NF610 replies start with 0x09, not 0x0c). */
int netmd_exchange(struct netmd_dev_handle *dev, const unsigned char *cmd,
		   size_t cmd_len, unsigned char *rsp, size_t rsp_max);

int netmd_send_raw(struct netmd_dev_handle *dev, const unsigned char *cmd,
		   size_t cmd_len, unsigned char *rsp, size_t rsp_max);

int netmd_play(struct netmd_dev_handle *dev);
int netmd_pause(struct netmd_dev_handle *dev);
int netmd_stop(struct netmd_dev_handle *dev);
int netmd_next(struct netmd_dev_handle *dev);
int netmd_prev(struct netmd_dev_handle *dev);
int netmd_restart(struct netmd_dev_handle *dev);
int netmd_goto(struct netmd_dev_handle *dev, unsigned track);

int netmd_get_status(struct netmd_dev_handle *dev, struct netmd_status *st);
int netmd_get_track(struct netmd_dev_handle *dev, unsigned *track);
int netmd_get_position(struct netmd_dev_handle *dev, struct netmd_status *st);
int netmd_get_disc_title(struct netmd_dev_handle *dev, char *out, size_t outsz);
int netmd_get_track_title(struct netmd_dev_handle *dev, unsigned track, char *out, size_t outsz);
int netmd_get_track_count(struct netmd_dev_handle *dev);

int netmd_fast_forward(struct netmd_dev_handle *dev);
int netmd_rewind(struct netmd_dev_handle *dev);
int netmd_set_playmode(struct netmd_dev_handle *dev, unsigned mode);
int netmd_move_track(struct netmd_dev_handle *dev, unsigned start, unsigned finish);
int netmd_delete_track(struct netmd_dev_handle *dev, unsigned track);
/* delete every track by repeatedly deleting track 1; returns the number
 * of tracks deleted, negative on error */
int netmd_wipe_disc(struct netmd_dev_handle *dev);
int netmd_cache_toc(struct netmd_dev_handle *dev);
int netmd_sync_toc(struct netmd_dev_handle *dev);
int netmd_get_disc_capacity(struct netmd_dev_handle *dev, struct netmd_disc_capacity *cap);
int netmd_get_track_time(struct netmd_dev_handle *dev, unsigned track, struct netmd_track_time *tt);

int netmd_set_track_title(struct netmd_dev_handle *dev, unsigned track, const char *title);
int netmd_set_disc_title(struct netmd_dev_handle *dev, const char *title);
int netmd_set_time(struct netmd_dev_handle *dev, unsigned track, const struct netmd_time *tm);
int netmd_get_track_bitrate(struct netmd_dev_handle *dev, unsigned track,
			    unsigned int *encoding, unsigned int *channel);
int netmd_get_track_flags(struct netmd_dev_handle *dev, unsigned track, unsigned int *flags);

int netmd_get_disc_info(struct netmd_dev_handle *dev, struct netmd_disc_info *info);
int netmd_write_disc_info(struct netmd_dev_handle *dev, const struct netmd_disc_info *info);
int netmd_create_group(struct netmd_dev_handle *dev, const char *name);
int netmd_delete_group(struct netmd_dev_handle *dev, int group);
int netmd_rename_group(struct netmd_dev_handle *dev, int group, const char *name);
int netmd_put_track_in_group(struct netmd_dev_handle *dev, unsigned track, int group);
int netmd_move_group(struct netmd_dev_handle *dev, int group, unsigned new_track);

#ifdef __cplusplus
}
#endif
#endif
