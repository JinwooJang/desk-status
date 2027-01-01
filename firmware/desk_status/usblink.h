// USB 단자: 시리얼(로그와 컴퓨터의 설정 페이지) + 네트워크(폰의 "네트워크에 로그인" 알림과 http://192.168.7.1) + 제어 요청(폰의 설정 페이지).
// 칩의 USB-JTAG 대신 TinyUSB를 쓰므로, 새 펌웨어를 넣을 때는 loader 명령이나 1200bps 신호로 칩의 다운로드 모드(303A:1001)로 넘어간다.
#pragma once
#include <Network.h>
#include <USB.h>
#include <USBCDC.h>
#include <esp32-hal-tinyusb.h>
#include <esp_mac.h>
#include <esp_netif.h>
#include <esp_netif_net_stack.h>
#include <lwip/esp_netif_net_stack.h>
#include <lwip/udp.h>
#include <device/usbd_pvt.h>
#include "usbnet.h"
#include "version.h"

static USBCDC console(0);

namespace usblink {
constexpr uint16_t VID = 0x303A, PID = 0x4021;              // 설치 페이지(site/index.html)와 같은 값
constexpr uint16_t KEY = 0x4453;                            // 제어 요청의 wIndex, "DS"
constexpr uint8_t REQ_ASK = 0x44, REQ_ANSWER = 0x45;
constexpr int LINE = 1024, ANSWER = 1800, MTU = 1514;
using Handler = String (*)(const char *);

static esp_netif_t *netif;
static usbnet::Nat nat;
static char macText[13];
static TaskHandle_t worker;
static Handler handler;
static void (*ticker)();
static volatile uint32_t phoneAt = 0;  // 안드로이드 폰에 주소를 준 시각

// 폰이 USB 네트워크로 붙어 있는가
static bool phone() { return phoneAt && tud_ready(); }

/* ---- 보내기: lwIP의 프레임을 USB 태스크에서 TinyUSB로 넘긴다 ---- */
static struct {
  uint8_t data[MTU];
  uint16_t len;
  bool ok;
  volatile bool busy;
  SemaphoreHandle_t done;
} tx;

static void sendInUsbTask(void *) {
  tx.ok = tud_network_can_xmit(tx.len);
  if (tx.ok) tud_network_xmit(nullptr, 0);
  tx.busy = false;
  xSemaphoreGive(tx.done);
}

static esp_err_t transmit(void *, void *frame, size_t len) {  // lwIP가 한 번에 하나씩 부른다
  static bool stuck = false;
  if (!tud_ready() || len > MTU || tx.busy) return ESP_OK;  // 잃은 것은 TCP가 다시 보낸다
  memcpy(tx.data, frame, len);
  nat.out(tx.data, len);
  tx.len = len;
  for (int i = 0; i < (stuck ? 1 : 40); i++) {
    if (i) vTaskDelay(pdMS_TO_TICKS(1));
    xSemaphoreTake(tx.done, 0);
    tx.busy = true;
    usbd_defer_func(sendInUsbTask, nullptr, false);
    if (xSemaphoreTake(tx.done, pdMS_TO_TICKS(100)) != pdTRUE) break;
    if (tx.ok) { stuck = false; return ESP_OK; }
  }
  stuck = true;
  return ESP_OK;
}

/* ---- DHCP와 DNS: lwIP 태스크에서 ---- */
static void onDhcp(void *arg, udp_pcb *pcb, pbuf *p, const ip_addr_t *, u16_t) {
  static uint8_t in[usbnet::DHCP_MAX], out[usbnet::DHCP_MAX];
  int n = pbuf_copy_partial(p, in, sizeof in, 0);
  pbuf_free(p);
  bool android;
  n = usbnet::dhcpReply(in, n, out, android);
  if (!n) return;
  pbuf *q = pbuf_alloc(PBUF_TRANSPORT, n, PBUF_RAM);
  if (!q) return;
  pbuf_take(q, out, n);
  ip_addr_t all;
  IP_ADDR4(&all, 255, 255, 255, 255);
  udp_sendto_if(pcb, q, &all, 68, (struct netif *)arg);
  pbuf_free(q);
  if (android) phoneAt = millis() | 1;
}

static void onDns(void *, udp_pcb *pcb, pbuf *p, const ip_addr_t *from, u16_t port) {
  static uint8_t pkt[512];
  int n = pbuf_copy_partial(p, pkt, sizeof pkt - 16, 0);
  pbuf_free(p);
  uint32_t a = ip_2_ip4(from)->addr;  // 네트워크 순서라 앞 세 바이트가 그대로 놓여 있다
  const uint8_t *ip = !memcmp(&a, usbnet::ME, 3) ? usbnet::PROBE : !memcmp(&a, usbnet::AP, 3) ? usbnet::AP : nullptr;
  if (!ip || !(n = usbnet::dnsReply(pkt, n, ip))) return;
  pbuf *q = pbuf_alloc(PBUF_TRANSPORT, n, PBUF_RAM);
  if (!q) return;
  pbuf_take(q, pkt, n);
  udp_sendto(pcb, q, from, port);
  pbuf_free(q);
}

static esp_err_t servers(void *) {
  struct netif *nif = (struct netif *)esp_netif_get_netif_impl(netif);
  udp_pcb *dhcp = udp_new(), *dns = udp_new();
  if (!nif || !dhcp || !dns) return ESP_FAIL;
  ip_addr_t me;
  IP_ADDR4(&me, usbnet::ME[0], usbnet::ME[1], usbnet::ME[2], usbnet::ME[3]);
  ip_set_option(dhcp, SOF_BROADCAST);
  udp_bind_netif(dhcp, nif);
  if (udp_bind(dhcp, &me, 67) != ERR_OK || udp_bind(dns, IP4_ADDR_ANY, 53) != ERR_OK) return ESP_FAIL;
  udp_recv(dhcp, onDhcp, nif);
  udp_recv(dns, onDns, nullptr);
  return ESP_OK;
}

static bool startNetwork() {
  esp_netif_ip_info_t ip = {};
  memcpy(&ip.ip.addr, usbnet::ME, 4);
  IP4_ADDR(&ip.netmask, 255, 255, 255, 0);
  esp_netif_inherent_config_t base = {};
  base.flags = ESP_NETIF_FLAG_AUTOUP;
  base.ip_info = &ip;
  base.if_key = "usbncm";
  base.if_desc = "usb";
  base.route_prio = 5;
  esp_netif_driver_ifconfig_t driver = {};
  driver.handle = (void *)1;
  driver.transmit = transmit;
  driver.driver_free_rx_buffer = [](void *, void *b) { free(b); };
  struct esp_netif_netstack_config stack = {};
  stack.lwip.init_fn = ethernetif_init;
  stack.lwip.input_fn = ethernetif_input;
  esp_netif_config_t cfg = {};
  cfg.base = &base;
  cfg.driver = &driver;
  cfg.stack = &stack;
  tx.done = xSemaphoreCreateBinary();
  if (!Network.begin() || !tx.done || !(netif = esp_netif_new(&cfg))) return false;
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_ETH);
  mac[0] = (mac[0] | 2) & ~1;
  esp_netif_set_mac(netif, mac);
  esp_netif_action_start(netif, nullptr, 0, nullptr);
  return esp_netif_tcpip_exec(servers, nullptr) == ESP_OK;
}

static uint16_t descriptor(uint8_t *dst, uint8_t *itf) {
  const uint8_t i = *itf, j = i + 1, data = tinyusb_get_free_duplex_endpoint(), note = 0x80 | tinyusb_get_free_in_endpoint(), in = 0x80 | data;
  const uint8_t name = tinyusb_add_string_descriptor("Desk Status network"), mac = tinyusb_add_string_descriptor(macText);
  const uint8_t d[] = {
    8, 0x0B, i, 2, 2, 0x0D, 0, 0,                                          // 통신 + 데이터 인터페이스 묶음
    9, 4, i, 0, 1, 2, 0x0D, 0, name,                                       // CDC-NCM 통신
    5, 0x24, 0, 0x10, 1,
    5, 0x24, 6, i, j,
    13, 0x24, 0x0F, mac, 0, 0, 0, 0, MTU & 255, MTU >> 8, 0, 0, 0,
    6, 0x24, 0x1A, 0, 1, 0,
    7, 5, note, 3, 64, 0, 50,
    9, 4, j, 0, 0, 0x0A, 0, 1, 0,                                          // 데이터: 꺼짐
    9, 4, j, 1, 2, 0x0A, 0, 1, 0,                                          // 데이터: 켜짐
    7, 5, in, 2, 64, 0, 0,
    7, 5, data, 2, 64, 0, 0};
  static_assert(sizeof d == TUD_CDC_NCM_DESC_LEN, "NCM descriptor");
  memcpy(dst, d, sizeof d);
  *itf += 2;
  return sizeof d;
}

/* ---- 설정 명령: 폰의 페이지는 제어 요청으로, 컴퓨터의 페이지는 시리얼 한 줄로 묻는다. 답은 JSON ----
 * 폰에서는 모든 인터페이스를 폰의 드라이버가 쥐고 있어 브라우저가 쓸 수 없지만, 기기 앞으로 보내는 vendor 요청은 된다.
 *   OUT REQ_ASK, wValue = 번호, 데이터 = 명령    IN REQ_ANSWER, wValue = 같은 번호 -> "0"(아직) 또는 "1" + 답 */
static struct {
  char line[LINE], out[ANSWER + 2];
  String answer;
  uint16_t id;
  enum : uint8_t { IDLE, ASKED, ANSWERED };
  volatile uint8_t state;
} ctl;

static bool control(uint8_t port, uint8_t stage, tusb_control_request_t const *r) {
  if (r->bmRequestType_bit.recipient != TUSB_REQ_RCPT_DEVICE || r->wIndex != KEY) return false;
  bool in = r->bmRequestType_bit.direction == TUSB_DIR_IN;
  if (r->bRequest == REQ_ASK && !in) {
    if (stage == CONTROL_STAGE_SETUP) return r->wLength && r->wLength < LINE && ctl.state != ctl.ASKED && tud_control_xfer(port, r, ctl.line, r->wLength);
    if (stage == CONTROL_STAGE_DATA) {
      ctl.line[r->wLength] = 0;
      ctl.id = r->wValue;
      ctl.state = ctl.ASKED;
      if (worker) xTaskNotifyGive(worker);
    }
    return true;
  }
  if (r->bRequest == REQ_ANSWER && in) {
    if (stage != CONTROL_STAGE_SETUP) return true;
    int n = 1;
    bool ready = ctl.state == ctl.ANSWERED && ctl.id == r->wValue;
    ctl.out[0] = ready ? '1' : '0';
    if (ready) {
      n += min((int)ctl.answer.length(), ANSWER - 1);
      memcpy(ctl.out + 1, ctl.answer.c_str(), n - 1);
    }
    if (n % CFG_TUD_ENDPOINT0_SIZE == 0) ctl.out[n++] = ' ';  // 빈 패킷으로 끝낼 일이 없게
    return tud_control_xfer(port, r, ctl.out, n);
  }
  return false;
}

static void work(void *) {
  static char line[LINE];
  int len = 0;
  for (;;) {
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(30));
    if (ctl.state == ctl.ASKED) {
      ctl.answer = handler(ctl.line);
      ctl.state = ctl.ANSWERED;
    }
    while (console.available()) {
      int c = console.read();
      if (c == '\n' || c == '\r') {
        line[len] = 0;
        if (line[0] == '@') {
          String a = "@@" + String(handler(line + 1)) + "\n";
          console.setTxTimeoutMs(200);
          console.print(a);
          console.setTxTimeoutMs(0);
        }
        len = 0;
      } else if (len < LINE - 1) line[len++] = c;
    }
    ticker();
  }
}

// 칩의 다운로드 모드로 다시 켠다. 돌아오지 않는다
static void toLoader() {
  delay(300);  // 답이 나갈 시간
  usb_persist_restart(RESTART_BOOTLOADER);
}

static void begin(Handler h, void (*tick)()) {
  handler = h;
  ticker = tick;
  // 폰 쪽 랜카드의 주소. 제조사가 정한 주소여야 안드로이드가 eth로 이름 붙이고 유선 네트워크로 쓴다
  uint8_t m[6];
  esp_read_mac(m, ESP_MAC_WIFI_STA);
  snprintf(macText, sizeof macText, "%02X%02X%02X%02X%02X%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
  bool net = startNetwork();
  console.setRxBufferSize(LINE);
  console.setTxTimeoutMs(0);  // 읽는 쪽이 없어도 멈추지 않게
  console.begin();
  if (net) tinyusb_enable_interface(USB_INTERFACE_CUSTOM, TUD_CDC_NCM_DESC_LEN, descriptor);
  USB.VID(VID);
  USB.PID(PID);
  USB.manufacturerName("Desk Status");
  USB.productName("Desk Status");
  USB.begin();
  xTaskCreate(work, "usbwork", 8192, nullptr, 2, &worker);
  console.printf("usb network %d\n", net);
}
}  // namespace usblink

/* ---- TinyUSB가 부르는 함수 ---- */
extern "C" {
bool tud_network_recv_cb(const uint8_t *src, uint16_t size) {
  uint8_t *copy = usblink::netif && size ? (uint8_t *)malloc(size) : nullptr;
  if (copy) {
    memcpy(copy, src, size);
    usblink::nat.in(copy, size);
    esp_netif_receive(usblink::netif, copy, size, nullptr);
  }
  tud_network_recv_renew();
  return true;
}
uint16_t tud_network_xmit_cb(uint8_t *dst, void *, uint16_t) {
  memcpy(dst, usblink::tx.data, usblink::tx.len);
  return usblink::tx.len;
}
void tud_network_init_cb(void) {}
bool tinyusb_vendor_control_request_cb(uint8_t rhport, uint8_t stage, tusb_control_request_t const *request) { return usblink::control(rhport, stage, request); }
}
