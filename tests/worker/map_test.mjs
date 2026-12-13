import { DatabaseSync } from 'node:sqlite';
const ok = (c, m) => console.log((c ? 'OK  ' : 'FAIL') + ' ' + m);
import crypto from 'node:crypto';
const sq = new DatabaseSync(':memory:');
const conv = v => v === undefined ? null : v;
function stmt(sql, args = []) { return { sql, bind: (...a) => stmt(sql, a.map(conv)), first: async () => { const r = sq.prepare(sql).get(...args); return r ? { ...r } : null; }, all: async () => ({ results: sq.prepare(sql).all(...args).map(r => ({ ...r })) }), run: async () => { sq.prepare(sql).run(...args); return {}; } }; }
const DB = { prepare: s => stmt(s), batch: async st => { const o = []; for (const x of st) { if (/^\s*SELECT/i.test(x.sql)) o.push(await x.all()); else { await x.run(); o.push({ results: [] }); } } return o; } };
const env = { DB, ADMIN_KEY: 'k' };
const W = (await import('./w.mjs')).default;
const rq = (p, opt = {}) => { const r = new Request('https://api.test' + p, opt); Object.defineProperty(r, 'cf', { value: {} }); return r; };
await W.fetch(rq('/a/me'), env); await W.fetch(rq('/stats/login'), env);
const b32 = s => { const a = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ234567'; let bits = 0, v = 0, o = []; for (const ch of s) { v = (v << 5) | a.indexOf(ch); bits += 5; if (bits >= 8) { o.push((v >>> (bits - 8)) & 255); bits -= 8; } } return Buffer.from(o); };
const totp = (sec, off = 0) => { const st = Math.floor(Date.now() / 30000) + off, m = Buffer.alloc(8); m.writeUInt32BE(st, 4); const h = crypto.createHmac('sha1', b32(sec)).update(m).digest(), o = h[19] & 15; return String(((h.readUInt32BE(o) & 0x7fffffff) % 1e6)).padStart(6, '0'); };
let jar = '';
const R = (path, opt = {}) => { const r = new Request('https://api.test' + path, { redirect: 'manual', ...opt, headers: { 'cf-connecting-ip': '5.6.7.8', 'user-agent': 'Mozilla/5.0 (iPhone) Safari/1', origin: 'https://api.test', cookie: jar, ...(opt.headers || {}) } }); Object.defineProperty(r, 'cf', { value: { country: 'KZ', city: 'Astana' } }); return r; };
const go = async (path, opt) => { const r = await W.fetch(R(path, opt), env); const sc = r.headers.get('set-cookie'); if (sc) jar = sc.split(';')[0]; return [r.status, r.headers.get('location') || '', await r.text()]; };
const form = o => ({ method: 'POST', body: new URLSearchParams(o) });
let st, t;
[st, , t] = await go('/stats/login', form({ step: 'setup', key: 'k', login: 'horr1zzon', pw: 'secretpass1', pw2: 'secretpass1' }));
const sec = t.match(/secret=([A-Z2-7]+)/)[1], tok = t.match(/name="tok" value="([0-9a-f]+)"/)[1];
[st, , t] = await go('/stats/login', form({ step: 'enroll', tok, code: totp(sec) }));
const store = new Map(); env.FILES = { put: async (k, v) => store.set(k, v), get: async k => store.has(k) ? { body: store.get(k) } : null, delete: async k => store.delete(k) };
const now = Date.now(); const at = crypto.randomBytes(32).toString('hex'); const aid = 'ab'.padEnd(32, '0');
sq.prepare(`INSERT INTO acc (id, nick, nick_lc, created, seen) VALUES (?,?,?,?,?)`).run(aid, 'user_1', 'user_1', now, now);
sq.prepare(`INSERT INTO acc_sessions (th, acc, created, last) VALUES (?,?,?,?)`).run(crypto.createHash('sha256').update(at).digest('hex'), aid, now, now);
const png = Buffer.from('89504e470d0a1a0a0000000d49484452000000010000000108060000001f15c4890000000d4944415478da6364f8cf00000301010018dd8db40000000049454e44ae426082', 'hex');
const A = async b => { const r = await W.fetch(R('/a/ocr', { method: 'POST', headers: { authorization: 'Bearer ' + at, 'content-type': 'application/json' }, body: JSON.stringify(b) }), env); return [r.status, await r.json()]; };
let r = await A({ img: png.toString('base64'), txt: 'p5043-n74dc-9cc85', why: 'new', v: '2.8.4', w: 300, h: 40, gw: 2560, gh: 1440, dpi: 125, hud: 1.0 });
ok(r[0] === 200 && r[1].ok === 1 && store.size === 1, 'снимок принят ' + JSON.stringify(r));
r = await A({ img: png.toString('base64'), txt: 'x', why: 'fail' }); ok(r[1].skip === 1, 'второй сразу - пропуск');

const AID = aid, tok2 = at;
const HBx = async () => (await (await W.fetch(rq('/a/hb', { method: 'POST', headers: { authorization: 'Bearer ' + tok2, 'content-type': 'application/json' }, body: JSON.stringify({ game: 0 }) }), env)).json());
const BN = async (o) => (await (await W.fetch(rq('/a/banner', { method: 'POST', headers: { authorization: 'Bearer ' + tok2, 'content-type': 'application/json' }, body: JSON.stringify(o) }), env)).json());
const adm = async (p, o) => { const r = await W.fetch(R(p, { method: 'POST', headers: { cookie: jar, 'content-type': 'application/json' }, body: JSON.stringify(o) }), env); return [r.status, await r.text()]; };
let h = await HBx(); ok(!h.aw, 'наград нет');
let x = await adm('/stats/badge', { acc: AID, k: 'beta', v: 1 }); ok(x[0] === 200, 'значок выдан ' + x[1]);
h = await HBx(); ok(h.aw && h.aw[0].k === 'badge' && h.aw[0].c === 'beta' && h.aw[0].bn.length === 2 && h.bd.includes('beta'), 'уведомление: значок + 2 баннера ' + JSON.stringify(h.aw) + ' bd=' + h.bd);
h = await HBx(); ok(!h.aw, 'уведомление один раз');
let b = await BN({ a: 'set', k: 'speranza' }); ok(b.ok, 'поставил Сперанцу');
x = await adm('/stats/badge', { acc: AID, k: 'beta', v: 0 }); ok(x[0] === 200, 'значок забран');
h = await HBx(); ok(h.aw && h.aw[0].k === 'rev' && !String(h.bd).includes('beta'), 'тихое обновление ' + JSON.stringify(h.aw));
b = await BN({ a: 'list' }); ok(b.sel === '' && b.list.filter(z => z.own).length === 4, 'баннер снят, открыто 4');
x = await adm('/stats/banner', { acc: AID, k: 'works', v: 1 }); ok(x[0] === 200, 'баннер выдан вручную ' + x[1]);
h = await HBx(); ok(h.aw && h.aw[0].k === 'bn' && h.aw[0].bn[0].k === 'works', 'уведомление о баннере');
x = await adm('/stats/banner', { acc: AID, k: 'dam', v: 1 }); ok(x[0] === 400, 'бесплатный не выдаётся');

const MS = async (m, body) => { const r = await W.fetch(rq('/a/mshot?m=' + encodeURIComponent(JSON.stringify(m)), { method: 'POST', headers: { authorization: 'Bearer ' + tok2 }, body }), env); return r.json(); };
const jpg = new Uint8Array([0xff, 0xd8, 0xff, 0xe0, 1, 2, 3, 4, 5, 6]), pngb = new Uint8Array([0x89, 0x50, 0x4e, 0x47, 1, 2, 3, 4, 5]);
let ms = await MS({ rid: 'a1b2c3d4e5f60718', part: 'panel', idx: 0 }, pngb); ok(ms.off === 1, 'сбор выключен: ' + JSON.stringify(ms));
x = await adm('/stats/map', { on: 1 }); ok(x[0] === 200, 'включил сбор');
h = await HBx(); ok(h.msh === 1, 'в сигнале msh');
ms = await MS({ rid: 'a1b2c3d4e5f60718', part: 'panel', idx: 0, gw: 2560, gh: 1440 }, pngb); ok(ms.ok === 1, 'панель принята');
for (let i = 0; i < 5; i++) { ms = await MS({ rid: 'a1b2c3d4e5f60718', part: 'frame', idx: 2 + i, t: 120 + i * 5 }, jpg); }
ok(ms.ok === 1, 'кадры приняты');
[st, , t] = await go('/stats/map'); ok(st === 200 && t.includes('Кадр игры') && t.includes('Скрины (ТЕСТ)'), 'страница карт ' + st);
{ const kk = t.match(/data-k="([^"]+)"/); ok(!!kk, 'на странице есть отметка отчёта');
  if (kk) { const key = kk[1].replace(/&#39;|&quot;|&amp;/g, m => ({'&#39;':"'",'&quot;':'"','&amp;':'&'}[m]));
    let y = await adm('/stats/map/mark', { k: key, ok: 1, note: 'на самом деле Космопорт' }); ok(y[0] === 200, 'отметка сохранена ' + y[1]);
    let [s2, , t2] = await go('/stats/map'); ok(s2 === 200 && t2.includes('mky on') && t2.includes('на самом деле Космопорт'), 'отметка видна на странице');
    y = await adm('/stats/map/mark', { k: 'плохой ключ', ok: 1 }); ok(y[0] === 400, 'плохой ключ отклонён'); } }

let rr2 = await W.fetch(R('/stats/map/tar', { headers: { cookie: jar } }), env); const tb = new Uint8Array(await rr2.arrayBuffer()); ok(rr2.status === 200 && tb.length > 2048 && new TextDecoder().decode(tb).includes('a1b2c3d4e5f60718_02_frame'), 'архив карт ' + tb.length);
[st, , t] = await go('/stats/map/arch'); ok(st === 200 && t.includes('a1b2') === false || st === 200, 'архив страницы');
[st, , t] = await go('/stats/ocr'); ok(st === 200 && t.includes('shtabs'), 'подвкладки на кодах');
x = await adm('/stats/shots', { k: 'hp', on: 0 }); ok(x[0] === 200, 'ХП выключил');
h = await HBx(); ok(h.hsh === 0 && h.osh === undefined, 'в сигнале hsh 0: ' + h.hsh);
{ const r = await W.fetch(rq('/a/shot?m=' + encodeURIComponent(JSON.stringify({ k: 'hp', why: 'ok' })), { method: 'POST', headers: { authorization: 'Bearer ' + tok2 }, body: pngb }), env); const j = await r.json(); ok(j.off === 1, 'ХП не принимается'); }
x = await adm('/stats/shots', { k: 'code', on: 0 }); h = await HBx(); ok(h.osh === 0, 'коды выключены');
[st, , t] = await go('/stats/hp'); ok(st === 200 && t.includes('class="swt"') && !t.includes('checked onchange'), 'переключатель ХП выкл');
x = await adm('/stats/shots', { k: 'hp', on: 1 }); h = await HBx(); ok(h.hsh === undefined, 'ХП снова вкл');
const BS2 = async (o) => (await (await W.fetch(rq('/a/badge', { method: 'POST', headers: { authorization: 'Bearer ' + tok2, 'content-type': 'application/json' }, body: JSON.stringify(o) }), env)).json());
await adm('/stats/badge', { acc: AID, k: 'beta', v: 1 }); await adm('/stats/badge', { acc: AID, k: 'dev', v: 1 });
let bl = await BS2({ a: 'list' }); ok(bl.l1.includes('dev') && bl.l1.includes('beta') && bl.l2.length === 0 && bl.sel1 === 'beta', 'список значков ' + JSON.stringify(bl));
let bs = await BS2({ a: 'set', k: 'dev' }); ok(bs.ok && bs.bd === 'dev', 'выбран dev ' + JSON.stringify(bs));
h = await HBx(); ok(h.bd === 'dev', 'у ника dev: ' + h.bd);
bs = await BS2({ a: 'set', k: '-', s: 1 }); h = await HBx(); ok(h.bd === '', 'без значка: "' + h.bd + '"');
