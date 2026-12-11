#!/usr/bin/env python3
"""Strict audio, provenance, and course.json schema linter for MPC Method OS courses."""

import csv
import json
import math
import struct
import sys
import wave
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
COURSES_DIR = REPO / "courses"

MAX_COURSE_MB = 12.0
ALLOWED_LICENSES = {"CC0 1.0", "CC-BY-4.0", "Public Domain", "GS-v2.0 Open"}
VALID_WIDGETS = {"PadLab", "StepGrid", "SoundShaper", "CompareQuiz", "ArrangeSlots", "Playground"}


def audit_wav(path: Path) -> list[str]:
    issues = []
    with wave.open(str(path), "rb") as w:
        ch = w.getnchannels()
        sw = w.getsampwidth()
        sr = w.getframerate()
        nf = w.getnframes()
        raw = w.readframes(nf)
    if sr != 44100:
        issues.append(f"sr={sr} (expected 44100)")
    if sw != 2:
        issues.append(f"width={sw*8}bit (expected 16bit)")
    if ch not in (1, 2):
        issues.append(f"ch={ch}")
    if nf == 0:
        issues.append("empty")
        return issues

    samps = [s / 32768.0 for s in struct.unpack(f"<{nf * ch}h", raw)]
    dc = abs(sum(samps) / len(samps))
    pk = max(abs(x) for x in samps)
    pk_dbfs = 20.0 * math.log10(pk) if pk > 1e-9 else -120.0
    start_click = max(abs(samps[c]) for c in range(ch))
    end_click = max(abs(samps[len(samps) - ch + c]) for c in range(ch))

    if dc > 0.005:
        issues.append(f"DC={dc:.4f} (>0.005)")
    if pk_dbfs > -0.3:
        issues.append(f"peak={pk_dbfs:.2f}dBFS (>-0.3)")
    if start_click > 0.02:
        issues.append(f"start_click={start_click:.3f}")
    if end_click > 0.02:
        issues.append(f"end_click={end_click:.3f}")
    return issues


def lint_course_json(cdir: Path) -> int:
    cj_path = cdir / "course.json"
    if not cj_path.exists():
        print(f"[FAIL] {cdir.name}: missing course.json")
        return 1
    errors = 0
    try:
        data = json.loads(cj_path.read_text(encoding="utf-8"))
    except Exception as exc:
        print(f"[FAIL] {cdir.name}/course.json: invalid JSON ({exc})")
        return 1

    for field in ("id", "title", "author", "units", "lessons"):
        if field not in data:
            print(f"[FAIL] {cdir.name}/course.json: missing top-level '{field}'")
            errors += 1

    for kv in data.get("kit", []):
        rel = kv.get("sample", "")
        if rel and not (cdir / rel).is_file():
            print(f"[FAIL] {cdir.name}/course.json: missing sample '{rel}'")
            errors += 1

    units = data.get("units", [])
    if not (1 <= len(units) <= 6):
        print(f"[FAIL] {cdir.name}/course.json: units count {len(units)} out of range 1..6")
        errors += 1

    lessons = data.get("lessons", [])
    if not (1 <= len(lessons) <= 24):
        print(f"[FAIL] {cdir.name}/course.json: lessons count {len(lessons)} out of range 1..24")
        errors += 1

    for idx, lv in enumerate(lessons):
        lid = lv.get("id", f"lesson[{idx}]")
        wk = lv.get("widget", "")
        if wk not in VALID_WIDGETS:
            print(f"[FAIL] {cdir.name}/{lid}: invalid widget '{wk}'")
            errors += 1
        if len(lv.get("title", "")) >= 32:
            print(f"[FAIL] {cdir.name}/{lid}: title exceeds 31 chars")
            errors += 1
        if len(lv.get("prompt", "")) >= 96:
            print(f"[FAIL] {cdir.name}/{lid}: prompt exceeds 95 chars")
            errors += 1
        if len(lv.get("why", "")) >= 448:
            print(f"[FAIL] {cdir.name}/{lid}: why exceeds 447 chars ({len(lv.get('why', ''))})")
            errors += 1
        if lv.get("unit", 0) >= len(units):
            print(f"[FAIL] {cdir.name}/{lid}: unit index out of range")
            errors += 1

    return errors


def lint_course(cdir: Path) -> int:
    errors = lint_course_json(cdir)
    prov_path = cdir / "PROVENANCE.csv"
    if not prov_path.exists():
        print(f"[FAIL] {cdir.name}: missing PROVENANCE.csv")
        return errors + 1

    prov_map = {}
    with open(prov_path, "r", newline="") as f:
        for row in csv.DictReader(f):
            rel = row["file"].strip()
            lic = row["license"].strip()
            author = row["author"].strip()
            prov_map[rel] = lic
            if lic not in ALLOWED_LICENSES:
                print(f"[FAIL] {cdir.name}/{rel}: disallowed license '{lic}'")
                errors += 1
            if len(author) >= 48:
                print(f"[FAIL] {cdir.name}/{rel}: author '{author}' exceeds 47 chars")
                errors += 1

    wavs = sorted(cdir.rglob("*.wav"))
    total_bytes = 0
    for wp in wavs:
        rel = wp.relative_to(cdir).as_posix()
        total_bytes += wp.stat().st_size
        if rel not in prov_map:
            print(f"[FAIL] {cdir.name}/{rel}: missing entry in PROVENANCE.csv")
            errors += 1
        issues = audit_wav(wp)
        if issues:
            print(f"[FAIL] {cdir.name}/{rel}: {', '.join(issues)}")
            errors += 1

    mb = total_bytes / (1024.0 * 1024.0)
    if mb > MAX_COURSE_MB:
        print(f"[FAIL] {cdir.name}: total WAV size {mb:.2f} MB exceeds {MAX_COURSE_MB:.1f} MB budget")
        errors += 1

    if errors == 0:
        cj = json.loads((cdir / "course.json").read_text(encoding="utf-8"))
        print(f"[PASS] {cdir.name}: course.json ({len(cj['units'])} units, {len(cj['lessons'])} lessons) + "
              f"{len(wavs)} WAVs audited (0 clicks, 0 DC, 0 clips, {mb:.2f} MB, 100% provenance verified)")
    return errors


def main() -> int:
    total_err = 0
    for cdir in sorted(COURSES_DIR.iterdir()):
        if cdir.is_dir():
            total_err += lint_course(cdir)
    return 1 if total_err > 0 else 0


if __name__ == "__main__":
    raise SystemExit(main())
