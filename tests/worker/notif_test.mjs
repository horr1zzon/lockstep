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
const P = async (u, p, body) => { const r = await W.fetch(rq(p, { method: 'POST', headers: { authorization: 'Bearer ' + tok[u], 'content-type': 'application/json' }, body: JSON.stringify(body) }), env); return [r.status, await r.json().catch(() => null)]; };
const HB = async u => (await P(u, '/a/hb', { game: 0, v: '2.9.4' }))[1];
const ok = (c, m) => console.log((c ? 'OK  ' : 'FAIL') + ' ' + m);
// вход в админку для выдачи
const login = await W.fetch(rq('/stats/login', { method: 'POST', headers: { 'content-type': 'application/x-www-form-urlencoded' }, body: 'key=k&l=adm&p=Passw0rd!long&c=' }), env);
let jar = (login.headers.get('set-cookie') || '').split(';')[0];
let r, hb;
hb = await HB('aa'); ok(hb.nn === 0, 'в начале непрочитанных нет ' + hb.nn);
// заявка в друзья -> лента получателя
r = await P('dd', '/a/friends', { act: 'add', id: H('bb') }); ok(r[1].ok, 'заявка отправлена');
hb = await HB('bb'); ok(hb.nn === 1, 'у получателя 1 непрочитанное ' + hb.nn);
r = await P('bb', '/a/notif', { a: 'list' }); ok(r[1].items.length === 1 && r[1].items[0].kind === 'fr' && r[1].items[0].pend === 1 && r[1].items[0].n === 'Lira', 'в ленте заявка, ждёт ответа ' + JSON.stringify(r[1].items[0]));
await P('bb', '/a/friends', { act: 'accept', id: H('dd') });
r = await P('bb', '/a/notif', { a: 'list' }); ok(r[1].items[0].pend === 0, 'после принятия pend = 0');
r = await P('bb', '/a/notif', { a: 'read' }); hb = await HB('bb'); ok(hb.nn === 0, 'прочитано - 0');
// награды пачкой (напрямую в базе через awAfter не достать - выдаём записями и проверяем /a/aw)
sq.prepare(`INSERT INTO acc_badges (acc, badge, at, nw) VALUES (?,?,?,1)`).run(H('aa'), 'dev', now - 1000);
sq.prepare(`INSERT INTO acc_badges (acc, badge, at, nw) VALUES (?,?,?,0)`).run(H('aa'), 'beta', now - 9000);
sq.prepare(`INSERT INTO acc_frames (acc, k, at, nw) VALUES (?,?,?,1)`).run(H('aa'), 'crown', now - 500);
r = await P('aa', '/a/aw', { a: 'list' });
const its = r[1].items; ok(its.length >= 4 && its[0].k === 'crown' && its[0].nw === 1, 'мои награды: сначала свежие ' + its.map(x => x.t + ':' + x.k + ':' + x.nw).join(','));
ok(its.some(x => x.t === 'bn' && x.via === 'beta'), 'баннеры бета-тестера в списке');
r = await P('aa', '/a/aw', { a: 'seen', its: [['fm', 'crown']] });
r = await P('aa', '/a/aw', { a: 'list' }); ok(r[1].items.find(x => x.k === 'crown').nw === 0 && r[1].items.find(x => x.k === 'dev').nw === 1, 'отмечена одна');
await P('aa', '/a/aw', { a: 'seenAll' });
r = await P('aa', '/a/aw', { a: 'list' }); ok(r[1].items.every(x => !x.nw), 'все просмотрены');
// приглашение в группу -> лента
await P('aa', '/a/grp', { a: 'create', name: 'Рейд' });
r = await P('aa', '/a/grp', { a: 'invite', to: H('cc') }); ok(r[0] === 200, 'пригласил ' + JSON.stringify(r[1]));
r = await P('cc', '/a/notif', { a: 'list' }); ok(r[1].items[0].kind === 'gi' && r[1].items[0].act === 1 && r[1].items[0].gn === 'Рейд', 'в ленте приглашение ' + JSON.stringify(r[1].items[0]));
