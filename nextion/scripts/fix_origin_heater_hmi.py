#!/usr/bin/env python3
"""Correct the Origin heater identity through the authoritative HMI workflow.

The upstream 800x480 Home calls its visible Chauffage control btFill.
Rename that control to btHeater; reserve btFill for filling exclusively.
Do not invent a second visual control or change the page layout.
"""
import re

MODEL = "NX8048P050_011"


def patch_page(events, components):
    blocks = components.split("[[component]]")
    def component(name):
        return [i for i, block in enumerate(blocks)
                if re.search(r'^name = "' + name + r'"$', block, re.M)]

    old = component("btFill")
    heater = component("btHeater")
    label = component("t6")
    if len(label) != 1 or 'txt = "Chauffage"' not in blocks[label[0]]:
        raise ValueError("Cannot identify the original Chauffage label")
    if not heater:
        if len(old) != 1:
            raise ValueError("Cannot identify the original heater component")
        block = blocks[old[0]]
        # Verify the exact upstream control and adjacent label geometry.
        for marker in ('type = "dual-state-button"', 'x = 151', 'y = 239',
                       'w = 70', 'h = 70'):
            if marker not in block.splitlines():
                raise ValueError("Unexpected legacy btFill geometry")
        for marker in ('x = 140', 'y = 310'):
            if marker not in blocks[label[0]].splitlines():
                raise ValueError("Unexpected Chauffage label geometry")
        blocks[old[0]] = block.replace('name = "btFill"', 'name = "btHeater"', 1)
        events = re.sub(r'\bbtFill\b', 'btHeater', events)
    elif len(heater) != 1:
        raise ValueError("Ambiguous heater components")

    def set_event(name, event, body):
        nonlocal events
        pattern = r"^on " + name + r"\." + event + r":\n.*?(?=^on |\Z)"
        replacement = "on " + name + "." + event + ":\n" + body + "\n\n"
        events, count = re.subn(pattern, lambda _: replacement, events,
                                count=1, flags=re.M | re.S)
        if not count:
            if event != "up":
                raise ValueError("Missing touch event: " + name)
            anchor = "on bUpdateBt.down:"
            if anchor not in events:
                raise ValueError("Missing state refresh event")
            events = events.replace(anchor, replacement + anchor, 1)

    def set_state(name, bit):
        nonlocal events
        pattern = (r"(?m)^(    // bit [^\n]*\n)?"
                   r"    sys1=globals\.vaStates\.val\n"
                   r"    sys1=sys1/\d+\n    sys1=sys1%2\n    "
                   + name + r"\.val=sys1$")
        replacement = ("    // bit " + str(bit) + "\n"
                       "    sys1=globals.vaStates.val\n"
                       "    sys1=sys1/" + str(1 << bit) + "\n"
                       "    sys1=sys1%2\n    " + name + ".val=sys1")
        events, count = re.subn(pattern, lambda _: replacement, events)
        if count != 1:
            raise ValueError("Missing or ambiguous state binding: " + name)

    # Match the working Home controls: custom UART events only.
    heater_index = component("btHeater")[0]
    # nxwright omits default-valued sendkey on extraction. Preserve that
    # canonical representation so the strict roundtrip comparison succeeds.
    blocks[heater_index] = re.sub(
        r"(?m)^sendkey[ \t]*=[ \t]*[0-3][ \t]*\n", "", blocks[heater_index]
    )

    set_event("btHeater", "down", "  printh 23 03 60 11 01")
    set_event("btHeater", "up", "  vaPrevStates.val=-1\n  click bUpdateBt,1")
    set_state("btHeater", 11)
    # A separate, genuine filling control may be added by a later HMI edit.
    if component("btFill"):
        set_event("btFill", "down", "  printh 23 03 60 13 01")
        set_event("btFill", "up", "  vaPrevStates.val=-1\n  click bUpdateBt,1")
        set_state("btFill", 12)
    return events, "[[component]]".join(blocks)


def main():
    import hmi_reference as hmi
    hmi.prepare(MODEL)
    page = hmi.EDIT_ROOT / MODEL / "source/pages/pageHome.nx"
    layout = page.with_name("pageHome.page.toml")
    events, components = patch_page(page.read_text(encoding="utf-8"),
                                   layout.read_text(encoding="utf-8"))
    page.write_text(events, encoding="utf-8")
    layout.write_text(components, encoding="utf-8")
    hmi.apply(MODEL)


if __name__ == "__main__":
    main()
