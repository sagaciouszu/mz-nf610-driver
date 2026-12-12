# Sony MZ-NF610 NetMD Linux driver suite

![License](https://img.shields.io/github/license/sagaciouszu/mz-nf610-driver) ![Last commit](https://img.shields.io/github/last-commit/sagaciouszu/mz-nf610-driver) ![Code size](https://img.shields.io/github/languages/code-size/sagaciouszu/mz-nf610-driver) [![AUR](https://img.shields.io/aur/version/mz-nf610-dkms)](https://aur.archlinux.org/packages/mz-nf610-dkms)

Linux drivers and userspace tools for the Sony MZ-NF610 NetMD MiniDisc recorder. The graphical interface is [Discotek](https://github.com/sagaciouszu/discotek).

## Architecture

1. `include/netmd_uapi.h`. Ioctl commands and devinfo structures shared by kernel and userspace.
2. `kernel/netmd-raw/`. Character device `/dev/netmd-raw` for control transfers, bulk transfers, and raw frame access.
3. `kernel/netmd-sysfs/`. Sysfs controls at `/sys/class/netmd/netmd0/` for playback, titles, and track management.
4. `userspace/libnetmd-core/`. C library (`libnetmd-core.a` and `libnetmd-core.so`) over `libusb-1.0`. It covers enumeration, playback control, titles, disc groups, and secure track recording.
5. `userspace/netmd-ctl/`. Command-line tool for all of the above.
6. `udev/99-netmd.rules` and per-module `dkms.conf` files. Device permissions and DKMS builds for the kernel modules.

## Building

### Requirements

You need a C compiler, `make`, kernel headers for the running kernel, and the libusb and libgcrypt development files. At runtime the tools link against `libusb-1.0.so.0` and `libgcrypt.so.20`.

| Distro family | Install command |
|---|---|
| Arch | `sudo pacman -S base-devel linux-headers libusb libgcrypt` |
| Debian and Ubuntu | `sudo apt install build-essential libusb-1.0-0-dev libgcrypt20-dev linux-headers-$(uname -r)` |
| Fedora | `sudo dnf install gcc make kernel-devel libusb1-devel libgcrypt-devel` |

Kernel headers must match the running kernel. On Arch derivatives the package name follows your kernel, for example `linux-omarchy-headers` or `linux-zen-headers`. DKMS is optional and only needed for automatic rebuilds by the configs in `kernel/*/dkms.conf`.

```bash
make all
./tests/integration.sh
```

The integration script builds everything and runs the unit and audit tests. It also prints the manual hardware steps.

## Hardware installation

### Arch Linux (AUR)

Install the [`mz-nf610-dkms`](https://aur.archlinux.org/packages/mz-nf610-dkms) AUR package (DKMS kernel modules, `netmd-ctl`, library, and udev rules):

```bash
yay -S mz-nf610-dkms
```

### Manual installation (any distro)

Copy the udev rules first. `netmd-ctl` then runs without root.

```bash
sudo cp udev/99-netmd.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules && sudo udevadm trigger
```

Load one kernel module at a time. Only one driver can claim the interface.

```bash
sudo insmod kernel/netmd-raw/netmd_raw.ko
sudo rmmod netmd_raw
sudo insmod kernel/netmd-sysfs/netmd_sysfs.ko
cat /sys/class/netmd/netmd0/disc_title
cat /sys/class/netmd/netmd0/current_track
echo play | sudo tee /sys/class/netmd/netmd0/control
echo stop | sudo tee /sys/class/netmd/netmd0/control
```

Install everything system-wide with `sudo make install`. DKMS configs in `kernel/netmd-raw/dkms.conf` and `kernel/netmd-sysfs/dkms.conf` build the modules for new kernels.

### Troubleshooting: `LIBUSB_ERROR_ACCESS`

If `netmd-ctl` fails with `cannot open device 0 (LIBUSB_ERROR_ACCESS)` while `netmd-ctl list` still shows the device (`054c:00c9`), the USB device node almost certainly lacks write permission for your user: libusb reports `errno=13` and requires write access to `/dev/bus/usb/…` nodes. Check with `ls -l /dev/bus/usb/001/NNN` — a node showing `crw-rw-r--` (mode 0664, others read-only) means the udev rule above was never installed on this machine. Install it, reload udev, and replug the player (bus/device numbers change on replug):

```bash
sudo cp udev/99-netmd.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules && sudo udevadm trigger
# replug the MZ-NF610 USB cable, then verify the node is mode 0666:
ls -l /dev/bus/usb/001/
```

As a one-off until you replug, `sudo chmod 666 /dev/bus/usb/001/NNN` works. Users of the AUR package are unaffected: it installs the rule for you.

## Quick start

```bash
# List devices and inspect the first one
userspace/netmd-ctl/netmd-ctl list
userspace/netmd-ctl/netmd-ctl info

# Status, titles, and disc information
userspace/netmd-ctl/netmd-ctl status
userspace/netmd-ctl/netmd-ctl disc-title
userspace/netmd-ctl/netmd-ctl track-title 1
userspace/netmd-ctl/netmd-ctl track-time 1
userspace/netmd-ctl/netmd-ctl capacity
userspace/netmd-ctl/netmd-ctl disc-info

# Playback
userspace/netmd-ctl/netmd-ctl play
userspace/netmd-ctl/netmd-ctl pause
userspace/netmd-ctl/netmd-ctl stop
userspace/netmd-ctl/netmd-ctl next
userspace/netmd-ctl/netmd-ctl prev
userspace/netmd-ctl/netmd-ctl restart
userspace/netmd-ctl/netmd-ctl goto 3
userspace/netmd-ctl/netmd-ctl goto-time 3 1:02:03
userspace/netmd-ctl/netmd-ctl ff
userspace/netmd-ctl/netmd-ctl rew

# Track and disc management
userspace/netmd-ctl/netmd-ctl rename-track 1 "New Title"
userspace/netmd-ctl/netmd-ctl rename-disc "New Disc Title"
userspace/netmd-ctl/netmd-ctl move-track 3 1
userspace/netmd-ctl/netmd-ctl delete-track 2
userspace/netmd-ctl/netmd-ctl group-add "My Group"
userspace/netmd-ctl/netmd-ctl group-put 1 1
userspace/netmd-ctl/netmd-ctl wipe --yes

# Recording
userspace/netmd-ctl/netmd-ctl record song.wav
userspace/netmd-ctl/netmd-ctl record song.wav "Song Title"
```

`wipe` deletes every track and requires `--yes`.

Downloading tracks (`netmd-ctl download`) is implemented per the reference protocol. The MZ-NF610 firmware answers the receive command with NOT_IMPLEMENTED, so downloads do not work on this model. See `docs/missing-functions.md`.

## File formats

`netmd-ctl record` accepts two WAV kinds:

| Input | Wire format | Disc format |
|---|---|---|
| PCM WAV, 44.1kHz, 16-bit, stereo | PCM | SP stereo |
| PCM WAV, 44.1kHz, 16-bit, mono | PCM | SP mono |
| ATRAC3 WAV, block size 192 | LP2 | LP2 |
| ATRAC3 WAV, block size 96 | LP4 | LP4 |

WAV samples are little-endian. PCM recording byte-swaps each sample internally. ATRAC3 frames pass through unchanged. The WAV parser finds the `data` chunk and rejects anything that is not 44.1kHz. MP3 and FLAC files need conversion first, for example with ffmpeg.


## Documentation

- `docs/missing-functions.md` maps every reference function to this codebase and notes the gaps.
- `docs/netmd-sysfs-multi-unit.md` explains multi-unit device handling in the sysfs module.

## License

GPL-2.0-only. See `LICENSE`.