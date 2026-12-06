// Arc Sync - сервер статистики (Cloudflare Worker + D1).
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
const FB_COLS = { status: "INTEGER DEFAULT 0", fav: "INTEGER DEFAULT 0", deleted_at: "INTEGER", note: "TEXT" };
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
  if (!HEX.test(id) || !EVENTS.has(ev) || !/^[0-9.]{1,12}$/.test(v) || !/^(ru|en)$/.test(l))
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
th{color:var(--muted);font-weight:600;font-size:12.5px;text-transform:uppercase;letter-spacing:.4px}tr.off td{color:var(--dim)}tr.lnk{cursor:pointer}tr.lnk:hover td{background:var(--card2)}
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
input.q{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:8px 12px;color:var(--text);font:inherit;font-size:14px;min-width:320px;outline:none}input.q:focus{border-color:var(--acc)}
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
function filterUsers(){const q=(document.getElementById("uq")||{}).value?.toLowerCase()||"",f=document.body.dataset.uf||"all";let n=0;
 document.querySelectorAll("tr[data-u]").forEach(tr=>{const ok=(f==="all"||tr.dataset.f.split(" ").includes(f))&&(!q||tr.dataset.s.includes(q));tr.style.display=ok?"":"none";n+=ok});
 const c=document.getElementById("ushown");if(c)c.textContent=n}
function uf(f,el){document.body.dataset.uf=f;document.querySelectorAll("#ufl button").forEach(b=>b.classList.toggle("on",b===el));filterUsers()}`;

async function navCounts(db) {
  return (await db.prepare(`SELECT COUNT(*) n FROM feedback WHERE status = 0 AND deleted_at IS NULL`).first()) || { n: 0 };
}
function page(title, body, opt = {}) {
  const k = encodeURIComponent(opt.key || "");
  const tab = (id, href, label, extra = "") => `<a class="${opt.tab === id ? "on" : ""}" href="${href}?key=${k}">${label}${extra}</a>`;
  const nfb = opt.unread || 0;
  const top = opt.key ? `<div class="top"><div class="in"><a class="brand" href="/stats?key=${k}" style="text-decoration:none"><i></i>Arc Sync · панель</a>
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

  return page("Arc Sync - обзор", `<h1>Обзор</h1>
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
<div class="two">${list("Версии", count(u => u.version))}${list("Страны", count(u => u.country))}${list("Язык программы", count(u => u.lang), x => x === "en" ? "English" : "Русский")}</div>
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
  const table = users.map(u => `<tr class="lnk ${u.active ? "" : "off"}" data-u data-f="${flags(u)}" data-s="${esc(((u.nick || "") + " " + (u.name || "") + " " + (u.country || "") + " " + (u.version || "") + " " + (u.gpu || "") + " " + (u.cpu || "") + " " + (u.ip || "") + " " + (u.city || "") + " " + (u.org || "")).toLowerCase())}"
 onclick="location.href='/stats/u?key=${k}&u=${u.uid}'"><td><a href="/stats/u?key=${k}&u=${u.uid}">${esc(u.nick || "-")}</a>${userTags(u)}</td><td>${esc(u.name || "-")}</td>
<td>${esc(u.version || "")}</td><td title="${esc([u.city, u.region, u.org].filter(Boolean).join(", "))}">${esc(u.country || "")}${u.city ? ' <span class="s">' + esc(u.city) + "</span>" : ""}</td><td>${fmt(u.first)}</td><td title="${fmt(u.last)}">${ago(u.last, now)}</td><td>${u.installs.length} / ${u.starts}</td><td>${statusCell(u)}</td></tr>`).join("");
  const b = (f, label, cnt, on) => `<button class="${on ? "on" : ""}" onclick="uf('${f}',this)">${label}<em>${cnt}</em></button>`;
  return page("Arc Sync - пользователи", `<h1>Пользователи</h1>
<div class="sub">Нажмите на строку, чтобы открыть компьютер, установки и журнал. «В сети» - программа запущена сейчас (версия 2.4.0+). «Установлена» - старая версия, она не сообщает, запущена ли программа.</div>
<div class="tools"><div class="seg" id="ufl">${b("all", "Все", users.length, 1)}${b("online", "В сети", n(u => u.online))}${b("inst", "Установлена", n(u => u.active))}
${b("removed", "Удалили", n(u => !u.active))}${b("nonick", "Без никнейма", n(u => u.noNick))}${b("vm", "Проверки антивирусом", n(u => u.sandbox))}${b("ban", "Заблокированы", n(u => u.banned))}</div>
<input class="q" id="uq" placeholder="Поиск: ник, имя, город, IP, провайдер, видеокарта..." oninput="filterUsers()"><span class="s">показано: <span id="ushown">${users.length}</span></span></div>
<div class="p" style="overflow-x:auto;padding:6px 8px"><table><tr><th>Никнейм</th><th>Имя</th><th>Версия</th><th>Страна</th><th>Впервые</th><th>Активность</th><th title="Установок / запусков">Уст. / запусков</th><th>Статус</th></tr>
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
  return page(`Arc Sync - ${title}`, `<div class="sub"><a href="/stats/users?key=${k}">← ко всем пользователям</a></div>
<h1>${esc(title)}${u.name && u.nick ? ` <span class="s" style="font-size:16px">${esc(u.name)}</span>` : ""}${userTags(u)}</h1>
<div class="sub"><span class="st"><span class="dot ${u.state === "online" ? "on" : u.state === "removed" ? "rm" : "off"}"></span>${esc(onlineLine)}</span>
 · версия ${esc(u.version || "-")} · ${esc(u.country || "")} · ${u.lang === "en" ? "English" : "Русский"}</div>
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
<div class="meta"><span>От: <b><a href="/stats/u?key=${k}&u=${esc(f.uid)}">${esc(f.nick)}</a></b>${f.name ? " (" + esc(f.name) + ")" : ""}</span>
<span>Версия: <b>${esc(f.version)}</b></span><span>Страна: <b>${esc(f.country)}</b></span><span>Язык: <b>${f.lang === "en" ? "English" : "Русский"}</b></span></div>
${f.note ? `<div class="note"><b>Моя заметка</b>${esc(f.note)}</div>` : ""}
<div class="ned" id="ned${rid}"><textarea maxlength="1000" placeholder="Заметка для себя: что сделано, в какой версии исправлено...">${esc(f.note || "")}</textarea>
<div style="display:flex;gap:6px;margin-top:6px"><button class="btn pri" onclick="noteSave(${rid})">Сохранить заметку</button><button class="btn" onclick="noteEdit(${rid})">Отмена</button></div></div>
<div class="acts">${acts}</div></div>`;
}

const FB_VIEWS = {
  inbox: { t: "Входящие", w: "deleted_at IS NULL" },
  new: { t: "Новые", w: "deleted_at IS NULL AND status = 0" },
  fav: { t: "Избранное", w: "deleted_at IS NULL AND fav = 1" },
  progress: { t: "В работе", w: "deleted_at IS NULL AND status = 2" },
  done: { t: "Решено", w: "deleted_at IS NULL AND status = 3" },
  trash: { t: "Корзина", w: "deleted_at IS NOT NULL" },
};
async function fbCounts(db) {
  const r = await db.prepare(`SELECT
    SUM(deleted_at IS NULL) inbox, SUM(deleted_at IS NULL AND status = 0) new, SUM(deleted_at IS NULL AND fav = 1) fav,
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
  const rows = (await db.prepare(`SELECT rowid AS rid, * FROM feedback WHERE ${where} ORDER BY ts ${sort} LIMIT 300`).bind(...args).all()).results || [];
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
  const emptyText = { inbox: "сообщений пока нет", new: "новых сообщений нет - всё прочитано", fav: "в избранном пусто - нажмите ☆ у сообщения",
    progress: "сейчас ничего не в работе", done: "решенных пока нет", trash: "корзина пуста" }[view];
  return page("Arc Sync - обратная связь", `<div style="display:flex;align-items:flex-end;gap:12px;flex-wrap:wrap;margin-bottom:18px"><div><h1>Обратная связь</h1>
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
    await db.prepare(`DELETE FROM feedback WHERE deleted_at IS NOT NULL`).run();
    msg = "Корзина очищена";
  } else if (a === "purge") {
    if (!Number.isInteger(rid)) return new Response("bad data", { status: 400 });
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
    if (f) {
      html = fbCard(f, encodeURIComponent(url.searchParams.get("key")), now);
      const v = String(b.view || "");
      keep = v === "trash" ? !!f.deleted_at : !f.deleted_at && (v === "new" ? f.status === 0 : v === "fav" ? f.fav === 1 :
        v === "progress" ? f.status === 2 : v === "done" ? f.status === 3 : true);
    }
  }
  return new Response(JSON.stringify({ ok: true, msg, html, keep, counts }), { headers: { "content-type": "application/json", "cache-control": "no-store" } });
}

// обратная связь из программы: все поля обязательны; не больше 10 сообщений в сутки с одного компьютера
async function handleFeedback(req, env) {
  let b;
  try { b = await req.json(); } catch { return new Response("bad json", { status: 400 }); }
  const id = String(b.id || ""), dev = HEX.test(String(b.d || "")) ? String(b.d) : null;
  const clean = (x, n) => String(x || "").replace(/[\u0000-\u0009\u000b-\u001f\u007f]/g, "").trim().slice(0, n);
  const nick = clean(b.k, 32), name = clean(b.n, 32), subject = clean(b.s, 80), body = clean(b.t, 2000);
  const cat = Number.isInteger(b.c) && b.c >= 0 && b.c < FB_CATS.length ? b.c : -1;
  const v = String(b.v || ""), l = String(b.l || "");
  if (!HEX.test(id) || nick.length < 3 || cat < 0 || subject.length < 5 || body.length < 20 || !/^[0-9.]{1,12}$/.test(v) || !/^(ru|en)$/.test(l))
    return new Response("bad data", { status: 400 });
  const now = Date.now(), uid = dev || id;
  const db = env.DB;
  await ensureSchema(db);
  const net = netOf(req);
  const ban = await findBan(db, uid, dev, fpOf(b), net.ip);
  if (ban) return new Response(JSON.stringify({ ban: { full: ban.full ? 1 : 0, reason: ban.reason || "" } }), { status: 403, headers: { "content-type": "application/json; charset=utf-8" } });
  const recent = (await db.prepare(`SELECT COUNT(*) n FROM feedback WHERE uid = ?1 AND ts > ?2`).bind(uid, now - DAY).first()) || {};
  if ((recent.n || 0) >= 10) return new Response("too many", { status: 429 });
  await db.prepare(`INSERT INTO feedback (ts, uid, install, nick, name, cat, subject, body, version, lang, country)
      VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11)`)
    .bind(now, uid, id, nick, name, cat, subject, body, v, l, (req.cf && req.cf.country) || "??").run();
  return new Response(null, { status: 204 });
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

export default {
  async fetch(req, env) {
    const url = new URL(req.url);
    try {
      if (req.method === "POST" && url.pathname === "/e") return await handleEvent(req, env);
      if (req.method === "POST" && url.pathname === "/fb") return await handleFeedback(req, env);
      if (req.method === "GET" && url.pathname === "/stats") return await handleStats(req, env);
      if (req.method === "GET" && url.pathname === "/stats/users") return await handleUsers(req, env);
      if (req.method === "GET" && url.pathname === "/stats/u") return await handleUser(req, env);
      if (req.method === "GET" && url.pathname === "/stats/fb") return await handleFbPage(req, env);
      if (req.method === "POST" && url.pathname === "/stats/fb/act") return await handleFbAct(req, env);
      if (req.method === "POST" && url.pathname === "/stats/ban") return await handleBan(req, env);
    } catch (e) {
      return new Response("error: " + String(e && e.message || e).slice(0, 300), { status: 500 });
    }
    return new Response("Arc Sync", { status: 200 });
  },
};
