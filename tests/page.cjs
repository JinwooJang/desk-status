// 설치 페이지를 안드로이드 Chrome 흉내로 열어 전체 흐름을 시험한다. USB와 칩은 대역이고(jtag.js를 바꿔 끼움), 페이지 코드는 그대로다.
//   node tests/page.cjs <make_site.py 결과 폴더> [그림을 둘 폴더]
const {chromium} = require(process.env.CHROME ? 'playwright-core' : 'playwright');  // CHROME=chrome: 설치된 Chrome으로
const http = require('http'), fs = require('fs'), path = require('path'), assert = require('assert');
const ROOT = path.resolve(process.argv[2]), SHOTS = process.argv[3];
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
const srv = http.createServer((q, a) => {
  const f = path.join(ROOT, q.url.split('?')[0].replace(/\/$/, '/index.html'));
  if (!fs.existsSync(f)) { a.writeHead(404); return a.end(); }
  a.writeHead(200, {'content-type': TYPE[path.extname(f)] || 'application/octet-stream'}); a.end(fs.readFileSync(f));
});
const init = () => {
  const on = {}, fire = (n, e) => (on[n] || []).forEach(f => f(e));
  window.__f = {flash: new Uint8Array(4 << 20).fill(0x5A), chip: 0x120034E5, size: 4 << 20, log: [], sent: 0, cut: 0};
  const dev = vid => ({vendorId: vid, productId: vid === 0x303A ? 0x1001 : 0x811D, opened: false, open: async () => {}, close: async () => {},
    configuration: {interfaces: [2, 10, 255].map((c, i) => ({interfaceNumber: i, alternates: [{interfaceClass: c, endpoints: []}]}))},
    // 공장 펌웨어: 1200bps(또는 DTR/RTS 순서)를 받으면 답하지 않고 사라진다. 통신 인터페이스는 폰이 쥐고 있어 recipient가 device여야 한다
    controlTransferOut(s, d) {
      const f = window.__f, go = f.obey === 'rate' && s.request === 0x20 && new DataView(d.buffer).getUint32(0, true) === 1200 || f.obey === 'line' && s.request === 0x22 && (f.line = (f.line || '') + s.value).endsWith('2310');
      f.log.push([vid.toString(16), s.requestType, s.recipient, s.request, s.index].join(' '));
      if (s.recipient !== 'device') return Promise.reject(new DOMException('not claimed', 'InvalidStateError'));
      if (!go) return f.obey === 'refuse' ? Promise.reject(new DOMException('A transfer error has occurred.', 'NetworkError')) : Promise.resolve({status: 'ok'});
      window.__pick = 'chip'; setTimeout(() => fire('disconnect', {device: this}), 100); return new Promise(() => {});
    },
    claimInterface: async () => { throw new DOMException('Unable to claim interface.', 'NetworkError'); }});
  window.__pick = 'chip'; window.__known = false;
  Object.defineProperty(navigator, 'usb', {configurable: true, value: {addEventListener: (n, f) => { (on[n] = on[n] || []).push(f); }, removeEventListener: (n, f) => { on[n] = on[n].filter(x => x !== f); },
    requestDevice: async o => { window.__filters = o.filters; if (window.__pick === 'none') throw new DOMException('No device selected.', 'NotFoundError'); if (window.__pick === 'factory') return dev(0x239A); window.__known = true; return dev(0x303A); },
    getDevices: async () => window.__known ? [dev(0x303A)] : []}});
  Object.defineProperty(navigator, 'serial', {configurable: true, value: undefined});
};
(async () => {
  await new Promise(r => srv.listen(0, '127.0.0.1', r));
  const b = await chromium.launch({channel: process.env.CHROME});
  const ctx = await b.newContext({viewport: {width: 412, height: 860}, userAgent: 'Mozilla/5.0 (Linux; Android 17; K) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/159.0.0.0 Mobile Safari/537.36'});
  await ctx.addInitScript(init);
  await ctx.route('**/jtag.js', r => r.fulfill({contentType: 'text/javascript', body: FAKE}));
  const errs = [];
  const open = async () => { const p = await ctx.newPage(); p.on('pageerror', e => errs.push(String(e))); await p.goto('http://127.0.0.1:' + srv.address().port + '/'); await p.waitForFunction(() => /\d/.test(document.getElementById('latest').textContent)); return p; };
  const see = (p, t) => p.waitForFunction(x => document.getElementById('card').innerText.includes(x), t, {timeout: 20000});
  const shot = (p, n) => SHOTS && p.screenshot({path: path.join(SHOTS, 'page-' + n + '.png')});
  const L = JSON.parse(fs.readFileSync(path.join(ROOT, 'latest.json'))), img = fs.readFileSync(path.join(ROOT, L.file));
  const flash = (p, a, n) => p.evaluate(([a, n]) => Array.from(__f.flash.slice(a, a + n)), [a, n]).then(Buffer.from);

  // 공장 펌웨어가 켜진 새 보드: 버튼 없이 다운로드 모드로 넘기고, 한 번 더 골라 첫 설치
  let p = await open(); await shot(p, '1-start');
  const factory = obey => p.evaluate(o => { __pick = 'factory'; __f.obey = o; __f.log = []; }, obey), log = () => p.evaluate(() => __f.log);
  await factory('rate'); await p.click('text=보드 연결'); await see(p, '한 번만 더 골라'); await shot(p, '2-again');
  assert.deepStrictEqual(await log(), ['239a class device 32 0']);
  await p.evaluate(() => { __f.log = []; });
  await p.click('text=보드 고르기'); await see(p, '보드를 찾았어요'); await shot(p, '3-ready');
  await p.click('text=펌웨어 넣기'); await see(p, '버전을 넣었어요'); await shot(p, '4-done');
  assert(img.equals(await flash(p, 0, img.length)), '플래시 내용이 이미지와 같다 (새 보드는 nvs도 비움)');
  assert.deepStrictEqual(await p.evaluate(() => __f.log), ['download', 'write e000', 'write 9000', 'write 0', 'restart']);
  // 우리 보드에 다시: 설정(nvs)이 남는다
  await p.evaluate(() => { __f.flash.fill(0x77, 0x9000, 0xE000); __f.log = []; });
  await p.click('button:has-text("다른 보드 연결")'); await see(p, '보드를 찾았어요'); await p.click('text=펌웨어 넣기'); await see(p, '버전을 넣었어요');
  assert((await flash(p, 0x9000, 0x5000)).every(x => x === 0x77), '설정이 남는다');
  // 넣다가 끊기면 안내가 나오고, 다시 하면 새 보드로 다뤄 끝까지 된다
  p = await open(); await p.evaluate(() => { __f.cut = 400000; }); await p.click('text=보드 연결'); await see(p, '보드를 찾았어요'); await p.click('text=펌웨어 넣기'); await see(p, '넣는 중에 끊겼어요'); await shot(p, '5-cut');
  await p.evaluate(() => { __f.cut = 0; }); await p.click('text=다시 해 보기'); await see(p, '보드를 찾았어요'); await p.click('text=펌웨어 넣기'); await see(p, '버전을 넣었어요');
  assert(img.equals(await flash(p, 0, img.length)));
  // 1200bps를 못 알아듣는 공장 펌웨어는 DTR/RTS 순서로
  p = await open(); await factory('line'); await p.click('text=보드 연결'); await see(p, '한 번만 더 골라');
  // 둘 다 안 되면 버튼 안내와 이유, 버튼을 누른 뒤에는 그대로 설치
  p = await open(); await factory('refuse'); await p.click('text=보드 연결'); await see(p, '자동으로 바뀌지 않았어요'); await see(p, '1200: NetworkError'); await see(p, 'RST'); await shot(p, '6-buttons');
  await p.evaluate(() => { __pick = 'chip'; }); await p.click('button:has-text("보드 연결")'); await see(p, '보드를 찾았어요');
  // 아무것도 안 고르면 선 안내, 계속 비면 버튼 안내
  p = await open(); await p.evaluate(() => { __pick = 'none'; }); await p.click('text=보드 연결'); await see(p, '데이터가 되는 선'); await p.click('text=목록이 계속 비어 있어요'); await see(p, 'RST');
  // 다른 보드에는 쓰지 않는다
  p = await open(); await p.evaluate(() => { __f.size = 16 << 20; }); await p.click('text=보드 연결'); await see(p, '보드를 찾았어요'); await p.click('text=펌웨어 넣기'); await see(p, '16MB');
  assert(!(await p.evaluate(() => __f.log)).some(x => x.startsWith('write')));
  // 깨진 파일은 쓰지 않는다
  await ctx.route('**/*.bin', r => r.fulfill({body: Buffer.alloc(img.length)}));
  p = await open(); await p.click('text=보드 연결'); await see(p, '보드를 찾았어요'); await p.click('text=펌웨어 넣기'); await see(p, '펌웨어를 받지 못했어요');
  assert.deepStrictEqual(await p.evaluate(() => __f.log), []);
  assert.deepStrictEqual(errs, []);
  console.log('page ok'); await b.close(); srv.close();
})().catch(e => { console.error(e); process.exit(1); });
