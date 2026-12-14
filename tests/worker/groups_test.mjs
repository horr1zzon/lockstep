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
const ok = (c, m) => console.log((c ? 'OK  ' : 'FAIL') + ' ' + m);
let r;
r = await G('aa', { a: 'create', name: 'Очень длинное название группы', inv: 0 }); ok(r[0] === 400, 'длинное название отклонено');
r = await G('aa', { a: 'create', name: 'Трио #1', inv: 0, chat: 1, ready: 0, max: 3 }); ok(r[0] === 200, 'группа создана');
r = await G('aa', { a: 'create', name: 'Вторая' }); ok(r[0] === 409, 'вторую группу не создать');
r = await G('aa', { a: 'invite', to: H('ee') }); ok(r[0] === 409 && r[1].err === 'Не в сети', 'оффлайн нельзя: ' + r[1].err);
r = await G('aa', { a: 'invite', to: H('bb') }); ok(r[0] === 200, 'приглашение vxn');
r = await G('aa', { a: 'invite', to: H('bb') }); ok(r[0] === 429, 'повтор раньше 5 с');
const HBL = async (u) => (await (await W.fetch(rq('/a/hb', { method: 'POST', headers: { authorization: 'Bearer ' + tok[u], 'content-type': 'application/json' }, body: JSON.stringify({ game: 1, loc: 1, v: '2.8.8', ig: 0, gf: 0, gv: 0 }) }), env)).json());
let hb = await HBL('bb'); ok(hb.ginv && hb.ginv[0] && hb.ginv[0].name === 'Трио #1' && hb.ginv[0].from === 'Morgan', 'vxn видит приглашение в облегчённом сигнале');
{ const h2 = await HBL('bb'); ok(!h2.ginv, 'следующий облегчённый - снова без приглашений'); }
r = await G('bb', { a: 'answer', gid: hb.ginv[0].gid, ok: 0 }); hb = await HB('aa'); ok(hb.gnote && hb.gnote[0].includes('vxn отклонил'), 'лидеру: отклонил — ' + (hb.gnote || [])[0]);
sq.prepare("UPDATE grp_inv SET at = at - 6000").run();
r = await G('aa', { a: 'invite', to: H('bb') }); hb = await HB('bb'); r = await G('bb', { a: 'answer', gid: hb.ginv[0].gid, ok: 1 }); ok(r[0] === 200, 'vxn принял');
hb = await HB('aa'); ok(hb.grp && hb.grp.mem.length === 2 && hb.grp.mem[0].ld === 1, 'в группе 2, лидер Morgan');
r = await G('bb', { a: 'invite', to: H('cc') }); ok(r[0] === 403, 'участник не зовёт, если приглашает только лидер');
r = await G('aa', { a: 'set', inv: 1 }); r = await G('bb', { a: 'invite', to: H('cc') }); ok(r[0] === 200, 'после настройки «все участники» участник зовёт');
r = await G('cc', { a: 'noinv', to: H('aa'), v: 1 }); r = await G('aa', { a: 'canInvite', to: H('cc') }); ok(r[1].why === 'Запретил приглашать себя', 'запрет приглашать конкретному: ' + r[1].why);
hb = await HB('cc'); r = await G('cc', { a: 'answer', gid: hb.ginv[0].gid, ok: 1 }); ok(r[0] === 200, 'horr вступил (3 из 3)');
r = await G('aa', { a: 'invite', to: H('dd') }); ok(r[0] === 409 && r[1].err === 'Группа заполнена', 'лимит 3: ' + r[1].err);
r = await G('aa', { a: 'msg', txt: 'привет 👋' }); r = await G('bb', { a: 'msg', txt: 'x'.repeat(301) }); ok(r[0] === 400, 'длиннее 300 нельзя');
for (let i = 0; i < 5; i++) await G('bb', { a: 'msg', txt: 'спам ' + i }); r = await G('bb', { a: 'msg', txt: 'шестое' }); ok(r[0] === 429, '6-е за 10 с отклонено');
r = await G('aa', { a: 'set', chat: 0 }); r = await G('bb', { a: 'msg', txt: 'можно?' }); ok(r[0] === 403, 'закрытый чат: участник не пишет');
hb = await HB('cc'); const sys = hb.grp.msgs.filter(m => m.sys).map(m => m.txt); ok(sys.some(t => t.includes('Настройки изменены: чат: пишет только лидер')), 'системные: ' + sys.join(' | '));
r = await G('aa', { a: 'react', id: hb.grp.msgs.find(m => !m.sys).id, e: '👍' }); hb = await HB('bb'); ok(JSON.stringify(hb.grp.msgs).includes('👍'), 'реакция видна');
{ const last = Math.max(...hb.grp.msgs.map(m => m.id)), t0 = hb.grp.now; let h2 = await HB2('bb', last, t0); ok(!h2.grp.msgs.length, 'без изменений - пусто');
  await new Promise(r => setTimeout(r, 5)); await G('aa', { a: 'react', id: hb.grp.msgs.find(m => !m.sys).id, e: '🔥' }); h2 = await HB2('bb', last, t0); ok(JSON.stringify(h2.grp.msgs).includes('🔥'), 'новая реакция на старое сообщение пришла'); }
r = await G('aa', { a: 'cd', sec: 10 }); r = await G('aa', { a: 'cd', start: 1 }); ok(r[1].at - r[1].now >= 7000, 'старт: сначала ждём всех, предварительно через ' + (r[1].at - r[1].now) + ' мс');
{ const pre = r[1].at; hb = await HB('bb'); ok(hb.grp.cdAt === pre, 'vxn получил команду, horr ещё нет - время не назначено');
  hb = await HB('cc'); const fin = hb.grp.cdAt, d = fin - hb.grp.now; ok(fin < pre && d >= 1400 && d <= 1600, 'все получили - общий старт через ' + d + ' мс');
  hb = await HB('bb'); ok(hb.grp.cd === 10 && hb.grp.cdAt === fin, 'участник видит отсчёт 10 и тот же момент старта');
  hb = await HB('aa'); ok(hb.grp.cdAt === fin, 'у лидера тот же момент'); }
r = await G('aa', { a: 'view', v: 1 }); ok(r[1].at - Date.now() > 4300, 'переключение у участников через анимацию+1 с');
r = await G('aa', { a: 'set', ready: 1 }); r = await G('bb', { a: 'ready', v: 1 }); ok(r[0] === 409, 'режим по таймеру: без проверки «готов» нельзя');
r = await G('aa', { a: 'rcheck' }); r = await G('bb', { a: 'ready', v: 1 }); hb = await HB('aa'); ok(hb.grp.rc > 0 && hb.grp.mem.find(m => m.nick === 'vxn').rd === 1, 'проверка готовности: vxn готов');
r = await G('aa', { a: 'lead', to: H('bb') }); hb = await HB('cc'); ok(hb.grp.lead === H('bb'), 'лидерство передано vxn');
// приглашение в другую группу при уже состоящем
r = await G('dd', { a: 'create', name: 'Другая' }); sq.prepare(`INSERT INTO acc_friends (a, b, status) VALUES (?,?,1)`).run(H("dd"), H("cc"));
r = await G('dd', { a: 'invite', to: H('cc') }); hb = await HB('cc'); const gi = hb.ginv.find(x => x.name === 'Другая');
r = await G('cc', { a: 'answer', gid: gi.gid, ok: 1 }); ok(r[1].need === 'leave' && r[1].cur === 'Трио #1', 'просит подтвердить выход из текущей группы');
r = await G('cc', { a: 'answer', gid: gi.gid, ok: 1, leave: 1 }); hb = await HB('cc'); ok(hb.grp.name === 'Другая', 'перешёл в «Другая»');
hb = await HB('aa'); ok(hb.grp && hb.grp.mem.length === 2 && hb.grp.msgs.some(m => m.txt === 'horr покинул(а) группу'), 'в «Трио #1» осталось 2, системное сообщение');
r = await G('aa', { a: 'leave' }); hb = await HB('bb'); ok(!hb.grp && hb.gnote && hb.gnote[0].includes('остался один'), 'остался один — расформирована: ' + (hb.gnote || [])[0]);
r = await G('dd', { a: 'leave' }); hb = await HB('cc'); ok(!hb.grp && hb.gnote[0].includes('остался один'), 'лидер вышел, остался один — расформирована: ' + hb.gnote[0]);
r = await G('aa', { a: 'create', name: 'Код' }); const code = (await HB('aa')).grp.code; r = await G('dd', { a: 'join', code: code.toLowerCase() }); hb = await HB('aa'); ok(hb.grp.mem.length === 2, 'вход по коду ' + code);
// облегченный сигнал
{ const HL = async (u, o) => (await (await W.fetch(rq('/a/hb', { method: 'POST', headers: { authorization: 'Bearer ' + tok[u], 'content-type': 'application/json' }, body: JSON.stringify({ game: 1, loc: 1, v: '2.7.5', gm: 0, gr: 0, ...o }) }), env)).json());
  let h = await HL('aa', { ig: 1, gf: 1, gv: -1 }); const ver = h.grp.ver; ok(h.grp && h.grp.mem && h.gno, 'полный: участники и запреты');
  h = await HL('aa', { ig: 1, gf: 0, gv: ver }); ok(h.grp && !h.grp.mem && !h.gno, 'лёгкий, группа не менялась: без участников');
  h = await HL('aa', { ig: 1, gf: 0, gv: ver - 1 }); ok(h.grp && h.grp.mem, 'лёгкий, группа поменялась: участники есть');
  h = await HL('bb', { ig: 0, gf: 0, gv: -1 }); ok(!h.grp && !h.ginv && h.friends, 'не в группе, лёгкий: групповой части нет, друзья есть'); }
console.log('таблицы:', sq.prepare("select count(*) n from grp").get().n, 'групп');
// «Не беспокоить»: статус у друзей, приглашение запрещено, после выключения снова можно
{
  const HBD = async (u, dnd) => (await (await W.fetch(rq('/a/hb', { method: 'POST', headers: { authorization: 'Bearer ' + tok[u], 'content-type': 'application/json' }, body: JSON.stringify({ game: 1, v: '2.8.3', dnd }) }), env)).json());
  await G('aa', { a: 'leave' }); await G('dd', { a: 'leave' });
  await HBD('dd', 1);
  r = await G('aa', { a: 'create', name: 'Проверка dnd' }); ok(r[0] === 200, 'группа для проверки dnd');
  let h = await HB('aa'); const fd = (h.friends || []).find(f => f.id === H('dd'));
  ok(fd && fd.ss === 2 && fd.dnd === 1, 'друг видит «не беспокоить»');
  r = await G('aa', { a: 'invite', to: H('dd') }); ok(r[0] === 409 && r[1].err === 'Не беспокоить', 'в «не беспокоить» пригласить нельзя: ' + r[1].err);
  await HBD('dd', 0);
  r = await G('aa', { a: 'invite', to: H('dd') }); ok(r[0] === 200, 'после выключения приглашение проходит');
}
{ // лидер вышел из группы на троих - лидерство переходит, группа остаётся (12.12)
  for (const u of ['aa', 'bb', 'cc', 'dd']) await G(u, { a: 'leave' });
  await G('aa', { a: 'create', name: 'Передача', inv: 1 });
  for (const u of ['bb', 'dd']) {
    await new Promise(r => setTimeout(r, 5100));
    await G('aa', { a: 'invite', to: H(u) });
    const h = await HB(u); await G(u, { a: 'answer', gid: h.ginv[0].gid, ok: 1, leave: 1 });
  }
  let h = await HB('bb'); ok(h.grp && h.grp.mem && h.grp.mem.length === 3, 'группа на троих: ' + (h.grp && h.grp.mem && h.grp.mem.length));
  await G('aa', { a: 'leave' });
  h = await HB('dd'); const nl = h.grp && h.grp.lead; ok(nl === H('bb') || nl === H('dd'), 'лидер вышел - лидером стал один из оставшихся');
  const nn = nl === H('bb') ? 'vxn' : 'Lira', other = nl === H('bb') ? 'dd' : 'bb';
  ok(h.grp && h.grp.msgs.some(m => m.txt === 'Лидер теперь ' + nn), 'в чате: «Лидер теперь ' + nn + '»');
  await G(nl === H('bb') ? 'bb' : 'dd', { a: 'leave' }); h = await HB(other); ok(!h.grp && h.gnote && h.gnote.some(n => n.includes('остался один')), 'ушёл и новый лидер - остался один, расформирована');
}
