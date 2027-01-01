# 책상용 상태 표시기

TENSTAR TS-ESP32-S3 보드(ESP32-S3FH4R2, 1.14" ST7789, BMP280, QMI8658C)를 돌려 세우면 화면이 바뀌는 상태 표시기입니다.

| 놓는 자세 | 화면 |
|---|---|
| 세움 (가로) | 주가 |
| 화면을 위로 눕힘 | 날씨와 이 자리의 기압 |
| 세워서 위아래 뒤집음 | 작업 진행률 |

주가와 작업 진행률은 중계 서버를 넣었을 때만 나오고, 넣지 않으면 어느 자세든 날씨가 나옵니다. 케이스 없이 세로로 들면 날씨가 세로 화면으로 나옵니다. 여러 쪽이면 7초마다 저절로 넘어갑니다.

날씨 화면은 초당 60장으로 움직입니다(해, 구름, 비, 눈, 번개, 안개, 밤하늘). 같은 화면의 다음 쪽은 옆으로 밀려 나오고, 다른 화면이나 다른 날씨로는 겹쳐지며 바뀌고, 보드를 뒤집으면 잠깐 어두워졌다가 바른 방향으로 켜집니다.

## 펌웨어 넣기

안드로이드 폰이나 컴퓨터의 Chrome에서 **[jinwoojang.github.io/desk-status](https://jinwoojang.github.io/desk-status/)** 를 엽니다.

1. 보드를 데이터가 되는 USB-C 선으로 연결하고 **보드 연결**을 누릅니다.
2. 목록에서 보드를 고릅니다.

| 목록에 나오는 이름 | 보드 상태 | 다음 |
|---|---|---|
| Desk Status | 우리 펌웨어 0.2.0부터 | **설정하기** 또는 **업데이트** |
| USB JTAG/serial | 다운로드 모드, 또는 우리 펌웨어 0.1.0 | **펌웨어 넣기** |
| Feather ESP32-S3 TFT | 공장 펌웨어가 도는 새 보드 | 페이지가 다운로드 모드로 바꾸면 USB JTAG/serial로 한 번 더 고르기 |

업데이트할 때도 보드가 잠깐 USB JTAG/serial로 바뀝니다. 전에 허용한 적이 있으면 저절로 이어지고, 아니면 한 번 더 고릅니다.

자동으로 바뀌지 않으면 페이지가 버튼 순서(BOOT를 누른 채 RST를 한 번 눌렀다 떼고 BOOT도 떼기)를 안내합니다. 이 방법은 어떤 펌웨어가 들어 있어도 됩니다.

컴퓨터에서 명령으로 넣으려면 같은 페이지의 "파일로 받기"로 받은 파일을 `esptool --chip esp32s3 write-flash 0x0 desk-status-x.x.x.bin` 으로 씁니다. 이 방법은 저장된 설정도 지웁니다.

## 처음 켜면

1. **보드 점검**: 센서 응답과 화면 색(빨강·초록·파랑 순서)을 보여 줍니다.
2. **방향 맞추기**: 안내대로 세웠다가 눕혀 잠깐씩 가만히 둡니다. 버튼은 필요 없고, 센서가 어느 방향으로 붙어 있어도 맞습니다. 케이스에 넣은 채로도 됩니다.
3. **Wi-Fi 설정**: 아래 방법 중 하나로 2.4GHz Wi-Fi, 날씨 지역, 중계 서버 주소를 넣습니다.

## 설정하기

- **설치 페이지**: 보드를 USB로 연결하고 **보드 연결** → **설정하기**.
- **폰의 알림**: 보드를 안드로이드 폰에 USB로 꽂으면 뜨는 **네트워크에 로그인** 알림을 누릅니다. 폰의 Wi-Fi와 모바일 데이터는 켜 둬도 됩니다.
- **컴퓨터의 브라우저**: 보드를 USB로 꽂고 `http://192.168.7.1`.
- **보드의 Wi-Fi**: 설정이 없는 보드의 화면에 나오는 QR을 폰 카메라로 찍습니다. 설정된 보드는 BOOT를 5초 누릅니다.

USB로는 언제든 바꿀 수 있고, 저장하면 보드를 다시 켜지 않고 바로 연결합니다. 집 Wi-Fi 쪽에서는 설정 화면이 열리지 않습니다.

### 애니메이션 시험

설치 페이지의 **보드 연결** → **애니메이션 시험**, 또는 보드의 설정 페이지 맨 아래에서 켭니다. 다섯 장면(기울이면 구르는 공, 흐르는 글자, 화면 넘기기, 초당 15·30·60장 비교, 움직이는 날씨)이 차례로 나오고, 보드가 잰 초당 장수와 가장 긴 간격이 폰에 표시됩니다. 시험 중 BOOT는 짧게 = 다음 장면, 1초 = 끝내기이고, 5분이 지나면 저절로 끝납니다. 한 장을 보내는 데 13ms(SPI 40MHz)쯤 걸려 약 77장이 한계라 60장을 목표로 돌립니다. 마지막 장면은 실제 날씨 화면을 날씨별로 2.5초씩 보여 줍니다. 화면 모듈의 동기 신호(TE)가 연결되어 있지 않아 빠른 움직임에서 비스듬한 잘림이 보일 수 있습니다.

BOOT 버튼: 짧게 = 다음 쪽, 2초 = 방향 맞추기, 5초 = Wi-Fi 설정. 방향 맞추기에서 1.5초 넘게 누르면 건너뜁니다.

Wi-Fi 비밀번호와 토큰은 보드에만 저장되고 펌웨어 파일과 이 저장소에는 없습니다.

## 데이터

- **날씨**: [Open-Meteo](https://open-meteo.com/)에서 15분마다 직접 받습니다. 키가 필요 없습니다.
- **기압**: 보드의 BMP280. 온도도 재지만 칩 열로 방 온도보다 높게 나와 보여 주지 않습니다.
- **주가와 작업 진행률**: `relay/relay.py`에서 30초마다 받습니다.

### 중계 서버

집에서 계속 켜 두는 컴퓨터나 NAS에서 돌립니다. 파이썬 3.9 이상이면 되고 추가 설치는 없습니다.

```sh
cd relay
cp config.example.json config.json   # token, StockDash 주소와 토큰, 종목을 채운다
python3 relay.py
```

보드의 Wi-Fi 설정에 `http://<컴퓨터 주소>:8787/status.json` 과 `config.json`의 `token`을 넣습니다.

- StockDash에서는 시세 조회 도구(`get_price`) 하나만 부릅니다. StockDash 토큰으로는 주문도 할 수 있으므로 그 토큰은 중계 서버에만 두고 보드에는 넣지 않습니다.
- 집 안 네트워크용입니다. 공유기 밖으로 열지 마세요.

진행률은 어디서든 보낼 수 있습니다.

```sh
python3 relay.py send "케이스 출력" 40        # 0~100
python3 relay.py send "케이스 출력" done      # run, wait, done, fail, clear
curl -H "Authorization: Bearer <token>" -d '{"title":"빌드","pct":40}' http://<컴퓨터 주소>:8787/task
```

`wait`(확인 필요)이나 `fail`이 있으면 보드의 LED가 켜집니다. Claude Code 세션을 표시하려면 `~/.claude/settings.json`에 연결합니다.

```json
{"hooks": {
  "UserPromptSubmit": [{"hooks": [{"type": "command", "command": "python3 <경로>/relay/claude_hook.py"}]}],
  "Notification": [{"hooks": [{"type": "command", "command": "python3 <경로>/relay/claude_hook.py"}]}],
  "Stop": [{"hooks": [{"type": "command", "command": "python3 <경로>/relay/claude_hook.py"}]}],
  "SessionEnd": [{"hooks": [{"type": "command", "command": "python3 <경로>/relay/claude_hook.py"}]}]
}}
```

Claude Code가 중계 서버와 다른 컴퓨터에서 돌면 그쪽 `config.json`에 `"relay": "http://<중계 서버>:8787"` 과 같은 `token`을 넣습니다.

## 빌드

`main`에 올리면 GitHub Actions가 시험하고 빌드해 설치 페이지(`gh-pages`)까지 올립니다. 직접 하려면 `python tools/make_fonts.py`로 글꼴을, `python tools/make_web.py`로 보드의 설정 페이지를 만든 뒤 `.github/workflows/build.yml`의 `arduino-cli compile`을 실행합니다. Arduino IDE에서는 보드를 Adafruit Feather ESP32-S3 TFT, Partition Scheme을 Huge APP, USB Mode를 USB-OTG (TinyUSB), USB CDC On Boot을 Disabled로 고릅니다.

`tests/run.sh`는 화면을 PC에서 그려 `build/preview`에 저장하고 방향 판단, 기압 계산, JSON 해석, USB 네트워크 패킷을 시험합니다. `tests/page.cjs`는 설치 페이지와 보드의 설정 페이지를 폰 흉내로 시험합니다.

## 실물에서 확인할 것

핀과 센서 주소는 같은 보드에서 돌려 본 공개 코드와 맞췄지만([1](https://github.com/gabfec/tenstar_s3_sensor), [2](https://github.com/mrred2k/Esp32-s3-Tft), [3](https://github.com/dangtrandang/especc)) 아래는 아직 실물에서 확인하지 않았습니다. 0.1.0을 폰에서 넣는 것까지는 됐습니다.

- [ ] 폰에서 첫 설치: Feather ESP32-S3 TFT를 고르면 버튼 없이 USB JTAG/serial로 바뀌는지, 끝까지 들어가는지
- [ ] 보드 점검: 색이 빨강·초록·파랑 순서인지, 가장자리가 잘리거나 밀리지 않는지, 센서 두 개가 초록인지
- [ ] 방향 맞추기 뒤 세움, 눕힘, 뒤집음에서 화면이 바뀌고 글자가 바로 서는지 (세로로 들었을 때도)
- [ ] 폰에 꽂으면 네트워크에 로그인 알림이 뜨고, 누르면 설정 화면이 열리는지
- [ ] 설치 페이지에서 Desk Status를 골라 설정하고, 저장 뒤 날씨와 시각이 나오는지
- [ ] 0.2.0에서 다음 버전으로 업데이트할 때 버튼 없이 다운로드 모드로 바뀌는지
- [ ] QR로 보드의 Wi-Fi에 붙고 설정 화면이 저절로 뜨는지
- [ ] LED 색과 화면 밝기
- [ ] 애니메이션 시험: 다섯 장면의 초당 장수와 가장 긴 간격, 기울인 쪽으로 공이 구르는지, 비스듬한 잘림이 보이는지
- [ ] 날씨 화면이 몇 시간 켜 두어도 끊기지 않고, 날씨가 계속 새로 받아지는지. 뒤집을 때 어두워졌다 켜지는지

## 오픈소스

[LovyanGFX](https://github.com/lovyan03/LovyanGFX) (FreeBSD), [ArduinoJson](https://github.com/bblanchon/ArduinoJson) (MIT), [arduino-esp32](https://github.com/espressif/arduino-esp32) (LGPL-2.1), [Pretendard](https://github.com/orioncactus/pretendard) (OFL-1.1), [esptool-js](https://github.com/espressif/esptool-js) (Apache-2.0). 날씨 데이터는 Open-Meteo (CC BY 4.0).
