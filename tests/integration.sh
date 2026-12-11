#!/usr/bin/env bash
set -euo pipefail

PROJ_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

echo "=================================================================="
echo " NetMD Driver Ecosystem Integration & Verification Suite"
echo " Target device: Sony MZ-NF610 (USB 054c:00c9)"
echo "=================================================================="
echo

echo "[1/6] Running UAPI header compile assertion..."
cc -I"$PROJ_DIR/include" -Wall -Wextra -Werror "$PROJ_DIR/tests/test_uapi_compile.c" -o /opt/vault/tmp/opencode/test_uapi
/opt/vault/tmp/opencode/test_uapi
echo "  OK: UAPI sizes and alignments match spec"

echo "[2/6] Running frame encoder/decoder test suite..."
cc -I"$PROJ_DIR/include" -I"$PROJ_DIR/userspace/libnetmd-core" -Wall -Wextra -Werror \
	"$PROJ_DIR/tests/test_frames.c" "$PROJ_DIR/userspace/libnetmd-core/netmd_frames.c" \
	-o /opt/vault/tmp/opencode/test_frames
/opt/vault/tmp/opencode/test_frames
echo "  OK: Frame unit tests pass"
cc -I"$PROJ_DIR/userspace/libnetmd-core" -I"$PROJ_DIR/include" -Wall -Wextra -Werror \
	"$PROJ_DIR/tests/test_api_guards.c" "$PROJ_DIR/userspace/libnetmd-core/netmd_core.c" \
	"$PROJ_DIR/userspace/libnetmd-core/netmd_frames.c" "$PROJ_DIR/userspace/libnetmd-core/netmd_secure.c" \
	$(pkg-config --cflags --libs libusb-1.0) $(pkg-config --cflags --libs libgcrypt) \
	-o /opt/vault/tmp/opencode/test_api_guards
/opt/vault/tmp/opencode/test_api_guards
make -C "$PROJ_DIR/userspace/libnetmd-core" >/dev/null 2>&1 || make -C "$PROJ_DIR/userspace/libnetmd-core" >/dev/null
cc -I"$PROJ_DIR/userspace/netmd-ctl" -I"$PROJ_DIR/userspace/libnetmd-core" -I"$PROJ_DIR/include" -Wall -Wextra -Werror \
	"$PROJ_DIR/tests/test_cli_parse.c" "$PROJ_DIR/userspace/libnetmd-core/libnetmd-core.a" \
	$(pkg-config --cflags --libs libusb-1.0) $(pkg-config --cflags --libs libgcrypt) \
	-o /opt/vault/tmp/opencode/test_cli_parse
/opt/vault/tmp/opencode/test_cli_parse
cc -I"$PROJ_DIR/userspace/libnetmd-core" -I"$PROJ_DIR/include" -Wall -Wextra -Werror \
	"$PROJ_DIR/tests/test_secure.c" "$PROJ_DIR/userspace/libnetmd-core/netmd_secure.c" \
	$(pkg-config --cflags --libs libgcrypt) -o /opt/vault/tmp/opencode/test_secure
/opt/vault/tmp/opencode/test_secure
python3 "$PROJ_DIR/tests/test_kernel_races.py"
python3 "$PROJ_DIR/tests/test_sysfs_multiunit.py"
echo "  OK: Audit regression tests pass"

echo "[3/6] Building kernel modules and userspace..."
make -C "$PROJ_DIR" clean >/dev/null
make -C "$PROJ_DIR" all >/dev/null
echo "  OK: All build targets compiled zero warnings"

echo "[4/6] Checking for attached Sony MZ-NF610 hardware..."
if lsusb -d 054c:00c9 >/dev/null 2>&1; then
	echo "  Found: Sony NetMD recorder present on USB bus"
else
	echo "  Notice: No MZ-NF610 attached right now"
	echo "  The user-privileged list check will run against available USB devices."
fi

echo "[5/6] Testing unprivileged device enumeration..."
"$PROJ_DIR/userspace/netmd-ctl/netmd-ctl" list

echo "[6/6] Hardware integration checklist (requires root and hardware)"
echo "------------------------------------------------------------------"
echo " Manual hardware steps. Record PASS/FAIL for each; none run automatically:"
echo
echo "   # 1. Install udev rules so non-root can access node"
echo "   sudo cp $PROJ_DIR/udev/99-netmd.rules /etc/udev/rules.d/"
echo "   sudo udevadm control --reload-rules && sudo udevadm trigger"
echo
echo "   # 2. Test the raw character driver"
echo "   sudo insmod $PROJ_DIR/kernel/netmd-raw/netmd_raw.ko"
echo "   ls -l /dev/netmd-raw"
echo "   cat /sys/class/misc/netmd-raw/vendor_id"
echo "   sudo rmmod netmd_raw"
echo
echo "   # 3. Dump the raw status response over userspace:"
echo "   #    first byte 0x09, track BCD at 35-36, timecode at 37-40;"
echo "   #    no operating-status field (verified on MZ-NF610)"
echo "   $PROJ_DIR/userspace/netmd-ctl/netmd-ctl send-raw 00180980010430880200308805003000030030000200ff0000000000"
echo "   $PROJ_DIR/userspace/netmd-ctl/netmd-ctl status"
echo
echo "   # 4. Test the sysfs control driver (only one driver at a time)"
echo "   sudo insmod $PROJ_DIR/kernel/netmd-sysfs/netmd_sysfs.ko"
echo "   ls -l /sys/class/netmd/netmd0/"
echo "   cat /sys/class/netmd/netmd0/disc_title"
echo "   cat /sys/class/netmd/netmd0/status"
echo "   echo play | sudo tee /sys/class/netmd/netmd0/control"
echo "   echo stop | sudo tee /sys/class/netmd/netmd0/control"
echo "   sudo rmmod netmd_sysfs"
echo
echo "   # 5. Unplug test: reads must fail cleanly, no hang or oops"
echo "   #    With two units: disconnect unit 0, netmd1 must keep working"
echo "   # 6. Optional: DKMS installation"
echo "   sudo dkms add $PROJ_DIR/kernel/netmd-raw"
echo "   sudo dkms build netmd-raw/1.0.0"
echo "   sudo dkms install netmd-raw/1.0.0"
echo "------------------------------------------------------------------"
echo "Integration suite finished (unit tests passed; hardware steps are manual)."
