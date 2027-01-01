#!/usr/bin/env python3
"""Pretendard를 LovyanGFX가 읽는 VLW 글꼴로 바꿔 firmware/desk_status/fonts_data.c를 만든다.

    pip install pillow && python tools/make_fonts.py
글꼴 파일은 처음 한 번 내려받아 build/에 둔다.
"""
import pathlib, struct, urllib.request
from PIL import Image, ImageDraw, ImageFont

ROOT = pathlib.Path(__file__).resolve().parent.parent
SKETCH = ROOT / "firmware/desk_status"
URL = "https://raw.githubusercontent.com/orioncactus/pretendard/v1.3.9/packages/pretendard/dist/public/static/alternative/Pretendard-{}.ttf"
ASCII = "".join(map(chr, range(0x21, 0x7F)))
# KS X 1001의 완성형 한글 2,350자
HANGUL = "".join(bytes([a, b]).decode("euc-kr") for a in range(0xB0, 0xC9) for b in range(0xA1, 0xFF))


def font(weight):
    p = ROOT / f"build/Pretendard-{weight}.ttf"
    if not p.exists():
        p.parent.mkdir(exist_ok=True)
        urllib.request.urlretrieve(URL.format(weight), p)
    return p


def vlw(path, size, chars):
    f = ImageFont.truetype(str(path), size)
    asc, desc = f.getmetrics()
    heads, bits = b"", b""
    for ch in sorted(set(chars)):
        l, t, r, b = f.getbbox(ch, anchor="ls")
        w, h = r - l, b - t
        im = Image.new("L", (max(w, 1), max(h, 1)))
        ImageDraw.Draw(im).text((-l, -t), ch, font=f, fill=255, anchor="ls")
        heads += struct.pack(">7i", ord(ch), h, w, round(f.getlength(ch)), -t, l, 0)
        bits += im.tobytes() if w and h else b""
    return struct.pack(">6i", len(set(chars)), 11, size, 0, asc, desc) + heads + bits


def main():
    src = "".join(p.read_text("utf-8") for p in SKETCH.glob("*.h")) + (SKETCH / "desk_status.ino").read_text("utf-8")
    ui = "".join(c for c in set(src) if "가" <= c <= "힣")
    digits = "0123456789-+:°.,"
    out = ["/* tools/make_fonts.py가 만든 파일. Pretendard, SIL Open Font License 1.1 */"]
    for name, weight, size, chars in [
        ("label", "Medium", 14, ASCII + ui + "°…"), ("body", "SemiBold", 18, ASCII + HANGUL + "°…·"),
        ("num", "Bold", 28, digits), ("big", "Bold", 40, digits)]:
        d = vlw(font(weight), size, chars)
        print(name, size, len(d))
        out.append(f"const unsigned font_{name}_len = {len(d)};\nconst unsigned char font_{name}[] = {{")
        out += [",".join(map(str, d[i:i + 32])) + "," for i in range(0, len(d), 32)]
        out.append("};")
    (SKETCH / "fonts_data.c").write_text("\n".join(out) + "\n", "utf-8")


main()
