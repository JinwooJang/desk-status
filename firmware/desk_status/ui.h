// 화면 그리기. LGFX_Sprite에만 그리므로 PC에서도 같은 그림을 뽑아 볼 수 있다(tests/preview.cpp).
#pragma once
#include <stdio.h>
#include <string>
#include <vector>
#include "fonts.h"
#include "model.h"
#include "sky.h"

namespace ui {
using Canvas = LGFX_Sprite;
constexpr uint32_t BG = 0x0B0E14u, CARD = 0x1A1F2Au, LINE = 0x2A3140u, TEXT = 0xF2F4F8u, SUB = 0x98A2B3u;
constexpr uint32_t UP = 0xFF5A5Fu, DOWN = 0x4D94FFu, OK = 0x35C77Bu, WARN = 0xFFB020u;  // 상승 빨강, 하락 파랑
// 글자 묶음의 색. INK는 움직이는 배경 위에 얹을 글자라 검은 바탕에 밝게 그린다(Overlay)
struct Tone { uint32_t bg, card, text, sub, warn; };
constexpr Tone PAPER = {BG, CARD, TEXT, SUB, WARN}, INK = {0, 0, 0xFFFFFF, 0xD3DCE9, 0xFFC457};

inline void text(Canvas &g, const lgfx::IFont *f, uint32_t color, const char *s, int x, int y, lgfx::textdatum_t d, uint32_t bg = BG) {
  g.setFont(f);
  g.setTextColor(g.color888(color >> 16, color >> 8 & 255, color & 255), g.color888(bg >> 16, bg >> 8 & 255, bg & 255));
  g.setTextDatum(d);
  g.drawString(s, x, y);
}
inline uint32_t rgb(Canvas &g, uint32_t c) { return g.color888(c >> 16, c >> 8 & 255, c & 255); }
inline int width(Canvas &g, const lgfx::IFont *f, const char *s) { g.setFont(f); return g.textWidth(s); }

// 폭에 맞게 줄이고 … 를 붙인다
inline std::string fit(Canvas &g, const lgfx::IFont *f, const char *s, int w) {
  std::string t = s;
  if (width(g, f, s) <= w) return t;
  while (!t.empty()) {
    do { unsigned char c = t.back(); t.pop_back(); if ((c & 0xC0) != 0x80) break; } while (!t.empty());
    std::string u = t + "…";
    if (width(g, f, u.c_str()) <= w) return u;
  }
  return "";
}

inline std::string money(float v, bool usd) {
  char b[24];
  if (usd) { snprintf(b, sizeof b, "$%.2f", v); return b; }
  snprintf(b, sizeof b, "%.0f", v);
  std::string s = b;
  for (int i = (int)s.size() - 3; i > 0 && s[i - 1] != '-'; i -= 3) s.insert(i, ",");
  return s;
}
inline std::string age(uint32_t s) {
  char b[24];
  if (s < 90) return "방금";
  if (s < 5400) snprintf(b, sizeof b, "%u분 전", (unsigned)((s + 30) / 60));
  else if (s < 172800) snprintf(b, sizeof b, "%u시간 전", (unsigned)((s + 1800) / 3600));
  else return "오래 전";
  return b;
}

// 맨 위 한 줄: 제목, 오래된 데이터 표시, 시각
inline void header(Canvas &g, const Model &m, const char *title, uint32_t dataAge, uint32_t staleAfter, const Tone &c = PAPER) {
  text(g, &F_LABEL, c.sub, title, 8, 11, lgfx::middle_left, c.bg);
  int x = g.width() - 8;
  if (m.hour >= 0) {
    char b[24];
    snprintf(b, sizeof b, "%02d:%02d", m.hour, m.minute);
    text(g, &F_LABEL, c.text, b, x, 11, lgfx::middle_right, c.bg);
    x -= width(g, &F_LABEL, b) + 8;
  }
  if (!m.wifi) text(g, &F_LABEL, c.warn, "Wi-Fi 끊김", x, 11, lgfx::middle_right, c.bg);
  else if (dataAge != NEVER && dataAge > staleAfter) text(g, &F_LABEL, c.warn, age(dataAge).c_str(), x, 11, lgfx::middle_right, c.bg);
}

inline void message(Canvas &g, const char *title, const char *l1 = "", const char *l2 = "", int cy = -1) {
  int x = g.width() / 2, y = cy < 0 ? g.height() / 2 : cy;
  text(g, &F_BODY, TEXT, title, x, *l1 ? y - 18 : y, lgfx::middle_center);
  if (*l1) text(g, &F_LABEL, SUB, l1, x, y + 8, lgfx::middle_center);
  if (*l2) text(g, &F_LABEL, SUB, l2, x, y + 26, lgfx::middle_center);
}
inline void clear(Canvas &g) { g.fillScreen(rgb(g, BG)); }
inline paint::Band whole(Canvas &g) { return {(uint16_t *)g.getBuffer(), (int)g.width(), (int)g.height(), 0, (int)g.height()}; }

// 데이터가 없을 때의 안내. 그렸으면 true
inline bool feedMissing(Canvas &g, const Model &m) {
  if (m.feedAge != NEVER) return false;
  char b[80];
  if (m.wifiFailed) message(g, "Wi-Fi에 연결하지 못했어요", "비밀번호를 확인해 주세요", "BOOT 5초 = Wi-Fi 설정", 74);
  else if (m.feedError == 401 || m.feedError == 403) message(g, "토큰이 맞지 않아요", "설정에서 중계 서버의 토큰을", "다시 넣어 주세요", 74);
  else if (m.feedError) { snprintf(b, sizeof b, "주소와 서버를 확인해 주세요 (%d)", m.feedError); message(g, "중계 서버에 닿지 않아요", b, "", 74); }
  else message(g, "불러오는 중", m.wifi ? "중계 서버 응답을 기다려요" : "Wi-Fi 연결을 기다려요", "", 74);
  return true;
}

constexpr int STOCK_ROWS = 4, TASK_ROWS = 3;
inline int stockPages(const Model &m) { return m.nStocks ? (m.nStocks + STOCK_ROWS - 1) / STOCK_ROWS : 1; }
inline int taskPages(const Model &m) { return m.nTasks ? (m.nTasks + TASK_ROWS - 1) / TASK_ROWS : 1; }

// 제목 옆에 몇 번째 쪽인지
inline void dots(Canvas &g, const char *title, int page, int pages) {
  int x = 8 + width(g, &F_LABEL, title) + 10;
  for (int i = 0; pages > 1 && i < pages; i++) g.fillCircle(x + i * 8, 11, 2, rgb(g, i == page ? TEXT : LINE));
}

inline void stocks(Canvas &g, const Model &m, int page) {
  clear(g);
  const char *TITLE = "주가";
  header(g, m, TITLE, m.stockAge, 600);
  if (feedMissing(g, m)) return;
  if (!m.nStocks) return message(g, "표시할 종목이 없어요", "중계 서버의 종목 목록을 확인해 주세요", "", 74);
  int pages = stockPages(m);
  page %= pages;
  for (int i = 0; i < STOCK_ROWS; i++) {
    int k = page * STOCK_ROWS + i;
    if (k >= m.nStocks) break;
    const Stock &s = m.stocks[k];
    int y = 36 + i * 27;
    uint32_t c = s.pct > 0.004f ? UP : s.pct < -0.004f ? DOWN : SUB;
    char p[16];
    if (c == SUB) strcpy(p, "0.00%");
    else snprintf(p, sizeof p, "%+.2f%%", s.pct);
    text(g, &F_LABEL, c, p, 232, y, lgfx::middle_right);
    std::string v = money(s.price, s.usd);
    text(g, &F_LABEL, TEXT, v.c_str(), 170, y, lgfx::middle_right);
    int room = 170 - width(g, &F_LABEL, v.c_str()) - 8 - 8;
    text(g, &F_BODY, TEXT, fit(g, &F_BODY, s.name, room).c_str(), 8, y, lgfx::middle_left);
    if (i) g.drawFastHLine(8, y - 14, 224, rgb(g, CARD));
  }
  dots(g, TITLE, page, pages);
}

inline void tasks(Canvas &g, const Model &m, int page) {
  constexpr int ROWS = TASK_ROWS;
  clear(g);
  const char *TITLE = "작업 진행률";
  header(g, m, TITLE, m.feedAge, 180);
  if (feedMissing(g, m)) return;
  if (!m.nTasks) return message(g, "진행 중인 작업이 없어요", "", "", 74);
  int pages = taskPages(m);
  page %= pages;
  for (int i = 0; i < ROWS; i++) {
    int k = page * ROWS + i;
    if (k >= m.nTasks) break;
    const Task &t = m.tasks[k];
    int y = 24 + i * 37;
    uint32_t c = t.state == TASK_DONE ? OK : t.state == TASK_FAIL ? UP : t.state == TASK_WAIT ? WARN : DOWN;
    char b[16];
    if (t.state == TASK_DONE) strcpy(b, "완료");
    else if (t.state == TASK_FAIL) strcpy(b, "실패");
    else if (t.state == TASK_WAIT) strcpy(b, "확인 필요");
    else if (t.pct < 0) strcpy(b, "진행 중");
    else snprintf(b, sizeof b, "%d%%", t.pct);
    text(g, &F_LABEL, c, b, 232, y + 10, lgfx::middle_right);
    int room = 224 - width(g, &F_LABEL, b) - 10;
    text(g, &F_BODY, TEXT, fit(g, &F_BODY, t.title, room).c_str(), 8, y + 10, lgfx::middle_left);
    g.fillRoundRect(8, y + 23, 224, 6, 3, rgb(g, LINE));
    int w = t.state == TASK_DONE ? 224 : t.pct < 0 ? 0 : 224 * t.pct / 100;
    if (w) g.fillRoundRect(8, y + 23, w < 6 ? 6 : w, 6, 3, rgb(g, c));
  }
  dots(g, TITLE, page, pages);
}

// WMO 날씨 코드
inline const char *weatherName(int c) {
  if (c == 0) return "맑음";
  if (c == 1) return "대체로 맑음";
  if (c == 2) return "구름 조금";
  if (c == 3) return "흐림";
  if (c == 45 || c == 48) return "안개";
  if (c >= 51 && c <= 57) return "이슬비";
  if ((c >= 61 && c <= 67)) return "비";
  if ((c >= 71 && c <= 77) || c == 85 || c == 86) return "눈";
  if (c >= 80 && c <= 82) return "소나기";
  if (c >= 95) return "뇌우";
  return "날씨";
}

constexpr int CARD_BOX[2][4] = {{6, 156, 123, 78}, {136, 26, 98, 103}};  // 기압 칸: 세로 화면, 가로 화면
inline void pressure(Canvas &g, const Model &m, const int (&box)[4], const Tone &c) {
  char b[40];
  int x = box[0] + box[2] / 2, top = box[1], h = box[3];
  text(g, &F_LABEL, c.sub, "이 자리의 기압", x, top + 15, lgfx::middle_center, c.card);
  if (isnan(m.hpa)) return text(g, &F_BODY, c.warn, "센서 없음", x, top + 44, lgfx::middle_center, c.card);
  snprintf(b, sizeof b, "%.0f", m.hpa);
  int n = width(g, &F_NUM, b), at = x - (n + 4 + width(g, &F_LABEL, "hPa")) / 2;
  text(g, &F_NUM, c.text, b, at, top + h / 2, lgfx::middle_left, c.card);
  text(g, &F_LABEL, c.sub, "hPa", at + n + 4, top + h / 2 + 5, lgfx::middle_left, c.card);
  if (isnan(m.hpaDelta3h)) return text(g, &F_LABEL, c.sub, "변화 재는 중", x, top + h - 15, lgfx::middle_center, c.card);
  snprintf(b, sizeof b, "3시간 %+.1f", m.hpaDelta3h);
  text(g, &F_LABEL, m.hpaDelta3h <= -2 ? c.warn : c.sub, b, x, top + h - 15, lgfx::middle_center, c.card);
}

// 움직이는 배경 위에 얹을 글자. 글자를 매 장 새로 그리면 느려서(실측 초당 49장) 한 번 그린 것을 픽셀만 골라 들고 있는다.
// 검은 바탕에 그린 그림에서 가장 밝은 채널을 불투명도로 읽는다: 흰색은 불투명, 회색은 반투명한 흰색이 된다
class Overlay {
  std::vector<uint16_t> ink_;  // 줄마다 [길이 << 8 | x, 픽셀 길이만큼]을 되풀이한다
  uint16_t at_[241] = {};      // y줄이 시작하는 곳
  int h_ = 0;

 public:
  void capture(Canvas &g) {
    const uint16_t *p = (const uint16_t *)g.getBuffer();
    int w = g.width();
    h_ = g.height();
    ink_.clear();
    for (int y = 0; y < h_; y++, p += w) {
      at_[y] = ink_.size();
      for (int x = 0; x < w; x++) {
        if (!p[x]) continue;
        int from = x;
        while (x < w && p[x]) x++;
        ink_.push_back((x - from) << 8 | from);
        ink_.insert(ink_.end(), p + from, p + x);
      }
    }
    at_[h_] = ink_.size();
  }
  void blend(const paint::Band &b) const {
    if (b.h != h_) return;
    for (int y = b.y0; y < b.y1; y++) {
      const uint16_t *s = ink_.data() + at_[y], *end = ink_.data() + at_[y + 1];
      while (s < end) {
        uint16_t *p = b.row(y) + (*s & 255);
        for (int n = *s++ >> 8; n; n--, p++, s++) {
          uint16_t c = paint::swap(*s);
          int a = c >> 11, e = ((c >> 5 & 63) + 1) >> 1;
          if (e > a) a = e;
          if ((c & 31) > a) a = c & 31;
          a += a >> 4;
          *p = a >= 32 ? *s : paint::pack(((paint::spread(*p) * (32 - a)) >> 5 & 0x07E0F81F) + paint::spread(*s));
        }
      }
    }
  }
};

inline bool wide(int w, int h) { return w > h; }
// 날씨 화면의 글자. 가로는 좌우로, 세로는 위아래로 나눈다
inline void weatherText(Canvas &g, const Model &m, const Tone &c) {
  bool land = wide(g.width(), g.height());
  header(g, m, "날씨", m.weatherAge, 5400, c);
  int cx = land ? 64 : 67, top = land ? 46 : 54;
  char b[40];
  if (m.hasWeather) {
    snprintf(b, sizeof b, "%.0f°", m.temp);
    text(g, &F_BIG, c.text, b, 129, top, lgfx::middle_right, c.bg);
    text(g, &F_BODY, c.text, weatherName(m.code), cx, land ? 82 : 96, lgfx::middle_center, c.bg);
    snprintf(b, sizeof b, "최고 %.0f°  최저 %.0f°", m.tmax, m.tmin);
    text(g, &F_LABEL, c.sub, b, cx, land ? 104 : 118, lgfx::middle_center, c.bg);
    snprintf(b, sizeof b, "습도 %d%%  비 %d%%", m.humidity, m.rainPct);
    text(g, &F_LABEL, c.sub, b, cx, land ? 122 : 137, lgfx::middle_center, c.bg);
  } else {
    text(g, &F_BODY, c.text, m.wifi ? "불러오는 중" : m.wifiFailed ? "연결 실패" : "연결 대기 중", cx, 72, lgfx::middle_center, c.bg);
    if (m.wifiFailed) text(g, &F_LABEL, c.sub, "BOOT 5초 = 설정", cx, 94, lgfx::middle_center, c.bg);
  }
  pressure(g, m, CARD_BOX[land], c);
}
// 날씨 화면에 보이는 값 전부. 이것이 그대로면 글자를 다시 그리지 않는다
inline std::string weatherKey(const Model &m) {
  char b[120];
  snprintf(b, sizeof b, "%d:%d %.0f %.0f %.0f %d %d %d %.0f %.1f %d%d%d ", m.hour, m.minute, m.temp, m.tmax, m.tmin, m.code, m.humidity, m.rainPct, m.hpa, m.hpaDelta3h, m.hasWeather, m.wifi, m.wifiFailed);
  return b + (m.weatherAge != NEVER && m.weatherAge > 5400 ? age(m.weatherAge) : "");
}
// 움직이는 날씨 화면의 한 띠. text는 INK로 그린 weatherText를 담은 것
inline void weatherBand(const paint::Band &b, const Model &m, const Overlay &text, float t) {
  bool land = wide(b.w, b.h);
  const int *c = CARD_BOX[land];
  sky::draw(b, sky::kindOf(m.code), m.day, t, land ? 30 : 31, land ? 47 : 55);
  paint::plate(b, c[0], c[1], c[2], c[3], 10, 0x060A12, 0.34f);
  text.blend(b);
}

inline void weather(Canvas &g, const Model &m, float t = 0) {
  if (!m.hasWeather) {
    bool land = wide(g.width(), g.height());
    const int *c = CARD_BOX[land];
    clear(g);
    g.fillRoundRect(c[0], c[1], c[2], c[3], 10, rgb(g, CARD));
    return weatherText(g, m, PAPER);
  }
  Overlay o;
  g.fillScreen(0);
  weatherText(g, m, INK);
  o.capture(g);
  weatherBand(whole(g), m, o, t);
}

enum Screen { STOCKS, TASKS, WEATHER };
// 중계 서버를 넣지 않은 보드는 주가와 진행률이 없으니 어느 자세든 날씨만 보여 준다
inline Screen shownScreen(const Model &m, Screen s) { return m.feedSet ? s : WEATHER; }
inline int pages(const Model &m, Screen s) { return s == WEATHER || m.feedAge == NEVER ? 1 : s == STOCKS ? stockPages(m) : taskPages(m); }
inline int shownPage(const Model &m, Screen s, int page) { return page % pages(m, s); }
inline void draw(Canvas &g, const Model &m, Screen s, int page, float t = 0) {
  s = shownScreen(m, s);
  if (s == WEATHER) weather(g, m, t);
  else if (s == STOCKS) stocks(g, m, page);
  else tasks(g, m, page);
}

// 방향 맞추기: step 0은 세우기, 1은 눕히기. pct만큼 가만히 있었다
inline void calibrate(Canvas &g, int step, bool ok, int pct) {
  clear(g);
  text(g, &F_LABEL, SUB, step ? "방향 맞추기 2/2" : "방향 맞추기 1/2", 120, 16, lgfx::middle_center);
  text(g, &F_BODY, TEXT, step ? "화면이 하늘을 보게" : "이 글자가 똑바로 보이게", 120, 46, lgfx::middle_center);
  text(g, &F_BODY, TEXT, step ? "눕혀 주세요" : "가로로 세워 주세요", 120, 69, lgfx::middle_center);
  text(g, &F_LABEL, ok ? OK : WARN, ok ? "그대로 잠깐 기다려요" : step ? "아직 서 있어요" : "아직 누워 있어요", 120, 98, lgfx::middle_center);
  g.fillRoundRect(40, 116, 160, 6, 3, rgb(g, LINE));
  int w = 160 * (pct > 100 ? 100 : pct) / 100;
  if (ok && w >= 6) g.fillRoundRect(40, 116, w, 6, 3, rgb(g, OK));
}

// Wi-Fi 설정: 폰 카메라로 QR을 찍으면 보드의 Wi-Fi에 붙는다. 폰이 USB로 붙어 있으면 알림을 누르라고 알린다
inline void setup(Canvas &g, const char *ssid, const char *pass, bool usbPhone) {
  clear(g);
  if (usbPhone) {
    text(g, &F_LABEL, OK, "폰과 USB로 연결됐어요", 120, 22, lgfx::middle_center);
    text(g, &F_BODY, TEXT, "폰에 뜬 알림", 120, 54, lgfx::middle_center);
    text(g, &F_BODY, TEXT, "'네트워크에 로그인'을", 120, 77, lgfx::middle_center);
    text(g, &F_BODY, TEXT, "눌러 주세요", 120, 100, lgfx::middle_center);
    return;
  }
  char q[96];
  snprintf(q, sizeof q, "WIFI:T:WPA;S:%s;P:%s;;", ssid, pass);
  g.fillRoundRect(6, 12, 111, 111, 6, rgb(g, 0xFFFFFF));
  g.qrcode(q, 12, 18, 99, 3);
  text(g, &F_BODY, TEXT, "Wi-Fi 설정", 126, 16, lgfx::middle_left);
  text(g, &F_LABEL, SUB, "USB로 꽂거나 찍기", 126, 37, lgfx::middle_left);
  text(g, &F_LABEL, SUB, "이름", 126, 62, lgfx::middle_left);
  text(g, &F_LABEL, TEXT, ssid, 126, 78, lgfx::middle_left);
  text(g, &F_LABEL, SUB, "비밀번호", 126, 98, lgfx::middle_left);
  text(g, &F_LABEL, TEXT, pass, 126, 114, lgfx::middle_left);
}

inline void check(Canvas &g, bool imu, uint8_t imuAddr, bool bmp, uint8_t bmpAddr, int psramKb, const char *ver) {
  clear(g);
  text(g, &F_BODY, TEXT, "보드 점검", 8, 14, lgfx::middle_left);
  text(g, &F_LABEL, SUB, ver, 232, 14, lgfx::middle_right);
  char b[40];
  auto row = [&](int i, const char *n, bool ok, const char *v) {
    int y = 42 + i * 22;
    g.fillCircle(14, y, 4, rgb(g, ok ? OK : UP));
    text(g, &F_LABEL, TEXT, n, 26, y, lgfx::middle_left);
    text(g, &F_LABEL, ok ? SUB : UP, v, 232, y, lgfx::middle_right);
  };
  // 빨강·초록·파랑이 이 순서로 보여야 화면 색 설정이 맞다
  g.fillRect(150, 36, 26, 12, g.color888(255, 0, 0)); g.fillRect(178, 36, 26, 12, g.color888(0, 255, 0)); g.fillRect(206, 36, 26, 12, g.color888(0, 0, 255));
  row(0, "화면 색 순서", true, "");
  snprintf(b, sizeof b, "0x%02X", imuAddr); row(1, "방향 센서", imu, imu ? b : "응답 없음");
  snprintf(b, sizeof b, "0x%02X", bmpAddr); row(2, "기압 센서", bmp, bmp ? b : "응답 없음");
  snprintf(b, sizeof b, "%dKB", psramKb); row(3, "추가 메모리", psramKb > 0, psramKb > 0 ? b : "없음");
}
inline void hold(Canvas &g, int level) {
  clear(g);
  message(g, level == 2 ? "Wi-Fi 설정" : "방향 맞추기", "지금 놓으면 시작해요", level == 2 ? "" : "더 누르면 Wi-Fi 설정");
}
}  // namespace ui
