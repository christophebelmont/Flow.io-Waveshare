"""Shrink a JavaScript file for the ESP32 filesystem image without changing what it does.

Only what the language ignores is removed: the indentation at the start of a
line, empty lines and lines holding nothing but a ``//`` comment. Text inside
template literals (``...``) and block comments is copied unchanged, because
there a line break or a space is part of the content. Strings in quotes and
regular expressions cannot span lines, so a line never starts inside them.

The source file keeps its layout; only the copy written into the image is
shrunk.
"""

from __future__ import annotations


def _line_start_states(source: str) -> list[bool]:
    """For each line, whether it starts inside a template literal or a block comment."""
    states: list[bool] = []
    # Stack of open template literals; each entry counts the braces opened in
    # its current ${ } expression (-1 while in the literal text itself).
    templates: list[int] = []
    in_block = False
    quote = ""
    i = 0
    length = len(source)
    states.append(False)
    while i < length:
        char = source[i]
        nxt = source[i + 1] if i + 1 < length else ""
        in_template_text = bool(templates) and templates[-1] < 0
        if char == "\n":
            states.append(in_block or in_template_text)
            quote = ""
            i += 1
            continue
        if in_block:
            if char == "*" and nxt == "/":
                in_block = False
                i += 2
            else:
                i += 1
            continue
        if quote:
            if char == "\\":
                i += 2
            else:
                if char == quote:
                    quote = ""
                i += 1
            continue
        if in_template_text:
            if char == "\\":
                i += 2
            elif char == "`":
                templates.pop()
                i += 1
            elif char == "$" and nxt == "{":
                templates[-1] = 0
                i += 2
            else:
                i += 1
            continue
        # Code (top level or inside a ${ } expression).
        if char == "/" and nxt == "/":
            end = source.find("\n", i)
            i = length if end < 0 else end
            continue
        if char == "/" and nxt == "*":
            in_block = True
            i += 2
            continue
        if char in "'\"":
            quote = char
        elif char == "`":
            templates.append(-1)
        elif templates and char == "{":
            templates[-1] += 1
        elif templates and char == "}":
            if templates[-1] == 0:
                templates[-1] = -1
            else:
                templates[-1] -= 1
        i += 1
    return states


def minify_js(source: str) -> str:
    lines = source.split("\n")
    states = _line_start_states(source)
    out: list[str] = []
    for line, inside in zip(lines, states):
        if inside:
            out.append(line)
            continue
        stripped = line.strip()
        if not stripped or stripped.startswith("//"):
            continue
        out.append(stripped)
    return "\n".join(out) + "\n"
