import { DatabaseSync } from 'node:sqlite';
import crypto from 'node:crypto';
const sq = new DatabaseSync(':memory:');
const conv = v => v === undefined ? null : v;
function stmt(sql, args = []) { return { sql, bind: (...a) => stmt(sql, a.map(conv)), first: async () => { const r = sq.prepare(sql).get(...args); return r ? { ...r } : null; }, all: async () => ({ results: sq.prepare(sql).all(...args).map(r => ({ ...r })) }), run: async () => { const x = sq.prepare(sql).run(...args); return { meta: { changes: Number(x.changes), last_row_id: Number(x.lastInsertRowid) } }; } }; }
const DB = { prepare: s => stmt(s), batch: async st => { const o = []; for (const x of st) { if (/^\s*SELECT/i.test(x.sql)) o.push(await x.all()); else { await x.run(); o.push({ results: [] }); } } return o; } };
const env = { DB, ADMIN_KEY: 'k' };
const W = (await import('./w.mjs')).default;
const rq = (p, opt = {}) => { const r = new Request('https://api.test' + p, opt); Object.defineProperty(r, 'cf', { value: {} }); return r; };
await W.fetch(rq('/a/me'), env); await W.fetch(rq('/stats/login'), env);
const now = Date.now(), H = s => s.padEnd(32, '0'), tok = {};
const U = ['aa', 'bb', 'cc', 'dd', 'ee'];
for (const [i, u] of U.entries()) {
  sq.prepare(`INSERT INTO acc (id, nick, nick_lc, created, seen, device, uid) VALUES (?,?,?,?,?,?,?)`).run(H(u), ['Morgan', 'vxn', 'horr', 'Lira', 'Off'][i], u, now, u === 'ee' ? now - 3600000 : now, H(u + 'd'), H(u + 'i'));
  const t = crypto.randomBytes(32).toString('hex'); tok[u] = t;
  sq.prepare(`INSERT INTO acc_sessions (th, acc, created, last) VALUES (?,?,?,?)`).run(crypto.createHash('sha256').update(t).digest('hex'), H(u), now, now);
}
for (const [a, b] of [['aa', 'bb'], ['aa', 'cc'], ['aa', 'dd'], ['aa', 'ee'], ['bb', 'cc']]) sq.prepare(`INSERT INTO acc_friends (a, b, status) VALUES (?,?,1)`).run(H(a), H(b));
const P = async (u, p, body) => { const r = await W.fetch(rq(p, { method: 'POST', headers: { authorization: 'Bearer ' + tok[u], 'content-type': 'application/json' }, body: JSON.stringify(body) }), env); return [r.status, await r.json().catch(() => null)]; };
const HB = async u => (await P(u, '/a/hb', { game: 0, v: '2.9.4' }))[1];
const ok = (c, m) => console.log((c ? 'OK  ' : 'FAIL') + ' ' + m);

const L = async u => (await P(u, '/a/notif', { a: 'list' }))[1].items;
let r, it;
// 1. заявку приняли
await P('dd', '/a/friends', { act: 'add', id: H('cc') });
await P('cc', '/a/friends', { act: 'accept', id: H('dd') });
it = (await L('dd'))[0]; ok(it && it.kind === 'fa' && it.n === 'horr', 'автору заявки - «принял» ' + JSON.stringify(it));
// встречная заявка
await P('ee', '/a/friends', { act: 'add', id: H('bb') });
await P('bb', '/a/friends', { act: 'add', id: H('ee') });
it = (await L('ee'))[0]; ok(it && it.kind === 'fa' && it.n === 'vxn', 'встречная заявка - тоже «принял» ' + JSON.stringify(it));
// 2. комментарий и ответ
r = await P('bb', '/a/pfc', { to: H('aa'), t: 'привет из профиля' }); ok(r[1].ok, 'комментарий');
it = (await L('aa'))[0]; ok(it && it.kind === 'cm' && it.n === 'vxn' && it.t === 'привет из профиля', 'владельцу - «новый комментарий» ' + JSON.stringify(it));
const cid = r[1].id;
sq.prepare(`UPDATE pf_cm SET at = at - 20000`).run();
r = await P('cc', '/a/pfc', { to: H('aa'), t: '@vxn согласен', re: cid }); ok(r[1].ok, 'ответ');
it = (await L('bb'))[0]; ok(it && it.kind === 'cr' && it.n === 'horr' && it.pn === 'Morgan' && it.p === H('aa'), 'автору - «ответил(а) вам» ' + JSON.stringify(it));
it = (await L('aa'))[0]; ok(it && it.kind === 'cm' && it.n === 'horr', 'владельцу тоже «новый комментарий»');
r = await P('aa', '/a/pfc', { to: H('aa'), t: 'спасибо', re: cid }); 
it = (await L('bb'))[0]; ok(it.kind === 'cr' && it.n === 'Morgan', 'ответ владельца в своём профиле - автору');
const nAa = (await L('aa')).length;
sq.prepare(`UPDATE pf_cm SET at = at - 20000`).run();
r = await P('bb', '/a/pfc', { to: H('aa'), t: 'ещё', re: (await P('aa','/a/profile',{id:H('aa')}))[1]?.cm?.[0]?.id }); 
// 3. пропущенные сообщения: ee не в сети
await P('aa', '/a/dm', { a: 'send', peer: H('ee'), txt: 'раз' });
sq.prepare(`UPDATE dm SET at = at - 5000`).run();
await P('aa', '/a/dm', { a: 'send', peer: H('ee'), txt: 'два' });
let li = await L('ee'); it = li.filter(x => x.kind === 'dm');
ok(it.length === 1 && it[0].c === 2 && it[0].t === 'два' && it[0].n === 'Morgan', 'офлайн - одна строка, 2 сообщения ' + JSON.stringify(it));
const nn0 = sq.prepare(`SELECT nn FROM acc WHERE id = ?`).get(H('ee')).nn;
await P('aa', '/a/dm', { a: 'send', peer: H('bb'), txt: 'в сети' });
ok(!(await L('bb')).some(x => x.kind === 'dm'), 'в сети - без строки');
await P('ee', '/a/dm', { a: 'hist', peer: H('aa') });
li = await L('ee'); ok(li.find(x => x.kind === 'dm').rd === 1 && sq.prepare(`SELECT nn FROM acc WHERE id = ?`).get(H('ee')).nn === nn0 - 1, 'открыл чат - прочитано, счётчик меньше');
// 4. обратная связь и 5. жалоба
const b32 = s => { const a = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ234567'; let bits = 0, v = 0, o = []; for (const ch of s) { v = (v << 5) | a.indexOf(ch); bits += 5; if (bits >= 8) { o.push((v >>> (bits - 8)) & 255); bits -= 8; } } return Buffer.from(o); };
const totp = sec => { const st = Math.floor(Date.now() / 30000), m = Buffer.alloc(8); m.writeUInt32BE(st, 4); const h = crypto.createHmac('sha1', b32(sec)).update(m).digest(), o = h[19] & 15; return String(((h.readUInt32BE(o) & 0x7fffffff) % 1e6)).padStart(6, '0'); };
let jar = '';
const R2 = (path, opt = {}) => { const r = new Request('https://api.test' + path, { redirect: 'manual', ...opt, headers: { 'cf-connecting-ip': '5.6.7.8', 'user-agent': 'Mozilla/5.0', origin: 'https://api.test', cookie: jar, ...(opt.headers || {}) } }); Object.defineProperty(r, 'cf', { value: { country: 'KZ' } }); return r; };
const go = async (path, opt) => { const r = await W.fetch(R2(path, opt), env); const sc = r.headers.get('set-cookie'); if (sc) jar = sc.split(';')[0]; return [r.status, await r.text()]; };
const form = o => ({ method: 'POST', body: new URLSearchParams(o) });
let [, tt] = await go('/stats/login', form({ step: 'setup', key: 'k', login: 'horr1zzon', pw: 'secretpass1', pw2: 'secretpass1' }));
const sec = tt.match(/secret=([A-Z2-7]+)/)[1], tk2 = tt.match(/name="tok" value="([0-9a-f]+)"/)[1];
await go('/stats/login', form({ step: 'enroll', tok: tk2, code: totp(sec) }));
const A = async (p, body) => (await go(p, { method: 'POST', headers: { 'content-type': 'application/json' }, body: JSON.stringify(body) }))[0];
sq.prepare(`INSERT INTO feedback (ts, uid, install, nick, subject, body) VALUES (?,?,?,?,?,?)`).run(now, H('ccd'), H('cci'), 'horr', 'Не работает чат', 'текст');
const rid = sq.prepare(`SELECT max(rowid) r FROM feedback`).get().r;
ok(await A('/stats/fb/act', { rid, a: 'done' }) === 200, 'админ: решено');
it = (await L('cc'))[0]; ok(it && it.kind === 'fb' && it.k === 'done' && it.s === 'Не работает чат', 'автору - «решено» ' + JSON.stringify(it));
sq.prepare(`INSERT INTO reports (at, frm, to_acc, cat, subj, status) VALUES (?,?,?,?,?,0)`).run(now, H('dd'), H('bb'), 1, 'x');
const rpid = sq.prepare(`SELECT max(id) r FROM reports`).get().r;
ok(await A('/stats/reports', { id: rpid, a: 'done' }) === 200, 'админ: жалоба рассмотрена');
it = (await L('dd'))[0]; ok(it && it.kind === 'rp' && it.n === 'vxn', 'автору жалобы - «рассмотрена» ' + JSON.stringify(it));
