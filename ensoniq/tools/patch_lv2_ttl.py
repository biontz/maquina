#!/usr/bin/env python3
"""Post-process DPF-generated MaquinaASR LV2 TTL so patch:Parameter <#disk>
advertises mod:fileTypes for Zynthian / MOD file browsers."""
from __future__ import annotations

from pathlib import Path
import sys

DISK_MARKER = "<urn:maquina:asr#disk>"


def patch_ttl(path: Path) -> None:
    text = path.read_text(encoding="utf-8")
    if DISK_MARKER not in text:
        return

    if "@prefix mod:" not in text:
        text = "@prefix mod:   <http://moddevices.com/ns/mod#> .\n" + text

    if 'mod:fileTypes "' not in text:
        old = "    rdfs:range atom:Path ."
        new = '    mod:fileTypes "img,ede,eda,hfe,efe,efa,iso,asrstate" ;\n    rdfs:range atom:Path .'
        if old in text:
            text = text.replace(old, new, 1)

    path.write_text(text, encoding="utf-8")


def main() -> int:
    if len(sys.argv) != 2:
        print(f"Usage: {sys.argv[0]} <MaquinaASR[_dsp].ttl>", file=sys.stderr)
        return 2
    p = Path(sys.argv[1])
    if p.exists():
        patch_ttl(p)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
