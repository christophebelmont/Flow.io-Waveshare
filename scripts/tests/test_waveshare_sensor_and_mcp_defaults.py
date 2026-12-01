#!/usr/bin/env python3
"""Source-level regression checks for expanded Waveshare inputs (not hardware tests)."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[2]


def source(path):
    return (ROOT / path).read_text(encoding="utf-8")


class WaveshareExpandedInputTests(unittest.TestCase):
    def test_existing_digital_i00_to_i07_are_untouched(self):
        assembly = source("src/Profiles/Waveshare/WaveshareIoAssembly.cpp")
        self.assertIn("for (uint8_t i = 0; i < 8U && i < Limits::Io::MaxDigitalInputs; ++i)", assembly)
        self.assertIn("applyDigitalDefaultsForDomainSlot(preset.id, def);", assembly)
        self.assertIn("digitalInputPortFromOrdinal((uint8_t)(i + 1U))", assembly)

    def test_extra_mcp_ports_start_only_at_i08(self):
        assembly = source("src/Profiles/Waveshare/WaveshareIoAssembly.cpp")
        board = source("src/Board/WaveshareBoard.h")
        self.assertIn("kWaveshareESP32S3IoCapacity{24, 16, 16, 24, 16, 16}", board)
        self.assertIn("for (uint8_t logicalIdx = 8U; logicalIdx < Limits::Io::MaxDigitalInputs; ++logicalIdx)", assembly)
        for channel in (0, 3, 4, 5, 6, 1, 2):
            self.assertIn(f"FlowIoLayout::PortMcpInGpa{channel};", assembly)
        self.assertIn('case 13: return "MCP23017 GPA1";', assembly)
        self.assertIn('case 14: return "MCP23017 GPA2";', assembly)
        self.assertIn('case 15: return "Spare";', assembly)

    def test_sensor_analog_defaults(self):
        layout = source("src/Profiles/Waveshare/WaveshareIoLayout.h")
        expected = (
            (9, "BME688 Temperature", "PortBme688Temp"),
            (10, "BME688 Humidity", "PortBme688Humidity"),
            (11, "BME688 Pressure", "PortBme688Pressure"),
            (12, "BME688 Gas", "PortBme688Gas"),
            (13, "BMP280 Temperature", "PortBmp280Temp"),
            (14, "BMP280 Pressure", "PortBmp280Pressure"),
            (15, "SHT40 Temperature", "PortSht40Temp"),
            (16, "SHT40 Humidity", "PortSht40Humidity"),
        )
        for slot, name, port in expected:
            self.assertIn(
                f'{{analogInputSlot({slot}), "{name}", {port}, 1.0f, 0.0f, 2, ',
                layout,
            )

    def test_analog_reset_is_scoped_and_confirmed(self):
        html = source("data/webinterface/sh.html")
        js = source("data/webinterface/app.js")
        server = source("src/Modules/Network/WebInterfaceModule/WebInterfaceServer.cpp")
        self.assertIn('id="flowCfgReset"', html)
        self.assertIn("window.confirm('Restaurer les valeurs", js)
        self.assertIn('/api/flowcfg/analog/reset', js)
        self.assertIn('server_.on("/api/flowcfg/analog/reset", HTTP_POST', server)
        self.assertIn('snprintf(module, sizeof(module), "io/input/a%02u", slot)', server)
        self.assertIn('cfgStore_->applyJson(json)', server)
        self.assertIn('WAVESHARE_ANALOG_LAST_SLOT = 23', source('scripts/generate_config_docs.py'))
        self.assertIn('WAVESHARE_DIGITAL_INPUT_LAST_SLOT = 15', source('scripts/generate_config_docs.py'))
        self.assertIn('i(?:0[0-9]|1[0-5])', js)
        self.assertIn("flowCfgResetBtn.addEventListener('click'", js)
        self.assertIn('"MCP23017 GPA2", "Spare"', server)
        self.assertIn('resetFlowCfgInput()', js)
        self.assertIn('server_.on("/api/flowcfg/digital/reset", HTTP_POST', server)


if __name__ == "__main__":
    unittest.main()
