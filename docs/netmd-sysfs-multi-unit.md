# Design notes for multi-unit open in netmd-sysfs

## Problem

`netmd-sysfs` supports up to 32 instances (`netmd0`, `netmd1`, ...), each with
its own misc device (`/dev/netmdN`) and sysfs class device
(`/sys/class/netmd/netmdN/`). The sysfs attributes were always per-device
(they read `dev_get_drvdata`), but `open()` on the misc device resolved to a
single global, `netmd_first_dev`: the first unit probed.

Consequences:

- Opening `/dev/netmd1` returned unit 0's device.
- Disconnecting unit 0 cleared the global, after which unit 1 could not be
  opened at all (`-ENODEV`), even though it was still attached.

## Design

A small registry replaces the global pointer:

- `struct netmd_sysfs_dev` gains a `list_head node`.
- All live devices sit on `netmd_dev_list`, guarded by
  `netmd_state_mutex`.
- `probe()` adds the device to the list immediately after
  `misc_register()` (the misc minor is assigned by then) and removes it again
  on the class-device error path.
- `disconnect()` removes the device from the list under the mutex before
  `misc_deregister()` and the final `kref_put()`.
- `open()` takes the misc minor from `iminor(inode)` and finds the matching
  device in the list, then takes a kref under the same mutex. Because
  disconnect removes the entry under the mutex before dropping its kref, an
  open either finds the device and pins it, or does not find it and fails
  with `-ENODEV`. There is no window where open can return a freed device.

Keying by misc minor (rather than by the `netmdN` index) is deliberate: the
minor is what the VFS hands `open()`, so resolution does not depend on
parsing names. The `netmdN` index and the misc minor are independent number
spaces; only the minor identifies the opened device node.

## What this does and does not change

- `open()` currently does no I/O. It validates the unit and pins it for the
  lifetime of the file. The fix makes that validation per-unit.
- Sysfs attributes already resolved per-device and are unchanged.
- `netmd-raw` is unchanged: it still allows a single instance and returns
  `-EBUSY` for a second probe. Multi-unit support there would need the same
  registry treatment in `netmd_raw_open()` plus per-device misc names
  (currently all units would register as `/dev/netmd-raw`).

## Verification needs

Static checks (`tests/test_sysfs_multiunit.py`) cover the source invariants:
no global first-device pointer, minor-keyed lookup, list add after
`misc_register()`, list delete on disconnect and on probe error.

Still needs hardware (two MZ-NF610 units, root):

1. Load the module with both units attached; expect `netmd0` and `netmd1`.
2. `cat /sys/class/netmd/netmd0/disc_title` and the `netmd1` equivalent must
   return each unit's own disc.
3. Unplug unit 0; confirm `netmd1` sysfs reads still work and
   `cat /dev/netmd1` open no longer fails.
4. Confirm no kernel warnings (`dmesg`) from list operations, in particular
   no `list_del` of an uninitialized node on probe failure paths.
