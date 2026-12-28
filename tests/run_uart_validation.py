"""Validate the real ESPHome UART schema, without compilation or hardware."""
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HEADER = """esphome:
  name: pylontech-uart-validation
esp32:
  board: esp32dev
  framework:
    type: esp-idf
external_components:
  - source:
      type: local
      path: COMPONENT_PATH
    components: [pylontech]
uart:
"""
HUB = """  - id: pylon_uart
    tx_pin: GPIO17
    rx_pin: GPIO16
    baud_rate: BAUD
    data_bits: BITS
    parity: PARITY
    stop_bits: STOP
"""
OTHER_HUB = """  - id: unrelated_uart
    tx_pin: GPIO25
    rx_pin: GPIO26
    baud_rate: 9600
"""
COMPONENT = """pylontech:
  id: pylon
  uart_id: pylon_uart
  enable_us2000b_initialization: INIT
"""

CASES = (
    ("normal", 115200, 8, "NONE", 1, False, None),
    ("US2000B startup enabled", 115200, 8, "NONE", 1, True, None),
    ("wrong baud", 9600, 8, "NONE", 1, False, "baud rate 115200"),
    ("US2000B static 1200 rejected", 1200, 8, "NONE", 1, True, "baud rate 115200"),
    ("wrong data bits", 115200, 7, "NONE", 1, False, "8 data bits"),
    ("wrong parity", 115200, 8, "EVEN", 1, False, "parity NONE"),
    ("wrong stop bits", 115200, 8, "NONE", 2, False, "1 stop bits"),
)

with tempfile.TemporaryDirectory() as working_dir:
    config = Path(working_dir) / "uart.yaml"
    for label, baud, bits, parity, stop, init, error in CASES:
        hub = HUB.replace("BAUD", str(baud)).replace("BITS", str(bits)).replace("PARITY", parity).replace("STOP", str(stop))
        config.write_text(HEADER.replace("COMPONENT_PATH", str(ROOT / "components").replace(chr(92), "/")) + hub + OTHER_HUB + COMPONENT.replace("INIT", str(init).lower()), encoding="utf-8")
        result = subprocess.run([sys.executable, "-m", "esphome", "config", str(config)], capture_output=True, text=True, timeout=30)
        if error is None:
            assert result.returncode == 0, (label, result.stdout, result.stderr)
        else:
            assert result.returncode != 0 and "Component pylontech requires" in result.stdout + result.stderr and error in result.stdout + result.stderr, (label, result.stdout, result.stderr)
        print(f"PASS: {label}")
