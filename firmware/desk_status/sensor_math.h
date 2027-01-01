// BMP280 보정식 (Bosch 데이터시트 BST-BMP280-DS001, 3.11.3과 8.1의 부동소수점 식)
#pragma once
#include <stdint.h>

struct Bmp280Cal {
  uint16_t t1, p1;
  int16_t t2, t3, p2, p3, p4, p5, p6, p7, p8, p9;
  void load(const uint8_t *r) {
    auto u = [&](int i) { return (uint16_t)(r[i] | r[i + 1] << 8); };
    t1 = u(0); t2 = u(2); t3 = u(4); p1 = u(6); p2 = u(8); p3 = u(10); p4 = u(12);
    p5 = u(14); p6 = u(16); p7 = u(18); p8 = u(20); p9 = u(22);
  }
  // 반환값은 Pa
  float compensate(int32_t adcT, int32_t adcP, float &celsius) const {
    double a = (adcT / 16384.0 - t1 / 1024.0) * t2, b = adcT / 131072.0 - t1 / 8192.0;
    double fine = a + b * b * t3;
    celsius = fine / 5120.0;
    double v1 = fine / 2 - 64000, v2 = v1 * v1 * p6 / 32768;
    v2 = (v2 + v1 * p5 * 2) / 4 + p4 * 65536.0;
    v1 = (p3 * v1 * v1 / 524288 + p2 * v1) / 524288;
    v1 = (1 + v1 / 32768) * p1;
    if (v1 == 0) return 0;
    double p = (1048576.0 - adcP - v2 / 4096) * 6250 / v1;
    v1 = p9 * p * p / 2147483648.0;
    v2 = p * p8 / 32768;
    return p + (v1 + v2 + p7) / 16;
  }
};

// 10분마다 하나씩 모아 3시간 전과 비교한다
class PressureTrend {
  static constexpr int N = 19;
  float h_[N];
  int n_ = 0;
  uint32_t last_ = 0;

 public:
  void add(float hpa, uint32_t now) {
    if (n_ && now - last_ < 600000) return;
    last_ = now;
    if (n_ == N) { for (int i = 1; i < N; i++) h_[i - 1] = h_[i]; n_--; }
    h_[n_++] = hpa;
  }
  bool ready() const { return n_ == N; }
  float delta(float now) const { return now - h_[0]; }
};
