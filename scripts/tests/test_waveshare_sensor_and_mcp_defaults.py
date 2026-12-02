#!/usr/bin/env python3
"""Source-level regression checks for expanded Waveshare inputs (not hardware tests)."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[2]


def source(path):
    return (ROOT / path).read_text(encoding="utf-8")


class WaveshareExpandedInputTests(unittest.TestCase):
    def test_runtimeui_headers_are_generated_and_git_ignored(self):
        ignore = source(".gitignore")
        for root in ("src/Core/Generated", "NextionRemoteDisplay/src/Core/Generated"):
            for name in (
                "RuntimeUiManifest_Generated.h",
                "RuntimeUiManifestJson_Generated.h",
                "RuntimeUiAlarmText_Generated.h",
            ):
                self.assertIn(f"{root}/{name}", ignore)
        self.assertIn('pre:scripts/generate_runtimeui_manifest.py', source("platformio.ini"))
        self.assertIn('pre:NextionRemoteDisplay/scripts/generate_runtimeui_manifest.py', source("platformio.ini"))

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
        # The default port map and display labels must be ordered GPA0..GPA6.
        port_map = assembly.split("PhysicalPortId waveshareMcpInputPort", 1)[1].split("void requireSetup", 1)[0]
        names = assembly.split("const char* waveshareDigitalInputNameForLogical", 1)[1].split("void buildAnalogValueTemplate", 1)[0]
        for channel in range(7):
            self.assertIn(
                f"case {channel}: return FlowIoLayout::PortMcpInGpa{channel};",
                port_map,
            )
            self.assertIn(
                f'case {channel + 8}: return "MCP23017 GPA{channel}";',
                names,
            )
        self.assertIn('case 15: return "Spare";', assembly)

    def test_cablage_binding_ports_match_input_defaults(self):
        layout = source("src/Profiles/Waveshare/WaveshareIoLayout.h")
        server = source("src/Modules/Network/WebInterfaceModule/WebInterfaceServer.cpp")
        js = source("data/webinterface/app.js")
        declaration = layout.split("inline constexpr IOBindingPortSpec kBindingPorts[]", 1)[1].split("};", 1)[0]
        ports = re.findall(r"^\s*\{(Port\w+),", declaration, flags=re.MULTILINE)
        self.assertEqual(len(ports), len(set(ports)), "duplicate BindingPort definitions")
        ordered_mcp = [f"PortMcpInGpa{i}" for i in range(7)]
        self.assertEqual([x for x in ports if x.startswith("PortMcpInGpa")], ordered_mcp)
        sensor_port_order = [
            "PortIna226CurrentMa", "PortIna226BusV", "PortIna226PowerMw",
            "PortBme688Temp", "PortBme688Humidity", "PortBme688Pressure", "PortBme688Gas",
            "PortBmp280Temp", "PortBmp280Pressure", "PortSht40Temp", "PortSht40Humidity",
        ]
        positions = [ports.index(x) for x in sensor_port_order]
        self.assertEqual(positions, sorted(positions))
        for channel in range(7):
            self.assertIn(
                f'PortMcpInGpa{channel}, IO_PORT_KIND_MCP23017_INPUT, {channel},',
                declaration,
            )
        self.assertIn('const IOBindingPortSpec& spec = kBindingPorts[portIndex];', server)
        self.assertIn('binding_ports: (Array.isArray(topology && topology.binding_ports)', js)
        self.assertIn('bindingPorts,', js)

    def test_digital_reset_defaults_ordered_like_assembly(self):
        server = source("src/Modules/Network/WebInterfaceModule/WebInterfaceServer.cpp")
        block = server.split('server_.on("/api/flowcfg/digital/reset"', 1)[1].split('// Refresh all Home Assistant', 1)[0]
        for channel in range(7):
            self.assertIn(f'"MCP23017 GPA{channel}"', block)
            self.assertIn(f'Profiles::Waveshare::IoLayout::PortMcpInGpa{channel}', block)
        labels = [block.index(f'"MCP23017 GPA{channel}"') for channel in range(7)]
        bindings = [block.index(f'Profiles::Waveshare::IoLayout::PortMcpInGpa{channel}') for channel in range(7)]
        self.assertEqual(labels, sorted(labels))
        self.assertEqual(bindings, sorted(bindings))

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

    def test_a02_pressure_labels_are_bar_without_numeric_conversion(self):
        layout = source("src/Profiles/Waveshare/WaveshareIoLayout.h")
        io = source("src/Modules/IOModule/IOModule.cpp")
        logic = source("src/Modules/PoolLogicModule/PoolLogicLifecycle.cpp")
        header = source("src/Modules/PoolLogicModule/PoolLogicModule.h")
        runtime = source("src/Modules/IOModule/text/runtimeui.json")
        web = source("src/Modules/Network/WebInterfaceModule/WebInterfaceServer.cpp")
        app = source("data/webinterface/app.js")
        self.assertIn(
            '{analogInputSlot(2), "Water Pressure", PortAdsInternal2, '
            'FLOW_WIRDEF_IO_A20, FLOW_WIRDEF_IO_A21, FLOW_WIRDEF_IO_A2P, "bar"}',
            layout)
        self.assertIn('strcmp(pressure.name, "PSI") == 0', io)
        self.assertIn('strcmp(pressure.unit, "PSI") == 0', io)
        self.assertIn('pressure.binding.primaryPort == factory.binding.primaryPort', io)
        self.assertIn('cfg.set(configDescriptors_->analog[2].unitVar, "bar")', io)
        self.assertIn('cfg.persistRegisteredValue(pressure.name)', io)
        self.assertNotIn('pressure.c0 =', io)
        self.assertNotIn('pressure.c1 =', io)
        self.assertIn('float psiLowThreshold_ = 0.15f;', header)
        self.assertIn('float psiHighThreshold_ = 1.80f;', header)
        self.assertIn('"unit": "bar"', runtime)
        self.assertIn('"key": "pool.psi"', runtime)
        self.assertIn('"Water Pressure Low Threshold"', logic)
        self.assertIn('"Water Pressure High Threshold"', logic)
        self.assertIn('case AlarmId::PoolPsiLow: return "Pression basse";', web)
        self.assertIn('case AlarmId::PoolPsiHigh: return "Pression haute";', web)
        self.assertIn("label: 'Pression eau (bar)'", app)
        self.assertIn('slot.runtimeUiId == makeRuntimeUiId(ModuleId::Io, 6)', web)
        self.assertIn("savedName === 'PSI'", app)

    def test_bme688_gas_published_in_kohm_without_changing_raw_driver(self):
        layout = source("src/Profiles/Waveshare/WaveshareIoLayout.h")
        driver = source("src/Modules/IOModule/IODrivers/Bme680Driver.cpp")
        io = source("src/Modules/IOModule/IOModule.cpp")
        runtime = source("src/Modules/IOModule/text/runtimeui.json")
        web = source("src/Modules/Network/WebInterfaceModule/WebInterfaceServer.cpp")

        # Hardware provides ohms and remains unchanged for existing callers.
        self.assertIn("values_[3] = (float)bme_.gas_resistance;", driver)

        # Both runtime id 2214 and analog a12 advertise kOhm.
        self.assertIn(
            '{analogInputSlot(12), "BME688 Gas", PortBme688Gas, '
            '1.0f, 0.0f, 2, "kΩ"}',
            layout)
        self.assertIn('"key": "bme680.gaz"', runtime)
        self.assertIn('"unit": "kΩ"', runtime)
        self.assertIn('"decimals": 2', runtime)
        # Both manifest headers are rebuilt from this source at build time.
        self.assertIn('out_header_path = project_dir / "src" / "Core" / "Generated"', source("scripts/generate_runtimeui_manifest.py"))

        # Calibrate in ohms then scale to kOhm only when the output uses
        # that unit. Existing C0/C1 stay untouched.
        self.assertIn('slot.def.c0 * filtered) + slot.def.c1', io)
        self.assertIn('slot.source == IO_SRC_BME680 && slot.channel == 3U', io)
        self.assertIn('strcmp(analogCfg_[idx].unit, "kΩ") == 0', io)
        self.assertIn('calibrated /= 1000.0f;', io)
        self.assertIn('sample.value / 1000.0f : sample.value', io)
        self.assertNotIn('analogCfg_[12].c0 =', io)
        self.assertNotIn('analogCfg_[12].c1 =', io)

        # Existing devices upgrade the old factory unit before publishing.
        self.assertIn('strcmp(analogCfg_[12].unit, "Ohm") == 0', io)
        self.assertIn('cfg.set(configDescriptors_->analog[12].unitVar, "kΩ")', io)
        self.assertIn('analogCfg_[12].binding.primaryPort == analogSlots_[12].def.binding.primaryPort', io)

        # The Web direct dashboard uses the already-calibrated IO sample:
        # it must not divide this value a second time.
        self.assertIn('valueId == 14U) return waveshareReadDashboardIoBackendValue_', web)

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
