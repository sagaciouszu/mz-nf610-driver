/* pulls in the CLI translation unit to test its static parsers */
#define main netmd_ctl_main
#include "netmd_ctl.c"
#undef main

#include <assert.h>
#include <stdio.h>

int main(void)
{
	unsigned char out[64];
	size_t n;
	unsigned track;

	assert(parse_hex("0018", out, sizeof(out), &n) == 0 && n == 2 &&
	       out[0] == 0x00 && out[1] == 0x18);
	assert(parse_hex("00 18", out, sizeof(out), &n) == 0 && n == 2);
	assert(parse_hex("", out, sizeof(out), &n) < 0);
	assert(parse_hex(" ", out, sizeof(out), &n) < 0);
	assert(parse_hex("0", out, sizeof(out), &n) < 0);
	assert(parse_hex("zz", out, sizeof(out), &n) < 0);

	assert(parse_track_arg("3", 255, &track) == 0 && track == 3);
	assert(parse_track_arg("256", 255, &track) < 0);
	assert(parse_track_arg("-1", 255, &track) < 0);
	assert(parse_track_arg("3x", 255, &track) < 0);
	assert(parse_track_arg("", 255, &track) < 0);
	printf("test_cli_parse: all assertions passed\n");
	return 0;
}
