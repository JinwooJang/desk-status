// Wi-Fi 연결과 데이터 받기. 별도 태스크에서 돌아서 통신이 느려도 화면은 멈추지 않는다.
#pragma once
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <WiFi.h>
#include <mutex>
#include "config.h"
#include "parse.h"

namespace net {
constexpr uint32_t FEED_MS = 30000, WEATHER_MS = 15 * 60000, RETRY_MS = 60000;
inline std::mutex lock;
inline Model shared;
inline uint32_t feedAt = 0, weatherAt = 0, stockAgeThen = NEVER, upSince = 0;
inline bool haveFeed = false, haveWeather = false, everUp = false;
inline volatile bool refresh = false;
inline Config cfg;

// HTTP 상태 코드, 연결 실패는 음수
inline int get(const String &url, const String &token, String &body) {
  HTTPClient http;
  NetworkClient plain;
  NetworkClientSecure tls;
  bool ok;
  if (url.startsWith("https://")) {
    tls.useBuiltinCACertBundle();
    ok = http.begin(tls, url);
  } else ok = http.begin(plain, url);
  if (!ok) return -1;
  http.setConnectTimeout(6000);
  http.setTimeout(8000);
  if (token.length()) http.addHeader("Authorization", "Bearer " + token);
  int code = http.GET();
  if (code == 200) {
    if (http.getSize() > 16384) code = -2;
    else body = http.getString();
  }
  http.end();
  return code;
}

inline void feed() {
  String body;
  int code = get(cfg.feed, cfg.token, body);
  std::lock_guard<std::mutex> g(lock);
  if (code == 200 && !parseFeed(body.c_str(), shared)) code = -3;
  shared.feedError = code == 200 ? 0 : code;
  if (code == 200) {
    haveFeed = true;
    feedAt = millis();
    stockAgeThen = shared.stockAge;
  }
  Serial.printf("feed %d, stocks %d, tasks %d\n", code, shared.nStocks, shared.nTasks);
}

inline bool weather() {
  String body, url = "https://api.open-meteo.com/v1/forecast?latitude=" + String(cfg.lat, 2) + "&longitude=" + String(cfg.lon, 2) +
    "&current=temperature_2m,relative_humidity_2m,apparent_temperature,is_day,weather_code"
    "&daily=temperature_2m_max,temperature_2m_min,precipitation_probability_max&timezone=auto&forecast_days=1";
  int code = get(url, "", body);
  long tz = 0;
  bool ok = false;
  {
    std::lock_guard<std::mutex> g(lock);
    if (code == 200 && parseWeather(body.c_str(), shared, tz)) { ok = haveWeather = true; weatherAt = millis(); }
  }
  Serial.printf("weather %d %s\n", code, ok ? "ok" : "failed");
  if (ok && (!cfg.tzKnown || cfg.tz != tz)) {
    cfg.tz = tz;
    cfg.tzKnown = true;
    Config::saveTz(tz);
    configTime(tz, 0, "pool.ntp.org", "time.google.com");
  }
  return ok;
}

inline void task(void *) {
  uint32_t nextFeed = 0, nextWeather = 0;
  for (;;) {
    bool up = WiFi.status() == WL_CONNECTED;
    if (up) everUp = true;
    uint32_t now = millis();
    if (refresh) { refresh = false; nextFeed = now; }
    if (up && cfg.feed.length() && (int32_t)(now - nextFeed) >= 0) {
      feed();
      nextFeed = millis() + FEED_MS;
    }
    if (up && !isnan(cfg.lat) && (int32_t)(now - nextWeather) >= 0) nextWeather = millis() + (weather() ? WEATHER_MS : RETRY_MS);
    delay(200);
  }
}

inline void begin(const Config &c) {
  cfg = c;
  shared.feedSet = c.feed.length() > 0;
  WiFi.mode(WIFI_STA);
  WiFi.setHostname("desk-status");
  WiFi.setAutoReconnect(true);
  WiFi.begin(c.ssid.c_str(), c.pass.c_str());
  configTime(c.tz, 0, "pool.ntp.org", "time.google.com");
  xTaskCreatePinnedToCore(task, "net", 12288, nullptr, 1, nullptr, 0);
}

inline Model snapshot() {
  Model m;
  uint32_t now = millis();
  {
    std::lock_guard<std::mutex> g(lock);
    m = shared;
    m.feedAge = haveFeed ? (now - feedAt) / 1000 : NEVER;
    m.stockAge = haveFeed && stockAgeThen != NEVER ? stockAgeThen + (now - feedAt) / 1000 : NEVER;
    m.weatherAge = haveWeather ? (now - weatherAt) / 1000 : NEVER;
  }
  m.wifi = WiFi.status() == WL_CONNECTED;
  m.wifiFailed = !everUp && now > 45000;
  struct tm t;
  if (cfg.tzKnown && getLocalTime(&t, 0)) { m.hour = t.tm_hour; m.minute = t.tm_min; }
  return m;
}
}  // namespace net
