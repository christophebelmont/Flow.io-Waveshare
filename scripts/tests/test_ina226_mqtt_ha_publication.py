#!/usr/bin/env python3
"""Regression checks for INA226 Web, MQTT and Home Assistant sensor parity.

Source-level tests: they do not replace a PlatformIO build or an MQTT broker test.
"""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[2]
IO = (ROOT / "src/Modules/IOModule/IOModule.cpp").read_text(encoding="utf-8")
DRIVER = (ROOT / "src/Modules/IOModule/IODrivers/Ina226Driver.cpp").read_text(encoding="utf-8")
LAYOUT = (ROOT / "src/Profiles/Waveshare/WaveshareIoLayout.h").read_text(encoding="utf-8")
DATA = (ROOT / "src/Core/Generated/DataValueCatalog_Generated.h").read_text(encoding="utf-8")
DISCOVERY = (ROOT / "src/Profiles/Waveshare/WaveshareIoAssembly.cpp").read_text(encoding="utf-8")
MQTT = (ROOT / "src/Modules/Network/MQTTModule/RuntimeProducer.cpp").read_text(encoding="utf-8")


class Ina226MqttHaPublicationTests(unittest.TestCase):
    def test_instantaneous_power_is_watts(self):
        self.assertIn("const float powerW = busV * (currentMa / 1000.0f);", DRIVER)
        self.assertIn("values_[3] = powerW;", DRIVER)
        self.assertIn('analogInputSlot(8), "INA226 Power", PortIna226PowerMw, 1.0f, 0.0f, 2, "W"', LAYOUT)
        self.assertNotIn("values_[3] = registerPowerMw;", DRIVER)
        self.assertAlmostEqual(13.85 * 136.19 / 1000, 1.8862315, places=7)

    def test_stable_mqtt_routes_and_ha_identity_for_all_three_probes(self):
        expected = (
            (6, "INA226 Current", "mA", "io_current"),
            (7, "INA226 Voltage", "V", "io_voltage"),
            (8, "INA226 Power", "W", "io_a08"),
        )
        for slot, name, unit, suffix in expected:
            with self.subTest(slot=slot):
                self.assertRegex(LAYOUT, r'\{analogInputSlot\(' + str(slot) +
                                 r'\), "' + re.escape(name) + r'", .+?2, "' +
                                 re.escape(unit) + r'"\}')
                self.assertRegex(DATA, r'\{' + str(slot) + r', "a' +
                                 f'{slot:02d}' + r'".*?true, "' +
                                 re.escape(suffix) + r'", "rt/io/input/a' +
                                 f'{slot:02d}' + r'"\}')
        self.assertIn('snprintf(suffix, sizeof(suffix), "rt/io/input/a%02u"', IO)
        self.assertIn('provider->runtimeSnapshotCount()', MQTT)
        self.assertIn('provider->runtimeSnapshotSuffix(i)', MQTT)

    def test_mqtt_payload_contains_same_name_value_and_unit_as_ha(self):
        payload = IO.split("bool IOModule::buildEndpointSnapshot_(", 1)[1]
        payload = payload.split("const char* IOModule::runtimeSnapshotSuffix", 1)[0]
        self.assertIn('doc["name"] = label', payload)
        self.assertIn('doc["value"] = value.v.f;', payload)
        self.assertIn('doc["unit"] = measurementMetadata.displayUnit;', payload)
        self.assertIn('ValueIds::Analog + analogIdx', payload)

        ha = DISCOVERY.split("void syncDataSensors(", 1)[1]
        ha = ha.split("void syncSwitches(", 1)[0]
        self.assertIn("modules.ioDataStore->publishHa(d.id)", ha)
        self.assertIn("dataValueLabel(d.id, meta)", ha)
        self.assertIn('snprintf(unit, sizeof(unit), "%s", meta.displayUnit)', ha)
        self.assertIn("modules.haService->addSensor", ha)
        self.assertIn('d.topic', ha)

    def test_one_time_mw_to_w_migration_is_safe_and_precedes_discovery(self):
        startup = IO.split("void IOModule::onConfigLoaded(", 1)[1]
        startup = startup.split("void IOModule::onStart(", 1)[0]
        self.assertIn('strcmp(analogCfg_[8].unit, "mW") == 0', startup)
        self.assertIn('analogCfg_[8].sourceValue == VALUE_INVALID', startup)
        self.assertIn('analogCfg_[8].binding.primaryPort == analogSlots_[8].def.binding.primaryPort', startup)
        self.assertIn('cfg.set(configDescriptors_->analog[8].unitVar, "W")', startup)
        self.assertLess(startup.index('cfg.set(configDescriptors_->analog[8].unitVar, "W")'),
                        startup.index('configureRuntimeAfterConfig_();'))
        # No writes to the user-calibrated scaling coefficients.
        migration = startup.split('// One-time unit upgrade for the INA226', 1)[1]
        migration = migration.split("for (uint8_t i = 0; i < ANALOG_CFG_SLOTS;", 1)[0]
        self.assertNotIn("c0 =", migration)
        self.assertNotIn("c1 =", migration)

    def test_web_selection_does_not_gate_mqtt_or_ha(self):
        self.assertNotIn("webSensorSelection_", MQTT)
        self.assertNotIn("webSensorSelection_", DISCOVERY)
        self.assertIn("if (analogRuntimeRoutePublished_(i)) ++count", IO)


if __name__ == "__main__":
    unittest.main()
