// 책상용 상태 표시기: 보드를 돌려 세우면 화면이 바뀐다.
//   중계 서버를 넣지 않았으면 어느 자세든 날씨
//   세움 = 주가, 화면을 위로 눕힘 = 날씨와 기압, 세워서 뒤집음 = 작업 진행률 (케이스 없이 세로로 들면 날씨의 세로 화면)
// BOOT 짧게: 다음 쪽, 마지막 쪽에서는 스노우볼 시계 → 모래시계 → 고도계 → 처음으로 (toys.h) · 2초: 방향 맞추기 · 5초: Wi-Fi 설정
#include <LovyanGFX.hpp>
#include "model.h"
#include "orient.h"
#include "ui.h"
#include "toys.h"
#include "screen.h"
#include "config.h"
#include "net.h"
#include "portal.h"
#include "version.h"

static board::Imu imu;
static board::Barometer baro;
static Orient orient;
static PressureTrend trend;
static Config config;
static float hpa = NAN;
static toys::Box play;
constexpr int BRIGHT = 200;

// 지금 화면에 무엇이 나와 있는지. 바뀌면 바뀐 것에 맞는 전환을 고른다
struct View {
  int screen = -1, page = 0, rotation = 1, sky = -1;  // screen -1: 모름(바로 그린다), sky: 움직이는 날씨의 종류와 낮밤, -1이면 멈춘 화면
  bool toy() const { return screen >= 20; }
  bool live() const { return sky >= 0 || toy(); }  // loop가 계속 그리는 화면
  bool operator==(const View &o) const { return screen == o.screen && page == o.page && rotation == o.rotation && sky == o.sky; }
};
constexpr int HOLD = 10;  // BOOT를 누르고 있을 때의 안내
constexpr int TOY = 20;   // 센서로 노는 화면 (toys::Kind를 더한다)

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

// 애니메이션 시험: 초당 60장을 목표로 장면을 차례로 보여 주며 실제 간격을 잰다. 설정 화면에서 켜고 끈다.
// 한 장을 보내는 데 13ms(40MHz)가 걸려서, 메모리가 되면 버퍼 두 개로 보내는 동안 다음 장을 그린다.
// BOOT 짧게: 다음 장면 · 1초: 끝내기
static void animate(int rotation) {
  uint16_t *buf[2] = {frame, nullptr};
  if (rotation != 3) rotation = 1;
  setRotation(rotation);
  if (heap_caps_get_free_size(MALLOC_CAP_DMA) > sizeof frame + 50000) buf[1] = (uint16_t *)heap_caps_malloc(sizeof frame, MALLOC_CAP_DMA);
  anim::Show show;
  Model m = net::snapshot();
  m.hpa = hpa;
  for (int i = 0; i < 2; i++) {
    if (!(show.pages[i] = sheet[i])) continue;
    canvas.setBuffer(sheet[i], anim::W, anim::H, 16);
    anim::drawPage(canvas, i, m);
  }
  float gx = 0, gy = 1;
  int cur = 0, frames = 0, fps = 0;
  uint32_t start = millis(), sent = micros(), began = sent, second = sent, drawUs = 0, downAt = 0;
  bool first = true;
  auto enter = [&](int scene) { lcd.waitDMA(); canvas.setBuffer(frame, anim::W, anim::H, 16); show.enter(scene, m, canvas); began = second = micros(); frames = fps = 0; first = true; };
  enter(portal::demo.scene);
  while (portal::demo.on && millis() - start < 300000) {
    if (board::pressed()) { if (!downAt) downAt = millis() | 1; else if (millis() - downAt > 1000) break; }
    else if (downAt) { if (millis() - downAt > 30) portal::demo.next = true; downAt = 0; }
    int scene = portal::demo.scene;
    uint32_t now = micros();
    if (portal::demo.next || now - began > anim::seconds(scene) * 1e6f || !show.has(scene)) {
      portal::demo.next = false;
      console.printf("anim %d: %.1f fps, worst %.1f ms, draw %u us, %s\n", scene, portal::demo.stat[scene].fps, portal::demo.stat[scene].worst, (unsigned)drawUs, buf[1] ? "two buffers" : "one buffer");
      do scene = (scene + 1) % anim::SCENES; while (!show.has(scene));
      portal::demo.scene = scene;
      enter(scene);
      now = micros();
    }
    float x, y, z;
    if (scene == anim::BALLS && imu.read(x, y, z)) {
      float a, b;
      orient.gravity(x, y, rotation, a, b);
      gx += (a - gx) * 0.4f;
      gy += (b - gy) * 0.4f;
    }
    float t = (now - began) / 1e6f;
    if (scene == anim::SKY_SCENE) now = beam([&](const paint::Band &b, float) { show.sky(b, t, m); });  // 실제 날씨 화면과 같은 방법
    else {
      canvas.setBuffer(buf[cur], anim::W, anim::H, 16);
      show.draw(canvas, scene, t, first ? 1 / 60.0f : (now - sent) / 1e6f, gx, gy, fps);
      drawUs = micros() - now;
      lcd.waitDMA();
      now = pace();
      lcd.pushImageDMA(0, 0, anim::W, anim::H, (lgfx::swap565_t *)buf[cur]);
      if (buf[1]) cur ^= 1; else lcd.waitDMA();
    }
    anim::Stat &s = portal::demo.stat[scene];
    if (!first) { s.worst = fmaxf(s.worst, (now - sent) / 1000.0f); frames++; }
    else { s.worst = 0; second = now; }
    first = false;
    sent = now;
    if (now - second >= 1000000) { s.fps = frames * 1e6f / (now - second); fps = s.fps + 0.5f; frames = 0; second = now; }
  }
  lcd.waitDMA();
  portal::demo.on = false;
  waitRelease();
  free(buf[1]);
  canvas.setBuffer(frame, anim::W, anim::H, 16);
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
    if (portal::demo.on) { animate(1); setRotation(1); drawn = -1; }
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
  lcd.startWrite();  // 이 선에는 화면만 있으니 계속 잡고 있는다
  for (auto &p : sheet) p = (uint16_t *)heap_caps_malloc(sizeof frame, MALLOC_CAP_SPIRAM);
  play.back = (uint16_t *)heap_caps_malloc(sizeof frame, MALLOC_CAP_SPIRAM);
  Config::loadToys(play.sand.pick, play.lift.bestSpeed, play.lift.bestRise);
  if (play.sand.pick < 0 || play.sand.pick >= toys::Sand::TIMES) play.sand.pick = 2;
  setRotation(1);
  bool fonts = loadFonts();
  bool imuOk = imu.begin(), baroOk = baro.begin();
  ui::check(canvas, imuOk, imu.addr, baroOk, baro.addr, ESP.getPsramSize() / 1024, FW_VERSION);
  show();
  board::backlight(BRIGHT);
  console.printf("desk-status %s, fonts %d, imu 0x%02X, bmp280 0x%02X, psram %u, flash %u\n", FW_VERSION, fonts, imu.addr, baro.addr,
                (unsigned)ESP.getPsramSize(), (unsigned)ESP.getFlashChipSize());
  for (uint32_t t = millis(); millis() - t < 4000 && !board::pressed();) delay(20);
  waitRelease();
  if (imuOk && !Config::loadOrient(orient)) calibrate();
  if (portal::take(config)) return;  // 그사이 USB로 설정했다
  if (config.ssid.length()) net::apply(config);
  else setupWifi();
}

static const ui::Screen BY_POSE[POSE_COUNT] = {ui::STOCKS, ui::WEATHER, ui::TASKS, ui::WEATHER, ui::WEATHER};

static void led(const Model &m, uint32_t over) {
  static uint32_t last = 0xFFFFFFFF;
  uint32_t c = 0;
  if (m.feedAge != NEVER && m.feedAge < 180)
    for (int i = 0; i < m.nTasks; i++) {
      if (m.tasks[i].state == TASK_FAIL) c = 0x180000;
      else if (m.tasks[i].state == TASK_WAIT && !c) c = 0x140800;
    }
  if (over) c = over;
  if (c == last) return;
  last = c;
  rgbLedWrite(board::PIN_LED, c >> 16, c >> 8 & 255, c & 255);
}

// 센서로 노는 화면으로 들어가거나(k) 나온다(NONE). 센서는 그 화면에 필요한 만큼만 빠르게 돌린다
static void enterToy(toys::Kind k, const Model &m, bool flipped) {
  if (play.kind == toys::GLOBE) imu.gyro(false);
  if (play.kind == toys::LIFT) baro.fast(false);
  if (k == toys::GLOBE) imu.gyro(true);
  if (k == toys::LIFT) baro.fast(true);
  play.enter(k, m, flipped);
  console.printf("toy %d\n", k);
}

// 센서를 읽어 지난 장부터 지금까지만큼 움직인다
static void stepToy(int rotation) {
  static uint32_t last = 0, baroAt = 0;
  uint32_t now = micros();
  float dt = fminf((now - last) / 1e6f, 0.5f), x, y, z, w, p, c;
  last = now;
  toys::Motion m;
  if (imu.read(x, y, z)) { orient.gravity(x, y, rotation, m.gx, m.gy); m.pull = sqrtf(x * x + y * y + z * z); }
  if (play.kind == toys::GLOBE && imu.spin(w)) m.spin = -w * orient.nz;
  play.step(m, dt);
  if (play.kind == toys::LIFT && now - baroAt >= 45000) {
    if (baro.read(p, c)) play.lift.sample(p, fminf((now - baroAt) / 1e6f, 0.5f));
    baroAt = now;
  }
  // 모래가 다 떨어지면 8초 동안 화면 밝기가 숨을 쉰다
  static int light = BRIGHT;
  float done = play.kind == toys::SAND ? play.sand.sinceDone : 9;
  int want = done < 8 ? BRIGHT * (0.55f + 0.45f * cosf(done * 6.2831853f)) : BRIGHT;
  if (want != light) board::backlight(light = want);
  // 고른 시간과 최고 기록은 꺼도 남는다
  static int pick = play.sand.pick;
  if ((play.sand.pick != pick && play.sand.state != toys::Sand::ADJUST) || play.lift.record) {
    pick = play.sand.pick;
    play.lift.record = false;
    Config::saveToys(pick, play.lift.bestSpeed, play.lift.bestRise);
  }
}

// 데이터와 보기가 바뀌었을 때 화면을 맞춘다. 움직이는 날씨는 여기서 글자만 준비하고 loop가 계속 그린다
static void refresh(const Model &m, const View &v, View &shown, ui::Overlay &ink, std::string &key) {
  auto note = [](int s) { return s < 0 || (s >= HOLD && s < TOY); };
  bool moved = !(v == shown), plain = note(shown.screen) || note(v.screen);
  bool same = v.toy() && v.screen == shown.screen;  // 노는 화면은 뒤집어도 물건이 그대로 있는 것처럼 바로 돌린다
  bool turn = moved && !plain && !same && v.rotation != shown.rotation;
  bool blend = moved && !plain && !same && !turn && sheet[0] && sheet[1];
  std::string now = v.toy() ? play.key(m) : v.sky < 0 ? "" : ui::weatherKey(m);
  if (v.live() && !moved && now == key) return;
  if (turn) for (int i = 9; i >= 0; i--) { board::backlight(BRIGHT * i * i / 100); delay(12); }  // 어두워진 사이에 방향을 바꾼다
  lcd.waitDMA();
  if (blend) memcpy(sheet[0], frame, sizeof frame);
  setRotation(v.rotation);
  if (v.live()) {
    canvas.fillScreen(0);
    if (v.toy()) play.text(canvas, m); else ui::weatherText(canvas, m, ui::INK);
    ink.capture(canvas);
  } else if (v.screen >= HOLD) ui::hold(canvas, v.screen - HOLD);
  else ui::draw(canvas, m, (ui::Screen)v.screen, v.page);
  auto next = [&](const paint::Band &b, float t) {
    if (v.toy()) play.band(b, ink);
    else if (v.sky >= 0) ui::weatherBand(b, m, ink, t);
    else memcpy(b.px, sheet[1] + b.y0 * b.w, b.w * (b.y1 - b.y0) * 2);
  };
  if (blend) {
    bool sideways = !v.live() && v.screen == shown.screen && v.page != shown.page;  // 같은 화면의 다음 쪽은 옆으로, 나머지는 겹쳐서
    if (!v.live()) memcpy(sheet[1], frame, sizeof frame);
    uint32_t from = micros(), span = sideways ? 450000 : 350000;
    for (float k = 0; k < 1;) {
      k = fminf(1, (micros() - from + 16667) / (float)span);
      if (sideways) { float e = 1 - (1 - k) * (1 - k) * (1 - k); beam([&](const paint::Band &b, float) { paint::slide(b, sheet[0], sheet[1], b.w * e + 0.5f); }); }
      else beam([&](const paint::Band &b, float t) { next(b, t); paint::fade(b, sheet[0], k * 32 + 0.5f); });
    }
  } else if (!v.live()) show();
  if (turn) for (int i = 1; i <= 16; i++) {
    if (v.live()) beam(next); else delay(14);
    board::backlight(BRIGHT * i * i / 256);
  }
  shown = v;
  key = now;
}

void loop() {
  static int rotation = 1, page = 0, holding = 0;
  static ui::Screen screen = ui::STOCKS;
  static Pose pose = POSE_UNKNOWN;
  static uint32_t downAt = 0, drawnAt = 0, pageAt = 0, baroAt = 0, imuAt = 0;
  static bool down = false, dirty = true;
  static Model m;
  static View shown;
  static ui::Overlay ink;
  static std::string key;
  uint32_t now = millis();

  if (portal::take(config)) dirty = true;
  if (portal::demo.on) {
    animate(rotation);
    pageAt = now = millis();
    shown = {};
    dirty = true;
  }

  float x, y, z;
  if (now - imuAt >= 30 && (imuAt = now, imu.read(x, y, z))) {
    Pose p = orient.update(x, y, z, now);
    if (p != POSE_UNKNOWN && p != pose) {
      console.printf("pose %d: %.2f %.2f %.2f\n", p, x, y, z);
      pose = p;
      screen = BY_POSE[p];
      if (!play.kind) rotation = orient.rotation(p);
      else if (p == POSE_STAND || p == POSE_FLIP) { rotation = orient.rotation(p); play.turn(rotation == 3); }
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
    if (holding) shown = {};
    if (holding == 2) setupWifi();
    if (holding == 1) {
      if (imu.addr) calibrate();
      pose = POSE_UNKNOWN;
      pageAt = now = millis();
    } else if (now - downAt > 30) {
      // 남은 쪽이 있으면 다음 쪽(방향을 모르면 다음 화면), 없으면 센서로 노는 화면으로
      bool more = !play.kind && m.feedSet && (orient.valid ? page % ui::pages(m, screen) + 1 < ui::pages(m, screen) : screen < ui::WEATHER);
      if (more && orient.valid) page++;
      else if (more) { screen = (ui::Screen)(screen + 1); page = 0; }
      else {
        toys::Kind k = (toys::Kind)((play.kind + 1) % toys::KINDS);
        rotation = k == toys::NONE ? (pose == POSE_UNKNOWN ? 1 : orient.rotation(pose)) : rotation == 3 ? 3 : 1;
        enterToy(k, m, rotation == 3);
        if (k == toys::NONE) { page = 0; if (!orient.valid) screen = ui::STOCKS; }
      }
      if (!play.kind) net::refresh = true;
      pageAt = now;
    }
    holding = 0;
    dirty = true;
  }
  if (!play.kind && now - pageAt > 7000) { page++; pageAt = now; dirty = true; }

  if (dirty || now - drawnAt > (play.kind ? 150 : 1000)) {
    dirty = false;
    drawnAt = now;
    m = net::snapshot();
    m.hpa = hpa;
    if (trend.ready() && !isnan(hpa)) m.hpaDelta3h = trend.delta(hpa);
    View v;
    v.rotation = rotation;
    v.screen = ui::shownScreen(m, screen);
    v.page = ui::shownPage(m, (ui::Screen)v.screen, page);
    if (v.screen == ui::WEATHER && m.hasWeather) v.sky = sky::kindOf(m.code) * 2 + m.day;
    if (play.kind) { play.look(m); v.screen = TOY + play.kind; v.page = 0; v.sky = -1; }
    if (holding) { v.screen = HOLD + holding; v.page = 0; v.sky = -1; }
    refresh(m, v, shown, ink, key);
    bool done = play.kind == toys::SAND && play.sand.sinceDone < 8;
    led(m, done ? ((int)(play.sand.sinceDone * 2) & 1 ? 0x000400 : 0x002808) : 0);
  }
  if (shown.toy()) {
    stepToy(rotation);
    beam([&](const paint::Band &b, float) { play.band(b, ink); });
  } else if (shown.sky >= 0) beam([&](const paint::Band &b, float t) { ui::weatherBand(b, m, ink, t); });
  else delay(30);
}
