#!/usr/bin/env python3
"""Writes game/System/MacPort.ini: the game's System.ini with the values in src/Port/Mac/MacPort.ini replaced."""
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
SYSTEM = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "game" / "System"


def section_of(line):
    line = line.strip()
    return line[1:-1].lower() if line.startswith("[") and line.endswith("]") else None


overrides = {}
section = None
for line in (ROOT / "src" / "Port" / "Mac" / "MacPort.ini").read_text().splitlines():
    if line.startswith(";") or not line.strip():
        continue
    if section_of(line) is not None:
        section = section_of(line)
        continue
    key, value = line.split("=", 1)
    overrides[(section, key.lower())] = value

data = (SYSTEM / "System.ini").read_bytes().decode("latin-1")
output = []
section = None
done = set()
for line in data.splitlines(keepends=True):
    body = line.rstrip("\r\n")
    ending = line[len(body):]
    # the client and render device read their config under their own class names
    if section_of(body) == "xboxdrv.xboxclient":
        body = "[MacDrv.MacClient]"
    if section_of(body) == "d3ddrv.d3drenderdevice":
        body = "[MacDrv.MacRenderDevice]"
    if section_of(body) is not None:
        section = section_of(body)
    elif "=" in body and not body.startswith(";"):
        key = body.split("=", 1)[0]
        name = (section, key.lower())
        if name in overrides and name not in done:
            body = key + "=" + overrides[name]
            done.add(name)
    output.append(body + ending)

missing = set(overrides) - done
if missing:
    sys.exit(f"keys not found in System.ini: {sorted(missing)}")
(SYSTEM / "MacPort.ini").write_bytes("".join(output).encode("latin-1"))
print(f"wrote {SYSTEM / 'MacPort.ini'}")
