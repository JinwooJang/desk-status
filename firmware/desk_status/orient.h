// 보드가 어떻게 놓였는지 가속도로 판단한다. 센서가 보드에 어느 방향으로 붙어 있는지 몰라도 되도록
// 기준 두 개(가로로 세웠을 때, 화면을 위로 눕혔을 때)를 실물에서 재서 쓴다. 둘 다 케이스에 넣은 채로 할 수 있다.
#pragma once
#include <math.h>
#include <stdint.h>

enum Pose : int8_t { POSE_UNKNOWN = -1, POSE_STAND, POSE_LIE, POSE_FLIP, POSE_PORTRAIT_A, POSE_PORTRAIT_B, POSE_COUNT };

class Orient {
 public:
  bool valid = false;
  float ux = 0, uy = 0;  // 세웠을 때 위쪽(보드 평면)
  float nz = 1;          // 화면 앞쪽이 센서의 +z인지 -z인지
  bool lieFlipped = false;  // 눕힌 자세에서 글자가 바로 보이는 쪽

  static bool standing(float x, float y) { return hypotf(x, y) > 0.8f; }
  static bool lying(float z) { return fabsf(z) > 0.85f; }

  bool calibrate(float sx, float sy, float lx, float ly, float lz) {
    if (!standing(sx, sy) || !lying(lz)) return false;
    float s = hypotf(sx, sy);
    ux = sx / s;
    uy = sy / s;
    nz = lz > 0 ? 1 : -1;
    lieFlipped = lx * ux + ly * uy < -0.12f;  // 케이스는 눕혀도 15도쯤 기울어 어느 쪽이 위인지 남는다
    valid = true;
    cur_ = cand_ = POSE_UNKNOWN;
    return true;
  }

  // 지금 자세. 흔드는 동안, 엎어 놓았을 때, 애매하게 기울었을 때는 바꾸지 않는다
  Pose update(float x, float y, float z, uint32_t now) {
    if (!valid) return POSE_UNKNOWN;
    float total = sqrtf(x * x + y * y + z * z);
    Pose best = POSE_UNKNOWN;
    if (total > 0.75f && total < 1.25f) {
      // 위쪽 u, 앞쪽 n, 오른쪽 r = u × n 성분
      float u = (x * ux + y * uy) / total, n = z * nz / total, r = (x * uy - y * ux) * nz / total;
      float side = lieFlipped ? -0.13f : 0.13f;
      const float ref[POSE_COUNT][3] = {{0, 0.98f, 0.2f}, {0, side, 0.99f}, {0, -0.96f, 0.28f}, {-0.98f, 0, 0.2f}, {0.98f, 0, 0.2f}};
      float top = 0.84f;  // 기준에서 약 33도 안
      for (int i = 0; i < POSE_COUNT; i++) {
        float d = r * ref[i][0] + u * ref[i][1] + n * ref[i][2] + (i == cur_ ? 0.06f : 0);  // 경계에서 왔다 갔다 하지 않게
        if (d > top) { top = d; best = (Pose)i; }
      }
    }
    if (best != cand_) { cand_ = best; since_ = now; }
    if (cand_ != POSE_UNKNOWN && cand_ != cur_ && now - since_ >= 350) cur_ = cand_;
    return cur_;
  }

  // 화면의 오른쪽(gx)과 아래쪽(gy)으로 당기는 중력. rotation은 1이나 3. 방향을 모르면 아래로 1
  void gravity(float x, float y, int rotation, float &gx, float &gy) const {
    gx = 0;
    gy = 1;
    if (!valid) return;
    float s = rotation == 3 ? -1 : 1;
    gx = (y * ux - x * uy) * nz * s;
    gy = (x * ux + y * uy) * s;
  }

  // 그 자세에서 글자가 바로 보이는 화면 회전값. 1과 3이 가로, 0과 2가 세로
  int rotation(Pose p) const {
    switch (p) {
      case POSE_LIE: return lieFlipped ? 3 : 1;
      case POSE_FLIP: return 3;
      case POSE_PORTRAIT_A: return 0;
      case POSE_PORTRAIT_B: return 2;
      default: return 1;
    }
  }

 private:
  Pose cur_ = POSE_UNKNOWN, cand_ = POSE_UNKNOWN;
  uint32_t since_ = 0;
};

// 가만히 있었는지 본다. 버튼 없이 방향을 맞추기 위한 것
class Still {
  float x_ = 0, y_ = 0, z_ = 0;
  uint32_t since_ = 0;

 public:
  static constexpr uint32_t NEED = 2500;
  void reset(uint32_t now) { since_ = now; }
  // 가만히 있은 시간(ms). ok가 아니면 처음부터 다시 센다
  uint32_t update(float x, float y, float z, bool ok, uint32_t now) {
    if (!ok || fabsf(x - x_) + fabsf(y - y_) + fabsf(z - z_) > 0.12f) { x_ = x; y_ = y; z_ = z; since_ = now; }
    return now - since_;
  }
};
