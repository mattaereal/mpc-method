#!/usr/bin/env python3
"""Build system for MPC Method OS (native tests + course lint + ARM64 AC50 binary + SD zip)."""

import struct
import subprocess
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUILD_DIR = ROOT / "build"
DIST_DIR = ROOT / "dist"
DEPLOY_DIR = ROOT / "deploy"

ZIG_PY = Path("/home/irk/music/mpc-plugin-builder-sdk/.sdk-tools/zigenv/bin/python")
ZIG_CXX = [str(ZIG_PY), "-m", "ziglang", "c++"] if ZIG_PY.exists() else ["zig", "c++"]

CORE_SRCS = [
    ROOT / "src/core/json_mini.cpp",
    ROOT / "src/core/sample_store.cpp",
    ROOT / "src/core/sd_browser.cpp",
    ROOT / "src/core/dsp.cpp",
    ROOT / "src/core/curriculum.cpp",
    ROOT / "src/core/evaluator.cpp",
    ROOT / "src/core/widget_pad_lab.cpp",
    ROOT / "src/core/widget_step_grid.cpp",
    ROOT / "src/core/widget_sound_shaper.cpp",
    ROOT / "src/core/widget_compare_quiz.cpp",
    ROOT / "src/core/widget_arrange_slots.cpp",
    ROOT / "src/core/widget_playground.cpp",
    ROOT / "src/core/studio.cpp",
    ROOT / "src/core/ui_paper.cpp",
]

AC50_SRCS = [
    ROOT / "src/platform/mpc_ac50/drm_display.cpp",
    ROOT / "src/platform/mpc_ac50/alsa_audio.cpp",
    ROOT / "src/platform/mpc_ac50/midi_surface.cpp",
    ROOT / "src/platform/mpc_ac50/usb_sd_access.cpp",
    ROOT / "src/platform/mpc_ac50/main.cpp",
]


def run(cmd, cwd=ROOT):
    print("+", " ".join(str(c) for c in cmd))
    subprocess.run([str(c) for c in cmd], cwd=cwd, check=True)


def generate_cover_rgb565():
    """Generate clean 96x96 Warm Paper editorial MP Selector cover art (RGB565)."""
    w, h = 96, 96

    def rgb565(r, g, b):
        return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)

    paper = rgb565(246, 241, 231)
    spine = rgb565(201, 74, 46)
    ink = rgb565(28, 31, 36)
    card = rgb565(230, 222, 206)
    green = rgb565(36, 122, 82)
    amber = rgb565(196, 124, 22)
    sky = rgb565(42, 104, 152)

    buf = [paper] * (w * h)

    def fill(x0, y0, rw, rh, col):
        for yy in range(max(0, y0), min(h, y0 + rh)):
            row = yy * w
            for xx in range(max(0, x0), min(w, x0 + rw)):
                buf[row + xx] = col

    fill(0, 0, 10, h, spine)
    fill(10, 0, 2, h, ink)
    fill(18, 12, 68, 3, ink)
    fill(18, 18, 46, 2, spine)

    pad_cols = [spine, amber, green, sky]
    for r in range(2):
        for c in range(2):
            px = 22 + c * 32
            py = 30 + r * 28
            fill(px, py, 26, 22, ink)
            fill(px + 2, py + 2, 22, 18, pad_cols[r * 2 + c])

    fill(18, 86, 68, 2, card)

    DEPLOY_DIR.mkdir(parents=True, exist_ok=True)
    (DEPLOY_DIR / "cover.rgb565").write_bytes(struct.pack(f"<{w * h}H", *buf))
    (DEPLOY_DIR / "name").write_text("MPC Method\n")
    (DEPLOY_DIR / "caption").write_text("Play-First Producer OS\n")


def build_test():
    BUILD_DIR.mkdir(parents=True, exist_ok=True)
    bin_path = BUILD_DIR / "test_method"
    run(ZIG_CXX + [
        "-std=c++17", "-O2", "-Wall", "-Wextra", "-fno-exceptions", "-fno-rtti",
        "-o", bin_path,
        *CORE_SRCS,
        ROOT / "tests/test_method.cpp",
        "-lm", "-lpthread",
    ])
    run([bin_path])


def lint_courses():
    run([sys.executable, ROOT / "tools/lint_course.py"])


def build_arm64():
    DIST_DIR.mkdir(parents=True, exist_ok=True)
    out_bin = DIST_DIR / "mpc-method"
    run(ZIG_CXX + [
        "-target", "aarch64-linux-gnu.2.31", "-mcpu=cortex_a55",
        "-std=c++17", "-O2", "-Wall", "-Wextra", "-fno-exceptions", "-fno-rtti", "-s",
        "-o", out_bin,
        *CORE_SRCS,
        *AC50_SRCS,
        "-lpthread", "-ldl", "-lm",
    ])
    print(f"Built ARM64 hardware binary: {out_bin} ({out_bin.stat().st_size / 1024:.1f} KB)")


def package_release():
    generate_cover_rgb565()
    zip_path = DIST_DIR / "MPC-Method-v1.0.0-mpc14.zip"
    with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_DEFLATED) as zf:
        zf.write(DIST_DIR / "mpc-method", "firmware/mpc-method/autorun/mpc-method")
        zf.write(DEPLOY_DIR / "start.sh", "firmware/mpc-method/autorun/start.sh")
        zf.write(DEPLOY_DIR / "mpselector.txt", "firmware/mpc-method/autorun/mpselector.txt")
        zf.write(DEPLOY_DIR / "run.sh", "firmware/mpc-method/run.sh")
        zf.write(DEPLOY_DIR / "akai", "firmware/mpc-method/akai")
        zf.write(DEPLOY_DIR / "cover.rgb565", "firmware/mpc-method/cover.rgb565")
        zf.write(DEPLOY_DIR / "name", "firmware/mpc-method/name")
        zf.write(DEPLOY_DIR / "caption", "firmware/mpc-method/caption")
        for p in sorted((ROOT / "courses").rglob("*")):
            if p.is_file():
                rel = p.relative_to(ROOT).as_posix()
                zf.write(p, f"MPC-Method/{rel}")
    print(f"Packaged SD release: {zip_path} ({zip_path.stat().st_size / 1024:.1f} KB)")


def main():
    arg = sys.argv[1] if len(sys.argv) > 1 else "all"
    if arg in ("test", "all"):
        build_test()
    if arg in ("lint", "all"):
        lint_courses()
    if arg in ("arm64", "all"):
        build_arm64()
    if arg in ("package", "all"):
        package_release()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
