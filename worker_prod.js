// Lockstep - сервер статистики (Cloudflare Worker + D1), ПРОД (api.cadentastudio.com): статистика + аккаунты и друзья (/a/...).
// Код совпадает с worker_test.js; отличаются только привязки (DB, FILES) и секреты в настройках Cloudflare.
// POST /e  {"id":"<32 hex>","d":"<32 hex>","e":"install|start|update|uninstall|profile","v":"2.3.2","l":"ru|en","n":"имя","k":"ник"}
//   id - номер установки (новый после переустановки), d - номер компьютера (постоянный).
//   hb - "в сети" (раз в 5 минут, пока программа запущена), stop - программа закрыта (версия 2.4.0+)
// POST /fb  - сообщение обратной связи из программы
// GET  /stats?key=<ADMIN_KEY>          - панель: обзор
// GET  /stats/users?key=...            - пользователи (одна строка на компьютер), фильтры и поиск
// GET  /stats/u?key=...&u=<id>         - страница пользователя: компьютер, установки, журнал событий
// GET  /stats/fb?key=...               - обратная связь: входящие, новые, избранное, в работе, решено, корзина
// POST /stats/fb/act?key=...           - действия с сообщением (прочитано, избранное, статус, заметка, удаление)
// Хранится: номера установки и компьютера, даты, версия, язык, IP и определенные по нему страна, город, провайдер
// (из Cloudflare), отпечаток ПК (хеши, версия 2.4.1+), имя и никнейм. Блокировки: по ПК (номер, отпечаток) и/или IP.
// POST /stats/ban?key=...              - заблокировать / снять блокировку

const EVENTS = new Set(["install", "start", "update", "uninstall", "profile", "hb", "stop"]);
const EV_RU = { install: "установил", start: "запуск", update: "обновился", uninstall: "удалил", profile: "изменил имя/ник", stop: "закрыл программу" };
const ONLINE_MS = 12 * 60000;  // сигнал "в сети" приходит раз в 5 минут; 12 минут - с запасом на сбой сети
const DAY = 86400000;
const SOUNDS = ["Мягкий", "Колокольчик", "Маримба", "Кристалл", "Капля", "Сканер", "Трофей", "Щелчок", "8-бит"];
const HEX = /^[0-9a-f]{32}$/;
const FB_CATS = ["Предложение по улучшению", "Ошибка в работе программы", "Вопрос", "Внешний вид и интерфейс", "Звуки и уведомления", "Другое"];

// Схема базы проверяется один раз на экземпляр воркера, а не на каждый запрос (лимиты бесплатного тарифа).
const COLS = { device: "TEXT", cpu: "TEXT", gpu: "TEXT", ram: "INTEGER", os: "TEXT", res: "TEXT", hz: "INTEGER", mon: "INTEGER",
               sl: "TEXT", tz: "TEXT", ntp: "INTEGER", cfg: "TEXT", online_at: "INTEGER", stopped_at: "INTEGER",
               ip: "TEXT", city: "TEXT", region: "TEXT", org: "TEXT", fp_u: "TEXT", fp_m: "TEXT", fp_v: "TEXT" };
const FB_COLS = { status: "INTEGER DEFAULT 0", fav: "INTEGER DEFAULT 0", deleted_at: "INTEGER", note: "TEXT", contact: "TEXT" };
let schemaReady = false;
async function ensureSchema(db) {
  if (schemaReady) return;
  await db.batch([
    db.prepare(`CREATE TABLE IF NOT EXISTS installs (
      id TEXT PRIMARY KEY, first_seen INTEGER, last_seen INTEGER, version TEXT, lang TEXT,
      country TEXT, starts INTEGER DEFAULT 0, uninstalled_at INTEGER, name TEXT, nick TEXT)`),
    db.prepare(`CREATE TABLE IF NOT EXISTS daily (day TEXT, id TEXT, PRIMARY KEY (day, id))`),
    db.prepare(`CREATE TABLE IF NOT EXISTS events (day TEXT, ev TEXT, n INTEGER, PRIMARY KEY (day, ev))`),
    db.prepare(`CREATE TABLE IF NOT EXISTS log (ts INTEGER, uid TEXT, install TEXT, ev TEXT, version TEXT, country TEXT)`),
    db.prepare(`CREATE INDEX IF NOT EXISTS log_uid ON log (uid, ts)`),
    db.prepare(`CREATE TABLE IF NOT EXISTS feedback (ts INTEGER, uid TEXT, install TEXT, nick TEXT, name TEXT, cat INTEGER,
      subject TEXT, body TEXT, version TEXT, lang TEXT, country TEXT)`),
    db.prepare(`CREATE INDEX IF NOT EXISTS fb_ts ON feedback (ts)`),
    db.prepare(`CREATE TABLE IF NOT EXISTS ips (uid TEXT, ip TEXT, first INTEGER, last INTEGER, country TEXT, city TEXT, org TEXT,
      n INTEGER DEFAULT 1, PRIMARY KEY (uid, ip))`),
    db.prepare(`CREATE TABLE IF NOT EXISTS bans (rid INTEGER PRIMARY KEY AUTOINCREMENT, uid TEXT, nick TEXT, device TEXT,
      fp_u TEXT, fp_m TEXT, fp_v TEXT, ip TEXT, full INTEGER, reason TEXT, ts INTEGER)`),
  ]);
  // добавить только недостающие колонки (старые базы)
  const have = new Set(((await db.prepare(`PRAGMA table_info(installs)`).all()).results || []).map(c => c.name));
  const add = Object.entries(COLS).filter(([c]) => !have.has(c)).map(([c, t]) => db.prepare(`ALTER TABLE installs ADD COLUMN ${c} ${t}`));
  const haveFb = new Set(((await db.prepare(`PRAGMA table_info(feedback)`).all()).results || []).map(c => c.name));
  for (const [c, t] of Object.entries(FB_COLS)) if (!haveFb.has(c)) add.push(db.prepare(`ALTER TABLE feedback ADD COLUMN ${c} ${t}`));
  if (add.length) await db.batch(add);
  schemaReady = true;
}

function dayOf(ts) { return new Date(ts).toISOString().slice(0, 10); }

// сеть пользователя: IP, страна, город, провайдер (Cloudflare определяет сам)
function netOf(req) {
  const cf = req.cf || {};
  const ip = String(req.headers.get("CF-Connecting-IP") || "").slice(0, 45) || null;
  const t = x => (x ? String(x).slice(0, 64) : null);
  return { ip, country: cf.country || "??", city: t(cf.city), region: t(cf.region), org: t(cf.asOrganization) };
}
// отпечаток ПК из программы: три хеша по 32 hex (любой может отсутствовать)
function fpOf(b) {
  const f = b && b.fp && typeof b.fp === "object" ? b.fp : {};
  const h = x => (HEX.test(String(x || "")) ? String(x) : null);
  return { u: h(f.u), m: h(f.m), v: h(f.v) };
}
// действующая блокировка: совпадение по номеру компьютера/установки, любому хешу отпечатка или IP
async function findBan(db, uid, dev, fp, ip) {
  return await db.prepare(`SELECT full, reason FROM bans WHERE uid = ?1 OR device = ?2 OR fp_u = ?3 OR fp_m = ?4 OR fp_v = ?5 OR ip = ?6
      ORDER BY full DESC LIMIT 1`).bind(uid, dev, fp.u, fp.m, fp.v, ip).first();
}
const banResponse = ban => ban ? new Response(JSON.stringify({ ban: { full: ban.full ? 1 : 0, reason: ban.reason || "" } }),
  { status: 200, headers: { "content-type": "application/json; charset=utf-8" } }) : new Response(null, { status: 204 });

async function handleEvent(req, env) {
  let b;
  try { b = await req.json(); } catch { return new Response("bad json", { status: 400 }); }
  const id = String(b.id || ""), ev = String(b.e || ""), v = String(b.v || ""), l = String(b.l || "");
  const dev = HEX.test(String(b.d || "")) ? String(b.d) : null;
  if (!HEX.test(id) || !EVENTS.has(ev) || !/^[0-9.]{1,12}$/.test(v) || !/^(ru|en|de)$/.test(l))
    return new Response("bad data", { status: 400 });
  const clean = x => String(x || "").replace(/[\u0000-\u001f\u007f]/g, "").trim().slice(0, 32);
  const name = clean(b.n), nick = clean(b.k);
  const txt = (x, n = 96) => String(x || "").replace(/[\u0000-\u001f\u007f]/g, "").trim().slice(0, n) || null;
  const int = (x, lo, hi) => Number.isInteger(x) && x >= lo && x <= hi ? x : null;
  const hw = { cpu: txt(b.cpu), gpu: txt(b.gpu), ram: int(b.ram, 1, 4096), os: txt(b.os, 40), res: txt(b.res, 20),
               hz: int(b.hz, 1, 1000), mon: int(b.mon, 0, 16), sl: txt(b.sl, 16), tz: txt(b.tz, 12), ntp: int(b.ntp, -1, 100000) };
  let cfg = null;
  if (b.set && typeof b.set === "object") {
    const o = {};
    for (const k of ["snd", "sty", "tgt", "thm", "cmp", "game", "scl"]) if (Number.isInteger(b.set[k])) o[k] = b.set[k];
    cfg = JSON.stringify(o);
  }
  const now = Date.now(), day = dayOf(now);
  const net = netOf(req), fp = fpOf(b);
  const country = net.country;
  const uid = dev || id;  // пользователь = компьютер; у старых версий программы - установка
  const db = env.DB;
  await ensureSchema(db);
  if (ev === "hb") {  // "в сети": только отметка времени, без журнала - чтобы не тратить лимиты базы
    await db.prepare(`UPDATE installs SET online_at = ?1, last_seen = ?1, ip = COALESCE(?3, ip) WHERE id = ?2`).bind(now, id, net.ip).run();
    return banResponse(await findBan(db, uid, dev, fp, net.ip));
  }
  const st = [];
  if (ev === "stop") {
    st.push(db.prepare(`UPDATE installs SET stopped_at = ?1, online_at = NULL, last_seen = ?1 WHERE id = ?2`).bind(now, id));
  } else if (ev === "uninstall") {
    st.push(db.prepare(`UPDATE installs SET uninstalled_at = ?1, last_seen = ?1 WHERE id = ?2`).bind(now, id));
  } else {
    st.push(db.prepare(`INSERT INTO installs (id, first_seen, last_seen, version, lang, country, starts, uninstalled_at, name, nick, device,
          cpu, gpu, ram, os, res, hz, mon, sl, tz, ntp, cfg, ip, city, region, org, fp_u, fp_m, fp_v)
        VALUES (?1, ?2, ?2, ?3, ?4, ?5, ?6, NULL, ?7, ?8, ?9, ?10, ?11, ?12, ?13, ?14, ?15, ?16, ?17, ?18, ?19, ?20,
          ?21, ?22, ?23, ?24, ?25, ?26, ?27)
        ON CONFLICT(id) DO UPDATE SET last_seen = ?2, version = ?3, lang = ?4, country = ?5,
          starts = starts + ?6, uninstalled_at = NULL, name = ?7, nick = ?8,
          online_at = CASE WHEN ?6 = 1 THEN ?2 ELSE online_at END, device = COALESCE(?9, device),
          cpu = COALESCE(?10, cpu), gpu = COALESCE(?11, gpu), ram = COALESCE(?12, ram), os = COALESCE(?13, os),
          res = COALESCE(?14, res), hz = COALESCE(?15, hz), mon = COALESCE(?16, mon), sl = COALESCE(?17, sl),
          tz = COALESCE(?18, tz), ntp = COALESCE(?19, ntp), cfg = COALESCE(?20, cfg),
          ip = COALESCE(?21, ip), city = ?22, region = ?23, org = ?24,
          fp_u = COALESCE(?25, fp_u), fp_m = COALESCE(?26, fp_m), fp_v = COALESCE(?27, fp_v)`)
      .bind(id, now, v, l, country, ev === "start" ? 1 : 0, name, nick, dev,
            hw.cpu, hw.gpu, hw.ram, hw.os, hw.res, hw.hz, hw.mon, hw.sl, hw.tz, hw.ntp, cfg,
            net.ip, net.city, net.region, net.org, fp.u, fp.m, fp.v));
    if (net.ip) st.push(db.prepare(`INSERT INTO ips (uid, ip, first, last, country, city, org, n) VALUES (?1, ?2, ?3, ?3, ?4, ?5, ?6, 1)
        ON CONFLICT(uid, ip) DO UPDATE SET last = ?3, n = n + 1, country = ?4, city = ?5, org = ?6`)
      .bind(uid, net.ip, now, country, net.city, net.org));
    if (ev === "start") st.push(db.prepare(`INSERT OR IGNORE INTO daily (day, id) VALUES (?1, ?2)`).bind(day, uid));
  }
  st.push(db.prepare(`INSERT INTO events (day, ev, n) VALUES (?1, ?2, 1) ON CONFLICT(day, ev) DO UPDATE SET n = n + 1`).bind(day, ev));
  st.push(db.prepare(`INSERT INTO log (ts, uid, install, ev, version, country) VALUES (?1, ?2, ?3, ?4, ?5, ?6)`)
    .bind(now, uid, id, ev, v, country));
  await db.batch(st);
  if (ev === "uninstall") return new Response(null, { status: 204 });
  return banResponse(await findBan(db, uid, dev, fp, net.ip));
}

// Кто есть кто: установка -> пользователь. Основной ключ - номер компьютера (версии 2.3.2+).
// Старые установки без номера компьютера склеиваются по никнейму (с пользователем, у которого такой же ник,
// или между собой), без ника - остаются отдельными.
function userKeys(rows) {
  const byNick = new Map(), key = new Map();
  const nk = r => (r.nick || "").trim().toLowerCase();
  for (const r of rows) if (r.device && nk(r) && !byNick.has(nk(r))) byNick.set(nk(r), r.device);
  for (const r of rows) {
    let k = r.device;
    if (!k) k = nk(r) ? (byNick.get(nk(r)) || "nick:" + nk(r)) : r.id;
    key.set(r.id, k);
    if (r.device) key.set(r.device, r.device);
  }
  return key;  // id установки или компьютера -> ключ пользователя
}


function esc(s) { return String(s == null ? "" : s).replace(/[&<>"']/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c])); }
const fmt = ts => ts ? new Date(ts).toLocaleString("ru-RU", { timeZone: "Asia/Almaty", day: "2-digit", month: "2-digit", year: "2-digit", hour: "2-digit", minute: "2-digit" }) : "-";
function ago(ts, now) {
  if (!ts) return "-";
  const m = Math.max(0, Math.round((now - ts) / 60000));
  if (m < 1) return "только что";
  if (m < 60) return m + " мин назад";
  const h = Math.round(m / 60);
  if (h < 24) return h + " ч назад";
  const d = Math.round(h / 24);
  return d + " дн назад";
}

// виртуальные машины и песочницы антивирусов (VirusTotal и т.п.) - они запускают программу, но ник не вводят
const VM_RE = /basic display|basic render|vmware|virtualbox|vbox|hyper-v|qxl|parallels|virtio|standard vga|red hat|bochs|cirrus|qemu/i;

// установки -> пользователи
function groupUsers(rows, now) {
  const keys = userKeys(rows);
  const m = new Map();
  for (const r of rows) {
    const k = keys.get(r.id);
    let u = m.get(k);
    if (!u) m.set(k, u = { uid: k.startsWith("nick:") ? r.id : k, installs: [], first: Infinity, last: 0, starts: 0 });
    u.installs.push(r);
    u.first = Math.min(u.first, r.first_seen || Infinity);
    u.starts += r.starts || 0;
    if ((r.last_seen || 0) >= u.last) {  // имя, версия, страна - из самой свежей установки
      u.last = r.last_seen || 0;
      u.nick = r.nick; u.name = r.name; u.version = r.version; u.country = r.country; u.lang = r.lang;
      for (const f of ["cpu", "gpu", "ram", "os", "res", "hz", "mon", "sl", "tz", "ntp", "ip", "city", "region", "org", "fp_u", "fp_m", "fp_v"]) if (r[f] != null) u[f] = r[f];
      if (r.cfg) { try { u.cfg = JSON.parse(r.cfg); } catch (e) { /* */ } }
    }
  }
  for (const u of m.values()) {
    const live = u.installs.filter(r => !r.uninstalled_at);
    u.active = live.length > 0;
    u.removedAt = u.active ? null : Math.max(...u.installs.map(r => r.uninstalled_at || 0));
    u.onlineAt = Math.max(0, ...live.map(r => r.online_at || 0));
    u.stoppedAt = Math.max(0, ...u.installs.map(r => r.stopped_at || 0));
    u.tracked = verNum(u.version) >= 20400;  // версия 2.4.0+ сообщает "в сети"; у старых статус неизвестен
    u.online = u.tracked && u.active && u.onlineAt > 0 && now - u.onlineAt < ONLINE_MS;
    u.noNick = !u.nick;
    u.sandbox = u.noNick && (VM_RE.test(u.gpu || "") || VM_RE.test(u.cpu || ""));
    u.state = !u.active ? "removed" : u.online ? "online" : "offline";
    u.status = !u.active ? "удалил " + fmt(u.removedAt) : u.online ? "в сети" : u.tracked ? "не в сети" : "установлена";
  }
  return [...m.values()].sort((a, b) => (a.sandbox - b.sandbox) || (b.online - a.online) || (b.active - a.active) || (b.last - a.last));
}
function verNum(v) { const p = String(v || "").split(".").map(Number); return (p[0] || 0) * 10000 + (p[1] || 0) * 100 + (p[2] || 0); }

const CSS = `:root{--bg:#0b0f16;--card:#121823;--card2:#171f2d;--line:#222b3a;--text:#e9eef7;--muted:#8a93a6;--dim:#667086;--acc:#4da3ff;--go:#3ddc84;--warn:#ffb020;--bad:#ff5d5d;--violet:#b18cff}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--text);font:15px/1.45 system-ui,"Segoe UI",sans-serif}
a{color:#7fb2ff;text-decoration:none}a:hover{text-decoration:underline}
.top{position:sticky;top:0;z-index:5;background:rgba(11,15,22,.86);backdrop-filter:blur(10px);border-bottom:1px solid var(--line)}
.top .in{max-width:1120px;margin:0 auto;padding:0 20px;display:flex;align-items:center;gap:22px;height:58px}
.brand{font-weight:700;letter-spacing:.3px;display:flex;align-items:center;gap:10px;color:var(--text)}.brand i{width:10px;height:10px;border-radius:50%;background:var(--acc);box-shadow:0 0 12px var(--acc)}
.nav{display:flex;gap:4px;height:100%}.nav a{display:flex;align-items:center;gap:8px;padding:0 14px;color:var(--muted);border-bottom:2px solid transparent;font-weight:600;font-size:14px}
.nav a:hover{color:var(--text);text-decoration:none}.nav a.on{color:var(--text);border-color:var(--acc)}
.badge{min-width:20px;height:20px;padding:0 6px;border-radius:10px;background:var(--bad);color:#fff;font-size:11.5px;display:inline-flex;align-items:center;justify-content:center;font-weight:700}
.upd{margin-left:auto;color:var(--dim);font-size:12.5px}
.w{max-width:1120px;margin:0 auto;padding:26px 20px 60px}h1{font-size:24px;margin:0 0 4px}h2{font-size:17px;margin:26px 0 12px}.sub{color:var(--muted);margin-bottom:20px}
.g{display:grid;grid-template-columns:repeat(auto-fit,minmax(140px,1fr));gap:12px;margin-bottom:16px}
.c,.p{background:var(--card);border:1px solid var(--line);border-radius:16px;padding:16px}.t{color:var(--muted);font-size:13px;display:flex;align-items:center;gap:8px}
.v{font-size:30px;font-weight:750;margin:2px 0}.s{color:var(--dim);font-size:12.5px}
.c.hl{background:linear-gradient(160deg,#10281c,#121823 70%);border-color:#1f4a33}
.dot{width:9px;height:9px;border-radius:50%;display:inline-block;flex:none}.dot.on{background:var(--go);box-shadow:0 0 0 0 rgba(61,220,132,.6);animation:pulse 2s infinite}
.dot.off{background:#4a5468}.dot.rm{background:var(--bad)}
@keyframes pulse{0%{box-shadow:0 0 0 0 rgba(61,220,132,.55)}70%{box-shadow:0 0 0 8px rgba(61,220,132,0)}100%{box-shadow:0 0 0 0 rgba(61,220,132,0)}}
.p h3{margin:0 0 12px;font-size:15px;display:flex;align-items:center;gap:10px}.p h3 .s{font-weight:400}
.r{display:grid;grid-template-columns:minmax(70px,46%) 1fr 36px;align-items:center;gap:10px;margin:7px 0}
.r span{overflow:hidden;text-overflow:ellipsis;white-space:nowrap;font-size:13.5px}.r i{height:8px;border-radius:4px;background:linear-gradient(90deg,#3b82f6,#4da3ff)}.r b{text-align:right}
.two{display:grid;grid-template-columns:repeat(auto-fit,minmax(300px,1fr));gap:12px}
.ch{display:flex;align-items:flex-end;gap:4px;height:170px;margin-top:8px}.b{flex:1;display:flex;flex-direction:column;justify-content:flex-end;height:100%;align-items:center}
.b i{width:100%;background:linear-gradient(#5ee08a,#2f8f5a);border-radius:4px 4px 0 0;min-height:2px}.b span{font-size:10px;color:var(--dim);margin-top:4px}
table{border-collapse:collapse;width:100%;font-size:13.5px}th,td{text-align:left;padding:9px 10px;border-bottom:1px solid var(--line);white-space:nowrap}
th{color:var(--muted);font-weight:600;font-size:12.5px;text-transform:uppercase;letter-spacing:.4px}table.srt th{cursor:pointer;user-select:none;white-space:nowrap}table.srt th:hover{color:var(--text)}table.srt th[data-d]::after{content:' ▼';font-size:10px}table.srt th[data-d='a']::after{content:' ▲'}tr.off td{color:var(--dim)}tr.lnk{cursor:pointer}tr.lnk:hover td{background:var(--card2)}
.st{display:inline-flex;align-items:center;gap:7px}
.tag{display:inline-block;padding:2px 9px;border-radius:9px;font-size:12px;background:#232c3b;color:#c3cad8;font-weight:600}
.tag.install{background:#1d3b2a;color:#7be3a3}.tag.uninstall{background:#3b1d22;color:#ff9aa2}.tag.update{background:#1d2a3b;color:#8fc0ff}
.tag.profile{background:#2f2640;color:#cdb4ff}.tag.stop{background:#262c38;color:#9aa4b8}.tag.start{background:#1e2633;color:#c9d3e3}
.tag.cat0{background:#1d3b2a;color:#7be3a3}.tag.cat1{background:#3b1d22;color:#ff9aa2}.tag.cat2{background:#1d2a3b;color:#8fc0ff}
.tag.cat3{background:#2f2640;color:#cdb4ff}.tag.cat4{background:#3b331d;color:#ffd47a}.tag.cat5{background:#262c38;color:#c3cad8}
.tag.nonick{background:#2a2f3a;color:#9aa4b8}.tag.ban{background:#4a1d24;color:#ffb3ba}
.banbox{border-color:#6b2b33;background:linear-gradient(160deg,#2a1216,#121823 70%)}.frm{display:grid;gap:10px}.frm label{display:flex;gap:8px;align-items:center;font-size:14px;cursor:pointer}
.frm input[type=text]{background:#0e131c;border:1px solid var(--line);border-radius:10px;padding:9px 12px;color:var(--text);font:inherit;font-size:14px;outline:none}
.frm input[type=text]:focus{border-color:var(--acc)}.frm .warn{color:#ffd47a;font-size:12.5px}.btn.ban{background:#9e161c;border-color:#9e161c;color:#fff;font-weight:650}.tag.vm{background:#3b331d;color:#ffd47a}
.tools{display:flex;flex-wrap:wrap;gap:10px;align-items:center;margin-bottom:14px}
.seg{display:flex;flex-wrap:wrap;gap:6px}.seg a,.seg button{background:var(--card);border:1px solid var(--line);border-radius:18px;padding:6px 13px;font-size:13px;color:#c3cad8;cursor:pointer;font:inherit;font-size:13px}
.seg a:hover,.seg button:hover{border-color:#3a4659;text-decoration:none}.seg .on{background:#1b3256;border-color:var(--acc);color:#fff}.seg em{font-style:normal;color:var(--dim);margin-left:4px}.seg .on em{color:#b9d6ff}
select.q{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:8px 10px;color:var(--text);font:inherit;font-size:14px;outline:none;cursor:pointer}input.q{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:8px 12px;color:var(--text);font:inherit;font-size:14px;min-width:320px;outline:none}input.q:focus{border-color:var(--acc)}
.btn{background:var(--card2);border:1px solid var(--line);color:#d6dce8;border-radius:9px;padding:6px 11px;font:inherit;font-size:13px;cursor:pointer;display:inline-flex;align-items:center;gap:6px}
.btn:hover{border-color:#3a4659;color:#fff}.btn.pri{background:var(--acc);border-color:var(--acc);color:#081018;font-weight:650}.btn.ok{color:#7be3a3}.btn.danger{color:#ff9aa2}.btn.danger:hover{border-color:#6b2b33}
.btn.star{font-size:17px;padding:3px 9px;line-height:1.2;color:#6f7a8f}.btn.star.on{color:#ffc83d;border-color:#5a4a1d;background:#2a2412}
.fb{position:relative;background:var(--card);border:1px solid var(--line);border-radius:16px;padding:16px 18px;margin-bottom:12px;transition:opacity .25s,transform .25s}
.fb.new{border-color:#244a7a;background:linear-gradient(160deg,#121c2c,#121823 60%)}.fb.new::before{content:"";position:absolute;left:0;top:14px;bottom:14px;width:3px;border-radius:0 3px 3px 0;background:var(--acc)}
.fb.gone{opacity:0;transform:translateX(16px)}
.fbh{display:flex;flex-wrap:wrap;gap:8px;align-items:center}.fbh .sp{flex:1}
.pill{font-size:11.5px;font-weight:700;padding:2px 9px;border-radius:9px;letter-spacing:.3px}.pill.s0{background:#173055;color:#8fc0ff}.pill.s1{background:#232c3b;color:#9aa4b8}
.pill.s2{background:#3b331d;color:#ffd47a}.pill.s3{background:#1d3b2a;color:#7be3a3}.pill.del{background:#3b1d22;color:#ff9aa2}
.lbl{color:var(--dim);font-size:11.5px;font-weight:700;text-transform:uppercase;letter-spacing:.6px;margin:14px 0 4px}
.subj{font-size:16.5px;font-weight:650;color:#fff;word-break:break-word}
.body{background:#0e131c;border:1px solid var(--line);border-radius:12px;padding:12px 14px;color:#d3d9e5;white-space:pre-wrap;word-break:break-word;line-height:1.55}
.meta{display:flex;flex-wrap:wrap;gap:6px 14px;color:var(--muted);font-size:12.5px;margin-top:12px}.meta b{color:#c3cad8;font-weight:600}
.acts{display:flex;flex-wrap:wrap;gap:6px;margin-top:12px;padding-top:12px;border-top:1px dashed var(--line)}
.note{margin-top:10px;background:#1a1f12;border:1px solid #3a3d1d;border-radius:10px;padding:8px 12px;color:#e6e0b0;font-size:13.5px;white-space:pre-wrap}
.note b{color:#c9c27a;font-size:11.5px;text-transform:uppercase;letter-spacing:.5px;display:block;margin-bottom:2px}
.ned{display:none;margin-top:10px}.ned.on{display:block}.ned textarea{width:100%;min-height:70px;background:#0e131c;border:1px solid var(--line);border-radius:10px;color:var(--text);font:inherit;font-size:14px;padding:10px;resize:vertical;outline:none}
.ned textarea:focus{border-color:var(--acc)}.empty{text-align:center;padding:44px 16px;color:var(--dim)}
.toast{position:fixed;left:50%;bottom:24px;transform:translateX(-50%) translateY(20px);opacity:0;background:#1b2433;border:1px solid #2d3a50;color:#fff;padding:10px 16px;border-radius:12px;transition:.25s;font-size:14px;pointer-events:none}
.toast.on{opacity:1;transform:translateX(-50%)}
@media(max-width:700px){.top .in{gap:10px;padding:0 12px}.upd{display:none}.nav a{padding:0 8px}input.q{min-width:0;width:100%}}`;

// общий скрипт панели: действия с обратной связью без перезагрузки страницы
const JS = `const KEY=new URLSearchParams(location.search).get("key");
function toast(t){let e=document.getElementById("toast");e.textContent=t;e.classList.add("on");clearTimeout(e._t);e._t=setTimeout(()=>e.classList.remove("on"),1800)}
async function fa(rid,a,extra){
 if(a==="purge"&&!confirm("Удалить сообщение навсегда? Это нельзя отменить."))return;
 const card=document.getElementById("fb"+rid),view=document.body.dataset.view||"";
 const body=Object.assign({rid,a,view},extra||{});
 let r;try{r=await fetch("/stats/fb/act?key="+encodeURIComponent(KEY),{method:"POST",headers:{"content-type":"application/json"},body:JSON.stringify(body)})}catch(e){toast("Нет связи с сервером");return}
 if(!r.ok){toast("Ошибка: "+r.status);return}
 const j=await r.json();
 if(j.counts)for(const[k,v]of Object.entries(j.counts)){document.querySelectorAll('[data-cnt="'+k+'"]').forEach(e=>{e.textContent=v;if(e.classList.contains("badge"))e.style.display=v?"":"none"})}
 if(a==="readall"||a==="emptytrash"){setTimeout(()=>location.reload(),400);toast(j.msg);return}
 if(card){if(j.html&&j.keep){const t=document.createElement("div");t.innerHTML=j.html;card.replaceWith(t.firstElementChild)}
  else{card.classList.add("gone");setTimeout(()=>{card.remove();if(!document.querySelector(".fb"))location.reload()},260)}}
 toast(j.msg||"Готово")}
function noteEdit(rid){document.getElementById("ned"+rid).classList.toggle("on");document.querySelector("#ned"+rid+" textarea").focus()}
function noteSave(rid){fa(rid,"note",{note:document.querySelector("#ned"+rid+" textarea").value})}
async function banAct(u,a){let body={u,a};
 if(a==="ban"){body.full=document.querySelector('input[name=bk]:checked').value==="1"?1:0;body.ip=document.getElementById("bip").checked?1:0;body.reason=document.getElementById("breason").value.trim();
  if(!body.reason&&!confirm("Заблокировать без причины? Пользователь увидит «причина не указана»."))return;
  if(!confirm(body.full?"Заблокировать программу для этого пользователя?":"Запретить этому пользователю обратную связь?"))return}
 else if(!confirm("Снять блокировку?"))return;
 const r=await fetch("/stats/ban?key="+encodeURIComponent(KEY),{method:"POST",headers:{"content-type":"application/json"},body:JSON.stringify(body)});
 if(!r.ok){toast("Ошибка: "+r.status);return}toast(a==="ban"?"Заблокирован":"Блокировка снята");setTimeout(()=>location.reload(),500)}
function filterUsers(){const g=id=>(document.getElementById(id)||{}).value||"",q=g("uq").toLowerCase(),f=document.body.dataset.uf||"all",
 ver=g("uver"),cc=g("ucc"),per=g("uper"),now=Date.now(),D=86400000;let n=0;
 document.querySelectorAll("tr[data-u]").forEach(tr=>{let ok=(f==="all"||tr.dataset.f.split(" ").includes(f))&&(!q||tr.dataset.s.includes(q))&&(!ver||tr.dataset.ver===ver)&&(!cc||tr.dataset.cc===cc);
  if(ok&&per){const days=+per.slice(1),t=+(per[0]==="a"?tr.dataset.last:tr.dataset.first);ok=now-t<=days*D}
  tr.style.display=ok?"":"none";n+=ok});
 const c=document.getElementById("ushown");if(c)c.textContent=n}
// сортировка таблиц class="srt": клик по заголовку - сначала от большего к меньшему, повторный - наоборот.
// Значение ячейки - data-v (число или строка), иначе текст.
function srt(th){const t=th.closest("table"),i=[...th.parentNode.children].indexOf(th),d=th.dataset.d==="d"?"a":"d";
 t.querySelectorAll("th").forEach(x=>delete x.dataset.d);th.dataset.d=d;
 const rows=[...t.querySelectorAll("tr")].filter(r=>r.querySelector("td")&&r.children.length>i);
 const val=r=>{const c=r.children[i],v=c.dataset.v!==undefined?c.dataset.v:c.textContent.trim();const n=Number(v);return v!==""&&!isNaN(n)?n:v.toLowerCase()};
 rows.sort((a,b)=>{const x=val(a),y=val(b),r=typeof x==="number"&&typeof y==="number"?x-y:String(x).localeCompare(String(y),"ru");return d==="d"?-r:r});
 const p=rows[0]&&rows[0].parentNode;rows.forEach(r=>p.appendChild(r))}
document.addEventListener("click",e=>{const th=e.target.closest("table.srt th");if(th)srt(th)});
function uf(f,el){document.body.dataset.uf=f;document.querySelectorAll("#ufl button").forEach(b=>b.classList.toggle("on",b===el));filterUsers()}`;

async function navCounts(db) {
  return (await db.prepare(`SELECT COUNT(*) n FROM feedback WHERE status = 0 AND deleted_at IS NULL`).first()) || { n: 0 };
}
function page(title, body, opt = {}) {
  const k = encodeURIComponent(opt.key || "");
  const tab = (id, href, label, extra = "") => `<a class="${opt.tab === id ? "on" : ""}" href="${href}?key=${k}">${label}${extra}</a>`;
  const nfb = opt.unread || 0;
  const top = opt.key ? `<div class="top"><div class="in"><a class="brand" href="/stats?key=${k}" style="text-decoration:none"><i></i>Lockstep · панель</a>
<nav class="nav">${tab("home", "/stats", "Обзор")}${tab("users", "/stats/users", "Пользователи")}${tab("fb", "/stats/fb", "Обратная связь",
    ` <span class="badge" data-cnt="new" style="${nfb ? "" : "display:none"}">${nfb}</span>`)}</nav>
<div class="upd">обновлено ${fmt(Date.now())} · <a href="javascript:location.reload()">обновить</a></div></div></div>` : "";
  return new Response(`<!doctype html><html lang="ru"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="robots" content="noindex"><title>${esc(title)}</title><style>${CSS}</style></head><body data-view="${esc(opt.view || "")}">${top}<div class="w">${body}</div>
<div class="toast" id="toast"></div><script>${JS}</script></body></html>`,
    { headers: { "content-type": "text/html; charset=utf-8", "cache-control": "no-store", "x-robots-tag": "noindex" } });
}

const card = (t, v, s, cls = "") => `<div class="c ${cls}"><div class="t">${t}</div><div class="v">${v}</div><div class="s">${s}</div></div>`;
const authed = (url, env) => env.ADMIN_KEY && url.searchParams.get("key") === env.ADMIN_KEY;
const statusCell = u => `<span class="st"><span class="dot ${u.state === "online" ? "on" : u.state === "removed" ? "rm" : "off"}"></span>${esc(u.status)}</span>`;
const userTags = u => (u.banned ? ` <span class="tag ban" title="${esc(u.bans[0].reason || "")}">${u.banFull ? "заблокирован" : "без обратной связи"}</span>` : "") + (u.noNick ? ' <span class="tag nonick" title="Не ввел никнейм">без ника</span>' : "") +
  (u.sandbox ? ' <span class="tag vm" title="Видеокарта или процессор виртуальной машины и нет никнейма - скорее всего, автоматическая проверка антивирусом">проверка антивирусом?</span>' : "");

// какие блокировки относятся к пользователю (по любому совпадению)
function userBan(u, bans) {
  const devs = new Set(u.installs.map(r => r.device).filter(Boolean)), ids = new Set(u.installs.map(r => r.id));
  const fps = new Set(u.installs.flatMap(r => [r.fp_u, r.fp_m, r.fp_v]).filter(Boolean));
  const ips = new Set(u.installs.map(r => r.ip).filter(Boolean));
  return bans.filter(b => b.uid === u.uid || ids.has(b.uid) || (b.device && devs.has(b.device)) || [b.fp_u, b.fp_m, b.fp_v].some(x => x && fps.has(x))
    || (b.ip && ips.has(b.ip)));
}
async function loadUsers(db, now) {
  const rows = (await db.prepare(`SELECT * FROM installs`).all()).results || [];
  const bans = (await db.prepare(`SELECT * FROM bans ORDER BY ts DESC`).all()).results || [];
  const users = groupUsers(rows, now);
  for (const u of users) {
    u.bans = userBan(u, bans);
    u.banned = u.bans.length > 0;
    u.banFull = u.bans.some(b => b.full);
  }
  return { rows, users, bans };
}

async function handleStats(req, env) {
  const url = new URL(req.url), key = url.searchParams.get("key");
  if (!authed(url, env)) return new Response("Not found", { status: 404 });
  const db = env.DB;
  await ensureSchema(db);
  const now = Date.now();
  const one = async (sql, ...a) => (await db.prepare(sql).bind(...a).first()) || {};
  const all = async (sql, ...a) => (await db.prepare(sql).bind(...a).all()).results || [];
  const { rows, users } = await loadUsers(db, now);
  const real = users.filter(u => !u.sandbox);
  const active = real.filter(u => u.active), online = real.filter(u => u.online);
  const removed = real.length - active.length, noNick = active.filter(u => u.noNick).length, vm = users.length - real.length;
  const keys = userKeys(rows);
  const vmKeys = new Set(users.filter(u => u.sandbox).flatMap(u => u.installs.map(r => keys.get(r.id))));
  const dl = await all(`SELECT day, id FROM daily WHERE day >= ?1`, dayOf(now - 29 * DAY));
  const uk = id => keys.get(id) || id;
  const uniq = fromDay => new Set(dl.filter(r => r.day >= fromDay).map(r => uk(r.id)).filter(x => !vmKeys.has(x))).size;
  const d1 = uniq(dayOf(now)), d7 = uniq(dayOf(now - 6 * DAY)), d30 = uniq(dayOf(now - 29 * DAY));
  const count = f => Object.entries(active.reduce((a, u) => (a[f(u)] = (a[f(u)] || 0) + 1, a), {}))
    .map(([k, n]) => ({ k, n })).sort((a, b) => b.n - a.n);
  const from = dayOf(now - 29 * DAY);
  const actSets = {};
  for (const r of dl) if (!vmKeys.has(uk(r.id))) (actSets[r.day] ||= new Set()).add(uk(r.id));
  const act = Object.fromEntries(Object.entries(actSets).map(([d, set]) => [d, set.size]));
  const evs = {};
  for (const r of await all(`SELECT day, ev, n FROM events WHERE day >= ?1`, from)) (evs[r.day] ||= {})[r.ev] = r.n;
  const days = [];
  for (let i = 29; i >= 0; i--) days.push(dayOf(now - i * DAY));
  const maxA = Math.max(1, ...days.map(d => act[d] || 0));
  const list = (title, rs, name = k => k) => {
    const m = Math.max(1, ...rs.map(r => r.n));
    return `<div class="p"><h3>${title}</h3>${rs.length ? rs.slice(0, 15).map(r =>
      `<div class="r"><span title="${esc(name(r.k))}">${esc(name(r.k))}</span><i style="width:${(r.n / m) * 100}%"></i><b>${r.n}</b></div>`).join("") : '<div class="s">пока нет данных</div>'}</div>`;
  };
  const bars = days.map(d => {
    const a = act[d] || 0, e = evs[d] || {};
    return `<div class="b" title="${d}: активных ${a}, установок ${e.install || 0}, удалений ${e.uninstall || 0}">
      <i style="height:${(a / maxA) * 100}%"></i><span>${d.slice(8)}</span></div>`;
  }).join("");
  const unread = (await navCounts(db)).n || 0;
  const fbTotal = (await one(`SELECT COUNT(*) n FROM feedback WHERE deleted_at IS NULL`)).n || 0;
  const fbLast = await all(`SELECT rowid AS rid, * FROM feedback WHERE deleted_at IS NULL ORDER BY ts DESC LIMIT 3`);
  const k = encodeURIComponent(key);
  const onl = online.length ? online.map(u => `<a class="tag" style="background:#173322;color:#9af0bd;margin:0 6px 6px 0;font-size:13px;padding:4px 10px"
    href="/stats/u?key=${k}&u=${u.uid}"><span class="dot on" style="width:7px;height:7px;margin-right:6px"></span>${esc(u.nick || "без ника")}</a>`).join("")
    : '<div class="s">сейчас никого нет. «В сети» видно у версии 2.4.0 и новее: программа раз в 5 минут сообщает, что запущена.</div>';

  return page("Lockstep - обзор", `<h1>Обзор</h1>
<div class="sub">Пользователь = компьютер: переустановка на том же ПК не создает новую строку. Проверки антивирусами (виртуальные машины без никнейма) в цифрах не учитываются${vm ? ` - отсеяно: ${vm}` : ""}.</div>
<div class="g">${card('<span class="dot on"></span>В сети сейчас', online.length, "программа запущена прямо сейчас", "hl")}
${card("Установлена", active.length, noNick ? `из них без никнейма: ${noNick}` : "пользователей")}
${card("Всего пользователей", real.length, "за все время")}${card("Удалили", removed, real.length ? Math.round(removed / real.length * 100) + "% от всех" : "-")}
${card("Запускали сегодня", d1, "уникальных пользователей")}${card("За 7 дней", d7, "уникальных")}${card("За 30 дней", d30, "уникальных")}</div>
<div class="p" style="margin-bottom:16px"><h3><span class="dot on"></span>Сейчас в сети</h3>${onl}</div>
<div class="p" style="margin-bottom:16px"><h3>Активные пользователи по дням (30 дней)</h3><div class="ch">${bars}</div></div>
<div class="p" style="margin-bottom:16px"><h3>Обратная связь <span class="s">${fbTotal} сообщений, новых - ${unread}</span>
<a style="margin-left:auto;font-weight:500;font-size:13.5px" href="/stats/fb?key=${k}">открыть все →</a></h3>
${fbLast.length ? fbLast.map(f => fbCard(f, k, now)).join("") : '<div class="s">сообщений пока нет</div>'}</div>
<div class="two">${list("Версии", count(u => u.version))}${list("Страны", count(u => u.country))}${list("Язык программы", count(u => u.lang), x => x === "en" ? "English" : x === "de" ? "Deutsch" : "Русский")}</div>
<h2>Железо (у тех, у кого программа установлена)</h2>
<div class="two">${list("Видеокарты", count(u => u.gpu || "нет данных"))}${list("Процессоры", count(u => u.cpu || "нет данных"))}
${list("Оперативная память", count(u => u.ram ? u.ram + " ГБ" : "нет данных"))}${list("Windows", count(u => u.os || "нет данных"))}
${list("Разрешение экрана", count(u => u.res || "нет данных"))}${list("Частота экрана", count(u => u.hz ? u.hz + " Гц" : "нет данных"))}
${list("Часовой пояс", count(u => u.tz || "нет данных"))}${list("Язык Windows", count(u => u.sl || "нет данных"))}
${list("Точность синхронизации", count(u => u.ntp == null ? "нет данных" : u.ntp < 0 ? "нет NTP" : u.ntp <= 20 ? "до 20 мс" : u.ntp <= 50 ? "20-50 мс" : "больше 50 мс"))}</div>
<h2>Какие настройки используют</h2>
<div class="two">${list("Звуковой отсчет", count(u => !u.cfg ? "нет данных" : u.cfg.snd ? "включен" : "выключен"))}
${list("Звук", count(u => !u.cfg ? "нет данных" : SOUNDS[u.cfg.sty] || "?"))}
${list("Секунда старта", count(u => !u.cfg ? "нет данных" : ":" + String(u.cfg.tgt).padStart(2, "0")))}
${list("Тема", count(u => !u.cfg ? "нет данных" : u.cfg.thm ? "светлая" : "темная"))}
${list("Компактный режим", count(u => !u.cfg ? "нет данных" : u.cfg.cmp ? "включен" : "выключен"))}
${list("Только поверх игры", count(u => !u.cfg ? "нет данных" : u.cfg.game ? "включено" : "выключено"))}</div>`,
    { key, tab: "home", unread });
}

async function handleUsers(req, env) {
  const url = new URL(req.url), key = url.searchParams.get("key");
  if (!authed(url, env)) return new Response("Not found", { status: 404 });
  const db = env.DB;
  await ensureSchema(db);
  const now = Date.now();
  const { users } = await loadUsers(db, now);
  const k = encodeURIComponent(key);
  const n = f => users.filter(f).length;
  const flags = u => [u.state, u.active ? "inst" : "", u.noNick ? "nonick" : "nick", u.sandbox ? "vm" : "real", u.banned ? "ban" : ""].filter(Boolean).join(" ");
  const table = users.map(u => `<tr class="lnk ${u.active ? "" : "off"}" data-u data-f="${flags(u)}" data-ver="${esc(u.version || "")}" data-cc="${esc(u.country || "")}" data-first="${u.first || 0}" data-last="${u.last || 0}" data-s="${esc(((u.nick || "") + " " + (u.name || "") + " " + (u.country || "") + " " + (u.version || "") + " " + (u.gpu || "") + " " + (u.cpu || "") + " " + (u.ip || "") + " " + (u.city || "") + " " + (u.org || "")).toLowerCase())}"
 onclick="location.href='/stats/u?key=${k}&u=${u.uid}'"><td><a href="/stats/u?key=${k}&u=${u.uid}">${esc(u.nick || "-")}</a>${userTags(u)}</td><td>${esc(u.name || "-")}</td>
<td data-v="${verNum(u.version)}">${esc(u.version || "")}</td><td title="${esc([u.city, u.region, u.org].filter(Boolean).join(", "))}">${esc(u.country || "")}${u.city ? ' <span class="s">' + esc(u.city) + "</span>" : ""}</td><td data-v="${u.first || 0}">${fmt(u.first)}</td><td data-v="${u.last || 0}" title="${fmt(u.last)}">${ago(u.last, now)}</td><td data-v="${u.starts || 0}">${u.installs.length} / ${u.starts}</td><td data-v="${u.state === "online" ? 3 : u.state === "removed" ? 1 : 2}">${statusCell(u)}</td></tr>`).join("");
  // варианты для выпадающих списков: значение (число пользователей), по убыванию версии / по алфавиту
  const optsOf = (vals, key) => {
    const cnt = {};
    for (const v of vals) if (v) cnt[v] = (cnt[v] || 0) + 1;
    return Object.keys(cnt).sort((a, b) => { const x = key(a), y = key(b); return x < y ? -1 : x > y ? 1 : 0; })
      .map(v => `<option value="${esc(v)}">${esc(v)} (${cnt[v]})</option>`).join("");
  };
  const b = (f, label, cnt, on) => `<button class="${on ? "on" : ""}" onclick="uf('${f}',this)">${label}<em>${cnt}</em></button>`;
  return page("Lockstep - пользователи", `<h1>Пользователи</h1>
<div class="sub">Нажмите на строку, чтобы открыть компьютер, установки и журнал. «В сети» - программа запущена сейчас (версия 2.4.0+). «Установлена» - старая версия, она не сообщает, запущена ли программа.</div>
<div class="tools"><div class="seg" id="ufl">${b("all", "Все", users.length, 1)}${b("online", "В сети", n(u => u.online))}${b("inst", "Установлена", n(u => u.active))}
${b("removed", "Удалили", n(u => !u.active))}${b("nonick", "Без никнейма", n(u => u.noNick))}${b("vm", "Проверки антивирусом", n(u => u.sandbox))}${b("ban", "Заблокированы", n(u => u.banned))}</div>
<select class="q" id="uver" onchange="filterUsers()" style="min-width:0;width:auto"><option value="">Все версии</option>${optsOf(users.map(u => u.version || ""), v => -verNum(v))}</select>
<select class="q" id="ucc" onchange="filterUsers()" style="min-width:0;width:auto"><option value="">Все страны</option>${optsOf(users.map(u => u.country || ""), c => c)}</select>
<select class="q" id="uper" onchange="filterUsers()" style="min-width:0;width:auto"><option value="">За всё время</option><option value="a1">Активны за сутки</option><option value="a7">Активны за 7 дней</option><option value="a30">Активны за 30 дней</option><option value="n7">Новые за 7 дней</option><option value="n30">Новые за 30 дней</option></select>
<input class="q" id="uq" placeholder="Поиск: ник, имя, город, IP, провайдер, видеокарта..." oninput="filterUsers()"><span class="s">показано: <span id="ushown">${users.length}</span></span></div>
<div class="p" style="overflow-x:auto;padding:6px 8px"><table class="srt"><tr><th title="Нажмите, чтобы отсортировать">Никнейм</th><th>Имя</th><th>Версия</th><th>Страна</th><th>Впервые</th><th>Активность</th><th title="Установок / запусков">Уст. / запусков</th><th>Статус</th></tr>
${table || '<tr><td colspan="8" class="s">пока нет данных</td></tr>'}</table></div>`, { key, tab: "users", unread: (await navCounts(db)).n });
}

async function handleUser(req, env) {
  const url = new URL(req.url), key = url.searchParams.get("key"), uid = String(url.searchParams.get("u") || "");
  if (!authed(url, env)) return new Response("Not found", { status: 404 });
  if (!HEX.test(uid)) return new Response("Not found", { status: 404 });
  const db = env.DB;
  await ensureSchema(db);
  const now = Date.now();
  const allRows = (await db.prepare(`SELECT * FROM installs ORDER BY first_seen`).all()).results || [];
  const keys = userKeys(allRows);
  const target = keys.get(uid);
  const rows = target ? allRows.filter(r => keys.get(r.id) === target) : [];
  if (!rows.length) return new Response("Not found", { status: 404 });
  const u = groupUsers(rows, now)[0];
  const bans = (await db.prepare(`SELECT * FROM bans ORDER BY ts DESC`).all()).results || [];
  u.bans = userBan(u, bans);
  u.banned = u.bans.length > 0;
  u.banFull = u.bans.some(b => b.full);
  const ids = rows.map(r => r.id);
  const marks = ids.map((_, i) => "?" + (i + 2)).join(",");
  const log = (await db.prepare(`SELECT * FROM log WHERE uid = ?1 OR install IN (${marks}) ORDER BY ts DESC LIMIT 500`)
    .bind(uid, ...ids).all()).results || [];
  const k = encodeURIComponent(key);
  const inst = rows.map((r, i) => `<tr class="${r.uninstalled_at ? "off" : ""}"><td>${i + 1}</td><td>${fmt(r.first_seen)}</td>
<td>${r.uninstalled_at ? fmt(r.uninstalled_at) : "-"}</td><td>${esc(r.version || "")}</td><td>${r.starts || 0}</td>
<td>${r.uninstalled_at ? "удалена" : "установлена"}</td></tr>`).join("");
  const lg = log.map(e => `<tr><td>${fmt(e.ts)}</td><td><span class="tag ${e.ev}">${EV_RU[e.ev] || e.ev}</span></td>
<td>${esc(e.version || "")}</td><td>${esc(e.country || "")}</td></tr>`).join("");
  const ufb = (await db.prepare(`SELECT rowid AS rid, * FROM feedback WHERE (uid = ?1 OR install IN (${marks})) AND deleted_at IS NULL ORDER BY ts DESC LIMIT 50`)
    .bind(uid, ...ids).all()).results || [];
  const iph = (await db.prepare(`SELECT * FROM ips WHERE uid = ?1 OR uid IN (${marks}) ORDER BY last DESC LIMIT 10`).bind(uid, ...ids).all()).results || [];
  const fpN = [u.fp_u, u.fp_m, u.fp_v].filter(Boolean).length;
  const by = b => [b.device || b.fp_u || b.fp_m || b.fp_v ? "ПК" : "", b.ip ? "IP " + b.ip : ""].filter(Boolean).join(" и ");
  const banHtml = u.banned ? `<div class="p banbox" style="margin-bottom:16px"><h3 style="color:#ffb3ba">⛔ ${u.banFull ? "Заблокирован полностью" : "Заблокирована обратная связь"}</h3>
${u.bans.map(b => `<div style="margin-bottom:8px">Причина: <b>${esc(b.reason || "не указана")}</b><div class="s">${fmt(b.ts)} · по: ${esc(by(b))}${b.uid !== u.uid ? " · совпадение с блокировкой пользователя " + esc(b.nick || b.uid.slice(0, 8)) : ""}</div></div>`).join("")}
<div class="s" style="margin:6px 0 12px">${u.banFull ? "При запуске программа покажет причину и закроется (действует в течение 5 минут у уже запущенной программы)." : "Программа работает, но отправить обратную связь нельзя."} Версии до 2.4.1 блокировку не проверяют.</div>
<button class="btn" onclick="banAct('${u.uid}','unban')">Снять блокировку</button></div>`
    : `<div class="p" style="margin-bottom:16px"><h3>Блокировка</h3><div class="frm">
<label><input type="radio" name="bk" value="1" checked> Полностью - программа покажет причину и закроется</label>
<label><input type="radio" name="bk" value="0"> Только обратная связь - таймер работает, сообщения не принимаются</label>
<label><input type="checkbox" id="bip"> Также по IP${u.ip ? " (" + esc(u.ip) + ")" : ""}</label>
<div class="warn">IP часто общий у многих абонентов (мобильный интернет) и меняется - блокируйте по IP, только если понимаете риск.</div>
<input type="text" id="breason" maxlength="200" placeholder="Причина - ее увидит пользователь">
<div><button class="btn ban" onclick="banAct('${u.uid}','ban')">Заблокировать</button></div>
<div class="s">Блокировка по ПК: номер компьютера и отпечаток (${fpN ? fpN + " из 3" : "нет - версия до 2.4.1"}). Переустановка программы ее не снимает.</div></div></div>`;
  const netHtml = `<div class="p"><h3>Сеть</h3><table>
<tr><td class="s">IP</td><td>${esc(u.ip || "-")}</td></tr><tr><td class="s">Город</td><td>${esc([u.city, u.region].filter(Boolean).join(", ") || "-")}</td></tr>
<tr><td class="s">Провайдер</td><td>${esc(u.org || "-")}</td></tr><tr><td class="s">Отпечаток ПК</td><td>${fpN ? fpN + " из 3 признаков" : "нет (версия до 2.4.1)"}</td></tr></table>
${iph.length ? `<div class="lbl" style="margin-top:14px">История IP</div><table><tr><th>IP</th><th>Город</th><th>Провайдер</th><th>Последний раз</th><th>Раз</th></tr>
${iph.map(r => `<tr><td>${esc(r.ip)}</td><td>${esc(r.city || "-")}</td><td title="${esc(r.org || "")}" style="max-width:180px;overflow:hidden;text-overflow:ellipsis">${esc(r.org || "-")}</td><td>${fmt(r.last)}</td><td>${r.n}</td></tr>`).join("")}</table>` : '<div class="s" style="margin-top:8px">IP собирается с версии сервера 2.4.1</div>'}</div>`;
  const title = u.nick || u.name || "Пользователь без никнейма";
  const onlineLine = u.online ? `в сети · сигнал ${ago(u.onlineAt, now)}` : u.state === "removed" ? u.status
    : u.tracked ? `не в сети${u.stoppedAt ? " · закрыл программу " + ago(u.stoppedAt, now) : ""}` : "установлена (версия не сообщает, запущена ли программа)";
  return page(`Lockstep - ${title}`, `<div class="sub"><a href="/stats/users?key=${k}">← ко всем пользователям</a></div>
<h1>${esc(title)}${u.name && u.nick ? ` <span class="s" style="font-size:16px">${esc(u.name)}</span>` : ""}${userTags(u)}</h1>
<div class="sub"><span class="st"><span class="dot ${u.state === "online" ? "on" : u.state === "removed" ? "rm" : "off"}"></span>${esc(onlineLine)}</span>
 · версия ${esc(u.version || "-")} · ${esc(u.country || "")} · ${u.lang === "en" ? "English" : u.lang === "de" ? "Deutsch" : "Русский"}</div>
${banHtml}${u.sandbox ? '<div class="p" style="margin-bottom:16px;border-color:#5a4a1d;background:#1c1910">Похоже на автоматическую проверку антивирусом: виртуальная видеокарта/процессор и никнейм не введен. Такие записи не учитываются в цифрах на обзоре.</div>' : ""}
<div class="g">${card("Впервые", `<span style="font-size:20px">${fmt(u.first)}</span>`, "первая установка")}${card("Последняя активность", `<span style="font-size:20px">${fmt(u.last)}</span>`, ago(u.last, now))}
${card("Установок", u.installs.length, "включая переустановки")}${card("Запусков", u.starts, "за все время")}</div>
<div class="two" style="margin-bottom:16px"><div class="p"><h3>Компьютер</h3><table>
<tr><td class="s">Процессор</td><td>${esc(u.cpu || "-")}</td></tr><tr><td class="s">Видеокарта</td><td>${esc(u.gpu || "-")}</td></tr>
<tr><td class="s">ОЗУ</td><td>${u.ram ? u.ram + " ГБ" : "-"}</td></tr><tr><td class="s">Windows</td><td>${esc(u.os || "-")}</td></tr>
<tr><td class="s">Экран</td><td>${esc(u.res || "-")}${u.hz ? ", " + u.hz + " Гц" : ""}${u.mon > 1 ? ", мониторов: " + u.mon : ""}</td></tr>
<tr><td class="s">Язык Windows</td><td>${esc(u.sl || "-")}</td></tr><tr><td class="s">Часовой пояс</td><td>${esc(u.tz || "-")}</td></tr>
<tr><td class="s">Синхронизация</td><td>${u.ntp == null ? "-" : u.ntp < 0 ? "нет NTP" : "±" + u.ntp + " мс"}</td></tr></table></div>
<div class="p"><h3>Настройки программы</h3>${u.cfg ? `<table>
<tr><td class="s">Звуковой отсчет</td><td>${u.cfg.snd ? "включен" : "выключен"}</td></tr><tr><td class="s">Звук</td><td>${SOUNDS[u.cfg.sty] || "-"}</td></tr>
<tr><td class="s">Секунда старта</td><td>:${String(u.cfg.tgt).padStart(2, "0")}</td></tr><tr><td class="s">Тема</td><td>${u.cfg.thm ? "светлая" : "темная"}</td></tr>
<tr><td class="s">Компактный режим</td><td>${u.cfg.cmp ? "да" : "нет"}</td></tr><tr><td class="s">Только поверх игры</td><td>${u.cfg.game ? "да" : "нет"}</td></tr>
<tr><td class="s">Размер оверлея</td><td>${u.cfg.scl}%</td></tr></table>` : '<div class="s">нет данных - появятся после запуска версии 2.3.3+</div>'}</div></div>
<div class="two" style="margin-bottom:16px">${netHtml}</div>
<div class="p" style="margin-bottom:16px;overflow-x:auto"><h3>Установки</h3><table><tr><th>#</th><th>Установил</th><th>Удалил</th><th>Версия</th><th>Запусков</th><th>Статус</th></tr>${inst}</table></div>
${ufb.length ? `<h2>Обратная связь от пользователя</h2>${ufb.map(f => fbCard(f, k, now)).join("")}` : ""}
<div class="p" style="overflow-x:auto"><h3>Журнал событий <span class="s">последние 500</span></h3><table><tr><th>Время</th><th>Событие</th><th>Версия</th><th>Страна</th></tr>
${lg || '<tr><td colspan="4" class="s">журнал ведется с версии сервера 2.3.3 - более ранних событий здесь нет</td></tr>'}</table></div>`,
    { key, tab: "users", unread: (await navCounts(db)).n });
}

// --- обратная связь: карточка и управление ---
const FB_ST = ["Новое", "Прочитано", "В работе", "Решено"];
function fbCard(f, k, now) {
  const st = f.status || 0, del = !!f.deleted_at, rid = f.rid;
  const btn = (a, label, cls = "") => `<button class="btn ${cls}" onclick="fa(${rid},'${a}')">${label}</button>`;
  const acts = del ? btn("restore", "↩ Восстановить", "ok") + btn("purge", "Удалить навсегда", "danger")
    : (st === 0 ? btn("read", "✓ Прочитано") : btn("unread", "Отметить новым")) +
      (st !== 2 ? btn("progress", "⚙ В работу") : "") + (st !== 3 ? btn("done", "✔ Решено", "ok") : "") +
      `<button class="btn" onclick="noteEdit(${rid})">✎ ${f.note ? "Изменить заметку" : "Заметка"}</button>` +
      `<span style="flex:1"></span>` + btn("delete", "🗑 В корзину", "danger");
  return `<div class="fb ${st === 0 && !del ? "new" : ""}" id="fb${rid}">
<div class="fbh"><span class="tag cat${f.cat}">${esc(FB_CATS[f.cat] || "?")}</span>${del ? '<span class="pill del">В корзине</span>' : `<span class="pill s${st}">${FB_ST[st]}</span>`}
<span class="s">#${rid} · ${fmt(f.ts)} · ${ago(f.ts, now)}</span><span class="sp"></span>
${del ? "" : `<button class="btn star ${f.fav ? "on" : ""}" title="${f.fav ? "Убрать из избранного" : "В избранное"}" onclick="fa(${rid},'${f.fav ? "unfav" : "fav"}')">${f.fav ? "★" : "☆"}</button>`}</div>
<div class="lbl">Тема</div><div class="subj">${esc(f.subject)}</div>
<div class="lbl">Обращение</div><div class="body">${esc(f.body)}</div>
${f.contact ? `<div class="lbl">Как связаться</div><div class="subj">${esc(f.contact)}</div>` : ""}
${fbFilesHtml(f, k)}
<div class="meta"><span>От: <b><a href="/stats/u?key=${k}&u=${esc(f.uid)}">${esc(f.nick)}</a></b>${f.name ? " (" + esc(f.name) + ")" : ""}</span>
<span>Версия: <b>${esc(f.version)}</b></span><span>Страна: <b>${esc(f.country)}</b></span><span>Язык: <b>${f.lang === "en" ? "English" : f.lang === "de" ? "Deutsch" : "Русский"}</b></span></div>
${f.note ? `<div class="note"><b>Моя заметка</b>${esc(f.note)}</div>` : ""}
<div class="ned" id="ned${rid}"><textarea maxlength="1000" placeholder="Заметка для себя: что сделано, в какой версии исправлено...">${esc(f.note || "")}</textarea>
<div style="display:flex;gap:6px;margin-top:6px"><button class="btn pri" onclick="noteSave(${rid})">Сохранить заметку</button><button class="btn" onclick="noteEdit(${rid})">Отмена</button></div></div>
<div class="acts">${acts}</div></div>`;
}

const FB_VIEWS = {
  inbox: { t: "Входящие", w: "deleted_at IS NULL AND status <> 3" },  // решенные уходят во вкладку "Решено"
  new: { t: "Новые", w: "deleted_at IS NULL AND status = 0" },
  fav: { t: "Избранное", w: "deleted_at IS NULL AND fav = 1" },
  progress: { t: "В работе", w: "deleted_at IS NULL AND status = 2" },
  done: { t: "Решено", w: "deleted_at IS NULL AND status = 3" },
  trash: { t: "Корзина", w: "deleted_at IS NOT NULL" },
};
async function fbCounts(db) {
  const r = await db.prepare(`SELECT
    SUM(deleted_at IS NULL AND status <> 3) inbox, SUM(deleted_at IS NULL AND status = 0) new, SUM(deleted_at IS NULL AND fav = 1) fav,
    SUM(deleted_at IS NULL AND status = 2) progress, SUM(deleted_at IS NULL AND status = 3) done, SUM(deleted_at IS NOT NULL) trash FROM feedback`).first() || {};
  const o = {};
  for (const v of Object.keys(FB_VIEWS)) o[v] = r[v] || 0;
  return o;
}

async function handleFbPage(req, env) {
  const url = new URL(req.url), key = url.searchParams.get("key");
  if (!authed(url, env)) return new Response("Not found", { status: 404 });
  const db = env.DB;
  await ensureSchema(db);
  const now = Date.now();
  const view = FB_VIEWS[url.searchParams.get("v")] ? url.searchParams.get("v") : "inbox";
  const cat = url.searchParams.get("c"), q = (url.searchParams.get("q") || "").trim().slice(0, 80), sort = url.searchParams.get("s") === "old" ? "ASC" : "DESC";
  let where = FB_VIEWS[view].w;
  const args = [];
  if (cat !== null && /^[0-9]$/.test(cat)) { args.push(Number(cat)); where += ` AND cat = ?${args.length}`; }
  if (q) { args.push("%" + q + "%"); where += ` AND (subject LIKE ?${args.length} OR body LIKE ?${args.length} OR nick LIKE ?${args.length} OR note LIKE ?${args.length})`; }
  const rows = await fbAttachFiles(db, (await db.prepare(`SELECT rowid AS rid, * FROM feedback WHERE ${where} ORDER BY ts ${sort} LIMIT 300`).bind(...args).all()).results || []);
  const counts = await fbCounts(db);
  const ccount = Object.fromEntries(((await db.prepare(`SELECT cat, COUNT(*) n FROM feedback WHERE ${FB_VIEWS[view].w} GROUP BY cat`).all()).results || []).map(r => [r.cat, r.n]));
  const k = encodeURIComponent(key);
  const link = (o) => {
    const p = new URLSearchParams({ key, v: view });
    if (cat !== null) p.set("c", cat);
    if (q) p.set("q", q);
    if (sort === "ASC") p.set("s", "old");
    for (const [a, b] of Object.entries(o)) b === null ? p.delete(a) : p.set(a, b);
    return "/stats/fb?" + p.toString();
  };
  const views = Object.entries(FB_VIEWS).map(([v, o]) => `<a class="${v === view ? "on" : ""}" href="${link({ v, c: null })}">${v === "fav" ? "★ " : v === "trash" ? "🗑 " : ""}${o.t}<em data-cnt="${v}">${counts[v]}</em></a>`).join("");
  const cats = `<a class="${cat === null ? "on" : ""}" href="${link({ c: null })}">Все категории</a>` +
    FB_CATS.map((c, i) => `<a class="${cat === String(i) ? "on" : ""}" href="${link({ c: String(i) })}">${c}<em>${ccount[i] || 0}</em></a>`).join("");
  const emptyText = { inbox: "входящих нет - всё решено или в корзине", new: "новых сообщений нет - всё прочитано", fav: "в избранном пусто - нажмите ☆ у сообщения",
    progress: "сейчас ничего не в работе", done: "решенных пока нет", trash: "корзина пуста" }[view];
  return page("Lockstep - обратная связь", `<div style="display:flex;align-items:flex-end;gap:12px;flex-wrap:wrap;margin-bottom:18px"><div><h1>Обратная связь</h1>
<div class="sub" style="margin:0">Сообщения из программы. Отмечайте прочитанные, добавляйте в избранное, ведите статус и заметки.</div></div><span style="flex:1"></span>
${counts.new && view !== "trash" ? `<button class="btn" onclick="fa(0,'readall')">✓ Отметить все прочитанными</button>` : ""}
${view === "trash" && counts.trash ? `<button class="btn danger" onclick="if(confirm('Очистить корзину навсегда?'))fa(0,'emptytrash')">Очистить корзину</button>` : ""}</div>
<div class="seg" style="margin-bottom:10px">${views}</div>
<div class="tools"><div class="seg">${cats}</div></div>
<form class="tools" method="get" action="/stats/fb"><input type="hidden" name="key" value="${esc(key)}"><input type="hidden" name="v" value="${view}">
${cat !== null ? `<input type="hidden" name="c" value="${esc(cat)}">` : ""}<input class="q" name="q" value="${esc(q)}" placeholder="Поиск по теме, тексту, нику, заметке...">
<button class="btn">Найти</button>${q ? `<a href="${link({ q: null })}">сбросить</a>` : ""}<span style="flex:1"></span>
<div class="seg"><a class="${sort === "DESC" ? "on" : ""}" href="${link({ s: null })}">Сначала новые</a><a class="${sort === "ASC" ? "on" : ""}" href="${link({ s: "old" })}">Сначала старые</a></div></form>
${rows.length ? rows.map(f => fbCard(f, k, now)).join("") : `<div class="p empty">${emptyText}${q || cat !== null ? " (с учетом фильтра)" : ""}</div>`}`,
    { key, tab: "fb", unread: counts.new, view });
}

// POST /stats/fb/act?key=...  {rid, a, view, note}
async function handleFbAct(req, env) {
  const url = new URL(req.url);
  if (!authed(url, env)) return new Response("Not found", { status: 404 });
  let b;
  try { b = await req.json(); } catch { return new Response("bad json", { status: 400 }); }
  const db = env.DB;
  await ensureSchema(db);
  const now = Date.now(), rid = Number(b.rid), a = String(b.a || "");
  const SQL = {
    read: ["status = 1", "Отмечено прочитанным"], unread: ["status = 0", "Отмечено как новое"], progress: ["status = 2", "Взято в работу"],
    done: ["status = 3", "Отмечено решенным"], fav: ["fav = 1", "Добавлено в избранное"], unfav: ["fav = 0", "Убрано из избранного"],
    delete: ["deleted_at = ?2", "Перемещено в корзину"], restore: ["deleted_at = NULL", "Восстановлено"], note: ["note = ?2", "Заметка сохранена"],
  };
  let msg = "Готово";
  if (a === "readall") {
    await db.prepare(`UPDATE feedback SET status = 1 WHERE status = 0 AND deleted_at IS NULL`).run();
    msg = "Все отмечены прочитанными";
  } else if (a === "emptytrash") {
    await fbFilesDeleteFor(env, "deleted_at IS NOT NULL");
    await db.prepare(`DELETE FROM feedback WHERE deleted_at IS NOT NULL`).run();
    msg = "Корзина очищена";
  } else if (a === "purge") {
    if (!Number.isInteger(rid)) return new Response("bad data", { status: 400 });
    await fbFilesDeleteFor(env, "rowid = ?1 AND deleted_at IS NOT NULL", rid);
    await db.prepare(`DELETE FROM feedback WHERE rowid = ?1 AND deleted_at IS NOT NULL`).bind(rid).run();
    msg = "Удалено навсегда";
  } else if (SQL[a] && Number.isInteger(rid)) {
    const [set, m] = SQL[a];
    const arg = a === "delete" ? now : a === "note" ? (String(b.note || "").replace(/[\u0000-\u0009\u000b-\u001f\u007f]/g, "").trim().slice(0, 1000) || null) : null;
    const st = db.prepare(`UPDATE feedback SET ${set} WHERE rowid = ?1`);
    await (set.includes("?2") ? st.bind(rid, arg) : st.bind(rid)).run();
    msg = m;
  } else return new Response("bad data", { status: 400 });
  const counts = await fbCounts(db);
  let html = null, keep = false;
  if (Number.isInteger(rid) && rid > 0 && a !== "purge") {
    const f = await db.prepare(`SELECT rowid AS rid, * FROM feedback WHERE rowid = ?1`).bind(rid).first();
    if (f) await fbAttachFiles(db, [f]);
    if (f) {
      html = fbCard(f, encodeURIComponent(url.searchParams.get("key")), now);
      const v = String(b.view || "");
      keep = v === "trash" ? !!f.deleted_at : !f.deleted_at && (v === "new" ? f.status === 0 : v === "fav" ? f.fav === 1 :
        v === "progress" ? f.status === 2 : v === "done" ? f.status === 3 : true);
    }
  }
  return new Response(JSON.stringify({ ok: true, msg, html, keep, counts }), { headers: { "content-type": "application/json", "cache-control": "no-store" } });
}

// ---------- вложения обратной связи (Cloudflare R2, привязка FILES) ----------
// Программа сначала загружает каждый файл (POST /fb/up), получает его id, потом отправляет сообщение со списком id.
// Лимиты: до 5 файлов в сообщении, до 8 МБ каждый, до 20 МБ всего; не больше 5 сообщений с вложениями в час с одного ПК.
// Разрешены картинки, текст (txt, log, ini, json, csv) и zip; исполняемые файлы - нет. Хранятся 90 дней.
const FB_FILE_MAX = 8 * 1024 * 1024, FB_FILES_TOTAL = 20 * 1024 * 1024, FB_FILES_N = 5, FB_FILES_PER_HOUR = 5, FB_FILE_DAYS = 90;
const FB_TEXT_EXT = new Set(["txt", "log", "ini", "json", "csv"]);
const FB_BAD_EXT = /\.(exe|dll|bat|cmd|com|ps1|psm1|vbs|vbe|js|jse|wsf|wsh|msi|msp|scr|pif|cpl|jar|lnk|reg|hta|sys|drv|ocx|appx|msix)$/i;
let fbFilesReady = false;
async function ensureFbFiles(db) {
  if (fbFilesReady) return;
  await db.batch([
    db.prepare(`CREATE TABLE IF NOT EXISTS fb_files (fid TEXT PRIMARY KEY, ts INTEGER, uid TEXT, name TEXT, size INTEGER, type TEXT, fb INTEGER)`),
    db.prepare(`CREATE INDEX IF NOT EXISTS fb_files_fb ON fb_files (fb)`),
    db.prepare(`CREATE INDEX IF NOT EXISTS fb_files_uid ON fb_files (uid, ts)`),
  ]);
  fbFilesReady = true;
}
// тип по содержимому файла, а не по названию; null - не разрешено
function fbSniff(buf, name) {
  const b = new Uint8Array(buf.slice(0, 16));
  const ext = (name.match(/\.([a-z0-9]{1,8})$/i) || [])[1]?.toLowerCase() || "";
  const at = (i, s) => s.split("").every((c, k) => b[i + k] === c.charCodeAt(0));
  if (b[0] === 0x4d && b[1] === 0x5a) return null;  // MZ - исполняемый файл, как его ни назови
  if (b[0] === 0x89 && at(1, "PNG")) return "image/png";
  if (b[0] === 0xff && b[1] === 0xd8 && b[2] === 0xff) return "image/jpeg";
  if (at(0, "GIF8")) return "image/gif";
  if (at(0, "RIFF") && at(8, "WEBP")) return "image/webp";
  if (at(0, "BM")) return "image/bmp";
  if (b[0] === 0x50 && b[1] === 0x4b && b[2] === 0x03 && b[3] === 0x04 && ext === "zip") return "application/zip";
  if (FB_TEXT_EXT.has(ext)) {  // текст: без нулевых байт, корректный UTF-8
    const all = new Uint8Array(buf);
    if (all.includes(0)) return null;
    try { new TextDecoder("utf-8", { fatal: true }).decode(all); } catch { return null; }
    return ext === "json" ? "application/json" : ext === "csv" ? "text/csv" : "text/plain";
  }
  return null;
}
function fbSafeName(n) {
  n = String(n || "").normalize("NFC").replace(/[\u0000-\u001f\u007f\\/:*?"<>|]/g, "_").trim().slice(-80);
  return n || "file";
}
// уборка: старше 90 дней и не прикрепленные к сообщению за сутки
async function fbFilesCleanup(env, now) {
  const db = env.DB;
  const old = ((await db.prepare(`SELECT fid FROM fb_files WHERE ts < ?1 OR (fb IS NULL AND ts < ?2) LIMIT 50`)
    .bind(now - FB_FILE_DAYS * DAY, now - DAY).all()).results) || [];
  if (!old.length) return;
  await env.FILES.delete(old.map(r => "fb/" + r.fid));
  await db.batch(old.map(r => db.prepare(`DELETE FROM fb_files WHERE fid = ?1`).bind(r.fid)));
}
async function fbFilesDeleteFor(env, where, ...args) {
  if (!env.FILES) return;
  const db = env.DB;
  await ensureFbFiles(db);
  const rows = ((await db.prepare(`SELECT fid FROM fb_files WHERE fb IN (SELECT rowid FROM feedback WHERE ${where})`).bind(...args).all()).results) || [];
  for (let i = 0; i < rows.length; i += 500) await env.FILES.delete(rows.slice(i, i + 500).map(r => "fb/" + r.fid));
  if (rows.length) await db.prepare(`DELETE FROM fb_files WHERE fb IN (SELECT rowid FROM feedback WHERE ${where})`).bind(...args).run();
}
// POST /fb/up?id=<установка>&d=<устройство>&n=<имя файла>  тело - сам файл
async function handleFbUpload(req, env) {
  if (!env.FILES) return new Response("files off", { status: 503 });
  const url = new URL(req.url);
  const id = String(url.searchParams.get("id") || ""), dev = HEX.test(String(url.searchParams.get("d") || "")) ? url.searchParams.get("d") : null;
  if (!HEX.test(id)) return new Response("bad data", { status: 400 });
  const name = fbSafeName(url.searchParams.get("n"));
  if (FB_BAD_EXT.test(name)) return new Response("type", { status: 415 });
  const len = Number(req.headers.get("content-length") || 0);
  if (len > FB_FILE_MAX) return new Response("too big", { status: 413 });
  const buf = await req.arrayBuffer();
  if (!buf.byteLength || buf.byteLength > FB_FILE_MAX) return new Response("too big", { status: 413 });
  const type = fbSniff(buf, name);
  if (!type) return new Response("type", { status: 415 });
  const db = env.DB, now = Date.now(), uid = dev || id;
  await ensureSchema(db);
  await ensureFbFiles(db);
  const ban = await findBan(db, uid, dev, { u: null, m: null, v: null }, netOf(req).ip);
  if (ban && !ban.full) return new Response("banned", { status: 403 });  // полностью заблокированным вложения можно - для обжалования
  // не больше 5 сообщений с вложениями в час: файлов за час - не больше 5×5
  const n = (await db.prepare(`SELECT COUNT(*) n FROM fb_files WHERE uid = ?1 AND ts > ?2`).bind(uid, now - 3600000).first()) || {};
  if ((n.n || 0) >= FB_FILES_N * FB_FILES_PER_HOUR) return new Response("too many", { status: 429 });
  const fid = randHex(16);
  await env.FILES.put("fb/" + fid, buf, { httpMetadata: { contentType: type } });
  await db.prepare(`INSERT INTO fb_files (fid, ts, uid, name, size, type) VALUES (?1, ?2, ?3, ?4, ?5, ?6)`).bind(fid, now, uid, name, buf.byteLength, type).run();
  try { await fbFilesCleanup(env, now); } catch {}
  return new Response(JSON.stringify({ id: fid }), { headers: { "content-type": "application/json" } });
}
// GET /stats/file?key=...&f=<id> - открыть вложение из панели
async function handleFbFile(req, env) {
  const url = new URL(req.url);
  if (!authed(url, env) || !env.FILES) return new Response("Not found", { status: 404 });
  const fid = String(url.searchParams.get("f") || "");
  if (!/^[0-9a-f]{32}$/.test(fid)) return new Response("Not found", { status: 404 });
  const db = env.DB;
  await ensureFbFiles(db);
  const r = await db.prepare(`SELECT * FROM fb_files WHERE fid = ?1`).bind(fid).first();
  const o = r && await env.FILES.get("fb/" + fid);
  if (!o) return new Response("Not found", { status: 404 });
  const img = r.type.startsWith("image/");
  return new Response(o.body, { headers: {
    "content-type": img ? r.type : r.type === "application/zip" ? "application/zip" : "text/plain; charset=utf-8",
    "content-disposition": `${img && url.searchParams.get("dl") !== "1" ? "inline" : "attachment"}; filename*=UTF-8''${encodeURIComponent(r.name)}`,
    "x-content-type-options": "nosniff", "content-security-policy": "default-src 'none'", "cache-control": "private, max-age=3600" } });
}
// вложения для карточек панели
async function fbAttachFiles(db, rows) {
  if (!rows.length) return rows;
  await ensureFbFiles(db);
  const ids = rows.map(r => r.rid);
  const files = [];
  for (let i = 0; i < ids.length; i += 90) {
    const part = ids.slice(i, i + 90);
    files.push(...(((await db.prepare(`SELECT fid, name, size, type, fb FROM fb_files WHERE fb IN (${part.map((_, k) => "?" + (k + 1)).join(",")})`).bind(...part).all()).results) || []));
  }
  const by = {};
  for (const f of files) (by[f.fb] = by[f.fb] || []).push(f);
  for (const r of rows) r.files = by[r.rid] || [];
  return rows;
}
function fbFilesHtml(f, k) {
  if (!f.files || !f.files.length) return "";
  const kb = n => n >= 1048576 ? (n / 1048576).toFixed(1) + " МБ" : Math.max(1, Math.round(n / 1024)) + " КБ";
  return `<div class="lbl">Вложения (${f.files.length})</div><div style="display:flex;gap:10px;flex-wrap:wrap;margin:4px 0 10px">` + f.files.map(x => {
    const u = `/stats/file?key=${k}&f=${x.fid}`;
    return x.type.startsWith("image/")
      ? `<a href="${u}" target="_blank" title="${esc(x.name)}" style="display:block;border-radius:10px;overflow:hidden;border:1px solid rgba(255,255,255,.12)"><img src="${u}" alt="${esc(x.name)}" style="display:block;height:110px;max-width:220px;object-fit:cover"></a>`
      : `<a href="${u}&dl=1" class="btn" title="Скачать">📎 ${esc(x.name)} · ${kb(x.size)}</a>`;
  }).join("") + `</div>`;
}

// обратная связь из программы: все поля обязательны; не больше 10 сообщений в сутки с одного компьютера
async function handleFeedback(req, env) {
  let b;
  try { b = await req.json(); } catch { return new Response("bad json", { status: 400 }); }
  const id = String(b.id || ""), dev = HEX.test(String(b.d || "")) ? String(b.d) : null;
  const clean = (x, n) => String(x || "").replace(/[\u0000-\u0009\u000b-\u001f\u007f]/g, "").trim().slice(0, n);
  const nick = clean(b.k, 32), name = clean(b.n, 32), subject = clean(b.s, 80), body = clean(b.t, 2000), contact = clean(b.m, 100);
  const cat = Number.isInteger(b.c) && b.c >= 0 && b.c < FB_CATS.length ? b.c : -1;
  const v = String(b.v || ""), l = String(b.l || "");
  if (!HEX.test(id) || nick.length < 3 || cat < 0 || subject.length < 5 || body.length < 20 || !/^[0-9.]{1,12}$/.test(v) || !/^(ru|en|de)$/.test(l))
    return new Response("bad data", { status: 400 });
  const now = Date.now(), uid = dev || id;
  const db = env.DB;
  await ensureSchema(db);
  const net = netOf(req);
  const ban = await findBan(db, uid, dev, fpOf(b), net.ip);
  // полная блокировка: можно только обжаловать (окно блокировки -> "Написать автору"), не больше 3 сообщений в сутки;
  // блокировка обратной связи - писать нельзя совсем
  const appeal = !!(ban && ban.full && b.ap === 1);
  if (ban && !appeal) return new Response(JSON.stringify({ ban: { full: ban.full ? 1 : 0, reason: ban.reason || "" } }), { status: 403, headers: { "content-type": "application/json; charset=utf-8" } });
  const recent = (await db.prepare(`SELECT COUNT(*) n FROM feedback WHERE uid = ?1 AND ts > ?2`).bind(uid, now - DAY).first()) || {};
  if ((recent.n || 0) >= (appeal ? 3 : 10)) return new Response("too many", { status: 429 });
  // вложения: только свои, еще не прикрепленные, не больше 5 и 20 МБ вместе; сообщений с вложениями - не больше 5 в час
  const fids = Array.isArray(b.f) ? [...new Set(b.f.map(String).filter(x => /^[0-9a-f]{32}$/.test(x)))] : [];
  if (fids.length > FB_FILES_N) return new Response("too many files", { status: 413 });
  if (fids.length) {
    await ensureFbFiles(db);
    const fr = ((await db.prepare(`SELECT fid, size FROM fb_files WHERE uid = ?1 AND fb IS NULL AND fid IN (${fids.map((_, k) => "?" + (k + 2)).join(",")})`)
      .bind(uid, ...fids).all()).results) || [];
    if (fr.length !== fids.length) return new Response("bad files", { status: 400 });
    if (fr.reduce((a, x) => a + x.size, 0) > FB_FILES_TOTAL) return new Response("too big", { status: 413 });
    const hr = (await db.prepare(`SELECT COUNT(DISTINCT fb) n FROM fb_files WHERE uid = ?1 AND fb IS NOT NULL AND ts > ?2`).bind(uid, now - 3600000).first()) || {};
    if ((hr.n || 0) >= FB_FILES_PER_HOUR) return new Response("too many", { status: 429 });
  }
  const ins = await db.prepare(`INSERT INTO feedback (ts, uid, install, nick, name, cat, subject, body, version, lang, country, contact)
      VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12)`)
    .bind(now, uid, id, nick, name, cat, appeal ? ("[Обжалование блокировки] " + subject).slice(0, 120) : subject, body, v, l,
      (req.cf && req.cf.country) || "??", contact || null).run();
  if (fids.length) {
    const rid = ins.meta.last_row_id;
    await db.batch(fids.map(f => db.prepare(`UPDATE fb_files SET fb = ?1 WHERE fid = ?2 AND uid = ?3`).bind(rid, f, uid)));
  }
  return new Response(null, { status: 204 });
}


// место из профиля Steam так, как его показывает сам Steam: "Город, Регион, Страна" (что указано).
// Названия берем из справочника Steam Community; ответы кэшируются на неделю на стороне Cloudflare.
async function steamLocQuery(path) {
  try {
    const r = await fetch("https://steamcommunity.com/actions/QueryLocations/" + path, { cf: { cacheTtl: 604800, cacheEverything: true } });
    if (!r.ok) return [];
    const j = await r.json();
    return Array.isArray(j) ? j : [];
  } catch { return []; }
}
async function steamLocation(cc, state, city) {
  const sc = /^[A-Za-z0-9]{1,8}$/.test(String(state || "")) ? String(state) : "", cid = Number(city) || 0;
  const country = ((await steamLocQuery("")).find(x => x.countrycode === cc) || {}).countryname || "";
  let st = "", ct = "";
  if (sc) {
    st = ((await steamLocQuery(cc + "/")).find(x => x.statecode === sc) || {}).statename || "";
    if (cid) ct = ((await steamLocQuery(cc + "/" + sc)).find(x => Number(x.cityid) === cid) || {}).cityname || "";
  }
  return [ct, st, country].map(x => String(x).trim()).filter((x, i, a) => x && a.indexOf(x) === i).join(", ").slice(0, 120);
}

// POST /stats/ban?key=...  {u, a: "ban"|"unban", full, ip, reason}
async function handleBan(req, env) {
  const url = new URL(req.url);
  if (!authed(url, env)) return new Response("Not found", { status: 404 });
  let b;
  try { b = await req.json(); } catch { return new Response("bad json", { status: 400 }); }
  const uid = String(b.u || "");
  if (!HEX.test(uid)) return new Response("bad data", { status: 400 });
  const db = env.DB;
  await ensureSchema(db);
  const now = Date.now();
  const { users } = await loadUsers(db, now);
  const u = users.find(x => x.uid === uid);
  if (!u) return new Response("Not found", { status: 404 });
  if (b.a === "unban") {
    // свои блокировки - удалить; чужая блокировка, совпавшая только по общему IP, - снять с нее IP (сама она остается)
    const ids = new Set(u.installs.map(r => r.id).concat([uid]));
    const devs = new Set(u.installs.map(r => r.device).filter(Boolean));
    const fps = new Set(u.installs.flatMap(r => [r.fp_u, r.fp_m, r.fp_v]).filter(Boolean));
    const st = [];
    for (const x of u.bans) {
      const own = ids.has(x.uid) || (x.device && devs.has(x.device)) || [x.fp_u, x.fp_m, x.fp_v].some(f => f && fps.has(f));
      st.push(own ? db.prepare(`DELETE FROM bans WHERE rid = ?1`).bind(x.rid) : db.prepare(`UPDATE bans SET ip = NULL WHERE rid = ?1`).bind(x.rid));
    }
    if (st.length) await db.batch(st);
    return new Response(JSON.stringify({ ok: true }), { headers: { "content-type": "application/json" } });
  }
  if (b.a !== "ban") return new Response("bad data", { status: 400 });
  const reason = String(b.reason || "").replace(/[\u0000-\u001f\u007f]/g, " ").trim().slice(0, 200);
  const latest = [...u.installs].sort((x, y) => (y.last_seen || 0) - (x.last_seen || 0));
  const pick = f => (latest.find(r => r[f]) || {})[f] || null;
  const st = [];
  // одна строка на каждую установку без номера компьютера (старые версии) + основная строка с ПК и отпечатком
  st.push(db.prepare(`INSERT INTO bans (uid, nick, device, fp_u, fp_m, fp_v, ip, full, reason, ts) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10)`)
    .bind(uid, u.nick || null, pick("device"), pick("fp_u"), pick("fp_m"), pick("fp_v"), b.ip ? u.ip || null : null, b.full ? 1 : 0, reason, now));
  for (const r of u.installs) if (!r.device && r.id !== uid)
    st.push(db.prepare(`INSERT INTO bans (uid, nick, full, reason, ts) VALUES (?1, ?2, ?3, ?4, ?5)`).bind(r.id, u.nick || null, b.full ? 1 : 0, reason, now));
  await db.batch(st);
  return new Response(JSON.stringify({ ok: true }), { headers: { "content-type": "application/json" } });
}


// ================= Аккаунты и друзья (тестовая версия) =================
// Вход: через Steam (OpenID) или Discord (OAuth). Паролей нет.
// Привязки внутри аккаунта: Steam, Discord, Telegram (через бота), Twitch, YouTube (Google).
// Программа не принимает данные входа сама: она открывает браузер со страницей провайдера и
// раз в 2 секунды спрашивает сервер, завершен ли вход (POST /a/auth/poll).
//
// POST /a/auth/start  {mode:"login"|"link", p:"steam|discord|telegram|twitch|youtube", k, d, id}
//                     -> {code, url}  (для telegram: {code, url:"https://t.me/<бот>?start=l_<code>"})
// GET  /a/go?c=<code>               -> переход на страницу входа провайдера
// GET  /a/cb/<provider>             -> ответ провайдера; показывает страницу "Готово"
// POST /a/auth/poll   {code}        -> {st:"wait"} | {st:"ok", token} | {st:"err", err}
// POST /a/tg/confirm  {code, tg_id, name}, заголовок X-Bot-Key: <TG_BOT_KEY>  - вызывает бот
// GET  /a/me                        -> {id, nick, links:[{p, name}]}
// POST /a/nick        {nick}
// POST /a/unlink      {p}
// POST /a/logout
// POST /a/friends     {act:"add", nick} | {act:"accept"|"decline"|"remove"|"cancel", id}
// GET  /a/suggest                   -> друзья из Steam, у которых есть аккаунт (нужен STEAM_API_KEY)
// POST /a/hb          {game:0|1, raid:"<64 hex>"|""} -> статусы друзей, запросы в друзья
// Авторизация: заголовок Authorization: Bearer <token>. В базе хранится только SHA-256 токена.
//
// Переменные окружения (секреты), все необязательные:
//   STEAM_API_KEY                        - имена профилей Steam и подсказки "друзья из Steam"
//   DISCORD_CLIENT_ID, DISCORD_CLIENT_SECRET
//   TWITCH_CLIENT_ID, TWITCH_CLIENT_SECRET
//   GOOGLE_CLIENT_ID, GOOGLE_CLIENT_SECRET   (YouTube)
//   TG_BOT_NAME (без @), TG_BOT_KEY      - привязка Telegram через бота
// Адреса возврата для OAuth-приложений: https://<адрес worker>/a/cb/discord | /a/cb/twitch | /a/cb/youtube

const A_ONLINE_MS = 3 * 60000;          // "в сети", если сигнал был не позже 3 минут назад
const A_SEEN_WRITE_MS = 2 * 60000;      // время "в сети" пишем в базу не чаще раза в 2 минуты
const A_STEAM_TTL = 2 * 60000;          // статус Steam обновляем не чаще раза в 2 минуты
const A_RAID_TTL = 3 * 3600000;         // код рейда старше 3 часов не сравниваем
const A_PENDING_MS = 10 * 60000;        // на вход в браузере - 10 минут
const A_LOGIN = new Set(["steam", "discord"]);
const A_PROVIDERS = ["steam", "discord", "telegram", "twitch", "youtube"];
const A_NAMES = { steam: "Steam", discord: "Discord", telegram: "Telegram", twitch: "Twitch", youtube: "YouTube" };
const NICK_RE = /^[0-9A-Za-zЀ-ӿ](?:[0-9A-Za-zЀ-ӿ]|[_.-](?=[0-9A-Za-zЀ-ӿ]))*$/u;

let accReady = false;
async function ensureAcc(db) {
  if (accReady) return;
  await db.batch([
    db.prepare(`CREATE TABLE IF NOT EXISTS acc (id TEXT PRIMARY KEY, nick TEXT, nick_lc TEXT UNIQUE, created INTEGER, seen INTEGER,
      game INTEGER DEFAULT 0, raid TEXT, raid_at INTEGER, device TEXT, uid TEXT, ver TEXT, banned INTEGER DEFAULT 0)`),
    db.prepare(`CREATE TABLE IF NOT EXISTS acc_links (provider TEXT, ext_id TEXT, acc TEXT, name TEXT, ts INTEGER, PRIMARY KEY (provider, ext_id))`),
    db.prepare(`CREATE INDEX IF NOT EXISTS acc_links_acc ON acc_links (acc)`),
    db.prepare(`CREATE TABLE IF NOT EXISTS acc_sessions (th TEXT PRIMARY KEY, acc TEXT, created INTEGER, last INTEGER, device TEXT)`),
    db.prepare(`CREATE INDEX IF NOT EXISTS acc_sessions_acc ON acc_sessions (acc)`),
    db.prepare(`CREATE TABLE IF NOT EXISTS acc_pending (code TEXT PRIMARY KEY, mode TEXT, provider TEXT, acc TEXT, created INTEGER,
      status INTEGER DEFAULT 0, token TEXT, err TEXT, nick TEXT, device TEXT, uid TEXT)`),
    db.prepare(`CREATE TABLE IF NOT EXISTS acc_friends (a TEXT, b TEXT, status INTEGER, ts INTEGER, PRIMARY KEY (a, b))`),
    db.prepare(`CREATE INDEX IF NOT EXISTS acc_friends_b ON acc_friends (b)`),
    // история рейдов: для "рейдов вместе" (совпавший отпечаток кода) и статистики профиля
    db.prepare(`CREATE TABLE IF NOT EXISTS acc_raids (acc TEXT, raid TEXT, start INTEGER, end INTEGER)`),
    db.prepare(`CREATE INDEX IF NOT EXISTS acc_raids_acc ON acc_raids (acc, start)`),
    db.prepare(`CREATE INDEX IF NOT EXISTS acc_raids_raid ON acc_raids (raid)`),
  ]);
  // аватарка из Steam (добавлено позже - для уже созданной таблицы)
  for (const col of ["avatar TEXT", "av_at INTEGER", "idle INTEGER DEFAULT 0", "loc INTEGER DEFAULT 0", "steam_st INTEGER DEFAULT 0", "steam_at INTEGER DEFAULT 0",
      "raids INTEGER DEFAULT 0", "raid_min REAL DEFAULT 0", "sper_min REAL DEFAULT 0", "wk TEXT",
      // из Steam для профиля: открыт ли профиль, страна, текущая игра; часы в ARC Raiders
      "st_vis INTEGER DEFAULT 0", "st_cc TEXT", "st_loc TEXT", "st_gid TEXT", "st_game TEXT", "st_sum_at INTEGER DEFAULT 0",
      "arc_ok INTEGER DEFAULT 0", "arc_min INTEGER DEFAULT 0", "arc_2w INTEGER DEFAULT 0", "arc_last INTEGER DEFAULT 0", "arc_at INTEGER DEFAULT 0",
      "st_created INTEGER DEFAULT 0", "st_level INTEGER DEFAULT -1", "st_vac INTEGER DEFAULT 0", "st_gban INTEGER DEFAULT 0",
      "st_ban_days INTEGER DEFAULT 0", "st_comm INTEGER DEFAULT 0", "st_bans_ok INTEGER DEFAULT 0", "st_x_at INTEGER DEFAULT 0",
      "about TEXT", "nick_at INTEGER DEFAULT 0", "down INTEGER DEFAULT 0",
      "hp INTEGER", "ar INTEGER DEFAULT 0", "an INTEGER DEFAULT 0"]) {
    try { await db.prepare(`ALTER TABLE acc ADD COLUMN ${col}`).run(); } catch {}
  }
  accReady = true;
}

const J = (o, status = 200) => new Response(JSON.stringify(o), { status, headers: { "content-type": "application/json; charset=utf-8", "cache-control": "no-store" } });
const hex = buf => [...new Uint8Array(buf)].map(b => b.toString(16).padStart(2, "0")).join("");
function randHex(n) { const a = new Uint8Array(n); crypto.getRandomValues(a); return hex(a); }
async function sha256(s) { return hex(await crypto.subtle.digest("SHA-256", new TextEncoder().encode(s))); }
const clean = (s, n) => String(s || "").replace(/[\u0000-\u001f\u007f]/g, " ").trim().slice(0, n);
async function readJson(req) { try { return await req.json(); } catch { return {}; } }

function nickError(n) {
  if (!n) return "Введите никнейм";
  if (n.length < 3) return "Никнейм: минимум 3 символа";
  if (n.length > 20) return "Никнейм: максимум 20 символов";
  if (!NICK_RE.test(n)) return "Только буквы, цифры и _ - . (не в начале и не в конце, не два подряд)";
  if (!/[A-Za-zЀ-ӿ]/u.test(n)) return "Нужна хотя бы одна буква";
  return null;
}

async function authAcc(req, db) {
  const h = req.headers.get("authorization") || "";
  const m = h.match(/^Bearer ([0-9a-f]{64})$/);
  if (!m) return null;
  const th = await sha256(m[1]);
  const s = await db.prepare(`SELECT s.th, s.last, a.* FROM acc_sessions s JOIN acc a ON a.id = s.acc WHERE s.th = ?1`).bind(th).first();
  if (!s || s.banned) return null;
  const now = Date.now();
  if (now - (s.last || 0) > 6 * 3600000) await db.prepare(`UPDATE acc_sessions SET last = ?1 WHERE th = ?2`).bind(now, th).run();
  return s;
}

async function links(db, accId) {
  const r = (await db.prepare(`SELECT provider p, name FROM acc_links WHERE acc = ?1`).bind(accId).all()).results || [];
  return r.map(x => ({ p: x.p, name: x.name || "" }));
}

// свободный ник: желаемый, иначе желаемый + цифры
async function freeNick(db, want) {
  let base = nickError(want) ? "Raider" : want;
  if (base.length > 16) base = base.slice(0, 16);
  for (let i = 0; i < 12; i++) {
    const n = i === 0 && !nickError(want) ? want : base + String(Math.floor(100 + Math.random() * 9900));
    if (nickError(n)) continue;
    const t = await db.prepare(`SELECT 1 FROM acc WHERE nick_lc = ?1`).bind(n.toLowerCase()).first();
    if (!t) return n;
  }
  return "Raider" + randHex(3);
}

// ---------- вход и привязка ----------
async function aStart(req, env, db, origin) {
  const b = await readJson(req);
  const mode = b.mode === "link" ? "link" : "login";
  const p = String(b.p || "");
  if (!A_PROVIDERS.includes(p)) return J({ err: "неизвестный способ входа" }, 400);
  if (p === "telegram") return J({ err: "Привязка Telegram больше не поддерживается" }, 400);
  let acc = null;
  if (mode === "login") {
    if (!A_LOGIN.has(p)) return J({ err: "войти можно только через Steam или Discord" }, 400);
  } else {
    acc = await authAcc(req, db);
    if (!acc) return J({ err: "нужно войти в аккаунт" }, 401);
  }
  if (!providerReady(p, env)) return J({ err: `${A_NAMES[p]} пока не подключен на сервере` }, 400);
  const code = randHex(16);
  const now = Date.now();
  await db.batch([
    db.prepare(`DELETE FROM acc_pending WHERE created < ?1`).bind(now - A_PENDING_MS),
    db.prepare(`INSERT INTO acc_pending (code, mode, provider, acc, created, nick, device, uid) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8)`)
      .bind(code, mode, p, acc ? acc.id : null, now, clean(b.k, 20), clean(b.d, 40), clean(b.id, 40)),
  ]);
  const url = providerUrl(p, code, env, origin) || `${origin}/a/go?c=${code}`;
  return J({ code, url });
}

function providerReady(p, env) {
  if (p === "steam") return true;
  if (p === "discord") return !!(env.DISCORD_CLIENT_ID && env.DISCORD_CLIENT_SECRET);
  if (p === "twitch") return !!(env.TWITCH_CLIENT_ID && env.TWITCH_CLIENT_SECRET);
  if (p === "youtube") return !!(env.GOOGLE_CLIENT_ID && env.GOOGLE_CLIENT_SECRET);
  if (p === "telegram") return !!(env.TG_BOT_NAME && env.TG_BOT_KEY);
  return false;
}

async function aGo(url, env, db, origin) {
  const code = url.searchParams.get("c") || "";
  const pd = /^[0-9a-f]{32}$/.test(code) ? await db.prepare(`SELECT * FROM acc_pending WHERE code = ?1`).bind(code).first() : null;
  if (!pd || Date.now() - pd.created > A_PENDING_MS || pd.status) return accPage("Ссылка устарела", "Начните вход заново в программе Lockstep.", false);
  const to = providerUrl(pd.provider, code, env, origin);
  if (!to) return accPage("Ошибка", "Этот способ не открывается в браузере.", false);
  return Response.redirect(to, 302);
}

// прямая ссылка на страницу входа Steam/Discord/...: программа открывает ее сразу, без промежуточного /a/go
function providerUrl(provider, code, env, origin) {
  const pd = { provider };
  const cb = `${origin}/a/cb/${pd.provider}`;
  let to;
  if (pd.provider === "steam") {
    const q = new URLSearchParams({
      "openid.ns": "http://specs.openid.net/auth/2.0", "openid.mode": "checkid_setup",
      "openid.return_to": `${cb}?c=${code}`, "openid.realm": origin,
      "openid.identity": "http://specs.openid.net/auth/2.0/identifier_select",
      "openid.claimed_id": "http://specs.openid.net/auth/2.0/identifier_select",
    });
    to = `https://steamcommunity.com/openid/login?${q}`;
  } else if (pd.provider === "discord") {
    to = `https://discord.com/oauth2/authorize?` + new URLSearchParams({ client_id: env.DISCORD_CLIENT_ID, response_type: "code",
      redirect_uri: cb, scope: "identify", state: code });
  } else if (pd.provider === "twitch") {
    to = `https://id.twitch.tv/oauth2/authorize?` + new URLSearchParams({ client_id: env.TWITCH_CLIENT_ID, response_type: "code",
      redirect_uri: cb, scope: "", state: code });
  } else if (pd.provider === "youtube") {
    to = `https://accounts.google.com/o/oauth2/v2/auth?` + new URLSearchParams({ client_id: env.GOOGLE_CLIENT_ID, response_type: "code",
      redirect_uri: cb, scope: "https://www.googleapis.com/auth/youtube.readonly", state: code, prompt: "select_account" });
  } else return null;
  return to;
}

async function aCallback(url, env, db, origin, provider) {
  const code = url.searchParams.get(provider === "steam" ? "c" : "state") || "";
  const pd = /^[0-9a-f]{32}$/.test(code) ? await db.prepare(`SELECT * FROM acc_pending WHERE code = ?1`).bind(code).first() : null;
  if (!pd || pd.provider !== provider || Date.now() - pd.created > A_PENDING_MS || pd.status)
    return accPage("Ссылка устарела", "Начните вход заново в программе Lockstep.", false);
  let ext = null, name = "", avatar = "";
  try {
    if (provider === "steam") {
      ext = await steamVerify(url, `${origin}/a/cb/steam`);
      if (ext) { const sp = await steamProfile(env, ext); name = sp.name; avatar = sp.avatar; }
    } else {
      const c = url.searchParams.get("code");
      if (!c) return await fail(db, pd, "Вход отменен");
      const r = await oauthIdentity(env, provider, c, `${origin}/a/cb/${provider}`);
      if (r) { ext = r.id; name = r.name; }
    }
  } catch (e) {
    return await fail(db, pd, "Сервис входа не ответил, попробуйте еще раз");
  }
  if (!ext) return await fail(db, pd, "Не удалось подтвердить вход");
  const res = await finishLink(db, pd, provider, String(ext), name, avatar);
  if (res.err) return accPage("Не получилось", res.err, false);
  return accPage(pd.mode === "login" ? "Вход выполнен" : `${A_NAMES[provider]} привязан`, "Можно закрыть эту вкладку и вернуться в Lockstep.", true);
}

async function fail(db, pd, err) {
  await db.prepare(`UPDATE acc_pending SET status = 2, err = ?1 WHERE code = ?2`).bind(err, pd.code).run();
  return accPage("Не получилось", err, false);
}

// общий финал: вход (найти/создать аккаунт и выдать токен) или привязка
async function finishLink(db, pd, provider, ext, name, avatar = "") {
  const now = Date.now();
  const owner = await db.prepare(`SELECT acc FROM acc_links WHERE provider = ?1 AND ext_id = ?2`).bind(provider, ext).first();
  if (pd.mode === "link") {
    if (owner && owner.acc !== pd.acc) {
      const err = `Этот ${A_NAMES[provider]} уже привязан к другому аккаунту Lockstep`;
      await db.prepare(`UPDATE acc_pending SET status = 2, err = ?1 WHERE code = ?2`).bind(err, pd.code).run();
      return { err };
    }
    const st0 = [
      db.prepare(`DELETE FROM acc_links WHERE acc = ?1 AND provider = ?2`).bind(pd.acc, provider),
      db.prepare(`INSERT INTO acc_links (provider, ext_id, acc, name, ts) VALUES (?1, ?2, ?3, ?4, ?5)`).bind(provider, ext, pd.acc, clean(name, 64), now),
      db.prepare(`UPDATE acc_pending SET status = 1 WHERE code = ?1`).bind(pd.code),
    ];
    if (provider === "steam" && avatar) st0.push(db.prepare(`UPDATE acc SET avatar = ?1, av_at = ?2 WHERE id = ?3`).bind(avatar, now, pd.acc));
    await db.batch(st0);
    return {};
  }
  let accId = owner ? owner.acc : null;
  const st = [];
  if (accId) {
    const a = await db.prepare(`SELECT banned FROM acc WHERE id = ?1`).bind(accId).first();
    if (a && a.banned) {
      const err = "Доступ к аккаунту ограничен";
      await db.prepare(`UPDATE acc_pending SET status = 2, err = ?1 WHERE code = ?2`).bind(err, pd.code).run();
      return { err };
    }
    st.push(db.prepare(`UPDATE acc_links SET name = ?1 WHERE provider = ?2 AND ext_id = ?3`).bind(clean(name, 64), provider, ext));
    if (provider === "steam" && avatar) st.push(db.prepare(`UPDATE acc SET avatar = ?1, av_at = ?2 WHERE id = ?3`).bind(avatar, now, accId));
  } else {
    accId = randHex(16);
    // новый аккаунт: ник, который уже был в программе (обновились со старой версии) - в приоритете;
    // нет его или он не подходит - из имени Steam/Discord. Занят - freeNick добавит цифры.
    const own = pd.nick && !nickError(pd.nick) ? pd.nick : "";
    const want = own || nickFromSteam(name) || "";
    const nick = await freeNick(db, want);
    st.push(db.prepare(`INSERT INTO acc (id, nick, nick_lc, created, seen, device, uid, avatar, av_at) VALUES (?1, ?2, ?3, ?4, ?4, ?5, ?6, ?7, ?8)`)
      .bind(accId, nick, nick.toLowerCase(), now, pd.device || null, pd.uid || null, avatar || null, avatar ? now : null));
    st.push(db.prepare(`INSERT INTO acc_links (provider, ext_id, acc, name, ts) VALUES (?1, ?2, ?3, ?4, ?5)`).bind(provider, ext, accId, clean(name, 64), now));
  }
  const token = randHex(32);
  st.push(db.prepare(`INSERT INTO acc_sessions (th, acc, created, last, device) VALUES (?1, ?2, ?3, ?3, ?4)`).bind(await sha256(token), accId, now, pd.device || null));
  st.push(db.prepare(`UPDATE acc_pending SET status = 1, token = ?1, acc = ?2 WHERE code = ?3`).bind(token, accId, pd.code));
  await db.batch(st);
  return {};
}

async function steamVerify(url, cbBase) {
  const p = url.searchParams;
  if (p.get("openid.mode") !== "id_res") return null;
  if (!(p.get("openid.return_to") || "").startsWith(cbBase + "?")) return null;
  if (p.get("openid.op_endpoint") !== "https://steamcommunity.com/openid/login") return null;
  const body = new URLSearchParams();
  for (const [k, v] of p) if (k.startsWith("openid.")) body.set(k, v);
  body.set("openid.mode", "check_authentication");
  const r = await fetch("https://steamcommunity.com/openid/login", { method: "POST", body,
    headers: { "content-type": "application/x-www-form-urlencoded" } });
  const t = await r.text();
  if (!/is_valid\s*:\s*true/.test(t)) return null;
  const m = (p.get("openid.claimed_id") || "").match(/^https:\/\/steamcommunity\.com\/openid\/id\/(\d{17})$/);
  return m ? m[1] : null;
}

// имя и аватарка профиля Steam: через Web API, если задан STEAM_API_KEY, иначе из публичного XML профиля
// любой поддомен steamstatic.com (сейчас Steam отдает avatars.fastly.steamstatic.com) или старый steamcdn
const AV_RE = /^https:\/\/(([a-z0-9-]+\.)+steamstatic\.com|steamcdn-a\.akamaihd\.net)\/[0-9a-zA-Z_./-]{10,200}$/;
async function steamProfile(env, sid) {
  let name = "", avatar = "";
  try {
    if (env.STEAM_API_KEY) {
      const r = await fetch(`https://api.steampowered.com/ISteamUser/GetPlayerSummaries/v2/?key=${env.STEAM_API_KEY}&steamids=${sid}`);
      const p = ((await r.json()).response?.players || [])[0] || {};
      name = p.personaname || "";
      avatar = p.avatarfull || p.avatarmedium || "";
    } else {
      const x = await (await fetch(`https://steamcommunity.com/profiles/${sid}/?xml=1`, { headers: { "user-agent": "ArcSync" } })).text();
      const g = tag => { const m = x.match(new RegExp(`<${tag}>(?:<!\\[CDATA\\[)?([\\s\\S]*?)(?:\\]\\]>)?</${tag}>`)); return m ? m[1].trim() : ""; };
      name = g("steamID");
      avatar = g("avatarFull") || g("avatarMedium");
    }
  } catch {}
  if (!AV_RE.test(avatar)) avatar = "";
  return { name: clean(name, 64), avatar };
}
// данные Steam для профиля: сводка (страна, во что играет) - не чаще раза в минуту,
// часы в ARC Raiders - раз в 30 минут. Скрытый профиль или игровая информация - честно отдаем "скрыто".
const ARC_APP = 1808500;
async function steamExtra(env, db, u, sid, now) {
  if (!sid) return u;
  if (!env.STEAM_API_KEY) return Object.assign({}, u, { arc_ok: -3 });  // на сервере не задан ключ Steam API
  const set = {};
  const key = env.STEAM_API_KEY;
  const get = async url => {
    const r = await fetch(url);
    if (!r.ok) throw new Error("HTTP " + r.status);
    return r.json();
  };
  // сводка: открыт ли профиль, страна, во что играет, дата создания аккаунта - не чаще раза в минуту
  if (now - (u.st_sum_at || 0) > 60000) {
    try {
      const p = ((await get(`https://api.steampowered.com/ISteamUser/GetPlayerSummaries/v2/?key=${key}&steamids=${sid}`)).response?.players || [])[0];
      if (p) {
        set.st_vis = p.communityvisibilitystate === 3 ? 3 : 1;
        set.st_cc = /^[A-Z]{2}$/.test(p.loccountrycode || "") ? p.loccountrycode : "";
        set.st_loc = set.st_cc ? (await steamLocation(set.st_cc, p.locstatecode, p.loccityid)) || (u.st_cc === set.st_cc ? u.st_loc || "" : "") : "";
        set.st_gid = String(p.gameid || "").slice(0, 24);
        set.st_game = clean(p.gameextrainfo || "", 80);
        set.st_created = p.timecreated || 0;
      }
    } catch (e) { console.log("steam summary", sid, String(e)); }
    set.st_sum_at = now;
  }
  // часы в ARC Raiders - раз в 30 минут; если Steam не ответил - снова через 5 минут
  if (now - (u.arc_at || 0) > (u.arc_ok === -2 ? 5 : 30) * 60000) {
    try {
      const ij = encodeURIComponent(JSON.stringify({ steamid: sid, appids_filter: [ARC_APP], include_played_free_games: true }));
      const resp = (await get(`https://api.steampowered.com/IPlayerService/GetOwnedGames/v1/?key=${key}&input_json=${ij}`)).response || {};
      const g = (resp.games || []).find(x => x.appid === ARC_APP);
      if (g) Object.assign(set, { arc_ok: 1, arc_min: g.playtime_forever || 0, arc_2w: g.playtime_2weeks || 0, arc_last: g.rtime_last_played || 0 });
      else set.arc_ok = "game_count" in resp ? 2 : -1;  // 2 - игры нет на аккаунте, -1 - игровая информация скрыта
    } catch (e) { set.arc_ok = -2; console.log("steam games", sid, String(e)); }
    set.arc_at = now;
  }
  // уровень Steam и баны - раз в 6 часов (меняются редко)
  if (now - (u.st_x_at || 0) > 6 * 3600000) {
    try {
      const lv = (await get(`https://api.steampowered.com/IPlayerService/GetSteamLevel/v1/?key=${key}&steamid=${sid}`)).response || {};
      set.st_level = typeof lv.player_level === "number" ? lv.player_level : -1;
    } catch (e) { console.log("steam level", sid, String(e)); }
    try {
      const b = ((await get(`https://api.steampowered.com/ISteamUser/GetPlayerBans/v1/?key=${key}&steamids=${sid}`)).players || [])[0];
      if (b) Object.assign(set, { st_vac: b.NumberOfVACBans || 0, st_gban: b.NumberOfGameBans || 0, st_ban_days: b.DaysSinceLastBan || 0,
        st_comm: b.CommunityBanned ? 1 : 0, st_bans_ok: 1 });
    } catch (e) { console.log("steam bans", sid, String(e)); }
    set.st_x_at = now;
  }
  const keys = Object.keys(set);
  if (keys.length) {
    await db.prepare(`UPDATE acc SET ${keys.map((k, i) => `${k} = ?${i + 1}`).join(", ")} WHERE id = ?${keys.length + 1}`)
      .bind(...keys.map(k => set[k]), u.id).run();
    return Object.assign({}, u, set);
  }
  return u;
}
async function steamName(env, sid) { return (await steamProfile(env, sid)).name; }

// ник из имени Steam: пробелы -> "_", остальное, что не подходит под правила, выбрасываем
// похожие на латиницу символы из "красивых" ников: STΛNISLΛV -> STANISLAV
const LOOKALIKE = { "Λ": "A", "λ": "a", "Δ": "A", "Σ": "E", "Ξ": "E", "Ø": "O", "ø": "o", "Θ": "O", "Ð": "D", "đ": "d", "¥": "Y", "Ł": "L", "ł": "l",
  "ß": "ss", "Ƨ": "S", "Я": "R", "Ι": "I", "Ν": "N", "Κ": "K", "Μ": "M", "Τ": "T", "Ρ": "P", "Χ": "X", "Η": "H", "Β": "B", "Ζ": "Z", "Α": "A", "Ε": "E", "Ο": "O" };
function nickFromSteam(name) {
  let raw = String(name || "").normalize("NFKC").replace(/[^\s]/gu, ch => LOOKALIKE[ch] ?? ch);
  raw = raw.normalize("NFKD").replace(/([A-Za-z])[\u0300-\u036f]+/g, "$1").normalize("NFC");  // é -> e (только латиница: й и ё не трогаем)
  if (/^(\S\s+){2,}\S$/u.test(raw.trim())) raw = raw.replace(/\s+/g, "");  // "S T A N" - буквы через пробел -> одним словом
  let n = raw.replace(/\s+/g, "_").replace(/[^0-9A-Za-z\u0400-\u04FF_.-]/gu, "");
  n = n.replace(/[_.-]{2,}/g, "_").replace(/^[_.-]+|[_.-]+$/g, "").slice(0, 20).replace(/[_.-]+$/, "");
  return nickError(n) ? "" : n;
}

async function oauthIdentity(env, p, code, redirect) {
  const cfg = {
    discord: { tok: "https://discord.com/api/oauth2/token", id: env.DISCORD_CLIENT_ID, sec: env.DISCORD_CLIENT_SECRET },
    twitch: { tok: "https://id.twitch.tv/oauth2/token", id: env.TWITCH_CLIENT_ID, sec: env.TWITCH_CLIENT_SECRET },
    youtube: { tok: "https://oauth2.googleapis.com/token", id: env.GOOGLE_CLIENT_ID, sec: env.GOOGLE_CLIENT_SECRET },
  }[p];
  if (!cfg) return null;
  const r = await fetch(cfg.tok, { method: "POST", headers: { "content-type": "application/x-www-form-urlencoded" },
    body: new URLSearchParams({ client_id: cfg.id, client_secret: cfg.sec, grant_type: "authorization_code", code, redirect_uri: redirect }) });
  const t = await r.json();
  if (!t.access_token) return null;
  const auth = { authorization: `Bearer ${t.access_token}` };
  if (p === "discord") {
    const u = await (await fetch("https://discord.com/api/users/@me", { headers: auth })).json();
    return u.id ? { id: u.id, name: u.global_name || u.username || "" } : null;
  }
  if (p === "twitch") {
    const u = await (await fetch("https://api.twitch.tv/helix/users", { headers: { ...auth, "client-id": cfg.id } })).json();
    const x = u.data && u.data[0];
    return x ? { id: x.id, name: x.display_name || x.login || "" } : null;
  }
  if (p === "youtube") {
    const u = await (await fetch("https://www.googleapis.com/youtube/v3/channels?part=snippet&mine=true", { headers: auth })).json();
    const x = u.items && u.items[0];
    return x ? { id: x.id, name: (x.snippet && x.snippet.title) || "" } : null;
  }
  return null;
}

async function aPoll(req, db) {
  const b = await readJson(req);
  const code = String(b.code || "");
  if (!/^[0-9a-f]{32}$/.test(code)) return J({ st: "err", err: "bad code" }, 400);
  const pd = await db.prepare(`SELECT * FROM acc_pending WHERE code = ?1`).bind(code).first();
  if (!pd || Date.now() - pd.created > A_PENDING_MS) return J({ st: "err", err: "Время входа истекло, попробуйте еще раз" });
  if (pd.status === 0) return J({ st: "wait" });
  await db.prepare(`DELETE FROM acc_pending WHERE code = ?1`).bind(code).run();
  if (pd.status === 2) return J({ st: "err", err: pd.err || "Не получилось" });
  return J({ st: "ok", token: pd.token || "" });
}

// бот подтверждает привязку Telegram: пользователь открыл t.me/<бот>?start=l_<code>
async function aTgConfirm(req, env, db) {
  if (!env.TG_BOT_KEY || req.headers.get("x-bot-key") !== env.TG_BOT_KEY) return J({ err: "forbidden" }, 403);
  const b = await readJson(req);
  const code = String(b.code || "").replace(/^l_/, "");
  const pd = /^[0-9a-f]{32}$/.test(code) ? await db.prepare(`SELECT * FROM acc_pending WHERE code = ?1`).bind(code).first() : null;
  if (!pd || pd.provider !== "telegram" || pd.status || Date.now() - pd.created > A_PENDING_MS) return J({ err: "Ссылка устарела, начните привязку заново в программе" });
  const id = String(b.tg_id || "");
  if (!/^\d{3,20}$/.test(id)) return J({ err: "bad id" }, 400);
  const r = await finishLink(db, pd, "telegram", id, clean(b.name, 64));
  return J(r.err ? { err: r.err } : { ok: true });
}

// ник можно менять раз в 30 дней (первый ник из Steam/Discord не считается)
const NICK_EVERY_MS = 30 * 86400000;
const nickNext = acc => (acc.nick_at ? acc.nick_at + NICK_EVERY_MS : 0);
async function aMe(acc, db) {
  return J({ id: acc.id, nick: acc.nick, av: acc.avatar || "", links: await links(db, acc.id), nickNext: nickNext(acc) });
}

async function aNick(req, acc, db) {
  const b = await readJson(req);
  const n = clean(b.nick, 32);
  const e = nickError(n);
  if (e) return J({ err: e });
  if (n === acc.nick) return J({ ok: true, nick: n, nickNext: nickNext(acc) });
  const now = Date.now(), next = nickNext(acc);
  // только регистр букв ("raider" -> "Raider") - можно в любое время
  const caseOnly = n.toLowerCase() === String(acc.nick || "").toLowerCase();
  if (!caseOnly && next > now) return J({ err: "Никнейм можно менять раз в 30 дней", nickNext: next });
  const t = await db.prepare(`SELECT id FROM acc WHERE nick_lc = ?1`).bind(n.toLowerCase()).first();
  if (t && t.id !== acc.id) return J({ err: "Этот никнейм уже занят" });
  const at = caseOnly ? (acc.nick_at || 0) : now;
  await db.prepare(`UPDATE acc SET nick = ?1, nick_lc = ?2, nick_at = ?3 WHERE id = ?4`).bind(n, n.toLowerCase(), at, acc.id).run();
  return J({ ok: true, nick: n, nickNext: at ? at + NICK_EVERY_MS : 0 });
}

async function aUnlink(req, acc, db) {
  const b = await readJson(req);
  const p = String(b.p || "");
  const ls = await links(db, acc.id);
  if (!ls.find(x => x.p === p)) return J({ err: "Не привязан" });
  if (A_LOGIN.has(p) && ls.filter(x => A_LOGIN.has(x.p) && x.p !== p).length === 0)
    return J({ err: "Нельзя отвязать единственный способ входа. Сначала привяжите Steam или Discord." });
  await db.prepare(`DELETE FROM acc_links WHERE acc = ?1 AND provider = ?2`).bind(acc.id, p).run();
  return J({ ok: true });
}

async function aLogout(req, db) {
  const m = (req.headers.get("authorization") || "").match(/^Bearer ([0-9a-f]{64})$/);
  if (m) await db.prepare(`DELETE FROM acc_sessions WHERE th = ?1`).bind(await sha256(m[1])).run();
  return J({ ok: true });
}

// поиск игроков по нику: только те, кто не в друзьях. Сортировка - насколько ник подходит под запрос:
// точное совпадение, начинается с запроса, запрос с начала слова (после _ . -), запрос внутри, затем похожие (опечатка-две)
function lev(a, b, max) {
  if (Math.abs(a.length - b.length) > max) return max + 1;
  let prev = Array.from({ length: b.length + 1 }, (_, i) => i);
  for (let i = 1; i <= a.length; i++) {
    const cur = [i];
    let best = i;
    for (let j = 1; j <= b.length; j++) {
      cur[j] = Math.min(prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + (a[i - 1] === b[j - 1] ? 0 : 1));
      if (cur[j] < best) best = cur[j];
    }
    if (best > max) return max + 1;
    prev = cur;
  }
  return prev[b.length];
}
// "О себе": до 200 символов, не больше 4 строк
async function aAbout(req, acc, db) {
  const b = await readJson(req);
  let t = String(b.text || "").normalize("NFC").replace(/\r/g, "").replace(/[\u0000-\u0009\u000b-\u001f\u007f\u200b-\u200f\u2028-\u202e]/g, "");
  t = t.split("\n").map(x => x.replace(/\s+/g, " ").trim()).join("\n").replace(/\n{2,}/g, "\n").trim();
  const lines = t.split("\n");
  if (lines.length > 4) t = lines.slice(0, 4).join("\n");
  t = Array.from(t).slice(0, 200).join("");
  await db.prepare(`UPDATE acc SET about = ?1 WHERE id = ?2`).bind(t || null, acc.id).run();
  return J({ ok: true, about: t, msg: "Сохранено" });
}

async function aSearch(req, acc, db) {
  const b = await readJson(req);
  const q = clean(b.q, 32).toLowerCase().replace(/\s+/g, "");
  if (q.length < 2) return J({ users: [] });
  const like = "%" + q.replace(/[\\%_]/g, m => "\\" + m) + "%";
  const sub = ((await db.prepare(`SELECT id, nick, nick_lc, avatar, raids, created FROM acc
      WHERE nick_lc LIKE ?1 ESCAPE '\\' AND banned = 0 AND id != ?2 ORDER BY length(nick_lc) LIMIT 200`).bind(like, acc.id).all()).results) || [];
  const seen = new Set(sub.map(x => x.id));
  // похожие ники (опечатки): кандидаты с той же первой буквой и близкой длиной
  const maxD = q.length <= 4 ? 1 : 2;
  const near = ((await db.prepare(`SELECT id, nick, nick_lc, avatar, raids, created FROM acc
      WHERE nick_lc LIKE ?1 ESCAPE '\\' AND length(nick_lc) BETWEEN ?2 AND ?3 AND banned = 0 AND id != ?4 LIMIT 400`)
    .bind(q[0].replace(/[\\%_]/g, m => "\\" + m) + "%", q.length - maxD, q.length + maxD, acc.id).all()).results) || [];
  const cand = [];
  for (const u of sub) {
    const i = u.nick_lc.indexOf(q);
    const word = i > 0 && /[_.\-]/.test(u.nick_lc[i - 1]);
    cand.push({ u, s: u.nick_lc === q ? 0 : i === 0 ? 1 : word ? 2 : 3 + i / 100 });
  }
  for (const u of near) {
    if (seen.has(u.id)) continue;
    const d = lev(q, u.nick_lc, maxD);
    if (d <= maxD) cand.push({ u, s: 4 + d });
  }
  cand.sort((x, y) => x.s - y.s || Math.abs(x.u.nick_lc.length - q.length) - Math.abs(y.u.nick_lc.length - q.length) ||
    (y.u.raids || 0) - (x.u.raids || 0) || x.u.nick_lc.localeCompare(y.u.nick_lc));
  // связи с найденными: друзей убираем, запросы помечаем
  const top = cand.slice(0, 40);  // D1: не больше 100 параметров в запросе
  const rels = {};
  if (top.length) {
    const ids = top.map(c => c.u.id);
    const ph = ids.map((_, i) => "?" + (i + 2)).join(",");
    const rs = ((await db.prepare(`SELECT a, b, status FROM acc_friends WHERE (a = ?1 AND b IN (${ph})) OR (b = ?1 AND a IN (${ph}))`)
      .bind(acc.id, ...ids).all()).results) || [];
    for (const r of rs) {
      const o = r.a === acc.id ? r.b : r.a;
      rels[o] = r.status === 1 ? 3 : r.a === acc.id ? 1 : 2;
    }
  }
  const users = top.filter(c => rels[c.u.id] !== 3).slice(0, 25).map(c => ({
    id: c.u.id, nick: c.u.nick, av: c.u.avatar || "", raids: c.u.raids || 0, created: c.u.created || 0, rel: rels[c.u.id] || 0,
  }));
  return J({ users });
}

async function aFriends(req, acc, db) {
  const b = await readJson(req);
  const now = Date.now();
  const act = String(b.act || "");
  if (act === "add") {
    const n = clean(b.nick, 32).toLowerCase();
    const byId = /^[0-9a-f]{32}$/.test(String(b.id || "")) ? String(b.id) : "";
    if (!n && !byId) return J({ err: "Введите никнейм друга" });
    const t = byId ? await db.prepare(`SELECT id, nick FROM acc WHERE id = ?1 AND banned = 0`).bind(byId).first()
                   : await db.prepare(`SELECT id, nick FROM acc WHERE nick_lc = ?1 AND banned = 0`).bind(n).first();
    if (!t) return J({ err: "Игрок с таким никнеймом не найден" });
    if (t.id === acc.id) return J({ err: "Это ваш никнейм" });
    const ex = await db.prepare(`SELECT a, b, status FROM acc_friends WHERE (a = ?1 AND b = ?2) OR (a = ?2 AND b = ?1)`).bind(acc.id, t.id).first();
    if (ex && ex.status === 1) return J({ err: `${t.nick} уже у вас в друзьях` });
    if (ex && ex.a === acc.id) return J({ err: "Запрос уже отправлен" });
    if (ex && ex.a === t.id) {  // встречный запрос - сразу дружба
      await db.prepare(`UPDATE acc_friends SET status = 1, ts = ?1 WHERE a = ?2 AND b = ?3`).bind(now, t.id, acc.id).run();
      return J({ ok: true, msg: `${t.nick} теперь у вас в друзьях` });
    }
    const out = await db.prepare(`SELECT COUNT(*) n FROM acc_friends WHERE a = ?1 AND status = 0`).bind(acc.id).first();
    if (out && out.n >= 50) return J({ err: "Слишком много неотвеченных запросов" });
    await db.prepare(`INSERT INTO acc_friends (a, b, status, ts) VALUES (?1, ?2, 0, ?3)`).bind(acc.id, t.id, now).run();
    return J({ ok: true, msg: `Запрос отправлен: ${t.nick}` });
  }
  const id = String(b.id || "");
  if (!/^[0-9a-f]{32}$/.test(id)) return J({ err: "bad id" }, 400);
  if (act === "accept") {
    const r = await db.prepare(`UPDATE acc_friends SET status = 1, ts = ?1 WHERE a = ?2 AND b = ?3 AND status = 0`).bind(now, id, acc.id).run();
    return J(r.meta && r.meta.changes ? { ok: true } : { err: "Запрос не найден" });
  }
  if (act === "decline") {
    await db.prepare(`DELETE FROM acc_friends WHERE a = ?1 AND b = ?2 AND status = 0`).bind(id, acc.id).run();
    return J({ ok: true });
  }
  if (act === "cancel") {
    await db.prepare(`DELETE FROM acc_friends WHERE a = ?1 AND b = ?2 AND status = 0`).bind(acc.id, id).run();
    return J({ ok: true });
  }
  if (act === "remove") {
    await db.prepare(`DELETE FROM acc_friends WHERE ((a = ?1 AND b = ?2) OR (a = ?2 AND b = ?1)) AND status = 1`).bind(acc.id, id).run();
    return J({ ok: true });
  }
  return J({ err: "bad act" }, 400);
}

async function aSuggest(acc, env, db) {
  if (!env.STEAM_API_KEY) return J({ list: [], off: 1 });
  const me = await db.prepare(`SELECT ext_id FROM acc_links WHERE acc = ?1 AND provider = 'steam'`).bind(acc.id).first();
  if (!me) return J({ list: [] });
  let ids = [];
  try {
    const r = await fetch(`https://api.steampowered.com/ISteamUser/GetFriendList/v1/?key=${env.STEAM_API_KEY}&steamid=${me.ext_id}&relationship=friend`);
    const j = await r.json();
    ids = ((j.friendslist && j.friendslist.friends) || []).map(f => f.steamid).filter(s => /^\d{17}$/.test(s));
  } catch { return J({ list: [], private: 1 }); }
  if (!ids.length) return J({ list: [], private: 1 });
  const found = [];
  for (let i = 0; i < ids.length && i < 900; i += 90) {
    const part = ids.slice(i, i + 90);
    const q = `SELECT a.id, a.nick, a.avatar, l.name FROM acc_links l JOIN acc a ON a.id = l.acc WHERE l.provider = 'steam' AND a.banned = 0 AND l.ext_id IN (${part.map((_, k) => "?" + (k + 1)).join(",")})`;
    found.push(...(((await db.prepare(q).bind(...part).all()).results) || []));
  }
  const rel = ((await db.prepare(`SELECT a, b FROM acc_friends WHERE a = ?1 OR b = ?1`).bind(acc.id).all()).results || []);
  const known = new Set(rel.map(r => r.a === acc.id ? r.b : r.a));
  return J({ list: found.filter(f => f.id !== acc.id && !known.has(f.id)).slice(0, 30).map(f => ({ id: f.id, nick: f.nick, name: f.name || "", av: f.avatar || "" })) });
}


// активность по дням: {d: номер дня, m: [минуты за 7 дней, последний - сегодня]}
function weekAdd(json, now, min) {
  const day = Math.floor((now + 5 * 3600000) / 86400000);  // сутки по Астане (UTC+5)
  let w;
  try { w = JSON.parse(json || ""); } catch { w = null; }
  if (!w || !Array.isArray(w.m) || w.m.length !== 7) w = { d: day, m: [0, 0, 0, 0, 0, 0, 0] };
  const shift = Math.max(0, Math.min(7, day - w.d));
  for (let i = 0; i < shift; i++) { w.m.shift(); w.m.push(0); }
  w.d = day;
  w.m[6] = Math.round((w.m[6] + min) * 10) / 10;
  return JSON.stringify(w);
}

function linkUrl(p, ext, name) {
  if (p === "steam") return `https://steamcommunity.com/profiles/${ext}`;
  if (p === "discord") return `https://discord.com/users/${ext}`;
  if (p === "twitch" && /^[A-Za-z0-9_]{3,25}$/.test(name || "")) return `https://www.twitch.tv/${name.toLowerCase()}`;
  if (p === "youtube") return `https://www.youtube.com/channel/${ext}`;
  if (p === "telegram" && /^@?[A-Za-z0-9_]{5,32}$/.test(name || "")) return `https://t.me/${name.replace(/^@/, "")}`;
  return "";
}

// POST /a/profile {id} - свой профиль (id пустой) или друга (только если вы друзья)
async function aProfile(req, acc, db, env) {
  const b = await readJson(req);
  const now = Date.now();
  let id = String(b.id || "");
  let since = 0;
  let rel = 3;  // 3 - друг (или свой), 0 - не друг, 1 - я отправил запрос, 2 - он отправил мне
  if (id && id !== acc.id) {
    if (!/^[0-9a-f]{32}$/.test(id)) return J({ err: "bad id" }, 400);
    const f = await db.prepare(`SELECT a, status, ts FROM acc_friends WHERE (a = ?1 AND b = ?2) OR (a = ?2 AND b = ?1)`).bind(acc.id, id).first();
    if (f && f.status === 1) since = f.ts || 0;
    else rel = !f ? 0 : f.a === acc.id ? 1 : 2;
  } else id = acc.id;
  let u = id === acc.id ? acc : await db.prepare(`SELECT * FROM acc WHERE id = ?1`).bind(id).first();
  if (!u || (rel !== 3 && u.banned)) return J({ err: "Не найден" }, 404);
  const ls = ((await db.prepare(`SELECT provider p, ext_id, name FROM acc_links WHERE acc = ?1`).bind(id).all()).results) || [];
  const sl = ls.find(x => x.p === "steam");
  if (sl) u = await steamExtra(env, db, u, sl.ext_id, now);
  let w;
  try { w = JSON.parse(weekAdd(u.wk, now, 0)); } catch { w = { m: [0, 0, 0, 0, 0, 0, 0] }; }
  const out = { id, nick: u.nick, av: u.avatar || "", created: u.created || 0, since, me: id === acc.id ? 1 : 0, rel, about: u.about || "",
    // привязки (ссылки на Steam, Discord...) видны только друзьям
    links: rel === 3 ? ls.filter(x => x.p !== "telegram").map(x => ({ p: x.p, name: x.name || "", url: linkUrl(x.p, x.ext_id, x.name) })) : [],
    raids: u.raids || 0, raidMin: Math.round(u.raid_min || 0), sperMin: Math.round(u.sper_min || 0), week: w.m.map(Math.round) };
  if (sl) {
    // страна и часы в ARC Raiders - всем; во что играет прямо сейчас - только себе и друзьям
    out.steam = { vis: u.st_vis || 0, cc: u.st_cc || "", loc: u.st_loc || "", arcOk: u.arc_ok || 0, arcMin: u.arc_min || 0, arc2w: u.arc_2w || 0, arcLast: u.arc_last || 0,
      created: u.st_created || 0, level: u.st_level ?? -1,
      bans: u.st_bans_ok ? { vac: u.st_vac || 0, game: u.st_gban || 0, days: u.st_ban_days || 0, comm: u.st_comm || 0 } : null };
    if (rel === 3) { out.steam.gid = u.st_gid || ""; out.steam.game = u.st_game || ""; }
  }
  if (id !== acc.id) {
    // рейды вместе: совпавший отпечаток кода, пересечение по времени
    const t = await db.prepare(`SELECT COUNT(*) n, SUM(MAX(0, MIN(COALESCE(x.end, ?3), COALESCE(y.end, ?3)) - MAX(x.start, y.start))) ms
        FROM acc_raids x JOIN acc_raids y ON x.raid = y.raid AND y.acc = ?2 WHERE x.acc = ?1`).bind(acc.id, id, now).first();
    out.together = t ? t.n || 0 : 0;
    const lt = await db.prepare(`SELECT MAX(x.start) t FROM acc_raids x JOIN acc_raids y ON x.raid = y.raid AND y.acc = ?2 WHERE x.acc = ?1`).bind(acc.id, id).first();
    out.lastTogether = lt && lt.t ? lt.t : 0;
    out.togetherMin = t ? Math.round((t.ms || 0) / 60000) : 0;
  }
  return J(out);
}

// рейд еще идет, хотя программа прислала "меню" (карта, инвентарь): код тот же или пустой, рейд свежий
const keepRaidHp = (acc, raid, loc, now) => loc === 1 && acc.raid && (!raid || raid === acc.raid) && now - (acc.raid_at || 0) < A_RAID_TTL;
async function aHeartbeat(req, acc, db, env) {
  const b = await readJson(req);
  const now = Date.now();
  const game = b.game ? 1 : 0;
  const idle = b.idle ? 1 : 0;  // нет мыши/клавиатуры/геймпада больше 5 минут
  const loc = game ? Math.max(0, Math.min(3, b.loc | 0)) : 0;  // где в игре: 0 - неизвестно, 1 - Сперанца (меню), 2 - рейд, 3 - Учебный полигон
  const raid = /^[0-9a-f]{64}$/.test(String(b.raid || "")) ? b.raid : "";
  const down = game && loc >= 2 && b.down ? 1 : 0;  // нокнут (полоса здоровья мигает красным)
  // здоровье 0..100% и броня 0..100% (an - блоков у щита: 4, 7 или 9; 0 - брони нет) - точно, только в рейде
  // пока рейд держится (в т.ч. открыты карта/инвентарь и программа приняла это за меню) - последние значения не стираем
  const inRaidNow = game && (loc >= 2 || keepRaidHp(acc, raid, loc, now));
  const hasHp = inRaidNow && b.hp !== undefined && b.hp !== null && Number.isFinite(+b.hp);
  const hp = hasHp ? Math.max(0, Math.min(100, Math.round(+b.hp))) : inRaidNow ? (acc.hp ?? null) : null;
  const an = hasHp ? ([4, 7, 9].includes(b.an | 0) ? b.an | 0 : 0) : hp !== null ? acc.an || 0 : 0;
  const ar = an ? (hasHp ? Math.max(0, Math.min(100, b.ar | 0)) : acc.ar || 0) : 0;
  const ver = clean(b.v, 16);
  // в меню (ESC, свернул игру, Сперанца) программа присылает пустой код. Рейд при этом не заканчиваем:
  // держим прежний код и время начала - вернется в тот же рейд, и у друзей время не сбросится на 0.
  // "Играет с тобой" и минуты все равно показываем только тем, кто сейчас в рейде (loc = 2).
  const keepRaid = game && !raid && loc === 1 && acc.raid && now - (acc.raid_at || 0) < A_RAID_TTL;
  const raidStore = raid || (keepRaid ? acc.raid : "");
  const raidChanged = raidStore !== (acc.raid || "");
  if (raidChanged || game !== (acc.game || 0) || idle !== (acc.idle || 0) || loc !== (acc.loc || 0) || down !== (acc.down || 0) ||
      hp !== (acc.hp ?? null) || ar !== (acc.ar || 0) || an !== (acc.an || 0) || now - (acc.seen || 0) > A_SEEN_WRITE_MS || ver !== (acc.ver || "")) {
    // статистика: время с прошлой записи засчитываем туда, где человек был (рейд / Сперанца), не больше 5 минут за раз
    const dt = acc.seen && now - acc.seen < A_ONLINE_MS + 120000 ? Math.min(now - acc.seen, 5 * 60000) / 60000 : 0;
    const inRaid = acc.game && acc.loc === 2 ? dt : 0, inSper = acc.game && acc.loc === 1 ? dt : 0;
    const wk = weekAdd(acc.wk, now, acc.game ? dt : 0);
    const st = [db.prepare(`UPDATE acc SET seen = ?1, game = ?2, raid = ?3, raid_at = ?4, ver = ?5, idle = ?6, loc = ?7,
        raid_min = COALESCE(raid_min, 0) + ?8, sper_min = COALESCE(sper_min, 0) + ?9, wk = ?10, raids = COALESCE(raids, 0) + ?11, down = ?13, hp = ?14, ar = ?15, an = ?16 WHERE id = ?12`)
      .bind(now, game, raidStore || null, raidStore ? (raidChanged ? now : acc.raid_at) : null, ver || null, idle, loc,
        inRaid, inSper, wk, raidChanged && raidStore ? 1 : 0, acc.id, down, hp, ar, an)];
    if (raidChanged) {
      st.push(db.prepare(`UPDATE acc_raids SET end = ?1 WHERE acc = ?2 AND end IS NULL`).bind(now, acc.id));
      if (raidStore) st.push(db.prepare(`INSERT INTO acc_raids (acc, raid, start) VALUES (?1, ?2, ?3)`).bind(acc.id, raidStore, now));
    }
    await db.batch(st);
  }
  // аватарка из Steam обновляется раз в сутки
  let myAv = acc.avatar || "";
  if (now - (acc.av_at || 0) > (acc.avatar ? 24 * 3600000 : 10 * 60000)) {  // нет аватарки - пробуем каждые 10 минут
    const sl = await db.prepare(`SELECT ext_id FROM acc_links WHERE acc = ?1 AND provider = 'steam'`).bind(acc.id).first();
    if (sl) {
      const sp = await steamProfile(env, sl.ext_id);
      if (sp.avatar) myAv = sp.avatar;
      await db.prepare(`UPDATE acc SET avatar = ?1, av_at = ?2 WHERE id = ?3`).bind(myAv || null, now, acc.id).run();
      if (sp.name) await db.prepare(`UPDATE acc_links SET name = ?1 WHERE provider = 'steam' AND ext_id = ?2`).bind(sp.name, sl.ext_id).run();
    } else {
      await db.prepare(`UPDATE acc SET av_at = ?1 WHERE id = ?2`).bind(now, acc.id).run();
    }
  }
  const rows = ((await db.prepare(`SELECT f.a, f.b, f.status, a.id, a.nick, a.seen, a.game, a.raid, a.raid_at, a.avatar, a.idle, a.loc, a.down, a.hp, a.ar, a.an,
      a.steam_st, a.steam_at,
      (SELECT ext_id FROM acc_links l WHERE l.acc = a.id AND l.provider = 'steam') sid FROM acc_friends f
      JOIN acc a ON a.id = CASE WHEN f.a = ?1 THEN f.b ELSE f.a END WHERE f.a = ?1 OR f.b = ?1`).bind(acc.id).all()).results) || [];
  // статус Steam (в сети / нет на месте / не беспокоить): себе и друзьям, кто сейчас в программе.
  // Одним запросом до 100 человек, каждого не чаще раза в 2 минуты (лимит Steam API - 100 000 запросов в сутки).
  const steamSt = {};
  if (env.STEAM_API_KEY) {
    const mySid = (await db.prepare(`SELECT ext_id FROM acc_links WHERE acc = ?1 AND provider = 'steam'`).bind(acc.id).first())?.ext_id;
    const want = [];
    if (mySid && now - (acc.steam_at || 0) > A_STEAM_TTL) want.push({ id: acc.id, sid: mySid });
    for (const r of rows)
      if (r.status === 1 && r.sid && now - (r.seen || 0) < A_ONLINE_MS && now - (r.steam_at || 0) > A_STEAM_TTL) want.push({ id: r.id, sid: r.sid });
    if (want.length) {
      try {
        const ids = want.slice(0, 100).map(w => w.sid).join(",");
        const j = await (await fetch(`https://api.steampowered.com/ISteamUser/GetPlayerSummaries/v2/?key=${env.STEAM_API_KEY}&steamids=${ids}`)).json();
        const bySid = {};
        for (const pl of j.response?.players || []) bySid[pl.steamid] = pl.personastate | 0;
        const st = [];
        for (const w of want.slice(0, 100)) {
          const v = bySid[w.sid] ?? 0;
          steamSt[w.id] = v;
          st.push(db.prepare(`UPDATE acc SET steam_st = ?1, steam_at = ?2 WHERE id = ?3`).bind(v, now, w.id));
        }
        if (st.length) await db.batch(st);
      } catch {}
    }
  }
  const ssOf = (id, stored) => (id in steamSt ? steamSt[id] : stored || 0);
  const myRaidAt = raid ? (raidChanged ? now : acc.raid_at || now) : 0;
  const friends = [], inc = [], out = [];
  for (const r of rows) {
    if (r.status === 0) { (r.a === acc.id ? out : inc).push({ id: r.id, nick: r.nick, av: r.avatar || "" }); continue; }
    const online = now - (r.seen || 0) < A_ONLINE_MS;
    const st = online ? (r.game ? 2 : 1) : 0;
    const same = online && raid && r.game && (r.loc === 2 || r.loc === 3) && r.raid === raid && now - (r.raid_at || 0) < A_RAID_TTL && now - myRaidAt < A_RAID_TTL ? 1 : 0;
    friends.push({ id: r.id, nick: r.nick, av: r.avatar || "", sid: r.sid || "", st, loc: st === 2 ? (r.loc || 0) : 0,
      rt: st === 2 && r.loc === 2 && r.raid && r.raid_at ? Math.max(0, Math.floor((now - r.raid_at) / 60000)) : -1,  // минут в рейде
      ss: online ? ssOf(r.id, r.steam_st) : 0, same, down: online && r.game && r.down ? 1 : 0, idle: online && r.idle ? 1 : 0, seen: online ? 0 : Math.round((now - (r.seen || 0)) / 60000),
      // здоровье и броня - только тем, кто с другом в одном рейде
      ...(same && r.hp !== null && r.hp !== undefined ? { hp: r.hp, ar: r.ar || 0, an: r.an || 0 } : {}) });
  }
  friends.sort((x, y) => y.same - x.same || y.st - x.st || x.nick.localeCompare(y.nick));
  return J({ nick: acc.nick, av: myAv, ss: ssOf(acc.id, acc.steam_st), friends, inc, out });
}

function accPage(title, text, ok) {
  const esc = s => String(s).replace(/[&<>"]/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" }[c]));
  return new Response(`<!doctype html><html lang="ru"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Lockstep</title><style>body{margin:0;min-height:100vh;display:grid;place-items:center;background:#11151c;color:#e8edf4;font:16px/1.5 "Segoe UI",system-ui,sans-serif}
.c{background:#1b212c;border:1px solid #2a3340;border-radius:16px;padding:36px 40px;max-width:420px;text-align:center}
.i{width:56px;height:56px;border-radius:50%;margin:0 auto 16px;display:grid;place-items:center;font-size:28px;background:${ok ? "#1f3d2a" : "#3d1f22"};color:${ok ? "#51e15d" : "#ff6b6b"}}
h1{font-size:22px;margin:0 0 8px}p{margin:0;color:#9aa6b6}</style></head><body><div class="c"><div class="i">${ok ? "✓" : "!"}</div>
<h1>${esc(title)}</h1><p>${esc(text)}</p></div></body></html>`, { status: ok ? 200 : 400, headers: { "content-type": "text/html; charset=utf-8", "cache-control": "no-store" } });
}

async function handleAccounts(req, env, url) {
  const db = env.DB;
  await ensureAcc(db);
  const origin = url.origin;
  const p = url.pathname;
  if (req.method === "POST" && p === "/a/auth/start") return aStart(req, env, db, origin);
  if (req.method === "GET" && p === "/a/go") return aGo(url, env, db, origin);
  if (req.method === "GET" && p.startsWith("/a/cb/")) {
    const prov = p.slice(6);
    if (!A_PROVIDERS.includes(prov) || prov === "telegram") return new Response("not found", { status: 404 });
    return aCallback(url, env, db, origin, prov);
  }
  if (req.method === "POST" && p === "/a/auth/poll") return aPoll(req, db);
  if (req.method === "POST" && p === "/a/tg/confirm") return aTgConfirm(req, env, db);
  if (req.method === "POST" && p === "/a/logout") return aLogout(req, db);
  const acc = await authAcc(req, db);
  if (!acc) return J({ err: "auth" }, 401);
  if (req.method === "GET" && p === "/a/me") return aMe(acc, db);
  if (req.method === "POST" && p === "/a/nick") return aNick(req, acc, db);
  if (req.method === "POST" && p === "/a/unlink") return aUnlink(req, acc, db);
  if (req.method === "POST" && p === "/a/friends") return aFriends(req, acc, db);
  if (req.method === "GET" && p === "/a/suggest") return aSuggest(acc, env, db);
  if (req.method === "POST" && p === "/a/hb") return aHeartbeat(req, acc, db, env);
  if (req.method === "POST" && p === "/a/profile") return aProfile(req, acc, db, env);
  if (req.method === "POST" && p === "/a/search") return aSearch(req, acc, db);
  if (req.method === "POST" && p === "/a/about") return aAbout(req, acc, db);
  return J({ err: "not found" }, 404);
}

// GET /stats/acc?key=... - аккаунты (тест): ник, привязки, друзья, когда был в сети
async function handleAccAdmin(req, env, url) {
  if (!authed(url, env)) return new Response("forbidden", { status: 403 });
  const db = env.DB;
  await ensureAcc(db);
  const rows = ((await db.prepare(`SELECT a.id, a.nick, a.created, a.seen, a.game, a.raid, a.ver,
      (SELECT group_concat(provider || ':' || COALESCE(name, ''), ', ') FROM acc_links l WHERE l.acc = a.id) links,
      (SELECT COUNT(*) FROM acc_friends f WHERE (f.a = a.id OR f.b = a.id) AND f.status = 1) fr
      FROM acc a ORDER BY a.seen DESC LIMIT 500`).all()).results) || [];
  const esc = s => String(s == null ? "" : s).replace(/[&<>"]/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" }[c]));
  const t = ts => ts ? new Date(ts).toISOString().replace("T", " ").slice(0, 16) : "";
  const now = Date.now();
  const tr = rows.map(r => `<tr><td>${esc(r.nick)}</td><td>${esc(r.links)}</td><td>${r.fr}</td><td>${now - (r.seen || 0) < A_ONLINE_MS ? (r.game ? "в игре" : "в сети") : t(r.seen)}</td><td>${r.raid ? esc(r.raid.slice(0, 8)) : ""}</td><td>${esc(r.ver)}</td><td>${t(r.created)}</td></tr>`).join("");
  return new Response(`<!doctype html><meta charset="utf-8"><title>Аккаунты</title><style>body{font:14px system-ui;background:#11151c;color:#e8edf4;padding:20px}table{border-collapse:collapse}td,th{border-bottom:1px solid #2a3340;padding:6px 10px;text-align:left}th{color:#9aa6b6}</style>
<h2>Аккаунты: ${rows.length}</h2><table><tr><th>Ник</th><th>Привязки</th><th>Друзей</th><th>В сети</th><th>Рейд</th><th>Версия</th><th>Создан (UTC)</th></tr>${tr}</table>`,
    { headers: { "content-type": "text/html; charset=utf-8", "cache-control": "no-store" } });
}
export default {
  async fetch(req, env) {
    const url = new URL(req.url);
    try {
      if (url.pathname.startsWith("/a/")) return await handleAccounts(req, env, url);
      if (req.method === "POST" && url.pathname === "/e") return await handleEvent(req, env);
      if (req.method === "POST" && url.pathname === "/fb") return await handleFeedback(req, env);
      if (req.method === "POST" && url.pathname === "/fb/up") return await handleFbUpload(req, env);
      if (req.method === "GET" && url.pathname === "/stats/file") return await handleFbFile(req, env);
      if (req.method === "GET" && url.pathname === "/stats") return await handleStats(req, env);
      if (req.method === "GET" && url.pathname === "/stats/users") return await handleUsers(req, env);
      if (req.method === "GET" && url.pathname === "/stats/u") return await handleUser(req, env);
      if (req.method === "GET" && url.pathname === "/stats/fb") return await handleFbPage(req, env);
      if (req.method === "POST" && url.pathname === "/stats/fb/act") return await handleFbAct(req, env);
      if (req.method === "POST" && url.pathname === "/stats/ban") return await handleBan(req, env);
      if (req.method === "GET" && url.pathname === "/stats/acc") return await handleAccAdmin(req, env, url);
    } catch (e) {
      return new Response("error: " + String(e && e.message || e).slice(0, 300), { status: 500 });
    }
    return new Response("Lockstep", { status: 200 });
  },
};
