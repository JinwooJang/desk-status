// 책상용 상태 표시기: 보드를 돌려 세우면 화면이 바뀐다.
//   가로 = 주가, 가로로 뒤집기 = 작업 진행률, 세로(위아래 모두) = 날씨와 기압
// BOOT 짧게: 다음 쪽 · 2초: 방향 맞추기 · 5초: Wi-Fi 설정
#include <LovyanGFX.hpp>
#include "model.h"
#include "orient.h"
#include "ui.h"
#include "board.h"
#include "config.h"
#include "net.h"
#include "portal.h"
#include "version.h"

static board::Display lcd;
static LGFX_Sprite canvas;
static uint16_t frame[240 * 135];  // 가로와 세로가 같은 버퍼를 나눠 쓴다
static board::Imu imu;
static board::Barometer baro;
static Orient orient;
static PressureTrend trend;
static Config config;
static float hpa = NAN;

static void setRotation(int r) {
  bool landscape = r & 1;
  canvas.setBuffer(frame, landscape ? 240 : 135, landscape ? 135 : 240, 16);
  lcd.setRotation(r);
}
static void show() { lcd.startWrite(); canvas.pushSprite(&lcd, 0, 0); lcd.endWrite(); }

static void waitRelease() {
  while (board::pressed()) delay(10);
  delay(40);
}

// 길게 누르면 건너뛴다
static void calibrate() {
  float lx = 0, ly = 0;
  bool retry = false;
  for (int step = 0; step < 2;) {
    setRotation(step ? 0 : 1);
    float x = 0, y = 0, z = 0;
    for (;;) {
      float a, b, c;
      if (imu.read(a, b, c)) { x += (a - x) * 0.3f; y += (b - y) * 0.3f; z += (c - z) * 0.3f; }
      bool up = Orient::upright(x, y);
      ui::calibrate(canvas, step, up, retry);
      show();
      if (board::pressed()) {
        uint32_t t = millis();
        waitRelease();
        if (millis() - t > 1500) return;
        if (up) break;
      }
      delay(40);
    }
    Serial.printf("calibrate %d: %.2f %.2f %.2f\n", step, x, y, z);
    if (!step) { lx = x; ly = y; step = 1; retry = false; }
    else if (orient.calibrate(lx, ly, x, y)) { Config::saveOrient(orient); step = 2; }
    else retry = true;
  }
}

[[noreturn]] static void setupWifi() {
  setRotation(1);
  ui::clear(canvas);
  ui::message(canvas, "Wi-Fi를 찾는 중");
  show();
  portal::run(config, [](const char *ssid, const char *pass) { ui::setup(canvas, ssid, pass); show(); });
}

void setup() {
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);  // USB로 읽는 쪽이 없어도 멈추지 않게
  board::begin();
  lcd.init();
  lcd.fillScreen(0);
  setRotation(1);
  bool fonts = loadFonts();
  bool imuOk = imu.begin(), baroOk = baro.begin();
  config.load();
  ui::check(canvas, imuOk, imu.addr, baroOk, baro.addr, ESP.getPsramSize() / 1024, FW_VERSION);
  show();
  board::backlight(200);
  Serial.printf("desk-status %s, fonts %d, imu 0x%02X, bmp280 0x%02X, psram %u, flash %u\n", FW_VERSION, fonts, imu.addr, baro.addr,
                (unsigned)ESP.getPsramSize(), (unsigned)ESP.getFlashChipSize());
  for (uint32_t t = millis(); millis() - t < 4000 && !board::pressed();) delay(20);
  waitRelease();
  if (imuOk && !Config::loadOrient(orient)) calibrate();
  if (!config.ssid.length()) setupWifi();
  net::begin(config);
}

enum Screen { STOCKS, TASKS, WEATHER };
static const Screen BY_ROTATION[4] = {WEATHER, STOCKS, WEATHER, TASKS};

static void led(const Model &m) {
  static uint32_t last = 0xFFFFFFFF;
  uint32_t c = 0;
  if (m.feedAge != NEVER && m.feedAge < 180)
    for (int i = 0; i < m.nTasks; i++) {
      if (m.tasks[i].state == TASK_FAIL) c = 0x180000;
      else if (m.tasks[i].state == TASK_WAIT && !c) c = 0x140800;
    }
  if (c == last) return;
  last = c;
  rgbLedWrite(board::PIN_LED, c >> 16, c >> 8 & 255, c & 255);
}

void loop() {
  static int rotation = 1, page = 0, holding = 0;
  static Screen screen = STOCKS;
  static uint32_t downAt = 0, drawnAt = 0, pageAt = 0, baroAt = 0;
  static bool down = false, dirty = true;
  uint32_t now = millis();

  float x, y, z;
  if (imu.read(x, y, z)) {
    int r = orient.update(x, y, z, now);
    if (r >= 0 && r != rotation) {
      Serial.printf("rotation %d: %.2f %.2f %.2f\n", r, x, y, z);
      rotation = r;
      page = 0;
      pageAt = now;
      dirty = true;
    }
  }
  if (orient.valid) screen = BY_ROTATION[rotation];

  if (!baroAt || now - baroAt > 10000) {
    baroAt = now;
    float p, c;
    if (baro.read(p, c)) {
      hpa = isnan(hpa) ? p : hpa + (p - hpa) * 0.3f;
      trend.add(hpa, now);
    } else hpa = NAN;
  }

  bool b = board::pressed();
  if (b && !down) { down = true; downAt = now; holding = 0; }
  if (b) {
    int level = now - downAt > 5000 ? 2 : now - downAt > 2000 ? 1 : 0;
    if (level != holding) { holding = level; dirty = true; }
  } else if (down) {
    down = false;
    if (holding == 2) setupWifi();
    if (holding == 1) {
      if (imu.addr) calibrate();
      pageAt = now = millis();
    } else if (now - downAt > 30) {
      if (orient.valid) { page++; net::refresh = true; }
      else { screen = (Screen)((screen + 1) % 3); rotation = screen == WEATHER ? 0 : 1; page = 0; }  // 방향을 모르면 버튼으로 넘긴다
      pageAt = now;
    }
    holding = 0;
    dirty = true;
  }
  if (now - pageAt > 7000) { page++; pageAt = now; dirty = true; }

  if (dirty || now - drawnAt > 1000) {
    dirty = false;
    drawnAt = now;
    Model m = net::snapshot();
    m.hpa = hpa;
    if (trend.ready() && !isnan(hpa)) m.hpaDelta3h = trend.delta(hpa);
    setRotation(rotation);
    if (holding) ui::hold(canvas, holding);
    else if (screen == STOCKS) ui::stocks(canvas, m, page);
    else if (screen == TASKS) ui::tasks(canvas, m, page);
    else ui::weather(canvas, m);
    show();
    led(m);
  }
  delay(30);
}
