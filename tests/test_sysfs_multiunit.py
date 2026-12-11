#!/usr/bin/env python3
"""Static regression test: /dev/netmdN open must resolve by minor, not global first device.
Kernel module cannot run unprivileged without hardware, so this checks the
source invariants that implement per-unit lookup (see docs/netmd-sysfs-multi-unit.md).
"""
import pathlib, sys
src = pathlib.Path(__file__).resolve().parent.parent.joinpath("kernel/netmd-sysfs/netmd_sysfs.c").read_text()
checks = {
    "no single global first-device pointer": "netmd_first_dev" not in src,
    "open resolves by inode minor": "iminor(inode)" in src,
    "device registry list exists": "netmd_dev_list" in src and "list_head" in src,
    "probe registers device after misc_register": src.find("list_add") > src.find("misc_register(&dev->misc)"),
    "disconnect unregisters device": "list_del" in src,
}
failed=[k for k,v in checks.items() if not v]
for k,v in checks.items(): print(("PASS " if v else "FAIL ")+k)
if failed:
    print("test_sysfs_multiunit: FAILED:", ", ".join(failed)); sys.exit(1)
print("test_sysfs_multiunit: all checks passed")
