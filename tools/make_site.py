#!/usr/bin/env python3
"""빌드 결과와 site/를 합쳐 설치 페이지를 만든다.

    python tools/make_site.py <arduino-cli --output-dir> <boot_app0.bin> <결과 폴더>
"""
import hashlib, json, pathlib, re, shutil, sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
APP, NVS = 0x10000, (0x9000, 0xE000)


def image(boot, parts, app0, app):
    """플래시 맨 앞부터의 전체 이미지. 빈 곳은 0xFF."""
    out = bytearray(b"\xff" * APP)
    for at, data, end in [(0, boot, 0x8000), (0x8000, parts, 0x9000), (0xE000, app0, APP)]:
        if at + len(data) > end:
            raise SystemExit(f"{at:#x}에 넣을 파일이 너무 커요: {len(data)}")
        out[at:at + len(data)] = data
    return bytes(out) + app


def check(boot, parts, app):
    if boot[0] != 0xE9 or app[0] != 0xE9 or parts[:2] != b"\xaa\x50":
        raise SystemExit("ESP32 펌웨어 파일이 아니에요")
    if int.from_bytes(app[12:14], "little") != 9:
        raise SystemExit("ESP32-S3용 파일이 아니에요")
    table = {}
    for i in range(0, len(parts), 32):
        e = parts[i:i + 32]
        if e[:2] == b"\xaa\x50":
            table[e[12:28].rstrip(b"\0").decode()] = (int.from_bytes(e[4:8], "little"), int.from_bytes(e[8:12], "little"))
    if table.get("nvs") != (NVS[0], NVS[1] - NVS[0]) or table.get("app0", (0, 0))[0] != APP:
        raise SystemExit(f"파티션이 설치 페이지와 달라요: {table}")
    if len(app) > table["app0"][1]:
        raise SystemExit("펌웨어가 파티션보다 커요")


def main(fw, app0, out):
    fw, out = pathlib.Path(fw), pathlib.Path(out)
    read = lambda ext: (fw / f"desk_status.ino.{ext}").read_bytes()
    boot, parts, app = read("bootloader.bin"), read("partitions.bin"), read("bin")
    check(boot, parts, app)
    ver = re.search(r'FW_VERSION "([\d.]+)"', (ROOT / "firmware/desk_status/version.h").read_text()).group(1)
    data = image(boot, parts, pathlib.Path(app0).read_bytes(), app)
    shutil.rmtree(out, ignore_errors=True)
    shutil.copytree(ROOT / "site", out)
    shutil.copy(ROOT / "web/setup.js", out)
    name = f"desk-status-{ver}.bin"
    (out / name).write_bytes(data)
    (out / ".nojekyll").touch()
    (out / "latest.json").write_text(json.dumps({
        "version": ver, "file": name, "size": len(data), "sha256": hashlib.sha256(data).hexdigest(),
        "nvs": list(NVS), "app": APP}, indent=1))
    print(name, len(data))


if __name__ == "__main__":
    main(*sys.argv[1:4])
