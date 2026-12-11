#!/bin/sh
# MPC Method OS launcher (MP Selector Standard v1 + Standalone 1.4.0.8 boot)
set -u

SCRIPT_DIR="$(CDPATH= cd -- "$(dirname "$0")" && pwd)"
PARENT_DIR="$(CDPATH= cd -- "$SCRIPT_DIR/.." && pwd)"
BIN_SRC="$SCRIPT_DIR/mpc-method"
BIN_RUN="/run/mpc-method"

METHOD_DIR=""
if [ -n "${MPSELECTOR_CARD:-}" ] && [ -d "$MPSELECTOR_CARD/MPC-Method/courses" ]; then
    METHOD_DIR="$MPSELECTOR_CARD/MPC-Method"
elif [ -d "$SCRIPT_DIR/courses" ]; then
    METHOD_DIR="$SCRIPT_DIR"
elif [ -d "$PARENT_DIR/MPC-Method/courses" ]; then
    METHOD_DIR="$PARENT_DIR/MPC-Method"
else
    for d in /media/*/MPC-Method; do
        if [ -d "$d/courses" ]; then
            METHOD_DIR="$d"
            break
        fi
    done
fi
if [ -z "$METHOD_DIR" ]; then
    if [ -n "${MPSELECTOR_CARD:-}" ]; then
        METHOD_DIR="$MPSELECTOR_CARD/MPC-Method"
    else
        METHOD_DIR="$PARENT_DIR/MPC-Method"
    fi
fi

COURSE_DIR="$METHOD_DIR/courses/01-mpc-fundamentals"
PROJECTS_DIR="$METHOD_DIR/projects"
PROFILE_FILE="$METHOD_DIR/profile.json"
ACTIVE_PROJECT="$PROJECTS_DIR/autosave.mpm"
mkdir -p "$METHOD_DIR" "$PROJECTS_DIR"

cp "$BIN_SRC" "$BIN_RUN"
chmod +x "$BIN_RUN"

EXIT_RC=0
cleanup() {
    rm -f "$BIN_RUN"
    if [ "$EXIT_RC" -eq 43 ]; then
        return
    fi
    if [ "$EXIT_RC" -eq 42 ]; then
        if [ "${MPSELECTOR:-0}" = "1" ]; then
            pkill -TERM mpselector 2>/dev/null || true
            sleep 0.2
        fi
        systemctl start ac50.service 2>/dev/null || true
        return
    fi
    if [ "${MPSELECTOR:-0}" != "1" ]; then
        systemctl start ac50.service 2>/dev/null || true
    fi
}
trap cleanup EXIT INT TERM

if [ "${MPSELECTOR:-0}" != "1" ]; then
    systemctl stop ac50.service 2>/dev/null || true
fi

set +e
"$BIN_RUN" --course "$COURSE_DIR" --profile "$PROFILE_FILE" --project "$ACTIVE_PROJECT"
EXIT_RC=$?
set -e
exit 0
