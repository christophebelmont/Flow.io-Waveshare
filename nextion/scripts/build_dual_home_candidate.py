#!/usr/bin/env python3
"""Stage ONE dual-Home Nextion 800x480 project, with untouched Origin pages.

The first nine native pages are read byte-for-byte from Christophe's HMI
extraction. Page 9 is a deliberately blank reservation; page 10 is the Anim
Home derived by build_anim_candidate.py. New images/global variables append
after Origin resources; no OTA file, release, or original master is modified.
"""
from __future__ import annotations

import argparse
from pathlib import Path
import re
import shutil
import tomllib

ORIGIN_PAGES = (
    "globals", "pageHome", "pageCfgMenu", "Splash", "pageReboot",
    "pageKeyBoard", "pageKeyPad", "pageAlarms", "pageHelp",
)
RESERVED_PAGE = "page09"
ANIM_PAGE = "pageHomeAnim"
DUAL_MARKER = "vaDualHome"


def _append_toml_array(text: str, key: str, extra: tuple[str, ...]) -> str:
    pattern = re.compile(rf"(?ms)^({re.escape(key)} = \[)(.*?)(^\])")
    match = pattern.search(text)
    if not match:
        raise ValueError(f"{key} array missing")
    current = match.group(2).rstrip()
    if current and not current.endswith(","):
        raise ValueError(f"unsafe {key} formatting: final comma missing")
    appended = "".join(f'    "{name}",\n' for name in extra)
    replacement = match.group(1) + current + "\n" + appended + match.group(3)
    return text[:match.start()] + replacement + text[match.end():]


def verify(origin: Path, combined: Path) -> None:
    origin_app = tomllib.loads((origin / "app.toml").read_text(encoding="utf-8"))
    combined_app = tomllib.loads((combined / "app.toml").read_text(encoding="utf-8"))
    if tuple(origin_app["pages"]) != ORIGIN_PAGES:
        raise AssertionError("Origin HMI page IDs changed; refusing to stage")
    if tuple(combined_app["pages"]) != ORIGIN_PAGES + (RESERVED_PAGE, ANIM_PAGE):
        raise AssertionError("page09 must be index 9 and pageHomeAnim index 10")
    if tuple(combined_app["pictures"][:len(origin_app["pictures"])]) != tuple(origin_app["pictures"]):
        raise AssertionError("Origin picture IDs shifted")
    if combined_app["fonts"] != origin_app["fonts"] + ["AnimFrench20"]:
        raise AssertionError("Origin font IDs shifted or Anim font missing")
    for font in origin_app["fonts"]:
        path = Path("fonts") / (font + ".zi")
        if (origin / path).read_bytes() != (combined / path).read_bytes():
            raise AssertionError(f"Origin font bytes changed: {font}")
    if len(combined_app["pictures"]) != len(origin_app["pictures"]) + 2:
        raise AssertionError("Anim must append exactly two pictures")

    # Origin's nine page scripts AND component definitions must not change.
    for name in ORIGIN_PAGES:
        for ext in (".nx", ".page.toml"):
            relative = Path("pages") / (name + ext)
            if (origin / relative).read_bytes() != (combined / relative).read_bytes():
                if name == "globals" and ext == ".page.toml":
                    old = (origin / relative).read_bytes()
                    new = (combined / relative).read_bytes()
                    if new.startswith(old) and b'name = "vaDualHome"' in new:
                        continue
                raise AssertionError(f"Origin page changed: {relative}")
    for picture in origin_app["pictures"]:
        path = Path("pictures") / (picture + ".png")
        if (origin / path).read_bytes() != (combined / path).read_bytes():
            raise AssertionError(f"Origin picture changed: {picture}")

    spare = (combined / "pages" / "page09.page.toml").read_text(encoding="utf-8")
    spare_nx = (combined / "pages" / "page09.nx").read_text(encoding="utf-8")
    if 'name = "page09"' not in spare or "[[component]]" in spare or spare_nx.strip():
        raise AssertionError("page09 must be a truly empty reserved page")
    anim = (combined / "pages" / "pageHomeAnim.nx").read_text(encoding="utf-8")
    if "on pageHomeAnim.load:" not in anim or "on pageHome.load:" in anim:
        raise AssertionError("Anim Home load event not renamed")
    if "printh 23 02 50 00" not in anim or "printh 23 03 60 12 01" not in anim:
        raise AssertionError("Anim Home must preserve HomeSync and negotiate telemetry")
    marker = (combined / "pages" / "globals.page.toml").read_text(encoding="utf-8")
    if marker.count('name = "vaDualHome"') != 1:
        raise AssertionError("dual-Home capability marker missing or duplicated")
    print("[DUAL HOME] PASS: page09 reserved, pageHomeAnim at index 10")
    print("[DUAL HOME] PASS: all nine Origin page scripts/components and resource IDs unchanged")


def assemble(origin: Path, anim: Path, destination: Path) -> None:
    if destination.exists():
        raise FileExistsError(f"destination exists: {destination}")
    if not (origin / "app.toml").is_file() or not (anim / "app.toml").is_file():
        raise FileNotFoundError("provide two extracted nxwright source directories")
    origin_app = tomllib.loads((origin / "app.toml").read_text(encoding="utf-8"))
    anim_app = tomllib.loads((anim / "app.toml").read_text(encoding="utf-8"))
    if tuple(origin_app["pages"]) != ORIGIN_PAGES:
        raise ValueError("Origin HMI no longer has the expected nine pages")
    if (anim_app["pages"] != origin_app["pages"] or
            anim_app["fonts"] != origin_app["fonts"] + ["AnimFrench20"]):
        raise ValueError("Anim must preserve Origin and append one ISO French font")
    new_pics = tuple(p for p in anim_app["pictures"] if p not in origin_app["pictures"])
    if len(new_pics) != 2 or anim_app["pictures"] != origin_app["pictures"] + list(new_pics):
        raise ValueError("Anim candidate must append exactly two pictures")

    shutil.copytree(origin, destination)
    try:
        # Resource additions are append-only and therefore preserve Origin IDs.
        for picture in new_pics:
            shutil.copy2(anim / "pictures" / (picture + ".png"),
                         destination / "pictures" / (picture + ".png"))
        shutil.copy2(anim / "fonts/AnimFrench20.zi",
                     destination / "fonts/AnimFrench20.zi")
        global_page = destination / "pages" / "globals.page.toml"
        original_globals = global_page.read_text(encoding="utf-8")
        anim_globals = (anim / "pages" / "globals.page.toml").read_text(encoding="utf-8")
        if not anim_globals.startswith(original_globals):
            raise ValueError("Anim candidate changed existing Origin global components")
        if DUAL_MARKER in anim_globals:
            raise ValueError("duplicate dual-Home marker")
        global_page.write_text(
            anim_globals +
            '\n[[component]]\nname = "vaDualHome"\ntype = "variable"\n'
            'vscope = 1\nval = 1\n', encoding="utf-8")

        (destination / "pages" / "page09.page.toml").write_text(
            '[page]\nname = "page09"\ntype = "page"\n'
            'x = 0\ny = 0\nw = 800\nh = 480\nsta = 0\n',
            encoding="utf-8")
        (destination / "pages" / "page09.nx").write_text("", encoding="utf-8")

        anim_page = (anim / "pages" / "pageHome.page.toml").read_text(encoding="utf-8")
        renamed_page, n = re.subn(r'(?m)^name = "pageHome"$',
                                  'name = "pageHomeAnim"', anim_page, count=1)
        if n != 1 or 'name = "pageHome"' in renamed_page:
            raise ValueError("cannot rename Anim page header")
        (destination / "pages" / "pageHomeAnim.page.toml").write_text(
            renamed_page, encoding="utf-8")

        anim_logic = (anim / "pages" / "pageHome.nx").read_text(encoding="utf-8")
        if "on pageHome.load:" not in anim_logic:
            raise ValueError("missing Anim Home load event")
        renamed_logic = re.sub(r'\bpageHome\b', "pageHomeAnim", anim_logic)
        (destination / "pages" / "pageHomeAnim.nx").write_text(
            renamed_logic, encoding="utf-8")

        app = (destination / "app.toml")
        text = app.read_text(encoding="utf-8")
        text = _append_toml_array(text, "pages", (RESERVED_PAGE, ANIM_PAGE))
        text = _append_toml_array(text, "pictures", new_pics)
        text = _append_toml_array(text, "fonts", ("AnimFrench20",))
        app.write_text(text, encoding="utf-8")
        verify(origin, destination)
    except BaseException:
        shutil.rmtree(destination, ignore_errors=True)
        raise


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--origin-extracted", type=Path, required=True)
    parser.add_argument("--anim-source", type=Path)
    parser.add_argument("--out", type=Path)
    parser.add_argument("--verify-existing", type=Path)
    args = parser.parse_args()
    if args.verify_existing:
        if args.anim_source or args.out:
            parser.error("--verify-existing cannot be used with --anim-source/--out")
        verify(args.origin_extracted, args.verify_existing)
    else:
        if not args.anim_source or not args.out:
            parser.error("--anim-source and --out are required")
        assemble(args.origin_extracted, args.anim_source, args.out)


if __name__ == "__main__":
    main()
