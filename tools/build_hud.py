import argparse
import hashlib
import json
import shutil
import struct
import subprocess
import tempfile
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CLASS_NAME = "ManualGearboxHud"
PLACEHOLDER = "MANUAL_GEARBOX_BRIDGE"
TOOLS = [
    ("ffdec", "https://github.com/jindrapetrik/jpexs-decompiler/releases/download/version26.3.0/ffdec_26.3.0.zip",
     "35f4930eb7c380afe66f2117f90b006deac0631473ad7500bb39c78f68645ecd"),
    ("jre", "https://github.com/adoptium/temurin17-binaries/releases/download/jdk-17.0.20.1%2B1/OpenJDK17U-jre_x64_windows_hotspot_17.0.20.1_1.zip",
     "bc21a93923103cdaac93ee337b0ae4365e739fde36df823dd456bc67c8a9d352"),
]


def sha256(path):
    with open(path, "rb") as file:
        return hashlib.file_digest(file, "sha256").hexdigest()


def fetch_tools(folder):
    folder.mkdir(parents=True, exist_ok=True)
    for name, url, digest in TOOLS:
        target = folder / name
        marker = target / ".verified"
        if marker.is_file() and marker.read_text() == digest:
            continue
        archive = folder / (name + ".zip")
        if not archive.is_file() or sha256(archive) != digest:
            print(f"Downloading {name}")
            partial = archive.with_suffix(".part")
            urllib.request.urlretrieve(url, partial)
            if sha256(partial) != digest:
                partial.unlink()
                raise SystemExit(f"Checksum mismatch for {name}")
            partial.replace(archive)
        if target.exists():
            shutil.rmtree(target)
        with zipfile.ZipFile(archive) as package:
            package.extractall(target)
        marker.write_text(digest)
    java = next((folder / "jre").glob("*/bin/java.exe"))
    return java, folder / "ffdec" / "ffdec.jar"


def u30(value):
    out = bytearray()
    while True:
        byte = value & 0x7F
        value >>= 7
        out.append(byte | (0x80 if value else 0))
        if not value:
            return bytes(out)


def text(value):
    data = value.encode()
    return u30(len(data)) + data


def stub_abc(name):
    strings = [name, "flash.display", "Sprite", ""]
    pool = u30(0) + u30(0) + u30(0)
    pool += u30(len(strings) + 1) + b"".join(text(s) for s in strings)
    pool += u30(3) + bytes([0x16]) + u30(4) + bytes([0x16]) + u30(2)
    pool += u30(0)
    pool += u30(3) + bytes([0x07]) + u30(1) + u30(1) + bytes([0x07]) + u30(2) + u30(3)
    methods = u30(3) + b"".join(u30(0) + u30(0) + u30(0) + b"\0" for _ in range(3))
    classes = u30(1) + u30(1) + u30(2) + b"\x01" + u30(0) + u30(0) + u30(0) + u30(1) + u30(0)
    scripts = u30(1) + u30(2) + u30(1) + u30(1) + b"\x04" + u30(1) + u30(0)
    bodies = bytearray(u30(3))
    code = {0: bytes([0xD0, 0x30, 0xD0, 0x49, 0x00, 0x47]), 1: bytes([0x47]), 2: bytes([0xD0, 0x30, 0x47])}
    for method, body in code.items():
        bodies += u30(method) + u30(2) + u30(1) + u30(0) + u30(1) + u30(len(body)) + body + u30(0) + u30(0)
    return struct.pack("<HH", 16, 46) + pool + methods + u30(0) + classes + scripts + bytes(bodies)


def tag(code, payload=b""):
    return struct.pack("<HI", (code << 6) | 63, len(payload)) + payload


def stub_swf(name):
    body = bytes([0]) + struct.pack("<HH", 24 << 8, 1)
    body += tag(69, struct.pack("<I", 8)) + tag(82, struct.pack("<I", 1) + b"\0" + stub_abc(name)) + tag(1) + tag(0)
    return b"FWS" + bytes([10]) + struct.pack("<I", 8 + len(body)) + body


def tags(data):
    at = 8 + (5 + 4 * (data[8] >> 3) + 7) // 8 + 4
    while at + 2 <= len(data):
        header = struct.unpack_from("<H", data, at)[0]
        at += 2
        code, length = header >> 6, header & 63
        if length == 63:
            length = struct.unpack_from("<I", data, at)[0]
            at += 4
        yield code, data[at:at + length]
        at += length
        if code == 0:
            break


def layout_constants(layout):
    return "\n      ".join(f"private const {key.upper()}:Number = {value};" for key, value in layout.items())


def layout_header(layout):
    lines = ["#pragma once", "namespace mg::layout {"]
    lines += [f"constexpr double {key} = {float(value)!r};" for key, value in layout.items()]
    lines.append("}")
    return "\n".join(lines) + "\n"


def abc_header(abc):
    rows = [", ".join(f"0x{b:02x}" for b in abc[i:i + 16]) for i in range(0, len(abc), 16)]
    body = ",\n    ".join(rows)
    return ("#pragma once\n#include <array>\n#include <cstdint>\nnamespace mg::hud {\n"
            f"inline constexpr std::array<std::uint8_t, {len(abc)}> abc{{{{\n    {body}\n}}}};\n}}\n")


def compile_hud(java, ffdec, source, work):
    stub = work / "stub.swf"
    stub.write_bytes(stub_swf(CLASS_NAME))
    compiled = work / "compiled.swf"
    command = [str(java), "-Djava.awt.headless=true", "-jar", str(ffdec)]
    result = subprocess.run(command + ["-replace", str(stub), str(compiled), CLASS_NAME, str(source)],
                            capture_output=True, text=True)
    output = result.stdout + result.stderr
    if result.returncode != 0 or not compiled.is_file() or "error" in output.lower():
        raise SystemExit("HUD compilation failed:\n" + output)
    blocks = [payload for code, payload in tags(compiled.read_bytes()) if code == 82]
    if len(blocks) != 1:
        raise SystemExit("Compiled HUD has an unexpected layout")
    end = blocks[0].index(b"\0", 4)
    abc = blocks[0][end + 1:]
    if PLACEHOLDER.encode() not in abc:
        raise SystemExit("Compiled HUD lost its bridge placeholder")
    return abc


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", type=Path, default=ROOT / "build" / "generated")
    parser.add_argument("--tools", type=Path, default=ROOT / ".tools")
    args = parser.parse_args()
    layout = json.loads((ROOT / "hud" / "layout.json").read_text(encoding="utf-8"))
    source = (ROOT / "hud" / f"{CLASS_NAME}.as").read_text(encoding="utf-8")
    source = source.replace("__LAYOUT__", layout_constants(layout))
    java, ffdec = fetch_tools(args.tools)
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        script = work / f"{CLASS_NAME}.as"
        script.write_text(source, encoding="utf-8")
        abc = compile_hud(java, ffdec, script, work)
    args.out.mkdir(parents=True, exist_ok=True)
    (args.out / "layout.hpp").write_text(layout_header(layout), encoding="utf-8")
    (args.out / "hud_abc.hpp").write_text(abc_header(abc), encoding="utf-8")
    print(f"HUD bytecode: {len(abc)} bytes")


if __name__ == "__main__":
    main()
