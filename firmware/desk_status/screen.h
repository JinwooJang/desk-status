// 화면에 내보내기: 그릴 버퍼, 방향, 초당 60장에 맞춘 전송.
// 스케치(.ino)에 두면 아두이노가 템플릿 함수의 선언을 잘못 만들어 넣어서 헤더에 둔다.
#pragma once
#include <esp_timer.h>
#include "board.h"
#include "sky.h"

static board::Display lcd;
static LGFX_Sprite canvas;
alignas(4) static uint16_t frame[240 * 135];  // 가로와 세로가 같은 버퍼를 나눠 쓴다
static uint16_t *sheet[2];  // 전환할 때 쓰는 앞 화면과 다음 화면(PSRAM). 없으면 전환 없이 바로 바뀐다

static void setRotation(int r) {
  bool landscape = r & 1;
  lcd.waitDMA();  // 아직 보내는 중인 그림 위에 그리지 않게
  canvas.setBuffer(frame, landscape ? 240 : 135, landscape ? 135 : 240, 16);
  lcd.setRotation(r);
}
static void show() { lcd.startWrite(); canvas.pushSprite(&lcd, 0, 0); lcd.endWrite(); }

// 초당 60장에 맞춰 기다렸다가 지금 시각(마이크로초)을 돌려준다
constexpr int64_t STEP = 16667;
static int64_t tick = 0;  // 마지막으로 장을 내보낸 시각
static uint32_t pace() {
  tick += STEP;
  int64_t left = tick - esp_timer_get_time();
  if (left < -STEP || left > STEP) tick = esp_timer_get_time();  // 많이 늦었으면 따라잡으려 하지 않는다
  static int busy = 0;
  if (left < 1000 && ++busy >= 16) { busy = 0; delay(1); }  // 쉴 틈이 없어도 다른 태스크가 밀리지 않게
  while ((left = tick - esp_timer_get_time()) > 0) if (left > 2000) { busy = 0; delay(1); } else delayMicroseconds(left);
  return micros();
}
// 한 장을 세 띠로 나눠, 앞 띠를 보내는 동안 다음 띠를 그린다. 한 장을 보내는 데만 13ms라 이렇게 겹쳐야 버퍼 하나로 60장이 나온다.
// draw(띠, 하늘의 시각). 시각은 한 장 안에서 같아야 띠 사이가 어긋나지 않는다. 끝나면 frame에는 지금 보이는 그림이 그대로 남는다
template <class F> static uint32_t beam(F draw) {
  uint32_t at = 0;
  float t = ((tick + STEP) % (int64_t)(sky::LOOP * 1000000)) / 1e6f;
  int w = canvas.width(), h = canvas.height(), rows = h / 3;
  for (int i = 0; i < 3; i++) {
    paint::Band b{frame + i * rows * w, w, h, i * rows, (i + 1) * rows};
    draw(b, t);
    lcd.waitDMA();
    if (!i) at = pace();
    lcd.pushImageDMA(0, b.y0, w, rows, (lgfx::swap565_t *)b.px);
  }
  return at;
}
