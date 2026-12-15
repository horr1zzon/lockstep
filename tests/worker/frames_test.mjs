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
sq.prepare(`INSERT INTO acc_friends (a, b, status) VALUES (?,?,1)`).run(H('aa'), H('cc'));
// рамки аватара (13.12): выдаёт только админ
const J = o => ({ method: 'POST', headers: { 'content-type': 'application/json' }, body: JSON.stringify(o) });
let r = await P('aa', '/a/frame', { a: 'list' }); ok(r[1].list.length === 14 && r[1].list.every(x => !x.own) && r[1].sel === '', 'список рамок, ничего не открыто');
r = await P('aa', '/a/frame', { a: 'set', k: 'crown' }); ok(r[0] === 400, 'не выдана - нельзя: ' + r[1].err);
let [s1, , html] = await go('/stats/frame', J({ acc: H('aa'), k: 'crown', v: 1 })); ok(JSON.parse(html).ok, 'админ выдал рамку');
[s1, , html] = await go('/stats/frame', J({ acc: H('aa'), k: 'nope', v: 1 })); ok(JSON.parse(html).err, 'нет такой рамки');
r = await P('aa', '/a/frame', { a: 'set', k: 'crown' }); ok(r[1].ok && /fr\/crown\.png/.test(r[1].url), 'рамка поставлена');
r = await P('bb', '/a/profile', { id: H('aa') }); ok(r[1].fm === 'crown' && /lockstep\/fr\/crown\.png/.test(r[1].fmUrl), 'рамка видна другим');
r = await P('aa', '/a/frame', { a: 'list' }); ok(r[1].sel === 'crown' && r[1].list.find(x => x.k === 'crown').own === 1, 'выбрана в списке');
[s1, , html] = await go('/stats/awards?q=user_1'); ok(s1 === 200 && html.includes('awInit(') && html.includes('/lockstep/th/fr/crown.webp?v=2') && html.includes('&quot;t&quot;:&quot;fm&quot;'), 'плитки рамок в админке');
[s1, , html] = await go('/stats/frame', J({ acc: H('aa'), k: 'crown', v: 0 }));
r = await P('bb', '/a/profile', { id: H('aa') }); ok(!r[1].fm, 'забранная рамка снята');
{ const m = new Map(['img/fr/crown.png', 'img/bd/beta.png', 'img/bn/valley.jpg', 'img/bn/dam.jpg', 'img/bn/speranza.jpg'].map(k => [k, new Uint8Array(200000).buffer])); env.REL = { get: async k => m.has(k) ? { arrayBuffer: async () => m.get(k) } : null, put: async () => {}, list: async () => ({ objects: [], truncated: false }) }; } let rr = await W.fetch(rq('/lockstep/fr/crown.png'), env); ok(rr.status === 200 && rr.headers.get('content-type') === 'image/png' && (await rr.arrayBuffer()).byteLength > 50000, 'картинка рамки');
r = await P('aa', '/a/frame', { a: 'set', k: '' }); ok(r[1].ok, 'без рамки');
await go('/stats/frame', J({ acc: H('aa'), k: 'orbit', v: 1 })); await P('aa', '/a/frame', { a: 'set', k: 'orbit' });
r = await P('bb', '/a/hb', {}); ok(r[1].fmv === 2 && r[1].friends.find(x => x.nick === 'user_1').fm === 'orbit', 'рамка друга в списке друзей: ' + JSON.stringify(r[1].friends.map(x => x.fm)));
r = await P('aa', '/a/hb', {}); ok(r[1].fm === 'orbit', 'своя рамка в hb');
