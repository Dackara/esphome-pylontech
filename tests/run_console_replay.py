"""Build and run the actual component with lightweight ESPHome I/O stubs."""

import os
from pathlib import Path
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
SOURCES = ROOT / "components" / "pylontech"
TESTS = ROOT / "tests"
HEADERS = (
    "core/component.h",
    "core/helpers.h",
    "core/log.h",
    "components/binary_sensor/binary_sensor.h",
    "components/button/button.h",
    "components/sensor/sensor.h",
    "components/switch/switch.h",
    "components/text_sensor/text_sensor.h",
    "components/uart/uart.h",
)

with tempfile.TemporaryDirectory() as working_dir:
    working = Path(working_dir)
    for header in HEADERS:
        stub = working / "esphome" / header
        stub.parent.mkdir(parents=True, exist_ok=True)
        stub.write_text('#include "esphome_stubs.h"\n', encoding="ascii")

    executable = working / ("replay.exe" if os.name == "nt" else "replay")
    compiler = os.environ.get("CXX", "g++")
    subprocess.run(
        [
            compiler, "-std=c++17", "-I", str(working), "-I", str(TESTS), "-I", str(SOURCES),
            str(SOURCES / "pylontech.cpp"), str(TESTS / "console_replay.cpp"), "-o", str(executable),
        ],
        check=True,
    )
    subprocess.run([executable, *sys.argv[1:]], check=True)
