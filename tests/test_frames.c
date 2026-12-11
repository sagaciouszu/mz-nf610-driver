#include <assert.h>
#include <string.h>
#include <stdio.h>

#include "netmd_frames.h"

static void expect_frame(const char *what, const unsigned char *got, int got_len,
			 const unsigned char *want, int want_len)
{
	assert(got_len == want_len);
	assert(memcmp(got, want, want_len) == 0);
	(void)what;
}

int main(void)
{
	unsigned char buf[64];
	char title[128];
	struct netmd_status st;
	int n;

	/* play */
	n = netmd_build_playback(NETMD_PLAY_PLAY, buf);
	expect_frame("play", buf, n, (const unsigned char[]){
		0x00, 0x18, 0xc3, 0xff, 0x75, 0x00, 0x00, 0x00 }, 8);

	/* pause */
	n = netmd_build_playback(NETMD_PLAY_PAUSE, buf);
	expect_frame("pause", buf, n, (const unsigned char[]){
		0x00, 0x18, 0xc3, 0xff, 0x7d, 0x00, 0x00, 0x00 }, 8);

	/* stop */
	n = netmd_build_stop(buf);
	expect_frame("stop", buf, n, (const unsigned char[]){
		0x00, 0x18, 0xc5, 0xff, 0x00, 0x00, 0x00, 0x00 }, 8);

	/* track change */
	n = netmd_build_change_track(NETMD_TRACK_NEXT, buf);
	expect_frame("next", buf, n, (const unsigned char[]){
		0x00, 0x18, 0x50, 0xff, 0x10, 0x00, 0x00, 0x00, 0x00, 0x80, 0x01 }, 11);
	n = netmd_build_change_track(NETMD_TRACK_PREV, buf);
	expect_frame("prev", buf, n, (const unsigned char[]){
		0x00, 0x18, 0x50, 0xff, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02 }, 11);
	n = netmd_build_change_track(NETMD_TRACK_RESTART, buf);
	expect_frame("restart", buf, n, (const unsigned char[]){
		0x00, 0x18, 0x50, 0xff, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01 }, 11);

	/* goto */
	n = netmd_build_goto(5, buf);
	expect_frame("goto", buf, n, (const unsigned char[]){
		0x00, 0x18, 0x50, 0xff, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05 }, 11);
	assert(netmd_build_goto(256, buf) < 0);

	/* status query, 28 bytes verbatim */
	n = netmd_build_status_query(buf);
	expect_frame("status", buf, n, (const unsigned char[]){
		0x00, 0x18, 0x09, 0x80, 0x01, 0x04, 0x30, 0x88, 0x02, 0x00,
		0x30, 0x88, 0x05, 0x00, 0x30, 0x00, 0x03, 0x00, 0x30, 0x00,
		0x02, 0x00, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00 }, 28);

	/* disc title query, 19 bytes verbatim */
	n = netmd_build_disc_title_query(buf);
	expect_frame("disctitle", buf, n, (const unsigned char[]){
		0x00, 0x18, 0x06, 0x02, 0x20, 0x18, 0x01, 0x00, 0x00, 0x30,
		0x00, 0x0a, 0x00, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00 }, 19);

	/* track title query, word at offset 7 */
	n = netmd_build_track_title_query(0x0102, buf);
	expect_frame("tracktitle", buf, n, (const unsigned char[]){
		0x00, 0x18, 0x06, 0x02, 0x20, 0x18, 0x02, 0x01, 0x02, 0x30,
		0x00, 0x0a, 0x00, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00 }, 19);

	/* parse status: real MZ-NF610 reply shape (verified on hardware):
	 * first byte 0x09, track two-byte BCD at 35-36, timecode at 37-40,
	 * no operating-status field */
	{
		unsigned char rsp[64];
		memset(rsp, 0xaa, sizeof(rsp));
		rsp[0] = 0x09;
		rsp[35] = 0x00; rsp[36] = 0x03;
		rsp[37] = 0x01; rsp[38] = 0x23; rsp[39] = 0x45; rsp[40] = 0x07;
		n = netmd_parse_status(rsp, sizeof(rsp), &st);
		assert(n == 0);
		assert(st.operating_status == 0);
		assert(strcmp(netmd_status_name(st.operating_status), "unknown") == 0);
		assert(st.track == 3);
		assert(st.hour == 1 && st.minute == 23 && st.second == 45 && st.frame == 7);
	}

	/* parse status: short reply is an error */
	{
		unsigned char short_rsp[30] = { 0x09 };
		assert(netmd_parse_status(short_rsp, sizeof(short_rsp), &st) < 0);
	}

	/* parse title: text starts at offset 25 */
	{
		/* the recv length ends where the title ends, as on a real device */
		unsigned char rsp[64];
		memset(rsp, 0xaa, sizeof(rsp));
		rsp[0] = 0x09;
		memcpy(rsp + 25, "0-23;Music//", 12);
		n = netmd_parse_title(rsp, 25 + 12, title, sizeof(title));
		assert(n == 12);
		assert(strcmp(title, "0-23;Music//") == 0);
		/* truncated output is nul terminated, never overruns */
		n = netmd_parse_title(rsp, 25 + 12, title, 5);
		assert(n == 4 && strcmp(title, "0-23") == 0);
		/* empty title: reply ends exactly at offset 25 */
		n = netmd_parse_title(rsp, 25, title, sizeof(title));
		assert(n == 0 && strcmp(title, "") == 0);
	}

	/* track count from the disc header token */
	assert(netmd_parse_track_count("0-23;Music//") == 23);
	assert(netmd_parse_track_count("0-0;Y//") == 0);
	assert(netmd_parse_track_count("0;X//") == 0);
	assert(netmd_parse_track_count("0;X//A//B//") == 2);
	assert(netmd_parse_track_count("0-9999999999;X//") == 0);
	assert(netmd_parse_track_count("") < 0);
	assert(netmd_parse_track_count("garbage") < 0);

	/* delete track: word at offset 9 */
	n = netmd_build_delete_track(0x0102, buf);
	expect_frame("delete-track", buf, n, (const unsigned char[]){
		0x00, 0x18, 0x40, 0xff, 0x01, 0x00, 0x20, 0x10, 0x01, 0x01, 0x02 }, 11);

	/* set playmode: word at offset 10 */
	n = netmd_build_set_playmode(0x0304, buf);
	expect_frame("playmode", buf, n, (const unsigned char[]){
		0x00, 0x18, 0xd1, 0xff, 0x01, 0x00, 0x00, 0x00, 0x88, 0x08, 0x03, 0x04, 0x00 }, 13);

	/* move track: words at offsets 9 and 14 */
	n = netmd_build_move_track(0x0102, 0x0304, buf);
	expect_frame("move-track", buf, n, (const unsigned char[]){
		0x00, 0x18, 0x43, 0xff, 0x00, 0x00, 0x20, 0x10, 0x01, 0x01, 0x02,
		0x20, 0x10, 0x01, 0x03, 0x04 }, 16);

	/* TOC cache / sync differ only at offset 6 */
	n = netmd_build_cache_toc(buf);
	expect_frame("cache-toc", buf, n, (const unsigned char[]){
		0x00, 0x18, 0x08, 0x10, 0x18, 0x02, 0x03, 0x00 }, 8);
	n = netmd_build_sync_toc(buf);
	expect_frame("sync-toc", buf, n, (const unsigned char[]){
		0x00, 0x18, 0x08, 0x10, 0x18, 0x02, 0x00, 0x00 }, 8);

	/* disc capacity query, 17 bytes verbatim */
	n = netmd_build_disc_capacity_query(buf);
	expect_frame("capacity", buf, n, (const unsigned char[]){
		0x00, 0x18, 0x06, 0x02, 0x10, 0x10, 0x00, 0x30, 0x80, 0x03,
		0x00, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00 }, 17);

	/* track time query, word at offset 7 */
	n = netmd_build_track_time_query(0x0102, buf);
	expect_frame("track-time", buf, n, (const unsigned char[]){
		0x00, 0x18, 0x06, 0x02, 0x20, 0x10, 0x01, 0x01, 0x02, 0x30,
		0x00, 0x01, 0x00, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00 }, 19);

	/* parse disc capacity: times at 27, 34, 41 (hour two-byte BCD) */
	{
		struct netmd_disc_capacity cap;
		unsigned char rsp[64];
		memset(rsp, 0, sizeof(rsp));
		rsp[27] = 0x01; rsp[28] = 0x02; rsp[29] = 0x03; rsp[30] = 0x04; rsp[31] = 0x05;
		rsp[34] = 0x00; rsp[35] = 0x74; rsp[36] = 0x05; rsp[37] = 0x06; rsp[38] = 0x07;
		rsp[41] = 0x00; rsp[42] = 0x00; rsp[43] = 0x59; rsp[44] = 0x08; rsp[45] = 0x09;
		assert(netmd_parse_disc_capacity(rsp, sizeof(rsp), &cap) == 0);
		assert(cap.recorded.hour == 102 && cap.recorded.minute == 3 &&
		       cap.recorded.second == 4 && cap.recorded.frame == 5);
		assert(cap.total.hour == 74 && cap.total.minute == 5 &&
		       cap.total.second == 6 && cap.total.frame == 7);
		assert(cap.available.hour == 0 && cap.available.minute == 59 &&
		       cap.available.second == 8 && cap.available.frame == 9);
		assert(netmd_parse_disc_capacity(rsp, 45, &cap) < 0);
	}

	/* parse track time: minute/second/tenth BCD at 28/29/30 */
	{
		struct netmd_track_time tt;
		unsigned char rsp[64];
		memset(rsp, 0, sizeof(rsp));
		rsp[28] = 0x03; rsp[29] = 0x45; rsp[30] = 0x07;
		assert(netmd_parse_track_time(rsp, sizeof(rsp), &tt) == 0);
		assert(tt.minute == 3 && tt.second == 45 && tt.tenth == 7);
		assert(netmd_parse_track_time(rsp, 30, &tt) < 0);
	}

	printf("test_frames: all assertions passed\n");
	return 0;
}
