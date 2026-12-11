#include <string.h>
#include <stdlib.h>
#include <stdio.h>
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

static const unsigned char frame_set_title_disc_base[] = {
	0x00, 0x18, 0x07, 0x02, 0x20, 0x18, 0x01, 0x00, 0x00, 0x30,
	0x00, 0x0a, 0x00, 0x50, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
static const unsigned char frame_set_title_track_base[] = {
	0x00, 0x18, 0x07, 0x02, 0x20, 0x18, 0x02, 0x00, 0x00, 0x30,
	0x00, 0x0a, 0x00, 0x50, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
static const unsigned char frame_set_time_base[] = {
	0x00, 0x18, 0x50, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00 };
static const unsigned char frame_track_info_query_base[] = {
	0x00, 0x18, 0x06, 0x02, 0x20, 0x10, 0x01, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00 };
static const unsigned char frame_track_flags_query_base[] = {
	0x00, 0x18, 0x06, 0x01, 0x20, 0x10, 0x01, 0x00, 0x00, 0xff,
	0x00, 0x00, 0x01, 0x00, 0x08 };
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

int netmd_build_set_title(int is_disc, unsigned track, const char *title,
			  size_t title_len, unsigned old_size,
			  unsigned char *out, size_t outsz)
{
	const unsigned char *base = is_disc ? frame_set_title_disc_base
					    : frame_set_title_track_base;

	if (!title || !out || title_len > 255 || old_size > 255 ||
	    outsz < 21 + title_len)
		return -1;
	memcpy(out, base, 21);
	if (!is_disc) {
		out[7] = (unsigned char)(track >> 8);
		out[8] = (unsigned char)(track & 0xff);
	}
	out[16] = (unsigned char)title_len;
	out[20] = (unsigned char)old_size;
	memcpy(out + 21, title, title_len);
	return (int)(21 + title_len);
}

static unsigned char to_bcd_single(unsigned int value)
{
	return (unsigned char)(((value / 10) % 10) * 16 + (value % 10));
}

static void to_bcd(unsigned int value, unsigned char *target, size_t len)
{
	while (value > 0 && len > 0) {
		target[len - 1] = to_bcd_single(value & 0xff);
		value /= 100;
		len--;
	}
}

int netmd_build_set_time(unsigned track, const struct netmd_time *tm, unsigned char *out)
{
	if (!tm || !out)
		return -1;
	memcpy(out, frame_set_time_base, sizeof(frame_set_time_base));
	to_bcd(track, out + 9, 2);
	out[11] = to_bcd_single(tm->hour);
	out[12] = to_bcd_single(tm->minute);
	out[13] = to_bcd_single(tm->second);
	out[14] = to_bcd_single(tm->frame);
	return (int)sizeof(frame_set_time_base);
}

int netmd_build_track_info_query(unsigned track, unsigned p1, unsigned p2, unsigned char *out)
{
	memcpy(out, frame_track_info_query_base, sizeof(frame_track_info_query_base));
	out[7] = (unsigned char)(track >> 8);
	out[8] = (unsigned char)(track & 0xff);
	out[9] = (unsigned char)(p1 >> 8);
	out[10] = (unsigned char)(p1 & 0xff);
	out[11] = (unsigned char)(p2 >> 8);
	out[12] = (unsigned char)(p2 & 0xff);
	return (int)sizeof(frame_track_info_query_base);
}

int netmd_build_track_flags_query(unsigned track, unsigned char *out)
{
	memcpy(out, frame_track_flags_query_base, sizeof(frame_track_flags_query_base));
	out[7] = (unsigned char)(track >> 8);
	out[8] = (unsigned char)(track & 0xff);
	return (int)sizeof(frame_track_flags_query_base);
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

int netmd_parse_track_info(const unsigned char *rsp, int rsp_len, unsigned char *out, size_t outsz)
{
	unsigned int want;
	size_t n;

	if (rsp_len < 21 || !out)
		return -1;
	want = ((unsigned int)rsp[19] << 8) | rsp[20];
	n = want;
	if (n > (size_t)rsp_len - 21)
		n = (size_t)rsp_len - 21;
	if (n > outsz)
		n = outsz;
	memcpy(out, rsp + 21, n);
	return (int)n;
}

int netmd_parse_track_flags(const unsigned char *rsp, int rsp_len, unsigned int *flags)
{
	if (rsp_len < 1 || !flags)
		return -1;
	*flags = rsp[rsp_len - 1];
	return 0;
}

static void copy_name(char *dst, const char *src)
{
	size_t i = 0;

	while (src[i] && i < 63) {
		dst[i] = src[i];
		i++;
	}
	dst[i] = '\0';
}

static int disc_info_append(struct netmd_disc_info *info, const char *name,
			    unsigned int start, unsigned int finish)
{
	struct netmd_group *g;

	if (info->group_count >= NETMD_MAX_GROUPS)
		return -1;
	g = &info->groups[info->group_count++];
	memset(g, 0, sizeof(*g));
	copy_name(g->name, name);
	g->start = start;
	g->finish = finish;
	return 0;
}

static int parse_range_token(const char *tok, unsigned int *first,
			       unsigned int *rest, int *has_rest)
{
	unsigned int n1, n2;
	int span, span2;

	if (parse_uint_span(tok, &n1, &span) < 0)
		return -1;
	*first = n1;
	*rest = n1;
	*has_rest = 0;
	if (tok[span] == '\0')
		return 0;
	if (tok[span] != '-' || parse_uint_span(tok + span + 1, &n2, &span2) < 0)
		return -1;
	if (tok[span + 1 + span2] != '\0')
		return -1;
	*rest = n2;
	*has_rest = 1;
	return 0;
}

/* Disc header segments are separated by "//". Segment 0 is the disc
 * ("0[-n];<title>" or a bare title); later segments are
 * "<start>[-<finish>];<name>" or ";<name>" for an empty group. */
int netmd_parse_disc_info(const char *title, struct netmd_disc_info *info)
{
	const char *p;

	if (!title || !info)
		return -1;
	memset(info, 0, sizeof(*info));
	info->group_count = 1;

	p = title;
	while (*p) {
		const char *delim = strstr(p, "//");
		size_t seglen = delim ? (size_t)(delim - p) : strlen(p);
		char seg[256];
		char *semi;

		if (seglen >= sizeof(seg))
			seglen = sizeof(seg) - 1;
		memcpy(seg, p, seglen);
		seg[seglen] = '\0';

		semi = strchr(seg, ';');
		if (!semi) {
			if (seg[0])
				copy_name(info->groups[0].name, seg);
		} else {
			char *name = semi + 1;
			unsigned int first, rest;
			int has_rest;

			*semi = '\0';
			if (seg[0] == '\0') {
				if (disc_info_append(info, name, 0, 0) < 0)
					return -1;
			} else if (parse_range_token(seg, &first, &rest, &has_rest) < 0) {
				copy_name(info->groups[0].name, name);
			} else if (first == 0) {
				copy_name(info->groups[0].name, name);
				info->disc_track_count = has_rest ? rest : 0;
			} else if (disc_info_append(info, name, first, rest) < 0) {
				return -1;
			}
		}
		if (!delim)
			break;
		p = delim + 2;
	}
	return 0;
}

static int append_text(char *out, size_t outsz, size_t *len, const char *text)
{
	int n = snprintf(out + *len, outsz - *len, "%s", text);

	if (n < 0 || (size_t)n >= outsz - *len)
		return -1;
	*len += (size_t)n;
	return 0;
}

/* Serializes exactly like the reference generator: an "0" prefix, then
 * "<start>[-<finish>];<name>//" per group (disc group has no range). */
int netmd_serialize_disc_info(const struct netmd_disc_info *info, char *out, size_t outsz)
{
	size_t len = 0;
	int i;
	char num[32];

	if (!info || !out || outsz == 0 || info->group_count < 1)
		return -1;
	out[0] = '\0';
	if (append_text(out, outsz, &len, "0") < 0)
		return -1;
	for (i = 0; i < info->group_count; i++) {
		const struct netmd_group *g = &info->groups[i];

		if (g->start > 0) {
			snprintf(num, sizeof(num), "%u", g->start);
			if (append_text(out, outsz, &len, num) < 0)
				return -1;
			if (g->finish != 0) {
				snprintf(num, sizeof(num), "-%u", g->finish);
				if (append_text(out, outsz, &len, num) < 0)
					return -1;
			}
		}
		if (append_text(out, outsz, &len, ";") < 0 ||
		    append_text(out, outsz, &len, g->name) < 0 ||
		    append_text(out, outsz, &len, "//") < 0)
			return -1;
	}
	return (int)len;
}

int netmd_disc_info_create_group(struct netmd_disc_info *info, const char *name)
{
	if (!info || !name)
		return -1;
	return disc_info_append(info, name, 0, 0);
}

int netmd_disc_info_delete_group(struct netmd_disc_info *info, int group)
{
	if (!info || group < 1 || group >= info->group_count)
		return -1;
	memmove(&info->groups[group], &info->groups[group + 1],
		(size_t)(info->group_count - group - 1) * sizeof(info->groups[0]));
	info->group_count--;
	return 0;
}

int netmd_disc_info_rename_group(struct netmd_disc_info *info, int group, const char *name)
{
	if (!info || !name || group < 0 || group >= info->group_count)
		return -1;
	copy_name(info->groups[group].name, name);
	return 0;
}

static unsigned int disc_info_total_tracks(const struct netmd_disc_info *info)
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

static void disc_info_build_owner(const struct netmd_disc_info *info, int *owner, unsigned int total)
{
	unsigned int pos;
	int i;

	for (pos = 0; pos <= total; pos++)
		owner[pos] = 0;
	for (i = 1; i < info->group_count; i++) {
		unsigned int s = info->groups[i].start;
		unsigned int f = info->groups[i].finish ? info->groups[i].finish : s;
		unsigned int t;

		for (t = s; t <= f && t <= total; t++)
			owner[t] = i;
	}
}

static void disc_info_rebuild_ranges(struct netmd_disc_info *info, const int *owner, unsigned int total)
{
	unsigned int pos;
	int i;

	for (i = 1; i < info->group_count; i++)
		info->groups[i].start = info->groups[i].finish = 0;
	for (pos = 1; pos <= total; pos++) {
		int g = owner[pos];

		if (g >= 1 && g < info->group_count) {
			if (info->groups[g].start == 0)
				info->groups[g].start = pos;
			info->groups[g].finish = pos;
		}
	}
}

int netmd_disc_info_put_track(struct netmd_disc_info *info, unsigned int track, int group)
{
	unsigned int total, pos_insert, i, target_pos;
	int *owner = NULL, *order = NULL, *new_owner = NULL;
	int ret = -1;

	if (!info || group < 0 || group >= info->group_count)
		return -1;
	total = disc_info_total_tracks(info);
	if (track < 1 || track > total || total > 4096)
		return -1;
	owner = malloc((total + 1) * sizeof(int));
	order = malloc(total * sizeof(int));
	new_owner = malloc((total + 1) * sizeof(int));
	if (!owner || !order || !new_owner)
		goto out;
	disc_info_build_owner(info, owner, total);
	for (i = 0; i < total; i++)
		order[i] = (int)i + 1;

	target_pos = group == 0 ? 1
		     : (info->groups[group].start ? info->groups[group].start : total + 1);
	memmove(&order[track - 1], &order[track], (total - track) * sizeof(int));
	pos_insert = track < target_pos ? target_pos - 2 : target_pos - 1;
	if (pos_insert > total - 1)
		pos_insert = total - 1;
	memmove(&order[pos_insert + 1], &order[pos_insert],
		(total - 1 - pos_insert) * sizeof(int));
	order[pos_insert] = (int)track;
	for (i = 1; i <= total; i++)
		new_owner[i] = order[i - 1] == (int)track ? group : owner[order[i - 1]];
	disc_info_rebuild_ranges(info, new_owner, total);
	ret = 0;
out:
	free(owner);
	free(order);
	free(new_owner);
	return ret;
}

int netmd_disc_info_move_group(struct netmd_disc_info *info, int group, unsigned int new_track)
{
	unsigned int total, i, block_len = 0, insert_at, n = 0;
	int *owner = NULL, *order = NULL, *new_owner = NULL, *block = NULL;
	int ret = -1;

	if (!info || group < 1 || group >= info->group_count || new_track < 1)
		return -1;
	if (info->groups[group].start == 0)
		return -1;
	total = disc_info_total_tracks(info);
	if (total == 0 || total > 4096)
		return -1;
	owner = malloc((total + 1) * sizeof(int));
	order = malloc(total * sizeof(int));
	new_owner = malloc((total + 1) * sizeof(int));
	block = malloc(total * sizeof(int));
	if (!owner || !order || !new_owner || !block)
		goto out;
	disc_info_build_owner(info, owner, total);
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
	for (i = 1; i <= total; i++)
		new_owner[i] = owner[order[i - 1]];
	disc_info_rebuild_ranges(info, new_owner, total);
	ret = 0;
out:
	free(owner);
	free(order);
	free(new_owner);
	free(block);
	return ret;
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
