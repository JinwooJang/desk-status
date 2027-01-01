// 어느 쪽이 위인지 가속도로 판단한다. 센서가 보드에 어느 방향으로 붙어 있는지 몰라도 되도록
// 기준 두 개(가로로 바로 세웠을 때, 세로로 바로 세웠을 때)를 사용자에게서 받아 쓴다.
#pragma once
#include <math.h>
#include <stdint.h>

class Orient {
 public:
  // 화면 회전값(0~3)마다 그때의 중력 방향(보드 평면의 x, y)
  float gx[4] = {0}, gy[4] = {0};
  bool valid = false;

  static bool upright(float ax, float ay) { return hypotf(ax, ay) > 0.6f; }

  // 가로(회전 1)와 세로(회전 0)에서 잰 값. 두 방향이 서로 직각에 가깝지 않으면 거절한다.
  bool calibrate(float lx, float ly, float px, float py) {
    float l = hypotf(lx, ly), p = hypotf(px, py);
    if (l < 0.6f || p < 0.6f) return false;
    lx /= l; ly /= l; px /= p; py /= p;
    if (fabsf(lx * px + ly * py) > 0.5f) return false;
    gx[1] = lx; gy[1] = ly; gx[3] = -lx; gy[3] = -ly;
    gx[0] = px; gy[0] = py; gx[2] = -px; gy[2] = -py;
    valid = true;
    cur_ = cand_ = -1;
    return true;
  }

  // 지금의 회전값. 눕혀 두거나 흔드는 동안, 비스듬할 때는 바꾸지 않는다. 아직 모르면 -1.
  int update(float ax, float ay, float az, uint32_t now) {
    if (!valid) return -1;
    float flat = hypotf(ax, ay), total = sqrtf(ax * ax + ay * ay + az * az);
    int best = -1;
    if (flat > 0.5f && total > 0.75f && total < 1.25f)
      for (int r = 0; r < 4; r++)
        if ((ax * gx[r] + ay * gy[r]) / flat > 0.85f) best = r;  // 기준에서 약 32도 안
    if (best != cand_) { cand_ = best; since_ = now; }
    if (cand_ >= 0 && cand_ != cur_ && now - since_ >= 350) cur_ = cand_;
    return cur_;
  }

 private:
  int cur_ = -1, cand_ = -1;
  uint32_t since_ = 0;
};
