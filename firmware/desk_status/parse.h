// 받은 JSON을 Model에 넣는다. 형식이 틀리면 false이고 Model은 그대로 둔다.
#pragma once
#include <ArduinoJson.h>
#include "model.h"

inline bool parseFeed(const char *body, Model &m) {
  JsonDocument d;
  if (deserializeJson(d, body) || d["v"] != 1) return false;
  m.nStocks = 0;
  for (JsonObject s : d["stocks"].as<JsonArray>()) {
    if (m.nStocks == MAX_STOCKS) break;
    if (!s["price"].is<float>()) continue;
    Stock &o = m.stocks[m.nStocks++];
    copyText(o.name, sizeof o.name, s["name"] | "?");
    o.price = s["price"];
    o.pct = s["change_pct"] | 0.0f;
    o.usd = !strcmp(s["currency"] | "KRW", "USD");
  }
  m.nTasks = 0;
  for (JsonObject t : d["tasks"].as<JsonArray>()) {
    if (m.nTasks == MAX_TASKS) break;
    Task &o = m.tasks[m.nTasks++];
    copyText(o.title, sizeof o.title, t["title"] | "?");
    int p = t["pct"] | -1;
    o.pct = p < 0 ? -1 : p > 100 ? 100 : p;
    const char *s = t["state"] | "run";
    o.state = !strcmp(s, "wait") ? TASK_WAIT : !strcmp(s, "done") ? TASK_DONE : !strcmp(s, "fail") ? TASK_FAIL : TASK_RUN;
  }
  m.stockAge = d["stocks_age"].is<uint32_t>() ? d["stocks_age"].as<uint32_t>() : NEVER;
  m.feedAge = 0;
  return true;
}

// Open-Meteo 응답. utcOffset에는 그 지역의 시차(초)가 들어간다.
inline bool parseWeather(const char *body, Model &m, long &utcOffset) {
  JsonDocument d;
  if (deserializeJson(d, body)) return false;
  JsonObject c = d["current"], day = d["daily"];
  if (!c["temperature_2m"].is<float>()) return false;
  m.temp = c["temperature_2m"];
  m.feels = c["apparent_temperature"] | m.temp;
  m.humidity = c["relative_humidity_2m"] | 0;
  m.code = c["weather_code"] | 0;
  m.day = (c["is_day"] | 1) == 1;
  m.tmax = day["temperature_2m_max"][0] | m.temp;
  m.tmin = day["temperature_2m_min"][0] | m.temp;
  m.rainPct = day["precipitation_probability_max"][0] | 0;
  utcOffset = d["utc_offset_seconds"] | 0;
  m.hasWeather = true;
  m.weatherAge = 0;
  return true;
}

// 설정 화면이 보낸 JSON을 설정 c에 넣는다. 없는 항목은 그대로 둔다. 잘못됐으면 까닭을 돌려주고 c는 버려야 한다.
template <class C> const char *applySettings(const char *json, C &c) {
  JsonDocument d;
  if (deserializeJson(d, json)) return "json";
  if (const char *s = d["ssid"]) {
    if (!*s || strlen(s) > 32) return "ssid";
    if (strcmp(s, c.ssid.c_str())) c.pass = "";  // 다른 Wi-Fi로 바꾸면 옛 비밀번호는 쓰지 않는다
    c.ssid = s;
  }
  if (const char *s = d["pass"]) {
    if (strlen(s) > 63 || (*s && strlen(s) < 8)) return "pass";
    c.pass = s;
  }
  if (!c.ssid.length()) return "ssid";
  if (!d["lat"].isNull()) {
    if (!d["lat"].is<float>() || !d["lon"].is<float>()) return "place";
    float la = d["lat"], lo = d["lon"];
    if (!(fabsf(la) <= 90 && fabsf(lo) <= 180)) return "place";
    c.lat = la;
    c.lon = lo;
  }
  if (const char *s = d["feed"]) {
    if (strlen(s) > 200 || (*s && strncmp(s, "http://", 7) && strncmp(s, "https://", 8))) return "feed";
    c.feed = s;
  }
  if (const char *s = d["token"]) {
    if (strlen(s) > 128) return "token";
    c.token = s;
  }
  return nullptr;
}
