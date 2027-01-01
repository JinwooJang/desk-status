// USB 네트워크에서 오가는 패킷: 주소 주기(DHCP), 이름 답하기(DNS), 확인용 주소 바꿔치기. 아두이노 없이도 컴파일된다(tests/).
// KM Bridge(main/net_usb.c, web_server.c)에서 가져왔다. 거기서 갤럭시(Android 17)로 확인한 점:
//  - Android는 게이트웨이와 DNS를 받아야 유선 네트워크를 올린다. PC에는 주소만 줘서 PC의 인터넷이 보드로 오지 않게 한다.
//  - 이름을 사설 주소로 답하면 "네트워크에 로그인" 알림이 뜨지 않을 수 있어, 사설이 아닌 PROBE로 답하고 그리로 온 연결을 보드가 받는다.
#pragma once
#include <ctype.h>
#include <stdint.h>
#include <string.h>

namespace usbnet {
constexpr uint8_t ME[4] = {192, 168, 7, 1}, PEER[4] = {192, 168, 7, 2}, PROBE[4] = {198, 18, 7, 1}, AP[4] = {192, 168, 4, 1};
constexpr char URL[] = "http://192.168.7.1/";
constexpr int DHCP_MAX = 548;

inline uint8_t *option(uint8_t *w, uint8_t code, const void *data, uint8_t len) {
  *w++ = code;
  *w++ = len;
  memcpy(w, data, len);
  return w + len;
}

// DHCP 요청에 대한 답을 out(DHCP_MAX 바이트)에 만든다. 길이를 돌려주고, 답할 것이 없으면 0
inline int dhcpReply(const uint8_t *in, int n, uint8_t *out, bool &android) {
  static const uint8_t magic[4] = {0x63, 0x82, 0x53, 0x63};
  if (n < 240 || in[0] != 1 || in[1] != 1 || in[2] != 6 || memcmp(in + 236, magic, 4)) return 0;
  uint8_t type = 0;
  const uint8_t *wanted = nullptr;
  android = false;
  for (int i = 240; i < n;) {
    uint8_t code = in[i++];
    if (!code) continue;
    if (code == 255 || i >= n) break;
    uint8_t l = in[i++];
    if (i + l > n) break;
    if (code == 53 && l >= 1) type = in[i];
    else if (code == 50 && l == 4) wanted = in + i;
    else if (code == 60 && l >= 7) {
      android = true;
      for (int k = 0; k < 7; k++) android &= tolower(in[i + k]) == "android"[k];
    }
    i += l;
  }
  if (type != 1 && type != 3) return 0;  // DISCOVER, REQUEST만
  static const uint8_t none[4] = {0, 0, 0, 0};
  if (!wanted && memcmp(in + 12, none, 4)) wanted = in + 12;
  bool nak = type == 3 && wanted && memcmp(wanted, PEER, 4);
  memset(out, 0, DHCP_MAX);
  out[0] = 2;
  out[1] = 1;
  out[2] = 6;
  memcpy(out + 4, in + 4, 4);
  memcpy(out + 10, in + 10, 2);
  if (!nak) {
    memcpy(out + 16, PEER, 4);
    memcpy(out + 20, ME, 4);
  }
  memcpy(out + 28, in + 28, 16);
  memcpy(out + 236, magic, 4);
  uint8_t answer = nak ? 6 : type == 1 ? 2 : 5;
  uint8_t *w = option(out + 240, 53, &answer, 1);
  w = option(w, 54, ME, 4);
  if (!nak) {
    static const uint8_t lease[4] = {0, 0, 0x0E, 0x10}, mask[4] = {255, 255, 255, 0};
    w = option(w, 51, lease, 4);
    w = option(w, 1, mask, 4);
    if (android) {
      w = option(w, 3, ME, 4);
      w = option(w, 6, ME, 4);
      w = option(w, 114, URL, sizeof URL - 1);  // RFC 8910: 로그인 화면 주소
    }
  }
  *w++ = 255;
  int len = w - out;
  return len < 300 ? 300 : len;
}

// 어떤 이름이든 ip라고 답한다. pkt에 16바이트 여유가 있어야 한다. 길이, 답할 것이 없으면 0
inline int dnsReply(uint8_t *pkt, int n, const uint8_t ip[4]) {
  if (n < 12 || pkt[2] & 0x80) return 0;
  int p = 12;
  while (p < n && pkt[p]) p += pkt[p] + 1;
  if (p + 5 > n) return 0;
  bool a = pkt[p + 1] == 0 && pkt[p + 2] == 1;
  int len = p + 5;
  pkt[2] = 0x84 | (pkt[2] & 1);
  pkt[3] = 0x80;
  pkt[4] = 0; pkt[5] = 1;
  pkt[6] = 0; pkt[7] = a;  // AAAA에는 주소가 없다고 답한다
  memset(pkt + 8, 0, 4);
  if (a) {
    const uint8_t ans[12] = {0xC0, 0x0C, 0, 1, 0, 1, 0, 0, 0, 10, 0, 4};
    memcpy(pkt + len, ans, 12);
    memcpy(pkt + len + 12, ip, 4);
    len += 16;
  }
  return len;
}

// PROBE로 온 TCP 연결을 우리 주소로 바꿔 받고, 나가는 답에는 PROBE를 되돌려 놓는다
class Nat {
  uint16_t port[32] = {};
  uint8_t next = 0;

  int find(uint16_t p) const {
    for (int i = 0; i < 32; i++) if (p && port[i] == p) return i;
    return -1;
  }
  static void fix(uint8_t *c, const uint8_t *from, const uint8_t *to) {  // RFC 1624: 주소 하나가 바뀐 만큼만 체크섬을 고친다
    uint32_t sum = (uint16_t)~(c[0] << 8 | c[1]);
    for (int i = 0; i < 4; i += 2) sum += (uint16_t)~(from[i] << 8 | from[i + 1]) + (uint32_t)(to[i] << 8 | to[i + 1]);
    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    sum = ~sum;
    c[0] = sum >> 8;
    c[1] = sum;
  }
  static uint8_t *tcp(uint8_t *f, size_t len) {  // 조각나지 않은 IPv4 TCP면 TCP 머리
    if (len < 54 || f[12] != 8 || f[13] || f[14] >> 4 != 4 || f[23] != 6 || f[20] & 0x3F || f[21]) return nullptr;
    size_t ihl = (f[14] & 15) * 4;
    return ihl < 20 || len < 34 + ihl ? nullptr : f + 14 + ihl;
  }

public:
  void in(uint8_t *f, size_t len) {
    uint8_t *t = tcp(f, len);
    if (!t) return;
    uint16_t from = t[0] << 8 | t[1];
    bool syn = (t[13] & 0x12) == 2;
    int i = find(from);
    if (!memcmp(f + 30, PROBE, 4)) {
      if (syn && i < 0) { port[next] = from; next = (next + 1) % 32; }
      fix(f + 24, PROBE, ME);
      fix(t + 16, PROBE, ME);
      memcpy(f + 30, ME, 4);
    } else if (syn && i >= 0 && !memcmp(f + 30, ME, 4)) port[i] = 0;  // 이 포트는 이제 우리 주소로 직접 말한다
  }
  void out(uint8_t *f, size_t len) const {
    uint8_t *t = tcp(f, len);
    if (!t || memcmp(f + 26, ME, 4) || find(t[2] << 8 | t[3]) < 0) return;
    fix(f + 24, ME, PROBE);
    fix(t + 16, ME, PROBE);
    memcpy(f + 26, PROBE, 4);
  }
};
}  // namespace usbnet
