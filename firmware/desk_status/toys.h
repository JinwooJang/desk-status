// 센서로 노는 세 가지: 스노우볼 시계(가속도와 자이로), 모래시계(중력 방향), 고도계(기압).
// 계산과 그리기만 하므로 PC에서도 같은 것을 돌려 본다(tests/toys.cpp).
#pragma once
#include "ui.h"

#pragma GCC push_options
#pragma GCC optimize("O2")
namespace toys {
using paint::Band;
constexpr int W = 240, H = 135;
enum Kind : int8_t { NONE, GLOBE, SAND, LIFT, KINDS };

// 화면의 오른쪽(gx)과 아래쪽(gy)으로 당기는 힘(g), 보드가 화면에서 시계 방향으로 도는 빠르기(rad/s), 세 축을 합친 힘(가만히 있으면 1)
struct Motion { float gx = 0, gy = 1, spin = 0, pull = 1; };

struct Dice {
  uint32_t s = 2463534242u;
  uint32_t next() { s ^= s << 13; s ^= s >> 17; return s ^= s << 5; }
  float unit() { return (next() >> 8) / 16777216.0f; }
};
inline float wave(float x) {  // 빠른 사인
  static float tab[256];
  static bool made = false;
  if (!made) { for (int i = 0; i < 256; i++) tab[i] = sinf(i * 6.2831853f / 256); made = true; }
  return tab[(int)floorf(x * 40.743665f) & 255];
}
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
inline void copyRows(const Band &b, const uint16_t *from) { memcpy(b.px, from + b.y0 * b.w, b.w * (b.y1 - b.y0) * 2); }
inline void box(const Band &b, int x0, int y0, int x1, int y1, uint16_t c) {  // 끝 칸은 빼고
  if (x0 < 0) x0 = 0;
  if (x1 > b.w) x1 = b.w;
  for (int y = y0 < b.y0 ? b.y0 : y0; y < y1 && y < b.y1; y++) { uint16_t *p = b.row(y); for (int x = x0; x < x1; x++) p[x] = c; }
}

/* ---------------- 스노우볼 시계 ---------------- */
// 흔들면 물살이 일어 눈이 날리고, 돌리면 물이 늦게 따라 돈다. 뒤집으면 바닥의 눈이 위에서 다시 내린다
class Globe {
 public:
  static constexpr int N = 380;
  float stir = 0;  // 물살의 세기 0~1

  void reset() {
    for (int i = 0; i < N; i++) f_[i] = {d_.unit() * (W - 4) + 2, d_.unit() * 100 + 2, 0, 0, (uint8_t)(i % 9 == 0 ? 2 : i % 3 == 0 ? 1 : 0), false};
    memset(pile_, 0, sizeof pile_);
    stir = 0.5f;
    sx_ = 0; sy_ = 1; spin_ = last_ = t_ = 0;
  }
  // 화면이 180도 돌았다. 눈은 물리적으로 있던 자리에 그대로 둔다
  void turn() {
    for (auto &f : f_) { f.x = W - 1 - f.x; f.y = H - 1 - f.y; f.vx = -f.vx; f.vy = -f.vy; f.rest = false; }
    memset(pile_, 0, sizeof pile_);
    sx_ = -sx_; sy_ = -sy_;
  }
  static float ground(float x) { return 119 + 2.5f * wave(x * 0.035f + 0.6f) + 1.2f * wave(x * 0.09f); }

  void step(const Motion &m, float dt) {
    t_ += dt;
    float ax = m.gx - sx_, ay = m.gy - sy_, jolt = sqrtf(ax * ax + ay * ay), k = fminf(1, dt * 3);
    sx_ += ax * k;
    sy_ += ay * k;
    if (jolt > 0.15f) stir = fminf(1, stir + (fminf(jolt, 1.5f) - 0.15f) * dt * 5);
    stir *= 1 - fminf(1, dt * 0.55f);
    spin_ = clampf(spin_ - (m.spin - last_), -9, 9) * (1 - fminf(1, dt * 0.8f));  // 물은 제자리에 있으려 한다
    last_ = m.spin;
    bool flow = stir > 0.02f, lift = stir > 0.22f || fabsf(spin_) > 1.5f, down = sy_ > 0.15f;  // 케이스는 눕혀도 0.26쯤 남는다
    float follow = fminf(1, dt * 5), up = (lift ? fmaxf(stir, 0.3f) * 5 : 4) * dt;
    for (int i = 0; i < N; i++) {
      Flake &f = f_[i];
      if (f.rest) {
        if ((!lift && down) || d_.unit() > up) continue;
        f.rest = false;
        if (pile_[(int)f.x]) pile_[(int)f.x]--;
        f.vy = lift ? -(40 + d_.unit() * 330) * stir : 0;
        f.vx = (d_.unit() - 0.5f) * 80 * stir;
      }
      float fall = 15 + f.size * 11 + (i & 7), u = sx_ * fall + 5 * wave(t_ * 1.3f + i), v = sy_ * fall * (1 - 0.7f * stir);  // 물살이 세면 떠다닌다
      if (flow) {
        u += stir * (110 * wave(f.y * 0.047f + t_ * 1.7f) + 70 * wave(f.y * 0.1f - t_ * 3.1f + f.x * 0.02f) + 420 * (d_.unit() - 0.5f));
        v += stir * (95 * wave(f.x * 0.04f + t_ * 2.1f) + 70 * wave(f.x * 0.085f - t_ * 3.7f + 1) + 420 * (d_.unit() - 0.5f));
      }
      u -= spin_ * (f.y - H / 2) * 0.9f;
      v += spin_ * (f.x - W / 2) * 0.5f;
      f.vx += (u - f.vx) * follow;
      f.vy += (v - f.vy) * follow;
      f.x += f.vx * dt;
      f.y += f.vy * dt;
      if (f.x < 1) { f.x = 1; f.vx = fabsf(f.vx) * 0.3f; }
      if (f.x > W - 2) { f.x = W - 2; f.vx = -fabsf(f.vx) * 0.3f; }
      if (f.y < 1) { f.y = 1; f.vy = 0; }
      float floor = ground(f.x) - pile_[(int)f.x];
      if (f.y < floor) continue;
      f.y = floor;
      if (!down || lift) { f.vy = -fabsf(f.vy) * 0.2f; continue; }
      int x = f.x;  // 더 낮은 옆 칸으로 굴러 내려간다
      for (int n = 0; n < 60; n++) {
        int l = x > 1 ? x - 1 : x, r = x < W - 2 ? x + 1 : x, to = pile_[l] < pile_[r] ? l : r;
        if (pile_[to] >= pile_[x]) break;
        x = to;
      }
      f.x = x;
      f.y = ground(x) - pile_[x] - 1;
      if (pile_[x] < 12) pile_[x]++;
      f.rest = true;
    }
  }
  int resting() const { int n = 0; for (auto &f : f_) n += f.rest; return n; }
  float meanY() const { float s = 0; for (auto &f : f_) s += f.y; return s / N; }

  // 하루의 때. 0 밤, 1 새벽, 2 낮, 3 해 질 녘. 시각을 모르면 밤
  static int phase(int hour) { return hour < 0 ? 0 : hour < 5 ? 0 : hour < 7 ? 1 : hour < 17 ? 2 : hour < 19 ? 3 : 0; }
  static bool golden(const Model &m) { return m.hasWeather && m.temp >= 30; }  // 밖이 30도를 넘으면 눈 대신 금빛 모래

  // 움직이지 않는 배경: 하늘과 두바이 스카이라인
  static void scene(const Band &b, int phase) {
    static const uint32_t SKY_TOP[4] = {0x070B22, 0x26386C, 0x1B5A9E, 0x31265E}, SKY_END[4] = {0x2B3670, 0xE2A488, 0x86B7DD, 0xF0895A};
    static const uint32_t BEHIND[4] = {0x232C5C, 0x8F7C90, 0x6793BE, 0x9A5A68}, FRONT[4] = {0x141A3C, 0x3D3B5E, 0x2F5A87, 0x472F55}, LAND[4] = {0x4B476E, 0xA98A76, 0xC9A66E, 0xA9705A};
    sky::backdrop(b, SKY_TOP[phase], SKY_END[phase]);
    if (!phase) for (int i = 0; i < 34; i++) paint::disc(b, sky::dice(i, 1) * W, sky::dice(i, 2) * 78, 0.4f + 0.5f * sky::dice(i, 3), 0xFFFFFF, 0.35f + 0.5f * sky::dice(i, 4));
    if (phase == 3 || phase == 1) paint::disc(b, 104, 96, 15, 0xFFE0A0, 0.85f);
    uint16_t far = paint::be565(BEHIND[phase]), near = paint::be565(FRONT[phase]), win = paint::be565(phase == 2 ? 0x9CC7EC : 0xFFD98A);
    for (int i = 0; i < 24; i++) { int x = i * 10 - 2, h = 12 + sky::dice(i, 5) * 24; box(b, x, 122 - h, x + 9, 122, far); }
    auto tower = [&](int x0, int x1, int top, int salt, bool lit) {
      box(b, x0, top, x1, 124, near);
      for (int y = top + 3, r = 0; y < 116; y += 4, r++) for (int x = x0 + 2, c = 0; x < x1 - 2; x += 3, c++) if (lit && sky::dice(r * 31 + c, salt) < (phase == 2 ? 0.25f : 0.42f)) box(b, x, y, x + 1, y + 2, win);
    };
    tower(8, 21, 92, 11, true); tower(72, 84, 88, 12, true); tower(128, 141, 80, 13, true); tower(188, 199, 84, 14, true); tower(228, 240, 90, 15, true);
    // 부르즈 할리파
    static const int8_t STEP[][3] = {{-11, 11, 98}, {-9, 11, 84}, {-9, 8, 72}, {-7, 8, 60}, {-6, 6, 49}, {-4, 5, 39}, {-3, 3, 30}, {-2, 2, 22}};
    for (auto &s : STEP) box(b, 168 + s[0], s[2], 168 + s[1], 124, near);
    paint::stick(b, 168, 8, 168, 26, 0.5f, FRONT[phase]);
    for (int y = 34, r = 0; y < 116; y += 4, r++) for (int x = 159, c = 0; x < 178; x += 3, c++) {
      int w = y > 99 ? 10 : y > 85 ? 9 : y > 73 ? 7 : y > 61 ? 6 : y > 50 ? 4 : 2;
      if (abs(x - 168) < w && sky::dice(r * 29 + c, 16) < (phase == 2 ? 0.25f : 0.5f)) box(b, x, y, x + 1, y + 2, win);
    }
    if (phase != 2) paint::disc(b, 168, 8, 1.3f, 0xFF5A5F);
    // 부르즈 알 아랍의 돛
    for (int y = b.y0 > 74 ? b.y0 : 74; y < 124 && y < b.y1; y++) {
      float k = (y - 74) / 50.0f;
      int w = 4 + 21 * sqrtf(k) * (1.12f - 0.12f * k);
      box(b, 34, y, 34 + w, y + 1, near);
      if (w > 8) box(b, 38, y, 34 + w - 3, y + 1, paint::be565(paint::lerp(FRONT[phase], phase == 2 ? 0xFFFFFF : 0x9FB4E8, y % 5 ? 0.55f : 0.25f)));
    }
    paint::stick(b, 35, 66, 35, 78, 0.6f, FRONT[phase]);
    // 에미리트 타워 둘
    for (int i = 0; i < 2; i++) { int x = 203 + i * 13, top = 62 + i * 10; for (int n = 0; n < 10; n++) box(b, x + n, top + 14 - n * 14 / 10, x + n + 1, 124, near); }
    // 두바이 프레임
    uint16_t gold = paint::be565(paint::lerp(0xD9A441, FRONT[phase], phase == 2 ? 0.0f : 0.25f));
    box(b, 98, 86, 120, 90, gold); box(b, 98, 86, 101, 122, gold); box(b, 117, 86, 120, 122, gold);
    // 모래 언덕과 야자수
    uint32_t land = LAND[phase];
    for (int x = 0; x < W; x++) { int g = ground(x); box(b, x, g, x + 1, H, 0); for (int y = g < b.y0 ? b.y0 : g; y < b.y1; y++) b.row(y)[x] = paint::be565(paint::lerp(land, paint::lerp(land, 0, 0.45f), (y - g) / 17.0f)); }
    for (int i = 0; i < 2; i++) {
      float x = i ? 148 : 62, y = 104 + i * 2;
      uint32_t leaf = paint::lerp(FRONT[phase], 0x1E6B4A, 0.45f);
      paint::stick(b, x, y, x - 2, 122, 0.9f, paint::lerp(FRONT[phase], 0x6B4A2E, 0.5f));
      static const int8_t L[6][2] = {{-9, 1}, {-7, -4}, {-2, -6}, {4, -6}, {8, -2}, {9, 3}};
      for (auto &l : L) paint::stick(b, x, y, x + l[0], y + l[1], 0.8f, leaf);
    }
  }
  void band(const Band &b, bool gold) const {
    uint16_t near = paint::be565(gold ? 0xFFD36B : 0xFFFFFF), far = paint::be565(gold ? 0xD9A13F : 0xD5E2F5);
    for (int y = b.y0; y < b.y1; y++) {  // 쌓인 눈
      if (y < 100) continue;
      uint16_t *p = b.row(y);
      for (int x = 0; x < W; x++) { float g = ground(x); if (pile_[x] && y >= (int)g - pile_[x] && y < (int)g + 1) p[x] = near; }
    }
    for (auto &f : f_) {
      if (f.rest || f.y < b.y0 - 3 || f.y > b.y1 + 2) continue;
      int x = f.x, y = f.y;
      if (f.size == 2) paint::disc(b, f.x, f.y, 1.5f, gold ? 0xFFE29A : 0xFFFFFF, 0.95f);
      else if (f.size) box(b, x, y, x + 2, y + 2, near);
      else box(b, x, y, x + 1, y + 1, far);
    }
  }
  static void text(ui::Canvas &g, const Model &m, bool hint) {
    char b[40];
    if (m.hour >= 0) { snprintf(b, sizeof b, "%02d:%02d", m.hour, m.minute); ui::text(g, &F_BIG, 0xFFFFFF, b, 12, 28, lgfx::middle_left, 0); }
    if (hint || m.hour < 0) return ui::text(g, &F_LABEL, 0xFFFFFF, "흔들거나 뒤집어 보세요", 13, m.hour < 0 ? 20 : 56, lgfx::middle_left, 0);
    if (m.hasWeather) { snprintf(b, sizeof b, "%.0f° %s", m.temp, ui::weatherName(m.code)); ui::text(g, &F_LABEL, 0xFFFFFF, b, 13, 56, lgfx::middle_left, 0); }
  }

 private:
  struct Flake { float x, y, vx, vy; uint8_t size; bool rest; } f_[N];
  uint8_t pile_[W] = {};
  Dice d_;
  float sx_ = 0, sy_ = 1, spin_ = 0, last_ = 0, t_ = 0;
};

/* ---------------- 모래시계 ---------------- */
// 유리는 보드에 붙어 있고 모래만 중력을 따른다. 뒤집으면 진짜 모래시계처럼 떨어진 만큼이 남은 시간이 된다
class Sand {
 public:
  static constexpr int GW = 40, GH = 64, HALF = GH / 2, GRAINS = 480, PX = 2, X0 = (W - GW * PX) / 2, Y0 = (H - GH * PX) / 2;
  static constexpr int TIMES = 10;
  static constexpr int MINUTES[TIMES] = {1, 2, 3, 5, 10, 15, 20, 25, 30, 60};
  enum State : int8_t { RUN, PAUSE, DONE, ADJUST };
  int pick = 2;            // MINUTES의 몇 번째
  State state = RUN;
  float sinceDone = 1e9f;  // 다 떨어진 뒤 몇 초

  // 유리 안쪽의 반폭(칸). d: 목에서 떨어진 줄 수
  static float half(float d) {
    float k = clampf(d / 21, 0, 1), w = 1 + 17.3f * (k * k * (3 - 2 * k) * 0.45f + k * 0.55f);
    return d > 29 ? w - (d - 29) * 0.9f : w;
  }
  static bool inside(int x, int y) {
    if (x < 0 || x >= GW || y < 0 || y >= GH) return false;
    return fabsf(x + 0.5f - GW / 2) < half(y < HALF ? HALF - 1 - y : y - HALF);
  }
  void reset() {
    for (int y = 0; y < GH; y++) for (int x = 0; x < GW; x++) in_[y][x] = inside(x, y);
    fill(0);
    state = RUN;
    sinceDone = 1e9f;
    side_ = 0;
  }
  int seconds() const { return MINUTES[pick] * 60; }
  // 위쪽에 남은 모래가 다 떨어질 때까지(초)
  float left() const { return fmaxf(0, count_[up_] - pass_) * seconds() / GRAINS; }
  int grains() const { return count_[0] + count_[1]; }
  int above() const { return count_[up_]; }

  // m은 보드 기준(rotation 1). 화면이 돌아가 있어도 유리는 그대로다
  void step(const Motion &m, float dt) {
    frame_++;
    sinceDone += dt;
    bool sideways = fabsf(m.gx) > 0.6f && fabsf(m.gy) < 0.7f;
    side_ = sideways ? side_ + dt : 0;
    if (side_ > 0.8f) {  // 옆으로 기울이고 있으면 시간을 고른다
      side_ -= 0.6f;
      int dir = (m.gx > 0) == (up_ == 0) ? 1 : -1;  // 화면에서 보이는 오른쪽이 길게
      int to = pick + dir;
      if (to >= 0 && to < TIMES) pick = to;
      refill_ = true;
      state = ADJUST;
    }
    bool flow = fabsf(m.gy) > 0.45f && !sideways;
    if (flow) {
      up_ = m.gy > 0 ? 0 : 1;
      if (refill_) { fill(up_); refill_ = false; }
      if (count_[up_]) {
        state = RUN;
        pass_ += dt * GRAINS / seconds();
        while (pass_ >= 1 && count_[up_]) { pass_ -= 1; drop(); }
        if (!count_[up_]) { state = DONE; sinceDone = 0; pass_ = 0; }
      } else { state = DONE; pass_ = 0; }
    } else if (state != ADJUST) state = count_[up_] ? PAUSE : DONE;
    for (int i = 0; i < 2; i++) fall(m);
  }

  // 움직이지 않는 배경: 받침과 유리
  static void scene(const Band &b) {
    sky::backdrop(b, 0x1A1426, 0x0C0E18);
    for (int y = b.y0; y < b.y1; y++) {
      float d = fabsf(y + 0.5f - H / 2.0f) / PX, w = half(d) * PX + 1, s = (half(d + 0.5f) - half(fmaxf(0, d - 0.5f))), t = 1.1f * sqrtf(1 + s * s);
      if (d > HALF - 0.2f) continue;
      uint16_t *p = b.row(y);
      for (int x = W / 2 - 44; x < W / 2 + 44; x++) {
        float off = fabsf(x + 0.5f - W / 2.0f), e = fabsf(off - w - t * 0.5f);
        if (off < w) p[x] = paint::mix(p[x], 0xFFFF, x < W / 2 - w * 0.45f && x > W / 2 - w * 0.75f ? 5 : 2);
        if (e < t) p[x] = paint::mix(p[x], paint::be565(0xBFD8FF), (1 - e / t) * 30);
      }
    }
    for (int i = 0; i < 2; i++) { paint::plate(b, W / 2 - 43, i ? H - 5 : 0, 86, 5, 2, 0x9A6A44, 1); paint::plate(b, W / 2 - 41, i ? H - 4 : 1, 82, 1, 0.5f, 0xD9A878, 0.8f); }
  }
  // turned: 화면이 180도 돌아가 있다. 모래는 보드 기준이라 거꾸로 찍는다
  void band(const Band &b, bool turned) const {
    static const uint32_t C[4] = {0xF2B14B, 0xE39B34, 0xFFC96B, 0xD08A2C};
    uint16_t c[4];
    for (int i = 0; i < 4; i++) c[i] = paint::be565(C[i]);
    for (int y = b.y0; y < b.y1; y++) {
      int gy = ((turned ? H - 1 - y : y) - Y0);
      if (gy < 0 || gy >= GH * PX) continue;
      const uint8_t *r = cell_[gy / PX];
      uint16_t *p = b.row(y) + X0;
      for (int x = 0; x < GW; x++) if (uint8_t v = r[turned ? GW - 1 - x : x]) p[x * PX] = p[x * PX + 1] = c[v - 1];
    }
    if (state != RUN) return;
    // 목에서 모래 더미까지 이어지는 줄기
    for (int d = -2; d < HALF; d++) {
      int y = up_ ? HALF - 1 - d : HALF + d;
      if (d > 1 && (cell_[y][GW / 2] || cell_[y][GW / 2 - 1])) break;
      int sy = Y0 + y * PX;
      if (turned) sy = H - 1 - sy - 1;
      for (int k = 0; k < PX; k++) if (((d * PX + k) * 5 + 1000 - frame_ % 1000 * 3 % 1000) % 7 < 5) box(b, W / 2 - ((d + frame_) % 5 == 0), sy + k, W / 2 + 1, sy + k + 1, c[(d + frame_) & 3]);
    }
  }
  std::string key() const {
    char b[24];
    snprintf(b, sizeof b, "%d %d %d", state, pick, state == DONE ? (int)(sinceDone * 2) * (sinceDone < 8) : (int)ceilf(left()));
    return b;
  }
  void text(ui::Canvas &g, const Model &m, bool hint) const {
    char b[24];
    int l = 39, r = W - 38;
    if (m.hour >= 0) { snprintf(b, sizeof b, "%02d:%02d", m.hour, m.minute); ui::text(g, &F_LABEL, ui::INK.sub, b, r, 14, lgfx::middle_center, 0); }
    if (state == DONE) {
      if (sinceDone > 8 || (int)(sinceDone * 2) % 2 == 0) ui::text(g, &F_BODY, 0x7CF0AE, "끝!", l, 52, lgfx::middle_center, 0);
      ui::text(g, &F_LABEL, ui::INK.sub, "뒤집으면", l, 76, lgfx::middle_center, 0);
      ui::text(g, &F_LABEL, ui::INK.sub, "다시 시작", l, 93, lgfx::middle_center, 0);
    } else if (state == ADJUST) {
      ui::text(g, &F_LABEL, ui::INK.warn, "세우면", l, 60, lgfx::middle_center, 0);
      ui::text(g, &F_LABEL, ui::INK.warn, "시작해요", l, 78, lgfx::middle_center, 0);
    } else {
      int s = ceilf(left());
      snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60);
      ui::text(g, &F_NUM, 0xFFFFFF, b, l, 64, lgfx::middle_center, 0);
      ui::text(g, &F_LABEL, state == PAUSE ? ui::INK.warn : ui::INK.sub, state == PAUSE ? "멈춤" : "남음", l, 88, lgfx::middle_center, 0);
    }
    snprintf(b, sizeof b, "%d분", MINUTES[pick]);
    ui::text(g, &F_BODY, state == ADJUST ? 0xFFFFFF : ui::INK.sub, b, r, 62, lgfx::middle_center, 0);
    if (hint || state == ADJUST) {
      ui::text(g, &F_LABEL, ui::INK.sub, "옆으로", r, 86, lgfx::middle_center, 0);
      ui::text(g, &F_LABEL, ui::INK.sub, "기울이면", r, 102, lgfx::middle_center, 0);
      ui::text(g, &F_LABEL, ui::INK.sub, "시간 바꿈", r, 118, lgfx::middle_center, 0);
    }
  }

 private:
  uint8_t cell_[GH][GW] = {};
  bool in_[GH][GW] = {}, refill_ = false;
  int count_[2] = {0, 0}, up_ = 0;
  uint32_t frame_ = 0;
  float pass_ = 0, side_ = 0;
  Dice d_;

  void fill(int bulb) {  // 목에서 가까운 칸부터 채운다
    memset(cell_, 0, sizeof cell_);
    int n = GRAINS;
    for (int d = 0; d < HALF && n; d++) for (int x = 0; x < GW && n; x++) {
      int y = bulb ? HALF + d : HALF - 1 - d;
      if (in_[y][x]) { cell_[y][x] = 1 + (d_.next() >> 9 & 3); n--; }
    }
    count_[bulb] = GRAINS;
    count_[!bulb] = 0;
    up_ = bulb;
    pass_ = 0;
  }
  // 한쪽 유리에서 목에 가까운 칸부터 훑어 hit이 참을 돌려주면 멈춘다
  template <class F> void fromNeck(int bulb, F hit) {
    for (int d = 0; d < HALF; d++) for (int k = 0; k < GW; k++) {
      int y = bulb ? HALF + d : HALF - 1 - d, x = GW / 2 + (k & 1 ? -(k + 1) / 2 : k / 2);
      if (in_[y][x] && hit(cell_[y][x])) return;
    }
  }
  // 위에서 목에 가장 가까운 알갱이 하나를 아래로 넘긴다
  void drop() {
    uint8_t grain = 1;
    fromNeck(up_, [&](uint8_t &c) { if (!c) return false; grain = c; c = 0; return true; });
    fromNeck(!up_, [&](uint8_t &c) { if (c) return false; c = grain; return true; });
    count_[up_]--;
    count_[!up_]++;
  }

  void fall(const Motion &m) {
    if (m.gx * m.gx + m.gy * m.gy < 0.06f) return;  // 눕혀 두면 가만히
    static const int8_t D[8][2] = {{1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}};
    int dir = (int)floorf(atan2f(m.gy, m.gx) * 1.2732395f + 8 + d_.unit()) & 7;  // 사이 각도는 두 방향을 번갈아
    int dx = D[dir][0], dy = D[dir][1];
    bool backX = dx > 0 || (!dx && frame_ & 1), backY = dy > 0;
    uint32_t coin = d_.next();
    // 먼저 모두 곧장 떨어뜨리고 나서 옆으로 흘린다. 그래야 목 위가 진짜처럼 가운데부터 꺼진다
    for (int pass = 0; pass < 2; pass++) for (int i = 0; i < GH; i++) {
      int y = backY ? GH - 1 - i : i;
      for (int k = 0; k < GW; k++) {
        int x = backX ? GW - 1 - k : k;
        if (!cell_[y][x]) continue;
        if (!pass) { slip(x, y, dx, dy); continue; }
        coin = coin >> 1 | coin << 31;
        int a = coin & 1 ? 1 : 7;
        if (slip(x, y, D[(dir + a) & 7][0], D[(dir + a) & 7][1]) || slip(x, y, D[(dir + 8 - a) & 7][0], D[(dir + 8 - a) & 7][1])) continue;
        // 모래 더미는 45도보다 완만하다: 옆으로 두 칸 너머가 비어 있으면 옆으로 구른다
        int side = coin & 2 ? 1 : -1, nx = x + side * 2, ny = y + dy;
        if (!dx && coin & 4 && nx >= 0 && nx < GW && ny >= 0 && ny < GH && in_[ny][nx] && !cell_[ny][nx]) slip(x, y, side, 0);
      }
    }
  }
  bool slip(int x, int y, int dx, int dy) {  // 비어 있으면 옮긴다. 목은 drop으로만 지나간다
    int nx = x + dx, ny = y + dy;
    if (nx < 0 || nx >= GW || ny < 0 || ny >= GH || !in_[ny][nx] || cell_[ny][nx] || (y < HALF) != (ny < HALF)) return false;
    cell_[ny][nx] = cell_[y][x];
    cell_[y][x] = 0;
    return true;
  }
};

/* ---------------- 고도계 ---------------- */
// 기압 차이로 처음 자리에서 얼마나 올라왔는지 본다. 멈춰 있는 동안의 느린 기압 변화(날씨)는 높이로 치지 않는다
class Lift {
 public:
  static constexpr float FLOOR = 3.5f, SCALE = 29.27f * 297;  // 한 층의 높이(m), 24도 공기에서 기압이 1/e가 되는 높이(m)
  static constexpr int HIST = 144;
  struct Trip { float rise = 0, top = 0, took = 0; };  // 오르내린 높이(m), 가장 빨랐던 속도(m/s), 걸린 시간(초)
  bool ready = false, moving = false;
  float height = 0, speed = 0;  // 처음 자리에서의 높이(m), 위로 가는 속도(m/s)
  Trip last;
  float bestSpeed = 0, bestRise = 0;
  bool record = false;  // 새 기록이 나왔다. 저장한 쪽이 지운다

  void reset() { ready = moving = false; height = speed = shown_ = 0; last = {}; n_ = 0; t_ = 0; }

  void sample(float hpa, float dt) {
    if (!ready) { ref_ = hpa; h_ = v_ = off_ = held_ = 0; quiet_ = fast_ = 0; ready = true; return; }
    float z = -SCALE * logf(hpa / ref_);
    h_ += v_ * dt;
    float r = z - h_;
    h_ += 0.14f * r;
    v_ += 0.0105f * r / dt;
    float now = h_ - off_;
    t_ += dt;
    if (!moving) {
      off_ += (now - held_) * fminf(1, dt / 15);
      fast_ = fabsf(v_) > 0.35f ? fast_ + dt : 0;
      if (fast_ > 0.3f || fabsf(now - held_) > 1.1f) { moving = true; quiet_ = top_ = took_ = 0; from_ = held_; }
    }
    if (moving) {
      took_ += dt;
      top_ = fmaxf(top_, fabsf(v_));
      quiet_ = fabsf(v_) < 0.15f ? quiet_ + dt : 0;
      held_ = now;
      if (quiet_ > 1.8f) {
        moving = false;
        fast_ = 0;
        if (fabsf(now - from_) >= 2) {
          last = {now - from_, top_, took_ - quiet_};
          if (top_ > bestSpeed) { bestSpeed = top_; record = true; }
          if (fabsf(last.rise) > bestRise) { bestRise = fabsf(last.rise); record = true; }
        }
      }
    }
    height = held_;
    speed = moving ? v_ : 0;
    if (t_ >= 0.5f) { t_ = 0; if (n_ == HIST) memmove(hist_, hist_ + 1, sizeof hist_ - sizeof *hist_), n_--; hist_[n_++] = height; }
  }
  // 세게 흔들면 지금 자리를 0으로
  void step(const Motion &m, float dt) {
    clock_ += dt;
    shown_ += (height - shown_) * fminf(1, dt * 8);
    float j = fabsf(m.pull - 1);
    shake_ = fmaxf(0, shake_ - dt * 1.5f);
    if (j > 0.8f && !hit_) shake_ += 1;
    hit_ = j > 0.8f;
    if (shake_ > 3.2f && ready) { shake_ = 0; off_ = h_; held_ = height = shown_ = 0; moving = false; n_ = 0; last = {}; zeroed = clock_; }
  }
  float zeroed = -9;
  int floors() const { return (int)lroundf(height / FLOOR); }

  void band(const Band &b) const {
    sky::backdrop(b, 0x0E1730, 0x1B2440);
    // 왼쪽: 층이 지나가는 승강로. 칸은 가운데에 있고 건물이 움직인다
    constexpr int L = 8, R = 84, STEP = 36, MID = H / 2;
    uint16_t wall = paint::be565(0x2C3858), line = paint::be565(0x4B5B86), dark = paint::be565(0x0A0F1E), lit = paint::be565(0xFFD98A), off = paint::be565(0x1D2742), ink = paint::be565(0x9FB2DD);
    box(b, L, 0, R, H, wall);
    box(b, L + 24, 0, R - 18, H, dark);
    float f = shown_ / FLOOR;
    int base = floorf(f);
    for (int k = -3; k <= 3; k++) {
      int fl = base + k, y = lroundf(MID + 18 + (f - fl) * STEP);  // 그 층의 바닥
      box(b, L, y, R, y + 2, line);
      bool on = sky::dice(fl & 1023, 21) < 0.55f;
      box(b, R - 14, y - 24, R - 5, y - 10, on ? lit : off);
      digits(b, fl, L + 12, y - 15, ink);
    }
    paint::stick(b, 54, 0, 54, MID - 17, 0.6f, 0x8A97BD);
    paint::plate(b, 36, MID - 17, 26, 35, 4, 0xC9D3EE, 1);
    paint::plate(b, 39, MID - 13, 20, 28, 2, 0xFFF1C9, 1);
    paint::disc(b, 49, MID - 3, 3.4f, 0x3A4468);
    paint::stick(b, 49, MID + 4, 49, MID + 12, 3, 0x3A4468);
    if (moving && fabsf(speed) > 0.3f) for (int i = 0; i < 2; i++) {  // 가는 쪽을 가리키는 화살표
      float at = clock_ * 1.6f + i * 0.5f, k = at - floorf(at), s = speed > 0 ? -1 : 1, y = MID + s * (26 + k * 22), a = 1 - fabsf(k * 2 - 1);
      paint::stick(b, 43, y - s * 4, 49, y, 1.2f, speed > 0 ? ui::UP : ui::DOWN, a);
      paint::stick(b, 55, y - s * 4, 49, y, 1.2f, speed > 0 ? ui::UP : ui::DOWN, a);
    }
    // 오른쪽 아래: 지난 72초의 높이
    if (n_ < 2) return;
    float lo = hist_[0], hi = lo;
    for (int i = 1; i < n_; i++) { lo = fminf(lo, hist_[i]); hi = fmaxf(hi, hist_[i]); }
    if (hi - lo < 8) { float c = (hi + lo) / 2; lo = c - 4; hi = c + 4; }
    uint16_t top = paint::be565(0x7FB0FF), body = paint::be565(0x4D7FD6);
    for (int i = 0; i < n_; i++) {
      int x = 92 + HIST - n_ + i, y = 130 - (hist_[i] - lo) / (hi - lo) * 22;
      for (int v = y < b.y0 ? b.y0 : y; v < 133 && v < b.y1; v++) { uint16_t *p = b.row(v) + x; *p = v < y + 2 ? top : paint::mix(*p, body, 12); }
    }
  }
  std::string key() const {
    char b[40];
    snprintf(b, sizeof b, "%.1f %.1f %d%d%d", height, moving ? speed : 0, moving, ready, (int)(clock_ / 4) & 1);
    return b + std::string(clock_ - zeroed < 2 ? "z" : "");
  }
  void text(ui::Canvas &g, const Model &m, bool hint) const {
    char b[48];
    ui::text(g, &F_LABEL, ui::INK.sub, "고도계", 94, 13, lgfx::middle_left, 0);
    if (m.hour >= 0) { snprintf(b, sizeof b, "%02d:%02d", m.hour, m.minute); ui::text(g, &F_LABEL, ui::INK.sub, b, 232, 13, lgfx::middle_right, 0); }
    if (!ready) return ui::text(g, &F_BODY, ui::INK.warn, isnan(m.hpa) ? "센서 없음" : "재는 중", 163, 60, lgfx::middle_center, 0);
    float v = fabsf(height) < 0.05f ? 0 : height;
    snprintf(b, sizeof b, v ? "%+.1f" : "%.1f", v);
    ui::text(g, fabsf(v) < 100 ? &F_BIG : &F_NUM, 0xFFFFFF, b, 214, 44, lgfx::middle_right, 0);
    ui::text(g, &F_BODY, ui::INK.sub, "m", 218, 50, lgfx::middle_left, 0);
    int f = floors();
    if (!f) strcpy(b, "처음 층"); else snprintf(b, sizeof b, "약 %d층 %s", abs(f), f > 0 ? "위" : "아래");
    ui::text(g, &F_BODY, 0xFFFFFF, b, 94, 76, lgfx::middle_left, 0);
    if (clock_ - zeroed < 2) strcpy(b, "여기를 0으로 했어요");
    else if (moving) snprintf(b, sizeof b, "%s %.1fm/s", v_ >= 0 ? "올라가요" : "내려가요", fabsf(speed));
    else if (hint || (!last.top && !bestSpeed)) strcpy(b, "세게 흔들면 0으로");
    else if (last.top && ((int)(clock_ / 4) & 1 || !bestSpeed)) snprintf(b, sizeof b, "지난번 %+.0fm %.1fm/s", last.rise, last.top);
    else snprintf(b, sizeof b, "최고 %.0fm %.1fm/s", bestRise, bestSpeed);
    ui::text(g, &F_LABEL, moving ? ui::INK.warn : ui::INK.sub, b, 94, 97, lgfx::middle_left, 0);
  }

 private:
  float ref_ = 1013, h_ = 0, v_ = 0, off_ = 0, held_ = 0, from_ = 0, top_ = 0, took_ = 0, quiet_ = 0, fast_ = 0, t_ = 0, clock_ = 0, shown_ = 0, shake_ = 0;
  bool hit_ = false;
  float hist_[HIST];
  int n_ = 0;

  // 3x5 숫자를 두 배로. 층 번호는 매 장 움직여서 글꼴로 그리면 느리다
  static void digits(const Band &b, int v, int cx, int cy, uint16_t c) {
    static const uint16_t D[11] = {0x7B6F, 0x2C97, 0x73E7, 0x73CF, 0x5BC9, 0x79CF, 0x79EF, 0x7249, 0x7BEF, 0x7BCF, 0x01C0};
    char s[8];
    int n = snprintf(s, sizeof s, "%d", v), x = cx - n * 4 + 1;
    for (int i = 0; i < n; i++, x += 8) {
      uint16_t m = D[s[i] == '-' ? 10 : s[i] - '0'];
      for (int k = 0; k < 15; k++) if (m >> (14 - k) & 1) box(b, x + k % 3 * 2, cy - 5 + k / 3 * 2, x + k % 3 * 2 + 2, cy - 3 + k / 3 * 2, c);
    }
  }
};

/* ---------------- 셋을 한데 묶은 것 ---------------- */
struct Box {
  Kind kind = NONE;
  Globe globe;
  Sand sand;
  Lift lift;
  uint16_t *back = nullptr;  // 배경을 그려 둘 곳(240x135). 없으면 매번 그린다
  bool turned = false, gold = false;
  float age = 0;
  int phase = 0;

  void enter(Kind k, const Model &m, bool flipped) {
    kind = k;
    turned = flipped;
    age = 0;
    if (k == GLOBE) globe.reset();
    if (k == SAND) sand.reset();
    if (k == LIFT) lift.reset();
    if (k != NONE) look(m, true);
  }
  // 시각이나 날씨가 바뀌면 배경을 다시 그린다
  void look(const Model &m, bool force = false) {
    int p = Globe::phase(m.hour);
    gold = Globe::golden(m);
    if (!force && (kind != GLOBE || p == phase)) return;
    phase = p;
    if (back && kind != LIFT) scene({back, W, H, 0, H});
  }
  void turn(bool flipped) {
    if (flipped == turned) return;
    turned = flipped;
    if (kind == GLOBE) globe.turn();
  }
  void step(Motion m, float dt) {  // m은 지금 화면 기준
    age += dt;
    if (kind == GLOBE) globe.step(m, fminf(dt, 0.04f));
    if (kind == LIFT) lift.step(m, dt);
    if (kind == SAND) { if (turned) { m.gx = -m.gx; m.gy = -m.gy; } sand.step(m, dt); }
  }
  void band(const Band &b, const ui::Overlay &ink) const {
    if (kind == LIFT) lift.band(b);
    else if (back) copyRows(b, back);
    else scene(b);
    if (kind == GLOBE) globe.band(b, gold);
    if (kind == SAND) sand.band(b, turned);
    ink.blend(b);
  }
  bool hint() const { return age < 8; }
  std::string key(const Model &m) const {
    char b[48];
    snprintf(b, sizeof b, "%d%d %d:%d %d %.0f ", kind, hint(), m.hour, m.minute, m.hasWeather ? m.code : -1, m.temp);
    return b + (kind == SAND ? sand.key() : kind == LIFT ? lift.key() : "");
  }
  void text(ui::Canvas &g, const Model &m) const {
    if (kind == GLOBE) Globe::text(g, m, hint());
    if (kind == SAND) sand.text(g, m, hint());
    if (kind == LIFT) lift.text(g, m, hint());
  }

 private:
  void scene(const Band &b) const { if (kind == GLOBE) Globe::scene(b, phase); else Sand::scene(b); }
};
}  // namespace toys
#pragma GCC pop_options
