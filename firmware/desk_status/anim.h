// 애니메이션 시험: 이 화면이 얼마나 부드럽게 움직이는지 보고 잰다. 그리기만 하므로 PC에서도 같은 그림을 뽑아 볼 수 있다(tests/preview.cpp).
#pragma once
#include "ui.h"

namespace anim {
enum { BALLS, TICKER, SLIDE, COMPARE, SKY, SCENES };
inline const char *const NAMES[SCENES] = {"기울이면 구르는 공", "흐르는 글자", "화면 넘기기", "초당 장수 비교", "움직이는 날씨"};
constexpr float SCENE_S = 10;
constexpr int W = 240, H = 135;

// 한 장면에서 잰 값
struct Stat {
  float fps = 0;     // 초당 장수
  float worst = 0;   // 앞 장과의 간격이 가장 길었던 것(ms)
};

inline uint16_t be565(uint32_t c) {  // 화면과 같은 바이트 순서의 16비트 색
  uint16_t v = (c >> 8 & 0xF800) | (c >> 5 & 0x07E0) | (c >> 3 & 0x1F);
  return v >> 8 | v << 8;
}
inline uint16_t mix(uint16_t bg, uint16_t fg, int a) {  // a: 0~32
  uint32_t b = (uint16_t)(bg >> 8 | bg << 8), f = (uint16_t)(fg >> 8 | fg << 8);
  b = (b | b << 16) & 0x07E0F81F;
  f = (f | f << 16) & 0x07E0F81F;
  b = (b + (((f - b) * a) >> 5)) & 0x07E0F81F;
  uint16_t v = b | b >> 16;
  return v >> 8 | v << 8;
}
// 중심이 픽셀 사이에 있어도 되는 원. 가장자리를 섞어 그려서 느린 움직임도 계단처럼 보이지 않는다
inline void disc(ui::Canvas &g, float cx, float cy, float r, uint32_t color) {
  uint16_t *p = (uint16_t *)g.getBuffer(), c = be565(color);
  int w = g.width(), h = g.height();
  int x0 = fmaxf(0, floorf(cx - r - 1)), x1 = fminf(w - 1, ceilf(cx + r + 1)), y0 = fmaxf(0, floorf(cy - r - 1)), y1 = fminf(h - 1, ceilf(cy + r + 1));
  float in = r > 0.5f ? (r - 0.5f) * (r - 0.5f) : 0, out = (r + 0.5f) * (r + 0.5f);
  for (int y = y0; y <= y1; y++) {
    float dy = y - cy;
    uint16_t *q = p + y * w;
    for (int x = x0; x <= x1; x++) {
      float d = (x - cx) * (x - cx) + dy * dy;
      if (d <= in) q[x] = c;
      else if (d < out) q[x] = mix(q[x], c, (r + 0.5f - sqrtf(d)) * 32);
    }
  }
}

class Show {
  struct Ball { float x, y, vx, vy, r; uint32_t c; } ball_[7];
  struct Drop { float x, y, v; } drop_[36];
  uint32_t seed_ = 1;
  float rnd() { seed_ = seed_ * 1664525 + 1013904223; return (seed_ >> 8 & 0xFFFF) / 65536.0f; }

  void balls(ui::Canvas &g, float dt, float gx, float gy) {
    for (int step = 0; step < 2; step++) {
      float h = dt / 2;
      for (auto &b : ball_) {
        b.vx += gx * 700 * h;
        b.vy += gy * 700 * h;
        b.x += b.vx * h;
        b.y += b.vy * h;
      }
      for (int i = 0; i < 7; i++) for (int k = i + 1; k < 7; k++) {
        Ball &a = ball_[i], &b = ball_[k];
        float dx = b.x - a.x, dy = b.y - a.y, d = sqrtf(dx * dx + dy * dy), over = a.r + b.r - d;
        if (over <= 0 || d < 0.01f) continue;
        dx /= d; dy /= d;
        float ma = a.r * a.r, mb = b.r * b.r, s = ma + mb;
        a.x -= dx * over * mb / s; a.y -= dy * over * mb / s;
        b.x += dx * over * ma / s; b.y += dy * over * ma / s;
        float v = (b.vx - a.vx) * dx + (b.vy - a.vy) * dy;
        if (v > 0) continue;
        v *= 1.7f / s;
        a.vx += v * mb * dx; a.vy += v * mb * dy;
        b.vx -= v * ma * dx; b.vy -= v * ma * dy;
      }
      for (auto &b : ball_) {
        auto wall = [&](float &p, float &v, float lo, float hi) { if (p < lo) { p = lo; if (v < 0) v *= -0.72f; } if (p > hi) { p = hi; if (v > 0) v *= -0.72f; } };
        wall(b.x, b.vx, b.r, W - 1 - b.r);
        wall(b.y, b.vy, b.r, H - 1 - b.r);
      }
    }
    for (auto &b : ball_) { disc(g, b.x, b.y, b.r, b.c); disc(g, b.x - b.r * 0.35f, b.y - b.r * 0.35f, b.r * 0.22f, 0xFFFFFF); }
  }

  static void ticker(ui::Canvas &g, float t) {
    static const char *const S = "글자가 끊기거나 비스듬히 잘려 보이는지 보세요   ";
    static const uint32_t C[3] = {ui::TEXT, 0x8FD3FF, 0xFFD479};
    int w = ui::width(g, &F_BODY, S);
    for (int i = 0; i < 3; i++)  // 한 장에 1, 2, 3픽셀씩
      for (int x = -((int)(t * 60 * (i + 1) + 0.5f) % w); x < W; x += w) ui::text(g, &F_BODY, C[i], S, x, 42 + i * 33, lgfx::middle_left);
  }

  // 미리 그려 둔 두 쪽이 2초마다 옆으로 넘어간다
  void slide(ui::Canvas &g, float t) const {
    int n = t / 2;
    float k = fminf(1, (t - n * 2) / 0.5f);
    k = 1 - powf(1 - k, 3);
    int x = n ? (int)(W * k + 0.5f) : W;
    const uint16_t *a = pages[(n + 1) & 1], *b = pages[n & 1];
    uint16_t *p = (uint16_t *)g.getBuffer();
    for (int y = 0; y < H; y++, p += W, a += W, b += W) { memcpy(p, a + x, (W - x) * 2); memcpy(p + W - x, b, x * 2); }
  }

  static void compare(ui::Canvas &g, float t) {
    static const int F[3] = {15, 30, 60};
    for (int i = 0; i < 3; i++) {
      char b[24];
      snprintf(b, sizeof b, "초당 %d장", F[i]);
      int y = 40 + i * 37;
      ui::text(g, &F_LABEL, ui::SUB, b, 8, y, lgfx::middle_left);
      float s = floorf(t * F[i] + 0.01f) / F[i], x = fmodf(s * 130, 2 * 130);
      disc(g, 92 + (x > 130 ? 260 - x : x), y, 13, i == 2 ? ui::OK : i ? ui::WARN : ui::UP);
    }
  }

  static void cloud(ui::Canvas &g, float x, float y, float k, uint32_t c) {
    disc(g, x - 22 * k, y + 4 * k, 15 * k, c);
    disc(g, x, y - 8 * k, 21 * k, c);
    disc(g, x + 23 * k, y + 3 * k, 16 * k, c);
    g.fillRect(x - 22 * k, y + 2 * k, 45 * k, 17 * k, ui::rgb(g, c));
  }
  void sky(ui::Canvas &g, float t, float dt, const Model &m) {
    bool rain = t >= SCENE_S / 2;
    g.fillScreen(ui::rgb(g, rain ? 0x1B2636 : 0x1F5FA8));
    if (!rain) {
      for (int i = 0; i < 10; i++) {
        float a = i * 0.6283f + t * 0.7f, c = cosf(a), s = sinf(a), e = 41 + 3 * sinf(t * 3 + i * 1.9f);
        for (float r = 33; r < e; r += 2) disc(g, 62 + c * r, 62 + s * r, 2, 0xFFD45E);
      }
      disc(g, 62, 62, 26, 0xFFC53D);
      cloud(g, 92 + 8 * sinf(t * 0.9f), 88, 0.9f, 0xF2F6FC);
      cloud(g, fmodf(t * 14 + 190, W + 80) - 40, 30, 0.5f, 0xC9DBF2);
    } else {
      for (auto &d : drop_) {
        d.y += d.v * dt;
        d.x -= d.v * dt * 0.22f;
        if (d.y > H) { d.y = -10; d.x = rnd() * (W + 40); }
        g.drawLine(d.x, d.y, d.x - 2, d.y + 9, ui::rgb(g, 0x7FB2E8));
      }
      cloud(g, 70 + 5 * sinf(t), 46, 1.25f, 0x8896AB);
      cloud(g, 122 + 7 * sinf(t * 0.8f + 1), 34, 0.8f, 0x6E7C92);
    }
    if (!m.hasWeather) return;
    char b[16];
    float k = fminf(1, t / 1.2f);
    snprintf(b, sizeof b, "%.0f°", m.temp * (1 - powf(1 - k, 3)));
    ui::text(g, &F_BIG, 0xFFFFFF, b, 228, 76, lgfx::middle_right, rain ? 0x1B2636 : 0x1F5FA8);
  }

public:
  const uint16_t *pages[2] = {nullptr, nullptr};  // 240x135. 없으면 화면 넘기기 장면을 건너뛴다

  void enter(int scene) {
    static const uint32_t C[7] = {0xFF5A5F, 0x4D94FF, 0x35C77B, 0xFFB020, 0xB07CFF, 0x3CD3E0, 0xFF8AC4};
    seed_ = 7;
    if (scene == BALLS) for (int i = 0; i < 7; i++) ball_[i] = {24.0f + i * 32, 30.0f + (i & 1) * 20, rnd() * 300 - 150, rnd() * 200 - 100, 9.0f + i * 1.4f, C[i]};
    if (scene == SKY) for (auto &d : drop_) d = {rnd() * (W + 40), rnd() * H, 190 + rnd() * 110};
  }
  bool has(int scene) const { return scene != SLIDE || (pages[0] && pages[1]); }

  // t: 장면이 시작된 뒤 몇 초, dt: 앞 장과의 간격, gx·gy: 화면의 오른쪽·아래쪽으로 당기는 힘(g)
  void draw(ui::Canvas &g, int scene, float t, float dt, float gx, float gy, const Model &m, int fps) {
    if (scene == BALLS || scene == TICKER || scene == COMPARE) ui::clear(g);
    if (scene == BALLS) balls(g, fminf(dt, 0.05f), gx, gy);
    else if (scene == TICKER) ticker(g, t);
    else if (scene == SLIDE) slide(g, t);
    else if (scene == COMPARE) compare(g, t);
    else sky(g, t, dt, m);
    if (t < 1.5f) {
      int w = ui::width(g, &F_LABEL, NAMES[scene]) + 24;
      g.fillRoundRect((W - w) / 2, 106, w, 24, 12, ui::rgb(g, ui::CARD));
      ui::text(g, &F_LABEL, ui::TEXT, NAMES[scene], W / 2, 118, lgfx::middle_center, ui::CARD);
    }
    char b[16];
    snprintf(b, sizeof b, fps > 0 ? "%d장/초" : "재는 중", fps);
    g.fillRoundRect(90, 1, 60, 17, 8, ui::rgb(g, ui::CARD));
    ui::text(g, &F_LABEL, ui::SUB, b, W / 2, 10, lgfx::middle_center, ui::CARD);
  }
};

// 화면 넘기기에 쓸 두 쪽: 지금 날씨와, 값이 예시인 주가
inline void drawPage(ui::Canvas &g, int i, const Model &m) {
  if (!i) return ui::weather(g, m);
  Model s = m;
  s.feedSet = true;
  s.feedAge = s.stockAge = 0;
  s.nStocks = 4;
  static const Stock EX[4] = {{"예시 전자", 71200, 1.42f, false}, {"예시 자동차", 243500, -0.81f, false}, {"예시 바이오", 158900, 3.05f, false}, {"EXAMPLE", 212.4f, -1.27f, true}};
  for (int k = 0; k < 4; k++) s.stocks[k] = EX[k];
  ui::stocks(g, s, 0);
}
}  // namespace anim
