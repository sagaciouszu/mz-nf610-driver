# netmd-gui implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A Kirigami/QML management app for the MZ-NF610 over libnetmd-core.

**Architecture:** A C++ backend QObject on the GUI thread talks to a DeviceWorker on a QThread. The worker owns the libnetmd context and device handle and runs every blocking call. QML binds to backend properties and calls backend invokables.

**Tech Stack:** Qt 6.12 Quick Controls (`org.kde.desktop` style), KF6 Kirigami, CMake, libgcrypt (already a core dependency).

**Spec:** `docs/gui-app-design.md`

## Global Constraints

- GUI code lives in `userspace/netmd-gui/`. No files under `docs/superpowers/`.
- All libnetmd calls run on the worker thread. The GUI thread never blocks on USB.
- The GUI is not part of the default `all` build. Top-level `make gui` builds it.
- Unslop rules apply to all new prose: sentence-case headings, no em dashes, no bold-label colons.

## Review Focus

- No device attached: the page shows a "No device" state and actions stay disabled.
- Recording in progress: transport and track actions stay disabled until it finishes or fails.
- Invalid WAV picked for recording: the backend reports the error and records nothing.
- Delete or move a track: the track list refreshes from the device after the operation.
- Wipe cancelled in the confirm dialog: no device call is made.

---

### Task 1: Record progress callback in libnetmd-core

**Files:**
- Modify: `userspace/libnetmd-core/netmd_secure.h`
- Modify: `userspace/libnetmd-core/netmd_core.c` (`secure_send_track`, `netmd_record_track_fmt`)

**Interfaces:**
- Produces: `typedef void (*netmd_progress_fn)(size_t done, size_t total, void *user);` and `int netmd_record_track_fmt_cb(dev, data, len, mono, title, track_out, wireformat, discformat, progress, user)`. Existing `netmd_record_track_fmt` forwards with a NULL callback.

- [ ] **Step 1:** Add the callback type and `_cb` declaration. Refactor the record implementation into `_cb`; the bulk loop calls progress after each chunk with bytes sent and the padded total.
- [ ] **Step 2:** Build libnetmd-core and netmd-ctl with `-Wall -Wextra -Werror`. Run `./tests/integration.sh`. Expected: pass.
- [ ] **Step 3:** Commit `feat: record progress callback for GUI progress reporting`.

### Task 2: GUI backend and worker

**Files:**
- Create: `userspace/netmd-gui/src/deviceworker.h`, `deviceworker.cpp`, `devicebackend.h`, `devicebackend.cpp`, `main.cpp`

**Interfaces:**
- Consumes: Task 1 callback; `netmd_context_init`, `netmd_open`, `netmd_device_list`, transport/title/group/record functions from `netmd_core.h`.
- Produces: `DeviceBackend` (QObject) with properties `deviceName`, `statusText`, `currentTrack`, `positionText`, `discTitle`, `capacityText`, `tracks` (QVariantList of maps with `number`, `title`, `timeText`), `busy`, `recordProgress`, `message`; invokables for refresh, transport, rename, move, delete, record, and wipe.

- [ ] **Step 1:** Write DeviceWorker with one slot per operation group, run on its own QThread via `moveToThread`. Signals carry plain values back to the backend.
- [ ] **Step 2:** Write DeviceBackend. It forwards QML calls to the worker by queued signals and updates properties from worker signals. A 5s timer requests status-only refreshes.
- [ ] **Step 3:** Write `main.cpp`. It sets `QT_QUICK_CONTROLS_STYLE=org.kde.desktop` before creating `QGuiApplication`, loads `qrc:/main.qml`, and supports `NETMD_GUI_SCREENSHOT=<path>` (grab the window after 2.5s, save PNG, quit) for headless verification.
- [ ] **Step 4:** Build with CMake. Expected: compiles warning-free (compile check only; QML arrives in Task 3, so the app may not run yet).

### Task 3: QML interface and packaging

**Files:**
- Create: `userspace/netmd-gui/qml/main.qml`, `userspace/netmd-gui/CMakeLists.txt`, `userspace/netmd-gui/netmd-gui.desktop`
- Modify: top-level `Makefile` (add `gui` target)

**Interfaces:**
- Consumes: DeviceBackend properties and invokables from Task 2.

- [ ] **Step 1:** Write `main.qml`: Kirigami.ApplicationWindow with one ScrollablePage. Header shows device/status/capacity. Transport row uses Kirigami actions with media icons. Track list delegates show title and time with rename/move/delete actions. Record section has a file dialog, title field, and progress bar. Wipe asks through a confirm dialog.
- [ ] **Step 2:** Write CMakeLists: `find_package(Qt6 Quick)`, `find_package(KF6 Kirigami)`, compile the libnetmd-core sources, link `libusb-1.0` and `libgcrypt` via pkg-config. Install the binary and desktop file.
- [ ] **Step 3:** Add the top-level `gui` target wrapping CMake configure and build.
- [ ] **Step 4:** Build. Run offscreen with the screenshot env var against the attached player. Expected: PNG saved, app exits 0, PNG shows the device and tracks (checked by file size and the debug log line).

### Task 4: Documentation and final verification

**Files:**
- Modify: `README.md` (GUI subsection under Quick start or its own short section)

- [ ] **Step 1:** Add a short GUI section: build command, launch command, feature list, download limitation note.
- [ ] **Step 2:** Run `./tests/integration.sh` and `make gui` from clean. Expected: pass, zero warnings.
- [ ] **Step 3:** Commit `feat: netmd-gui Kirigami application` and push.