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
// фильтр снимков кода по разрешению и причине (14.12)
await go('/stats/ocr');  // создаст таблицы
const now = Date.now();
sq.prepare(`INSERT INTO acc (id, nick, nick_lc, created, seen, num) VALUES (?,?,?,?,?,?)`).run('a'.padEnd(32, '0'), 'user_1', 'user_1', now, now, 1);
const ins = (gw, gh, why, txt) => sq.prepare(`INSERT INTO ocr_shots (acc, at, fid, why, txt, gw, gh) VALUES (?,?,?,?,?,?,?)`).run('a'.padEnd(32, '0'), now, 'f'.repeat(32), why, txt, gw, gh);
ins(1920, 1080, 'new', 'p1111-aaaaa-bbbbb'); ins(1440, 1080, 'fail', 'p2222-ccccc-ddddd'); ins(1366, 768, 'new', 'p3333-eeeee-fffff'); ins(1440, 1080, 'new', 'p4444-ggggg-hhhhh');
let [s, , h] = await go('/stats/ocr');
ok(s === 200 && h.includes('1440x1080 (2)') && h.includes('Не 16:9'), 'страница и список разрешений');
[, , h] = await go('/stats/ocr?res=n169');
ok(h.includes('p2222') && h.includes('p4444') && !h.includes('p1111') && !h.includes('p3333'), 'не 16:9 (1366x768 считается 16:9)');
[, , h] = await go('/stats/ocr?res=169');
ok(h.includes('p1111') && h.includes('p3333') && !h.includes('p2222'), 'только 16:9');
[, , h] = await go('/stats/ocr?res=1440x1080&why=fail');
ok(h.includes('p2222') && !h.includes('p4444'), 'разрешение + причина');
ok(h.includes('tar?a=0&res=1440x1080&why=fail'), 'архив с тем же фильтром');
