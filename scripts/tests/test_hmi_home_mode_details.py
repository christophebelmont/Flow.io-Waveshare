"""Compile the production Home metadata codec and check its legacy bit boundary."""
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class HomeModeDetailsTests(unittest.TestCase):
    def test_wire_values_and_legacy_preservation(self):
        source = r'''
#include "Core/Hmi/HmiHomeModeDetails.h"
#include <cassert>
int main() {
    const PoolDisinfectionMethod treatments[] = {
        PoolDisinfectionMethod::Disabled, PoolDisinfectionMethod::ChlorineBromine,
        PoolDisinfectionMethod::SaltElectrolysis, PoolDisinfectionMethod::ActiveOxygen};
    const PoolPhCorrection corrections[] = {
        PoolPhCorrection::Disabled, PoolPhCorrection::Minus, PoolPhCorrection::Plus};
    for (unsigned treatment = 0; treatment < 4; ++treatment) {
        for (unsigned ph = 0; ph < 3; ++ph) {
            const uint32_t details = hmiHomeDisinfectionBits(treatments[treatment]) |
                                     hmiHomePhCorrectionBits(corrections[ph]);
            assert(details == ((treatment << 19) | (ph << 21)));
            for (uint32_t legacy = 0; legacy < (1U << 19); ++legacy) {
                assert(((legacy | details) & ((1U << 19) - 1U)) == legacy);
                assert((legacy | details) < (1U << 23));
            }
        }
    }
    assert(hmiHomeDisinfectionBits(static_cast<PoolDisinfectionMethod>(255)) == 0);
    assert(hmiHomePhCorrectionBits(static_cast<PoolPhCorrection>(255)) == 0);
}
'''
        with tempfile.TemporaryDirectory(prefix="flow-hmi-modes-") as folder:
            main, binary = Path(folder) / "main.cpp", Path(folder) / "test"
            main.write_text(source)
            subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            "-fsanitize=address,undefined", "-Isrc", str(main),
                            "-o", str(binary)], cwd=ROOT, check=True)
            subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    unittest.main()
