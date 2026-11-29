#!/usr/bin/env python3
"""Compile a P-series Nextion TFT with one narrowly scoped nxwright encoder fix.

The pinned nxwright code_entry calls gauge.attribute_place('pco2') before
consulting P_ENTRIES. The gauge _ENTRY table intentionally omits this T-series
attribute, but the P-series firmware has a real, writable pco2 entry (27,
shifted to 29 when the component uses an effect). The original 6.0 HMI uses
two such dynamic gauge colour assignments. Dropping them would change runtime
graphics. This adapter enables the P/E series entry ONLY; all other encoding
and validation is done unchanged by the installed pinned nxwright compiler.

Remove this adapter when upstream nxwright implements the P-series mapping.
"""
from __future__ import annotations

import sys

from nxwright.tft import component_types

_original_code_entry = component_types.code_entry


def p_gauge_code_entry(module, page_object, name: str, series: str) -> int:
    if name == "pco2" and series in ("P", "E") and (
        component_types.type_name(page_object) == "gauge"
    ):
        try:
            return _original_code_entry(module, page_object, name, series)
        except KeyError:
            # Use nxwright's own P-series entry definition (and exact effect
            # offset); do not invent hardware addresses or patch TFT bytes.
            entries = component_types.with_p_effect(module.P_ENTRIES, page_object)
            matches = [number for number, (attribute, *_) in entries.items()
                       if attribute == name]
            if len(matches) != 1:
                raise
            return matches[0]
    return _original_code_entry(module, page_object, name, series)


def main(argv: list[str]) -> int:
    if not argv or argv[0] != "compile":
        raise SystemExit("usage: nxwright_p_gauge_compat.py compile SOURCE OUTPUT [--download]")
    component_types.code_entry = p_gauge_code_entry
    from nxwright.tft.commands.compile import main as compile_main
    return compile_main(argv[1:])


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
