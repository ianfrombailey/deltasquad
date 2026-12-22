#!/usr/bin/env python3
"""Writes game/System/<Port>Port.ini: the game's System.ini with the values in src/Port/<Port>/<Port>Port.ini replaced.

usage: make_port_ini.py [--port Mac|Vita] [System folder]. the port is Mac when not given.
"""
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
args = sys.argv[1:]
PORT = "Mac"
if args[:1] == ["--port"]:
    PORT = args[1]
    args = args[2:]
SYSTEM = pathlib.Path(args[0]) if args else ROOT / "game" / "System"
INI = PORT + "Port.ini"


def section_of(line):
    line = line.strip()
    return line[1:-1].lower() if line.startswith("[") and line.endswith("]") else None


overrides = {}
# Key+=Value lines go in ahead of the game's own lines for that key, so the port's search paths come first
inserts = {}
section = None
for line in (ROOT / "src" / "Port" / PORT / INI).read_text().splitlines():
    if line.startswith(";") or not line.strip():
        continue
    if section_of(line) is not None:
        section = section_of(line)
        continue
    key, value = line.split("=", 1)
    if key.endswith("+"):
        inserts.setdefault((section, key[:-1].lower()), []).append(key + "=" + value)
        continue
    overrides[(section, key.lower())] = value

data = (SYSTEM / "System.ini").read_bytes().decode("latin-1")
# the pc game's System.ini keeps the audio settings under ALAudio, where the xbox one has its own section
XBOX_CLIENT = any(section_of(l) == "xboxdrv.xboxclient" for l in data.splitlines())
XBOX_AUDIO = any(section_of(l) == "xboxaudio.xboxaudiosubsystem" for l in data.splitlines())
# the keys of the pc client section, so only missing ones are added
PC_CLIENT_KEYS = set()
_in = False
for _line in data.splitlines():
    if section_of(_line) is not None:
        _in = section_of(_line) == "windrv.windowsclient"
    elif _in and "=" in _line and not _line.startswith(";"):
        PC_CLIENT_KEYS.add(_line.split("=", 1)[0].strip().lower())
output = []
section = None
done = set()
for line in data.splitlines(keepends=True):
    body = line.rstrip("\r\n")
    ending = line[len(body):]
    # the client, render device and audio read their config under their own class names
    if section_of(body) == "xboxdrv.xboxclient":
        body = "[PortDrv.PortClient]"
    # the pc game's System.ini keeps the client settings (bloom, blur, distortion, bump mapping) under WinDrv
    if not XBOX_CLIENT and section_of(body) == "windrv.windowsclient":
        body = "[PortDrv.PortClient]"
        output.append(body + ending)
        # settings the xbox client section has that the pc one lacks
        for extra in ("HWCull=1", "FrameFXDisabled=False", "NoHUD=False"):
            if extra.split("=")[0].lower() not in PC_CLIENT_KEYS:
                output.append(extra + ending)
        section = section_of(body)
        continue
    if section_of(body) == "d3ddrv.d3drenderdevice":
        body = "[PortDrv.PortRenderDevice]"
    if section_of(body) == "xboxaudio.xboxaudiosubsystem" or (not XBOX_AUDIO and section_of(body) == "alaudio.alaudiosubsystem"):
        body = "[PortDrv.PortAudioSubsystem]"
    if section_of(body) is not None:
        section = section_of(body)
    elif "=" in body and not body.startswith(";"):
        key = body.split("=", 1)[0]
        name = (section, key.lower())
        base = (section, key.rstrip("+").lower())
        if base in inserts and base not in done:
            output += [extra + ending for extra in inserts[base]]
            done.add(base)
        if name in overrides and name not in done:
            body = key + "=" + overrides[name]
            done.add(name)
    output.append(body + ending)

missing = (set(overrides) | set(inserts)) - done
if missing:
    sys.exit(f"keys not found in System.ini: {sorted(missing)}")
(SYSTEM / INI).write_bytes("".join(output).encode("latin-1"))
print(f"wrote {SYSTEM / INI}")
