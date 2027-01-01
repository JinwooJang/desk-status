// 설정 화면과 설정 명령. 들어오는 길은 셋이고 명령은 같다.
//   USB 네트워크 http://192.168.7.1 (폰의 "네트워크에 로그인" 알림) · 보드가 여는 Wi-Fi http://192.168.4.1 · 설치 페이지에서 USB로(usblink.h)
// 집 Wi-Fi 쪽에서는 열리지 않는다. 비밀번호와 토큰은 넣기만 되고 다시 읽을 수는 없다.
#pragma once
#include <ArduinoJson.h>
#include <WiFi.h>
#include <esp_http_server.h>
#include <esp_random.h>
#include <lwip/sockets.h>
#include <mutex>
#include <vector>
#include "anim.h"
#include "config.h"
#include "net.h"
#include "parse.h"
#include "usblink.h"
#include "version.h"
#include "web_data.h"

namespace portal {
struct Found { String name; int rssi; bool locked; };
static std::mutex lock;
static Config cfg;
static bool saved = false, loader = false, scanning = false, apOn = false, failed = false;
static std::vector<Found> found;

// 애니메이션 시험. 메인 루프(desk_status.ino의 animate)가 돌리고 잰 값을 여기에 남긴다
static struct {
  volatile bool on = false, next = false;
  volatile int scene = 0;
  anim::Stat stat[anim::SCENES];
} demo;

// 연결을 시도하는 중에는 칩이 찾기를 거절하므로 잠깐 멈췄다가 끝나면 다시 연결한다
static void startScan() {
  if (scanning) return;
  if (apOn) WiFi.mode(WIFI_AP_STA);
  else if (WiFi.status() != WL_CONNECTED) {
    WiFi.mode(WIFI_STA);
    net::pause(true);
  }
  scanning = true;
  failed = WiFi.scanNetworks(true) == WIFI_SCAN_FAILED;
}
static void endScan() {
  int n = failed ? WIFI_SCAN_FAILED : WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING) return;
  scanning = false;
  failed = n < 0;
  if (n >= 0) found.clear();
  for (int i = 0; i < n && found.size() < 20; i++) {  // 센 것부터 온다
    String s = WiFi.SSID(i);
    bool dup = !s.length();
    for (auto &f : found) dup |= f.name == s;
    if (!dup) found.push_back({s, WiFi.RSSI(i), WiFi.encryptionType(i) != WIFI_AUTH_OPEN});
  }
  WiFi.scanDelete();
  if (!apOn) net::pause(false);
}

// 연결 상태: off 설정 없음, ok 연결됨, pass 비밀번호가 틀린 듯, none 그 이름이 없음, try 시도 중
static const char *wifiState() {
  if (!cfg.ssid.length()) return "off";
  if (WiFi.status() == WL_CONNECTED) return "ok";
  switch (net::reason) {
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT: case WIFI_REASON_HANDSHAKE_TIMEOUT: case WIFI_REASON_AUTH_FAIL: return "pass";
    case WIFI_REASON_NO_AP_FOUND: case 210: case 211: case 212: return "none";
  }
  return "try";
}

static String api(const char *line) {
  std::lock_guard<std::mutex> g(lock);
  JsonDocument d;
  d["ok"] = true;
  if (!strcmp(line, "info")) {
    d["fw"] = FW_VERSION;
    d["ssid"] = cfg.ssid;
    d["pass"] = cfg.pass.length() > 0;
    if (!isnan(cfg.lat)) { d["lat"] = cfg.lat; d["lon"] = cfg.lon; }
    d["feed"] = cfg.feed;
    d["token"] = cfg.token.length() > 0;
    d["wifi"] = wifiState();
    if (WiFi.status() == WL_CONNECTED) d["ip"] = WiFi.localIP().toString();
  } else if (!strcmp(line, "scan")) startScan();
  else if (!strcmp(line, "nets")) {
    d["busy"] = scanning;
    d["failed"] = failed;
    JsonArray a = d["nets"].to<JsonArray>();
    for (auto &f : found) { JsonArray r = a.add<JsonArray>(); r.add(f.name); r.add(f.rssi); r.add(f.locked); }
  } else if (!strncmp(line, "save ", 5)) {
    Config c = cfg;
    if (const char *e = applySettings(line + 5, c)) { d["ok"] = false; d["err"] = e; }
    else {
      c.tzKnown = false;  // 지역이 바뀌었을 수 있다
      c.save();
      cfg = c;
      net::reason = 0;
      saved = true;
      if (!apOn) net::apply(c);  // 보드의 Wi-Fi가 열려 있으면 그것을 닫은 뒤에(setupWifi)
    }
  } else if (!strncmp(line, "demo", 4)) {  // demo on · off · next, 그냥 demo는 지금 상태
    if (!strcmp(line, "demo on")) { for (auto &s : demo.stat) s = {}; demo.scene = 0; demo.on = true; }
    else if (!strcmp(line, "demo off")) demo.on = false;
    else if (!strcmp(line, "demo next")) demo.next = true;
    d["on"] = demo.on;
    d["scene"] = demo.scene;
    JsonArray a = d["scenes"].to<JsonArray>();
    for (int i = 0; i < anim::SCENES; i++) {
      JsonArray r = a.add<JsonArray>();
      r.add(anim::NAMES[i]); r.add(roundf(demo.stat[i].fps * 10) / 10); r.add(roundf(demo.stat[i].worst * 10) / 10);
    }
  } else if (!strcmp(line, "loader")) loader = true;
  else { d["ok"] = false; d["err"] = "what"; }
  String s;
  serializeJson(d, s);
  return s;
}

// usblink의 일꾼 태스크가 계속 부른다
static void tick() {
  if (loader) usblink::toLoader();
  std::lock_guard<std::mutex> g(lock);
  if (scanning) endScan();
}

// 새로 저장된 설정이 있으면 가져온다. 보드의 Wi-Fi를 연 동안이 아니면 연결은 이미 시작됐다
static bool take(Config &c) {
  std::lock_guard<std::mutex> g(lock);
  if (!saved) return false;
  saved = false;
  c = cfg;
  return true;
}

/* ---- 웹 서버 ---- */
// 어느 쪽 네트워크로 들어왔는지. 보낸 쪽도 같은 네트워크여야 한다(집 Wi-Fi에서 우리 주소로 보내는 것을 막는다)
static const char *side(httpd_req_t *r) {
  sockaddr_in6 a, b;
  socklen_t n = sizeof a, m = sizeof b;
  int fd = httpd_req_to_sockfd(r);
  if (getsockname(fd, (sockaddr *)&a, &n) || getpeername(fd, (sockaddr *)&b, &m)) return nullptr;
  auto v4 = [](sockaddr_in6 &s) { return s.sin6_family == AF_INET ? (const uint8_t *)&((sockaddr_in *)&s)->sin_addr : (const uint8_t *)&s.sin6_addr + 12; };
  const uint8_t *me = v4(a), *you = v4(b);
  if (!memcmp(me, usbnet::ME, 4) && !memcmp(you, me, 3)) return "192.168.7.1";
  if (!memcmp(me, usbnet::AP, 4) && !memcmp(you, me, 3)) return "192.168.4.1";
  return nullptr;
}
static bool hostIs(httpd_req_t *r, const char *ip) {
  char h[40] = "";
  httpd_req_get_hdr_value_str(r, "Host", h, sizeof h);
  if (char *c = strchr(h, ':')) *c = 0;
  return !strcmp(h, ip);
}
static esp_err_t refuse(httpd_req_t *r) { return httpd_resp_send_err(r, HTTPD_403_FORBIDDEN, ""); }

static esp_err_t onGet(httpd_req_t *r) {
  const char *ip = side(r);
  if (!ip) return refuse(r);
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  if (!hostIs(r, ip) || (strcmp(r->uri, "/") && strncmp(r->uri, "/?", 2))) {  // 폰의 인터넷 확인 요청이 여기로 온다. 돌려보내면 로그인 알림이 뜬다
    String to = String("http://") + ip + "/";
    httpd_resp_set_status(r, "302 Found");
    httpd_resp_set_hdr(r, "Location", to.c_str());
    return httpd_resp_send(r, "", 0);
  }
  httpd_resp_set_type(r, "text/html; charset=utf-8");
  httpd_resp_set_hdr(r, "Content-Encoding", "gzip");
  return httpd_resp_send(r, (const char *)WEB_PAGE, sizeof WEB_PAGE);
}
// X-Desk 머리말은 다른 사이트의 페이지가 붙일 수 없다(브라우저가 먼저 허락을 묻는데 답하지 않는다)
static esp_err_t onApi(httpd_req_t *r) {
  char x[4] = "", line[usblink::LINE];
  const char *ip = side(r);
  if (!ip || !hostIs(r, ip) || httpd_req_get_hdr_value_str(r, "X-Desk", x, sizeof x) != ESP_OK || r->content_len >= sizeof line) return refuse(r);
  size_t got = 0;
  while (got < r->content_len) {
    int n = httpd_req_recv(r, line + got, r->content_len - got);
    if (n <= 0) return ESP_FAIL;
    got += n;
  }
  line[got] = 0;
  String a = strcmp(line, "loader") ? api(line) : String("{\"ok\":false}");
  httpd_resp_set_type(r, "application/json");
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  return httpd_resp_send(r, a.c_str(), a.length());
}

static void begin(const Config &c) {
  cfg = c;
  usblink::begin(api, tick);
  httpd_config_t h = HTTPD_DEFAULT_CONFIG();
  h.uri_match_fn = httpd_uri_match_wildcard;
  h.lru_purge_enable = true;
  h.max_open_sockets = 5;
  h.stack_size = 8192;
  h.task_priority = 3;
  httpd_handle_t s = nullptr;
  if (httpd_start(&s, &h) != ESP_OK) return console.println("web server failed"), void();
  httpd_uri_t api = {}, get = {};
  api.uri = "/api"; api.method = HTTP_POST; api.handler = onApi;
  get.uri = "/*"; get.method = HTTP_GET; get.handler = onGet;
  httpd_register_uri_handler(s, &api);
  httpd_register_uri_handler(s, &get);
}

/* ---- 보드가 여는 Wi-Fi: USB로 연결하지 않을 때 쓰는 길 ---- */
static void openAp(char ssid[16], char pass[12]) {
  { std::lock_guard<std::mutex> g(lock); startScan(); }
  for (uint32_t t = millis(); scanning && millis() - t < 10000;) delay(50);
  snprintf(ssid, 16, "Desk-%04X", (unsigned)(ESP.getEfuseMac() >> 32 & 0xFFFF));
  snprintf(pass, 12, "%08u", (unsigned)(esp_random() % 100000000));  // 켤 때마다 새로 만든다
  std::lock_guard<std::mutex> g(lock);
  net::pause(true);
  apOn = true;
  WiFi.mode(WIFI_AP);
  WiFi.softAP(ssid, pass, 1, 0, 2);
  console.printf("setup wifi %s\n", ssid);
}
static void closeAp() {
  delay(800);  // 저장 결과가 폰에 닿을 시간
  std::lock_guard<std::mutex> g(lock);
  apOn = false;
  WiFi.softAPdisconnect(true);
}
}  // namespace portal
