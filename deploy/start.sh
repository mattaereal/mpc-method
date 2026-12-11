#!/bin/sh
# MPC Method OS standalone & MP Selector Standard v1 launcher (Akai 1.4.0.8).
set -eu

SCRIPT_DIR="$(CDPATH= cd -- "$(dirname "$0")" && pwd)"
BIN_SRC="$SCRIPT_DIR/mpc-method"
BIN_RUN="/run/mpc-method"

SD_ROOT=""
if [ -n "${MPSELECTOR_CARD:-}" ] && [ -d "$MPSELECTOR_CARD" ]; then
    SD_ROOT="$MPSELECTOR_CARD"
elif [ -d "$SCRIPT_DIR/../../../MPC-Method/courses" ]; then
    SD_ROOT="$(CDPATH= cd -- "$SCRIPT_DIR/../../.." && pwd)"
elif [ -d "$SCRIPT_DIR/../MPC-Method/courses" ]; then
    SD_ROOT="$(CDPATH= cd -- "$SCRIPT_DIR/.." && pwd)"
else
    for d in /media/*; do
        if [ -d "$d/MPC-Method/courses" ]; then
            SD_ROOT="$d"
            break
        fi
    done
fi
if [ -z "$SD_ROOT" ] || [ ! -d "$SD_ROOT" ]; then
    echo "mpc-method: could not locate SD card root" >&2
    exit 1
fi

METHOD_DIR="$SD_ROOT/MPC-Method"
COURSES_DIR="$METHOD_DIR/courses"
COURSE_DIR="$COURSES_DIR/01-mpc-fundamentals"
PROJECTS_DIR="$METHOD_DIR/projects"
PROFILE_FILE="$METHOD_DIR/profile.json"
ACTIVE_PROJECT="$PROJECTS_DIR/autosave.mpm"
mkdir -p "$METHOD_DIR" "$PROJECTS_DIR"

cp "$BIN_SRC" "$BIN_RUN"
chmod 700 "$BIN_RUN"
cd /run

EXIT_RC=0
GOT_SIGNAL=0
cleanup() {
    trap - EXIT INT TERM
    rm -f "$BIN_RUN"
    STATE="/run/mpc-method-usb-sd.state"
    if [ -r "$STATE" ]; then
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
    fi
    if [ "$GOT_SIGNAL" -eq 1 ] || [ "$EXIT_RC" -eq 43 ] || [ "$EXIT_RC" -eq 44 ]; then
        return
    fi
    if [ "$EXIT_RC" -eq 42 ]; then
        if systemctl is-active --quiet mpc-select.service 2>/dev/null; then
            systemctl stop --no-block mpc-select.service 2>/dev/null || true
        else
            systemctl start ac50.service 2>/dev/null || true
        fi
        return
    fi
    if [ "${MPSELECTOR:-0}" != "1" ]; then
        systemctl start ac50.service 2>/dev/null || true
    fi
}
on_sig() {
    GOT_SIGNAL=1
    cleanup
    exit 0
}
trap cleanup EXIT
trap on_sig INT TERM

if [ "${MPSELECTOR:-0}" != "1" ]; then
    systemctl stop ac50.service 2>/dev/null || true
fi

set +e
"$BIN_RUN" \
    --sd-root "$SD_ROOT" \
    --courses-dir "$COURSES_DIR" \
    --course "$COURSE_DIR" \
    --profile "$PROFILE_FILE" \
    --project "$ACTIVE_PROJECT"
EXIT_RC=$?
set -e
exit 0
