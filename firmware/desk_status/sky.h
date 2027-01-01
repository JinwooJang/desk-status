// 움직이는 날씨 배경. 시각 t만으로 정해지는 그림이라 상태가 없고, PC에서도 같은 장면을 뽑아 볼 수 있다.
// t는 0~LOOP초를 되풀이한다. 모든 움직임의 주기를 LOOP의 약수로 맞춰 되돌아갈 때 튀지 않는다.
#pragma once
#include "paint.h"

#pragma GCC push_options
#pragma GCC optimize("O2")
namespace sky {
using namespace paint;
constexpr float LOOP = 120, TAU = 6.2831853f;
enum Kind : int8_t { CLEAR, PARTLY, CLOUDY, FOG, DRIZZLE, RAIN, SHOWER, SNOW, THUNDER };

inline Kind kindOf(int c) {  // WMO 날씨 코드
  if (c <= 1) return CLEAR;
  if (c == 2) return PARTLY;
  if (c == 45 || c == 48) return FOG;
  if (c >= 51 && c <= 57) return DRIZZLE;
  if (c >= 61 && c <= 67) return RAIN;
  if ((c >= 71 && c <= 77) || c == 85 || c == 86) return SNOW;
  if (c >= 80 && c <= 82) return SHOWER;
  if (c >= 95) return THUNDER;
  return CLOUDY;
}

inline float wave(float t, int turns, float phase = 0) { return sinf((t * turns / LOOP + phase) * TAU); }  // LOOP초에 turns번
inline float pass(float t, int turns, float phase) { float v = t * turns / LOOP + phase; return v - floorf(v); }  // 0→1을 turns번
inline float dice(int i, int salt) { uint32_t h = (i * 73 + salt * 179 + 41) * 2654435761u; h ^= h >> 15; h *= 2246822519u; return (h >> 12 & 0xFFFF) / 65536.0f; }

// 위에서 아래로 변하는 하늘
inline void backdrop(const Band &b, uint32_t top, uint32_t bottom) {
  for (int y = b.y0; y < b.y1; y++) {
    uint16_t c = be565(lerp(top, bottom, (float)y / (b.h - 1))), *p = b.row(y);
    for (int x = 0; x < b.w; x++) p[x] = c;
  }
}

// 원 세 개와 둥근 바닥을 한 덩어리로. 겹친 곳도 한 번만 섞으므로 반투명해도 이음매가 안 보인다
inline void cloud(const Band &b, float cx, float cy, float k, uint32_t top, uint32_t bottom, float alpha = 1) {
  float x0 = cx - 11 * k, y0 = cy + 2 * k, r0 = 9 * k, x1 = cx + 1 * k, y1 = cy - 5 * k, r1 = 12 * k, x2 = cx + 13 * k, y2 = cy + 3 * k, r2 = 8 * k;
  float fy = cy + 6 * k, fr = 5.5f * k, fl = cx - 15 * k, fe = cx + 15.5f * k, head = cy - 17 * k, foot = cy + 11.5f * k;
  int from = fmaxf(b.y0, floorf(head - 1)), to = fminf(b.y1 - 1, ceilf(foot + 1));
  for (int y = from; y <= to; y++) {
    float h = (y - head) / (foot - head), v = y;
    Band line{b.row(y), b.w, b.h, y, y + 1};
    shape(line, fl - fr - 1, v, fe + fr + 1, v, lerp(top, bottom, h < 0 ? 0 : h > 1 ? 1 : h), [=](float x, float) {
      float a = cover(dist2(x - x1, v - y1), r1), c;
      if (a < 1 && (c = cover(dist2(x - x0, v - y0), r0)) > a) a = c;
      if (a < 1 && (c = cover(dist2(x - x2, v - y2), r2)) > a) a = c;
      if (a < 1 && (c = cover(dist2(x < fl ? x - fl : x > fe ? x - fe : 0, v - fy), fr)) > a) a = c;
      return a * alpha;
    });
  }
}

inline void sun(const Band &b, float cx, float cy, float r, float t) {
  float g = r * (2.3f + 0.15f * wave(t, 30)), inv = 1 / (g - r);
  shape(b, cx - g, cy - g, cx + g, cy + g, 0xFFD98A, [=](float x, float y) {
    float d2 = dist2(x - cx, y - cy);
    if (d2 >= g * g || d2 < (r - 1) * (r - 1)) return 0.0f;
    float k = (g - sqrtf(d2)) * inv;
    return 0.34f * k * k;
  });
  for (int i = 0; i < 10; i++) {
    float a = (i / 10.0f + t * 4 / LOOP) * TAU, c = cosf(a), s = sinf(a), e = r + 9 + 1.5f * wave(t, 40, i * 0.3f);
    stick(b, cx + c * (r + 5), cy + s * (r + 5), cx + c * e, cy + s * e, 1.3f, 0xFFCB4A);
  }
  disc(b, cx, cy, r, 0xFFC53D);
}
inline void moon(const Band &b, float cx, float cy, float r) {
  float sx = cx + r * 0.55f, sy = cy - r * 0.35f, sr = r * 0.86f;
  shape(b, cx - r - 1, cy - r - 1, cx + r + 1, cy + r + 1, 0xFFE9B0, [=](float x, float y) { return cover(dist2(x - cx, y - cy), r) * (1 - cover(dist2(x - sx, y - sy), sr)); });
}
inline void stars(const Band &b, float t, int n) {
  for (int i = 0; i < n; i++) {
    float x = dice(i, 1) * b.w, y = dice(i, 2) * b.h;
    disc(b, x, y, 0.55f + dice(i, 3) * 0.5f, 0xDCE6FF, 0.42f + 0.3f * wave(t, 18 + i * 7 % 30, dice(i, 4)));
  }
}
// 바람에 비스듬한 빗줄기. 아래쪽이 진하고 위로 갈수록 옅다
inline void rain(const Band &b, float t, int n, float speed, float alpha) {
  const int LEN = 10, span = b.h + LEN * 2;
  const uint16_t c = be565(0xA9D0FA);
  for (int i = 0; i < n; i++) {
    int turns = (speed * (0.85f + dice(i, 5) * 0.3f)) * LOOP / span;
    float y = pass(t, turns, dice(i, 6)) * span - LEN, x = dice(i, 7) * (b.w + b.h * 0.2f) - y * 0.2f;
    for (int k = 0; k < LEN; k++) {
      int py = (int)floorf(y) - k;
      if (py < b.y0 || py >= b.y1) continue;
      float px = x + (y - py) * 0.2f, f = floorf(px), a = alpha * (1 - (float)k / LEN) * 32;
      int q = f;
      uint16_t *p = b.row(py);
      if (q >= 0 && q < b.w) p[q] = mix(p[q], c, a * (1 - (px - f)));
      if (q + 1 >= 0 && q + 1 < b.w) p[q + 1] = mix(p[q + 1], c, a * (px - f));
    }
  }
}
inline void snow(const Band &b, float t, int n) {
  int span = b.h + 12;
  for (int i = 0; i < n; i++) {
    float near = dice(i, 8), y = pass(t, (16 + near * 22) * LOOP / span, dice(i, 9)) * span - 6;
    disc(b, dice(i, 10) * b.w + 7 * wave(t, 20 + i % 15, dice(i, 11)), y, 1 + near * 1.3f, 0xFFFFFF, 0.35f + near * 0.4f);
  }
}
inline void fog(const Band &b, float t) {
  for (int i = 0; i < 7; i++) {
    float y = 24 + i * (b.h - 30) / 6.0f, w = b.w * (0.34f + dice(i, 12) * 0.3f), x = b.w * dice(i, 13) + b.w * 0.16f * wave(t, 4 + i % 4, dice(i, 14));
    stick(b, x - w / 2, y, x + w / 2, y, 5 + dice(i, 15) * 3, 0xFFFFFF, 0.10f);
  }
}
// 멀리 지나가는 옅은 구름
inline void drift(const Band &b, float t, int n, float alpha) {
  for (int i = 0; i < n; i++) {
    float k = 1.5f + dice(i, 16) * 0.6f, span = b.w + 50 * k;
    cloud(b, pass(t, 1 + i % 2, dice(i, 17)) * span - 25 * k, b.h * (0.2f + 0.6f * ((i * 0.37f + 0.35f) - floorf(i * 0.37f + 0.35f))), k, 0xFFFFFF, 0xFFFFFF, alpha);
  }
}

// (hx, hy): 큰 그림(해, 달, 구름)의 중심
inline void draw(const Band &b, Kind kind, bool day, float t, float hx, float hy) {
  static const uint32_t SKY[9][4] = {  // 낮 위·아래, 밤 위·아래
    {0x1A52A0, 0x2F78C4, 0x0A1024, 0x1C2A4E}, {0x22559A, 0x3A78B8, 0x0C1226, 0x202C4A}, {0x394A62, 0x566980, 0x161C28, 0x2A3444},
    {0x4A5564, 0x657182, 0x1D232D, 0x343D4A}, {0x2C3B50, 0x465A74, 0x131A26, 0x263244}, {0x1F2C40, 0x364A64, 0x0F1520, 0x212C3E},
    {0x1B2739, 0x32455E, 0x0D131D, 0x1E293A}, {0x3C4F6A, 0x5D728E, 0x182132, 0x303E56}, {0x191C28, 0x33384C, 0x0E1018, 0x222636}};
  const uint32_t *c = SKY[kind] + (day ? 0 : 2);
  uint32_t top = c[0], bottom = c[1];
  float flash = 0;
  if (kind == THUNDER) {  // 6초에 한 번, 짧게 두 번 번쩍
    float s = pass(t, 20, 0) * 6;
    flash = s < 0.10f ? 1 - s * 6 : s < 0.45f ? fmaxf(0, 1 - (s - 0.10f) * 2.9f) : 0;
    top = lerp(top, 0xAEB8E6, flash * 0.42f);
    bottom = lerp(bottom, 0xAEB8E6, flash * 0.42f);
  }
  backdrop(b, top, bottom);
  if (!day && kind <= PARTLY) stars(b, t, kind == CLEAR ? 34 : 18);
  drift(b, t, kind == CLEAR ? 1 : kind == FOG ? 0 : 2, kind == CLEAR ? 0.05f : 0.07f);
  if (kind == FOG) fog(b, t);
  if (kind == DRIZZLE) rain(b, t, 28, 130, 0.65f);
  if (kind == RAIN) rain(b, t, 46, 230, 0.75f);
  if (kind == SHOWER) rain(b, t, 70, 290, 0.8f);
  if (kind == THUNDER) rain(b, t, 50, 270, 0.7f);
  if (kind == SNOW) snow(b, t, 36);

  float bob = 1.6f * wave(t, 24), sway = 2.5f * wave(t, 15);
  if (kind == CLEAR) return day ? sun(b, hx, hy, 14, t) : moon(b, hx, hy, 17);
  if (kind == PARTLY) {
    if (day) sun(b, hx + 9, hy - 9, 10, t); else moon(b, hx + 9, hy - 10, 13);
    return cloud(b, hx - 4 + sway, hy + 7, 1, day ? 0xFFFFFF : 0xA9B4C8, day ? 0xCBD9EC : 0x6F7C94);
  }
  bool wet = kind >= DRIZZLE && kind != SNOW;
  uint32_t a = day ? wet ? 0xB9C4D4 : 0xF4F7FB : wet ? 0x77839A : 0x9CA8BC, z = day ? wet ? 0x8290A6 : 0xBFCBDC : wet ? 0x4E5A70 : 0x66738A;
  if (kind == THUNDER) { a = lerp(a, 0xFFFFFF, flash * 0.5f); z = lerp(0x667187, 0xFFFFFF, flash * 0.3f); }
  if (kind == CLOUDY) cloud(b, hx + 9 - sway, hy - 7, 0.8f, day ? 0xAFBBCC : 0x66738A, day ? 0x94A2B6 : 0x525E74);
  cloud(b, hx - (kind == CLOUDY ? 3 : 0) + sway, hy + (kind == CLOUDY ? 5 : 0) + bob, kind == CLOUDY ? 1.05f : 1.15f, a, z);
  if (kind == THUNDER && flash > 0.02f) {
    float x = hx + sway, y = hy + 9 + bob;
    stick(b, x + 3, y, x - 3, y + 9, 1.6f, 0xFFD94A, flash); stick(b, x - 3, y + 9, x + 4, y + 9, 1.6f, 0xFFD94A, flash); stick(b, x + 4, y + 9, x - 3, y + 20, 1.6f, 0xFFD94A, flash);
  }
}
}  // namespace sky
#pragma GCC pop_options
