"""Execute production public/raw reads and domain health while publication is hidden."""
from pathlib import Path
import subprocess
import tempfile
import unittest

from scripts.tests.test_io_boot_binding import function

ROOT = Path(__file__).resolve().parents[2]


class HiddenSensorStatusTest(unittest.TestCase):
    def test_publication_transitions_preserve_acquisition_and_real_faults(self):
        source = (ROOT / 'src/Modules/IOModule/IOModule.cpp').read_text()
        production = '\n'.join(function(source, signature) for signature in (
            'IoStatus IOModule::ioRuntimeStatus_',
            'IoStatus IOModule::ioReadAnalog_',
            'IoStatus IOModule::ioReadAnalogRaw_',
        ))
        harness = (ROOT / 'test/host/io_hidden_status.cpp').read_text()
        with tempfile.TemporaryDirectory() as tmp:
            cpp, exe = Path(tmp) / 'test.cpp', Path(tmp) / 'test'
            cpp.write_text(harness.replace('// PRODUCTION_FUNCTIONS', production))
            subprocess.run([
                'c++', '-std=c++17', '-Wall', '-Wextra', '-Werror',
                '-fsanitize=address,undefined', '-Isrc', '-Iinclude',
                str(cpp), 'src/Domain/DomainStatusServiceProvider.cpp',
                'src/Modules/IOModule/IOEndpoints/AnalogSensorEndpoint.cpp',
                '-o', str(exe),
            ], cwd=ROOT, check=True)
            subprocess.run([str(exe)], check=True)


if __name__ == '__main__':
    unittest.main()
