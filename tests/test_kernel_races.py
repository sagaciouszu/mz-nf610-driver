#!/usr/bin/env python3
"""Static invariants for kernel race fixes (F6/F7 from the audit).
Modules cannot load unprivileged here, so check the source patterns that
implement atomic reservation and lock-correct disconnected reads.
"""
import pathlib, sys
root = pathlib.Path(__file__).resolve().parent.parent
raw = (root/"kernel/netmd-raw/netmd_raw.c").read_text()
sysfs = (root/"kernel/netmd-sysfs/netmd_sysfs.c").read_text()

def between(src, start, end):
    i = src.index(start); j = src.index(end, i); return src[i:j]

raw_probe = between(raw, "static int netmd_raw_probe", "static void netmd_raw_disconnect")
raw_open = between(raw, "static int netmd_raw_open", "static int netmd_raw_release")
sysfs_open = between(sysfs, "static int netmd_sysfs_open(struct inode *inode, struct file *file)\n{", "static int netmd_sysfs_release")
checks = {
  "raw probe reserves g_dev atomically with the EBUSY check": (
      "g_dev = dev" in raw_probe and
      raw_probe.index("if (g_dev)") < raw_probe.index("g_dev = dev") <
      raw_probe.index("misc_register") and
      "kzalloc" not in raw_probe[raw_probe.index("if (g_dev)"):raw_probe.index("g_dev = dev")]),
  "raw disconnect clears g_dev conditionally": "if (g_dev == dev)" in between(raw, "static void netmd_raw_disconnect", "netmd_raw_id_table"),
  "raw open rechecks disconnected under io_mutex after pinning": (
      "disconnected" in raw_open and "io_mutex" in raw_open and
      raw_open.index("kref_get") < raw_open.index("disconnected")),
  "sysfs exch uses heap buffers for USB DMA (no stack transfers)": (
      "kmalloc" in between(sysfs, "static int netmd_exch", "static int netmd_build_goto") and
      "kmalloc" in between(sysfs, "static int netmd_recv_msg", "netmd_exch")),
  "move_track same-position guard present (kernel)": "start == finish" in sysfs,
  "sysfs open rechecks disconnected under dev lock after pinning": (
      "disconnected" in sysfs_open and "&dev->lock" in sysfs_open and
      sysfs_open.index("kref_get") < sysfs_open.index("disconnected")),
}
failed=[k for k,v in checks.items() if not v]
for k,v in checks.items(): print(("PASS " if v else "FAIL ")+k)
if failed:
    print("test_kernel_races: FAILED:", ", ".join(failed)); sys.exit(1)
print("test_kernel_races: all checks passed")
