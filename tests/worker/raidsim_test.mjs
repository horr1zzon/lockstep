import { DatabaseSync } from 'node:sqlite';
import crypto from 'node:crypto';
const sq = new DatabaseSync(':memory:');
const conv = v => v === undefined ? null : v;
function stmt(sql, args = []) { return { sql, bind: (...a) => stmt(sql, a.map(conv)), first: async () => { const r = sq.prepare(sql).get(...args); return r ? { ...r } : null; }, all: async () => ({ results: sq.prepare(sql).all(...args).map(r => ({ ...r })) }), run: async () => { sq.prepare(sql).run(...args); return {}; } }; }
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
const ok = (c, m) => console.log((c ? 'OK  ' : 'FAIL') + ' ' + m);
// 26.12: сравнение рейда по похожим знакам (raid2) и исправление кода без сброса времени (rprev)
const X = c => c.repeat(64);
const S = async (u, body) => (await (await W.fetch(rq('/a/hb', { method: 'POST', headers: { authorization: 'Bearer ' + tok[u], 'content-type': 'application/json' }, body: JSON.stringify({ game: 1, v: '2.9.1', ...body }) }), env)).json());
const sameOf = (h, u) => (h.friends.find(f => f.id === H(u)) || {}).same;
const row = u => sq.prepare('SELECT raid, raid2, raid_at FROM acc WHERE id = ?').get(H(u));
const raids = u => sq.prepare('SELECT raid, end FROM acc_raids WHERE acc = ? ORDER BY start').all(H(u));
let h;
await S('aa', { loc: 2, raid: X('a'), raid2: X('1') }); h = await S('bb', { loc: 2, raid: X('b'), raid2: X('1') });
ok(sameOf(h, 'aa') === 1, 'коды прочитаны по-разному, похожие знаки совпали - в одном рейде');
h = await S('aa', { loc: 2, raid: X('a'), raid2: X('1') }); ok(sameOf(h, 'bb') === 1, 'и с другой стороны');
h = await S('bb', { loc: 0, raid: '' }); ok(sameOf(h, 'aa') === 1 && row('bb').raid2 === X('1'), 'код на секунду пропал - держится');
h = await S('bb', { loc: 2, raid: X('b'), raid2: X('2') }); ok(sameOf(h, 'aa') === 0, 'другой рейд - не в одном');
h = await S('cc', { loc: 2, raid: X('a') }); ok(sameOf(h, 'aa') === 1, 'старая версия без raid2, код тот же - в одном');
h = await S('cc', { loc: 2, raid: X('b') }); ok(sameOf(h, 'aa') === 0 && row('cc').raid2 === null, 'старая версия, код другой - не в одном');
h = await S('dd', { loc: 2, raid: X('c') }); h = await S('aa', { loc: 2, raid: X('d') }); ok(sameOf(h, 'dd') === 0, 'две старые версии, разные коды, raid2 нет - не в одном');
sq.prepare('UPDATE acc SET raid_at = raid_at - 600000 WHERE id = ?').run(H('bb')); const at = row('bb').raid_at, n = raids('bb').length;
await S('bb', { loc: 2, raid: X('e'), raid2: X('3'), rprev: X('b') });
ok(row('bb').raid === X('e') && row('bb').raid_at === at, 'код исправлен - время рейда прежнее');
ok(raids('bb').length === n && raids('bb').at(-1).raid === X('e') && raids('bb').at(-1).end === null, 'запись о рейде та же, код в ней новый');
await S('bb', { loc: 2, raid: X('e'), raid2: X('3'), rprev: X('b') }); ok(raids('bb').length === n && row('bb').raid_at === at, 'повторный сигнал ничего не меняет');
h = await S('cc', { loc: 2, raid: X('e') }); ok(sameOf(h, 'bb') === 1, 'после исправления сошлись и со старой версией');
await S('bb', { loc: 2, raid: X('f'), raid2: X('4'), rprev: X('9') }); ok(raids('bb').length === n + 1 && row('bb').raid_at > at, 'чужой rprev - обычный новый рейд');
