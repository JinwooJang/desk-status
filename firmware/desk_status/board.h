// TENSTAR TS-ESP32-S3 (Adafruit Feather ESP32-S3 TFT와 같은 핀). 화면, 센서, 버튼, LED.
#pragma once
#include <Arduino.h>
#include <Wire.h>
#include "sensor_math.h"

namespace board {
constexpr int PIN_POWER = 21;  // 화면과 I2C 전원(보드에 따라 화면 RST). 켠 뒤로는 계속 HIGH여야 한다
constexpr int PIN_SCK = 36, PIN_MOSI = 35, PIN_CS = 7, PIN_DC = 39, PIN_RST = 40, PIN_BL = 45;
constexpr int PIN_SDA = 42, PIN_SCL = 41, PIN_BOOT = 0, PIN_LED = 33, PIN_LED_POWER = 34;

class Display : public lgfx::LGFX_Device {
  lgfx::Panel_ST7789 panel_;
  lgfx::Bus_SPI bus_;

 public:
  Display() {
    auto b = bus_.config();
    b.spi_host = SPI2_HOST;
    b.spi_mode = 0;
    b.freq_write = 40000000;
    b.spi_3wire = false;
    b.use_lock = true;
    b.dma_channel = SPI_DMA_CH_AUTO;
    b.pin_sclk = PIN_SCK;
    b.pin_mosi = PIN_MOSI;
    b.pin_miso = -1;
    b.pin_dc = PIN_DC;
    bus_.config(b);
    panel_.setBus(&bus_);
    auto p = panel_.config();
    p.pin_cs = PIN_CS;
    p.pin_rst = PIN_RST;
    p.pin_busy = -1;
    p.memory_width = 240;
    p.memory_height = 320;
    p.panel_width = 135;
    p.panel_height = 240;
    p.offset_x = 52;
    p.offset_y = 40;
    p.readable = false;
    p.invert = true;
    p.rgb_order = false;
    p.bus_shared = false;
    panel_.config(p);
    setPanel(&panel_);
  }
};

inline bool readRegs(uint8_t addr, uint8_t reg, uint8_t *buf, size_t n) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(addr, n) != n) return false;
  for (size_t i = 0; i < n; i++) buf[i] = Wire.read();
  return true;
}
inline bool writeReg(uint8_t addr, uint8_t reg, uint8_t v) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(v);
  return Wire.endTransmission() == 0;
}

// QMI8658C: 가속도 ±4g, 약 125Hz. 자이로(±512dps, 약 112Hz)는 쓸 때만 켠다
struct Imu {
  uint8_t addr = 0;
  bool begin() {
    for (uint8_t a : {0x6B, 0x6A}) {
      uint8_t id = 0;
      if (!readRegs(a, 0x00, &id, 1) || id != 0x05) continue;
      writeReg(a, 0x60, 0xB0);  // 소프트 리셋. 응답이 없을 수 있어 결과는 보지 않는다
      delay(150);
      if (!writeReg(a, 0x02, 0x40) || !writeReg(a, 0x03, 0x16) || !writeReg(a, 0x08, 0x01)) continue;
      delay(50);
      addr = a;
      return true;
    }
    return false;
  }
  bool read(float &x, float &y, float &z) const {
    uint8_t r[6];
    if (!addr || !readRegs(addr, 0x35, r, 6)) return false;
    x = (int16_t)(r[1] << 8 | r[0]) / 8192.0f;
    y = (int16_t)(r[3] << 8 | r[2]) / 8192.0f;
    z = (int16_t)(r[5] << 8 | r[4]) / 8192.0f;
    return true;
  }
  void gyro(bool on) const {
    if (!addr) return;
    writeReg(addr, 0x04, 0x56);
    writeReg(addr, 0x08, on ? 0x03 : 0x01);
  }
  // 센서의 z축을 중심으로 도는 빠르기(rad/s). z축이 나를 볼 때 시계 반대 방향이 +
  bool spin(float &w) const {
    uint8_t r[2];
    if (!addr || !readRegs(addr, 0x3F, r, 2)) return false;
    w = (int16_t)(r[1] << 8 | r[0]) / 64.0f * 0.0174533f;
    return true;
  }
};

// BMP280: 기압만 보여 준다. 온도는 칩 열 때문에 방 온도보다 높게 나온다
struct Barometer {
  uint8_t addr = 0;
  Bmp280Cal cal;
  bool begin() {
    for (uint8_t a : {0x77, 0x76}) {
      uint8_t id = 0, r[24];
      if (!readRegs(a, 0xD0, &id, 1) || (id != 0x58 && id != 0x60)) continue;
      if (!readRegs(a, 0x88, r, 24)) continue;
      cal.load(r);
      // 온도 x2, 기압 x16, 상시 측정, 0.5초 간격, 필터 16
      if (!writeReg(a, 0xF5, 0x90) || !writeReg(a, 0xF4, 0x57)) continue;
      delay(100);
      addr = a;
      return true;
    }
    return false;
  }
  // 고도계는 초당 20번 넘게 재고 필터를 줄인다. 설정은 쉬는 상태에서만 확실히 바뀐다
  void fast(bool on) const {
    if (!addr) return;
    writeReg(addr, 0xF4, 0x54);
    writeReg(addr, 0xF5, on ? 0x08 : 0x90);
    writeReg(addr, 0xF4, 0x57);
  }
  bool read(float &hpa, float &celsius) const {
    uint8_t r[6];
    if (!addr || !readRegs(addr, 0xF7, r, 6)) return false;
    int32_t p = (int32_t)r[0] << 12 | r[1] << 4 | r[2] >> 4, t = (int32_t)r[3] << 12 | r[4] << 4 | r[5] >> 4;
    float pa = cal.compensate(t, p, celsius);
    hpa = pa / 100;
    return hpa > 300 && hpa < 1100;
  }
};

inline void begin() {
  pinMode(PIN_BOOT, INPUT_PULLUP);
  pinMode(PIN_POWER, OUTPUT);
  digitalWrite(PIN_POWER, HIGH);
  pinMode(PIN_LED_POWER, OUTPUT);
  digitalWrite(PIN_LED_POWER, HIGH);
  rgbLedWrite(PIN_LED, 0, 0, 0);
  delay(50);
  Wire.begin(PIN_SDA, PIN_SCL, 400000);
  ledcAttach(PIN_BL, 5000, 8);
  ledcWrite(PIN_BL, 0);
}
inline void backlight(uint8_t v) { ledcWrite(PIN_BL, v); }
inline bool pressed() { return digitalRead(PIN_BOOT) == LOW; }
}  // namespace board
