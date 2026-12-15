import { DatabaseSync } from 'node:sqlite';
const ok = (c, m) => console.log((c ? 'OK  ' : 'FAIL') + ' ' + m);
import crypto from 'node:crypto';
const sq = new DatabaseSync(':memory:');
const conv = v => v === undefined ? null : v;
function stmt(sql, args = []) { return { sql, bind: (...a) => stmt(sql, a.map(conv)), first: async () => { const r = sq.prepare(sql).get(...args); return r ? { ...r } : null; }, all: async () => ({ results: sq.prepare(sql).all(...args).map(r => ({ ...r })) }), run: async () => { const x = sq.prepare(sql).run(...args); return { meta: { last_row_id: Number(x.lastInsertRowid), changes: x.changes } }; } }; }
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
const now = Date.now(), H = s => s.padEnd(32, '0'), tk = {};
for (const [i, u] of ['aa', 'bb', 'cc'].entries()) {
  sq.prepare(`INSERT INTO acc (id, nick, nick_lc, created, seen, num) VALUES (?,?,?,?,?,?)`).run(H(u), 'user_' + (i + 1), 'user_' + (i + 1), now, now, i + 1);
  const t2 = crypto.randomBytes(32).toString('hex'); tk[u] = t2;
  sq.prepare(`INSERT INTO acc_sessions (th, acc, created, last) VALUES (?,?,?,?)`).run(crypto.createHash('sha256').update(t2).digest('hex'), H(u), now, now);
}
const P = async (u, path, b) => { const r = await W.fetch(R(path, { method: 'POST', headers: { authorization: 'Bearer ' + tk[u], 'content-type': 'application/json' }, body: JSON.stringify(b) }), env); return [r.status, await r.json()]; };
sq.prepare(`INSERT INTO acc_friends (a, b, status) VALUES (?,?,1)`).run(H('aa'), H('bb'));
// профиль v2 (13.12): приватность, комментарии, друзья, напарники, фоны, награды в админке
sq.prepare(`INSERT INTO acc_friends (a, b, status) VALUES (?,?,1)`).run(H('aa'), H('cc'));
const t0 = now - 3600000;
for (const [u, s0] of [['aa', t0], ['bb', t0 + 60000]]) sq.prepare(`INSERT INTO acc_raids (acc, raid, start, end) VALUES (?,?,?,?)`).run(H(u), 'r1', s0, t0 + 30 * 60000);
let r = await P('aa', '/a/profile', {});
ok(r[1].pv && r[1].pv.ac === 1 && r[1].frN === 2 && r[1].mates.length === 1 && r[1].mates[0].n === 1 && r[1].cm.length === 0 && r[1].cmCan === 1, 'свой профиль: pv, друзья 2, напарник 1 ' + JSON.stringify({ pv: r[1].pv, frN: r[1].frN, mates: r[1].mates }));
r = await P('cc', '/a/profile', { id: H('bb') });
ok(r[1].hid && r[1].hid.fr && r[1].hid.ac && r[1].hid.mt && !r[1].hid.cm && !r[1].fr && Array.isArray(r[1].cm) && r[1].cmCan === 0, 'не друг: друзья/аккаунты/напарники скрыты ' + JSON.stringify(r[1].hid));
r = await P('aa', '/a/pv', { fr: 0, cm: 2 }); ok(r[1].ok && r[1].pv.fr === 0 && r[1].pv.cm === 2, 'приватность сохранена');
r = await P('cc', '/a/profile', { id: H('aa') }); ok(r[1].fr && r[1].fr.length === 2 && r[1].hid.cm && !r[1].hid.fr, 'друзья видны всем, комментарии никому');
r = await P('cc', '/a/pfc', { to: H('aa'), t: 'привет' }); ok(r[1].err, 'комментарии закрыты: ' + r[1].err);
await P('aa', '/a/pv', { cm: 1 });
r = await P('cc', '/a/pfc', { to: H('aa'), t: 'Хороший напарник' }); ok(r[1].ok, 'друг оставил комментарий');
r = await P('cc', '/a/pfc', { to: H('aa'), t: 'ещё' }); ok(r[1].err, 'не чаще 10 с: ' + r[1].err);
r = await P('cc', '/a/pfc', { to: H('bb'), t: 'спам' }); ok(r[1].err, 'не друг не может: ' + r[1].err);
r = await P('aa', '/a/profile', {}); ok(r[1].cm.length === 1 && r[1].cm[0].nick === 'user_3' && r[1].cm[0].del === 1, 'комментарий виден, владелец может удалить');
r = await P('aa', '/a/pfc', { a: 'del', id: r[1].cm[0].id }); ok(r[1].ok === 1, 'удалён владельцем');
r = await P('aa', '/a/pbg', { a: 'set', k: 'valley' }); ok(r[0] === 400, 'фон не выдан - нельзя');
let [s1, , html] = await go('/stats/pbg', { method: 'POST', headers: { 'content-type': 'application/json' }, body: JSON.stringify({ acc: H('aa'), k: 'valley', v: 1 }) }); ok(JSON.parse(html).ok, 'админ выдал фон');
r = await P('aa', '/a/pbg', { a: 'list' }); ok(r[1].list.find(x => x.k === 'valley').own === 1, 'фон в списке открыт');
r = await P('aa', '/a/pbg', { a: 'set', k: 'valley' }); ok(r[1].ok, 'фон поставлен');
r = await P('cc', '/a/profile', { id: H('aa') }); ok(r[1].pbg === 'valley' && /bn\/valley\.jpg\?v=2/.test(r[1].pbgUrl), 'фон виден другим');
[s1, , html] = await go('/stats/pbg', { method: 'POST', headers: { 'content-type': 'application/json' }, body: JSON.stringify({ acc: H('aa'), k: 'valley', v: 0 }) });
r = await P('cc', '/a/profile', { id: H('aa') }); ok(!r[1].pbg, 'забранный фон снят');
[s1, , html] = await go('/stats/awards?q=user'); ok(s1 === 200 && html.includes('user_1') && html.includes('Найти'), 'страница наград: поиск ' + s1);
[s1, , html] = await go('/stats/awards?q=user_1'); ok(s1 === 200 && html.includes('awInit(') && html.includes('/lockstep/th/bd/beta.webp') && html.includes('/lockstep/th/pg/'), 'панель наград ' + s1);
{ const m = new Map(['img/fr/crown.png', 'img/bd/beta.png', 'img/bn/valley.jpg', 'img/bn/dam.jpg', 'img/bn/speranza.jpg'].map(k => [k, new Uint8Array(200000).buffer])); env.REL = { get: async k => m.has(k) ? { arrayBuffer: async () => m.get(k) } : null, put: async () => {}, list: async () => ({ objects: [], truncated: false }) }; } let rr = await W.fetch(rq('/lockstep/bd/beta.png'), env); ok(rr.status === 200 && rr.headers.get('content-type') === 'image/png', 'картинка значка');
// cw: кто может оставлять комментарии
r = await P('bb', '/a/pv', { cw: 0 }); ok(r[1].pv.cw === 0, 'cw = все');
r = await P('cc', '/a/profile', { id: H('bb') }); ok(r[1].cmCan === 1, 'не друг может писать при cw=0');
r = await P('cc', '/a/pfc', { to: H('bb'), t: 'привет от не друга' }); ok(r[1].ok, 'не друг оставил комментарий при cw=0');
r = await P('bb', '/a/pv', { cw: 2 }); r = await P('aa', '/a/pfc', { to: H('bb'), t: 'друг' }); ok(r[1].err, 'cw=2 - даже друг не может: ' + r[1].err);
{ const rr = await W.fetch(rq('/lockstep/bn/valley.jpg'), env); ok(rr.status === 200 && rr.headers.get('content-type') === 'image/jpeg' && (await rr.arrayBuffer()).byteLength > 100000, 'картинка нового фона'); }
{ const r2 = await P('aa', '/a/pbg', { a: 'list' }); ok(r2[1].list.length === 16 && !r2[1].list.find(x => x.k === 'dam'), 'старые фоны убраны, новых 16'); }
