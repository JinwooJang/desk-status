// 센서로 노는 화면(toys.h)을 PC에서 흉내 낸 센서 값으로 돌려 보고, 장면을 PPM으로 저장한다.
#ifndef LGFX_LINUX_FB
#define LGFX_LINUX_FB
#endif
#include <LovyanGFX.hpp>
#include <chrono>
#include "../firmware/desk_status/toys.h"

static std::string out;
static uint16_t frame[240 * 135], back[240 * 135];
static LGFX_Sprite g;
static toys::Box box;
static ui::Overlay ink;
static Model m;
#define CHECK(x) do { if (!(x)) { printf("FAIL %d: %s\n", __LINE__, #x); return 1; } } while (0)

static void shot(const char *name) {
  g.fillScreen(0);
  box.text(g, m);
  ink.capture(g);
  static uint16_t parts[240 * 135];
  for (int k = 0; k < 3; k++) box.band({parts + k * 45 * 240, 240, 135, k * 45, k * 45 + 45}, ink);
  box.band(ui::whole(g), ink);
  if (memcmp(parts, frame, sizeof parts)) { printf("FAIL: %s 띠로 나눠 그린 것이 다르다\n", name); exit(1); }
  FILE *f = fopen((out + "/" + name + ".ppm").c_str(), "wb");
  fprintf(f, "P6 240 135 255\n");
  for (int y = 0; y < 135; y++) for (int x = 0; x < 240; x++) { auto c = g.readPixelRGB(x, y); uint8_t b[3] = {c.r, c.g, c.b}; fwrite(b, 1, 3, f); }
  fclose(f);
}
static void run(toys::Motion v, float s, float dt = 1 / 60.0f) { for (int i = 0, n = lroundf(s / dt); i < n; i++) box.step(v, dt); }

static int globe() {
  const int HOURS[4] = {22, 6, 13, 18};
  for (int i = 0; i < 4; i++) {
    m.hour = HOURS[i]; m.minute = 7 + i * 11; m.temp = i == 2 ? 34 : 24;
    box.enter(toys::GLOBE, m, false);
    run({}, 2 + i);
    char n[24]; snprintf(n, sizeof n, "60-globe-%d", i); shot(n);
  }
  CHECK(box.phase == 3 && !box.gold);
  m.hour = 22; m.temp = 24;
  box.enter(toys::GLOBE, m, false);
  run({}, 25);  // 가만히 두면 바닥에 쌓인다
  printf("globe: 25초 뒤 쌓인 눈 %d/%d\n", box.globe.resting(), toys::Globe::N);
  CHECK(box.globe.resting() > toys::Globe::N * 0.9f);
  shot("61-globe-still");
  for (int i = 0; i < 60; i++) box.step({i / 5 % 2 ? 0.9f : -0.9f, 1, 0}, 1 / 60.0f);  // 흔든다
  CHECK(box.globe.stir > 0.5f && box.globe.resting() < toys::Globe::N / 3);
  shot("62-globe-shaken");
  run({}, 30);
  CHECK(box.globe.resting() > toys::Globe::N * 0.9f);
  for (int i = 0; i < 30; i++) box.step({0, 1, 8}, 1 / 60.0f);  // 돌리면 물이 늦게 따라온다
  run({}, 0.2f);
  CHECK(box.globe.resting() < toys::Globe::N * 0.8f);
  run({0, 0.26f, 0}, 40);  // 케이스에 넣어 눕혀도 쌓인다
  CHECK(box.globe.resting() > toys::Globe::N * 0.9f);
  run({}, 2);
  // 뒤집기: 중력이 먼저 반대가 되고 0.35초 뒤 화면이 돈다. 바닥의 눈은 위로 가 있다가 다시 내린다
  run({0, -1, 0}, 0.35f);
  float before = box.globe.meanY();
  box.turn(true);
  CHECK(fabsf(box.globe.meanY() - (134 - before)) < 0.1f && box.globe.meanY() < 45 && !box.globe.resting());
  run({}, 1.5f); shot("63-globe-flip");
  run({}, 30);
  CHECK(box.globe.resting() > toys::Globe::N * 0.9f);
  box.turn(false);
  m.hour = -1; m.hasWeather = false; box.enter(toys::GLOBE, m, false); run({}, 1); shot("64-globe-noclock");
  m.hour = 14; m.hasWeather = true;
  return 0;
}

static int sand() {
  using S = toys::Sand;
  S &s = box.sand;
  s.pick = 2;
  box.enter(toys::SAND, m, false);
  CHECK(s.grains() == S::GRAINS && s.above() == S::GRAINS && fabsf(s.left() - 180) < 0.5f);
  run({0, 0.97f, 0}, 1); shot("70-sand-start");
  run({0, 0.97f, 0}, 59);
  CHECK(s.state == S::RUN && fabsf(s.left() - 120) < 0.6f);
  run({0, 0.97f, 0}, 10); shot("71-sand-run");
  float keep = s.left();
  run({0, 0.26f, 0}, 30);  // 눕히면 멈춘다
  CHECK(s.state == S::PAUSE && fabsf(s.left() - keep) < 0.01f);
  shot("72-sand-pause");
  // 뒤집으면 떨어진 70초가 남은 시간이 된다
  run({0, -0.94f, 0}, 0.35f);
  box.turn(true);
  CHECK(fabsf(s.left() - 70) < 1.2f);
  run({0.05f, 0.94f, 0}, 20); shot("73-sand-flip");
  int n = 0;
  while (s.state == S::RUN && n < 60 * 200) { box.step({0, 0.94f, 0}, 1 / 60.0f); n++; }
  printf("sand: 뒤집은 뒤 끝날 때까지 %.1f초\n", n / 60.0f + 20.35f);
  CHECK(s.state == S::DONE && fabsf(n / 60.0f + 20.35f - 70) < 1.2f && s.sinceDone < 0.1f && s.grains() == S::GRAINS);
  run({0, 0.94f, 0}, 1.1f); shot("74-sand-done");
  // 처음부터 끝까지 정확한가. 장 간격이 들쭉날쭉해도
  box.turn(false);
  float t = 0;
  toys::Dice d;
  CHECK(!s.above() || s.state == S::DONE);
  box.step({0, 1, 0}, 0.001f);
  CHECK(s.state == S::RUN && s.above() == S::GRAINS);
  while (s.state == S::RUN && t < 300) { float dt = 0.012f + d.unit() * 0.03f; box.step({0, 1, 0}, dt); t += dt; }
  printf("sand: 3분 모래시계가 %.2f초\n", t);
  CHECK(fabsf(t - 180) < 0.3f);
  // 옆으로 기울이면 시간이 바뀌고, 빨리 뒤집을 때 스치는 것으로는 안 바뀐다
  run({1, 0, 0}, 0.5f); run({0, 1, 0}, 0.2f); CHECK(s.pick == 2);
  run({1, 0.1f, 0}, 0.9f); CHECK(s.pick == 3 && s.state == S::ADJUST);
  run({1, 0.1f, 0}, 1.2f); CHECK(s.pick == 5); shot("75-sand-adjust");
  run({0, 1, 0}, 0.1f); CHECK(s.state == S::RUN && s.above() >= S::GRAINS - 1 && s.left() > 895);
  run({-1, 0, 0}, 8); CHECK(s.pick == 0);
  box.turn(true); run({0, 1, 0}, 0.1f);
  run({1, 0, 0}, 0.9f); CHECK(s.pick == 1);  // 화면이 돌아가 있어도 보이는 오른쪽이 길게
  s.pick = 7; box.enter(toys::SAND, m, false); run({0.3f, 0.95f, 0}, 9); shot("76-sand-25min");
  CHECK(s.grains() == S::GRAINS);
  return 0;
}

static float pressure(float h, float base) { return base * expf(-h / (29.27f * 297)); }
static int lift() {
  toys::Lift &l = box.lift;
  toys::Dice d;
  auto noise = [&] { return (d.unit() + d.unit() + d.unit() - 1.5f) * 0.016f; };  // hPa, 표준편차 약 0.8Pa
  float h = 0, base = 1009, acc = 0;
  auto go = [&](float speed, float s, float drift = 0) {
    for (int i = 0, n = s * 60; i < n; i++) {
      h += speed / 60; base += drift / 60;
      box.step({}, 1 / 60.0f);
      if ((acc += 1 / 60.0f) >= 0.045f) { l.sample(pressure(h, base) + noise(), acc); acc = 0; }
    }
  };
  box.enter(toys::LIFT, m, false);
  go(0, 5); shot("80-lift-start");
  CHECK(l.ready && !l.moving && fabsf(l.height) < 0.3f);
  go(0, 1800, 1.0f / 3600);  // 한 시간에 1hPa씩 바뀌는 날씨로 30분(높이로는 4m 남짓)
  printf("lift: 30분 가만히 있은 뒤 %.2fm\n", l.height);
  CHECK(!l.moving && fabsf(l.height) < 0.5f && !l.last.top);
  float from = l.height;
  go(1.5f, 1); go(3, 12); shot("81-lift-up"); CHECK(l.moving && fabsf(l.speed - 3) < 0.25f); go(1.5f, 1); go(0, 6);
  printf("lift: 39m 올라감 -> %.1fm, 최고 %.2fm/s, %.1f초, %d층\n", l.last.rise, l.last.top, l.last.took, l.floors());
  CHECK(!l.moving && fabsf(l.height - from - 39) < 0.8f && fabsf(l.last.top - 3) < 0.35f && fabsf(l.last.took - 14) < 2 && l.record && l.floors() == 11);
  run({}, 9); shot("82-lift-after");
  go(-0.35f, 30); go(0, 6);  // 계단으로 세 층
  printf("lift: 계단 10.5m 내려감 -> %.1fm\n", l.last.rise);
  CHECK(fabsf(l.last.rise + 10.5f) < 0.8f);
  go(-8, 15); shot("83-lift-down"); go(0, 6);
  CHECK(l.height < -80 && l.bestSpeed > 7.5f); shot("84-lift-below");
  float keep = l.height;
  run({0, 0, 0, 1}, 3);  // 눕히거나 천천히 기울이는 것으로는 0이 되지 않는다
  CHECK(l.height == keep);
  for (int i = 0; i < 90; i++) box.step({0, 1, 0, i / 6 % 2 ? 2.3f : 0.6f}, 1 / 60.0f);
  CHECK(fabsf(l.height) < 0.01f); shot("85-lift-zero");
  go(0, 10); CHECK(fabsf(l.height) < 0.6f && !l.moving);
  return 0;
}

int main(int argc, char **argv) {
  out = argc > 1 ? argv[1] : ".";
  if (!loadFonts()) return puts("FAIL fonts"), 1;
  g.setColorDepth(16);
  g.setBuffer(frame, 240, 135, 16);
  box.back = back;
  m.wifi = m.hasWeather = true; m.hour = 14; m.minute = 5; m.code = 1; m.temp = 24; m.hpa = 1009;
  if (globe() || sand() || lift()) return 1;
  for (int k = 1; k < toys::KINDS; k++) {
    box.enter((toys::Kind)k, m, false);
    auto time = [&](auto f) { auto a = std::chrono::steady_clock::now(); for (int i = 0; i < 600; i++) f(); return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - a).count() / 600; };
    double s = time([&] { box.step({0.3f, 0.9f, 0}, 1 / 60.0f); }), b = time([&] { box.band(ui::whole(g), ink); });
    ink.capture(g);
    printf("PC에서 잰 시간 %d: 움직이기 %.0fus, 그리기 %.0fus\n", k, s, b);
  }
  // 실물에서 초당 60장이 확인된 날씨 화면과 견준다
  for (int code : {2, 61, 95}) {
    m.code = code;
    auto a = std::chrono::steady_clock::now();
    for (int i = 0; i < 600; i++) ui::weatherBand(ui::whole(g), m, ink, i / 60.0f);
    printf("견줄 날씨 %d: %.0fus\n", code, std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - a).count() / 600);
  }
  puts("ok");
}
