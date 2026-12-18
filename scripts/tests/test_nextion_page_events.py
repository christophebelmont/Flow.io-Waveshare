"""Exercise the production Nextion parser through a simulated UART."""
from pathlib import Path
import subprocess
import tempfile
import tomllib
import unittest

ROOT = Path(__file__).resolve().parents[2]


class NextionPageEventTests(unittest.TestCase):
    def test_navigation_and_context_resume(self):
        with tempfile.TemporaryDirectory(prefix="flow-nextion-test-") as directory:
            binary = Path(directory) / "test"
            build = [
                "c++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
                "-fsanitize=address,undefined",
                "-DARDUINOJSON_ENABLE_ARDUINO_STRING=0",
                "-DARDUINOJSON_ENABLE_ARDUINO_STREAM=0",
                "-DARDUINOJSON_ENABLE_ARDUINO_PRINT=0",
                "-DARDUINOJSON_ENABLE_PROGMEM=0",
                "-Itest/host/nextion_stubs", "-Isrc", "-Iinclude",
                "-I.pio/libdeps/Flowio-waveshare-esp32-s3/ArduinoJson/src",
                "test/host/nextion_page_events.cpp",
                "src/Modules/HMIModule/Drivers/NextionDriver.cpp",
                "src/Modules/HMIModule/Drivers/NextionDisplayIdentity.cpp",
                "-o", str(binary),
            ]
            for command in (build, [str(binary)]):
                result = subprocess.run(command, cwd=ROOT, capture_output=True,
                                        text=True, timeout=60)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_motion_home_recovery(self):
        with tempfile.TemporaryDirectory(prefix="flow-nextion-motion-") as directory:
            binary = Path(directory) / "test"
            subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-I.",
                            "test/host/nextion_home_recovery.cpp", "-o", str(binary)],
                           cwd=ROOT, check=True, timeout=60)
            subprocess.run([str(binary)], cwd=ROOT, check=True, timeout=60)

    def test_calibration_logic(self):
        with tempfile.TemporaryDirectory(prefix="flow-hmi-calibration-") as directory:
            binary = Path(directory) / "test"
            subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-Isrc",
                            "-fsanitize=address,undefined",
                            "test/host/hmi_calibration.cpp", "-o", str(binary)],
                           cwd=ROOT, check=True, timeout=60)
            subprocess.run([str(binary)], cwd=ROOT, check=True, timeout=60)

    def test_shared_presentation_policy(self):
        with tempfile.TemporaryDirectory(prefix="flow-nextion-policy-") as directory:
            binary = Path(directory) / "test"
            subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-I.",
                            "test/host/nextion_config_presentation.cpp", "-o", str(binary)],
                           cwd=ROOT, check=True, timeout=60)
            subprocess.run([str(binary)], cwd=ROOT, check=True, timeout=60)

    def test_small_display_native_page_contract(self):
        source = ROOT / "nextion/releases/7.0.0/FlowIO_Nextion_NX4832K035_011-7.0.0/source/app.toml"
        with source.open("rb") as stream:
            pages = tomllib.load(stream)["pages"]
        self.assertEqual(pages, ["globals", "pageHome", "pageKeyPad", "pageKeyBoard",
                                 "pageHomeSwtch", "pageCfgMenu", "pageReboot", "pageAlarms",
                                 "pageCalib"])

    def test_pagination_and_encoding_on_both_uart_drivers(self):
        for source, include in (("src", "include"),
                                ("NextionRemoteDisplay/src", "NextionRemoteDisplay/include")):
            with self.subTest(source=source), tempfile.TemporaryDirectory(prefix="flow-nextion-uart-") as directory:
                binary = Path(directory) / "test"
                build = ["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
                         "-fsanitize=address,undefined",
                         "-DARDUINOJSON_ENABLE_ARDUINO_STRING=0",
                         "-DARDUINOJSON_ENABLE_ARDUINO_STREAM=0",
                         "-DARDUINOJSON_ENABLE_ARDUINO_PRINT=0",
                         "-DARDUINOJSON_ENABLE_PROGMEM=0",
                         "-Itest/host/nextion_stubs", f"-I{source}", f"-I{include}", "-Iinclude",
                         "-I.pio/libdeps/Flowio-waveshare-esp32-s3/ArduinoJson/src",
                         "test/host/nextion_presentation_uart.cpp",
                         f"{source}/Modules/HMIModule/Drivers/NextionDriver.cpp",
                         f"{source}/Modules/HMIModule/Drivers/NextionDisplayIdentity.cpp",
                         "-o", str(binary)]
                for command in (build, [str(binary)]):
                    result = subprocess.run(command, cwd=ROOT, capture_output=True, text=True, timeout=60)
                    self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
