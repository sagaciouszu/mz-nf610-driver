# Sony MZ-NF610 NetMD Linux driver suite

Linux drivers and userspace tools for the Sony MZ-NF610 NetMD MiniDisc recorder.

## Architecture

1. `include/netmd_uapi.h`. Ioctl commands and devinfo structures shared by kernel and userspace.
2. `kernel/netmd-raw/`. Character device `/dev/netmd-raw` for control transfers, bulk transfers, and raw frame access.
3. `kernel/netmd-sysfs/`. Sysfs controls at `/sys/class/netmd/netmd0/` for playback, titles, and track management.
4. `userspace/libnetmd-core/`. C library (`libnetmd-core.a` and `libnetmd-core.so`) over `libusb-1.0`. It covers enumeration, playback control, titles, disc groups, and secure track recording.
5. `userspace/netmd-ctl/`. Command-line tool for all of the above.
6. `udev/99-netmd.rules` and per-module `dkms.conf` files. Device permissions and DKMS builds for the kernel modules.

## Building

Prerequisites: `gcc`, `make`, kernel headers, `libusb-1.0-devel`, and `libgcrypt-devel`.

```bash
make all
./tests/integration.sh
```

The integration script builds everything and runs the unit and audit tests. It also prints the manual hardware steps.

## Hardware installation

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

## GUI

The Kirigami application in `userspace/netmd-gui/` manages the recorder with a graphical interface. Build it with:

```bash
make gui
userspace/netmd-gui/build/netmd-gui
```

It needs Qt 6 Quick and KF6 Kirigami at build time. The window shows device status and capacity, the track list with rename, move, and delete actions, disc groups, and a recording panel with progress. Design notes are in `docs/gui-app-design.md`.

## Documentation

- `docs/missing-functions.md` maps every reference function to this codebase and notes the gaps.
- `docs/netmd-sysfs-multi-unit.md` explains multi-unit device handling in the sysfs module.

## License

GPL-2.0-only. See `LICENSE`.