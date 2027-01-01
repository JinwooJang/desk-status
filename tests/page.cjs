// 설치 페이지를 안드로이드 Chrome 흉내로 열어 전체 흐름을 시험한다. USB와 칩은 대역이고(jtag.js를 바꿔 끼움), 페이지 코드는 그대로다.
//   node tests/page.cjs <make_site.py 결과 폴더> [그림을 둘 폴더]
const {chromium} = require(process.env.CHROME ? 'playwright-core' : 'playwright');  // CHROME=chrome: 설치된 Chrome으로
const http = require('http'), fs = require('fs'), path = require('path'), assert = require('assert');
const ROOT = path.resolve(process.argv[2]), SHOTS = process.argv[3];
const WAIT = {timeout: 40000, polling: 100};      // 뒤에 있는 탭은 화면을 그리지 않아 기본값(raf)으로는 늦게 안다
const TYPE = {'.html': 'text/html; charset=utf-8', '.js': 'text/javascript', '.json': 'application/json'};
// 플래시 4MB를 가진 가짜 칩. cutAt 바이트를 쓰면 끊긴다.
const FAKE = `
const F = window.__f;
export const md5 = u => { let h = 7; for (const b of u) h = h * 31 + b | 0; return String(h); };
export class Jtag { constructor(d) { this.d = d; } async open() { if (F.dead) throw new Error('no device'); } async id() { return [F.chip]; } async close() {} }
export class S3 {
  async download() { F.log.push('download'); } async begin() { return {id: 0, size: F.size}; }
  async readFlash(a, n) { return F.flash.slice(a, a + n); }
  async writeFlash(a, d, told) { F.log.push('write ' + a.toString(16)); if (a % 4096) throw new Error('align');
    for (let i = 0; i < d.length; i += 65536) { if (F.cut && (F.sent += 65536) > F.cut) throw new Error('unplugged'); F.flash.set(d.subarray(i, i + 65536), a + i); told(Math.min(d.length, i + 65536)); } }
  async md5(a, n) { return md5(F.flash.subarray(a, a + n)); } async restart() { F.log.push('restart'); }
}`;
// 보드의 설정 명령(portal.h의 api)을 흉내 낸다. 틀린 비밀번호는 'wrongpass'
const API = `(() => {
  const s = window.__s = {cfg: {ssid: '', pass: '', feed: '', token: ''}, busy: 0, scanned: false, wifi: 'off', lines: []};
  const NETS = [['집 와이파이', -48, true], ['<b>카페</b>', -70, false], ['이웃', -84, true]];
  return window.__api = line => {
    s.lines.push(line.split(' ')[0]);
    if (line === 'info') { const c = s.cfg; if (s.wifi === 'try') s.wifi = c.pass === 'wrongpass' ? 'pass' : 'ok';
      return {ok: true, fw: s.fw || '${JSON.parse(fs.readFileSync(path.join(ROOT, 'latest.json'))).version}', ssid: c.ssid, pass: !!c.pass, ...(c.lat !== undefined && {lat: c.lat, lon: c.lon}), feed: c.feed, token: !!c.token, wifi: s.wifi, ...(s.wifi === 'ok' && {ip: '192.168.0.23'})}; }
    if (line === 'scan') { s.busy = 2; s.scanned = true; return {ok: true}; }
    if (line === 'nets') { if (s.busy) s.busy--; return {ok: true, busy: !!s.busy, failed: false, nets: s.scanned && !s.busy ? NETS : []}; }
    if (line.startsWith('save ')) { const o = JSON.parse(line.slice(5)); s.sent = o; if (o.ssid !== s.cfg.ssid) s.cfg.pass = ''; Object.assign(s.cfg, o); s.wifi = 'try'; return {ok: true}; }
    if (line.startsWith('demo') && !s.old) {
      const d = s.demo = s.demo || {on: false, scene: 0, n: 0};
      if (line === 'demo on') { d.on = true; d.scene = d.n = 0; } else if (line === 'demo off') d.on = false; else if (line === 'demo next') d.scene++; else d.n++;
      return {ok: true, on: d.on, scene: d.scene, scenes: ['기울이면 구르는 공', '흐르는 글자', '화면 넘기기', '초당 장수 비교', '움직이는 날씨'].map((n, i) => [n, i < d.scene || d.n && i === d.scene ? 59.9 - i : 0, i < d.scene || d.n && i === d.scene ? 17.2 + i : 0])};
    }
    if (line === 'loader') { window.__f.toChip(); return {ok: true}; }
    return {ok: false, err: 'what'};
  };
})()`;
const srv = http.createServer((q, a) => {
  if (q.url === '/board') { a.writeHead(200, {'content-type': TYPE['.html']}); return a.end(fs.readFileSync(path.join(__dirname, '../build/board.html'))); }
  const f = path.join(ROOT, q.url.split('?')[0].replace(/\/$/, '/index.html'));
  if (!fs.existsSync(f)) { a.writeHead(404); return a.end(); }
  a.writeHead(200, {'content-type': TYPE[path.extname(f)] || 'application/octet-stream'}); a.end(fs.readFileSync(f));
});
const init = () => {
  const on = {}, fire = (n, e) => (on[n] || []).forEach(f => f(e));
  window.__f = {flash: new Uint8Array(4 << 20).fill(0x5A), chip: 0x120034E5, size: 4 << 20, log: [], sent: 0, cut: 0};
  const enc = new TextEncoder(), dec = new TextDecoder();
  const dev = (vid, pid = vid === 0x303A ? 0x1001 : 0x811D) => ({vendorId: vid, productId: pid, opened: false, async open() { this.opened = true; }, async close() { this.opened = false; },
    configuration: {interfaces: [2, 10, 255].map((c, i) => ({interfaceNumber: i, alternates: [{interfaceClass: c, endpoints: []}]}))},
    // 공장 펌웨어: 1200bps(또는 DTR/RTS 순서)를 받으면 답하지 않고 사라진다. 통신 인터페이스는 폰이 쥐고 있어 recipient가 device여야 한다
    controlTransferOut(s, d) {
      if (pid === 0x4021 && s.requestType === 'vendor') {
        if (s.recipient !== 'device' || s.index !== 0x4453 || s.request !== 0x44 || !this.opened) return Promise.reject(new DOMException('stall', 'NetworkError'));
        if (window.__f.mute) return Promise.resolve({status: 'stall'});
        window.__f.ours = this; this.answer = [s.value, 2, JSON.stringify(window.__api(dec.decode(d)))]; return Promise.resolve({status: 'ok'});
      }
      const f = window.__f, go = f.obey === 'rate' && s.request === 0x20 && new DataView(d.buffer).getUint32(0, true) === 1200 || f.obey === 'line' && s.request === 0x22 && (f.line = (f.line || '') + s.value).endsWith('2310');
      f.log.push([vid.toString(16), s.requestType, s.recipient, s.request, s.index].join(' '));
      if (s.recipient !== 'device') return Promise.reject(new DOMException('not claimed', 'InvalidStateError'));
      if (!go) return f.obey === 'refuse' ? Promise.reject(new DOMException('A transfer error has occurred.', 'NetworkError')) : Promise.resolve({status: 'ok'});
      window.__pick = 'chip'; setTimeout(() => fire('disconnect', {device: this}), 100); return new Promise(() => {});
    },
    async controlTransferIn(s) { const a = this.answer, ready = a && a[0] === s.value && s.request === 0x45 && !--a[1]; if (ready) a[1] = 1;
      const u = enc.encode(ready ? '1' + a[2] + (enc.encode(a[2]).length % 64 === 63 ? ' ' : '') : '0'); return {status: 'ok', data: new DataView(u.buffer)}; },
    claimInterface: async () => { throw new DOMException('Unable to claim interface.', 'NetworkError'); }});
  window.__pick = 'chip'; window.__known = [];
  window.__f.toChip = () => setTimeout(() => { const d = window.__f.ours; window.__known = window.__known.filter(x => x !== 'ours'); if (window.__f.chipOk) window.__known.push('chip'); window.__pick = 'chip'; fire('disconnect', {device: d}); }, 150);
  const make = k => k === 'ours' ? dev(0x303A, 0x4021) : dev(0x303A);
  Object.defineProperty(navigator, 'usb', {configurable: true, value: {addEventListener: (n, f) => { (on[n] = on[n] || []).push(f); }, removeEventListener: (n, f) => { on[n] = on[n].filter(x => x !== f); },
    requestDevice: async o => { window.__filters = o.filters; if (window.__pick === 'none') throw new DOMException('No device selected.', 'NotFoundError'); if (window.__pick === 'factory') return dev(0x239A); window.__known = [window.__pick]; return make(window.__pick); },
    getDevices: async () => window.__known.map(make)}});
  Object.defineProperty(navigator, 'serial', {configurable: true, value: undefined});
};
(async () => {
  await new Promise(r => srv.listen(0, '127.0.0.1', r));
  const b = await chromium.launch({channel: process.env.CHROME, executablePath: process.env.CHROME_PATH});
  const ctx = await b.newContext({viewport: {width: 412, height: 860}, userAgent: 'Mozilla/5.0 (Linux; Android 17; K) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/159.0.0.0 Mobile Safari/537.36'});
  await ctx.addInitScript(init); await ctx.addInitScript(API);
  await ctx.route('**/jtag.js', r => r.fulfill({contentType: 'text/javascript', body: FAKE}));
  const errs = [];
  const base = 'http://127.0.0.1:' + srv.address().port + '/';
  const open = async () => { const p = await ctx.newPage(); p.on('pageerror', e => errs.push(String(e))); await p.goto(base); await p.waitForFunction(() => /\d/.test(document.getElementById('latest').textContent)); return p; };
  const see = (p, t) => p.waitForFunction(x => document.getElementById('card').innerText.includes(x), t, WAIT);
  const see2 = (p, t) => p.waitForFunction(x => document.getElementById('c').innerText.includes(x), t, WAIT);
  const shot = (p, n) => SHOTS && p.screenshot({path: path.join(SHOTS, 'page-' + n + '.png'), fullPage: true});
  const L = JSON.parse(fs.readFileSync(path.join(ROOT, 'latest.json'))), img = fs.readFileSync(path.join(ROOT, L.file));
  // 같은 보드(플래시 내용 그대로)를 새로 연 것처럼 처음 화면으로
  const reopen = async p => { await p.evaluate(() => { V = {phase: 'start'}; draw(); }); return p; };
  // 빈 보드의 설정 화면을 사람처럼 채운다: 빠진 것 안내 -> 틀린 비밀번호 -> 맞는 비밀번호
  const settings = async (p, n) => {
    const say = t => p.waitForFunction(x => document.querySelector('.say').textContent.includes(x), t, WAIT);
    await p.waitForSelector('.net:has-text("집 와이파이")'); await p.click('text=저장하고 연결'); await say('골라 주세요');
    assert.strictEqual(await p.locator('.net b').count(), 0);      // 이름 속의 태그는 글자로만
    await p.click('.net:has-text("카페")'); assert(!(await p.isVisible('#dsp')));
    await p.click('.net:has-text("집 와이파이")'); await p.click('text=저장하고 연결'); await say('비밀번호를 넣어');
    await p.click('.chip:has-text("두바이")'); await p.fill('#dsp', 'wrongpass'); await shot(p, n + '-form');
    await p.click('text=저장하고 연결'); await say('맞지 않는 것 같아요');
    await p.fill('#dsp', 'right-pass'); await p.click('text=저장하고 연결'); await say('연결됐어요'); await shot(p, n + '-ok');
    assert.deepStrictEqual(await p.evaluate(() => __s.sent), {ssid: '집 와이파이', pass: 'right-pass', lat: 25.2, lon: 55.27, feed: ''});
    assert(await p.evaluate(() => document.documentElement.scrollWidth <= innerWidth));
  };
  const flash = (p, a, n) => p.evaluate(([a, n]) => Array.from(__f.flash.slice(a, a + n)), [a, n]).then(Buffer.from);

  const factory = (p, obey) => p.evaluate(o => { __pick = 'factory'; __f.obey = o; __f.log = []; }, obey), log = p => p.evaluate(() => __f.log);
  // 시나리오는 서로 다른 탭이라 셋씩 동시에 돌린다
  const jobs = [
  async () => {
  let p;
  // 공장 펌웨어가 켜진 새 보드: 버튼 없이 다운로드 모드로 넘기고, 한 번 더 골라 첫 설치
  p = await open(); await shot(p, '1-start');
  await factory(p, 'rate'); await p.click('text=보드 연결'); await see(p, '한 번만 더 골라'); await shot(p, '2-again');
  assert.deepStrictEqual(await log(p), ['239a class device 32 0']);
  await p.evaluate(() => { __f.log = []; });
  await p.click('text=보드 고르기'); await see(p, '보드를 찾았어요'); await shot(p, '3-ready');
  await p.click('text=펌웨어 넣기'); await see(p, '버전을 넣었어요'); await shot(p, '4-done');
  assert(img.equals(await flash(p, 0, img.length)), '플래시 내용이 이미지와 같다 (새 보드는 nvs도 비움)');
  assert.deepStrictEqual(await p.evaluate(() => __f.log), ['download', 'write e000', 'write 9000', 'write 0', 'restart']);
  // 우리 보드에 다시: 설정(nvs)이 남는다
  await p.evaluate(() => { __f.flash.fill(0x77, 0x9000, 0xE000); __f.log = []; });
  p = await reopen(p); await p.click('button:has-text("보드 연결")'); await see(p, '보드를 찾았어요'); await p.click('text=펌웨어 넣기'); await see(p, '버전을 넣었어요');
  assert((await flash(p, 0x9000, 0x5000)).every(x => x === 0x77), '설정이 남는다');
  // 다 넣은 뒤 바로 설정으로: 페이지에서 Wi-Fi와 지역을 넣는다
  await p.evaluate(() => { __pick = 'ours'; __known = []; }); await p.click('text=보드 설정하기'); await settings(p, '10');
  // 이미 설정된 보드: 저장된 값이 보이고, 비밀번호 없이 저장하면 그대로 남는다
  await p.click('text=뒤로'); await see(p, '최신'); await p.click('text=설정하기'); await see(p, '집 와이파이에 연결됨');
  await p.click('.chip:has-text("직접 입력")'); await p.fill('#dsl', '24.47; 54.37'); await p.click('text=저장하고 연결'); await see(p, '처럼 적어');
  await p.fill('#dsl', '24.47, 54.37'); await p.click('text=저장하고 연결'); await see(p, '이제 보드 화면을');
  assert.deepStrictEqual(await p.evaluate(() => __s.sent), {ssid: '집 와이파이', lat: 24.47, lon: 54.37, feed: ''});
  // 애니메이션 시험: 켜고, 잰 값이 보이고, 나가면 꺼진다
  await p.click('text=뒤로'); await see(p, '최신'); await p.click('text=애니메이션 시험'); await see(p, '59.9장'); assert(await p.evaluate(() => __s.demo.on));
  await p.click('text=다음 장면'); await see(p, '58.9장'); await see(p, '가장 긴 간격 18.2ms'); await shot(p, '12-demo');
  await p.evaluate(() => { __s.demo.on = false; }); await p.click('text=다시 시작'); await see(p, '재는 중');
  await p.click('text=끝내기'); await see(p, '설정하기'); assert(!(await p.evaluate(() => __s.demo.on)));
  // 시험이 없는 옛 버전이면 업데이트 안내
  await p.evaluate(() => { __s.old = true; }); await p.click('text=애니메이션 시험'); await see(p, '먼저 업데이트를');
  },
  async () => {
  let p;
  // 새 버전이 있으면 업데이트: 칩의 포트를 전에 허용했으면 고르지 않고 끝까지, 아니면 한 번 더 고른다
  for (const known of [true, false]) {
    p = await open(); await p.evaluate(k => { __s.fw = '0.0.9'; __s.cfg.ssid = '집'; __s.wifi = 'ok'; __pick = 'ours'; __f.chipOk = k; __f.flash.fill(0x77, 0x9000, 0xE000); }, known);
    await p.click('button:has-text("보드 연결")'); await see(p, '새 버전'); if (known) await shot(p, '9-update'); await p.click('button:has-text("업데이트")');
    if (!known) { await see(p, '한 번만 더 골라'); await p.click('text=보드 고르기'); }
    await see(p, '버전을 넣었어요'); assert((await p.evaluate(() => __s.lines)).includes('loader'));
  }
  },
  async () => {
  let p;
  // 대답하지 않는 보드
  p = await open(); await p.evaluate(() => { __pick = 'ours'; __f.mute = true; }); await p.click('button:has-text("보드 연결")'); await see(p, '보드를 열지 못했어요');
  },
  async () => {
  let p;
  // 보드가 직접 주는 설정 페이지(네트워크 로그인 창): 바깥으로 나가는 요청이 없다
  p = await ctx.newPage(); p.on('pageerror', e => errs.push(String(e))); const out = []; p.on('request', q => out.push(new URL(q.url()).pathname));
  await p.route('**/api', async q => { assert.strictEqual(q.request().headers()['x-desk'], '1'); const line = q.request().postData(); await q.fulfill({json: await p.evaluate(l => __api(l), line)}); });
  await p.goto(base + 'board'); await settings(p, '11');
  await p.click('text=애니메이션 시험'); await see2(p, '59.9장'); await p.click('text=끝내기'); await p.waitForSelector('.net'); assert(!(await p.evaluate(() => __s.demo.on))); assert.deepStrictEqual([...new Set(out)].filter(u => u !== '/favicon.ico').sort(), ['/api', '/board']);
  },
  async () => {
  let p;
  // 넣다가 끊기면 안내가 나오고, 다시 하면 새 보드로 다뤄 끝까지 된다
  p = await open(); await p.evaluate(() => { __f.cut = 400000; }); await p.click('text=보드 연결'); await see(p, '보드를 찾았어요'); await p.click('text=펌웨어 넣기'); await see(p, '넣는 중에 끊겼어요'); await shot(p, '5-cut');
  await p.evaluate(() => { __f.cut = 0; }); await p.click('text=다시 해 보기'); await see(p, '보드를 찾았어요'); await p.click('text=펌웨어 넣기'); await see(p, '버전을 넣었어요');
  assert(img.equals(await flash(p, 0, img.length)));
  },
  async () => {
  let p;
  // 1200bps를 못 알아듣는 공장 펌웨어는 DTR/RTS 순서로
  p = await open(); await factory(p, 'line'); await p.click('text=보드 연결'); await see(p, '한 번만 더 골라');
  },
  async () => {
  let p;
  // 둘 다 안 되면 버튼 안내와 이유, 버튼을 누른 뒤에는 그대로 설치
  p = await open(); await factory(p, 'refuse'); await p.click('text=보드 연결'); await see(p, '자동으로 바뀌지 않았어요'); await see(p, '1200: NetworkError'); await see(p, 'RST'); await shot(p, '6-buttons');
  await p.evaluate(() => { __pick = 'chip'; }); await p.click('button:has-text("보드 연결")'); await see(p, '보드를 찾았어요');
  },
  async () => {
  let p;
  // 아무것도 안 고르면 선 안내, 계속 비면 버튼 안내
  p = await open(); await p.evaluate(() => { __pick = 'none'; }); await p.click('text=보드 연결'); await see(p, '데이터가 되는 선'); await p.click('text=목록이 계속 비어 있어요'); await see(p, 'RST');
  },
  async () => {
  let p;
  // 다른 보드에는 쓰지 않는다
  p = await open(); await p.evaluate(() => { __f.size = 16 << 20; }); await p.click('text=보드 연결'); await see(p, '보드를 찾았어요'); await p.click('text=펌웨어 넣기'); await see(p, '16MB');
  assert(!(await p.evaluate(() => __f.log)).some(x => x.startsWith('write')));
  },
  async () => {
  let p;
  // 깨진 파일은 쓰지 않는다
  p = await open(); await p.route('**/*.bin', r => r.fulfill({body: Buffer.alloc(img.length)})); await p.click('text=보드 연결'); await see(p, '보드를 찾았어요'); await p.click('text=펌웨어 넣기'); await see(p, '펌웨어를 받지 못했어요');
  assert.deepStrictEqual(await p.evaluate(() => __f.log), []);
  },
  ];
  await Promise.all([0, 1, 2].map(async () => { while (jobs.length) await jobs.shift()(); }));
  assert.deepStrictEqual(errs, []);
  console.log('page ok'); await b.close(); srv.close();
})().catch(e => { console.error(e); process.exit(1); });
