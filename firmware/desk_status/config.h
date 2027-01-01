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
    float v[4] = {o.ux, o.uy, o.nz, o.lieFlipped ? 1.0f : 0.0f};
    p.putBytes("orient", v, sizeof v);
    p.end();
  }
  // 모래시계의 시간과 고도계의 최고 기록
  static void saveToys(int pick, float speed, float rise) {
    Preferences p;
    p.begin("desk", false);
    p.putInt("sand", pick);
    p.putFloat("lift_v", speed);
    p.putFloat("lift_h", rise);
    p.end();
  }
  static void loadToys(int &pick, float &speed, float &rise) {
    Preferences p;
    if (!p.begin("desk", true)) return;
    pick = p.getInt("sand", pick);
    speed = p.getFloat("lift_v", 0);
    rise = p.getFloat("lift_h", 0);
    p.end();
  }
  static bool loadOrient(Orient &o) {
    Preferences p;
    float v[4];
    if (!p.begin("desk", true)) return false;
    bool ok = p.getBytes("orient", v, sizeof v) == sizeof v;
    p.end();
    if (!ok) return false;
    o.ux = v[0];
    o.uy = v[1];
    o.nz = v[2];
    o.lieFlipped = v[3] > 0.5f;
    return o.valid = true;
  }
};
