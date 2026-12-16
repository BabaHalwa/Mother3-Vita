#!/usr/bin/env python3
"""Pack only the project-owned source allowlist. Build artifacts stay local."""

import argparse
from pathlib import Path
import zipfile

SOURCES = (
    ".gitignore",
    "CMakeLists.txt",
    "CREDITS.md",
    "PHASE2_REPORT.md",
    "PORTING_PLAN.md",
    "cmake/DispatchCounters.cmake",
    "config/mother3-en-1.3a.toml",
    "src/vita/audio_output.cpp",
    "src/vita/audio_output.h",
    "src/vita/diagnostic_main.cpp",
    "src/vita/host_window.cpp",
    "src/vita/logging.h",
    "src/vita/main.cpp",
    "src/vita/overlay_disabled.cpp",
    "src/vita/tcp_disabled.cpp",
    "tools/build-vita.sh",
    "tools/export-source.py",
    "tools/rom_revision.py",
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="new ZIP file")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    for filename in SOURCES:
        path = root / filename
        if not path.is_file() or not path.resolve().is_relative_to(root):
            parser.exit(2, f"Missing or external source path: {filename}\n")
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(args.output, "x", compression=zipfile.ZIP_DEFLATED) as archive:
        for filename in SOURCES:
            archive.write(root / filename, filename)


if __name__ == "__main__":
    main()
