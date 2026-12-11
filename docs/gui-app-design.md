# netmd-gui design

## Intent

A graphical management app for the MZ-NF610 over USB, built on the
libnetmd-core library. It should look and behave like a KDE application.

## Approach chosen

Kirigami (KF6) with Qt Quick Controls `org.kde.desktop` style. Kirigami is
the framework behind Elisa and Discover, so it gives the correct KDE look
on any desktop and the exact look inside KDE. The Breeze widget style is
not installed on the development machine, so Widgets would fall back to a
generic style here.

## Layout

One Kirigami page in a single window:

- Header section: device name, disc title, operating status, current
  track, position, and disc capacity.
- Transport actions: previous, play/pause, stop, next, restart,
  fast-forward, rewind.
- Track list: one row per track with title and length. Per-track actions
  for rename, move up/down, and delete.
- Disc section: disc title rename, group list with create/rename/delete,
  and wipe behind a confirmation dialog.
- Record section: WAV file picker, optional title field, progress bar,
  and the recorded track number on completion.

## Structure

- `userspace/netmd-gui/CMakeLists.txt` builds the app. It compiles the
  libnetmd-core sources directly and links `libusb-1.0` and `libgcrypt`.
- `src/devicebackend.*` is the QML-facing QObject. It owns properties and
  forwards user actions as queued signals.
- `src/deviceworker.*` lives on a worker thread. It owns the libnetmd
  context and device handle and runs every blocking call there.
- `qml/main.qml` is the whole interface. `main.cpp` sets the controls
  style before creating the application.

Track data moves between threads as `QVariantList` values. The backend
publishes `deviceName`, `statusText`, `currentTrack`, `positionText`,
`discTitle`, `capacityText`, `tracks`, `recording`, and `recordProgress`.

## Library change

Recording needs progress reporting for the progress bar.
`netmd_record_track_fmt` gains a callback variant. The bulk loop reports
bytes sent against the padded total. Existing callers keep working.

## Build and install

Top-level `make gui` runs CMake and builds into
`userspace/netmd-gui/build`. The GUI is not part of the default `all`
target because Qt and KF6 are optional dependencies. CMake installs the
binary and `netmd-gui.desktop`.

## Verification

Warning-free build. Offscreen launch with a window grab proves the app
starts and renders against the attached player. The existing test suite
must keep passing.