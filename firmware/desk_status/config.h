// 보드의 NVS에 저장하는 설정. 펌웨어 파일에는 Wi-Fi 비밀번호나 토큰이 들어가지 않는다.
#pragma once
#include <Preferences.h>
#include "orient.h"

struct Config {
  String ssid, pass, feed, token;
  float lat = NAN, lon = NAN;
  bool tzKnown = false;
  long tz = 0;

  void load() {
    Preferences p;
    if (!p.begin("desk", true)) return;  // 처음 켠 보드
    ssid = p.getString("ssid", "");
    pass = p.getString("pass", "");
    feed = p.getString("feed", "");
    token = p.getString("token", "");
    lat = p.getFloat("lat", NAN);
    lon = p.getFloat("lon", NAN);
    tzKnown = p.isKey("tz");
    tz = p.getLong("tz", 0);
    p.end();
  }
  void save() const {
    Preferences p;
    p.begin("desk", false);
    p.putString("ssid", ssid);
    p.putString("pass", pass);
    p.putString("feed", feed);
    p.putString("token", token);
    p.putFloat("lat", lat);
    p.putFloat("lon", lon);
    p.remove("tz");  // 지역이 바뀌었을 수 있다
    p.end();
  }
  static void saveTz(long tz) {
    Preferences p;
    p.begin("desk", false);
    p.putLong("tz", tz);
    p.end();
  }
  static void saveOrient(const Orient &o) {
    Preferences p;
    p.begin("desk", false);
    float v[4] = {o.gx[1], o.gy[1], o.gx[0], o.gy[0]};
    p.putBytes("orient", v, sizeof v);
    p.end();
  }
  static bool loadOrient(Orient &o) {
    Preferences p;
    float v[4];
    if (!p.begin("desk", true)) return false;
    bool ok = p.getBytes("orient", v, sizeof v) == sizeof v;
    p.end();
    return ok && o.calibrate(v[0], v[1], v[2], v[3]);
  }
};
