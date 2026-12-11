#!/bin/sh
# Synchronous RAM-staged MP Selector launcher for MPC Method OS (Akai 1.4.0.8).
# Running synchronously from /run/mpc-select/fw keeps zero open handles on the SD card
# so in-OS USB SD Card Access can safely unmount and remount the card without conflict.
set -eu

CARD="${1:-}"
if [ -z "$CARD" ] || [ ! -d "$CARD" ]; then
    echo "mpc-method: missing valid SD card root argument" >&2
    exit 1
fi
RAM_DIR="$(CDPATH= cd -- "$(dirname "$0")" && pwd)"
cd /run

BIN_RUN="$RAM_DIR/autorun/mpc-method"
chmod 700 "$BIN_RUN"

METHOD_DIR="$CARD/MPC-Method"
COURSES_DIR="$METHOD_DIR/courses"
COURSE_DIR="$COURSES_DIR/01-mpc-fundamentals"
PROJECTS_DIR="$METHOD_DIR/projects"
PROFILE_FILE="$METHOD_DIR/profile.json"
ACTIVE_PROJECT="$PROJECTS_DIR/autosave.mpm"
mkdir -p "$METHOD_DIR" "$PROJECTS_DIR"

EXIT_RC=0
restore_usb_sd_if_needed() {
    STATE="/run/mpc-method-usb-sd.state"
    [ -r "$STATE" ] || return 0
    DISK="" PART="" GADGET="" UDC="" MP=""
    {
        IFS= read -r DISK || true
        IFS= read -r PART || true
        IFS= read -r GADGET || true
        IFS= read -r UDC || true
        IFS= read -r MP || true
    } < "$STATE"
    if [ -n "$GADGET" ] && [ -d "$GADGET/functions/mass_storage.sd" ]; then
        FUNC="$GADGET/functions/mass_storage.sd"
        { echo > "$FUNC/lun.0/file" || echo 1 > "$FUNC/lun.0/forced_eject"; } 2>/dev/null || true
        { echo > "$GADGET/UDC"; } 2>/dev/null || true
        rm -f "$GADGET"/configs/*/mass_storage.sd 2>/dev/null || true
        rmdir "$FUNC" 2>/dev/null || true
        { [ -z "$UDC" ] || echo "$UDC" > "$GADGET/UDC"; } 2>/dev/null || true
    fi
    if [ -n "$PART" ]; then
        sync
        busctl call io.github.inmusicdev.edisksd "/io/github/inmusicdev/edisksd/dev/$PART" \
            io.github.inmusicdev.edisksd.Filesystem Mount 'a{sv}' 0 >/dev/null 2>&1 || true
        for _ in 1 2 3 4 5 6; do
            grep -q "/dev/$PART " /proc/self/mountinfo 2>/dev/null && break
            sleep 0.5
        done
        if ! grep -q "/dev/$PART " /proc/self/mountinfo 2>/dev/null && [ -n "$MP" ]; then
            mount "/dev/$PART" "$MP" 2>/dev/null || true
        fi
    fi
    rm -f "$STATE"
}

cleanup() {
    trap - EXIT INT TERM
    restore_usb_sd_if_needed
    if [ "$EXIT_RC" -eq 42 ]; then
        if systemctl is-active --quiet mpc-select.service 2>/dev/null; then
            # Stopping mpc-select.service runs its ExecStopPost (--restore-akai -> starts ac50.service)
            systemctl stop --no-block mpc-select.service 2>/dev/null || true
        else
            systemctl start ac50.service 2>/dev/null || true
        fi
    fi
}
trap cleanup EXIT INT TERM

set +e
"$BIN_RUN" \
    --sd-root "$CARD" \
    --courses-dir "$COURSES_DIR" \
    --course "$COURSE_DIR" \
    --profile "$PROFILE_FILE" \
    --project "$ACTIVE_PROJECT"
EXIT_RC=$?
set -e

exit 0
