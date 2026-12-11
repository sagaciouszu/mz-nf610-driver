#include <string.h>
#include <limits.h>

#include "netmd_frames.h"

static const unsigned char frame_play_base[] = {
	0x00, 0x18, 0xc3, 0xff, 0x00, 0x00, 0x00, 0x00 };
static const unsigned char frame_stop[] = {
	0x00, 0x18, 0xc5, 0xff, 0x00, 0x00, 0x00, 0x00 };
static const unsigned char frame_change_base[] = {
	0x00, 0x18, 0x50, 0xff, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
static const unsigned char frame_goto_base[] = {
	0x00, 0x18, 0x50, 0xff, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
static const unsigned char frame_status_query[] = {
	0x00, 0x18, 0x09, 0x80, 0x01, 0x04, 0x30, 0x88, 0x02, 0x00,
	0x30, 0x88, 0x05, 0x00, 0x30, 0x00, 0x03, 0x00, 0x30, 0x00,
	0x02, 0x00, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00 };
static const unsigned char frame_disc_title_query[] = {
	0x00, 0x18, 0x06, 0x02, 0x20, 0x18, 0x01, 0x00, 0x00, 0x30,
	0x00, 0x0a, 0x00, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00 };
static const unsigned char frame_track_title_query[] = {
	0x00, 0x18, 0x06, 0x02, 0x20, 0x18, 0x02, 0x00, 0x00, 0x30,
	0x00, 0x0a, 0x00, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00 };

static const unsigned char frame_delete_track_base[] = {
	0x00, 0x18, 0x40, 0xff, 0x01, 0x00, 0x20, 0x10, 0x01, 0x00, 0x00 };
static const unsigned char frame_playmode_base[] = {
	0x00, 0x18, 0xd1, 0xff, 0x01, 0x00, 0x00, 0x00, 0x88, 0x08, 0x00, 0x00, 0x00 };
static const unsigned char frame_move_track_base[] = {
	0x00, 0x18, 0x43, 0xff, 0x00, 0x00, 0x20, 0x10, 0x01, 0x00, 0x00,
	0x20, 0x10, 0x01, 0x00, 0x00 };
static const unsigned char frame_cache_toc[] = {
	0x00, 0x18, 0x08, 0x10, 0x18, 0x02, 0x03, 0x00 };
static const unsigned char frame_sync_toc[] = {
	0x00, 0x18, 0x08, 0x10, 0x18, 0x02, 0x00, 0x00 };
static const unsigned char frame_disc_capacity_query[] = {
	0x00, 0x18, 0x06, 0x02, 0x10, 0x10, 0x00, 0x30, 0x80, 0x03,
	0x00, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00 };
static const unsigned char frame_track_time_query[] = {
	0x00, 0x18, 0x06, 0x02, 0x20, 0x10, 0x01, 0x00, 0x00, 0x30,
	0x00, 0x01, 0x00, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00 };

static int change_track_code(int dir, unsigned char *hi, unsigned char *lo)
{
	switch (dir) {
	case NETMD_TRACK_NEXT:    *hi = 0x80; *lo = 0x01; return 0;
	case NETMD_TRACK_PREV:    *hi = 0x00; *lo = 0x02; return 0;
	case NETMD_TRACK_RESTART: *hi = 0x00; *lo = 0x01; return 0;
	default: return -1;
	}
}

int netmd_build_playback(unsigned char code, unsigned char *out)
{
	memcpy(out, frame_play_base, sizeof(frame_play_base));
	out[4] = code;
	return (int)sizeof(frame_play_base);
}

int netmd_build_stop(unsigned char *out)
{
	memcpy(out, frame_stop, sizeof(frame_stop));
	return (int)sizeof(frame_stop);
}

int netmd_build_change_track(int dir, unsigned char *out)
{
	unsigned char hi, lo;

	if (change_track_code(dir, &hi, &lo) < 0)
		return -1;
	memcpy(out, frame_change_base, sizeof(frame_change_base));
	out[9] = hi;
	out[10] = lo;
	return (int)sizeof(frame_change_base);
}

int netmd_build_goto(unsigned track, unsigned char *out)
{
	if (track > 255)
		return -1;
	memcpy(out, frame_goto_base, sizeof(frame_goto_base));
	out[10] = (unsigned char)track;
	return (int)sizeof(frame_goto_base);
}

int netmd_build_status_query(unsigned char *out)
{
	memcpy(out, frame_status_query, sizeof(frame_status_query));
	return (int)sizeof(frame_status_query);
}

int netmd_build_disc_title_query(unsigned char *out)
{
	memcpy(out, frame_disc_title_query, sizeof(frame_disc_title_query));
	return (int)sizeof(frame_disc_title_query);
}

int netmd_build_track_title_query(unsigned track, unsigned char *out)
{
	memcpy(out, frame_track_title_query, sizeof(frame_track_title_query));
	out[7] = (unsigned char)(track >> 8);
	out[8] = (unsigned char)(track & 0xff);
	return (int)sizeof(frame_track_title_query);
}

int netmd_build_delete_track(unsigned track, unsigned char *out)
{
	memcpy(out, frame_delete_track_base, sizeof(frame_delete_track_base));
	out[9] = (unsigned char)(track >> 8);
	out[10] = (unsigned char)(track & 0xff);
	return (int)sizeof(frame_delete_track_base);
}

int netmd_build_set_playmode(unsigned mode, unsigned char *out)
{
	memcpy(out, frame_playmode_base, sizeof(frame_playmode_base));
	out[10] = (unsigned char)(mode >> 8);
	out[11] = (unsigned char)(mode & 0xff);
	return (int)sizeof(frame_playmode_base);
}

int netmd_build_move_track(unsigned start, unsigned finish, unsigned char *out)
{
	memcpy(out, frame_move_track_base, sizeof(frame_move_track_base));
	out[9] = (unsigned char)(start >> 8);
	out[10] = (unsigned char)(start & 0xff);
	out[14] = (unsigned char)(finish >> 8);
	out[15] = (unsigned char)(finish & 0xff);
	return (int)sizeof(frame_move_track_base);
}

int netmd_build_disc_capacity_query(unsigned char *out)
{
	memcpy(out, frame_disc_capacity_query, sizeof(frame_disc_capacity_query));
	return (int)sizeof(frame_disc_capacity_query);
}

int netmd_build_track_time_query(unsigned track, unsigned char *out)
{
	memcpy(out, frame_track_time_query, sizeof(frame_track_time_query));
	out[7] = (unsigned char)(track >> 8);
	out[8] = (unsigned char)(track & 0xff);
	return (int)sizeof(frame_track_time_query);
}

int netmd_build_cache_toc(unsigned char *out)
{
	memcpy(out, frame_cache_toc, sizeof(frame_cache_toc));
	return (int)sizeof(frame_cache_toc);
}

int netmd_build_sync_toc(unsigned char *out)
{
	memcpy(out, frame_sync_toc, sizeof(frame_sync_toc));
	return (int)sizeof(frame_sync_toc);
}

static unsigned int bcd(unsigned char v)
{
	return (unsigned int)((v >> 4) * 10 + (v & 0x0f));
}

int netmd_parse_status(const unsigned char *rsp, int rsp_len, struct netmd_status *st)
{
	if (rsp_len < 41 || !st)
		return -1;

	/* This query's reply carries no operating-status field on the
	 * MZ-NF610 (verified on hardware: bytes are identical for playing,
	 * paused and stopped except the timecode). Track is a two-byte
	 * big-endian BCD at 35-36, timecode BCD at 37-40. */
	st->operating_status = 0;
	st->track = bcd(rsp[35]) * 100 + bcd(rsp[36]);
	st->hour = bcd(rsp[37]);
	st->minute = bcd(rsp[38]);
	st->second = bcd(rsp[39]);
	st->frame = bcd(rsp[40]);
	return 0;
}

int netmd_parse_title(const unsigned char *rsp, int rsp_len, char *out, size_t outsz)
{
	int title_len;

	if (rsp_len < 25 || !out || outsz == 0)
		return -1;

	title_len = rsp_len - 25;
	if (title_len > (int)outsz - 1)
		title_len = (int)outsz - 1;
	memcpy(out, rsp + 25, (size_t)title_len);
	out[title_len] = '\0';
	return title_len;
}

static int parse_uint_span(const char *s, unsigned int *out, int *len)
{
	unsigned int v = 0;
	int i = 0;

	if (s[0] < '0' || s[0] > '9')
		return -1;
	while (s[i] >= '0' && s[i] <= '9') {
		unsigned int d = (unsigned int)(s[i] - '0');

		if (v > (UINT_MAX - d) / 10)
			return -1;
		v = v * 10 + d;
		i++;
	}
	*out = v;
	*len = i;
	return 0;
}

/* Track count from the disc header token: "0-23;" means 23, "0;" none,
 * with a fall back to counting "//" separated track names. */
int netmd_parse_track_count(const char *disc_title)
{
	const char *semi, *p;
	unsigned int n;
	int span, count;

	if (!disc_title)
		return -1;
	semi = strchr(disc_title, ';');
	if (!semi)
		return -1;
	if (disc_title[0] == '0' && disc_title[1] == '-' &&
	    parse_uint_span(disc_title + 2, &n, &span) == 0 &&
	    span > 0 && disc_title + 2 + span == semi)
		return (int)n;
	if (disc_title[0] == '0') {
		count = -1;
		p = disc_title;
		while ((p = strstr(p, "//")) != NULL) {
			count++;
			p += 2;
		}
		return count;
	}
	return -1;
}

static void parse_time_at(const unsigned char *src, struct netmd_time *t)
{
	t->hour = bcd(src[0]) * 100 + bcd(src[1]);
	t->minute = bcd(src[2]);
	t->second = bcd(src[3]);
	t->frame = bcd(src[4]);
}

int netmd_parse_disc_capacity(const unsigned char *rsp, int rsp_len, struct netmd_disc_capacity *cap)
{
	if (rsp_len < 46 || !cap)
		return -1;
	parse_time_at(rsp + 27, &cap->recorded);
	parse_time_at(rsp + 34, &cap->total);
	parse_time_at(rsp + 41, &cap->available);
	return 0;
}

int netmd_parse_track_time(const unsigned char *rsp, int rsp_len, struct netmd_track_time *tt)
{
	if (rsp_len < 31 || !tt)
		return -1;
	tt->minute = bcd(rsp[28]);
	tt->second = bcd(rsp[29]);
	tt->tenth = bcd(rsp[30]);
	return 0;
}

const char *netmd_status_name(unsigned int operating_status)
{
	switch (operating_status) {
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
