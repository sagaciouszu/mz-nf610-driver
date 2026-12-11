#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "netmd_core.h"

int main(void)
{
	struct netmd_context *ctx = NULL;
	struct netmd_dev_handle *dev = NULL;
	struct netmd_device_info infos[4];
	struct netmd_status st;
	unsigned char rsp[8] = {0};
	int ret;

	/* NULL/out-of-range guards must fail cleanly, never dereference */
	assert(netmd_context_init(NULL) < 0);
	assert(netmd_device_list(NULL, infos, 4) < 0);
	assert(netmd_exchange(NULL, rsp, 1, rsp, sizeof(rsp)) < 0);
	netmd_close(NULL);
	assert(netmd_get_status(NULL, NULL) < 0);
	assert(netmd_play(NULL) < 0);
	assert(netmd_goto(NULL, 300) < 0);
	assert(netmd_open(NULL, 0, &dev) < 0);
	assert(dev == NULL);

	ret = netmd_context_init(&ctx);
	assert(ret == 0 && ctx != NULL);
	assert(netmd_device_list(ctx, NULL, 4) < 0);
	assert(netmd_open(ctx, 0, NULL) < 0);
	assert(netmd_open(ctx, 99, &dev) < 0);
	assert(dev == NULL);
	netmd_context_deinit(ctx);
	netmd_context_deinit(NULL);
	(void)st;
	printf("test_api_guards: all assertions passed\n");
	return 0;
}
