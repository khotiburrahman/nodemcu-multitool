#!/usr/bin/env python3
"""Minify and gzip web_source/index.html into src/nodemcu_multitool/web_ui.h."""
import gzip
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "web_source", "index.html")
DST = os.path.join(ROOT, "src", "nodemcu_multitool", "web_ui.h")


def minify_html(html: str) -> str:
    html = re.sub(r"<!--.*?-->", "", html, flags=re.S)
    html = re.sub(r"\n\s+", "\n", html)
    html = re.sub(r">\s+<", "><", html)
    return html.strip()


def main() -> None:
    with open(SRC, "r", encoding="utf-8") as f:
        raw = f.read()

    minified = minify_html(raw).encode("utf-8")
    compressed = gzip.compress(minified, compresslevel=9)

    lines = []
    for i in range(0, len(compressed), 16):
        chunk = ", ".join(f"0x{b:02X}" for b in compressed[i : i + 16])
        lines.append(f"  {chunk}")

    header = (
        "#pragma once\n"
        "#include <Arduino.h>\n\n"
        f"// Auto-generated from web_source/index.html ({len(raw)} B -> {len(minified)} B min -> {len(compressed)} B gz)\n"
        f"const size_t INDEX_HTML_GZ_LEN = {len(compressed)};\n"
        "const uint8_t INDEX_HTML_GZ[] PROGMEM = {\n"
        + ",\n".join(lines)
        + "\n};\n"
    )

    with open(DST, "w", encoding="utf-8") as f:
        f.write(header)

    print(f"OK: {SRC} ({len(raw)} B) -> {DST} ({len(compressed)} B gzip)")


if __name__ == "__main__":
    main()
