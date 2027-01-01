// Wi-Fi 설정. 보드가 잠깐 Wi-Fi를 열고, 폰이 붙으면 설정 화면을 띄운다. 비밀번호는 매번 새로 만든다.
#pragma once
#include <DNSServer.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_random.h>
#include "config.h"

namespace portal {
struct City { const char *name; float lat, lon; };
inline const City CITIES[] = {{"서울", 37.57, 126.98}, {"수원", 37.26, 127.03}, {"부산", 35.18, 129.08}, {"대전", 36.35, 127.38}, {"제주", 33.50, 126.53},
  {"두바이", 25.20, 55.27}, {"아부다비", 24.45, 54.38}, {"리야드", 24.71, 46.68}, {"도쿄", 35.68, 139.69}, {"싱가포르", 1.35, 103.82},
  {"런던", 51.51, -0.13}, {"뉴욕", 40.71, -74.01}, {"샌프란시스코", 37.77, -122.42}};

inline String esc(const String &s) {
  String o;
  for (char c : s) {
    if (c == '&') o += "&amp;";
    else if (c == '<') o += "&lt;";
    else if (c == '>') o += "&gt;";
    else if (c == '"') o += "&quot;";
    else if (c == '\'') o += "&#39;";
    else o += c;
  }
  return o;
}

inline const char HEAD[] PROGMEM = R"(<!DOCTYPE html><html lang="ko"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>상태 표시기 설정</title><style>
:root{color-scheme:light dark;--bg:#f3f4f7;--card:#fff;--line:#d9dde5;--sub:#646b78}@media(prefers-color-scheme:dark){:root{--bg:#0b0e14;--card:#1a1f2a;--line:#323a4a;--sub:#98a2b3}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);font:16px/1.5 system-ui,sans-serif;word-break:keep-all}form,div.c{max-width:440px;margin:0 auto;padding:22px 18px 40px}
h1{font-size:20px;margin:0 0 6px}h2{font-size:16px;margin:26px 0 4px}p{margin:0 0 8px;color:var(--sub);font-size:14px}label{display:block;margin:12px 0 4px;font-size:14px}
input,select{font:inherit;width:100%;padding:12px;border:1px solid var(--line);border-radius:12px;background:var(--card);color:inherit}
button{font:inherit;font-weight:700;width:100%;margin-top:26px;padding:14px;border:0;border-radius:14px;background:#2d6bff;color:#fff}.e{color:#e5484d;font-weight:700}
</style>)";

inline String page(const Config &c, const String &options, const char *error) {
  String h = FPSTR(HEAD);
  h += F("<form method=post action=/save><h1>상태 표시기 설정</h1><p>여기 넣은 내용은 이 보드에만 저장돼요.</p>");
  if (*error) h += String("<p class=e>") + error + "</p>";
  h += F("<h2>Wi-Fi</h2><p>2.4GHz Wi-Fi만 쓸 수 있어요.</p><label for=s>찾은 Wi-Fi</label><select id=s name=ssid>");
  h += options;
  h += F("<option value=''>직접 입력</option></select><label for=s2>목록에 없으면 이름을 직접 입력</label><input id=s2 name=ssid2 maxlength=32 autocapitalize=none autocomplete=off>"
         "<label for=p>비밀번호</label><input id=p name=pass type=password maxlength=63 autocomplete=off");
  if (c.pass.length()) h += F(" placeholder='비워 두면 저장된 것을 그대로 써요'");
  h += F("><h2>날씨</h2><label for=c>지역</label><select id=c name=city>");
  bool found = false;
  String o;
  for (unsigned i = 0; i < sizeof CITIES / sizeof *CITIES; i++) {
    bool on = fabsf(c.lat - CITIES[i].lat) < 0.005f && fabsf(c.lon - CITIES[i].lon) < 0.005f;
    found |= on;
    o += "<option value=" + String(i) + (on ? " selected>" : ">") + CITIES[i].name + "</option>";
  }
  h += o;
  h += String("<option value=x") + (!found && !isnan(c.lat) ? " selected" : "") + ">직접 입력</option></select>";
  h += "<label for=l>직접 입력: 위도, 경도</label><input id=l name=latlon inputmode=text placeholder='예: 37.57, 126.98' value='" +
       (!found && !isnan(c.lat) ? String(c.lat, 2) + ", " + String(c.lon, 2) : String()) + "'>";
  h += F("<h2>주가와 작업 진행률</h2><p>중계 서버가 아직 없으면 비워 두세요. 날씨와 기압은 그대로 나와요.</p><label for=f>중계 서버 주소</label>"
         "<input id=f name=feed maxlength=200 inputmode=url autocapitalize=none autocomplete=off placeholder='http://192.168.0.10:8787/status.json' value='");
  h += esc(c.feed) + F("'><label for=t>토큰</label><input id=t name=token type=password maxlength=128 autocomplete=off");
  if (c.token.length()) h += F(" placeholder='비워 두면 저장된 것을 그대로 써요'");
  h += F("><button>저장하고 시작</button></form></html>");
  return h;
}

// 저장하면 재시작하므로 돌아오지 않는다. 이미 설정된 보드는 BOOT를 짧게 누르면 취소하고 재시작한다.
// show(ssid, pass)는 안내 화면을 그린다.
template <class Show>
[[noreturn]] void run(Config c, Show show) {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_STA);
  int n = WiFi.scanNetworks();
  String options;
  for (int i = 0; i < n; i++) {
    String s = WiFi.SSID(i);
    bool dup = !s.length();
    for (int k = 0; k < i && !dup; k++) dup = WiFi.SSID(k) == s;
    if (!dup) options += "<option value='" + esc(s) + "'" + (s == c.ssid ? " selected>" : ">") + esc(s) + "</option>";
  }
  WiFi.scanDelete();
  char ssid[16], pass[12];
  snprintf(ssid, sizeof ssid, "Desk-%04X", (unsigned)(ESP.getEfuseMac() >> 32 & 0xFFFF));
  snprintf(pass, sizeof pass, "%08u", (unsigned)(esp_random() % 100000000));
  WiFi.mode(WIFI_AP);
  WiFi.softAP(ssid, pass, 1, 0, 2);
  delay(100);
  static DNSServer dns;
  static WebServer web(80);
  dns.start(53, "*", WiFi.softAPIP());
  web.on("/", HTTP_GET, [&] { web.send(200, "text/html; charset=utf-8", page(c, options, "")); });
  web.on("/save", HTTP_POST, [&] {
    Config d = c;
    String s = web.arg("ssid2").length() ? web.arg("ssid2") : web.arg("ssid");
    const char *err = "";
    if (!s.length()) err = "Wi-Fi 이름을 골라 주세요.";
    if (web.arg("pass").length()) d.pass = web.arg("pass");
    else if (s != c.ssid) d.pass = "";  // 비밀번호 없는 Wi-Fi
    d.ssid = s;
    String city = web.arg("city");
    if (city == "x") {
      float la, lo;
      if (sscanf(web.arg("latlon").c_str(), "%f , %f", &la, &lo) == 2 && fabsf(la) <= 90 && fabsf(lo) <= 180) { d.lat = la; d.lon = lo; }
      else err = "위도와 경도를 '37.57, 126.98'처럼 적어 주세요.";
    } else {
      unsigned i = city.toInt();
      if (i < sizeof CITIES / sizeof *CITIES) { d.lat = CITIES[i].lat; d.lon = CITIES[i].lon; }
    }
    d.feed = web.arg("feed");
    d.feed.trim();
    if (d.feed.length() && !d.feed.startsWith("http://") && !d.feed.startsWith("https://")) err = "중계 서버 주소는 http:// 나 https:// 로 시작해야 해요.";
    if (web.arg("token").length()) d.token = web.arg("token");
    if (*err) return web.send(200, "text/html; charset=utf-8", page(d, options, err));
    d.save();
    web.send(200, "text/html; charset=utf-8", String(FPSTR(HEAD)) + "<div class=c><h1>저장했어요</h1><p>보드가 다시 켜지며 Wi-Fi에 연결해요. 이 창은 닫아도 돼요.</p></div></html>");
    delay(800);
    ESP.restart();
  });
  web.onNotFound([&] {  // 폰의 인터넷 확인 요청이 여기로 와서 설정 화면이 저절로 뜬다
    web.sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/");
    web.send(302, "text/plain", "");
  });
  web.begin();
  show(ssid, pass);
  Serial.printf("setup wifi %s\n", ssid);
  while (board::pressed()) delay(10);
  for (;;) {
    dns.processNextRequest();
    web.handleClient();
    if (c.ssid.length() && board::pressed()) {
      delay(40);
      if (board::pressed()) ESP.restart();
    }
    delay(2);
  }
}
}  // namespace portal
