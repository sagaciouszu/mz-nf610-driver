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

	/* set disc title frame: 21-byte header + title, sizes at 16/20 */
	{
		unsigned char big[512];
		n = netmd_build_set_title(1, 0, "Hi", 2, 5, big, sizeof(big));
		expect_frame("set-disc-title", big, n, (const unsigned char[]){
			0x00, 0x18, 0x07, 0x02, 0x20, 0x18, 0x01, 0x00, 0x00, 0x30,
			0x00, 0x0a, 0x00, 0x50, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x05,
			0x48, 0x69 }, 23);
		/* set track title: track word at 7, mode byte 6 = 02 */
		n = netmd_build_set_title(0, 0x0102, "A", 1, 3, big, sizeof(big));
		expect_frame("set-track-title", big, n, (const unsigned char[]){
			0x00, 0x18, 0x07, 0x02, 0x20, 0x18, 0x02, 0x01, 0x02, 0x30,
			0x00, 0x0a, 0x00, 0x50, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x03,
			0x41 }, 22);
		assert(netmd_build_set_title(1, 0, "Hi", 2, 5, big, 22) < 0);
		assert(netmd_build_set_title(1, 0, "Hi", 256, 5, big, sizeof(big)) < 0);
	}

	/* set time: BCD track at 9-10, h/m/s/f at 11-14 */
	{
		struct netmd_time tm = {2, 34, 56, 78};
		n = netmd_build_set_time(123, &tm, buf);
		expect_frame("set-time", buf, n, (const unsigned char[]){
			0x00, 0x18, 0x50, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01,
			0x23, 0x02, 0x34, 0x56, 0x78 }, 15);
	}

	/* track info query: words at 7/9/11; reply data at offset 21 */
	{
		unsigned char rsp[64];
		unsigned char data[8];
		n = netmd_build_track_info_query(0x0102, 0x3080, 0x0700, buf);
		expect_frame("track-info-q", buf, n, (const unsigned char[]){
			0x00, 0x18, 0x06, 0x02, 0x20, 0x10, 0x01, 0x01, 0x02, 0x30,
			0x80, 0x07, 0x00, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00 }, 19);
		memset(rsp, 0, sizeof(rsp));
		rsp[19] = 0; rsp[20] = 3;
		memcpy(rsp + 21, "abc", 3);
		assert(netmd_parse_track_info(rsp, sizeof(rsp), data, sizeof(data)) == 3);
		assert(memcmp(data, "abc", 3) == 0);
		assert(netmd_parse_track_info(rsp, 20, data, sizeof(data)) < 0);
	}

	/* track flags query and parse (last reply byte) */
	{
		unsigned char rsp[32];
		unsigned int flags = 0;
		n = netmd_build_track_flags_query(0x0102, buf);
		expect_frame("track-flags-q", buf, n, (const unsigned char[]){
			0x00, 0x18, 0x06, 0x01, 0x20, 0x10, 0x01, 0x01, 0x02, 0xff,
			0x00, 0x00, 0x01, 0x00, 0x08 }, 15);
		memset(rsp, 0, sizeof(rsp));
		rsp[19] = 0x03;
		assert(netmd_parse_track_flags(rsp, 20, &flags) == 0 && flags == 0x03);
	}

	/* disc header model: parse, serialize (reference quirks included) */
	{
		struct netmd_disc_info info;
		char out[256];
		int len;

		assert(netmd_parse_disc_info("0-33;My Disc//1-3;Rock//4;Ballad//;Empty//", &info) == 0);
		assert(info.group_count == 4);
		assert(strcmp(info.groups[0].name, "My Disc") == 0);
		assert(info.disc_track_count == 33);
		assert(info.groups[1].start == 1 && info.groups[1].finish == 3);
		assert(strcmp(info.groups[1].name, "Rock") == 0);
		assert(info.groups[2].start == 4 && info.groups[2].finish == 4);
		assert(info.groups[3].start == 0 && info.groups[3].finish == 0);
		assert(strcmp(info.groups[3].name, "Empty") == 0);

		len = netmd_serialize_disc_info(&info, out, sizeof(out));
		assert(len > 0);
		/* single-track group serializes as a range, as in the reference */
		assert(strcmp(out, "0;My Disc//1-3;Rock//4-4;Ballad//;Empty//") == 0);

		/* untitled disc: empty title is one empty disc group */
		assert(netmd_parse_disc_info("", &info) == 0);
		assert(info.group_count == 1 && info.groups[0].name[0] == 0);

		/* group operations on the model */
		assert(netmd_parse_disc_info("0-3;D//1-2;A//3;B//", &info) == 0);
		assert(netmd_disc_info_create_group(&info, "New") == 0);
		assert(info.group_count == 4);
		assert(netmd_disc_info_rename_group(&info, 0, "Renamed") == 0);
		assert(strcmp(info.groups[0].name, "Renamed") == 0);
		assert(netmd_disc_info_delete_group(&info, 1) == 0);
		assert(info.group_count == 3 && strcmp(info.groups[1].name, "B") == 0);
		assert(netmd_disc_info_delete_group(&info, 0) < 0);
		assert(netmd_disc_info_rename_group(&info, 99, "x") < 0);

		/* serialize too-small buffer fails cleanly */
		assert(netmd_serialize_disc_info(&info, out, 4) < 0);
	}

	/* disc model: put track in another group renumbers ranges */
	{
		struct netmd_disc_info info;

		assert(netmd_parse_disc_info("0-6;D//1-3;A//4-6;B//", &info) == 0);
		assert(netmd_disc_info_put_track(&info, 2, 2) == 0);
		/* A lost track 2 (now 1-2), B gained it at its start (3-6) */
		assert(info.groups[1].start == 1 && info.groups[1].finish == 2);
		assert(info.groups[2].start == 3 && info.groups[2].finish == 6);
		assert(netmd_disc_info_put_track(&info, 99, 1) < 0);
		assert(netmd_disc_info_put_track(&info, 1, 99) < 0);
	}

	/* disc model: move group renumbers ranges */
	{
		struct netmd_disc_info info;

		assert(netmd_parse_disc_info("0-6;D//1-2;A//3-4;B//5-6;C//", &info) == 0);
		assert(netmd_disc_info_move_group(&info, 3, 1) == 0);
		assert(info.groups[1].start == 3 && info.groups[1].finish == 4);
		assert(info.groups[2].start == 5 && info.groups[2].finish == 6);
		assert(info.groups[3].start == 1 && info.groups[3].finish == 2);
		assert(netmd_disc_info_move_group(&info, 0, 1) < 0);
	}

	printf("test_frames: all assertions passed\n");
	return 0;
}
