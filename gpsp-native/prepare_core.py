# SPDX-License-Identifier: GPL-2.0-only
"""Use gpSP's official BIOS path and omit its embedded replacement."""
from pathlib import Path
import sys

root = Path(sys.argv[1])
libretro = root / "libretro/libretro.c"
source = libretro.read_text()
fallback = "memcpy(bios_rom, open_gba_bios_rom, sizeof(bios_rom));"
assert source.count(fallback) == 3
source = source.replace(fallback, "return false;")
source = source.replace(", using built-in BIOS", "; an official BIOS is required")
source = source.replace(", forcing built-in BIOS", "; this build requires an official BIOS")
source = source.replace("/* Load the built-in BIOS */", "/* This standalone build takes the BIOS from the user. */")
libretro.write_text(source)

makefile = root / "Makefile.common"
source = makefile.read_text()
embedded = "SOURCES_ASM := $(CORE_DIR)/bios_data.S"
assert source.count(embedded) == 1
makefile.write_text(source.replace(embedded, "SOURCES_ASM :="))
