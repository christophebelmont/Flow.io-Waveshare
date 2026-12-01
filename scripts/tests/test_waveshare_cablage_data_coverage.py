#!/usr/bin/env python3
"""Regression for the full Waveshare ConfigStore -> Cablage/Data diffusion coverage."""
import json
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


def source(path):
    return (ROOT / path).read_text(encoding="utf-8")


class WaveshareCablageDataCoverageTests(unittest.TestCase):
    def test_all_analog_and_digital_value_identifiers_are_stable(self):
        values = json.loads(source("src/Core/Values/catalog.json"))["values"]
        refs = {entry["reference"]: entry for entry in values}
        ids = [entry["id"] for entry in values]
        self.assertEqual(len(ids), len(set(ids)))
        for slot in range(24):
            ref = f"a{slot:02d}"
            self.assertEqual(refs[ref]["id"], slot)
            self.assertEqual(refs[ref]["topic"], f"rt/io/input/{ref}")
        for slot in range(16):
            for suffix, base in (("count", 32), ("rate", 48), ("total", 64),
                                 ("flow", 80), ("state", 160)):
                ref = f"i{slot:02d}.{suffix}"
                self.assertEqual(refs[ref]["id"], base + slot)
        generated = source("src/Core/Generated/DataValueCatalog_Generated.h")
        for slot in range(21, 24):
            self.assertIn(f'{{{slot}, "a{slot:02d}"', generated)
        for slot in range(13, 16):
            for base, suffix in ((32, "count"), (48, "rate"),
                                 (64, "total"), (80, "flow"), (160, "state")):
                self.assertIn(f'{{{base+slot}, "i{slot:02d}.{suffix}"', generated)

    def test_ioslots_are_all_real_endpoints_not_just_domain_bindings(self):
        server = source("src/Modules/Network/WebInterfaceModule/WebInterfaceServer.cpp")
        js = source("data/webinterface/app.js")
        self.assertIn("void waveshareForEachIoEndpoint_", server)
        for base in ("IO_ID_AI_BASE", "IO_ID_DI_BASE", "IO_ID_DO_BASE"):
            self.assertIn(base, server)
        self.assertIn("waveshareForEachIoEndpoint_(ioSvc,", server)
        self.assertIn("waveshareDomainForIoEndpoint_(ioId)", server)
        self.assertIn("snapshot.ioTotal", server)
        self.assertIn("ioRuntime.get(Number(row && row.io_id))", js)
        self.assertIn(".sort(ioCablageSlotCompare)", js)
        self.assertIn("analog_in: 'a', digital_in: 'i', digital_out: 'd'", js)

    def test_domain_slots_keep_only_real_pool_roles(self):
        server = source("src/Modules/Network/WebInterfaceModule/WebInterfaceServer.cpp")
        domain = source("src/Domain/Pool/PoolDomain.h")
        self.assertIn("kDomainIoSlots[]", domain)
        self.assertIn("kDomainSlots[]", domain)
        self.assertIn("for (size_t i = 0U; i < WaveshareIoResponseSnapshot::kDomainSlotCount; ++i)", server)
        self.assertIn('response.print("],\\\"domain_slots\\\":[");', server)


if __name__ == "__main__":
    unittest.main()
