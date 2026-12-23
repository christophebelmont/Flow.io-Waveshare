"""Every refusal reason must be displayable on the Nextion and translated on the Web."""
from pathlib import Path
import json
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class PoolRefusalTextTests(unittest.TestCase):
    def test_nextion_and_web_texts(self):
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / 'test'
            subprocess.run(['c++', '-std=c++17', '-Wall', '-Wextra', '-Werror', '-Isrc', '-Iinclude',
                            '-I.pio/libdeps/Flowio-waveshare-esp32-s3/ArduinoJson/src',
                            'test/host/hmi_refusal_text.cpp', '-o', str(binary)], cwd=ROOT, check=True)
            output = subprocess.run([str(binary)], check=True, capture_output=True, text=True).stdout
        reasons = {'refusal.' + line.split('|')[0] for line in output.splitlines()}
        for locale in ('fr', 'en'):
            texts = json.loads((ROOT / f'data/webinterface/i18n/{locale}.json').read_text(encoding='utf-8'))
            texts = texts.get('translations', texts)
            found = {key: text for key, text in texts.items() if key.startswith('refusal.')}
            self.assertEqual(set(found), reasons)
            for key, text in found.items():
                named = key == 'refusal.filtration_needed' or (
                    key.startswith('refusal.dependency_') and key != 'refusal.dependency_invalid')
                self.assertEqual('{device}' in text, named, key)


if __name__ == '__main__':
    unittest.main()
