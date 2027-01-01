// 글꼴은 Pretendard(OFL). 데이터(fonts_data.c)는 tools/make_fonts.py가 만든다.
#pragma once
#include <stdint.h>
extern "C" {
extern const uint8_t font_label[], font_body[], font_num[], font_big[];
extern const unsigned font_label_len, font_body_len, font_num_len, font_big_len;
}
inline lgfx::VLWfont F_LABEL, F_BODY, F_NUM, F_BIG;
inline bool loadFonts() {
  static lgfx::PointerWrapper a, b, c, d;
  a.set(font_label, font_label_len); b.set(font_body, font_body_len);
  c.set(font_num, font_num_len); d.set(font_big, font_big_len);
  return F_LABEL.loadFont(&a) && F_BODY.loadFont(&b) && F_NUM.loadFont(&c) && F_BIG.loadFont(&d);
}
