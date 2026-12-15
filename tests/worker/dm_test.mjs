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
const G = async (u, body) => { const r = await W.fetch(rq('/a/grp', { method: 'POST', headers: { authorization: 'Bearer ' + tok[u], 'content-type': 'application/json' }, body: JSON.stringify(body) }), env); return [r.status, await r.json()]; };
const HB2 = async (u, gm, gr) => (await (await W.fetch(rq('/a/hb', { method: 'POST', headers: { authorization: 'Bearer ' + tok[u], 'content-type': 'application/json' }, body: JSON.stringify({ game: 1, loc: 1, v: '2.7.1', gm, gr }) }), env)).json());
const HB = async (u, gm = 0) => (await (await W.fetch(rq('/a/hb', { method: 'POST', headers: { authorization: 'Bearer ' + tok[u], 'content-type': 'application/json' }, body: JSON.stringify({ game: 1, loc: 1, v: '2.7.0', gm }) }), env)).json());
const D = async (u, body) => { const r = await W.fetch(rq('/a/dm', { method: 'POST', headers: { authorization: 'Bearer ' + tok[u], 'content-type': 'application/json' }, body: JSON.stringify(body) }), env); return [r.status, await r.json()]; };
const HBX = async (u, ex = {}) => (await (await W.fetch(rq('/a/hb', { method: 'POST', headers: { authorization: 'Bearer ' + tok[u], 'content-type': 'application/json' }, body: JSON.stringify({ game: 1, loc: 1, v: '2.7.6', gf: 1, ig: 1, gv: 0, dmv: 1, ...ex }) }), env)).json());
const ok = (c, m) => console.log((c ? 'OK  ' : 'FAIL') + ' ' + m);
let r, hb;
// переписка
r = await D('aa', { a: 'send', peer: H('bb'), txt: 'привет' }); ok(r[0] === 200 && r[1].id, 'сообщение отправлено');
r = await D('aa', { a: 'send', peer: H('bb'), txt: 'ещё' }); ok(r[0] === 429, 'не чаще 0,4 с');
r = await D('dd', { a: 'send', peer: H('bb'), txt: 'x' }); ok(r[0] === 403, 'не другу нельзя');
r = await D('aa', { a: 'send', peer: H('bb'), txt: 'x'.repeat(301) }); ok(r[0] === 400, 'длиннее 300 нельзя');
hb = await HBX('bb'); ok(hb.dmu && hb.dmu[0].p === H('aa') && hb.dmu[0].n === 1, 'у получателя 1 непрочитанное');
hb = await HBX('bb', { dp: H('aa'), dl: 0, dpa: 0 }); ok(hb.dm && hb.dm.msgs.length === 1 && hb.dmu && hb.dmu[0].n === 1, 'чат свёрнут или под окном: сообщение пришло, но не прочитано (уведомление)');
{ const last = Math.max(...hb.dm.msgs.map(m => m.id)); const h3 = await HBX('bb', { dp: H('aa'), dl: last, dpa: 1 }); ok(!(h3.dmu || []).some(x => x.p === H('aa')), 'чат снова перед глазами, новых нет - всё равно прочитано (вторая галочка)'); }
hb = await HBX('bb', { dp: H('aa'), dl: 0 }); ok(hb.dm && hb.dm.msgs.length === 1 && hb.dm.msgs[0].txt === 'привет' && !(hb.dmu || []).length, 'открытый чат получил сообщение, непрочитанное снято');
r = await D('bb', { a: 'hist', peer: H('aa') }); ok(r[1].msgs.length === 1 && r[1].msgs[0].me === 0, 'история');
hb = await HBX('aa'); ok(!(hb.dmu || []).length, 'у отправителя непрочитанного нет');
// приглашение в рейде
r = await W.fetch(rq('/a/hb', { method: 'POST', headers: { authorization: 'Bearer ' + tok.bb, 'content-type': 'application/json' }, body: JSON.stringify({ game: 1, loc: 2, v: '2.7.6', gf: 1, ig: 1, dmv: 1 }) }), env);
r = await (await W.fetch(rq('/a/grp', { method: 'POST', headers: { authorization: 'Bearer ' + tok.aa, 'content-type': 'application/json' }, body: JSON.stringify({ a: 'create', name: 'Вечер' }) }), env)).json();
r = await (await W.fetch(rq('/a/grp', { method: 'POST', headers: { authorization: 'Bearer ' + tok.aa, 'content-type': 'application/json' }, body: JSON.stringify({ a: 'invite', to: H('bb') }) }), env)).json();
ok(r.ok && r.raid === 1, 'друг в рейде: приглашение ушло в чат');
hb = await HBX('bb', { loc: 2 }); ok(!(hb.ginv && hb.ginv.length) && hb.dmu && hb.dmu[0].i === 1, 'окна нет, в списке метка приглашения');
r = await D('bb', { a: 'hist', peer: H('aa') }); const im = r[1].msgs.find(m => m.k === 1); ok(im && im.gn === 'Вечер' && im.g === 1, 'в чате приглашение «Вечер», можно вступить');
r = await D('bb', { a: 'join', id: im.id }); ok(r[0] === 200, 'вступил по пропущенному приглашению');
r = await D('bb', { a: 'hist', peer: H('aa') }); ok(r[1].msgs.find(m => m.k === 1).g === 2, 'теперь «уже в группе»');
// недоставленное приглашение, а человек зашёл в рейд
r = await (await W.fetch(rq('/a/grp', { method: 'POST', headers: { authorization: 'Bearer ' + tok.aa, 'content-type': 'application/json' }, body: JSON.stringify({ a: 'invite', to: H('cc') }) }), env)).json();
ok(r.ok && !r.raid, 'horr не в рейде: обычное приглашение');
hb = await HBX('cc', { loc: 2 }); ok(!(hb.ginv && hb.ginv.length) && hb.dmu && hb.dmu.some(x => x.i === 1), 'зашёл в рейд до доставки: приглашение в чат');
// офлайн больше 20 минут
sq.prepare(`UPDATE acc SET seen = ? WHERE id = ?`).run(now - 21 * 60000, H('aa'));
await W.scheduled({}, env, { waitUntil: p => p });
await new Promise(r => setTimeout(r, 50));
const g = sq.prepare(`SELECT g.leader, (SELECT COUNT(*) FROM grp_mem m WHERE m.gid = g.id) n FROM grp g`).get();
ok(!g, 'лидер ушёл, остался 1 — группа расформирована');
// три человека: лидер пропал, лидерство переходит
sq.prepare(`UPDATE acc SET seen = ? WHERE id = ?`).run(Date.now(), H('aa'));
const GG = async (u, body) => (await (await W.fetch(rq('/a/grp', { method: 'POST', headers: { authorization: 'Bearer ' + tok[u], 'content-type': 'application/json' }, body: JSON.stringify(body) }), env)).json());
await GG('aa', { a: 'create', name: 'Трио' }); const code = sq.prepare(`SELECT code FROM grp`).get().code;
await GG('bb', { a: 'join', code }); await GG('cc', { a: 'join', code });
sq.prepare(`UPDATE acc SET seen = ? WHERE id = ?`).run(now - 25 * 60000, H('aa'));
await W.scheduled({}, env, { waitUntil: p => p }); await new Promise(r => setTimeout(r, 50));
const g2 = sq.prepare(`SELECT leader, (SELECT COUNT(*) FROM grp_mem m WHERE m.gid = grp.id) n FROM grp`).get();
ok(g2 && g2.n === 2 && [H('bb'), H('cc')].includes(g2.leader), 'лидер не в сети: остались 2, лидер — один из них');
const sys = sq.prepare(`SELECT txt FROM grp_msg WHERE sys = 1 ORDER BY id DESC LIMIT 2`).all().map(x => x.txt);
ok(sys.some(t => t.includes('не в сети больше 20 минут')) && sys.some(t => t.startsWith('Лидер теперь')), 'системные сообщения: ' + sys.join(' | '));

// приглашение живёт 5 минут; не ответил - карточка в чате (устарела); отмена
sq.prepare(`UPDATE acc SET seen = ? WHERE id IN (?, ?, ?)`).run(Date.now(), H('aa'), H('bb'), H('cc'));
await GG('bb', { a: 'leave' }); await GG('cc', { a: 'leave' }); await GG('aa', { a: 'leave' });
await GG('aa', { a: 'create', name: 'Пять' });
r = await GG('aa', { a: 'invite', to: H('dd') }); ok(r.ok && !r.raid, 'приглашение Lira (обычное)');
hb = await HBX('dd'); ok(hb.ginv && hb.ginv[0].exp - hb.ginv[0].now > 290000, 'окно живёт 5 минут: ' + Math.round((hb.ginv[0].exp - hb.ginv[0].now) / 1000) + ' с');
hb = await HBX('aa'); ok(hb.grp.pinv && hb.grp.pinv.includes(H('dd')), 'лидер видит, что приглашение отправлено');
r = await GG('aa', { a: 'uninvite', to: H('dd') }); hb = await HBX('dd'); ok(!(hb.ginv && hb.ginv.length), 'отменено: окна у друга больше нет');
hb = await HBX('aa'); ok(!(hb.grp.pinv || []).length, 'плюсик снова активен');
sq.prepare(`UPDATE grp_inv SET at = at - 6000`).run();
r = await GG('aa', { a: 'invite', to: H('dd') });
sq.prepare(`UPDATE grp_inv SET exp = ?, at = ? WHERE to_acc = ?`).run(Date.now() - 1, Date.now() - 301000, H("dd"));
hb = await HBX('dd'); ok(!(hb.ginv && hb.ginv.length) && hb.dmu && hb.dmu.some(x => x.p === H('aa') && x.i === 1), 'не ответил за 5 минут - приглашение в чате');
r = await D('dd', { a: 'hist', peer: H('aa') }); const om = r[1].msgs.find(m => m.k === 1); ok(om && om.g === 4, 'карточка устарела');
r = await D('dd', { a: 'join', id: om.id }); ok(r[0] === 410 && r[1].err === 'Приглашение устарело', 'вступить нельзя: ' + r[1].err);
// в рейде - в чат сразу, отмена делает карточку отозванной
await W.fetch(rq('/a/hb', { method: 'POST', headers: { authorization: 'Bearer ' + tok.bb, 'content-type': 'application/json' }, body: JSON.stringify({ game: 1, loc: 2, v: '2.7.6', gf: 1, ig: 1, dmv: 1 }) }), env);
r = await GG('aa', { a: 'invite', to: H('bb') }); ok(r.raid === 1, 'vxn в рейде: в чат');
r = await GG('aa', { a: 'uninvite', to: H('bb') });
r = await D('bb', { a: 'hist', peer: H('aa') }); const rv = r[1].msgs.filter(m => m.k === 1).pop(); ok(rv.g === 5, 'отменённое в рейде - «отозвано»');
r = await D('bb', { a: 'join', id: rv.id }); ok(r[0] === 410 && r[1].err === 'Приглашение отменено', 'вступить нельзя: ' + r[1].err);
