// 16비트 화면 버퍼에 직접 그리는 부드러운 도형. 한 장을 가로 띠로 나눠 그릴 수 있게 모두 띠 안으로 잘라 그린다.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

#pragma GCC push_options
#pragma GCC optimize("O2")  // 아두이노 기본(-Os)은 픽셀마다 도는 고리가 느리다
namespace paint {
// w x h 화면에서 y0부터 y1 앞까지의 띠. px는 그 띠의 첫 픽셀(화면과 같은 바이트 순서의 565)
struct Band {
  uint16_t *px;
  int w, h, y0, y1;
  uint16_t *row(int y) const { return px + (y - y0) * w; }
};

inline uint16_t swap(uint16_t v) { return v >> 8 | v << 8; }
inline uint16_t be565(uint32_t c) { return swap((c >> 8 & 0xF800) | (c >> 5 & 0x07E0) | (c >> 3 & 0x1F)); }
inline uint32_t spread(uint16_t v) { uint32_t c = swap(v); return (c | c << 16) & 0x07E0F81F; }
inline uint16_t pack(uint32_t c) { c &= 0x07E0F81F; return swap(c | c >> 16); }
inline uint16_t mix(uint16_t bg, uint16_t fg, int a) {  // a: 0~32
  uint32_t b = spread(bg);
  return pack(b + (((spread(fg) - b) * a + 0x02008010) >> 5));  // 채널마다 반올림. 버리면 옅은 색이 초록으로 치우친다
}
inline uint32_t lerp(uint32_t a, uint32_t b, float k) {  // 0xRRGGBB 둘 사이
  uint32_t out = 0;
  for (int s = 0; s < 24; s += 8) { int p = a >> s & 255, q = b >> s & 255; out |= (uint32_t)(p + (q - p) * k + 0.5f) << s; }
  return out;
}

// 네모 범위에서 cov(x, y)만큼(0~1) 색을 섞는다
template <class F> inline void shape(const Band &b, float x0, float y0, float x1, float y1, uint32_t color, F cov) {
  int l = fmaxf(0, floorf(x0)), r = fminf(b.w - 1, ceilf(x1)), t = fmaxf(b.y0, floorf(y0)), e = fminf(b.y1 - 1, ceilf(y1));
  uint16_t c = be565(color);
  for (int y = t; y <= e; y++) {
    uint16_t *p = b.row(y);
    for (int x = l; x <= r; x++) {
      int a = cov((float)x, (float)y) * 32 + 0.5f;
      if (a >= 32) p[x] = c;
      else if (a > 0) p[x] = mix(p[x], c, a);
    }
  }
}
// 중심에서 거리 제곱이 d2일 때 반지름 r인 원이 그 픽셀을 덮는 정도. 가장자리에서만 제곱근을 구한다
inline float cover(float d2, float r) {
  if (r > 0.5f && d2 <= (r - 0.5f) * (r - 0.5f)) return 1;
  if (d2 >= (r + 0.5f) * (r + 0.5f)) return 0;
  float c = r + 0.5f - sqrtf(d2);
  return c > 1 ? 1 : c;
}
inline float dist2(float x, float y) { return x * x + y * y; }

inline void disc(const Band &b, float cx, float cy, float r, uint32_t color, float alpha = 1) {
  shape(b, cx - r - 1, cy - r - 1, cx + r + 1, cy + r + 1, color, [=](float x, float y) { return alpha * cover(dist2(x - cx, y - cy), r); });
}
// 끝이 둥근 굵은 선
inline void stick(const Band &b, float ax, float ay, float bx, float by, float r, uint32_t color, float alpha = 1) {
  float dx = bx - ax, dy = by - ay, n = dx * dx + dy * dy, inv = n > 0 ? 1 / n : 0;
  shape(b, fminf(ax, bx) - r - 1, fminf(ay, by) - r - 1, fmaxf(ax, bx) + r + 1, fmaxf(ay, by) + r + 1, color, [=](float x, float y) {
    float k = ((x - ax) * dx + (y - ay) * dy) * inv;
    k = k < 0 ? 0 : k > 1 ? 1 : k;
    return alpha * cover(dist2(x - ax - dx * k, y - ay - dy * k), r);
  });
}
// 모서리가 둥근 반투명 판
inline void plate(const Band &b, int x, int y, int w, int h, float r, uint32_t color, float alpha) {
  float l = x + r - 0.5f, e = x + w - r - 0.5f, t = y + r - 0.5f, d = y + h - r - 0.5f;
  shape(b, x, y, x + w - 1, y + h - 1, color, [=](float px, float py) {
    float dx = px < l ? l - px : px > e ? px - e : 0, dy = py < t ? t - py : py > d ? py - d : 0;
    return dx > 0 && dy > 0 ? alpha * cover(dx * dx + dy * dy, r) : alpha;
  });
}

// 두 장 사이의 전환. from은 화면 전체 크기
inline void fade(const Band &b, const uint16_t *from, int a) {  // a: 0이면 from, 32면 지금 띠
  const uint16_t *s = from + b.y0 * b.w;
  for (int i = 0, n = b.w * (b.y1 - b.y0); i < n; i++) b.px[i] = mix(s[i], b.px[i], a);
}
inline void slide(const Band &b, const uint16_t *from, const uint16_t *to, int x) {  // 오른쪽에서 x픽셀 들어왔다
  for (int y = b.y0; y < b.y1; y++) {
    uint16_t *p = b.row(y);
    memcpy(p, from + y * b.w + x, (b.w - x) * 2);
    memcpy(p + b.w - x, to + y * b.w, x * 2);
  }
}
}  // namespace paint
#pragma GCC pop_options
