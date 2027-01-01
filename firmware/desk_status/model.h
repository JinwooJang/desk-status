// 화면에 보여 줄 데이터. 네트워크 쪽이 채우고 화면 쪽이 읽는다. 아두이노 없이도 컴파일된다(tests/).
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

constexpr int MAX_STOCKS = 12;
constexpr int MAX_TASKS = 6;
constexpr uint32_t NEVER = 0xFFFFFFFF;

struct Stock {
  char name[40];
  float price, pct;
  bool usd;
};

enum TaskState : uint8_t { TASK_RUN, TASK_WAIT, TASK_DONE, TASK_FAIL };
struct Task {
  char title[72];
  int pct;  // -1: 모름
  TaskState state;
};

struct Model {
  // 중계 서버
  bool feedSet = false;
  Stock stocks[MAX_STOCKS];
  int nStocks = 0;
  Task tasks[MAX_TASKS];
  int nTasks = 0;
  uint32_t feedAge = NEVER;   // 중계 서버 응답을 받은 지 몇 초
  uint32_t stockAge = NEVER;  // 시세가 만들어진 지 몇 초
  // 날씨
  bool hasWeather = false;
  float temp = 0, feels = 0, tmax = 0, tmin = 0;
  int humidity = 0, code = 0, rainPct = 0;
  bool day = true;
  uint32_t weatherAge = NEVER;
  // 보드 센서
  float hpa = NAN, hpaDelta3h = NAN;
  // 상태
  bool wifi = false;
  bool wifiFailed = false;  // 켠 뒤로 한 번도 연결하지 못함
  int feedError = 0;        // HTTP 상태 코드, 음수는 연결이나 형식 문제
  int hour = -1, minute = 0;  // -1: 시각을 아직 모름
};

// 끝이 잘려도 UTF-8 글자 중간에서 끊기지 않게 복사한다.
inline void copyText(char *dst, size_t cap, const char *src) {
  if (!src) src = "";
  size_t n = strlen(src);
  if (n >= cap) {
    n = cap - 1;
    while (n > 0 && ((uint8_t)src[n] & 0xC0) == 0x80) n--;
  }
  memcpy(dst, src, n);
  dst[n] = 0;
}
