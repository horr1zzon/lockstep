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
// «в одном рейде» с выдержкой (15.12): короткий сбой - держится, Сперанца - сразу пропадает
const RH = 'a'.repeat(64), RH2 = 'b'.repeat(64);
const S = async (u, body) => (await (await W.fetch(rq('/a/hb', { method: 'POST', headers: { authorization: 'Bearer ' + tok[u], 'content-type': 'application/json' }, body: JSON.stringify({ game: 1, v: '2.9.1', ...body }) }), env)).json());
const sameOf = (h, u) => (h.friends.find(f => f.id === H(u)) || {}).same;
await S('aa', { loc: 2, raid: RH }); let h = await S('bb', { loc: 2, raid: RH });
ok(sameOf(h, 'aa') === 1, 'оба в рейде с одним кодом - в одном рейде');
h = await S('bb', { loc: 0, raid: '' }); ok(sameOf(h, 'aa') === 1, 'у меня на секунду пропал код (loc 0) - держится');
h = await S('aa', { loc: 0, raid: '' }); h = await S('bb', { loc: 2, raid: RH }); ok(sameOf(h, 'aa') === 1, 'у друга пропал код - держится');
sq.prepare('UPDATE acc SET rs_at = rs_at - 70000 WHERE id = ?').run(H('aa'));
h = await S('bb', { loc: 2, raid: RH }); ok(sameOf(h, 'aa') === 0, 'друг больше минуты без подтверждения - пропал');
await S('aa', { loc: 2, raid: RH }); h = await S('bb', { loc: 2, raid: RH }); ok(sameOf(h, 'aa') === 1, 'снова подтвердил - в одном рейде');
await S('aa', { loc: 1, raid: '' }); h = await S('bb', { loc: 2, raid: RH }); ok(sameOf(h, 'aa') === 0, 'друг в Сперанце - пропадает сразу');
await S('aa', { loc: 2, raid: RH }); h = await S('bb', { loc: 2, raid: RH }); ok(sameOf(h, 'aa') === 1, 'вернулся в рейд с тем же кодом - снова');
h = await S('bb', { loc: 1, raid: '' }); ok(sameOf(h, 'aa') === 0, 'я в Сперанце - пропадает сразу');
await S('bb', { loc: 2, raid: RH }); await S('aa', { loc: 2, raid: RH2 }); h = await S('bb', { loc: 2, raid: RH }); ok(sameOf(h, 'aa') === 0, 'другой код - не в одном рейде');
