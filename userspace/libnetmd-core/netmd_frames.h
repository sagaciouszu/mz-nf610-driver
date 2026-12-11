#ifndef _NETMD_FRAMES_H
#define _NETMD_FRAMES_H
#ifdef __cplusplus
extern "C" {
#endif

#include <stddef.h>

/* playback control codes, frame 00 18 C3 FF <code> 00 00 00 */
#define NETMD_PLAY_PLAY   0x75
#define NETMD_PLAY_PAUSE  0x7d
#define NETMD_PLAY_REWIND 0x49
#define NETMD_PLAY_FFWD   0x39

enum {
	NETMD_TRACK_NEXT = 1,
	NETMD_TRACK_PREV = 2,
	NETMD_TRACK_RESTART = 3,
};

struct netmd_time {
	unsigned int hour;
	unsigned int minute;
	unsigned int second;
	unsigned int frame;
};

struct netmd_disc_capacity {
	struct netmd_time recorded;
	struct netmd_time total;
	struct netmd_time available;
};

struct netmd_track_time {
	unsigned int minute;
	unsigned int second;
	unsigned int tenth;
};

struct netmd_status {
	unsigned int operating_status;
	unsigned int track;
	unsigned int hour;
	unsigned int minute;
	unsigned int second;
	unsigned int frame;
};

/* builders return the frame length in bytes, negative on bad input */
int netmd_build_playback(unsigned char code, unsigned char *out);
int netmd_build_stop(unsigned char *out);
int netmd_build_change_track(int dir, unsigned char *out);
int netmd_build_goto(unsigned track, unsigned char *out);
int netmd_build_status_query(unsigned char *out);
int netmd_build_disc_title_query(unsigned char *out);
int netmd_build_track_title_query(unsigned track, unsigned char *out);
int netmd_build_delete_track(unsigned track, unsigned char *out);
int netmd_build_set_playmode(unsigned mode, unsigned char *out);
int netmd_build_move_track(unsigned start, unsigned finish, unsigned char *out);
int netmd_build_disc_capacity_query(unsigned char *out);
int netmd_build_track_time_query(unsigned track, unsigned char *out);
int netmd_build_cache_toc(unsigned char *out);
int netmd_build_sync_toc(unsigned char *out);
/* set-title frame: 21-byte header + title. Sizes are single bytes in the
 * frame, so title and old size must fit in 255 */
int netmd_build_set_title(int is_disc, unsigned track, const char *title,
			  size_t title_len, unsigned old_size,
			  unsigned char *out, size_t outsz);
int netmd_build_set_time(unsigned track, const struct netmd_time *tm, unsigned char *out);
int netmd_build_track_info_query(unsigned track, unsigned p1, unsigned p2, unsigned char *out);
int netmd_build_track_flags_query(unsigned track, unsigned char *out);

/* parsers: 0 on success, negative on error */
int netmd_parse_status(const unsigned char *rsp, int rsp_len, struct netmd_status *st);
int netmd_parse_title(const unsigned char *rsp, int rsp_len, char *out, size_t outsz);
int netmd_parse_track_count(const char *disc_title);
int netmd_parse_disc_capacity(const unsigned char *rsp, int rsp_len, struct netmd_disc_capacity *cap);
int netmd_parse_track_time(const unsigned char *rsp, int rsp_len, struct netmd_track_time *tt);
int netmd_parse_track_info(const unsigned char *rsp, int rsp_len, unsigned char *out, size_t outsz);
int netmd_parse_track_flags(const unsigned char *rsp, int rsp_len, unsigned int *flags);

#define NETMD_MAX_GROUPS 32

struct netmd_group {
	char name[64];
	unsigned int start;
	unsigned int finish;
};

/* groups[0] is always the disc itself (start == finish == 0) */
struct netmd_disc_info {
	struct netmd_group groups[NETMD_MAX_GROUPS];
	int group_count;
	unsigned int disc_track_count;
};

int netmd_parse_disc_info(const char *title, struct netmd_disc_info *info);
int netmd_serialize_disc_info(const struct netmd_disc_info *info, char *out, size_t outsz);
int netmd_disc_info_create_group(struct netmd_disc_info *info, const char *name);
int netmd_disc_info_delete_group(struct netmd_disc_info *info, int group);
int netmd_disc_info_rename_group(struct netmd_disc_info *info, int group, const char *name);
int netmd_disc_info_put_track(struct netmd_disc_info *info, unsigned track, int group);
int netmd_disc_info_move_group(struct netmd_disc_info *info, int group, unsigned new_track);

const char *netmd_status_name(unsigned int operating_status);

#ifdef __cplusplus
}
#endif
#endif
