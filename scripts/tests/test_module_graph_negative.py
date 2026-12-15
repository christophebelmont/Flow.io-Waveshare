"""Host compiler regression: invalid graphs must fail static_assert."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

class ModuleGraphNegativeTest(unittest.TestCase):
    def test_graph_compile_failures(self):
        compiler = os.environ.get("CXX") or shutil.which("g++") or shutil.which("clang++")
        if not compiler:
            self.skipTest("No host C++ compiler; firmware static assertions remain active")
        cases = {
            "valid": ("{1,true,edge,1},{2,true,nullptr,0}", True),
            "missing": ("{1,true,edge,1},{2,false,nullptr,0}", False),
            "cycle": ("{1,true,edge,1},{2,true,back,1}", False),
            "duplicate": ("{1,true,nullptr,0},{1,true,nullptr,0}", False),
            "self_cycle": ("{1,true,back,1}", False),
            "invalid_dependency_zero": ("{1,true,zero,1}", False),
            "invalid_dependency_limit": ("{1,true,limit,1}", False),
            "optional_absent": ("{1,true,optional,1},{2,false,nullptr,0}", True),
            "invalid": ("{0,true,nullptr,0}", False),
            "modbus_ha": ("{28,true,ha,1},{21,false,nullptr,0}", False),
        }
        with tempfile.TemporaryDirectory() as tmp:
            source = Path(tmp) / "check.cpp"
            for name, (nodes, valid) in cases.items():
                with self.subTest(name=name):
                    source.write_text(
                        '#include "shared/core/ModuleGraphValidation.h"\n'
                        'using namespace ModuleGraph;\n'
                        'constexpr Edge edge[]={{2,false}}, back[]={{1,false}}, ha[]={{21,false}}, zero[]={{0,false}}, limit[]={{36,false}}, optional[]={{2,true}};\n'
                        'constexpr Node nodes[]={' + nodes + '};\n'
                        'static_assert(validate(nodes,36).error == Error::None, "graph rejected");\n',
                        encoding="utf-8")
                    result = subprocess.run(
                        [compiler, "-std=c++14", "-I", str(ROOT), "-fsyntax-only", str(source)],
                        capture_output=True, text=True)
                    if valid:
                        self.assertEqual(result.returncode, 0, result.stderr)
                    else:
                        self.assertNotEqual(result.returncode, 0)
                        self.assertIn("graph rejected", result.stderr)

if __name__ == "__main__":
    unittest.main()
