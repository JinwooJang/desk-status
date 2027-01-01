// 애니메이션 시험: 이 화면이 얼마나 부드럽게 움직이는지 보고 잰다. 그리기만 하므로 PC에서도 같은 그림을 뽑아 볼 수 있다(tests/preview.cpp).
#pragma once
#include "ui.h"

namespace anim {
enum { BALLS, TICKER, SLIDE, COMPARE, SKY_SCENE, SCENES };
inline const char *const NAMES[SCENES] = {"기울이면 구르는 공", "흐르는 글자", "화면 넘기기", "초당 장수 비교", "움직이는 날씨"};
constexpr int W = 240, H = 135;
// 실제 날씨 화면을 날씨마다 2.5초씩 보여 준다: {WMO 코드, 낮}
constexpr int SKIES = 9, SKY[SKIES][2] = {{0, 1}, {2, 1}, {3, 1}, {51, 1}, {61, 1}, {95, 1}, {71, 1}, {45, 1}, {0, 0}};
constexpr float SKY_S = 2.5f;
constexpr float seconds(int scene) { return scene == SKY_SCENE ? SKIES * SKY_S : 10; }

// 한 장면에서 잰 값
struct Stat {
  float fps = 0;     // 초당 장수
  float worst = 0;   // 앞 장과의 간격이 가장 길었던 것(ms)
};

using paint::disc;

class Show {
  struct Ball { float x, y, vx, vy, r; uint32_t c; } ball_[7];
  std::vector<ui::Overlay> text_;  // 날씨마다 미리 그려 둔 글자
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
    for (auto &b : ball_) { disc(ui::whole(g), b.x, b.y, b.r, b.c); disc(ui::whole(g), b.x - b.r * 0.35f, b.y - b.r * 0.35f, b.r * 0.22f, 0xFFFFFF); }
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
    paint::slide(ui::whole(g), pages[(n + 1) & 1], pages[n & 1], x);
  }

  static void compare(ui::Canvas &g, float t) {
    static const int F[3] = {15, 30, 60};
    for (int i = 0; i < 3; i++) {
      char b[24];
      snprintf(b, sizeof b, "초당 %d장", F[i]);
      int y = 40 + i * 37;
      ui::text(g, &F_LABEL, ui::SUB, b, 8, y, lgfx::middle_left);
      float s = floorf(t * F[i] + 0.01f) / F[i], x = fmodf(s * 130, 2 * 130);
      disc(ui::whole(g), 92 + (x > 130 ? 260 - x : x), y, 13, i == 2 ? ui::OK : i ? ui::WARN : ui::UP);
    }
  }

public:
  const uint16_t *pages[2] = {nullptr, nullptr};  // 240x135. 없으면 화면 넘기기 장면을 건너뛴다

  void enter(int scene, const Model &m, ui::Canvas &g) {
    static const uint32_t C[7] = {0xFF5A5F, 0x4D94FF, 0x35C77B, 0xFFB020, 0xB07CFF, 0x3CD3E0, 0xFF8AC4};
    seed_ = 7;
    if (scene == BALLS) for (int i = 0; i < 7; i++) ball_[i] = {24.0f + i * 32, 30.0f + (i & 1) * 20, rnd() * 300 - 150, rnd() * 200 - 100, 9.0f + i * 1.4f, C[i]};
    text_.clear();
    if (scene == SKY_SCENE) for (int i = 0; i < SKIES; i++) {
      g.fillScreen(0);
      ui::weatherText(g, sample(m, i), ui::INK);
      text_.emplace_back();
      text_.back().capture(g);
    }
  }
  bool has(int scene) const { return scene != SLIDE || (pages[0] && pages[1]); }

  static Model sample(const Model &m, int i) {
    Model s = m;
    if (!m.hasWeather) { s.temp = 24; s.tmax = 27; s.tmin = 18; s.humidity = 58; s.rainPct = 20; }
    s.hasWeather = true;
    s.weatherAge = 0;
    s.code = SKY[i][0];
    s.day = SKY[i][1];
    return s;
  }
  // 날씨 장면은 실제 화면과 같은 방법으로, 띠로 나눠 그린다
  void sky(const paint::Band &b, float t, const Model &m) const {
    int i = (int)(t / SKY_S) % SKIES;
    ui::weatherBand(b, sample(m, i), text_[i], t + 10.9f);  // 뇌우 차례에 번개가 치도록 맞춘 시각
  }

  // 나머지 장면. t: 장면이 시작된 뒤 몇 초, dt: 앞 장과의 간격, gx·gy: 화면의 오른쪽·아래쪽으로 당기는 힘(g)
  void draw(ui::Canvas &g, int scene, float t, float dt, float gx, float gy, int fps) {
    if (scene != SLIDE) ui::clear(g);
    if (scene == BALLS) balls(g, fminf(dt, 0.05f), gx, gy);
    else if (scene == TICKER) ticker(g, t);
    else if (scene == SLIDE) slide(g, t);
    else compare(g, t);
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
