#include <netmd_uapi.h>

_Static_assert(sizeof(struct netmd_devinfo) == 38, "devinfo layout");
_Static_assert(sizeof(struct netmd_ctrl_xfer) == 264, "ctrl_xfer layout");
_Static_assert(sizeof(struct netmd_bulk_xfer) == 4104, "bulk_xfer layout");

int main(void)
{
	return 0;
}
