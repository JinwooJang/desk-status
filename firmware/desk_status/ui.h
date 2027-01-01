// 화면 그리기. LGFX_Sprite에만 그리므로 PC에서도 같은 그림을 뽑아 볼 수 있다(tests/preview.cpp).
#pragma once
#include <stdio.h>
#include <string>
#include "fonts.h"
#include "model.h"

namespace ui {
using Canvas = LGFX_Sprite;
constexpr uint32_t BG = 0x0B0E14u, CARD = 0x1A1F2Au, LINE = 0x2A3140u, TEXT = 0xF2F4F8u, SUB = 0x98A2B3u;
constexpr uint32_t UP = 0xFF5A5Fu, DOWN = 0x4D94FFu, OK = 0x35C77Bu, WARN = 0xFFB020u;  // 상승 빨강, 하락 파랑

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
inline void header(Canvas &g, const Model &m, const char *title, uint32_t dataAge, uint32_t staleAfter) {
  text(g, &F_LABEL, SUB, title, 8, 11, lgfx::middle_left);
  int x = g.width() - 8;
  if (m.hour >= 0) {
    char b[24];
    snprintf(b, sizeof b, "%02d:%02d", m.hour, m.minute);
    text(g, &F_LABEL, TEXT, b, x, 11, lgfx::middle_right);
    x -= width(g, &F_LABEL, b) + 8;
  }
  if (!m.wifi) text(g, &F_LABEL, WARN, "Wi-Fi 끊김", x, 11, lgfx::middle_right);
  else if (dataAge != NEVER && dataAge > staleAfter) text(g, &F_LABEL, WARN, age(dataAge).c_str(), x, 11, lgfx::middle_right);
}

inline void message(Canvas &g, const char *title, const char *l1 = "", const char *l2 = "", int cy = -1) {
  int x = g.width() / 2, y = cy < 0 ? g.height() / 2 : cy;
  text(g, &F_BODY, TEXT, title, x, *l1 ? y - 18 : y, lgfx::middle_center);
  if (*l1) text(g, &F_LABEL, SUB, l1, x, y + 8, lgfx::middle_center);
  if (*l2) text(g, &F_LABEL, SUB, l2, x, y + 26, lgfx::middle_center);
}
inline void clear(Canvas &g) { g.fillScreen(rgb(g, BG)); }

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

constexpr int STOCK_ROWS = 4;
inline int stockPages(const Model &m) { return m.nStocks ? (m.nStocks + STOCK_ROWS - 1) / STOCK_ROWS : 1; }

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
  constexpr int ROWS = 3;
  clear(g);
  const char *TITLE = "작업 진행률";
  header(g, m, TITLE, m.feedAge, 180);
  if (feedMissing(g, m)) return;
  if (!m.nTasks) return message(g, "진행 중인 작업이 없어요", "", "", 74);
  int pages = (m.nTasks + ROWS - 1) / ROWS;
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
inline void weatherIcon(Canvas &g, int c, bool day, int x, int y) {
  auto sun = [&](int cx, int cy, int r) {
    if (!day) { g.fillCircle(cx, cy, r, rgb(g, 0xFFE08A)); g.fillCircle(cx + r / 2, cy - r / 3, r * 5 / 6, rgb(g, BG)); return; }
    g.fillCircle(cx, cy, r, rgb(g, 0xFFC53D));
    for (int i = 0; i < 8; i++) {
      float a = i * 0.7854f;
      g.drawWideLine(cx + cosf(a) * (r + 4), cy + sinf(a) * (r + 4), cx + cosf(a) * (r + 8), cy + sinf(a) * (r + 8), 1.5f, rgb(g, 0xFFC53D));
    }
  };
  auto cloud = [&](int cx, int cy, uint32_t col) {
    uint32_t k = rgb(g, col);
    g.fillCircle(cx - 11, cy + 2, 9, k); g.fillCircle(cx + 1, cy - 5, 12, k); g.fillCircle(cx + 13, cy + 3, 8, k);
    g.fillRoundRect(cx - 20, cy + 1, 41, 11, 5, k);
  };
  if (c <= 1) return sun(x, y, 13);
  if (c == 2) { sun(x + 9, y - 8, 9); return cloud(x - 3, y + 5, 0xD5DCE8); }
  if (c == 45 || c == 48) { for (int i = 0; i < 4; i++) g.fillRoundRect(x - 19 + (i & 1) * 5, y - 12 + i * 8, 33, 4, 2, rgb(g, 0xAAB4C4)); return; }
  cloud(x, y - 5, c == 3 ? 0xB8C2D1 : 0x93A0B4);
  bool snow = (c >= 71 && c <= 77) || c == 85 || c == 86;
  if (c >= 95) g.fillTriangle(x + 3, y + 5, x - 6, y + 17, x + 1, y + 15, rgb(g, 0xFFC53D)), g.fillTriangle(x - 1, y + 13, x + 7, y + 12, x - 3, y + 24, rgb(g, 0xFFC53D));
  else if (c != 3) for (int i = -1; i < 2; i++) {
    if (snow) g.fillCircle(x + i * 11, y + 15 + (i & 1) * 3, 2, rgb(g, TEXT));
    else g.drawWideLine(x + i * 11 + 2, y + 11, x + i * 11 - 2, y + 19, 1.5f, rgb(g, DOWN));
  }
}

inline void pressureCard(Canvas &g, const Model &m, int left, int top, int w, int h) {
  char b[40];
  int x = left + w / 2;
  g.fillRoundRect(left, top, w, h, 10, rgb(g, CARD));
  text(g, &F_LABEL, SUB, "이 자리의 기압", x, top + 15, lgfx::middle_center, CARD);
  if (isnan(m.hpa)) return text(g, &F_BODY, WARN, "센서 없음", x, top + 44, lgfx::middle_center, CARD);
  snprintf(b, sizeof b, "%.0f", m.hpa);
  int n = width(g, &F_NUM, b), at = x - (n + 4 + width(g, &F_LABEL, "hPa")) / 2;
  text(g, &F_NUM, TEXT, b, at, top + h / 2, lgfx::middle_left, CARD);
  text(g, &F_LABEL, SUB, "hPa", at + n + 4, top + h / 2 + 5, lgfx::middle_left, CARD);
  if (isnan(m.hpaDelta3h)) return text(g, &F_LABEL, SUB, "변화 재는 중", x, top + h - 15, lgfx::middle_center, CARD);
  snprintf(b, sizeof b, "3시간 %+.1f", m.hpaDelta3h);
  text(g, &F_LABEL, m.hpaDelta3h <= -2 ? WARN : SUB, b, x, top + h - 15, lgfx::middle_center, CARD);
}

inline void weather(Canvas &g, const Model &m) {  // 가로는 좌우로, 세로는 위아래로 나눈다
  bool wide = g.width() > g.height();
  clear(g);
  header(g, m, "날씨", m.weatherAge, 5400);
  int cx = wide ? 64 : 67, top = wide ? 46 : 54;
  char b[40];
  if (m.hasWeather) {
    weatherIcon(g, m.code, m.day, wide ? 28 : 29, top);
    snprintf(b, sizeof b, "%.0f°", m.temp);
    text(g, &F_BIG, TEXT, b, 129, top, lgfx::middle_right);
    text(g, &F_BODY, TEXT, weatherName(m.code), cx, wide ? 82 : 96, lgfx::middle_center);
    snprintf(b, sizeof b, "최고 %.0f°  최저 %.0f°", m.tmax, m.tmin);
    text(g, &F_LABEL, SUB, b, cx, wide ? 104 : 118, lgfx::middle_center);
    snprintf(b, sizeof b, "습도 %d%%  비 %d%%", m.humidity, m.rainPct);
    text(g, &F_LABEL, SUB, b, cx, wide ? 122 : 137, lgfx::middle_center);
  } else {
    text(g, &F_BODY, TEXT, m.wifi ? "불러오는 중" : m.wifiFailed ? "연결 실패" : "연결 대기 중", cx, 72, lgfx::middle_center);
    if (m.wifiFailed) text(g, &F_LABEL, SUB, "BOOT 5초 = 설정", cx, 94, lgfx::middle_center);
  }
  if (wide) pressureCard(g, m, 136, 26, 98, 103);
  else pressureCard(g, m, 6, 156, 123, 78);
}

enum Screen { STOCKS, TASKS, WEATHER };
// 중계 서버를 넣지 않은 보드는 주가와 진행률이 없으니 어느 자세든 날씨만 보여 준다
inline void draw(Canvas &g, const Model &m, Screen s, int page) {
  if (!m.feedSet || s == WEATHER) weather(g, m);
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
