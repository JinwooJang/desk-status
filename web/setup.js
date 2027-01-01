/* 상태 표시기의 설정 화면과 애니메이션 시험 화면. 보드가 주는 페이지(web/board.html)와 설치 페이지(site/index.html)가 같이 쓴다.
 *   setup(넣을 곳, ask)   ask(명령) -> Promise<답 객체>. 명령은 firmware/desk_status/portal.h의 api()
 *   demo(넣을 곳, ask)    -> Promise<끄기()>. 보드에서 시험을 켜고, 보드가 잰 값을 보여 준다 */
const CITIES = [['서울', 37.57, 126.98], ['수원', 37.26, 127.03], ['부산', 35.18, 129.08], ['대전', 36.35, 127.38], ['제주', 33.5, 126.53],
  ['두바이', 25.2, 55.27], ['아부다비', 24.45, 54.38], ['리야드', 24.71, 46.68], ['도쿄', 35.68, 139.69], ['싱가포르', 1.35, 103.82],
  ['런던', 51.51, -0.13], ['뉴욕', 40.71, -74.01], ['샌프란시스코', 37.77, -122.42]];
const CSS = `
.ds{text-align:left}.ds h3{font-size:15.5px;margin:24px 0 8px}.ds h3:first-child{margin-top:4px}.ds p{margin:0 0 8px;color:var(--sub);font-size:13.5px}
.ds .now{display:flex;gap:9px;align-items:center;padding:11px 13px;border-radius:13px;background:var(--soft);font-size:14px;overflow-wrap:anywhere}
.ds .now i{flex:none;width:9px;height:9px;border-radius:50%;background:var(--faint)}.ds .now.ok i{background:var(--ok)}.ds .now.bad i{background:var(--bad)}
.ds .nets{border:1px solid var(--line);border-radius:14px;overflow:hidden}
.ds .net{display:flex;align-items:center;gap:10px;width:100%;padding:13px 14px;text-align:left;font-size:15px;border-top:1px solid var(--line)}.ds .net:first-child{border-top:0}
.ds .net span{flex:1;overflow-wrap:anywhere}.ds .net small{color:var(--sub);font-size:12.5px;white-space:nowrap}
.ds .net[aria-pressed=true]{background:var(--soft);font-weight:700}.ds .net[aria-pressed=true] small{color:var(--c0)}
.ds label{display:block;margin:12px 0 5px;font-size:13.5px;color:var(--sub)}
.ds input{font:inherit;width:100%;padding:13px;border:1px solid var(--line);border-radius:13px;background:var(--card);color:var(--text)}
.ds input:focus{outline:2px solid var(--c0);outline-offset:-1px;border-color:transparent}
.ds .pw{position:relative}.ds .pw input{padding-right:62px}.ds .pw button{position:absolute;right:4px;top:4px;bottom:4px;padding:0 12px;color:var(--c0);font-size:13.5px;font-weight:700}
.ds .chips{display:flex;flex-wrap:wrap;gap:7px}.ds .chip{padding:9px 13px;border-radius:20px;background:var(--soft);font-size:14px}.ds .chip[aria-pressed=true]{background:var(--c0);color:#fff;font-weight:700}
.ds .mini{color:var(--c0);font-weight:700;font-size:13.5px;padding:8px 2px}
.ds details{margin-top:22px;border-top:1px solid var(--line);padding-top:12px}.ds summary{font-weight:700;font-size:15px;cursor:pointer;padding:6px 0}
.ds .save{display:block;width:100%;margin-top:22px;padding:15px;border-radius:16px;background:#2d6bff;color:#fff;font-weight:700;font-size:16px}.ds .save:disabled{opacity:.5}
.ds .say{margin:12px 0 0;text-align:center;font-size:14px;color:var(--sub)}.ds .say.bad{color:var(--bad);font-weight:700}.ds .say.ok{color:var(--ok);font-weight:700}
.ds .row{display:flex;align-items:baseline;gap:10px;padding:12px 14px;border-top:1px solid var(--line);font-size:15px}.ds .row:first-child{border-top:0}.ds .row span{flex:1}
.ds .row small{color:var(--sub);font-size:12.5px}.ds .row b{min-width:58px;text-align:right;font-variant-numeric:tabular-nums}.ds .row.on{background:var(--soft)}.ds .row.on span{font-weight:700}
.ds .copy{display:block;width:100%;margin-top:10px;padding:13px;border-radius:16px;background:var(--soft);font-weight:700}
.ds [hidden]{display:none!important}`;
const wait = ms => new Promise(r => setTimeout(r, ms));
const style = box => {
  if (!document.getElementById('dscss')) { const s = document.createElement('style'); s.id = 'dscss'; s.textContent = CSS; document.head.append(s); }
  box.classList.add('ds');
};

export async function demo(box, ask) {
  style(box);
  box.innerHTML = `<h3>애니메이션 시험</h3><p>보드 화면에서 다섯 장면이 차례로 나와요. 보드를 기울이면 공이 굴러요. 마지막 장면은 실제 날씨 화면을 맑음부터 눈, 뇌우, 밤하늘까지 보여 줘요.</p>
<div class="nets rows"></div>
<button type="button" class="save next">다음 장면</button><button type="button" class="copy">결과 복사</button><p class="say" role="status"></p>
<p>60장에 가까울수록 부드러워요. 가장 긴 간격이 17ms 안팎이면 한 번도 안 끊긴 거예요. 글자가 비스듬히 잘려 보이는 것은 숫자로 안 나오니 눈으로 봐 주세요.</p>`;
  const q = s => box.querySelector(s), say = q('.say');
  let last = null, live = true, fails = 0;
  const show = r => {
    last = r;
    q('.rows').replaceChildren(...r.scenes.map(([n, fps, worst], i) => {
      const d = document.createElement('div'), t = ['span', 'small', 'b'].map(x => document.createElement(x));
      d.className = 'row' + (r.on && r.scene === i ? ' on' : '');
      t[0].textContent = n; t[1].textContent = fps ? '가장 긴 간격 ' + worst + 'ms' : ''; t[2].textContent = fps ? fps + '장' : r.on && r.scene === i ? '재는 중' : '-';
      d.append(...t); return d;
    }));
    q('.next').textContent = r.on ? '다음 장면' : '다시 시작';
  };
  const send = async line => { try { show(await ask(line)); } catch (e) { say.className = 'say bad'; say.textContent = '보드가 대답하지 않아요. 선을 확인해 주세요'; } };
  q('.next').onclick = () => send(last && last.on ? 'demo next' : 'demo on');
  q('.copy').onclick = async () => {
    const t = last.scenes.map(([n, f, w]) => n + ': ' + (f ? '초당 ' + f + '장, 가장 긴 간격 ' + w + 'ms' : '안 잼')).join('\n');
    try { await navigator.clipboard.writeText(t); say.className = 'say ok'; say.textContent = '복사했어요'; } catch (e) { say.className = 'say'; say.textContent = t; }
  };
  const first = await ask('demo on');
  if (!first.ok) throw new Error('old');
  show(first);
  (async () => {
    while (live && box.isConnected) {
      await wait(1000);
      if (!live || !box.isConnected) break;
      try { const r = await ask('demo'); if (live) show(r); fails = 0; if (say.classList.contains('bad')) say.textContent = ''; }
      catch (e) { if (++fails === 3) { say.className = 'say bad'; say.textContent = '보드가 대답하지 않아요. 선을 확인해 주세요'; } }
    }
  })();
  return async () => { live = false; try { await ask('demo off'); } catch (e) { /* 5분 뒤에 저절로 꺼진다 */ } };
}

export async function setup(box, ask) {
  style(box);
  box.innerHTML = `<div class="now"><i></i><span></span></div>
<h3>Wi-Fi</h3><p>2.4GHz Wi-Fi만 나와요. 안 보이면 공유기의 2.4GHz를 켜 주세요.</p>
<div class="nets"></div><button type="button" class="mini scan">다시 찾기</button>
<div class="typed" hidden><label for="dsn">Wi-Fi 이름</label><input id="dsn" maxlength="32" autocapitalize="none" autocomplete="off" spellcheck="false"></div>
<div class="pass" hidden><label for="dsp">비밀번호</label><div class="pw"><input id="dsp" type="password" maxlength="63" autocapitalize="none" autocomplete="off" spellcheck="false"><button type="button">보기</button></div></div>
<h3>날씨 지역</h3><div class="chips"></div>
<div class="place" hidden><label for="dsl">위도, 경도</label><input id="dsl" placeholder="예: 37.57, 126.98" autocomplete="off"></div>
<details><summary>주가와 작업 진행률</summary><p>중계 서버가 있을 때만 넣어요. 비워 두면 날씨와 기압만 나와요.</p>
<label for="dsf">중계 서버 주소</label><input id="dsf" inputmode="url" maxlength="200" placeholder="http://192.168.0.10:8787/status.json" autocapitalize="none" autocomplete="off" spellcheck="false">
<label for="dst">토큰</label><input id="dst" type="password" maxlength="128" autocapitalize="none" autocomplete="off"></details>
<button type="button" class="save">저장하고 연결</button><p class="say" role="status"></p>`;
  const q = s => box.querySelector(s), now = q('.now'), nets = q('.nets'), name = q('#dsn'), pass = q('#dsp'), say = q('.say'), save = q('.save');
  let info = null, list = [], ssid = null, typed = false, place = null, scanning = false;
  const tell = (t, k = '') => { say.textContent = t; say.className = 'say ' + k; };
  const state = () => {
    const w = info.wifi, n = info.ssid;
    now.className = 'now ' + (w === 'ok' ? 'ok' : w === 'pass' || w === 'none' ? 'bad' : '');
    now.lastElementChild.textContent = w === 'off' ? '아직 Wi-Fi가 없어요' : w === 'ok' ? n + '에 연결됨 · ' + info.ip
      : w === 'pass' ? n + '의 비밀번호가 맞지 않는 것 같아요' : w === 'none' ? n + '이(가) 보이지 않아요' : n + '에 연결하는 중';
  };
  const button = (cls, on, text, small, fn) => {
    const b = document.createElement('button'); b.type = 'button'; b.className = cls; b.setAttribute('aria-pressed', on);
    if (small === null) b.textContent = text; else { const s = document.createElement('span'), m = document.createElement('small'); s.textContent = text; m.textContent = small; b.append(s, m); }
    b.onclick = fn; return b;
  };
  const locked = () => typed || !list.length || (list.find(n => n[0] === ssid) || [0, 0, true])[2];
  function drawNets() {
    const all = list.map(n => n[0]), rows = list.map(([n, r, l]) => button('net', !typed && n === ssid, n, (n === info.ssid && info.wifi === 'ok' ? '연결됨 · ' : '') + (r > -60 ? '강함' : r > -75 ? '보통' : '약함') + (l ? '' : ' · 비밀번호 없음'), () => pick(n)));
    if (info.ssid && !all.includes(info.ssid)) rows.push(button('net', !typed && ssid === info.ssid, info.ssid, scanning ? '저장됨' : '지금 안 보임', () => pick(info.ssid)));
    rows.push(button('net', typed, '직접 입력', '', () => { typed = true; ssid = null; drawNets(); name.focus(); }));
    nets.replaceChildren(...rows);
    q('.scan').textContent = scanning ? '찾는 중…' : '다시 찾기'; q('.scan').disabled = scanning;
    q('.typed').hidden = !typed; q('.pass').hidden = !(typed || ssid !== null && locked());
    pass.placeholder = info.pass && !typed && ssid === info.ssid ? '비워 두면 저장된 것을 그대로 써요' : '';
  }
  function pick(n) { if (ssid !== n) pass.value = ''; typed = false; ssid = n; drawNets(); if (locked() && !(info.pass && n === info.ssid)) pass.focus(); }
  function drawPlaces() {
    q('.chips').replaceChildren(...CITIES.map((c, i) => button('chip', place === i, c[0], null, () => { place = i; drawPlaces(); })),
      button('chip', place === 'x', '직접 입력', null, () => { place = 'x'; drawPlaces(); q('#dsl').focus(); }));
    q('.place').hidden = place !== 'x';
  }
  async function scan(fresh) {
    if (scanning) return;
    scanning = true; drawNets();
    try {
      let r = fresh ? null : await ask('nets');
      if (!r || !r.nets.length && !r.busy) { await ask('scan'); r = {busy: true}; }
      for (let i = 0; i < 24 && r.busy; i++) { await wait(500); r = await ask('nets'); }
      list = r.nets || [];
    } catch (e) { tell('Wi-Fi 목록을 받지 못했어요. 직접 입력해도 돼요', 'bad'); }
    scanning = false; drawNets();
  }
  async function send() {
    const o = {}, n = typed ? name.value.trim() : ssid;
    if (!n) return tell('Wi-Fi를 골라 주세요', 'bad');
    o.ssid = n;
    const open = !locked(), keep = info.pass && n === info.ssid;
    if (open) o.pass = '';
    else if (pass.value) { if (pass.value.length < 8) return tell('Wi-Fi 비밀번호는 8자부터예요', 'bad'); o.pass = pass.value; }
    else if (!keep && !typed) return tell('비밀번호를 넣어 주세요', 'bad');
    if (place === 'x') {
      const m = q('#dsl').value.match(/^\s*(-?\d+(?:\.\d+)?)\s*[, ]\s*(-?\d+(?:\.\d+)?)\s*$/);
      if (!m || Math.abs(m[1]) > 90 || Math.abs(m[2]) > 180) return tell("위도와 경도를 '37.57, 126.98'처럼 적어 주세요", 'bad');
      o.lat = +m[1]; o.lon = +m[2];
    } else if (place !== null) [, o.lat, o.lon] = CITIES[place];
    o.feed = q('#dsf').value.trim();
    if (o.feed && !/^https?:\/\//.test(o.feed)) { q('details').open = true; return tell('중계 서버 주소는 http:// 나 https:// 로 시작해야 해요', 'bad'); }
    if (q('#dst').value) o.token = q('#dst').value;
    save.disabled = true; tell('보드에 저장하는 중');
    try {
      const r = await ask('save ' + JSON.stringify(o));
      if (!r.ok) return tell({ssid: 'Wi-Fi 이름을 확인해 주세요', pass: '비밀번호를 확인해 주세요', place: '위도와 경도를 확인해 주세요', feed: '중계 서버 주소를 확인해 주세요'}[r.err] || '저장하지 못했어요 (' + r.err + ')', 'bad');
      pass.value = ''; q('#dst').value = '';
      tell('저장했어요. ' + n + '에 연결하는 중');
      for (let i = 0, bad = 0; i < 30; i++) {
        await wait(1000);
        info = await ask('info'); state(); drawNets();
        if (info.wifi === 'ok') return tell('연결됐어요. 이제 보드 화면을 보세요', 'ok');
        if ((info.wifi === 'pass' || info.wifi === 'none') && ++bad > 4) return tell(info.wifi === 'pass' ? '저장했지만 비밀번호가 맞지 않는 것 같아요' : '저장했지만 그 Wi-Fi가 보이지 않아요', 'bad');
      }
      tell('저장했어요. 아직 연결되지 않아서 보드가 계속 시도해요');
    } catch (e) {
      // 보드의 Wi-Fi로 들어온 경우: 저장하면 보드가 그 Wi-Fi를 닫는다
      if (say.textContent.startsWith('저장했어요')) tell('저장했어요. 보드 화면을 보세요', 'ok'); else tell('보드와 연결이 끊겼어요. 다시 해 보세요', 'bad');
    } finally { save.disabled = false; }
  }
  q('.scan').onclick = () => scan(true);
  q('.pw button').onclick = e => { const t = pass.type === 'password'; pass.type = t ? 'text' : 'password'; e.target.textContent = t ? '가리기' : '보기'; };
  save.onclick = send;
  box.addEventListener('input', () => { if (say.classList.contains('bad')) tell(''); });
  info = await ask('info');
  ssid = info.ssid || null;
  q('#dsf').value = info.feed || ''; if (info.token) q('#dst').placeholder = '비워 두면 저장된 것을 그대로 써요';
  if (info.feed) q('details').open = true;
  if (info.lat !== undefined) {
    const i = CITIES.findIndex(c => Math.abs(c[1] - info.lat) < .005 && Math.abs(c[2] - info.lon) < .005);
    place = i < 0 ? 'x' : i; if (i < 0) q('#dsl').value = info.lat.toFixed(2) + ', ' + info.lon.toFixed(2);
  }
  state(); drawNets(); drawPlaces();
  await scan(false);
}
