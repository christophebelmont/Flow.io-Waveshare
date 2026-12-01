"""Waveshare INA226 analog outputs: factory defaults and safe legacy renaming."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[2]
PROFILE = (ROOT / "src/Profiles/Waveshare/WaveshareIoLayout.h").read_text(encoding="utf-8")
IO = (ROOT / "src/Modules/IOModule/IOModule.cpp").read_text(encoding="utf-8")
INA = (ROOT / "src/Modules/IOModule/IODrivers/Ina226Driver.cpp").read_text(encoding="utf-8")
DOCS = (ROOT / "src/Modules/IOModule/text/cfgdocs.fr.json").read_text(encoding="utf-8")


class Ina226AnalogDefaultsTests(unittest.TestCase):
    def test_exact_three_factory_bindings_and_units(self):
        expected = (
            (6, "INA226 Current", "PortIna226CurrentMa", "mA"),
            (7, "INA226 Voltage", "PortIna226BusV", "V"),
            (8, "INA226 Power", "PortIna226PowerMw", "W"),
        )
        for index, name, port, unit in expected:
            with self.subTest(slot=index):
                pattern = (r'\{analogInputSlot\(' + str(index) +
                           r'\), "' + re.escape(name) + r'", ' +
                           port + r', 1\.0f, 0\.0f, 2, "' + unit + r'"\}')
                self.assertRegex(PROFILE, pattern)
                self.assertIn(f'"io/input/a{index:02d}/binding_port"', DOCS)
                self.assertIn(f'"io/input/a{index:02d}/a{index:02d}_name"', DOCS)

    def test_channels_match_driver(self):
        for port, channel in (
            ("PortIna226BusV", 1),
            ("PortIna226CurrentMa", 2),
            ("PortIna226PowerMw", 3),
        ):
            self.assertRegex(
                PROFILE,
                r'\{' + port + r', IO_PORT_KIND_INA226, ' + str(channel) + r', 0, '
            )
        for channel, value in ((1, "busV"), (2, "currentMa"), (3, "powerW")):
            self.assertIn(f"values_[{channel}] = {value};", INA)
        self.assertIn("out.value = values_[channel]", INA)

    def test_power_uses_consistent_bus_voltage_and_current(self):
        # The INA226 hardware register may disagree with the paired U/I
        # readings. The displayed a08 measurement must be in W: V * mA / 1000.
        self.assertIn("const float powerW = busV * (currentMa / 1000.0f);", INA)
        self.assertIn("values_[3] = powerW;", INA)
        self.assertIn("const float registerPowerMw = ina_.getBusPower();", INA)
        self.assertIn("power register mismatch", INA)
        self.assertNotIn("values_[3] = registerPowerMw;", INA)
        self.assertIn("const float gapMw = std::fabs(registerPowerMw - powerW * 1000.0f);", INA)

    def test_first_six_except_pressure_label_are_unchanged(self):
        for i, original_label in enumerate(
            ("ORP", "pH", "Water Pressure", "Spare", "Water Temperature", "Air Temperature")
        ):
            self.assertIn(f'{{analogInputSlot({i}), "{original_label}", ', PROFILE)
        self.assertNotRegex(
            IO, r'\{[0-5], "(?:Current|Voltage|a08)"\}'
        )

    def test_upgrade_legacy_names_without_overwriting_custom_names(self):
        migrate = IO.split("constexpr Ina226NameUpgrade ina226NameUpgrades[] = {", 1)[1]
        migrate = migrate.split("for (uint8_t i = 0; i < ANALOG_CFG_SLOTS;", 1)[0]
        self.assertIn('{6, "Current"}', migrate)
        self.assertIn('{7, "Voltage"}', migrate)
        self.assertIn('{8, "a08"}', migrate)
        self.assertIn("strcmp(slot.name, upgrade.oldName) != 0", migrate)
        self.assertIn("slot.binding.primaryPort != factory.binding.primaryPort", migrate)
        self.assertIn('snprintf(slot.name, sizeof(slot.name), "%s", factory.id)', migrate)
        self.assertIn("cfg.persistRegisteredValue(slot.name)", migrate)
        self.assertNotIn("slot.c0 =", migrate)
        self.assertNotIn("slot.c1 =", migrate)


if __name__ == "__main__":
    unittest.main()
