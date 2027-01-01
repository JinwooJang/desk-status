// 실제 화면 코드(ui.h)를 PC에서 그려 PPM으로 저장하고, 방향 판단과 JSON 해석을 시험한다.
#ifndef LGFX_LINUX_FB
#define LGFX_LINUX_FB
#endif
#include <LovyanGFX.hpp>
#include <cassert>
#include "../firmware/desk_status/ui.h"
#include "../firmware/desk_status/orient.h"
#include "../firmware/desk_status/parse.h"
#include "../firmware/desk_status/sensor_math.h"

static std::string out;
static void save(LGFX_Sprite &g, const char *name) {
  FILE *f = fopen((out + "/" + name + ".ppm").c_str(), "wb");
  fprintf(f, "P6 %d %d 255\n", (int)g.width(), (int)g.height());
  for (int y = 0; y < g.height(); y++) for (int x = 0; x < g.width(); x++) { auto c = g.readPixelRGB(x, y); uint8_t b[3] = {c.r, c.g, c.b}; fwrite(b, 1, 3, f); }
  fclose(f);
}
#define CHECK(x) do { if (!(x)) { printf("FAIL %d: %s\n", __LINE__, #x); return 1; } } while (0)

static int logic() {
  Orient o;
  CHECK(o.update(0, 1, 0, 0) == -1);
  CHECK(!o.calibrate(0, 0.1f, 1, 0));          // 누워 있음
  CHECK(!o.calibrate(1, 0, 0.95f, 0.2f));      // 두 방향이 같음
  CHECK(o.calibrate(0.05f, -0.97f, 0.98f, 0.02f));
  auto settle = [&](float x, float y, float z, uint32_t t) { o.update(x, y, z, t); return o.update(x, y, z, t + 400); };
  CHECK(settle(0, -1, 0, 1000) == 1);
  CHECK(settle(0, 1, 0, 2000) == 3);
  CHECK(settle(0.9f, 0, -0.4f, 3000) == 0);    // 뒤로 기댄 세로
  CHECK(settle(-1, 0, 0, 4000) == 2);
  CHECK(settle(0, 0, 1, 5000) == 2);           // 눕히면 그대로
  CHECK(settle(0.7f, 0.7f, 0, 6000) == 2);     // 대각선이면 그대로
  CHECK(settle(0, 2, 0, 7000) == 2);           // 흔드는 중
  o.update(0, 1, 0, 8000); CHECK(o.update(0, 1, 0, 8200) == 2);  // 잠깐 스친 것
  CHECK(o.update(0, 1, 0, 8400) == 3);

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
  if (logic()) return 1;
  if (!loadFonts()) { puts("FAIL fonts"); return 1; }
  LGFX_Sprite g; g.setColorDepth(16);
  Model m; m.wifi = true; m.hour = 14; m.minute = 5;
  auto land = [&] { g.deleteSprite(); g.createSprite(240, 135); };
  auto port = [&] { g.deleteSprite(); g.createSprite(135, 240); };
  land();
  ui::check(g, true, 0x6B, true, 0x77, 2048, "v0.1.0"); save(g, "01-check");
  ui::calibrate(g, 0, true, false); save(g, "02-cal-land");
  ui::setup(g, "Desk-3F2A", "48213907"); save(g, "04-setup");
  ui::stocks(g, m, 0); save(g, "05-nofeed");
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
  ui::calibrate(g, 1, false, true); save(g, "03-cal-port");
  ui::weather(g, m); save(g, "10-weather-wait");
  long off; parseWeather(R"({"utc_offset_seconds":0,"current":{"temperature_2m":24.3,"relative_humidity_2m":58,"is_day":1,"weather_code":2},"daily":{"temperature_2m_max":[27.1],"temperature_2m_min":[18.4],"precipitation_probability_max":[5]}})", m, off);
  m.hpa = 1014.2f; m.hpaDelta3h = -2.3f;
  ui::weather(g, m); save(g, "11-weather");
  m.code = 61; m.temp = -12; m.hpaDelta3h = NAN; ui::weather(g, m); save(g, "12-rain");
  puts("ok");
}
