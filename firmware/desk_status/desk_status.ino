// 책상용 상태 표시기: 보드를 돌려 세우면 화면이 바뀐다.
//   세움 = 주가, 화면을 위로 눕힘 = 날씨와 기압, 세워서 뒤집음 = 작업 진행률 (케이스 없이 세로로 들면 날씨의 세로 화면)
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

// 안내대로 놓고 가만히 있으면 저절로 넘어간다. BOOT를 짧게 누르면 바로 넘어가고, 길게 누르면 건너뛴다
static void calibrate() {
  float sx = 0, sy = 0;
  setRotation(1);
  for (int step = 0; step < 2;) {
    float x = 0, y = 0, z = 0;
    Still still;
    still.reset(millis());
    for (;;) {
      float a, b, c;
      if (imu.read(a, b, c)) { x += (a - x) * 0.3f; y += (b - y) * 0.3f; z += (c - z) * 0.3f; }
      bool ok = step ? Orient::lying(z) : Orient::standing(x, y);
      uint32_t t = still.update(x, y, z, ok, millis());
      ui::calibrate(canvas, step, ok, t * 100 / Still::NEED);
      show();
      if (t >= Still::NEED) break;
      if (board::pressed()) {
        uint32_t from = millis();
        waitRelease();
        if (millis() - from > 1500) return;
        if (ok) break;
      }
      delay(40);
    }
    console.printf("calibrate %d: %.2f %.2f %.2f\n", step, x, y, z);
    if (!step) { sx = x; sy = y; step = 1; }
    else { step = orient.calibrate(sx, sy, x, y, z) ? 2 : 0; if (step == 2) Config::saveOrient(orient); }
  }
  ui::clear(canvas);
  ui::message(canvas, "방향을 맞췄어요");
  show();
  delay(1000);
}

// 보드의 Wi-Fi를 열고 설정을 기다린다. USB로 꽂은 폰이나 컴퓨터에서 넣어도 된다
static void setupWifi() {
  char ssid[16], pass[12];
  int drawn = -1;
  setRotation(1);
  ui::clear(canvas);
  ui::message(canvas, "Wi-Fi를 찾는 중");
  show();
  portal::openAp(ssid, pass);
  while (!portal::take(config)) {
    int phone = usblink::phone();
    if (phone != drawn) { drawn = phone; ui::setup(canvas, ssid, pass, phone); show(); }
    if (config.ssid.length() && board::pressed()) { waitRelease(); break; }  // 그만두기
    delay(30);
  }
  portal::closeAp();
  net::apply(config);
}

void setup() {
  config.load();
  portal::begin(config);
  board::begin();
  lcd.init();
  lcd.fillScreen(0);
  setRotation(1);
  bool fonts = loadFonts();
  bool imuOk = imu.begin(), baroOk = baro.begin();
  ui::check(canvas, imuOk, imu.addr, baroOk, baro.addr, ESP.getPsramSize() / 1024, FW_VERSION);
  show();
  board::backlight(200);
  console.printf("desk-status %s, fonts %d, imu 0x%02X, bmp280 0x%02X, psram %u, flash %u\n", FW_VERSION, fonts, imu.addr, baro.addr,
                (unsigned)ESP.getPsramSize(), (unsigned)ESP.getFlashChipSize());
  for (uint32_t t = millis(); millis() - t < 4000 && !board::pressed();) delay(20);
  waitRelease();
  if (imuOk && !Config::loadOrient(orient)) calibrate();
  portal::take(config);  // 그사이 USB로 설정했을 수 있다
  if (config.ssid.length()) net::apply(config);
  else setupWifi();
}

enum Screen { STOCKS, TASKS, WEATHER };
static const Screen BY_POSE[POSE_COUNT] = {STOCKS, WEATHER, TASKS, WEATHER, WEATHER};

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
  static Pose pose = POSE_UNKNOWN;
  static uint32_t downAt = 0, drawnAt = 0, pageAt = 0, baroAt = 0;
  static bool down = false, dirty = true;
  uint32_t now = millis();

  if (portal::take(config)) { net::apply(config); dirty = true; }

  float x, y, z;
  if (imu.read(x, y, z)) {
    Pose p = orient.update(x, y, z, now);
    if (p != POSE_UNKNOWN && p != pose) {
      console.printf("pose %d: %.2f %.2f %.2f\n", p, x, y, z);
      pose = p;
      screen = BY_POSE[p];
      rotation = orient.rotation(p);
      page = 0;
      pageAt = now;
      dirty = true;
    }
  }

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
      pose = POSE_UNKNOWN;
      pageAt = now = millis();
    } else if (now - downAt > 30) {
      if (orient.valid) { page++; net::refresh = true; }
      else { screen = (Screen)((screen + 1) % 3); page = 0; }  // 방향을 모르면 버튼으로 넘긴다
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
