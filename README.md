# Sony MZ-NF610 NetMD Linux Driver Suite

Linux driver ecosystem for the Sony MZ-NF610 NetMD MiniDisc recorder (USB ID `054c:00c9`).

## Architecture

1. **UAPI Header** (`include/netmd_uapi.h`): Shared layout for ioctl commands and devinfo structures.
2. **Raw Kernel Module** (`kernel/netmd-raw/`): Character device (`/dev/netmd-raw`) for direct control transfers, bulk I/O, and raw frame access.
3. **Sysfs Kernel Module** (`kernel/netmd-sysfs/`): High-level sysfs driver (`/sys/class/netmd/netmd0/`) with embedded protocol engine for transport controls (`play`, `pause`, `stop`, `next`, `prev`, `restart`, `goto`) and disc status.
4. **Core Library** (`userspace/libnetmd-core/`): Native C library (`libnetmd-core.a` / `.so`) providing clean C APIs over `libusb-1.0` for enumeration, transport commands, status parsing, and raw frame exchanges.
5. **CLI Control Tool** (`userspace/netmd-ctl/`): Command-line utility to query status, inspect titles, control playback, and execute raw frame transfers.
6. **udev Rules & DKMS** (`udev/`, `kernel/*/`): Hotplug permissions and DKMS build scripts for persistent out-of-tree kernel module management.

## Building

Prerequisites: `gcc`, `make`, kernel headers, `libusb-1.0-devel`, `libgcrypt-devel`.

Recording (`netmd-ctl record`) accepts 44.1kHz 16-bit PCM WAV (stereo/mono) and pre-encoded ATRAC3 WAV (LP2/LP4).

```bash
make all
```

To test without installation:

```bash
./tests/integration.sh
```

## Quick Start (Userspace CLI)

```bash
# List connected NetMD devices
./userspace/netmd-ctl/netmd-ctl list

# Inspect recorder info
./userspace/netmd-ctl/netmd-ctl info

# Query operating status and position
./userspace/netmd-ctl/netmd-ctl status

# Transport controls
./userspace/netmd-ctl/netmd-ctl play
./userspace/netmd-ctl/netmd-ctl pause
./userspace/netmd-ctl/netmd-ctl stop
./userspace/netmd-ctl/netmd-ctl next
./userspace/netmd-ctl/netmd-ctl goto 3

# Titles
./userspace/netmd-ctl/netmd-ctl disc-title
./userspace/netmd-ctl/netmd-ctl track-count
./userspace/netmd-ctl/netmd-ctl track-title 1
```

## Hardware Installation (Root Required)

Copy udev rules to allow unprivileged access:

```bash
sudo cp udev/99-netmd.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules && sudo udevadm trigger
```

Load kernel modules:

```bash
sudo insmod kernel/netmd-raw/netmd_raw.ko
# unload netmd-raw before loading netmd-sysfs; only one driver claims
# the interface at a time
sudo rmmod netmd_raw
sudo insmod kernel/netmd-sysfs/netmd_sysfs.ko
```

Use sysfs controls:

```bash
cat /sys/class/netmd/netmd0/disc_title
cat /sys/class/netmd/netmd0/status
echo play | sudo tee /sys/class/netmd/netmd0/control
echo stop | sudo tee /sys/class/netmd/netmd0/control
```

Install system-wide:

```bash
sudo make install
```

## License

GPL-2.0-only
