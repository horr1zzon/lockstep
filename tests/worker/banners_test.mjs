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

const B = async (u, body) => (await W.fetch(rq('/a/banner', { method: 'POST', headers: { authorization: 'Bearer ' + tok[u], 'content-type': 'application/json' }, body: JSON.stringify(body) }), env)).json();
let r = await B('aa', { a: 'list' });
console.log(r.list.length === 20 && r.list.filter(x => x.own).length === 4 ? 'OK список: 20, открыто 4' : 'FAIL список ' + JSON.stringify(r).slice(0, 200));
r = await B('aa', { a: 'set', k: 'speranza' }); console.log(r.err ? 'OK бета без значка нельзя' : 'FAIL бета');
r = await B('aa', { a: 'set', k: 'dam' }); console.log(r.ok && r.url.includes('/lockstep/bn/dam.jpg') ? 'OK выбран dam' : 'FAIL set ' + JSON.stringify(r));
const pr = await (await W.fetch(rq('/a/profile', { method: 'POST', headers: { authorization: 'Bearer ' + tok['bb'], 'content-type': 'application/json' }, body: JSON.stringify({ id: H('aa') }) }), env)).json();
console.log('профиль чужой bn:', pr.bn, pr.err || '');
{ const jp = new Uint8Array([0xff, 0xd8, 0xff, 0xe0, 1, 2]); env.REL = { get: async k => k === 'img/bn/dam.jpg' ? { arrayBuffer: async () => jp.buffer } : null, put: async () => {}, list: async () => ({ objects: [], truncated: false }) }; }
const im = await W.fetch(rq('/lockstep/bn/dam.jpg'), env);
const buf = new Uint8Array(await im.arrayBuffer());
console.log(im.status === 200 && buf[0] === 0xff && buf[1] === 0xd8 ? 'OK картинка ' + buf.length : 'FAIL картинка ' + im.status);
sq.prepare(`INSERT INTO acc_badges (acc, badge, at) VALUES (?,?,?)`).run(H('aa'), 'beta', now);
r = await B('aa', { a: 'set', k: 'speranza' }); console.log(r.ok ? 'OK бета со значком' : 'FAIL ' + JSON.stringify(r));
