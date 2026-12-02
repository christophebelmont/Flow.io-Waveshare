"""Generate the compressed captive portal assets embedded in the firmware."""

from pathlib import Path
from sys import path as _sys_path
_sys_path.insert(0, str(Path.cwd() / 'shared' / 'build'))
from write_if_changed import generated_text_writer, write_text_if_changed
import gzip

try:
    Import("env")
except NameError:
    env = None

project_dir = (Path(env.subst("$PROJECT_DIR")) if env is not None else Path.cwd()) / "NextionRemoteDisplay"
source_dir = project_dir / "data" / "webinterface"
output = project_dir / "src" / "Core" / "Generated" / "ProvisioningPortalAssets_Generated.h"

assets = (
    ("light.html", "kLightHtml"),
    ("light.css", "kLightCss"),
    ("light.js", "kLightJs"),
    ("logo-flowio.png", "kFlowIoLogo"),
)

lines = [
    "#pragma once",
    "",
    "#include <stddef.h>",
    "#include <stdint.h>",
    "#include <string.h>",
    "",
    "namespace ProvisioningPortalAssets {",
    "struct Asset {",
    "    const char* path;",
    "    const char* contentType;",
    "    const uint8_t* data;",
    "    size_t size;",
    "};",
    "",
]

for filename, symbol in assets:
    # Reuse the official transparent Flow.io logo already present in the
    # main web UI; do not duplicate or redraw the brand artwork.
    source = (project_dir.parent / "data" / "webinterface" / filename
              if filename == "logo-flowio.png" else source_dir / filename)
    compressed = gzip.compress(source.read_bytes(), mtime=0)
    lines.append(f"static const uint8_t {symbol}[] = {{")
    for offset in range(0, len(compressed), 16):
        values = ", ".join(f"0x{value:02X}U" for value in compressed[offset : offset + 16])
        lines.append(f"    {values},")
    lines.append("};")

lines.extend(
    [
        "",
        "inline const Asset* find(const char* path)",
        "{",
        "    if (!path) return nullptr;",
        '    if (strcmp(path, "/webinterface/light.html") == 0) {',
        '        static const Asset asset{"/webinterface/light.html", "text/html; charset=utf-8", kLightHtml, sizeof(kLightHtml)};',
        "        return &asset;",
        "    }",
        '    if (strcmp(path, "/webinterface/light.css") == 0) {',
        '        static const Asset asset{"/webinterface/light.css", "text/css; charset=utf-8", kLightCss, sizeof(kLightCss)};',
        "        return &asset;",
        "    }",
        '    if (strcmp(path, "/webinterface/light.js") == 0) {',
        '        static const Asset asset{"/webinterface/light.js", "application/javascript; charset=utf-8", kLightJs, sizeof(kLightJs)};',
        "        return &asset;",
        "    }",
        '    if (strcmp(path, "/webinterface/logo-flowio.png") == 0) {',
        '        static const Asset asset{"/webinterface/logo-flowio.png", "image/png", kFlowIoLogo, sizeof(kFlowIoLogo)};',
        "        return &asset;",
        "    }",
        "    return nullptr;",
        "}",
        "}  // namespace ProvisioningPortalAssets",
        "",
    ]
)

output.parent.mkdir(parents=True, exist_ok=True)
write_text_if_changed(output, "\n".join(lines))
print(f"[generate_portal_assets] embedded compressed captive portal assets in {output}")
