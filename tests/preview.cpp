// 실제 화면 코드(ui.h)를 PC에서 그려 PPM으로 저장하고, 방향 판단과 JSON 해석을 시험한다.
#ifndef LGFX_LINUX_FB
#define LGFX_LINUX_FB
#endif
#include <LovyanGFX.hpp>
#include <cassert>
#include "../firmware/desk_status/ui.h"
#include "../firmware/desk_status/anim.h"
#include "../firmware/desk_status/orient.h"
#include "../firmware/desk_status/parse.h"
#include "../firmware/desk_status/sensor_math.h"
#include "../firmware/desk_status/usbnet.h"

static std::string out;
static void save(LGFX_Sprite &g, const char *name) {
  FILE *f = fopen((out + "/" + name + ".ppm").c_str(), "wb");
  fprintf(f, "P6 %d %d 255\n", (int)g.width(), (int)g.height());
  for (int y = 0; y < g.height(); y++) for (int x = 0; x < g.width(); x++) { auto c = g.readPixelRGB(x, y); uint8_t b[3] = {c.r, c.g, c.b}; fwrite(b, 1, 3, f); }
  fclose(f);
}
#define CHECK(x) do { if (!(x)) { printf("FAIL %d: %s\n", __LINE__, #x); return 1; } } while (0)

// 인터넷 체크섬을 처음부터 다시 센다(맞으면 0)
static uint16_t sum(const uint8_t *p, int n, uint32_t s = 0) {
  for (int i = 0; i < n; i += 2) s += p[i] << 8 | (i + 1 < n ? p[i + 1] : 0);
  while (s >> 16) s = (s & 0xFFFF) + (s >> 16);
  return ~s;
}
static uint16_t tcpSum(const uint8_t *f, int len) { return sum(f + 34, len - 34, (uint16_t)~sum(f + 26, 8) + 6 + (len - 34)); }

static int usb() {
  using namespace usbnet;
  // DHCP: 안드로이드에는 게이트웨이·DNS·로그인 주소까지, PC에는 주소만
  uint8_t in[300] = {1, 1, 6, 0, 9, 8, 7, 6}, out[DHCP_MAX];
  const uint8_t magic[4] = {0x63, 0x82, 0x53, 0x63};
  memcpy(in + 236, magic, 4);
  auto opt = [&](int code) -> const uint8_t * { for (int i = 240; out[i] != 255; i += out[i + 1] + 2) if (out[i] == code) return out + i + 1; return nullptr; };
  bool android;
  const uint8_t phone[] = {53, 1, 1, 60, 15, 'a', 'n', 'd', 'r', 'o', 'i', 'd', '-', 'd', 'h', 'c', 'p', '-', '1', '7', 255};
  memcpy(in + 240, phone, sizeof phone);
  CHECK(dhcpReply(in, 300, out, android) >= 300 && android && opt(53)[1] == 2 && !memcmp(out + 16, PEER, 4) && !memcmp(out + 4, in + 4, 4));
  CHECK(!memcmp(opt(3) + 1, ME, 4) && !memcmp(opt(6) + 1, ME, 4) && opt(114)[0] == strlen(URL) && !memcmp(opt(114) + 1, URL, strlen(URL)));
  const uint8_t pc[] = {53, 1, 3, 50, 4, 192, 168, 7, 2, 60, 8, 'M', 'S', 'F', 'T', ' ', '5', '.', '0', 255};
  memcpy(in + 240, pc, sizeof pc);
  CHECK(dhcpReply(in, 300, out, android) && !android && opt(53)[1] == 5 && !opt(3) && !opt(6) && !opt(114));
  in[240 + 8] = 99;  // 다른 네트워크에서 쓰던 주소
  CHECK(dhcpReply(in, 300, out, android) && opt(53)[1] == 6);
  in[240 + 2] = 7;
  CHECK(!dhcpReply(in, 300, out, android) && !dhcpReply(in, 100, out, android));
  // DNS: A는 확인용 주소, AAAA는 없음
  uint8_t q[64] = {0x12, 0x34, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1, 'a', 2, 'k', 'r', 0, 0, 1, 0, 1};
  int n = dnsReply(q, 22, PROBE);
  CHECK(n == 38 && q[2] & 0x80 && q[7] == 1 && !memcmp(q + 34, PROBE, 4));
  uint8_t v6[64] = {0x12, 0x34, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1, 'a', 0, 0, 28, 0, 1};
  CHECK(dnsReply(v6, 19, PROBE) == 19 && v6[7] == 0);
  CHECK(!dnsReply(q, 38, PROBE) && !dnsReply(v6, 15, PROBE));
  // 확인용 주소로 온 연결이 우리 주소로 들어오고, 답은 확인용 주소에서 나간 것처럼 보인다. 체크섬은 매번 맞다
  Nat nat;
  uint8_t f[61] = {};
  auto make = [&](const uint8_t *from, const uint8_t *to, int sp, int dp, int flags) {
    memset(f, 0, sizeof f);
    f[12] = 8; f[14] = 0x45; f[17] = sizeof f - 14; f[20] = 0x40; f[22] = 64; f[23] = 6;
    memcpy(f + 26, from, 4); memcpy(f + 30, to, 4);
    f[34] = sp >> 8; f[35] = sp; f[36] = dp >> 8; f[37] = dp; f[46] = 0x50; f[47] = flags; memcpy(f + 54, "GET / x", 7);
    uint16_t c = sum(f + 14, 20); f[24] = c >> 8; f[25] = c;
    c = tcpSum(f, sizeof f); f[50] = c >> 8; f[51] = c;
  };
  auto good = [&] { return !sum(f + 14, 20) && !tcpSum(f, sizeof f); };
  for (int sp = 40000; sp < 40050; sp++) {
    make(PEER, PROBE, sp, 80, 2);
    CHECK(good());
    nat.in(f, sizeof f);
    CHECK(good() && !memcmp(f + 30, ME, 4));
    make(ME, PEER, 80, sp, 0x12);
    nat.out(f, sizeof f);
    CHECK(good() && !memcmp(f + 26, PROBE, 4));
  }
  make(PEER, ME, 50000, 80, 2);
  nat.in(f, sizeof f);
  make(ME, PEER, 80, 50000, 0x12);
  nat.out(f, sizeof f);
  CHECK(good() && !memcmp(f + 26, ME, 4));
  // 설정 명령
  struct { std::string ssid = "집", pass = "12345678", feed, token = "t"; float lat = 1, lon = 2; } c;
  CHECK(!applySettings("{\"ssid\":\"집\",\"lat\":25.2,\"lon\":55.27,\"feed\":\"\"}", c) && c.pass == "12345678" && c.token == "t" && c.lon > 55);
  CHECK(!applySettings("{\"ssid\":\"카페\"}", c) && c.pass == "");
  CHECK(!applySettings("{\"ssid\":\"집\",\"pass\":\"abcdefgh\",\"feed\":\"http://a\",\"token\":\"x\"}", c) && c.pass == "abcdefgh" && c.token == "x");
  CHECK(!strcmp(applySettings("{\"pass\":\"short\"}", c), "pass") && !strcmp(applySettings("{\"lat\":91,\"lon\":0}", c), "place") && !strcmp(applySettings("{\"feed\":\"ftp://a\"}", c), "feed") && applySettings("x", c));
  return 0;
}

static int logic() {
  // 센서가 어떻게 붙어 있든(축 순서, 부호) 케이스의 세 자세와 세로 자세를 맞게 알아본다.
  // 케이스 값(위쪽 u, 앞쪽 n): 세움 0.97/0.26, 눕힘 0.26/0.97, 뒤집음 -0.94/0.34
  for (int k = 0; k < 8; k++) {
    float c = cosf(k * 0.7854f), q = sinf(k * 0.7854f), f = k & 1 ? -1 : 1;  // 평면에서 45도씩 돌리고, 칩이 앞면이나 뒷면에 있음
    struct V { float x, y, z; };
    auto chip = [&](float r, float u, float n) { return V{(r * c - u * q) * f, r * q + u * c, n * f}; };
    uint32_t t = 0;
    Orient o;
    auto hold = [&](V v) { t += 1000; o.update(v.x, v.y, v.z, t); return o.update(v.x, v.y, v.z, t + 400); };
    CHECK(hold(chip(0, 1, 0)) == POSE_UNKNOWN);
    V s = chip(0, 0.97f, 0.26f), l = chip(0.02f, 0.26f, 0.97f);
    CHECK(!o.calibrate(l.x, l.y, l.x, l.y, l.z));  // 세우지 않음
    CHECK(!o.calibrate(s.x, s.y, s.x, s.y, s.z));  // 눕히지 않음
    CHECK(o.calibrate(s.x, s.y, l.x, l.y, l.z));
    CHECK(hold(s) == POSE_STAND && o.rotation(POSE_STAND) == 1);
    CHECK(hold(l) == POSE_LIE && o.rotation(POSE_LIE) == 1);
    CHECK(hold(chip(0, -0.94f, 0.34f)) == POSE_FLIP && o.rotation(POSE_FLIP) == 3);
    CHECK(hold(chip(0, 0, 1)) == POSE_LIE);                 // 케이스 없이 평평하게
    CHECK(hold(chip(0, 1, 0)) == POSE_STAND);
    CHECK(hold(chip(0, 0, -1)) == POSE_STAND);              // 엎어 놓으면 그대로
    CHECK(hold(chip(0.7f, 0.7f, 0)) == POSE_STAND);         // 대각선이면 그대로
    CHECK(hold(chip(0, -2, 0)) == POSE_STAND);              // 흔드는 중
    CHECK(hold(chip(-1, 0, 0)) == POSE_PORTRAIT_A && hold(chip(1, 0, 0)) == POSE_PORTRAIT_B);
    CHECK(hold(s) == POSE_STAND);
    // 경계(세움과 눕힘의 가운데)에서 조금 흔들려도 바뀌지 않는다
    CHECK(hold(chip(0, 0.69f, 0.72f)) == POSE_STAND); CHECK(hold(chip(0, 0.72f, 0.69f)) == POSE_STAND);
    V d = chip(0, -1, 0);
    o.update(d.x, d.y, d.z, 90000); CHECK(o.update(d.x, d.y, d.z, 90200) == POSE_STAND);  // 잠깐 스친 것
    CHECK(o.update(d.x, d.y, d.z, 90400) == POSE_FLIP);
    // 글자가 바로 보이는 쪽이 케이스와 반대면 눕힌 화면도 같이 돌아간다
    V s2 = chip(0, -0.94f, 0.34f);
    CHECK(o.calibrate(s2.x, s2.y, l.x, l.y, l.z) && hold(l) == POSE_LIE && o.rotation(POSE_LIE) == 3);
  }
  Still st; st.reset(0);
  CHECK(st.update(0, 1, 0, true, 10) == 0 && st.update(0, 1, 0.05f, true, 2600) == 2590);
  CHECK(st.update(0, 0.5f, 0.5f, true, 2700) == 0 && st.update(0, 0.5f, 0.5f, false, 2800) == 0);

  Model m;
  CHECK(!parseFeed("{", m)); CHECK(!parseFeed("{\"v\":2}", m)); CHECK(!parseFeed("[]", m)); CHECK(m.feedAge == NEVER);
  CHECK(parseFeed(R"({"v":1,"stocks_age":12,"stocks":[{"name":"삼성전자","price":176500,"change_pct":-2.54,"currency":"KRW"},{"name":"값 없음","price":null}],"tasks":[{"title":"빌드","pct":140,"state":"run"},{"title":"x","pct":null,"state":"fail"}]})", m));
  CHECK(m.nStocks == 1 && m.stocks[0].price == 176500 && m.stockAge == 12);
  CHECK(m.nTasks == 2 && m.tasks[0].pct == 100 && m.tasks[1].pct == -1 && m.tasks[1].state == TASK_FAIL);
  long off = 0;
  CHECK(!parseWeather("{\"error\":true}", m, off));
  CHECK(parseWeather(R"({"utc_offset_seconds":14400,"current":{"temperature_2m":24.3,"relative_humidity_2m":58,"apparent_temperature":25.1,"is_day":0,"weather_code":2},"daily":{"temperature_2m_max":[27.1],"temperature_2m_min":[18.4],"precipitation_probability_max":[5]}})", m, off));
  CHECK(off == 14400 && m.code == 2 && !m.day && m.rainPct == 5);
  char b[6]; copyText(b, sizeof b, "가나다"); CHECK(!strcmp(b, "가"));
  CHECK(ui::money(1765000, false) == "1,765,000" && ui::money(950, false) == "950" && ui::money(1234.5f, true) == "$1234.50");
  // BMP280 데이터시트 3.12의 계산 예
  Bmp280Cal c{27504, 36477, 26435, -1000, -10685, 3024, 2855, 140, -7, 15500, -14600, 6000};
  float t, pa = c.compensate(519888, 415148, t);
  CHECK(fabsf(t - 25.08f) < 0.01f && fabsf(pa - 100653.27f) < 1);
  PressureTrend p;
  for (int i = 0; i < 18; i++) p.add(1010 + i, i * 600000);
  CHECK(!p.ready()); p.add(1028, 18 * 600000); CHECK(p.ready() && p.delta(1028) == 18);
  p.add(1029, 18 * 600000 + 5); CHECK(p.delta(1028) == 18);
  p.add(1029, 19 * 600000); CHECK(p.delta(1029) == 18);
  return 0;
}

int main(int argc, char **argv) {
  out = argc > 1 ? argv[1] : ".";
  if (logic() || usb()) return 1;
  if (!loadFonts()) { puts("FAIL fonts"); return 1; }
  LGFX_Sprite g; g.setColorDepth(16);
  Model m; m.wifi = true; m.hour = 14; m.minute = 5;
  static uint16_t frame[240 * 135];  // 보드와 같이 버퍼 하나를 가로와 세로가 나눠 쓴다
  auto land = [&] { g.setBuffer(frame, 240, 135, 16); };
  auto port = [&] { g.setBuffer(frame, 135, 240, 16); };
  land();
  ui::check(g, true, 0x6B, true, 0x77, 2048, "v0.4.0"); save(g, "01-check");
  ui::calibrate(g, 0, true, 60); save(g, "02-cal-stand"); ui::calibrate(g, 1, false, 0); save(g, "03-cal-lie");
  ui::setup(g, "Desk-3F2A", "48213907", false); save(g, "04-setup");
  ui::setup(g, "Desk-3F2A", "48213907", true); save(g, "04-setup-usb");
  {  // 중계 서버가 없으면 세 화면이 모두 날씨와 똑같다
    Model n = m;
    n.hasWeather = true; n.temp = 24; n.tmax = 27; n.tmin = 18; n.hpa = 1014; n.weatherAge = 60;
    static uint16_t want[240 * 135];
    ui::weather(g, n); memcpy(want, frame, sizeof want); save(g, "05-nofeed");
    for (ui::Screen s : {ui::STOCKS, ui::TASKS, ui::WEATHER}) { ui::clear(g); ui::draw(g, n, s, 0); CHECK(!memcmp(want, frame, sizeof want)); }
    n.feedSet = true;
    ui::draw(g, n, ui::STOCKS, 0); CHECK(memcmp(want, frame, sizeof want));
  }
  m.feedSet = true; m.feedError = -1; ui::stocks(g, m, 0); save(g, "05b-noserver"); m.feedError = 0;
  m.wifiFailed = true; ui::tasks(g, m, 0); save(g, "05c-wififail"); m.wifiFailed = false;
  parseFeed(R"({"v":1,"stocks_age":20,"stocks":[
   {"name":"삼성전자","price":176500,"change_pct":-2.54,"currency":"KRW"},{"name":"SK하이닉스","price":1243000,"change_pct":1.32,"currency":"KRW"},
   {"name":"한화에어로스페이스","price":1012000,"change_pct":0,"currency":"KRW"},{"name":"마이크론 테크놀로지","price":412.35,"change_pct":12.08,"currency":"USD"},{"name":"다음 쪽","price":1,"change_pct":0}],
   "tasks":[{"title":"케이스 1층 출력","pct":62,"state":"run"},{"title":"펌웨어 설치 페이지를 만드는 아주 긴 이름","pct":null,"state":"wait"},{"title":"백테스트","pct":100,"state":"done"}]})", m);
  m.feedSet = true;
  ui::stocks(g, m, 0); save(g, "06-stocks");
  ui::tasks(g, m, 0); save(g, "07-tasks");
  m.stockAge = 2400; m.wifi = false; ui::stocks(g, m, 1); save(g, "08-stale"); m.wifi = true;
  ui::hold(g, 1); save(g, "09-hold");
  port();
  ui::weather(g, m); save(g, "10-weather-wait");
  long off; parseWeather(R"({"utc_offset_seconds":0,"current":{"temperature_2m":24.3,"relative_humidity_2m":58,"is_day":1,"weather_code":2},"daily":{"temperature_2m_max":[27.1],"temperature_2m_min":[18.4],"precipitation_probability_max":[5]}})", m, off);
  m.hpa = 1014.2f; m.hpaDelta3h = -2.3f;
  ui::weather(g, m); save(g, "11-weather");
  m.code = 61; m.temp = -12; m.hpaDelta3h = NAN; ui::weather(g, m); save(g, "12-rain");
  land();
  ui::weather(g, m); save(g, "13-weather-land");
  m.code = 2; m.hpaDelta3h = -2.3f; m.temp = 24; ui::weather(g, m); save(g, "14-weather-land");
  m.hasWeather = false; m.hpa = NAN; m.wifi = false; m.wifiFailed = true; ui::weather(g, m); save(g, "15-weather-fail");

  {  // 애니메이션 시험: 60장/초로 돌리면서 중간 장면을 뽑는다
    static uint16_t page[2][240 * 135];
    land();
    Model w = m;
    w.hasWeather = true; w.temp = 24; w.hpa = 1014; w.weatherAge = 60; w.wifi = true;
    anim::Show show;
    CHECK(show.has(anim::SKY_SCENE) && !show.has(anim::SLIDE));
    for (int i = 0; i < 2; i++) { g.setBuffer(page[i], 240, 135, 16); anim::drawPage(g, i, w); show.pages[i] = page[i]; }
    CHECK(show.has(anim::SLIDE));
    g.setBuffer(frame, 240, 135, 16);
    const float AT[anim::SKY_SCENE][2] = {{0.5f, 3}, {0.5f, 3}, {2.08f, 2.25f}, {0.5f, 2.72f}};
    for (int s = 0; s < anim::SKY_SCENE; s++) {
      show.enter(s, w, g);
      for (int i = 0, k = 0; i < 600; i++) {
        float t = i / 60.0f;
        show.draw(g, s, t, 1 / 60.0f, 0.5f, 0.85f, i < 60 ? 0 : 60);
        if (k < 2 && t >= AT[s][k]) { char n[16]; snprintf(n, sizeof n, "2%d-anim-%c", s, 'a' + k++); save(g, n); }
      }
    }
    // 날씨 장면. 띠로 나눠 그린 것이 한 번에 그린 것과 같다
    show.enter(anim::SKY_SCENE, w, g);
    static uint16_t parts[240 * 135];
    for (int i = 0; i < anim::SKIES; i++) {
      float t = (i + 0.3f) * anim::SKY_S;
      show.sky(ui::whole(g), t, w);
      char n[16]; snprintf(n, sizeof n, "3%d-sky", i); save(g, n);
      for (int k = 0; k < 3; k++) show.sky({parts + k * 45 * 240, 240, 135, k * 45, k * 45 + 45}, t, w);
      CHECK(!memcmp(parts, frame, sizeof parts));
    }
    // LOOP를 넘어갈 때 튀지 않는다
    for (int i = 0; i < anim::SKIES; i++) {
      Model s = anim::Show::sample(w, i);
      ui::weather(g, s, 0); memcpy(parts, frame, sizeof parts);
      ui::weather(g, s, sky::LOOP - 0.0005f);
      int far = 0;
      for (int k = 0; k < 240 * 135; k++) { int a = paint::swap(parts[k]), b = paint::swap(frame[k]); if (abs((a >> 11) - (b >> 11)) > 3 || abs((a & 31) - (b & 31)) > 3) far++; }
      CHECK(s.code == 95 || far < 60);
    }
    port();
    for (int i = 0; i < anim::SKIES; i++) { char n[16]; snprintf(n, sizeof n, "4%d-port", i); ui::weather(g, anim::Show::sample(w, i), i == 5 ? 24.03f : 20.0f + i); save(g, n); }
    land();
  }
  {  // 전환: 처음은 앞 화면, 끝은 다음 화면, 중간은 둘 다
    static uint16_t a[240 * 135], b[240 * 135];
    Model f = m;
    f.feedSet = true; f.hasWeather = true; f.code = 2; f.temp = 24;
    ui::draw(g, f, ui::STOCKS, 0); memcpy(a, frame, sizeof a);
    ui::draw(g, f, ui::STOCKS, 1); memcpy(b, frame, sizeof b);
    paint::slide(ui::whole(g), a, b, 0); CHECK(!memcmp(frame, a, sizeof a));
    paint::slide(ui::whole(g), a, b, 240); CHECK(!memcmp(frame, b, sizeof b));
    paint::slide(ui::whole(g), a, b, 100); save(g, "50-slide");
    ui::draw(g, f, ui::WEATHER, 0, 5); memcpy(b, frame, sizeof b);
    paint::fade(ui::whole(g), a, 32); CHECK(!memcmp(frame, b, sizeof b));
    paint::fade(ui::whole(g), a, 12); save(g, "51-fade");
    memcpy(frame, b, sizeof b); paint::fade(ui::whole(g), a, 0); CHECK(!memcmp(frame, a, sizeof a));
    CHECK(ui::shownScreen(f, ui::STOCKS) == ui::STOCKS && ui::shownPage(f, ui::STOCKS, 3) == 1 && ui::shownPage(f, ui::WEATHER, 3) == 0);
    f.feedSet = false; CHECK(ui::shownScreen(f, ui::TASKS) == ui::WEATHER);
  }
  // 공이 구르는 방향: 센서 축이 어느 쪽이든, 화면 오른쪽을 내리면 오른쪽으로
  for (int nz : {1, -1}) for (int q = 0; q < 4; q++) {
    Orient o;
    float ux = q == 0 ? 1 : q == 2 ? -1 : 0, uy = q == 1 ? 1 : q == 3 ? -1 : 0, gx, gy;
    CHECK(o.calibrate(ux, uy, 0, 0, nz));
    o.gravity(ux, uy, 1, gx, gy); CHECK(fabsf(gx) < 0.01f && gy > 0.99f);
    o.gravity(-ux, -uy, 3, gx, gy); CHECK(fabsf(gx) < 0.01f && gy > 0.99f);
    // 오른쪽 r = (uy, -ux) * nz. 오른쪽을 아래로 내리면 센서는 왼쪽이 위라고 읽는다
    o.gravity(-uy * nz, ux * nz, 1, gx, gy); CHECK(gx > 0.99f && fabsf(gy) < 0.01f);
    o.gravity(-uy * nz, ux * nz, 3, gx, gy); CHECK(gx < -0.99f);
  }
  puts("ok");
}
