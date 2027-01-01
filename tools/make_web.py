#!/usr/bin/env python3
"""보드가 주는 설정 페이지를 펌웨어에 넣을 web_data.h로 만든다. 펌웨어를 빌드하기 전에 실행한다."""
import gzip, pathlib

ROOT = pathlib.Path(__file__).resolve().parent.parent


def page():
    html, js = ((ROOT / "web" / n).read_text("utf-8") for n in ("board.html", "setup.js"))
    assert html.count("/*SETUP*/") == 1 and "</script" not in js
    return html.replace("/*SETUP*/", js.replace("export async function", "async function"))


if __name__ == "__main__":
    (ROOT / "build").mkdir(exist_ok=True)
    (ROOT / "build/board.html").write_text(page(), "utf-8")
    z = gzip.compress(page().encode(), 9, mtime=0)
    rows = [",".join(map(str, z[i:i + 32])) + "," for i in range(0, len(z), 32)]
    (ROOT / "firmware/desk_status/web_data.h").write_text(
        "// tools/make_web.py가 만든 파일\n#pragma once\n#include <stdint.h>\nstatic const uint8_t WEB_PAGE[] = {\n" + "\n".join(rows) + "\n};\n")
    print("web_data.h", len(z))
