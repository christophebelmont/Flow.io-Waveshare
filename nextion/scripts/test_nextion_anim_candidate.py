#!/usr/bin/env python3
"""Check that Anim is an additive skin, not a second functional HMI master."""
from __future__ import annotations

import argparse
from pathlib import Path
import re
import tomllib

ORIGIN_COMMANDS = {
    "animFiltration": "printh 23 03 60 09 01",
    "animPH": "printh 23 03 60 07 01",
    "animTraitement": "printh 23 03 60 08 01",
    "animMode": "printh 23 03 60 0A 01",
    "animEclairage": "printh 23 03 60 0E 01",
    "animRobot": "printh 23 03 60 0F 01",
}
PAGES = ("pageHome", "pageCfgMenu", "Splash", "pageReboot",
         "pageKeyBoard", "pageKeyPad", "pageAlarms", "pageHelp", "globals")


def component_list(path: Path) -> list[dict]:
    return tomllib.loads(path.read_text(encoding="utf-8"))["component"]


def events(path: Path) -> dict[str, str]:
    text = path.read_text(encoding="utf-8")
    starts = list(re.finditer(r"(?m)^on ([^:\n]+):\n", text))
    return {match.group(1): text[match.end():starts[i + 1].start()].strip()
            if i + 1 < len(starts) else text[match.end():].strip()
            for i, match in enumerate(starts)}


def verify(origin: Path, anim: Path) -> None:
    orig_app = tomllib.loads((origin / "app.toml").read_text(encoding="utf-8"))
    anim_app = tomllib.loads((anim / "app.toml").read_text(encoding="utf-8"))
    assert orig_app["screen"] == anim_app["screen"] == "NX8048P050"
    assert orig_app["pages"] == anim_app["pages"]
    assert orig_app["fonts"] == anim_app["fonts"]
    assert len(anim_app["pictures"]) == len(orig_app["pictures"]) + 2
    assert anim_app["pictures"][:len(orig_app["pictures"])] == orig_app["pictures"]
    for page in PAGES:
        if page == "pageHome":
            continue
        for ext in (".nx", ".page.toml"):
            old = origin / "pages" / (page + ext)
            new = anim / "pages" / (page + ext)
            if old.exists():
                if page == "globals" and ext == ".page.toml":
                    # Anim may append global telemetry variables, never alter Origin
                    # names/IDs/default values or the original component order.
                    original = component_list(old)
                    derivative = component_list(new)
                    assert derivative[:len(original)] == original, (
                        "Anim changed Origin's global components")
                    extra = derivative[len(original):]
                    required = (
                        "vaAnPrBar", "vaAnM3", "vaAnPHpc", "vaAnORpc",
                        "vaAnWX", "vaAnFlow", "vaAnRPM", "vaAnPACsp",
                        "vaAnIdx")
                    assert tuple(c["name"] for c in extra) == required
                    assert all(c["type"] == "variable" and c["vscope"] == 1
                               and c["sta"] == 1 for c in extra)
                else:
                    assert new.exists() and old.read_bytes() == new.read_bytes(), (
                        f"Anim modified Origin's functional page: {page}{ext}")
    before = component_list(origin / "pages/pageHome.page.toml")
    after = component_list(anim / "pages/pageHome.page.toml")
    assert len(after) > len(before)
    # Native component IDs/order/types are not renumbered, removed or mutated.
    for i, old in enumerate(before):
        new = after[i]
        assert old["name"] == new["name"], (i, old["name"], new["name"])
        differences = {k for k in old.keys() | new.keys()
                       if old.get(k) != new.get(k)}
        assert differences <= {"x", "y", "w", "h"}, (
            "native component properties mutated", old["name"], differences)
    names = [obj["name"] for obj in after]
    assert len(names) == len(set(names)), "duplicate Nextion component name"
    for obj in after[len(before):]:
        if obj["type"] == "hotspot":
            assert obj["x"] >= 0 and obj["y"] >= 0
            assert obj["x"] + obj["w"] <= 800 and obj["y"] + obj["h"] <= 480
    original_events = events(origin / "pages/pageHome.nx")
    candidate_events = events(anim / "pages/pageHome.nx")
    assert set(original_events) <= set(candidate_events)
    for name in ("btPump.down", "btPHPump.down", "btCHLPump.down",
                 "btWaterTemp.down", "btLight.down", "btRobot.down",
                 "bMenu.up", "btAlarms.up"):
        assert original_events[name] in candidate_events[name], name
    # UART/UDP contract preserved; all new commands already exist in Origin.
    for hotspot, command in ORIGIN_COMMANDS.items():
        event = hotspot + ".down"
        assert event in candidate_events
        assert command in candidate_events[event], event
        assert command in (origin / "pages/pageHome.nx").read_text(
            encoding="utf-8"), f"new unapproved serial action: {command}"
    for hotspot, target in (("animAlertes", "pageAlarms"),
                            ("animReglages", "pageCfgMenu")):
        assert f"page {target}" in candidate_events[hotspot + ".up"]
    assert "animChauffage.down" not in candidate_events, (
        "Origin has no active heating command: do not invent one")
    assert "globals.vaStates.val/2" in candidate_events["tmAnimDose.timer"]
    assert "globals.vaStates.val/4" in candidate_events["tmAnimDose.timer"]
    assert "tmPropeller.en=sys1" in candidate_events["bUpdateBt.down"]
    assert "tmPropeller" in names and "tmAnimDose" in names
    # The approved counter requires two independent live readings.
    # No hard-coded index or volume is allowed in the candidate wallpaper.
    index_obj = next(obj for obj in after if obj["name"] == "tAnIdx")
    volume_obj = next(obj for obj in after if obj["name"] == "tAnM3")
    for obj in (index_obj, volume_obj):
        assert obj["type"] == "text" and obj["txt"] == "--"
        assert obj["sta"] == 3 and obj["txt_maxl"] >= 20
        assert 0 <= obj["x"] < 800 and 0 <= obj["y"] < 480
        assert obj["x"] + obj["w"] <= 800 and obj["y"] + obj["h"] <= 480
    assert index_obj["y"] + index_obj["h"] <= volume_obj["y"]
    gauge_event = candidate_events["bUpdateGauge.down"]
    assert "tAnIdx.txt=globals.vaAnIdx.txt" in gauge_event
    assert "tAnM3.txt=globals.vaAnM3.txt" in gauge_event
    assert "tAnIdx.txt=globals.vaAnM3.txt" not in gauge_event
    assert "tAnM3.txt=globals.vaAnIdx.txt" not in gauge_event
    # The operating mode is a separate, live label driven by Flow.io state.
    # It must never be confused with the filtration ON/OFF state.
    mode = next(obj for obj in after if obj["name"] == "tMode")
    assert mode["type"] == "text" and mode["w"] >= 100 and mode["h"] >= 30
    assert 0 <= mode["x"] <= 800 - mode["w"]
    assert 0 <= mode["y"] <= 480 - mode["h"]
    home_state = candidate_events["bUpdateBt.down"]
    for expression in (
        "sys2=globals.vaStates.val/8",
        'tMode.txt="Manuel"',
        'tMode.txt="Auto"',
        "sys1=globals.vaStates.val/64",
        'tMode.txt="Hiver"',
    ):
        assert expression in home_state, f"Origin mode mapping missing: {expression}"
    assert home_state.index('tMode.txt="Manuel"') < home_state.index('tMode.txt="Auto"')
    assert home_state.index('tMode.txt="Auto"') < home_state.index('tMode.txt="Hiver"')
    assert "vis tMode,0" not in candidate_events["pageHome.load"]
    assert "vis tMode,0" not in candidate_events["pageHome.loadend"]
    assert "vis tMode,0" not in home_state
    assert "vaPrevStates.val=-1" in candidate_events["pageHome.load"]
    assert "printh 23 03 60 0A 01" in candidate_events["animMode.down"]
    assert "printh 23 03 60 09 01" not in candidate_events["animMode.down"]
    # Capability handshake must be after PAGE=HOME and before SYNC.
    home_load = candidate_events["pageHome.load"]
    assert home_load.index("printh 23 02 50 00") < home_load.index("printh 23 03 60 12 01")
    assert home_load.index("printh 23 03 60 12 01") < home_load.index("printh 23 03 60 03 00")
    # Candidate must never overwrite any existing native image.
    for name in orig_app["pictures"]:
        path = "pictures/" + name + ".png"
        assert (origin / path).read_bytes() == (anim / path).read_bytes(), path
    print("PASS: Origin component IDs/order, original events, fonts, pages, native images")
    print("PASS: UART/UDP touch actions and separate filtration/mode controls")
    print("PASS: live Origin mode values Manuel / Auto / Hiver retained and visible on Anim")
    print("PASS: independent live water-counter index and cumulative m3, no dummy values")
    print("PASS: Anim candidate is derived-only; no invented heating command")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--origin", required=True, type=Path)
    parser.add_argument("--anim", required=True, type=Path)
    args = parser.parse_args()
    verify(args.origin, args.anim)


if __name__ == "__main__":
    main()
