#ifndef _NETMD_FRAMES_H
#define _NETMD_FRAMES_H

#include <stddef.h>

/* an interim 0x0f reply: the command was accepted, poll again */
#define NETMD_PARSE_RETRY 1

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

/* parsers: 0 on success, NETMD_PARSE_RETRY for an interim reply,
 * negative on error */
int netmd_parse_status(const unsigned char *rsp, int rsp_len, struct netmd_status *st);
int netmd_parse_title(const unsigned char *rsp, int rsp_len, char *out, size_t outsz);
int netmd_parse_track_count(const char *disc_title);

const char *netmd_status_name(unsigned int operating_status);

#endif
