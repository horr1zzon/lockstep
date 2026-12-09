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
    // журнал панели; who - кто (пока вход один, по ключу; позже - имя админа, когда будут роли)
    db.prepare(`CREATE TABLE IF NOT EXISTS admin_log (ts INTEGER, who TEXT, ip TEXT, cc TEXT, city TEXT, ua TEXT, act TEXT, target TEXT, detail TEXT)`),
    db.prepare(`CREATE INDEX IF NOT EXISTS admin_log_ts ON admin_log (ts)`),
  ]);
  // добавить только недостающие колонки (старые базы)
  const have = new Set(((await db.prepare(`PRAGMA table_info(installs)`).all()).results || []).map(c => c.name));
  const add = Object.entries(COLS).filter(([c]) => !have.has(c)).map(([c, t]) => db.prepare(`ALTER TABLE installs ADD COLUMN ${c} ${t}`));
  const haveFb = new Set(((await db.prepare(`PRAGMA table_info(feedback)`).all()).results || []).map(c => c.name));
  for (const [c, t] of Object.entries(FB_COLS)) if (!haveFb.has(c)) add.push(db.prepare(`ALTER TABLE feedback ADD COLUMN ${c} ${t}`));
  const haveBan = new Set(((await db.prepare(`PRAGMA table_info(bans)`).all()).results || []).map(c => c.name));
  if (!haveBan.has("until")) add.push(db.prepare(`ALTER TABLE bans ADD COLUMN until INTEGER`));  // блокировка до (мс); NULL - навсегда
  if (!haveBan.has("by")) add.push(db.prepare(`ALTER TABLE bans ADD COLUMN by TEXT`));  // кто заблокировал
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
  // истекшие (until в прошлом) не действуют; из нескольких - самая строгая, у нее самый поздний срок
  return await db.prepare(`SELECT full, reason, until FROM bans WHERE (uid = ?1 OR device = ?2 OR fp_u = ?3 OR fp_m = ?4 OR fp_v = ?5 OR ip = ?6)
      AND (until IS NULL OR until > ?7) ORDER BY full DESC, until IS NULL DESC, until DESC LIMIT 1`).bind(uid, dev, fp.u, fp.m, fp.v, ip, Date.now()).first();
}
const banJson = ban => ({ ban: { full: ban.full ? 1 : 0, reason: ban.reason || "", until: ban.until || 0 } });
const banResponse = ban => ban ? new Response(JSON.stringify(banJson(ban)),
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

const CSS = `:root{--bg:#0D1016;--card:#151A23;--card2:#1A202B;--line:#262C38;--text:#E9EDF4;--muted:#7B8597;--dim:#626B7C;--acc:#4DA3FF;--go:#3DDC84;--warn:#FFB020;--bad:#FF5D5D;--violet:#b18cff;--tr:#1F2530;--chip:#232A36}
*{box-sizing:border-box}html{-webkit-text-size-adjust:100%}body{margin:0;background:var(--bg);color:var(--text);font:13.5px/1.45 Montserrat,"Segoe UI",system-ui,sans-serif}
a{color:#7DBBFF;text-decoration:none}a:hover{text-decoration:underline}
.app{display:grid;grid-template-columns:220px minmax(0,1fr);min-height:100vh}
.side{position:sticky;top:0;height:100vh;background:#0A0D12;border-right:1px solid var(--line);padding:18px 12px;display:flex;flex-direction:column;gap:3px}
.logo{font-weight:700;letter-spacing:3px;font-size:15px;padding:4px 10px 18px;color:var(--text)}.logo:hover{text-decoration:none}.logo small{font-weight:500;letter-spacing:0;color:var(--muted);font-size:11px;margin-left:6px}
.nv{display:flex;align-items:center;gap:10px;padding:9px 11px;border-radius:9px;color:var(--muted);font-weight:500}
.nv:hover{background:var(--tr);color:var(--text);text-decoration:none}.nv.on{background:var(--chip);color:var(--text);box-shadow:inset 3px 0 0 var(--acc)}
.nv b{width:18px;text-align:center;font-weight:400}.nv .badge{margin-left:auto}.side .sp{flex:1}.side .env{font-size:11px;color:var(--muted);padding:10px;border-top:1px solid var(--line);line-height:1.6}
.mtab{display:none}
.w{min-width:0;padding:22px 26px 60px;max-width:1500px}
.hd{display:flex;align-items:center;gap:12px;flex-wrap:wrap;margin-bottom:16px}.hd h1{margin:0}.hd .r{margin-left:auto;display:flex;gap:8px;flex-wrap:wrap}
h1{font-size:20px;font-weight:600;margin:0 0 4px}h2{font-size:15px;font-weight:600;margin:22px 0 10px}.sub{color:var(--muted);margin-bottom:16px;font-size:12.5px}
.badge{min-width:20px;height:19px;padding:0 6px;border-radius:10px;background:var(--bad);color:#fff;font-size:11px;display:inline-flex;align-items:center;justify-content:center;font-weight:600}
.badge.dk{background:#3a2020;color:var(--bad)}
.c,.p,.fb{background:linear-gradient(180deg,rgba(255,255,255,.045),rgba(255,255,255,.01)),var(--card);border:1px solid var(--line);border-radius:14px;box-shadow:inset 0 1px 0 rgba(255,255,255,.06)}
.c,.p{padding:15px 17px}
.g{display:grid;grid-template-columns:repeat(auto-fit,minmax(150px,1fr));gap:12px;margin-bottom:12px}
a.c{color:inherit;display:block;transition:border-color .15s}a.c:hover{text-decoration:none;border-color:#3a4456}
.t{color:var(--muted);font-size:11.5px;font-weight:500;display:flex;align-items:center;gap:7px}
.v{font-size:26px;font-weight:600;margin:5px 0 1px}.s{color:var(--dim);font-size:11.5px}
.up{color:var(--go)}.dn{color:var(--bad)}.wa{color:var(--warn)}
.c.hl{border-color:#1f4a33}
.dot{width:8px;height:8px;border-radius:50%;display:inline-block;flex:none}.dot.on{background:var(--go);animation:pulse 2s infinite}
.dot.off{background:#4a5468}.dot.rm{background:var(--bad)}.dot.raid{background:var(--warn)}
@keyframes pulse{0%{box-shadow:0 0 0 0 rgba(61,220,132,.55)}70%{box-shadow:0 0 0 7px rgba(61,220,132,0)}100%{box-shadow:0 0 0 0 rgba(61,220,132,0)}}
.p h3{margin:0 0 12px;font-size:13.5px;font-weight:600;display:flex;align-items:center;gap:8px;flex-wrap:wrap}.p h3 .s{font-weight:400}.p h3 .rt{margin-left:auto;display:flex;gap:4px;flex-wrap:wrap}
.r{display:grid;grid-template-columns:minmax(64px,38%) 1fr 44px;align-items:center;gap:10px;margin:7px 0;font-size:12px}
.r span{overflow:hidden;text-overflow:ellipsis;white-space:nowrap;color:var(--muted)}.r i{height:8px;border-radius:4px;background:var(--acc);min-width:2px}.r b{text-align:right;font-weight:500}
.r i.dim{background:#6B7588}.r i.old{background:var(--warn)}.r i.bad{background:var(--bad)}
.two{display:grid;grid-template-columns:repeat(auto-fit,minmax(300px,1fr));gap:12px}.row2{display:grid;grid-template-columns:minmax(0,2fr) minmax(0,1fr);gap:12px;margin-bottom:12px}
.row3{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:12px;margin-bottom:12px}
.ft{display:flex;justify-content:space-between;gap:10px;padding:7px 0;border-bottom:1px solid var(--line);font-size:12.5px}.ft:last-child{border:0}.ft span{color:var(--muted)}.ft b{font-weight:600}
.ch{display:flex;align-items:flex-end;gap:4px;height:150px;margin-top:8px}.b{flex:1;display:flex;flex-direction:column;justify-content:flex-end;height:100%;align-items:center}
.b i{width:100%;background:var(--acc);border-radius:3px 3px 0 0;min-height:2px}.b span{font-size:10px;color:var(--dim);margin-top:4px}
svg.lc{width:100%;height:200px;display:block}.lg{display:flex;gap:16px;font-size:11px;color:var(--muted);margin-top:6px;flex-wrap:wrap}.lg i{display:inline-block;width:8px;height:8px;border-radius:50%;margin-right:6px}
table{border-collapse:collapse;width:100%;font-size:12.5px}th,td{text-align:left;padding:8px 9px;border-bottom:1px solid rgba(38,44,56,.7);white-space:nowrap}
th{color:var(--muted);font-weight:500;font-size:11.5px}table.srt th{cursor:pointer;user-select:none}table.srt th:hover{color:var(--text)}table.srt th[data-d]::after{content:' ▼';font-size:9px}table.srt th[data-d='a']::after{content:' ▲'}
tr.off td{color:var(--dim)}tr.lnk{cursor:pointer}tr.lnk:hover td{background:rgba(255,255,255,.025)}
td.ck,th.ck{width:30px;padding-right:0}input[type=checkbox],input[type=radio]{accent-color:var(--acc);width:15px;height:15px;cursor:pointer}
.st{display:inline-flex;align-items:center;gap:7px}
.tag,.chip{display:inline-block;padding:2px 8px;border-radius:6px;font-size:11px;background:var(--chip);border:1px solid #333C4B;color:#c3cad8;font-weight:500;white-space:nowrap}
.chip.vl{color:#FFC94D;border-color:#6b5520;background:rgba(255,176,32,.10)}.chip.vp{color:#7DBBFF;border-color:#24466e;background:rgba(77,163,255,.10)}
.chip.raid{color:var(--go);border-color:#1f5a3c}.chip.ban,.tag.ban{color:#ff8a8a;border-color:#5a2626;background:rgba(255,93,93,.08)}.chip.on{color:var(--go);border-color:#1f5a3c}
.tag.install{color:#7be3a3;border-color:#1f5a3c}.tag.uninstall{color:#ff9aa2;border-color:#5a2626}.tag.update{color:#8fc0ff;border-color:#24466e}
.tag.profile{color:#cdb4ff;border-color:#45366b}.tag.stop{color:#9aa4b8}.tag.start{color:#c9d3e3}
.tag.cat0{color:#7be3a3;border-color:#1f5a3c}.tag.cat1{color:#ff9aa2;border-color:#5a2626}.tag.cat2{color:#8fc0ff;border-color:#24466e}
.tag.cat3{color:#cdb4ff;border-color:#45366b}.tag.cat4{color:#ffd47a;border-color:#6b5520}.tag.cat5{color:#c3cad8}
.tag.nonick{color:#9aa4b8}.tag.vm{color:#ffd47a;border-color:#6b5520}
.banbox{border-color:#5a2626}.frm{display:grid;gap:10px}.frm label{display:flex;gap:8px;align-items:center;font-size:13px;cursor:pointer}
.frm input[type=text],.frm input[type=password]{background:var(--tr);border:1px solid var(--line);border-radius:8px;padding:9px 12px;color:var(--text);font:inherit;outline:none}
.frm input[type=text]:focus,.frm input[type=password]:focus{border-color:var(--acc)}.frm .warn{color:#ffd47a;font-size:11.5px}
.tools{display:flex;flex-wrap:wrap;gap:8px;align-items:center;margin-bottom:12px}
.seg{display:flex;flex-wrap:wrap;gap:4px}.seg a,.seg button{background:var(--tr);border:0;border-radius:7px;padding:5px 11px;color:var(--muted);cursor:pointer;font:500 12px Montserrat,sans-serif;white-space:nowrap}
.seg a:hover,.seg button:hover{color:var(--text);text-decoration:none}.seg .on{background:var(--chip);color:var(--text);box-shadow:inset 0 0 0 1px #3a4456}.seg em{font-style:normal;color:var(--dim);margin-left:5px}.seg .on em{color:#9fc8ff}
select.q,input.q{background:var(--tr);border:1px solid var(--line);border-radius:8px;padding:8px 10px;color:var(--text);font:12.5px Montserrat,sans-serif;outline:none}
select.q{cursor:pointer}input.q{min-width:280px;flex:1}input.q:focus,select.q:focus{border-color:var(--acc)}
.btn{position:relative;overflow:hidden;background:var(--card2);border:1px solid var(--line);color:var(--text);border-radius:8px;padding:7px 13px 7px 17px;font:500 12px Montserrat,sans-serif;cursor:pointer;display:inline-flex;align-items:center;gap:6px;white-space:nowrap}
.btn:before{content:"";position:absolute;left:0;top:0;bottom:0;width:4px;background:#6B7588}.btn:hover{background:#202734;text-decoration:none}
.btn.pri:before,.btn.a:before{background:var(--acc)}.btn.ok:before,.btn.g:before{background:var(--go)}.btn.danger:before,.btn.ban:before,.btn.d:before{background:var(--bad)}.btn.w:before{background:var(--warn)}
.btn.star{font-size:16px;padding:3px 9px 3px 13px;line-height:1.2;color:#6f7a8f}.btn.star.on{color:#ffc83d}
.bulk{display:flex;align-items:center;gap:10px;flex-wrap:wrap;padding:10px 14px;background:rgba(77,163,255,.07);border:1px solid rgba(77,163,255,.32);border-radius:10px;margin-bottom:10px;font-size:12.5px}
.bulk .rt{margin-left:auto;display:flex;gap:6px;flex-wrap:wrap}.bulk .hint{color:var(--muted)}.bulk.b0{background:rgba(255,255,255,.02);border-color:var(--line)}.bulk.b0 .rt{opacity:.55}
.fb{position:relative;padding:15px 17px;margin-bottom:10px;transition:opacity .25s,transform .25s}
.fb.new{border-color:#24466e}.fb.new::before{content:"";position:absolute;left:0;top:14px;bottom:14px;width:3px;border-radius:0 3px 3px 0;background:var(--acc)}
.fb.gone{opacity:0;transform:translateX(16px)}.fbh{display:flex;flex-wrap:wrap;gap:8px;align-items:center}.fbh .sp{flex:1}
.pill{font-size:11px;font-weight:600;padding:2px 8px;border-radius:6px}.pill.s0{background:#173055;color:#8fc0ff}.pill.s1{background:var(--chip);color:#9aa4b8}
.pill.s2{background:#3b331d;color:#ffd47a}.pill.s3{background:#1d3b2a;color:#7be3a3}.pill.del{background:#3b1d22;color:#ff9aa2}
.lbl{color:var(--dim);font-size:11px;font-weight:600;letter-spacing:.4px;margin:14px 0 4px}
.subj{font-size:15px;font-weight:600;word-break:break-word}
.body{background:var(--tr);border:1px solid var(--line);border-radius:10px;padding:11px 13px;color:#d3d9e5;white-space:pre-wrap;word-break:break-word;line-height:1.55}
.meta{display:flex;flex-wrap:wrap;gap:6px 14px;color:var(--muted);font-size:11.5px;margin-top:10px}.meta b{color:#c3cad8;font-weight:500}
.acts{display:flex;flex-wrap:wrap;gap:6px;margin-top:12px;padding-top:12px;border-top:1px dashed var(--line)}
.note{margin-top:10px;background:#1a1f12;border:1px solid #3a3d1d;border-radius:10px;padding:8px 12px;color:#e6e0b0;font-size:12.5px;white-space:pre-wrap}
.note b{color:#c9c27a;font-size:11px;display:block;margin-bottom:2px}
.ned{display:none;margin-top:10px}.ned.on{display:block}.ned textarea{width:100%;min-height:70px;background:var(--tr);border:1px solid var(--line);border-radius:10px;color:var(--text);font:inherit;padding:10px;resize:vertical;outline:none}
.ned textarea:focus{border-color:var(--acc)}.empty{text-align:center;padding:40px 16px;color:var(--dim)}
.kv{display:grid;grid-template-columns:130px minmax(0,1fr);gap:7px 12px;font-size:12.5px}.kv>span:nth-child(odd){color:var(--muted)}.kv>span{overflow-wrap:anywhere}
.mate{border-bottom:1px solid var(--line);padding:8px 0}.mate:last-child{border:0}
.mh{display:grid;grid-template-columns:minmax(0,1fr) 62px 84px 14px;gap:8px;align-items:center;font-size:12.5px;cursor:pointer}.mh .s{display:block}
.mh>i{font-style:normal;color:var(--muted);transition:transform .2s}.mate.op .mh>i{transform:rotate(90deg)}
.mbar{height:4px;background:var(--tr);border-radius:2px;margin-top:5px;overflow:hidden}.mbar i{display:block;height:100%;background:var(--acc)}
.rl{display:none;margin:8px 0 2px;background:var(--tr);border-radius:8px;padding:4px 10px}.mate.op .rl{display:block}
.rr{display:grid;grid-template-columns:86px 48px minmax(0,1fr);gap:8px;font-size:11.5px;padding:5px 0;border-bottom:1px solid rgba(255,255,255,.04)}.rr:last-child{border:0}.rr b{font-weight:600;text-align:right}
.shade{position:fixed;inset:0;background:rgba(0,0,0,.4);opacity:0;pointer-events:none;transition:opacity .2s;z-index:20}.shade.on{opacity:1;pointer-events:auto}
.drw{position:fixed;top:0;right:0;bottom:0;width:min(940px,80vw);background:#11151C;border-left:1px solid var(--line);box-shadow:-20px 0 40px rgba(0,0,0,.5);transform:translateX(100%);transition:transform .24s cubic-bezier(.2,.8,.2,1);overflow:auto;z-index:21;padding:18px 22px 40px}
.drw.on{transform:none}.drw .x{position:sticky;top:0;float:right;background:var(--card2);border:1px solid var(--line);color:var(--muted);width:32px;height:32px;border-radius:8px;font-size:18px;cursor:pointer;z-index:2}
.drw .ld{color:var(--muted);padding:40px 0;text-align:center}
.uh{display:flex;align-items:center;gap:12px;margin-bottom:14px}.av{width:48px;height:48px;border-radius:50%;background:var(--chip);display:flex;align-items:center;justify-content:center;font-weight:700;font-size:18px;border:2px solid var(--acc);flex:none;overflow:hidden}
.av img{width:100%;height:100%;object-fit:cover}.av.on{border-color:var(--go)}.av.ban{border-color:var(--bad)}.av.raid{border-color:var(--warn)}
.uh .nm{font-size:18px;font-weight:600}.uh .ss{color:var(--muted);font-size:12px;display:flex;gap:8px;align-items:center;flex-wrap:wrap}
.dcols{display:grid;grid-template-columns:minmax(0,1fr) minmax(0,1fr);gap:12px;align-items:start}.dcols>div{display:grid;gap:12px}
.toast{position:fixed;left:50%;bottom:24px;transform:translateX(-50%) translateY(20px);opacity:0;background:#1b2433;border:1px solid #2d3a50;color:#fff;padding:10px 16px;border-radius:12px;transition:.25s;font-size:13px;pointer-events:none;z-index:40}
.toast.on{opacity:1;transform:translateX(-50%)}
@media(max-width:1100px){.row2,.row3{grid-template-columns:minmax(0,1fr)}}
@media(max-width:1000px){.dcols{grid-template-columns:minmax(0,1fr)}}
@media(max-width:760px){
 body{font-size:14px}.app{grid-template-columns:minmax(0,1fr)}.side{display:none}.w{padding:14px 12px 90px}
 .g{grid-template-columns:1fr 1fr;gap:8px}.c{padding:12px}.v{font-size:22px}.p{padding:13px}
 .two{grid-template-columns:minmax(0,1fr)}input.q{min-width:0;flex-basis:100%}select.q{flex:1 1 30%;padding:10px}
 .seg{flex-wrap:nowrap;overflow-x:auto;max-width:100%;padding-bottom:2px}.seg a,.seg button{padding:7px 12px;font-size:12.5px}
 .btn{padding:10px 14px 10px 18px;font-size:13px;min-height:40px}
 .bulk{position:fixed;left:8px;right:8px;bottom:68px;z-index:15;margin:0;background:#141B26;box-shadow:0 -6px 24px rgba(0,0,0,.5)}.bulk .rt{margin-left:0;width:100%}.bulk .rt .btn{flex:1 1 45%;justify-content:center;white-space:normal;text-align:center;line-height:1.25}
 body.hasbulk .w{padding-bottom:240px}.bulk.b0{display:none}
 table.cards,table.cards tbody{display:block}table.cards tr:first-child{display:none}
 table.cards tr{display:grid;grid-template-columns:28px minmax(0,1fr) minmax(0,1fr);gap:4px 10px;padding:11px;margin-bottom:8px;border:1px solid var(--line);border-radius:12px;background:rgba(255,255,255,.02)}
 table.cards td{border:0;padding:0;white-space:normal;font-size:12.5px;overflow:hidden;text-overflow:ellipsis}table.cards td.ck{grid-row:span 5}
 table.cards td.nk{font-weight:600;font-size:14.5px}table.cards td[data-l]:before{content:attr(data-l) ": ";color:var(--muted)}
 table.cards:not(.hasck) tr{grid-template-columns:minmax(0,1fr) minmax(0,1fr)}
 .drw{width:100%;padding:14px 14px 90px}.kv{grid-template-columns:110px minmax(0,1fr)}
 .mtab{display:flex;position:fixed;left:0;right:0;bottom:0;height:62px;background:#0A0D12;border-top:1px solid var(--line);z-index:16;padding-bottom:env(safe-area-inset-bottom)}
 .mtab a{flex:1;display:flex;flex-direction:column;align-items:center;justify-content:center;gap:2px;font-size:10.5px;color:var(--muted);position:relative}
 .mtab a b{font-size:17px;font-weight:400}.mtab a.on{color:var(--acc)}.mtab a:hover{text-decoration:none}.mtab .badge{position:absolute;top:5px;left:calc(50% + 6px);height:16px;min-width:16px;font-size:10px}
 .toast{bottom:80px}
 .more{display:none;position:fixed;right:8px;bottom:70px;z-index:17;background:#141B26;border:1px solid var(--line);border-radius:12px;padding:6px;min-width:190px;box-shadow:0 -6px 24px rgba(0,0,0,.5)}.more.on{display:block}
}
.more{display:none}
body:not(.p-ban) .bulk .btn.d,body:not(.p-ban) .bulk .btn.g,body:not(.p-ban) .banui{display:none}body:not(.p-csv) .bulk .btn.a{display:none}
body:not(.p-ban):not(.p-csv) .bulk,body:not(.p-ban):not(.p-csv) .ck{display:none!important}body:not(.p-fb_act) .fb .acts,body:not(.p-fb_act) .fbtools{display:none}
.rc{display:grid;grid-template-columns:1fr 1fr;gap:6px}.rc div{font:600 14px ui-monospace,Consolas,monospace;background:var(--tr);border-radius:7px;padding:7px;text-align:center}
.mdl{position:fixed;inset:0;z-index:50;background:rgba(5,7,10,.55);display:flex;align-items:center;justify-content:center;padding:16px;opacity:0;transition:opacity .18s}
.mdl.on{opacity:1}.mbx{width:100%;max-width:430px;background:linear-gradient(180deg,rgba(255,255,255,.05),rgba(255,255,255,.01)),#151A23;border:1px solid #262C38;border-radius:14px;box-shadow:0 20px 60px rgba(0,0,0,.6),inset 0 1px 0 rgba(255,255,255,.06);padding:18px 20px 16px;transform:translateY(8px) scale(.98);transition:transform .18s}
.mdl.on .mbx{transform:none}.mbx.dg{border-color:#5a2626}.mt{font-weight:600;font-size:15px;margin-bottom:8px}.mx{color:#aab3c2;font-size:13px;line-height:1.55;white-space:pre-line;margin-bottom:12px}
.mfl{display:flex;flex-direction:column;gap:5px;margin-bottom:10px}.mfl span{color:var(--muted);font-size:12px}.mfl .q{width:100%;min-width:0}.mfl .mcp{font:600 15px ui-monospace,Consolas,monospace;letter-spacing:1px;text-align:center}
.mfl:has(.mcp){flex-direction:row;flex-wrap:wrap}.mfl:has(.mcp) span{width:100%}.mfl:has(.mcp) .q{flex:1}
.mbt{display:flex;justify-content:flex-end;gap:8px;margin-top:6px}.mbt .btn{min-width:96px;justify-content:center}
@media(max-width:760px){.mdl{align-items:flex-end;padding:10px}.mbx{max-width:none}.mbt .btn{flex:1}}
::-webkit-scrollbar{width:10px;height:10px;background:#0A0D12}::-webkit-scrollbar-track{background:#0A0D12}::-webkit-scrollbar-button{display:none;width:0;height:0}
::-webkit-scrollbar-thumb{background:#262C38;border-radius:10px;border:2px solid #0A0D12;min-height:40px}::-webkit-scrollbar-thumb:hover{background:#3a4456}::-webkit-scrollbar-thumb:active{background:#4DA3FF}::-webkit-scrollbar-corner{background:#0A0D12}
.drw::-webkit-scrollbar,.drw::-webkit-scrollbar-track,.drw::-webkit-scrollbar-corner{background:#11151C}.drw::-webkit-scrollbar-thumb{border-color:#11151C}
@supports (-moz-appearance:none){html,.drw{scrollbar-width:thin;scrollbar-color:#262C38 #0A0D12}}
::selection{background:rgba(77,163,255,.35);color:#fff}

html,body{cursor:url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='32' height='32' viewBox='0 0 32 32'%3E%3Cg transform='translate%28.8 1.4%29' opacity='.3'%3E%3Cpath d='M6 3.5v20.2l4.9-4.6 3.3 7.6 3.4-1.5-3.3-7.4h6.8z' fill=%22%23000%22/%3E%3C/g%3E%3Cpath d='M6 3.5v20.2l4.9-4.6 3.3 7.6 3.4-1.5-3.3-7.4h6.8z' fill='%23111317' stroke='%23FFFFFF' stroke-width='1.6' stroke-linejoin='round'/%3E%3C/svg%3E") 6 4,default}
a,button,select,summary,label,.btn,.seg a,.seg button,.nv,.mtab a,tr.lnk,.mh,[onclick],input[type=checkbox],input[type=radio],input[type=file],.chip a{cursor:url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='32' height='32' viewBox='0 0 32 32'%3E%3Cg transform='translate%28.8 1.4%29' opacity='.28'%3E%3Crect x='11' y='3' width='5.2' height='16' rx='2.6' fill=%22%23000%22 stroke=%22%23000%22 stroke-width=%223%22/%3E%3Crect x='15.6' y='11.4' width='4.6' height='9' rx='2.3' fill=%22%23000%22 stroke=%22%23000%22 stroke-width=%223%22/%3E%3Crect x='19.8' y='12.6' width='4.4' height='8.6' rx='2.2' fill=%22%23000%22 stroke=%22%23000%22 stroke-width=%223%22/%3E%3Crect x='23.6' y='14' width='4' height='8' rx='2' fill=%22%23000%22 stroke=%22%23000%22 stroke-width=%223%22/%3E%3Crect x='9.5' y='15.5' width='18' height='12.5' rx='5' fill=%22%23000%22 stroke=%22%23000%22 stroke-width=%223%22/%3E%3Crect x='4.2' y='15.4' width='5' height='9.5' rx='2.5' transform='rotate%28-38 6.7 20%29' fill=%22%23000%22 stroke=%22%23000%22 stroke-width=%223%22/%3E%3C/g%3E%3Crect x='11' y='3' width='5.2' height='16' rx='2.6' fill=%22%23111317%22 stroke=%22%23111317%22 stroke-width=%222.6%22 stroke-linejoin=%22round%22/%3E%3Crect x='15.6' y='11.4' width='4.6' height='9' rx='2.3' fill=%22%23111317%22 stroke=%22%23111317%22 stroke-width=%222.6%22 stroke-linejoin=%22round%22/%3E%3Crect x='19.8' y='12.6' width='4.4' height='8.6' rx='2.2' fill=%22%23111317%22 stroke=%22%23111317%22 stroke-width=%222.6%22 stroke-linejoin=%22round%22/%3E%3Crect x='23.6' y='14' width='4' height='8' rx='2' fill=%22%23111317%22 stroke=%22%23111317%22 stroke-width=%222.6%22 stroke-linejoin=%22round%22/%3E%3Crect x='9.5' y='15.5' width='18' height='12.5' rx='5' fill=%22%23111317%22 stroke=%22%23111317%22 stroke-width=%222.6%22 stroke-linejoin=%22round%22/%3E%3Crect x='4.2' y='15.4' width='5' height='9.5' rx='2.5' transform='rotate%28-38 6.7 20%29' fill=%22%23111317%22 stroke=%22%23111317%22 stroke-width=%222.6%22 stroke-linejoin=%22round%22/%3E%3Crect x='11' y='3' width='5.2' height='16' rx='2.6' fill=%22%23FFFFFF%22/%3E%3Crect x='15.6' y='11.4' width='4.6' height='9' rx='2.3' fill=%22%23FFFFFF%22/%3E%3Crect x='19.8' y='12.6' width='4.4' height='8.6' rx='2.2' fill=%22%23FFFFFF%22/%3E%3Crect x='23.6' y='14' width='4' height='8' rx='2' fill=%22%23FFFFFF%22/%3E%3Crect x='9.5' y='15.5' width='18' height='12.5' rx='5' fill=%22%23FFFFFF%22/%3E%3Crect x='4.2' y='15.4' width='5' height='9.5' rx='2.5' transform='rotate%28-38 6.7 20%29' fill=%22%23FFFFFF%22/%3E%3Cpath d='M15.9 13.2v4.8M20 14.4v4.2M23.8 15.6v3.6' stroke='%23111317' stroke-width='1.1' stroke-linecap='round'/%3E%3C/svg%3E") 13 3,pointer}
input[type=text],input[type=password],input[type=datetime-local],input:not([type]),input.q,textarea,.mcp{cursor:url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='32' height='32' viewBox='0 0 32 32'%3E%3Cpath d='M11.5 5.5h3.2c.8 0 1.3.4 1.3 1.3 0-.9.5-1.3 1.3-1.3h3.2M16 6.8v18.4M11.5 26.5h3.2c.8 0 1.3-.4 1.3-1.3 0 .9.5 1.3 1.3 1.3h3.2M13.6 16h4.8' fill='none' stroke='%23FFFFFF' stroke-width='3.6' stroke-linecap='round' stroke-linejoin='round'/%3E%3Cpath d='M11.5 5.5h3.2c.8 0 1.3.4 1.3 1.3 0-.9.5-1.3 1.3-1.3h3.2M16 6.8v18.4M11.5 26.5h3.2c.8 0 1.3-.4 1.3-1.3 0 .9.5 1.3 1.3 1.3h3.2M13.6 16h4.8' fill='none' stroke='%23111317' stroke-width='1.5' stroke-linecap='round' stroke-linejoin='round'/%3E%3C/svg%3E") 16 16,text}
select.q{cursor:url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='32' height='32' viewBox='0 0 32 32'%3E%3Cg transform='translate%28.8 1.4%29' opacity='.28'%3E%3Crect x='11' y='3' width='5.2' height='16' rx='2.6' fill=%22%23000%22 stroke=%22%23000%22 stroke-width=%223%22/%3E%3Crect x='15.6' y='11.4' width='4.6' height='9' rx='2.3' fill=%22%23000%22 stroke=%22%23000%22 stroke-width=%223%22/%3E%3Crect x='19.8' y='12.6' width='4.4' height='8.6' rx='2.2' fill=%22%23000%22 stroke=%22%23000%22 stroke-width=%223%22/%3E%3Crect x='23.6' y='14' width='4' height='8' rx='2' fill=%22%23000%22 stroke=%22%23000%22 stroke-width=%223%22/%3E%3Crect x='9.5' y='15.5' width='18' height='12.5' rx='5' fill=%22%23000%22 stroke=%22%23000%22 stroke-width=%223%22/%3E%3Crect x='4.2' y='15.4' width='5' height='9.5' rx='2.5' transform='rotate%28-38 6.7 20%29' fill=%22%23000%22 stroke=%22%23000%22 stroke-width=%223%22/%3E%3C/g%3E%3Crect x='11' y='3' width='5.2' height='16' rx='2.6' fill=%22%23111317%22 stroke=%22%23111317%22 stroke-width=%222.6%22 stroke-linejoin=%22round%22/%3E%3Crect x='15.6' y='11.4' width='4.6' height='9' rx='2.3' fill=%22%23111317%22 stroke=%22%23111317%22 stroke-width=%222.6%22 stroke-linejoin=%22round%22/%3E%3Crect x='19.8' y='12.6' width='4.4' height='8.6' rx='2.2' fill=%22%23111317%22 stroke=%22%23111317%22 stroke-width=%222.6%22 stroke-linejoin=%22round%22/%3E%3Crect x='23.6' y='14' width='4' height='8' rx='2' fill=%22%23111317%22 stroke=%22%23111317%22 stroke-width=%222.6%22 stroke-linejoin=%22round%22/%3E%3Crect x='9.5' y='15.5' width='18' height='12.5' rx='5' fill=%22%23111317%22 stroke=%22%23111317%22 stroke-width=%222.6%22 stroke-linejoin=%22round%22/%3E%3Crect x='4.2' y='15.4' width='5' height='9.5' rx='2.5' transform='rotate%28-38 6.7 20%29' fill=%22%23111317%22 stroke=%22%23111317%22 stroke-width=%222.6%22 stroke-linejoin=%22round%22/%3E%3Crect x='11' y='3' width='5.2' height='16' rx='2.6' fill=%22%23FFFFFF%22/%3E%3Crect x='15.6' y='11.4' width='4.6' height='9' rx='2.3' fill=%22%23FFFFFF%22/%3E%3Crect x='19.8' y='12.6' width='4.4' height='8.6' rx='2.2' fill=%22%23FFFFFF%22/%3E%3Crect x='23.6' y='14' width='4' height='8' rx='2' fill=%22%23FFFFFF%22/%3E%3Crect x='9.5' y='15.5' width='18' height='12.5' rx='5' fill=%22%23FFFFFF%22/%3E%3Crect x='4.2' y='15.4' width='5' height='9.5' rx='2.5' transform='rotate%28-38 6.7 20%29' fill=%22%23FFFFFF%22/%3E%3Cpath d='M15.9 13.2v4.8M20 14.4v4.2M23.8 15.6v3.6' stroke='%23111317' stroke-width='1.1' stroke-linecap='round'/%3E%3C/svg%3E") 13 3,pointer}
:disabled,[aria-disabled=true],input:disabled{cursor:url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='32' height='32' viewBox='0 0 32 32'%3E%3Cpath d='M6 3.5v20.2l4.9-4.6 3.3 7.6 3.4-1.5-3.3-7.4h6.8z' fill='%23111317' stroke='%23FFFFFF' stroke-width='1.6' stroke-linejoin='round' transform='scale%28.82%29'/%3E%3Ccircle cx='22.5' cy='22.5' r='6.3' fill='%23FFFFFF' stroke='%23111317' stroke-width='1.2'/%3E%3Ccircle cx='22.5' cy='22.5' r='4.6' fill='none' stroke='%23E5484D' stroke-width='2'/%3E%3Cpath d='M19.3 25.7l6.4-6.4' stroke='%23E5484D' stroke-width='2'/%3E%3C/svg%3E") 5 3,not-allowed!important}
html.busy,html.busy *{cursor:url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='32' height='32' viewBox='0 0 32 32'%3E%3Cpath d='M6 3.5v20.2l4.9-4.6 3.3 7.6 3.4-1.5-3.3-7.4h6.8z' fill='%23111317' stroke='%23FFFFFF' stroke-width='1.6' stroke-linejoin='round' transform='scale%28.82%29'/%3E%3Cg transform='translate%2813 13%29 scale%28.55%29'%3E%3Ccircle cx='16' cy='16' r='10.5' fill='none' stroke='%23FFFFFF' stroke-width='6'/%3E%3Ccircle cx='16' cy='16' r='10.5' fill='none' stroke='%232B3442' stroke-width='3.6'/%3E%3Cpath d='M16 5.5a10.5 10.5 0 0 1 10.5 10.5' fill='none' stroke='%234DA3FF' stroke-width='3.6' stroke-linecap='round'/%3E%3C/g%3E%3C/svg%3E") 5 3,progress!important}
.drw .ld,.ldw{cursor:url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='32' height='32' viewBox='0 0 32 32'%3E%3Ccircle cx='16' cy='16' r='10.5' fill='none' stroke='%23FFFFFF' stroke-width='6'/%3E%3Ccircle cx='16' cy='16' r='10.5' fill='none' stroke='%232B3442' stroke-width='3.6'/%3E%3Cpath d='M16 5.5a10.5 10.5 0 0 1 10.5 10.5' fill='none' stroke='%234DA3FF' stroke-width='3.6' stroke-linecap='round'/%3E%3C/svg%3E") 16 16,wait}
.cur-grab{cursor:url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='32' height='32' viewBox='0 0 32 32'%3E%3Cg transform='translate%28.8 1.4%29' opacity='.28'%3E%3Crect x='9.2' y='4.5' width='4.4' height='14' rx='2.2' transform='rotate%28-8 11.4 11%29' fill=%22%23000%22 stroke=%22%23000%22 stroke-width=%223%22/%3E%3Crect x='13.8' y='2.8' width='4.4' height='15' rx='2.2' fill=%22%23000%22 stroke=%22%23000%22 stroke-width=%223%22/%3E%3Crect x='18.4' y='4' width='4.4' height='14' rx='2.2' transform='rotate%286 20.6 11%29' fill=%22%23000%22 stroke=%22%23000%22 stroke-width=%223%22/%3E%3Crect x='22.4' y='7.5' width='4' height='12' rx='2' transform='rotate%2814 24.4 13.5%29' fill=%22%23000%22 stroke=%22%23000%22 stroke-width=%223%22/%3E%3Crect x='8.6' y='14' width='17.8' height='14' rx='6' fill=%22%23000%22 stroke=%22%23000%22 stroke-width=%223%22/%3E%3Crect x='3.8' y='14.6' width='5' height='10.5' rx='2.5' transform='rotate%28-42 6.3 19.8%29' fill=%22%23000%22 stroke=%22%23000%22 stroke-width=%223%22/%3E%3C/g%3E%3Crect x='9.2' y='4.5' width='4.4' height='14' rx='2.2' transform='rotate%28-8 11.4 11%29' fill=%22%23111317%22 stroke=%22%23111317%22 stroke-width=%222.6%22 stroke-linejoin=%22round%22/%3E%3Crect x='13.8' y='2.8' width='4.4' height='15' rx='2.2' fill=%22%23111317%22 stroke=%22%23111317%22 stroke-width=%222.6%22 stroke-linejoin=%22round%22/%3E%3Crect x='18.4' y='4' width='4.4' height='14' rx='2.2' transform='rotate%286 20.6 11%29' fill=%22%23111317%22 stroke=%22%23111317%22 stroke-width=%222.6%22 stroke-linejoin=%22round%22/%3E%3Crect x='22.4' y='7.5' width='4' height='12' rx='2' transform='rotate%2814 24.4 13.5%29' fill=%22%23111317%22 stroke=%22%23111317%22 stroke-width=%222.6%22 stroke-linejoin=%22round%22/%3E%3Crect x='8.6' y='14' width='17.8' height='14' rx='6' fill=%22%23111317%22 stroke=%22%23111317%22 stroke-width=%222.6%22 stroke-linejoin=%22round%22/%3E%3Crect x='3.8' y='14.6' width='5' height='10.5' rx='2.5' transform='rotate%28-42 6.3 19.8%29' fill=%22%23111317%22 stroke=%22%23111317%22 stroke-width=%222.6%22 stroke-linejoin=%22round%22/%3E%3Crect x='9.2' y='4.5' width='4.4' height='14' rx='2.2' transform='rotate%28-8 11.4 11%29' fill=%22%23FFFFFF%22/%3E%3Crect x='13.8' y='2.8' width='4.4' height='15' rx='2.2' fill=%22%23FFFFFF%22/%3E%3Crect x='18.4' y='4' width='4.4' height='14' rx='2.2' transform='rotate%286 20.6 11%29' fill=%22%23FFFFFF%22/%3E%3Crect x='22.4' y='7.5' width='4' height='12' rx='2' transform='rotate%2814 24.4 13.5%29' fill=%22%23FFFFFF%22/%3E%3Crect x='8.6' y='14' width='17.8' height='14' rx='6' fill=%22%23FFFFFF%22/%3E%3Crect x='3.8' y='14.6' width='5' height='10.5' rx='2.5' transform='rotate%28-42 6.3 19.8%29' fill=%22%23FFFFFF%22/%3E%3C/svg%3E") 16 16,grab}.cur-grabbing,.cur-grabbing *{cursor:url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='32' height='32' viewBox='0 0 32 32'%3E%3Cg transform='translate%28.8 1.4%29' opacity='.28'%3E%3Crect x='9' y='10.6' width='4.4' height='7.5' rx='2.2' fill=%22%23000%22 stroke=%22%23000%22 stroke-width=%223%22/%3E%3Crect x='13.3' y='9.8' width='4.4' height='8' rx='2.2' fill=%22%23000%22 stroke=%22%23000%22 stroke-width=%223%22/%3E%3Crect x='17.6' y='10.2' width='4.4' height='8' rx='2.2' fill=%22%23000%22 stroke=%22%23000%22 stroke-width=%223%22/%3E%3Crect x='21.8' y='11.4' width='4' height='7' rx='2' fill=%22%23000%22 stroke=%22%23000%22 stroke-width=%223%22/%3E%3Crect x='8.4' y='14' width='18' height='13.5' rx='6' fill=%22%23000%22 stroke=%22%23000%22 stroke-width=%223%22/%3E%3Crect x='5.2' y='15.6' width='5' height='8.5' rx='2.5' transform='rotate%28-30 7.7 19.8%29' fill=%22%23000%22 stroke=%22%23000%22 stroke-width=%223%22/%3E%3C/g%3E%3Crect x='9' y='10.6' width='4.4' height='7.5' rx='2.2' fill=%22%23111317%22 stroke=%22%23111317%22 stroke-width=%222.6%22 stroke-linejoin=%22round%22/%3E%3Crect x='13.3' y='9.8' width='4.4' height='8' rx='2.2' fill=%22%23111317%22 stroke=%22%23111317%22 stroke-width=%222.6%22 stroke-linejoin=%22round%22/%3E%3Crect x='17.6' y='10.2' width='4.4' height='8' rx='2.2' fill=%22%23111317%22 stroke=%22%23111317%22 stroke-width=%222.6%22 stroke-linejoin=%22round%22/%3E%3Crect x='21.8' y='11.4' width='4' height='7' rx='2' fill=%22%23111317%22 stroke=%22%23111317%22 stroke-width=%222.6%22 stroke-linejoin=%22round%22/%3E%3Crect x='8.4' y='14' width='18' height='13.5' rx='6' fill=%22%23111317%22 stroke=%22%23111317%22 stroke-width=%222.6%22 stroke-linejoin=%22round%22/%3E%3Crect x='5.2' y='15.6' width='5' height='8.5' rx='2.5' transform='rotate%28-30 7.7 19.8%29' fill=%22%23111317%22 stroke=%22%23111317%22 stroke-width=%222.6%22 stroke-linejoin=%22round%22/%3E%3Crect x='9' y='10.6' width='4.4' height='7.5' rx='2.2' fill=%22%23FFFFFF%22/%3E%3Crect x='13.3' y='9.8' width='4.4' height='8' rx='2.2' fill=%22%23FFFFFF%22/%3E%3Crect x='17.6' y='10.2' width='4.4' height='8' rx='2.2' fill=%22%23FFFFFF%22/%3E%3Crect x='21.8' y='11.4' width='4' height='7' rx='2' fill=%22%23FFFFFF%22/%3E%3Crect x='8.4' y='14' width='18' height='13.5' rx='6' fill=%22%23FFFFFF%22/%3E%3Crect x='5.2' y='15.6' width='5' height='8.5' rx='2.5' transform='rotate%28-30 7.7 19.8%29' fill=%22%23FFFFFF%22/%3E%3Cpath d='M13.4 12.4v3.4M17.7 12v3.6M21.9 12.8v3.2' stroke='%23111317' stroke-width='1.1' stroke-linecap='round'/%3E%3C/svg%3E") 16 16,grabbing!important}
.cur-ew{cursor:url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='32' height='32' viewBox='0 0 32 32'%3E%3Cg transform='translate%28.6 1%29' opacity='.25'%3E%3Cpath d='M3.5 16l5.8-5.6v3.4h5.4V10h2.6v3.8h5.4v-3.4l5.8 5.6-5.8 5.6v-3.4h-5.4V22h-2.6v-3.8H9.3v3.4z' fill='%23000'/%3E%3C/g%3E%3Cpath d='M3.5 16l5.8-5.6v3.4h5.4V10h2.6v3.8h5.4v-3.4l5.8 5.6-5.8 5.6v-3.4h-5.4V22h-2.6v-3.8H9.3v3.4z' fill='%23111317' stroke='%23FFFFFF' stroke-width='1.4' stroke-linejoin='round'/%3E%3C/svg%3E") 16 16,ew-resize}.cur-ns{cursor:url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='32' height='32' viewBox='0 0 32 32'%3E%3Cg transform='rotate%2890 16 16%29'%3E%3Cg transform='translate%281 -.6%29' opacity='.25'%3E%3Cpath d='M3.5 16l5.8-5.6v3.4h5.4V10h2.6v3.8h5.4v-3.4l5.8 5.6-5.8 5.6v-3.4h-5.4V22h-2.6v-3.8H9.3v3.4z' fill='%23000'/%3E%3C/g%3E%3Cpath d='M3.5 16l5.8-5.6v3.4h5.4V10h2.6v3.8h5.4v-3.4l5.8 5.6-5.8 5.6v-3.4h-5.4V22h-2.6v-3.8H9.3v3.4z' fill='%23111317' stroke='%23FFFFFF' stroke-width='1.4' stroke-linejoin='round'/%3E%3C/g%3E%3C/svg%3E") 16 16,ns-resize}.cur-cross{cursor:url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='32' height='32' viewBox='0 0 32 32'%3E%3Cpath d='M16 4v24M4 16h24' stroke='%23FFFFFF' stroke-width='3.4' stroke-linecap='round'/%3E%3Cpath d='M16 4v24M4 16h24' stroke='%23111317' stroke-width='1.4' stroke-linecap='round'/%3E%3C/svg%3E") 16 16,crosshair}
textarea{resize:vertical}`;


// общий скрипт панели: действия с обратной связью без перезагрузки страницы
const JS = `const KEY=new URLSearchParams(location.search).get("key");
(function(){let n=0;const f=window.fetch.bind(window);window.fetch=function(){n++;document.documentElement.classList.add("busy");return f.apply(null,arguments).finally(()=>{if(--n<=0){n=0;document.documentElement.classList.remove("busy")}})}})();
// ---- свои окна вместо системных confirm/prompt
function uiModal(o){return new Promise(res=>{const w=document.createElement("div");w.className="mdl";
 const box=document.createElement("div");box.className="mbx"+(o.danger?" dg":"");w.appendChild(box);
 const h=document.createElement("div");h.className="mt";h.textContent=o.title||"Подтверди действие";box.appendChild(h);
 if(o.text){const t=document.createElement("div");t.className="mx";t.textContent=o.text;box.appendChild(t)}
 const inputs={};(o.fields||[]).forEach(f=>{const l=document.createElement("label");l.className="mfl";if(f.label){const s=document.createElement("span");s.textContent=f.label;l.appendChild(s)}
  let el;if(f.type==="select"){el=document.createElement("select");el.className="q";f.options.forEach(([v,t])=>{const op=document.createElement("option");op.value=v;op.textContent=t;if(String(v)===String(f.value))op.selected=true;el.appendChild(op)})}
  else{el=document.createElement("input");el.type="text";el.className="q";el.value=f.value||"";if(f.placeholder)el.placeholder=f.placeholder;if(f.type==="copy"){el.readOnly=true;el.classList.add("mcp")}}
  l.appendChild(el);if(f.type==="copy"){const c=document.createElement("button");c.type="button";c.className="btn a";c.textContent="Копировать";c.onclick=()=>{navigator.clipboard.writeText(el.value).then(()=>{c.textContent="Скопировано"})};l.appendChild(c)}
  box.appendChild(l);inputs[f.id]=el});
 const bar=document.createElement("div");bar.className="mbt";box.appendChild(bar);
 const done=v=>{document.removeEventListener("keydown",key,true);w.classList.remove("on");setTimeout(()=>w.remove(),180);res(v)};
 const val=()=>{if(!o.fields)return true;const r={};for(const k in inputs)r[k]=inputs[k].value;return r};
 if(o.cancel!==false){const c=document.createElement("button");c.className="btn";c.textContent=o.cancel||"Отмена";c.onclick=()=>done(o.fields?null:false);bar.appendChild(c)}
 const ok=document.createElement("button");ok.className="btn "+(o.danger?"d":"a")+" mok";ok.textContent=o.ok||"OK";ok.onclick=()=>done(val());bar.appendChild(ok);
 const key=e=>{if(e.key==="Escape"){e.preventDefault();done(o.fields?null:false)}else if(e.key==="Enter"&&e.target.tagName!=="TEXTAREA"&&e.target.tagName!=="BUTTON"){e.preventDefault();done(val())}};
 document.addEventListener("keydown",key,true);w.addEventListener("mousedown",e=>{if(e.target===w)done(o.fields?null:false)});
 document.body.appendChild(w);requestAnimationFrame(()=>w.classList.add("on"));
 const first=box.querySelector("input:not([readonly]),select");(first||ok).focus();if(first&&first.select)first.select()})}
const uiConfirm=(text,o)=>uiModal(Object.assign({text},o||{}));
const BADGE_OPT=[["beta","Бета-тестер"]];
const BAN_DAYS=[["1","1 день"],["3","3 дня"],["7","7 дней"],["14","14 дней"],["30","30 дней"],["90","90 дней"],["0","навсегда"]];
function toast(t){let e=document.getElementById("toast");e.textContent=t;e.classList.add("on");clearTimeout(e._t);e._t=setTimeout(()=>e.classList.remove("on"),1800)}
async function fa(rid,a,extra){
 if(a==="purge"&&!await uiConfirm("Сообщение и вложения удалятся без возможности восстановить.",{title:"Удалить навсегда?",ok:"Удалить",danger:1}))return;
 const card=document.getElementById("fb"+rid),view=document.body.dataset.view||"";
 const body=Object.assign({rid,a,view},extra||{});
 let r;try{r=await fetch("/stats/fb/act",{method:"POST",headers:{"content-type":"application/json"},body:JSON.stringify(body)})}catch(e){toast("Нет связи с сервером");return}
 if(!r.ok){toast("Ошибка: "+r.status);return}
 const j=await r.json();
 if(j.counts)for(const[k,v]of Object.entries(j.counts)){document.querySelectorAll('[data-cnt="'+k+'"]').forEach(e=>{e.textContent=v;if(e.classList.contains("badge"))e.style.display=v?"":"none"})}
 if(a==="readall"||a==="emptytrash"){setTimeout(()=>location.reload(),400);toast(j.msg);return}
 if(card){if(j.html&&j.keep){const t=document.createElement("div");t.innerHTML=j.html;card.replaceWith(t.firstElementChild)}
  else{card.classList.add("gone");setTimeout(()=>{card.remove();if(!document.querySelector(".fb"))location.reload()},260)}}
 toast(j.msg||"Готово")}
function noteEdit(rid){document.getElementById("ned"+rid).classList.toggle("on");document.querySelector("#ned"+rid+" textarea").focus()}
function noteSave(rid){fa(rid,"note",{note:document.querySelector("#ned"+rid+" textarea").value})}
function filterUsers(){const g=id=>(document.getElementById(id)||{}).value||"",q=g("uq").toLowerCase(),f=document.body.dataset.uf||"all",
 ver=g("uver"),cc=g("ucc"),per=g("uper"),now=Date.now(),D=86400000;let n=0;
 document.querySelectorAll("tr[data-u]").forEach(tr=>{let ok=(f==="all"||tr.dataset.f.split(" ").includes(f))&&(!q||tr.dataset.s.includes(q))&&(!ver||tr.dataset.ver===ver)&&(!cc||tr.dataset.cc===cc);
  if(ok&&per){const days=+per.slice(1),t=+(per[0]==="a"?tr.dataset.last:tr.dataset.first);ok=now-t<=days*D}
  tr.style.display=ok?"":"none";n+=ok});
 const c=document.getElementById("ushown");if(c)c.textContent=n;if(typeof bulkUpd==="function")bulkUpd()}
// сортировка таблиц class="srt": клик по заголовку - сначала от большего к меньшему, повторный - наоборот.
// Значение ячейки - data-v (число или строка), иначе текст.
function srt(th){const t=th.closest("table"),i=[...th.parentNode.children].indexOf(th),d=th.dataset.d==="d"?"a":"d";
 t.querySelectorAll("th").forEach(x=>delete x.dataset.d);th.dataset.d=d;
 const rows=[...t.querySelectorAll("tr")].filter(r=>r.querySelector("td")&&r.children.length>i);
 const val=r=>{const c=r.children[i],v=c.dataset.v!==undefined?c.dataset.v:c.textContent.trim();const n=Number(v);return v!==""&&!isNaN(n)?n:v.toLowerCase()};
 rows.sort((a,b)=>{const x=val(a),y=val(b),r=typeof x==="number"&&typeof y==="number"?x-y:String(x).localeCompare(String(y),"ru");return d==="d"?-r:r});
 const p=rows[0]&&rows[0].parentNode;rows.forEach(r=>p.appendChild(r))}
document.addEventListener("click",e=>{const th=e.target.closest("table.srt th");if(th)srt(th)});
function uf(f,el){document.body.dataset.uf=f;document.querySelectorAll("#ufl button").forEach(b=>b.classList.toggle("on",b===el));filterUsers()}
const QK="?";
async function post(path,body){const r=await fetch(path+QK,{method:"POST",headers:{"content-type":"application/json"},body:JSON.stringify(body)});if(!r.ok)throw new Error(r.status);return r.json()}
// ---- карточка пользователя справа
let drwU="";
async function uOpen(u,push=true){const d=document.getElementById("drw"),b=document.getElementById("drwb");if(!d)return;drwU=u;
 b.innerHTML='<div class="ld">Загрузка…</div>';d.classList.add("on");document.getElementById("dsh").classList.add("on");d.scrollTop=0;
 if(push&&location.hash!=="#u="+u)history.pushState({drw:u},"","#u="+u);
 try{const r=await fetch("/stats/u"+QK+"&frag=1&u="+u);b.innerHTML=await r.text()}catch(e){b.innerHTML='<div class="ld">Нет связи с сервером</div>'}}
function drwHide(){document.getElementById("drw").classList.remove("on");document.getElementById("dsh").classList.remove("on");drwU=""}
function drwClose(){if(location.hash.startsWith("#u="))history.back();else drwHide()}
addEventListener("popstate",()=>{const m=location.hash.match(/^#u=([0-9a-f]{32})$/);if(m)uOpen(m[1],false);else drwHide()});
addEventListener("keydown",e=>{if(e.key==="Escape"&&drwU)drwClose()});
addEventListener("DOMContentLoaded",()=>{const m=location.hash.match(/^#u=([0-9a-f]{32})$/);if(m)uOpen(m[1],false);bulkUpd()});
document.addEventListener("click",e=>{if(e.ctrlKey||e.metaKey||e.shiftKey||e.button)return;
 const a=e.target.closest('a[href*="/stats/u?"]');if(a){const m=a.href.match(/[?&]u=([0-9a-f]{32})/);if(m){e.preventDefault();uOpen(m[1])}return}
 const tr=e.target.closest("tr[data-uid]");if(tr&&!e.target.closest("input,a,button,label")){uOpen(tr.dataset.uid)}});
// ---- блокировки из карточки
async function banAct(u,a){let body={u,a};
 if(a==="ban"){body.full=document.querySelector('input[name=bk]:checked').value==="1"?1:0;body.ip=document.getElementById("bip").checked?1:0;body.reason=document.getElementById("breason").value.trim();const bd=document.getElementById("bdays").value;
  if(bd==="d"){const t=new Date(document.getElementById("bdate").value).getTime();if(!(t>Date.now())){toast("Укажи дату в будущем");return}body.until=t}else body.days=+bd;
  if(!body.reason&&!await uiConfirm("Пользователь увидит «причина не указана».",{title:"Без причины?",ok:"Продолжить"}))return;
  if(!await uiConfirm((body.full?"Программа на его ПК перестанет запускаться.":"Программа будет работать, но писать в обратную связь он не сможет.")+"\\nСрок: "+(body.until?new Date(body.until).toLocaleString("ru-RU"):body.days?body.days+" дн.":"навсегда")+"\\nПричина: "+(body.reason||"не указана"),{title:body.full?"Заблокировать пользователя?":"Заблокировать обратную связь?",ok:"Заблокировать",danger:1}))return}
 else if(!await uiConfirm("Пользователь снова сможет пользоваться программой.",{title:"Снять блокировку?",ok:"Снять"}))return;
 try{await post("/stats/ban",body)}catch(e){toast("Ошибка: "+e.message);return}
 toast(a==="ban"?"Готово: заблокирован":"Блокировка снята");sessionStorage.setItem("reopen",u);setTimeout(()=>location.reload(),400)}
addEventListener("DOMContentLoaded",()=>{const u=sessionStorage.getItem("reopen");if(u){sessionStorage.removeItem("reopen");if(!location.hash)uOpen(u,false)}});
// ---- отметки и действия над несколькими
const vis=tr=>tr.style.display!=="none";
function picked(){return[...document.querySelectorAll("input.uck:checked")].filter(i=>vis(i.closest("tr")))}
function bulkUpd(){const bb=document.getElementById("bulk");if(!bb)return;const p=picked(),n=p.length;
 document.getElementById("bn").textContent="Выбрано: "+n;const h=document.getElementById("bh");
 if(h)h.textContent=n?p.slice(0,4).map(i=>{const c=i.closest("tr").querySelector(".nk");const a=c&&c.querySelector("a");return((a||c||{}).textContent||"").trim()}).join(", ")+(n>4?" и ещё "+(n-4):""):"отметь пользователей галочками";
 bb.classList.toggle("b0",!n);document.body.classList.toggle("hasbulk",n>0)}
document.addEventListener("change",e=>{if(e.target.matches("input.ckall")){const t=e.target.closest("table");t.querySelectorAll("tr").forEach(tr=>{const c=tr.querySelector("input.uck");if(c&&vis(tr))c.checked=e.target.checked})}
 if(e.target.matches("input.uck,input.ckall"))bulkUpd()});
async function bulkBan(full){const p=picked().map(i=>i.value);if(!p.length){toast("Отметь пользователей галочками");return}
 const names=p.map(u=>{const r=document.querySelector('tr[data-uid="'+u+'"] .nk');return r?r.textContent.trim():u.slice(0,6)});
 const f=await uiModal({title:(full?"Заблокировать":"Заблокировать обратную связь")+": "+p.length+" чел.",text:names.slice(0,8).join(", ")+(names.length>8?" и ещё "+(names.length-8):""),danger:1,ok:"Заблокировать",
  fields:[{id:"reason",label:"Причина (её увидит пользователь)",placeholder:"например, читы"},{id:"days",type:"select",label:"Срок",value:"0",options:BAN_DAYS}]});
 if(!f)return;const reason=f.reason,days=+f.days;
 try{const j=await post("/stats/ban",{a:"ban",us:p,full:full?1:0,reason:reason.trim(),days});toast("Заблокировано: "+j.n);setTimeout(()=>location.reload(),600)}catch(e){toast("Ошибка: "+e.message)}}
async function bdSet(acc,k,v,uid){if(!v&&!await uiConfirm("Значок пропадёт у пользователя в профиле и у ника.",{title:"Забрать значок?",ok:"Забрать",danger:1}))return;
 try{await post("/stats/badge",{acc,k,v});toast(v?"Значок выдан":"Значок забран");sessionStorage.setItem("reopen",uid);setTimeout(()=>location.reload(),400)}catch(e){toast("Ошибка: "+e.message)}}
async function bulkBadge(){const p=picked().map(i=>i.value);if(!p.length){toast("Отметь пользователей галочками");return}
 const f=await uiModal({title:"Значок: "+p.length+" чел.",text:"У кого нет аккаунта, будут пропущены.",ok:"Готово",fields:[{id:"k",type:"select",label:"Значок",value:"beta",options:BADGE_OPT},{id:"v",type:"select",label:"Действие",value:"1",options:[["1","Выдать"],["0","Забрать"]]}]});
 if(!f)return;try{const j=await post("/stats/badge",{us:p,k:f.k,v:+f.v});toast((+f.v?"Выдано: ":"Забрано: ")+j.n);setTimeout(()=>location.reload(),600)}catch(e){toast("Ошибка: "+e.message)}}
async function bulkUnban(kind){const p=picked().map(i=>i.value);if(!p.length){toast("Отметь пользователей галочками");return}
 if(!await uiConfirm(kind==="fb"?"Снимется только блокировка обратной связи.":"Снимутся все блокировки выбранных.",{title:(kind==="fb"?"Снять блокировку обратной связи":"Разблокировать")+": "+p.length+" чел.?",ok:"Снять"}))return;
 try{const j=await post("/stats/ban",{a:"unban",us:p,kind});toast(j.n?"Снято: "+j.n:"У выбранных нет такой блокировки");setTimeout(()=>location.reload(),600)}catch(e){toast("Ошибка: "+e.message)}}
function csvOut(btn){const t=(btn.closest(".p")||document).querySelector("table")||document.querySelector("table");if(!t)return;
 const head=[...t.rows[0].cells],skip=head.map(c=>c.classList.contains("ck"));let rows=[...t.rows].slice(1).filter(vis);
 const p=new Set(picked().map(i=>i.value));if(p.size)rows=rows.filter(r=>{const c=r.querySelector("input.uck");return c&&p.has(c.value)});
 const q=s=>'"'+String(s).replace(/\\s+/g," ").trim().replace(/"/g,'""')+'"';
 const out=[head.filter((c,i)=>!skip[i]).map(c=>q(c.textContent)).concat(rows[0]&&rows[0].dataset.uid?['"ID ПК"']:[]).join(";")];
 for(const r of rows)out.push([...r.cells].filter((c,i)=>!skip[i]).map(c=>q(c.textContent)).concat(r.dataset.uid?[q(r.dataset.uid)]:[]).join(";"));
 const a=document.createElement("a");a.href=URL.createObjectURL(new Blob(["\\ufeff"+out.join("\\r\\n")],{type:"text/csv;charset=utf-8"}));
 a.download="lockstep_"+(document.title.split(" - ")[1]||"export").replace(/\\s+/g,"_")+"_"+new Date().toISOString().slice(0,10)+".csv";a.click();
 post("/stats/log",{act:"csv",what:document.title.split(" - ")[1]||"",n:rows.length,sel:p.size?1:0,f:[...document.querySelectorAll(".seg .on,select.q,input.q")].map(e=>e.tagName==="SELECT"?(e.value?e.options[e.selectedIndex].text:""):e.tagName==="INPUT"?(e.value?"поиск «"+e.value+"»":""):e.textContent.replace(/\\d+$/,"").trim()).filter(Boolean).join(", "),names:rows.map(r=>(r.querySelector(".nk")||r.cells[1]).textContent.trim()).join(", ")}).catch(()=>{});toast("CSV: "+rows.length+" строк")}
// ---- фильтр на странице блокировок
function bf(f,el){document.body.dataset.bf=f;document.querySelectorAll("#bfl button").forEach(b=>b.classList.toggle("on",b===el));bfApply()}
function bfApply(){const f=document.body.dataset.bf||"all",q=((document.getElementById("bq")||{}).value||"").toLowerCase();
 document.querySelectorAll("tr[data-u]").forEach(tr=>{const ok=(f==="all"||tr.dataset.f===f)&&(!q||tr.dataset.s.includes(q));tr.style.display=ok?"":"none";if(!ok){const c=tr.querySelector("input.uck");if(c)c.checked=false}});bulkUpd()}

async function admAct(a,o){if(a==="del"&&!await uiConfirm("Вход и все сессии этого админа будут удалены.",{title:"Удалить админа?",ok:"Удалить",danger:1}))return;if(a==="disable"&&o.v&&!await uiConfirm("Он сразу выйдет из панели и не сможет войти, пока не включишь.",{title:"Отключить вход?",ok:"Отключить",danger:1}))return;
 if((a==="resetpw"||a==="reset2fa")&&!await uiConfirm(a==="resetpw"?"Будет выдан новый временный пароль, Google Authenticator сбросится, текущие сессии завершатся.":"Google Authenticator сбросится, при входе он подключит его заново. Сессии завершатся.",{title:a==="resetpw"?"Новый пароль?":"Сбросить код?",ok:"Сбросить",danger:1}))return;
 const r=await fetch("/stats/admins",{method:"POST",headers:{"content-type":"application/json"},body:JSON.stringify(Object.assign({a},o))});const j=await r.json().catch(()=>({err:"Ошибка "+r.status}));
 if(j.err){toast(j.err);return}if(j.show){await uiModal({title:"Временный пароль",text:"Логин: "+j.login+". Передай пароль лично, не в одном сообщении с логином. Больше он не покажется.",fields:[{id:"p",type:"copy",value:j.show}],ok:"Готово",cancel:false});location.reload()}else{toast(j.msg);setTimeout(()=>location.reload(),600)}}
async function rolePerm(el){const r=await fetch("/stats/admins",{method:"POST",headers:{"content-type":"application/json"},body:JSON.stringify({a:"perm",role:el.dataset.r,p:el.dataset.p,v:el.checked?1:0})});
 const j=await r.json().catch(()=>({err:"Ошибка"}));if(j.err){toast(j.err);el.checked=!el.checked}else toast(j.msg)}
async function meAct(a,o){const r=await fetch("/stats/me",{method:"POST",headers:{"content-type":"application/json"},body:JSON.stringify(Object.assign({a},o))});
 const j=await r.json().catch(()=>({err:"Ошибка"}));if(j.err){toast(j.err);return}toast(j.msg);
 if(j.codes)document.getElementById("rcout").innerHTML=j.codes.map(c=>"<div>"+c+"</div>").join("");else if(a!=="pw")setTimeout(()=>location.reload(),600);else document.querySelectorAll("input[type=password],#mc1").forEach(i=>i.value="")}
`;

async function navCounts(db) {
  const r = (await db.prepare(`SELECT (SELECT COUNT(*) FROM feedback WHERE status = 0 AND deleted_at IS NULL) n,
    (SELECT COUNT(DISTINCT COALESCE(device, uid)) FROM bans WHERE until IS NULL OR until > ?1) b`).bind(Date.now()).first()) || {};
  return { n: r.n || 0, b: r.b || 0 };
}
function page(title, body, opt = {}) {
  const adm = opt.adm, P = x => !adm || adm.perms.has(x);
  const nfb = opt.unread || 0, nb = opt.bans || 0;
  const items = [["home", "/stats", "▣", "Сводка", "Сводка", 0, "dash"], ["users", "/stats/users", "◉", "Пользователи", "Люди", 0, "users"], ["raids", "/stats/raids", "⚑", "Рейды и функции", "Рейды", 0, "raids"],
    ["fb", "/stats/fb", "✉", "Обратная связь", "Связь", nfb, "fb"], ["acc", "/stats/acc", "◈", "Аккаунты", "Аккаунты", 0, "acc"], ["bans", "/stats/bans", "⛔", "Блокировки", "Блоки", -nb, "bans"],
    ["log", "/stats/log", "☰", "Журнал", "Журнал", 0, "log"], ["admins", "/stats/admins", "⚙", "Админы и роли", "Админы", 0, "admins"]].filter(i => P(i[6]));
  const bd = n => n > 0 ? ` <span class="badge" data-cnt="new">${n}</span>` : n < 0 ? ` <span class="badge dk">${-n}</span>` : "";
  const side = adm ? `<aside class="side"><a class="logo" href="/stats">LOCKSTEP<small>admin</small></a>
${items.map(([id, h, ic, l, , n]) => `<a class="nv ${opt.tab === id ? "on" : ""}" href="${h}"><b>${ic}</b>${l}${id === "fb" ? ` <span class="badge" data-cnt="new" style="${n ? "" : "display:none"}">${n}</span>` : bd(n)}</a>`).join("")}
<div class="sp"></div><a class="nv ${opt.tab === "me" ? "on" : ""}" href="/stats/me"><b>☺</b>${esc(adm.login)} <span class="s" style="margin-left:auto">${esc(adm.roleTitle)}</span></a>
<div class="env">обновлено ${fmt(Date.now())} · <a href="javascript:location.reload()">обновить</a><br><a href="/stats/logout">выйти</a></div></aside>` : "";
  const MOB = ["home", "users", "fb", "bans", "raids"];
  const mob = items.filter(i => MOB.includes(i[0])).slice(0, 4), more = items.filter(i => !mob.includes(i));
  more.push(["me", "/stats/me", "☺", adm ? "Профиль · " + adm.login : "Профиль"]);
  const mtab = adm ? `<nav class="mtab">${mob.map(([id, h, ic, , m, n]) => `<a class="${opt.tab === id ? "on" : ""}" href="${h}"><b>${ic}</b>${m}${n > 0 ? `<span class="badge">${n}</span>` : ""}</a>`).join("")}
<a href="#" class="${more.some(i => i[0] === opt.tab) ? "on" : ""}" onclick="document.getElementById('more').classList.toggle('on');return false"><b>⋯</b>Ещё</a></nav>
<div class="more" id="more">${more.map(([id, h, ic, l]) => `<a class="nv ${opt.tab === id ? "on" : ""}" href="${h}"><b>${ic}</b>${esc(l)}</a>`).join("")}<a class="nv" href="/stats/logout"><b>⎋</b>Выйти</a></div>` : "";
  const pcls = adm ? [...adm.perms].map(x => "p-" + x).join(" ") : "";
  return new Response(`<!doctype html><html lang="ru"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="robots" content="noindex"><meta name="theme-color" content="#0D1016"><title>${esc(title)}</title>
<link rel="preconnect" href="https://fonts.gstatic.com" crossorigin><link href="https://fonts.googleapis.com/css2?family=Montserrat:wght@400;500;600;700&display=swap" rel="stylesheet">
<style>${CSS}</style></head><body class="${pcls}" data-view="${esc(opt.view || "")}"><div class="app">${side}<main class="w">${body}</main></div>${mtab}
<div class="shade" id="dsh" onclick="drwClose()"></div><aside class="drw" id="drw"><button class="x" onclick="drwClose()" aria-label="Закрыть">×</button><div id="drwb"></div></aside>
<div class="toast" id="toast"></div><script>${JS}</script></body></html>`,
    { headers: { "content-type": "text/html; charset=utf-8", "cache-control": "no-store", "x-robots-tag": "noindex", "x-frame-options": "DENY", "referrer-policy": "no-referrer" } });
}
const card = (t, v, s, cls = "") => `<div class="c ${cls}"><div class="t">${t}</div><div class="v">${v}</div><div class="s">${s}</div></div>`;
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
  const bans = (await db.prepare(`SELECT * FROM bans WHERE until IS NULL OR until > ?1 ORDER BY ts DESC`).bind(Date.now()).all()).results || [];
  const users = groupUsers(rows, now);
  for (const u of users) {
    u.bans = userBan(u, bans);
    u.banned = u.bans.length > 0;
    u.banFull = u.bans.some(b => b.full);
  }
  return { rows, users, bans };
}

// ================= Вход в панель: логин + пароль + код Google Authenticator, роли =================
// Первый вход: таблица admins пустая - /stats/login просит ADMIN_KEY (один раз) и создает владельца.
// После этого ключ в ссылке не действует. Потерял телефон - одноразовые резервные коды (выдаются при подключении).
// Сессия - cookie ls_adm (HttpOnly, Secure, SameSite=Strict), в базе только SHA-256 токена; 12 ч без действий - выход.
const ADM_PERMS = [
  ["dash", "Сводка"], ["users", "Пользователи и карточки"], ["pii", "Личные данные: IP, город, провайдер, ID ПК, Steam/Discord"],
  ["hw", "Железо и настройки программы"], ["raids", "Рейды и функции"], ["acc", "Аккаунты"], ["fb", "Обратная связь: читать"],
  ["fb_act", "Обратная связь: статусы, заметки, удаление"], ["bans", "Блокировки: смотреть"], ["ban", "Блокировать и снимать блокировки"],
  ["csv", "Выгрузка CSV"], ["log", "Журнал панели"], ["admins", "Админы и роли"], ["badge", "Выдавать и забирать значки"]];
const ADM_ROLES0 = {
  owner: ["Владелец", ADM_PERMS.map(p => p[0])],
  moderator: ["Модератор", ["dash", "users", "hw", "raids", "acc", "fb", "fb_act", "bans", "ban"]],
  viewer: ["Наблюдатель", ["dash", "users", "raids", "acc", "fb", "bans"]],
};
const ADM_IDLE = 12 * 3600000, ADM_MAX = 7 * DAY, ADM_FAILS = 5, ADM_FAIL_WIN = 15 * 60000;
let admReady = false;
async function ensureAdm(db) {
  if (admReady) return;
  await db.batch([
    db.prepare(`CREATE TABLE IF NOT EXISTS admins (id TEXT PRIMARY KEY, login TEXT UNIQUE, pass TEXT, salt TEXT, role TEXT, totp TEXT, totp_last INTEGER DEFAULT 0,
      rcodes TEXT, must_pw INTEGER DEFAULT 0, disabled INTEGER DEFAULT 0, created INTEGER, last_login INTEGER, last_ip TEXT, by TEXT)`),
    db.prepare(`CREATE TABLE IF NOT EXISTS admin_roles (role TEXT PRIMARY KEY, title TEXT, perms TEXT, sys INTEGER DEFAULT 0)`),
    db.prepare(`CREATE TABLE IF NOT EXISTS admin_sess (th TEXT PRIMARY KEY, admin TEXT, created INTEGER, last INTEGER, ip TEXT, ua TEXT)`),
    db.prepare(`CREATE TABLE IF NOT EXISTS admin_pending (tok TEXT PRIMARY KEY, kind TEXT, admin TEXT, login TEXT, pass TEXT, salt TEXT, totp TEXT, created INTEGER)`),
    ...Object.entries(ADM_ROLES0).map(([r, [t, p]]) => db.prepare(`INSERT OR IGNORE INTO admin_roles (role, title, perms, sys) VALUES (?1, ?2, ?3, 1)`).bind(r, t, JSON.stringify(p))),
  ]);
  admReady = true;
}
const b32a = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
function b32enc(bytes) { let bits = 0, v = 0, o = ""; for (const x of bytes) { v = (v << 8) | x; bits += 8; while (bits >= 5) { o += b32a[(v >>> (bits - 5)) & 31]; bits -= 5; } } if (bits) o += b32a[(v << (5 - bits)) & 31]; return o; }
function b32dec(s) { let bits = 0, v = 0; const o = []; for (const ch of s.replace(/=+$/, "").toUpperCase()) { const i = b32a.indexOf(ch); if (i < 0) continue; v = (v << 5) | i; bits += 5; if (bits >= 8) { o.push((v >>> (bits - 8)) & 255); bits -= 8; } } return new Uint8Array(o); }
async function totpAt(secret, step) {
  const key = await crypto.subtle.importKey("raw", b32dec(secret), { name: "HMAC", hash: "SHA-1" }, false, ["sign"]);
  const msg = new ArrayBuffer(8); new DataView(msg).setUint32(4, step);
  const h = new Uint8Array(await crypto.subtle.sign("HMAC", key, msg)), o = h[19] & 15;
  return String((((h[o] & 127) << 24) | (h[o + 1] << 16) | (h[o + 2] << 8) | h[o + 3]) % 1000000).padStart(6, "0");
}
// код подходит для текущих 30 с и соседних (часы телефона могут спешить); возвращает шаг или 0
async function totpCheck(secret, code, last = 0) {
  code = String(code || "").replace(/\s/g, "");
  if (!/^\d{6}$/.test(code)) return 0;
  const now = Math.floor(Date.now() / 30000);
  for (const s of [now, now - 1, now + 1]) if (s > last && await totpAt(secret, s) === code) return s;
  return 0;
}
async function pwHash(pw, salt) {
  const k = await crypto.subtle.importKey("raw", new TextEncoder().encode(pw), "PBKDF2", false, ["deriveBits"]);
  return hex(await crypto.subtle.deriveBits({ name: "PBKDF2", hash: "SHA-256", salt: new TextEncoder().encode(salt), iterations: 100000 }, k, 256));
}
function safeEq(a, b) { a = String(a); b = String(b); if (a.length !== b.length) return false; let d = 0; for (let i = 0; i < a.length; i++) d |= a.charCodeAt(i) ^ b.charCodeAt(i); return d === 0; }
const cookieOf = (req, n) => ((req.headers.get("cookie") || "").split(/;\s*/).find(c => c.startsWith(n + "=")) || "").slice(n.length + 1);
const ADM_COOKIE = (v, age) => `ls_adm=${v}; Path=/stats; HttpOnly; Secure; SameSite=Strict; Max-Age=${age}`;
async function admRoles(db) {
  const rs = (await db.prepare(`SELECT * FROM admin_roles ORDER BY CASE role WHEN 'owner' THEN 0 WHEN 'moderator' THEN 1 WHEN 'viewer' THEN 2 ELSE 3 END, title`).all()).results || [];
  const m = {};
  for (const r of rs) { let p = []; try { p = JSON.parse(r.perms || "[]"); } catch {} m[r.role] = { title: r.title, perms: new Set(r.role === "owner" ? ADM_PERMS.map(x => x[0]) : p), sys: r.sys }; }
  return m;
}
// кто вошел: req.adm = {id, login, role, roleTitle, perms:Set} или null
async function admAuth(req, env) {
  const db = env.DB;
  await ensureSchema(db); await ensureAdm(db);
  const tok = cookieOf(req, "ls_adm");
  if (!/^[0-9a-f]{64}$/.test(tok)) return null;
  const th = await sha256(tok), now = Date.now();
  const s = await db.prepare(`SELECT s.created sc, s.last sl, a.* FROM admin_sess s JOIN admins a ON a.id = s.admin WHERE s.th = ?1`).bind(th).first();
  if (!s || s.disabled || !s.totp || now - s.sl > ADM_IDLE || now - s.sc > ADM_MAX) return null;
  if (now - s.sl > 5 * 60000) await db.prepare(`UPDATE admin_sess SET last = ?1 WHERE th = ?2`).bind(now, th).run();
  const roles = await admRoles(db), r = roles[s.role] || { title: s.role, perms: new Set() };
  return { id: s.id, login: s.login, role: s.role, roleTitle: r.title, perms: r.perms, th };
}
const can = (req, p) => !!(req.adm && req.adm.perms.has(p));
const authed = req => !!req.adm;
// какая страница какое право требует
const ADM_ROUTES = [["GET", "/stats", "dash"], ["GET", "/stats/users", "users"], ["GET", "/stats/u", "users"], ["GET", "/stats/raids", "raids"], ["GET", "/stats/fb", "fb"],
  ["POST", "/stats/fb/act", "fb_act"], ["GET", "/stats/file", "fb"], ["GET", "/stats/acc", "acc"], ["GET", "/stats/bans", "bans"], ["POST", "/stats/ban", "ban"], ["POST", "/stats/badge", "badge"],
  ["GET", "/stats/log", "log"], ["POST", "/stats/log", "csv"], ["GET", "/stats/admins", "admins"], ["POST", "/stats/admins", "admins"]];
const ADM_HOME = [["dash", "/stats"], ["users", "/stats/users"], ["fb", "/stats/fb"], ["raids", "/stats/raids"], ["bans", "/stats/bans"], ["acc", "/stats/acc"], ["log", "/stats/log"], ["admins", "/stats/admins"]];
const admHome = adm => (ADM_HOME.find(([p]) => adm.perms.has(p)) || [0, "/stats/me"])[1];

function loginPage(inner, status = 200, headers = {}) {
  return new Response(`<!doctype html><html lang="ru"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="robots" content="noindex"><meta name="theme-color" content="#0D1016"><title>Lockstep - вход</title>
<link href="https://fonts.googleapis.com/css2?family=Montserrat:wght@400;500;600;700&display=swap" rel="stylesheet"><style>${CSS}
.lw{min-height:100vh;display:flex;align-items:center;justify-content:center;padding:20px}.lb{width:100%;max-width:400px}.lb .logo{display:block;text-align:center;padding:0 0 18px}
.lb input[type=text],.lb input[type=password]{width:100%;background:var(--tr);border:1px solid var(--line);border-radius:9px;padding:11px 13px;color:var(--text);font:14px Montserrat,sans-serif;outline:none;margin-bottom:10px}
.lb input:focus{border-color:var(--acc)}.lb .btn{width:100%;justify-content:center;padding:11px}.lb label{display:block;color:var(--muted);font-size:12px;margin:2px 0 5px}
.err{background:rgba(255,93,93,.1);border:1px solid #5a2626;color:#ff9a9a;border-radius:9px;padding:9px 12px;margin-bottom:12px;font-size:12.5px}
.code{font:600 15px ui-monospace,Consolas,monospace;letter-spacing:2px;background:var(--tr);border-radius:8px;padding:9px;text-align:center;word-break:break-all;margin:8px 0}
.pwerr{color:#ff6b6b;font-size:12.5px;margin:-4px 0 10px;min-height:0}.pwerr:empty{display:none}.lb input.bad{border-color:#ff5d5d}
#qr{background:#fff;padding:10px;border-radius:10px;width:200px;height:200px;margin:10px auto}.rc{display:grid;grid-template-columns:1fr 1fr;gap:6px}.rc div{font:600 14px ui-monospace,Consolas,monospace;background:var(--tr);border-radius:7px;padding:7px;text-align:center}
</style></head><body><div class="lw"><div class="lb"><div class="logo">LOCKSTEP<small>admin</small></div>${inner}</div></div>
<script>document.querySelectorAll("form").forEach(f=>{const a=f.querySelector("[data-pw='1']"),b=f.querySelector("[data-pw='2']"),e=f.querySelector(".pwerr");if(!a||!b||!e)return;let touched=false;
const chk=()=>{let m="";if(a.value&&a.value.length<10)m="Ошибка: пароль должен быть не короче 10 символов";else if(b.value&&touched&&a.value!==b.value)m="Ошибка: введённые пароли не совпадают";
e.textContent=m;b.classList.toggle("bad",m.includes("не совпадают"));a.classList.toggle("bad",m.includes("короче"));return!m};
a.addEventListener("input",chk);b.addEventListener("input",()=>{if(b.value.length>=a.value.length)touched=true;chk()});b.addEventListener("blur",()=>{touched=!!b.value;chk()});
f.addEventListener("submit",ev=>{touched=true;if(!chk()||a.value!==b.value){ev.preventDefault();if(a.value!==b.value)e.textContent="Ошибка: введённые пароли не совпадают";b.classList.add("bad");b.focus()}})})</script></body></html>`,
    { status, headers: { "content-type": "text/html; charset=utf-8", "cache-control": "no-store", "x-robots-tag": "noindex", "x-frame-options": "DENY", ...headers } });
}
const otpUri = (login, secret) => `otpauth://totp/${encodeURIComponent("Lockstep admin:" + login)}?secret=${secret}&issuer=${encodeURIComponent("Lockstep admin")}&period=30&digits=6`;
function enrollHtml(tok, login, secret, err = "", pw = false) {
  return `<div class="p"><h3>Подключи Google Authenticator</h3>${err ? `<div class="err">${esc(err)}</div>` : ""}
<div class="s" style="margin-bottom:6px">1. В приложении Google Authenticator нажми «+» → «Сканировать QR-код». На телефоне можно просто нажать кнопку ниже.</div>
<div id="qr"></div><a class="btn a" style="width:100%;justify-content:center;margin-bottom:8px" href="${esc(otpUri(login, secret))}">Открыть в приложении</a>
<div class="s">или введи ключ вручную:</div><div class="code">${secret.replace(/(.{4})/g, "$1 ").trim()}</div>
<form method="post" action="/stats/login" autocomplete="off"><input type="hidden" name="step" value="enroll"><input type="hidden" name="tok" value="${tok}">
${pw ? `<label>Придумай свой пароль (не меньше 10 символов)</label><input type="password" name="np" minlength="10" required autocomplete="new-password" data-pw="1"><input type="password" name="np2" minlength="10" required placeholder="ещё раз" autocomplete="new-password" data-pw="2"><div class="pwerr"></div>` : ""}
<label>2. Введи 6 цифр из приложения</label><input type="text" name="code" inputmode="numeric" pattern="[0-9 ]{6,7}" maxlength="7" required autofocus>
<button class="btn a">Подтвердить</button></form></div>
<script src="https://cdnjs.cloudflare.com/ajax/libs/qrcodejs/1.0.0/qrcode.min.js"></script><script>try{new QRCode(document.getElementById("qr"),{text:${JSON.stringify(otpUri(login, secret))},width:180,height:180})}catch(e){document.getElementById("qr").style.display="none"}</script>`;
}
async function admFailed(db, req, login) {
  const ip = req.headers.get("cf-connecting-ip") || "", t = Date.now() - ADM_FAIL_WIN;
  const r = await db.prepare(`SELECT SUM(ip = ?1) a, SUM(target = ?2) b FROM admin_log WHERE act = 'loginfail' AND ts > ?3`).bind(ip, login || "-", t).first() || {};
  return (r.a || 0) >= ADM_FAILS || (r.b || 0) >= ADM_FAILS;
}
async function newSession(db, req, admId) {
  const tok = randHex(32), now = Date.now();
  await db.batch([db.prepare(`INSERT INTO admin_sess (th, admin, created, last, ip, ua) VALUES (?1, ?2, ?3, ?3, ?4, ?5)`)
    .bind(await sha256(tok), admId, now, req.headers.get("cf-connecting-ip") || "", String(req.headers.get("user-agent") || "").slice(0, 300)),
    db.prepare(`UPDATE admins SET last_login = ?1, last_ip = ?2 WHERE id = ?3`).bind(now, req.headers.get("cf-connecting-ip") || "", admId),
    db.prepare(`DELETE FROM admin_sess WHERE last < ?1`).bind(now - ADM_MAX)]);
  return tok;
}
const rcodesNew = () => Array.from({ length: 8 }, () => randHex(5).toUpperCase().replace(/(.{5})/, "$1-"));
async function handleLogin(req, env) {
  const db = env.DB;
  await ensureSchema(db); await ensureAdm(db);
  const url = new URL(req.url), now = Date.now();
  const nAdm = ((await db.prepare(`SELECT COUNT(*) n FROM admins`).first()) || {}).n || 0;
  await db.prepare(`DELETE FROM admin_pending WHERE created < ?1`).bind(now - 15 * 60000).run();
  if (req.method === "GET") {
    if (req.adm) return Response.redirect(url.origin + admHome(req.adm), 302);
    if (!nAdm) return loginPage(setupForm(url.searchParams.get("key") && env.ADMIN_KEY && safeEq(url.searchParams.get("key"), env.ADMIN_KEY) ? url.searchParams.get("key") : ""));
    return loginPage(loginForm());
  }
  if ((req.headers.get("origin") || url.origin) !== url.origin) return new Response("bad origin", { status: 403 });
  const f = await req.formData(), g = n => String(f.get(n) || "");
  const step = g("step");
  if (step === "setup") {  // первый владелец
    if (nAdm) return loginPage(loginForm());
    if (await admFailed(db, req, "setup")) return loginPage(setupForm("", "Слишком много попыток. Подожди 15 минут."), 429);
    const login = g("login").trim().toLowerCase(), pw = g("pw");
    if (!env.ADMIN_KEY || !safeEq(g("key"), env.ADMIN_KEY)) { await alog(db, req, "loginfail", "setup", "неверный ключ при первой настройке"); return loginPage(setupForm("", "Неверный ключ."), 403); }
    const e = !/^[a-z0-9_.-]{3,32}$/.test(login) ? "Логин: 3-32 символа, латиница, цифры, _ . -" : pw.length < 10 ? "Пароль - не меньше 10 символов." : pw !== g("pw2") ? "Ошибка: введённые пароли не совпадают." : "";
    if (e) return loginPage(setupForm(g("key"), e));
    const salt = randHex(16), secret = b32enc(crypto.getRandomValues(new Uint8Array(20))), tok = randHex(24);
    await db.prepare(`INSERT INTO admin_pending (tok, kind, login, pass, salt, totp, created) VALUES (?1, 'setup', ?2, ?3, ?4, ?5, ?6)`).bind(tok, login, await pwHash(pw, salt), salt, secret, now).run();
    return loginPage(enrollHtml(tok, login, secret));
  }
  if (step === "enroll") {  // подтверждение Google Authenticator (первый владелец или новый админ)
    const p = await db.prepare(`SELECT * FROM admin_pending WHERE tok = ?1`).bind(g("tok")).first();
    if (!p) return loginPage(loginForm("Время вышло - войди заново."));
    const needPw = p.kind === "enroll" && !!(await db.prepare(`SELECT must_pw FROM admins WHERE id = ?1`).bind(p.admin).first() || {}).must_pw;
    if (needPw && (g("np").length < 10 || g("np") !== g("np2"))) return loginPage(enrollHtml(p.tok, p.login, p.totp, g("np").length < 10 ? "Пароль - не меньше 10 символов." : "Ошибка: введённые пароли не совпадают.", true));
    const st = await totpCheck(p.totp, g("code"));
    if (!st) return loginPage(enrollHtml(p.tok, p.login, p.totp, "Код не подошёл. Проверь время на телефоне и введи новый код.", needPw));
    const rc = rcodesNew(), rch = JSON.stringify(await Promise.all(rc.map(c => sha256(c))));
    let id = p.admin;
    if (p.kind === "setup") {
      if (((await db.prepare(`SELECT COUNT(*) n FROM admins`).first()) || {}).n) return loginPage(loginForm());
      id = randHex(16);
      await db.prepare(`INSERT INTO admins (id, login, pass, salt, role, totp, totp_last, rcodes, created, by) VALUES (?1, ?2, ?3, ?4, 'owner', ?5, ?6, ?7, ?8, 'настройка')`)
        .bind(id, p.login, p.pass, p.salt, p.totp, st, rch, now).run();
    } else {
      const salt = randHex(16);
      await db.prepare(`UPDATE admins SET totp = ?1, totp_last = ?2, rcodes = ?3${needPw ? ", pass = ?5, salt = ?6, must_pw = 0" : ""} WHERE id = ?4`)
        .bind(...[p.totp, st, rch, id].concat(needPw ? [await pwHash(g("np"), salt), salt] : [])).run();
    }
    await db.prepare(`DELETE FROM admin_pending WHERE tok = ?1`).bind(p.tok).run();
    req.adm = { login: p.login };
    await alog(db, req, "login2fa", p.login, "подключил Google Authenticator");
    const tok = await newSession(db, req, id);
    return loginPage(`<div class="p"><h3>Готово - вход защищён</h3><div class="s" style="margin-bottom:10px">Сохрани резервные коды (скриншот или менеджер паролей). Каждый срабатывает один раз вместо кода из приложения, если потеряешь телефон. Больше они не покажутся.</div>
<div class="rc">${rc.map(c => `<div>${c}</div>`).join("")}</div><a class="btn a" style="width:100%;justify-content:center;margin-top:14px" href="/stats">Перейти в панель</a></div>`, 200, { "set-cookie": ADM_COOKIE(tok, ADM_MAX / 1000) });
  }
  if (step === "login") {
    const login = g("login").trim().toLowerCase();
    if (await admFailed(db, req, login)) return loginPage(loginForm("Слишком много неудачных попыток. Подожди 15 минут.", login), 429);
    const a = await db.prepare(`SELECT * FROM admins WHERE login = ?1`).bind(login).first();
    const okPw = a && safeEq(await pwHash(g("pw"), a.salt), a.pass);
    if (!okPw || a.disabled) { await alog(db, req, "loginfail", login, a && a.disabled ? "вход отключён" : "неверный логин или пароль"); return loginPage(loginForm("Неверный логин, пароль или код.", login), 401); }
    if (!a.totp) {  // новый админ или сброшенный код - подключить приложение
      const secret = b32enc(crypto.getRandomValues(new Uint8Array(20))), tok = randHex(24);
      await db.prepare(`INSERT INTO admin_pending (tok, kind, admin, login, totp, created) VALUES (?1, 'enroll', ?2, ?3, ?4, ?5)`).bind(tok, a.id, a.login, secret, now).run();
      return loginPage(enrollHtml(tok, a.login, secret, "", !!a.must_pw));
    }
    const code = g("code").replace(/\s/g, "").toUpperCase();
    let st = await totpCheck(a.totp, code, a.totp_last), via = "";
    if (!st && /^[0-9A-F]{5}-?[0-9A-F]{5}$/.test(code)) {  // резервный код
      const list = JSON.parse(a.rcodes || "[]"), h = await sha256(code.replace(/^(.{5})-?/, "$1-"));
      if (list.includes(h)) { await db.prepare(`UPDATE admins SET rcodes = ?1 WHERE id = ?2`).bind(JSON.stringify(list.filter(x => x !== h)), a.id).run(); st = -1; via = ` · резервный код, осталось ${list.length - 1}`; }
    }
    if (!st) { await alog(db, req, "loginfail", login, "неверный код"); return loginPage(loginForm("Неверный логин, пароль или код.", login), 401); }
    if (st > 0) await db.prepare(`UPDATE admins SET totp_last = ?1 WHERE id = ?2`).bind(st, a.id).run();
    const tok = await newSession(db, req, a.id);
    req.adm = { login: a.login };
    await alog(db, req, "login", a.login, (via ? "по резервному коду" + via.replace(" · резервный код", "") : "по паролю и коду из приложения") + "; сессия до 12 ч без действий");
    return new Response(null, { status: 302, headers: { location: "/stats", "set-cookie": ADM_COOKIE(tok, ADM_MAX / 1000) } });
  }
  return loginPage(loginForm());
}
function loginForm(err = "", login = "") {
  return `<div class="p"><h3>Вход в панель</h3>${err ? `<div class="err">${esc(err)}</div>` : ""}<form method="post" action="/stats/login"><input type="hidden" name="step" value="login">
<label>Логин</label><input type="text" name="login" value="${esc(login)}" required autocomplete="username" autocapitalize="none" ${login ? "" : "autofocus"}>
<label>Пароль</label><input type="password" name="pw" required autocomplete="current-password" ${login ? "autofocus" : ""}>
<label>Код из Google Authenticator</label><input type="text" name="code" inputmode="numeric" maxlength="11" placeholder="6 цифр или резервный код" autocomplete="one-time-code">
<button class="btn a">Войти</button></form></div>`;
}
function setupForm(key = "", err = "") {
  return `<div class="p"><h3>Первая настройка</h3><div class="s" style="margin-bottom:10px">Создай владельца панели. Ключ нужен один раз - после этого вход только по логину, паролю и коду из Google Authenticator.</div>
${err ? `<div class="err">${esc(err)}</div>` : ""}<form method="post" action="/stats/login" autocomplete="off"><input type="hidden" name="step" value="setup">
${key ? `<input type="hidden" name="key" value="${esc(key)}">` : `<label>Текущий ключ панели (ADMIN_KEY)</label><input type="password" name="key" required>`}
<label>Логин</label><input type="text" name="login" required autocapitalize="none" placeholder="например, horr1zzon">
<label>Пароль (не меньше 10 символов)</label><input type="password" name="pw" minlength="10" required autocomplete="new-password" data-pw="1"><input type="password" name="pw2" minlength="10" required placeholder="ещё раз" autocomplete="new-password" data-pw="2"><div class="pwerr"></div>
<button class="btn a">Дальше</button></form></div>`;
}
async function handleLogout(req, env) {
  if (req.adm) { await env.DB.prepare(`DELETE FROM admin_sess WHERE th = ?1`).bind(req.adm.th).run(); await alog(env.DB, req, "logout", req.adm.login, "нажал «Выйти», сессия на этом устройстве завершена"); }
  return new Response(null, { status: 302, headers: { location: "/stats/login", "set-cookie": ADM_COOKIE("", 0) } });
}

// ---- админы и роли (право "admins"); владельцев трогает только владелец
async function handleAdminsPage(req, env) {
  const c = await adminCtxLite(req, env);
  const { db, now } = c;
  const roles = await admRoles(db);
  const ads = (await db.prepare(`SELECT a.*, (SELECT COUNT(*) FROM admin_sess s WHERE s.admin = a.id AND s.last > ?1) ns FROM admins a ORDER BY a.created`).bind(now - ADM_IDLE).all()).results || [];
  const me = req.adm, isOwner = me.role === "owner";
  const ropt = sel => Object.entries(roles).filter(([r]) => isOwner || r !== "owner").map(([r, x]) => `<option value="${r}"${r === sel ? " selected" : ""}>${esc(x.title)}</option>`).join("");
  const rows = ads.map(a => {
    const lock = a.role === "owner" && !isOwner, self = a.id === me.id;
    return `<tr><td class="nk">${esc(a.login)}${self ? ' <span class="s">(ты)</span>' : ""}</td>
<td data-l="Роль">${lock || self ? esc((roles[a.role] || {}).title || a.role) : `<select class="q" onchange="admAct('role',{id:'${a.id}',role:this.value})">${ropt(a.role)}</select>`}</td>
<td data-l="Вход">${a.disabled ? '<span class="chip ban">отключён</span>' : a.totp ? '<span class="chip on">код включён</span>' : '<span class="chip vl">ждёт первого входа</span>'}</td>
<td data-l="Последний вход">${a.last_login ? fmt(a.last_login) + ` <span class="s">${esc(a.last_ip || "")}</span>` : "-"}</td><td data-l="Сессий">${a.ns}</td>
<td style="white-space:normal">${lock || self ? "" : `<span style="display:inline-flex;gap:5px;flex-wrap:wrap"><button class="btn w" onclick="admAct('resetpw',{id:'${a.id}'})">Новый пароль</button>
<button class="btn w" onclick="admAct('reset2fa',{id:'${a.id}'})">Сбросить код</button><button class="btn" onclick="admAct('kick',{id:'${a.id}'})">Выкинуть из сессий</button>
<button class="btn ${a.disabled ? "g" : "d"}" onclick="admAct('disable',{id:'${a.id}',v:${a.disabled ? 0 : 1}})">${a.disabled ? "Включить" : "Отключить"}</button><button class="btn d" onclick="admAct('del',{id:'${a.id}'})">Удалить</button></span>`}</td></tr>`;
  }).join("");
  const rl = Object.entries(roles);
  const matrix = `<div style="overflow-x:auto"><table><tr><th>Право</th>${rl.map(([r, x]) => `<th style="text-align:center">${esc(x.title)}${!x.sys ? ` <a href="#" onclick="admAct('roledel',{role:'${r}'});return false" title="Удалить роль">×</a>` : ""}</th>`).join("")}</tr>
${ADM_PERMS.map(([p, t]) => `<tr><td style="white-space:normal">${esc(t)}</td>${rl.map(([r, x]) => `<td style="text-align:center"><input type="checkbox" ${x.perms.has(p) ? "checked" : ""} ${r === "owner" || (p === "admins" && !isOwner) ? "disabled" : ""} data-r="${r}" data-p="${p}" onchange="rolePerm(this)"></td>`).join("")}</tr>`).join("")}</table></div>`;
  return page("Lockstep - админы", `<div class="hd"><h1>Админы и роли</h1></div>
<div class="p" style="margin-bottom:12px"><h3>Админы <span class="s">${ads.length}</span></h3><div style="overflow-x:auto"><table class="cards"><tr><th>Логин</th><th>Роль</th><th>Вход</th><th>Последний вход</th><th>Сессий</th><th></th></tr>${rows}</table></div></div>
<div class="row2"><div class="p"><h3>Права ролей <span class="s">галочка сохраняется сразу</span></h3>${matrix}
<div class="tools" style="margin-top:12px"><input class="q" id="nrt" placeholder="Новая роль, например «Поддержка»" style="min-width:0"><button class="btn a" onclick="admAct('roleadd',{title:document.getElementById('nrt').value})">Добавить роль</button></div></div>
<div class="p"><h3>Добавить админа</h3><div class="frm"><input type="text" id="nal" placeholder="Логин (латиница, 3-32)" autocapitalize="none"><select class="q" id="nar">${ropt("moderator")}</select>
<button class="btn a" onclick="admAct('add',{login:document.getElementById('nal').value,role:document.getElementById('nar').value})">Создать</button>
<div class="s">Будет выдан временный пароль - передай его человеку лично. При первом входе он сам придумает пароль и подключит Google Authenticator.</div></div></div></div>`, { ...c.nav, tab: "admins" });
}
async function handleAdminsPost(req, env) {
  const db = env.DB, b = await readJson(req), me = req.adm, isOwner = me.role === "owner", now = Date.now();
  const J2 = (o, s = 200) => new Response(JSON.stringify(o), { status: s, headers: { "content-type": "application/json" } });
  const t = b.id ? await db.prepare(`SELECT * FROM admins WHERE id = ?1`).bind(String(b.id)).first() : null;
  const owners = async () => ((await db.prepare(`SELECT COUNT(*) n FROM admins WHERE role = 'owner' AND disabled = 0`).first()) || {}).n || 0;
  if (["role", "resetpw", "reset2fa", "kick", "disable", "del"].includes(b.a)) {
    if (!t) return J2({ err: "Админ не найден" }, 404);
    if (t.id === me.id) return J2({ err: "Себя менять нельзя - попроси другого владельца" }, 400);
    if (t.role === "owner" && !isOwner) return J2({ err: "Владельца может менять только владелец" }, 403);
  }
  const roles = await admRoles(db);
  const tmpPw = () => randHex(6).replace(/(.{4})(.{4})(.{4})/, "$1-$2-$3");
  const lg = (act, d) => alog(db, req, act, t ? t.login : "", d);
  switch (b.a) {
    case "add": {
      const login = String(b.login || "").trim().toLowerCase(), role = String(b.role || "");
      if (!/^[a-z0-9_.-]{3,32}$/.test(login)) return J2({ err: "Логин: 3-32 символа, латиница, цифры, _ . -" }, 400);
      if (!roles[role] || (role === "owner" && !isOwner)) return J2({ err: "Нет такой роли" }, 400);
      if (await db.prepare(`SELECT 1 FROM admins WHERE login = ?1`).bind(login).first()) return J2({ err: "Такой логин уже есть" }, 400);
      const pw = tmpPw(), salt = randHex(16);
      await db.prepare(`INSERT INTO admins (id, login, pass, salt, role, must_pw, created, by) VALUES (?1, ?2, ?3, ?4, ?5, 1, ?6, ?7)`).bind(randHex(16), login, await pwHash(pw, salt), salt, role, now, me.login).run();
      await alog(db, req, "adm_add", login, `роль «${roles[role].title}»; права: ${[...roles[role].perms].map(x => (ADM_PERMS.find(p => p[0] === x) || [0, x])[1]).join(" / ") || "нет"}; выдан временный пароль, при первом входе придумает свой и подключит Google Authenticator`);
      return J2({ ok: 1, msg: `Создан ${login}`, show: pw, login });
    }
    case "role":
      if (!roles[b.role] || (b.role === "owner" && !isOwner)) return J2({ err: "Нет такой роли" }, 400);
      if (t.role === "owner" && b.role !== "owner" && await owners() < 2) return J2({ err: "Должен остаться хотя бы один владелец" }, 400);
      await db.prepare(`UPDATE admins SET role = ?1 WHERE id = ?2`).bind(b.role, t.id).run(); await lg("adm_role", `роль: «${(roles[t.role] || {}).title || t.role}» → «${roles[b.role].title}»`); return J2({ ok: 1, msg: "Роль изменена" });
    case "resetpw": {
      const pw = tmpPw(), salt = randHex(16);
      await db.batch([db.prepare(`UPDATE admins SET pass = ?1, salt = ?2, must_pw = 1, totp = NULL WHERE id = ?3`).bind(await pwHash(pw, salt), salt, t.id), db.prepare(`DELETE FROM admin_sess WHERE admin = ?1`).bind(t.id)]);
      await lg("adm_resetpw", `выдан новый временный пароль; Google Authenticator сброшен (был ${t.totp ? "подключён" : "не подключён"}); при входе придумает пароль сам; сессии завершены; роль «${(roles[t.role] || {}).title || t.role}»`); return J2({ ok: 1, msg: `Новый пароль для ${t.login}`, show: pw, login: t.login });
    }
    case "reset2fa":
      await db.batch([db.prepare(`UPDATE admins SET totp = NULL, rcodes = NULL WHERE id = ?1`).bind(t.id), db.prepare(`DELETE FROM admin_sess WHERE admin = ?1`).bind(t.id)]);
      await lg("adm_reset2fa", `Google Authenticator: ${t.totp ? "подключён" : "не подключён"} → сброшен; резервные коды удалены (было ${JSON.parse(t.rcodes || "[]").length}); сессии завершены`); return J2({ ok: 1, msg: "Код сброшен - при входе подключит заново" });
    case "kick": await db.prepare(`DELETE FROM admin_sess WHERE admin = ?1`).bind(t.id).run(); await lg("adm_kick", "все его сессии завершены"); return J2({ ok: 1, msg: "Все сессии завершены" });
    case "disable":
      if (b.v && t.role === "owner" && await owners() < 2) return J2({ err: "Должен остаться хотя бы один владелец" }, 400);
      await db.batch([db.prepare(`UPDATE admins SET disabled = ?1 WHERE id = ?2`).bind(b.v ? 1 : 0, t.id), db.prepare(`DELETE FROM admin_sess WHERE admin = ?1`).bind(t.id)]);
      await lg(b.v ? "adm_off" : "adm_on", `вход: ${t.disabled ? "отключён" : "включён"} → ${b.v ? "отключён" : "включён"}; роль «${(roles[t.role] || {}).title || t.role}»${b.v ? "; сессии завершены" : ""}`); return J2({ ok: 1, msg: b.v ? "Отключён" : "Включён" });
    case "del":
      if (t.role === "owner" && await owners() < 2) return J2({ err: "Должен остаться хотя бы один владелец" }, 400);
      await db.batch([db.prepare(`DELETE FROM admins WHERE id = ?1`).bind(t.id), db.prepare(`DELETE FROM admin_sess WHERE admin = ?1`).bind(t.id)]);
      await lg("adm_del", `роль была «${(roles[t.role] || {}).title || t.role}»; создан ${fmt(t.created)}${t.by ? " (создал " + t.by + ")" : ""}; последний вход ${t.last_login ? fmt(t.last_login) : "не входил"}`); return J2({ ok: 1, msg: "Удалён" });
    case "perm": {
      const r = roles[b.role];
      if (!r || b.role === "owner" || !ADM_PERMS.some(p => p[0] === b.p) || (b.p === "admins" && !isOwner)) return J2({ err: "Нельзя" }, 400);
      const set = new Set(r.perms); b.v ? set.add(b.p) : set.delete(b.p);
      await db.prepare(`UPDATE admin_roles SET perms = ?1 WHERE role = ?2`).bind(JSON.stringify([...set]), b.role).run();
      const nm = x => (ADM_PERMS.find(p => p[0] === x) || [0, x])[1], had = r.perms.has(b.p);
      const who = ((await db.prepare(`SELECT group_concat(login, ', ') l FROM admins WHERE role = ?1`).bind(b.role).first()) || {}).l;
      await alog(db, req, "role_perm", r.title, `«${nm(b.p)}»: ${had ? "☑ было включено" : "☐ было выключено"} → ${b.v ? "☑ включил" : "☐ выключил"}; прав у роли: ${r.perms.size} → ${set.size}; теперь: ${[...set].map(nm).join(" / ") || "нет"}; затронуты админы: ${who || "нет"}`);
      return J2({ ok: 1, msg: "Сохранено" });
    }
    case "roleadd": {
      const title = String(b.title || "").trim().slice(0, 40);
      if (!title) return J2({ err: "Название роли?" }, 400);
      const role = "r" + randHex(4);
      await db.prepare(`INSERT INTO admin_roles (role, title, perms, sys) VALUES (?1, ?2, '["dash"]', 0)`).bind(role, title).run();
      await alog(db, req, "role_add", title, "новая роль, права: Сводка"); return J2({ ok: 1, msg: "Роль добавлена", reload: 1 });
    }
    case "roledel": {
      const r = roles[b.role];
      if (!r || r.sys) return J2({ err: "Эту роль удалить нельзя" }, 400);
      if (await db.prepare(`SELECT 1 FROM admins WHERE role = ?1`).bind(b.role).first()) return J2({ err: "У роли есть админы - сначала смени им роль" }, 400);
      await db.prepare(`DELETE FROM admin_roles WHERE role = ?1`).bind(b.role).run(); await alog(db, req, "role_del", r.title, `права были: ${[...r.perms].map(x => (ADM_PERMS.find(p => p[0] === x) || [0, x])[1]).join(" / ") || "нет"}`); return J2({ ok: 1, msg: "Роль удалена", reload: 1 });
    }
  }
  return J2({ err: "?" }, 400);
}
// ---- свой профиль: пароль, резервные коды, сессии (доступно любому вошедшему)
async function handleMe(req, env) {
  const db = env.DB, me = req.adm, now = Date.now();
  if (req.method === "POST") {
    const b = await readJson(req), J2 = (o, s = 200) => new Response(JSON.stringify(o), { status: s, headers: { "content-type": "application/json" } });
    const a = await db.prepare(`SELECT * FROM admins WHERE id = ?1`).bind(me.id).first();
    if (b.a === "logoutall") { await db.prepare(`DELETE FROM admin_sess WHERE admin = ?1 AND th <> ?2`).bind(me.id, me.th).run(); await alog(db, req, "me_kick", me.login, "вышел на других устройствах"); return J2({ ok: 1, msg: "Остальные сессии завершены" }); }
    if (!(await totpCheck(a.totp, b.code, a.totp_last))) return J2({ err: "Неверный код из приложения" }, 400);
    if (b.a === "pw") {
      if (!safeEq(await pwHash(String(b.old || ""), a.salt), a.pass)) return J2({ err: "Текущий пароль неверный" }, 400);
      if (String(b.pw || "").length < 10) return J2({ err: "Новый пароль - не меньше 10 символов" }, 400);
      const salt = randHex(16);
      await db.batch([db.prepare(`UPDATE admins SET pass = ?1, salt = ?2 WHERE id = ?3`).bind(await pwHash(String(b.pw), salt), salt, me.id), db.prepare(`DELETE FROM admin_sess WHERE admin = ?1 AND th <> ?2`).bind(me.id, me.th)]);
      await alog(db, req, "me_pw", me.login, "сменил пароль (проверены старый пароль и код); остальные сессии завершены"); return J2({ ok: 1, msg: "Пароль изменён" });
    }
    if (b.a === "rcodes") {
      const rc = rcodesNew();
      await db.prepare(`UPDATE admins SET rcodes = ?1 WHERE id = ?2`).bind(JSON.stringify(await Promise.all(rc.map(x => sha256(x)))), me.id).run();
      await alog(db, req, "me_rcodes", me.login, `резервные коды: было ${JSON.parse(a.rcodes || "[]").length} неиспользованных → 8 новых, старые отменены`); return J2({ ok: 1, msg: "Новые коды созданы, старые больше не работают", codes: rc });
    }
    return J2({ err: "?" }, 400);
  }
  const c = await adminCtxLite(req, env);
  const a = await db.prepare(`SELECT * FROM admins WHERE id = ?1`).bind(me.id).first();
  const ss = (await db.prepare(`SELECT * FROM admin_sess WHERE admin = ?1 AND last > ?2 ORDER BY last DESC`).bind(me.id, now - ADM_IDLE).all()).results || [];
  return page("Lockstep - профиль", `<div class="hd"><h1>Профиль</h1><span class="s">${esc(me.login)} · ${esc(me.roleTitle)}</span><div class="r"><a class="btn d" href="/stats/logout">Выйти</a></div></div>
<div class="row3"><div class="p"><h3>Сменить пароль</h3><div class="frm"><input type="password" id="mo" placeholder="Текущий пароль" autocomplete="current-password"><input type="password" id="mn" placeholder="Новый пароль (от 10 символов)" autocomplete="new-password">
<input type="text" id="mc1" inputmode="numeric" maxlength="6" placeholder="Код из приложения"><button class="btn a" onclick="meAct('pw',{old:mo.value,pw:mn.value,code:mc1.value})">Сменить</button></div></div>
<div class="p"><h3>Резервные коды</h3><div class="s" style="margin-bottom:10px">Осталось: ${JSON.parse(a.rcodes || "[]").length} из 8. Новые коды отменяют старые.</div><div class="frm">
<input type="text" id="mc2" inputmode="numeric" maxlength="6" placeholder="Код из приложения"><button class="btn w" onclick="meAct('rcodes',{code:mc2.value})">Создать новые</button><div id="rcout" class="rc"></div></div></div>
<div class="p"><h3>Сессии <span class="s">${ss.length}</span></h3>${ss.map(s => `<div class="ft"><span>${esc(uaShort(s.ua || ""))} · ${esc(s.ip)}${s.th === me.th ? " · это устройство" : ""}</span><b>${ago(s.last, now)}</b></div>`).join("")}
<button class="btn" style="margin-top:10px" onclick="meAct('logoutall',{})">Выйти на других устройствах</button></div></div>`, { ...c.nav, tab: "me" });
}

// ===== общие помощники новой панели =====
const accOnline = (a, now) => a && now - (a.seen || 0) < A_ONLINE_MS;
const RAID_CAP = 45 * 60000;  // рейд без отметки конца (программу закрыли в рейде) считаем не дольше 45 минут
async function loadAcc(db, now) {
  await ensureAcc(db);
  const rows = (await db.prepare(`SELECT a.id, a.num, a.nick, a.created, a.seen, a.game, a.loc, a.raid, a.raid_at, a.device, a.uid, a.ver, a.raids, a.raid_min,
      a.down, a.hp, a.avatar, a.idle,
      (SELECT COUNT(*) FROM acc_friends f WHERE (f.a = a.id OR f.b = a.id) AND f.status = 1) fr,
      (SELECT COUNT(*) FROM acc_raids r WHERE r.acc = a.id AND r.start >= ?1) r7,
      (SELECT group_concat(provider || '|' || ext_id || '|' || COALESCE(name, ''), char(10)) FROM acc_links l WHERE l.acc = a.id) links
      FROM acc a`).bind(now - 7 * DAY).all()).results || [];
  const idx = new Map();
  for (const a of rows) {
    a.lk = (a.links || "").split("\n").filter(Boolean).map(s => { const [p, ext, ...n] = s.split("|"); return { p, ext, name: n.join("|") }; });
    for (const k of [a.device, a.uid]) if (k) { const o = idx.get(k); if (!o || (a.seen || 0) > (o.seen || 0)) idx.set(k, a); }
  }
  return { accs: rows, idx };
}
function accFor(u, idx) {
  let best = null;
  for (const k of [u.uid, ...u.installs.map(r => r.device), ...u.installs.map(r => r.id)]) {
    const a = k && idx.get(k);
    if (a && (!best || (a.seen || 0) > (best.seen || 0))) best = a;
  }
  return best;
}
// последняя версия - золотым, предыдущая - синим, остальные без подсветки
function verRank(users) {
  const vs = [...new Set(users.filter(u => u.active && !u.sandbox && u.version).map(u => u.version))].sort((a, b) => verNum(b) - verNum(a));
  return { L: vs[0] || "", P: vs[1] || "" };
}
const vchip = (v, R) => !v ? "-" : v === R.L ? `<span class="chip vl">${esc(v)}</span>` : v === R.P ? `<span class="chip vp">${esc(v)}</span>` : esc(v);
function ustat(u, a, now) {
  if (u.banFull) return { c: "ban", t: "заблокирован", v: 0 };
  if (accOnline(a, now) && a.game) {
    if (a.loc === 2) return { c: "raid", t: "в рейде", v: 6 };
    if (a.loc === 3) return { c: "raid", t: "на полигоне", v: 5 };
    if (a.loc === 1) return { c: "on", t: "в Сперанце", v: 5 };
    return { c: "on", t: "в игре", v: 5 };
  }
  if (u.online || accOnline(a, now)) return { c: "on", t: "в сети", v: 4 };
  if (u.state === "removed") return { c: "", t: "удалил", v: 1 };
  return { c: "", t: u.tracked ? "не в сети" : "установлена", v: 2 };
}
const schip = s => `<span class="chip ${s.c}">${esc(s.t)}</span>`;
const userTags2 = u => (u.banned && !u.banFull ? ' <span class="chip ban">обратная связь заблокирована</span>' : "") + (u.noNick ? ' <span class="tag nonick">без ника</span>' : "") +
  (u.sandbox ? ' <span class="tag vm" title="Виртуальная машина и нет ника - похоже на проверку антивирусом">антивирус?</span>' : "");
const lnkU = (uid, k, text) => HEX.test(uid || "") ? `<a href="/stats/u?u=${uid}">${text}</a>` : text;
// панель действий над отмеченными
function bulkBar(kind) {
  const b = kind === "bans"
    ? `<button class="btn g" onclick="bulkUnban('all')">Разблокировать</button><button class="btn g" onclick="bulkUnban('fb')">Снять блокировку обратной связи</button>`
    : `<button class="btn a" onclick="bulkBadge()">Значок</button><button class="btn d" onclick="bulkBan(1)">Заблокировать</button><button class="btn d" onclick="bulkBan(0)">Блокировка обратной связи</button>`;
  return `<div class="bulk b0" id="bulk"><b id="bn">Выбрано: 0</b><span class="hint" id="bh">отметь пользователей галочками</span>
<span class="rt">${b}<button class="btn a" onclick="csvOut(this)">⤓ CSV</button></span></div>`;
}
function usersTable(list, ctx, opt = {}) {
  const { k, now, R } = ctx, PII = !ctx.adm || ctx.adm.perms.has("pii"), HW = !ctx.adm || ctx.adm.perms.has("hw");
  const flags = u => [u.state, u.active ? "inst" : "", u.noNick ? "nonick" : "nick", u.sandbox ? "vm" : "real", u.banned ? "ban" : "", u.st.v >= 5 ? "game" : "", u.st.v === 6 ? "raid" : "", u.isOld ? "old" : ""].filter(Boolean).join(" ");
  const rows = list.map(u => {
    const a = u.acc;
    return `<tr class="lnk ${u.active ? "" : "off"}" data-u data-uid="${u.uid}" data-f="${flags(u)}" data-ver="${esc(u.version || "")}" data-cc="${esc(u.country || "")}" data-first="${u.first || 0}" data-last="${u.last || 0}" data-s="${esc(((u.nick || "") + " " + (a ? a.nick + " " + a.lk.map(l => l.name).join(" ") : "") + " " + (u.name || "") + " " + (u.country || "") + " " + (u.version || "") + " " + (HW ? (u.gpu || "") + " " + (u.cpu || "") : "") + " " + (PII ? (u.ip || "") + " " + (u.city || "") + " " + (u.org || "") + " " + u.uid : "")).toLowerCase())}">
<td class="ck"><input type="checkbox" class="uck" value="${u.uid}"></td><td class="nk">${lnkU(u.uid, k, esc(u.nick || (a && a.nick) || "-"))}${userTags2(u)}</td><td data-v="${u.st.v}">${schip(u.st)}</td>
<td data-l="Версия" data-v="${verNum(u.version)}">${vchip(u.version, R)}</td><td data-l="Страна">${esc(u.country || "-")}${PII && u.city && !opt.short ? ' <span class="s">' + esc(u.city) + "</span>" : ""}</td>
<td data-l="Друзья" data-v="${a ? a.fr : -1}">${a ? a.fr : "-"}</td><td data-l="Рейдов 7 дн" data-v="${a ? a.r7 : -1}">${a ? a.r7 : "-"}</td><td data-l="Экран">${HW ? esc(u.res || "-") : "-"}</td>
${opt.short ? "" : `<td data-l="Впервые" data-v="${u.first || 0}">${fmt(u.first)}</td>`}<td data-l="Был" data-v="${u.last || 0}" title="${fmt(u.last)}">${u.st.v >= 4 ? "сейчас" : ago(u.last, now)}</td>
${opt.short ? "" : `<td data-l="Уст./запусков" data-v="${u.starts || 0}">${u.installs.length} / ${u.starts}</td>`}</tr>`;
  }).join("");
  return `<div style="overflow-x:auto"><table class="srt cards hasck"><tr><th class="ck"><input type="checkbox" class="ckall" title="Отметить всех показанных"></th><th>Ник</th><th>Статус</th><th>Версия</th><th>Страна</th><th>Друзья</th><th>Рейдов 7 дн</th><th>Экран</th>
${opt.short ? "" : "<th>Впервые</th>"}<th>Последний раз</th>${opt.short ? "" : '<th title="Установок / запусков">Уст. / зап.</th>'}</tr>
${rows || `<tr><td colspan="11" class="s">пока нет данных</td></tr>`}</table></div>`;
}
async function adminCtxLite(req, env) {
  const db = env.DB, nc = await navCounts(db);
  await alog(db, req, "view", new URL(req.url).pathname, "", 60000);
  return { db, now: Date.now(), k: "", adm: req.adm, nav: { adm: req.adm, unread: nc.n, bans: nc.b } };
}
async function adminCtx(req, env) {
  const url = new URL(req.url), key = "";
  if (!authed(req)) return null;
  const db = env.DB;
  await ensureSchema(db);
  const now = Date.now();
  const { rows, users, bans } = await loadUsers(db, now);
  const adm = req.adm;
  const { accs, idx } = await loadAcc(db, now);
  for (const u of users) { u.acc = accFor(u, idx); u.st = ustat(u, u.acc, now); }
  await alog(db, req, "view", url.pathname, viewDetail(url), 60000);
  const nc = await navCounts(db);
  return { url, key, k: encodeURIComponent(key), db, now, rows, users, bans, accs, idx, R: verRank(users), adm, nav: { adm, unread: nc.n, bans: nc.b } };
}
const svgLines = (days, series, h = 200) => {
  const W = 1000, max = Math.max(1, ...series.flatMap(s => s.d)), n = days.length, px = i => n < 2 ? W / 2 : 30 + (W - 40) * i / (n - 1), py = v => 10 + (h - 34) * (1 - v / max);
  let g = "";
  for (let i = 0; i <= 4; i++) { const y = 10 + (h - 34) * i / 4; g += `<line x1="30" x2="${W}" y1="${y}" y2="${y}" stroke="#1F2530"/><text x="0" y="${y + 4}" fill="#626B7C" font-size="11">${Math.round(max * (1 - i / 4))}</text>`; }
  const step = Math.ceil(n / 10);
  days.forEach((d, i) => { if (i % step === 0 || i === n - 1) g += `<text x="${px(i)}" y="${h - 4}" fill="#626B7C" font-size="11" text-anchor="middle">${d.slice(8)}.${d.slice(5, 7)}</text>`; });
  for (const s of series) {
    const pts = s.d.map((v, i) => `${px(i).toFixed(1)},${py(v).toFixed(1)}`).join(" ");
    if (s.fill) g += `<polygon points="${px(0)},${h - 24} ${pts} ${px(n - 1)},${h - 24}" fill="${s.fill}"/>`;
    g += `<polyline points="${pts}" fill="none" stroke="${s.c}" stroke-width="2.2" stroke-linejoin="round" vector-effect="non-scaling-stroke"><title>${esc(s.n)}</title></polyline>`;
  }
  return `<svg class="lc" viewBox="0 0 ${W} ${h}" preserveAspectRatio="none">${g}</svg><div class="lg">${series.map(s => `<span><i style="background:${s.c}"></i>${esc(s.n)}</span>`).join("")}</div>`;
};
const barList = (rs, opt = {}) => {
  const m = Math.max(1, ...rs.map(r => r.n));
  return rs.length ? rs.slice(0, opt.max || 8).map(r => `<div class="r"><span title="${esc(r.k)}">${opt.lab ? opt.lab(r.k) : esc(r.k)}</span><i class="${opt.cls ? opt.cls(r.k) : ""}" style="width:${(r.n / m) * 100}%"></i><b>${opt.pct ? Math.round(r.n / opt.pct * 100) + "%" : r.n}</b></div>`).join("") : '<div class="s">пока нет данных</div>';
};
const countBy = (list, f) => Object.entries(list.reduce((a, u) => { const v = f(u); if (v != null) a[v] = (a[v] || 0) + 1; return a; }, {})).map(([k, n]) => ({ k, n })).sort((a, b) => b.n - a.n);
const pctOf = (n, t) => t ? Math.round(n / t * 100) + "%" : "-";

async function handleStats(req, env) {
  const c = await adminCtx(req, env);
  if (!c) return new Response("Not found", { status: 404 });
  const { db, now, k, users, rows, R } = c;
  const all = async (sql, ...a) => (await db.prepare(sql).bind(...a).all()).results || [];
  const range = [7, 30, 90].includes(+c.url.searchParams.get("d")) ? +c.url.searchParams.get("d") : 30;
  const real = users.filter(u => !u.sandbox), active = real.filter(u => u.active);
  const online = real.filter(u => u.st.v >= 4), inRaid = real.filter(u => u.st.v === 6);
  const groups = Object.values(inRaid.reduce((m, u) => ((m[u.acc.raid] ||= []).push(u), m), {})).filter(g => g.length > 1);
  const keys = userKeys(rows), uk = id => keys.get(id) || id;
  const vmKeys = new Set(users.filter(u => u.sandbox).map(u => u.uid));
  const from = dayOf(now - (range - 1) * DAY), from2 = dayOf(now - 13 * DAY);
  const dl = await all(`SELECT day, id FROM daily WHERE day >= ?1`, from < from2 ? from : from2);
  const sets = {};
  for (const r of dl) { const x = uk(r.id); if (!vmKeys.has(x)) (sets[r.day] ||= new Set()).add(x); }
  const uniq = (a, b) => { const s = new Set(); for (const [d, set] of Object.entries(sets)) if (d >= a && d <= b) for (const x of set) s.add(x); return s.size; };
  const today = dayOf(now), yest = dayOf(now - DAY);
  const d1 = (sets[today] || new Set()).size, d1y = (sets[yest] || new Set()).size;
  const d7 = uniq(dayOf(now - 6 * DAY), today), d7p = uniq(from2, dayOf(now - 7 * DAY));
  const n7 = real.filter(u => now - u.first < 7 * DAY).length, n7p = real.filter(u => now - u.first >= 7 * DAY && now - u.first < 14 * DAY).length;
  const old = active.filter(u => u.version && u.version !== R.L), older = active.filter(u => u.version && verNum(u.version) < verNum(R.P || R.L));
  const delta = (a, b, unit = "%") => !b ? `<span class="s">нет данных для сравнения</span>` : unit === "%" ? (a >= b ? `<span class="up">▲ ${Math.round((a - b) / b * 100)}%</span>` : `<span class="dn">▼ ${Math.round((b - a) / b * 100)}%</span>`)
    : (a >= b ? `<span class="up">▲ ${a - b} ${unit}</span>` : `<span class="dn">▼ ${b - a} ${unit}</span>`);
  const days = [];
  for (let i = range - 1; i >= 0; i--) days.push(dayOf(now - i * DAY));
  const ev = {};
  for (const r of await all(`SELECT day, n FROM events WHERE day >= ?1 AND ev = 'install'`, from)) ev[r.day] = r.n;
  const rd = {};
  for (const r of await all(`SELECT start FROM acc_raids WHERE start >= ?1`, now - range * DAY)) { const d = dayOf(r.start); rd[d] = (rd[d] || 0) + 1; }
  const chart = svgLines(days, [{ n: "рейды", c: "#FFB020", d: days.map(d => rd[d] || 0) }, { n: "активные", c: "#4DA3FF", fill: "rgba(77,163,255,.10)", d: days.map(d => (sets[d] || new Set()).size) },
    { n: "новые установки", c: "#3DDC84", d: days.map(d => ev[d] || 0) }]);
  const vers = countBy(active, u => u.version || null).sort((a, b) => verNum(b.k) - verNum(a.k));
  const vtop = vers.slice(0, 5), vrest = vers.slice(5).reduce((s, r) => s + r.n, 0);
  if (vrest) vtop.push({ k: "старее", n: vrest });
  const ccs = countBy(active, u => u.country || null), ctop = ccs.slice(0, 5), crest = ccs.slice(5).reduce((s, r) => s + r.n, 0);
  if (crest) ctop.push({ k: "другие", n: crest });
  const a7 = real.filter(u => now - u.last < 7 * DAY), t7 = a7.length;
  const wAcc = a7.filter(u => u.acc), wFr = a7.filter(u => u.acc && u.acc.fr > 0);
  const lkd = p => a7.filter(u => u.acc && u.acc.lk.some(l => l.p === p)).length;
  const r24 = await all(`SELECT acc, raid, start, end FROM acc_raids WHERE start >= ?1`, now - DAY);
  const byRaid = r24.reduce((m, r) => ((m[r.raid] ||= new Set()).add(r.acc), m), {});
  const shared = r24.filter(r => byRaid[r.raid].size > 1).length;
  const durs = r24.map(r => Math.min(r.end || now, r.start + RAID_CAP) - r.start).filter(x => x > 60000);
  const avgD = durs.length ? Math.round(durs.reduce((a, b) => a + b, 0) / durs.length / 60000) : 0;
  const res = countBy(active, u => u.res || null), langs = countBy(active, u => u.lang || "ru");
  const lg = l => pctOf((langs.find(x => x.k === l) || { n: 0 }).n, active.length);
  const recent = real.filter(u => u.active).sort((a, b) => (b.st.v - a.st.v) || (b.last - a.last)).slice(0, 25);
  const fbLast = await all(`SELECT rowid AS rid, * FROM feedback WHERE deleted_at IS NULL ORDER BY ts DESC LIMIT 3`);
  const tile = (href, t, v, s, cls = "") => `<a class="c ${cls}" href="${href}"><div class="t">${t}</div><div class="v">${v}</div><div class="s">${s}</div></a>`;
  const seg = d => `<a class="${d === range ? "on" : ""}" href="/stats?d=${d}">${d} дн</a>`;
  return page("Lockstep - сводка", `<div class="hd"><h1>Сводка</h1><span class="s">обновлено ${fmt(now)}</span>
<div class="r"><a class="btn" href="javascript:location.reload()">⟳ Обновить</a></div></div>
<div class="g">${tile(`/stats/users?f=online`, '<span class="dot on"></span>В сети сейчас', online.length, `в игре: ${real.filter(u => u.st.v >= 5).length}`, "hl")}
${tile(`/stats/raids`, '<span class="dot raid"></span>В рейде сейчас', inRaid.length, groups.length ? `групп с друзьями: ${groups.length}` : "групп с друзьями нет")}
${tile(`/stats/users?per=a1`, "Активны за 24 ч", d1, delta(d1, d1y, "к вчера"))}
${tile(`/stats/users?per=a7`, "Активны за 7 дн", d7, delta(d7, d7p))}
${tile(`/stats/users?per=n7`, "Новые за 7 дн", n7, delta(n7, n7p))}
${tile(`/stats/users?f=old`, "На старых версиях", `<span class="wa">${old.length}</span>`, R.P ? `ниже ${esc(R.P)}: ${older.length}` : "все на последней")}</div>
<div class="row2"><div class="p"><h3>Активность по дням<span class="rt seg">${seg(7)}${seg(30)}${seg(90)}</span></h3>${chart}</div>
<div class="p"><h3>Версии <span class="s">у кого установлена</span></h3>${barList(vtop, { lab: v => v === "старее" ? "старее" : vchip(v, R), cls: v => v === R.L ? "" : v === R.P ? "dim" : v === "старее" ? "bad" : "old", pct: active.length })}
<h3 style="margin-top:16px">Страны</h3>${barList(ctop, { cls: v => v === "другие" ? "dim" : "" })}</div></div>
<div class="row3"><div class="p"><h3>Функции <span class="s">активные за 7 дн: ${t7}</span></h3>
<div class="ft"><span>Есть аккаунт</span><b>${pctOf(wAcc.length, t7)}</b></div><div class="ft"><span>Есть друзья</span><b>${pctOf(wFr.length, t7)}</b></div>
<div class="ft"><span>Привязан Steam</span><b>${pctOf(lkd("steam"), t7)}</b></div><div class="ft"><span>Привязан Discord</span><b>${pctOf(lkd("discord"), t7)}</b></div>
<div class="ft"><span>Играли в рейдах за 7 дн</span><b>${pctOf(a7.filter(u => u.acc && u.acc.r7).length, t7)}</b></div></div>
<div class="p"><h3>Рейды за 24 ч</h3><div class="ft"><span>Рейдов замечено</span><b>${r24.length}</b></div><div class="ft"><span>Вместе с другими пользователями</span><b>${pctOf(shared, r24.length)}</b></div>
<div class="ft"><span>Игроков в рейдах</span><b>${new Set(r24.map(r => r.acc)).size}</b></div><div class="ft"><span>Сейчас в рейде</span><b>${inRaid.length}</b></div>
<div class="ft"><span>Средняя длительность</span><b>${avgD ? avgD + " мин" : "-"}</b></div></div>
<div class="p"><h3>Экраны и язык</h3>${res.slice(0, 3).map(r => `<div class="ft"><span>${esc(r.k)}</span><b>${pctOf(r.n, active.length)}</b></div>`).join("") || '<div class="s">нет данных</div>'}
<div class="ft"><span>Несколько мониторов</span><b>${pctOf(active.filter(u => u.mon > 1).length, active.length)}</b></div>
<div class="ft"><span>Язык EN / DE</span><b>${lg("en")} / ${lg("de")}</b></div></div></div>
<div class="p" style="margin-bottom:12px"><h3>Пользователи <span class="s">сначала в игре и в сети</span><span class="rt"><a class="btn" href="/stats/users">Все пользователи →</a></span></h3>
${bulkBar("users")}${usersTable(recent, c, { short: 1 })}</div>
<div class="p"><h3>Обратная связь <span class="s">новых: ${c.nav.unread}</span><span class="rt"><a class="btn" href="/stats/fb">Открыть все →</a></span></h3>
${fbLast.length ? fbLast.map(f => fbCard(f, k, now)).join("") : '<div class="s">сообщений пока нет</div>'}</div>`, { ...c.nav, tab: "home" });
}

async function handleUsers(req, env) {
  const c = await adminCtx(req, env);
  if (!c) return new Response("Not found", { status: 404 });
  const { users, k, R } = c;
  const n = f => users.filter(f).length;
  const f0 = c.url.searchParams.get("f") || "all", per = c.url.searchParams.get("per") || "";
  for (const u of users) if (u.version && u.version !== R.L && u.active) u.isOld = 1;
  const b = (f, label, cnt) => `<button class="${f === f0 ? "on" : ""}" onclick="uf('${f}',this)">${label}<em>${cnt}</em></button>`;
  const optsOf = (vals, key) => {
    const cnt = {};
    for (const v of vals) if (v) cnt[v] = (cnt[v] || 0) + 1;
    return Object.keys(cnt).sort((a, b) => { const x = key(a), y = key(b); return x < y ? -1 : x > y ? 1 : 0; }).map(v => `<option value="${esc(v)}">${esc(v)} (${cnt[v]})</option>`).join("");
  };
  const ps = (v, t) => `<option value="${v}"${per === v ? " selected" : ""}>${t}</option>`;
  const tbl2 = usersTable(users, c);
  return page("Lockstep - пользователи", `<div class="hd"><h1>Пользователи</h1><span class="s">показано: <span id="ushown">${users.length}</span></span></div>
<div class="tools"><div class="seg" id="ufl">${b("all", "Все", users.length)}${b("online", "В сети", n(u => u.st.v >= 4))}${b("game", "В игре", n(u => u.st.v >= 5))}${b("raid", "В рейде", n(u => u.st.v === 6))}
${b("inst", "Установлена", n(u => u.active))}${b("old", "Старая версия", n(u => u.isOld))}${b("removed", "Удалили", n(u => !u.active))}${b("nonick", "Без ника", n(u => u.noNick))}${b("vm", "Антивирус", n(u => u.sandbox))}${b("ban", "Заблокированы", n(u => u.banned))}</div></div>
<div class="tools"><input class="q" id="uq" placeholder="Поиск: ник, Steam, Discord, город, IP, видеокарта, ID ПК" oninput="filterUsers()">
<select class="q" id="uver" onchange="filterUsers()"><option value="">Все версии</option>${optsOf(users.map(u => u.version || ""), v => -verNum(v))}</select>
<select class="q" id="ucc" onchange="filterUsers()"><option value="">Все страны</option>${optsOf(users.map(u => u.country || ""), x => x)}</select>
<select class="q" id="uper" onchange="filterUsers()">${ps("", "За всё время")}${ps("a1", "Активны за сутки")}${ps("a7", "Активны за 7 дней")}${ps("a30", "Активны за 30 дней")}${ps("n7", "Новые за 7 дней")}${ps("n30", "Новые за 30 дней")}</select></div>
${bulkBar("users")}<div class="p" style="padding:6px 8px">${tbl2}</div>
<script>document.body.dataset.uf=${JSON.stringify(f0)};addEventListener("DOMContentLoaded",()=>filterUsers())</script>`, { ...c.nav, tab: "users" });
}

async function handleUser(req, env) {
  const url = new URL(req.url), key = "", uid = String(url.searchParams.get("u") || ""), frag = url.searchParams.get("frag") === "1";
  if (!authed(req)) return new Response("Not found", { status: 404 });
  if (!HEX.test(uid)) return new Response("Not found", { status: 404 });
  const db = env.DB;
  await ensureSchema(db);
  await ensureAcc(db);
  const now = Date.now();
  const allRows = (await db.prepare(`SELECT * FROM installs ORDER BY first_seen`).all()).results || [];
  const keys = userKeys(allRows);
  const target = keys.get(uid);
  const rows = target ? allRows.filter(r => keys.get(r.id) === target) : [];
  if (!rows.length) return new Response(frag ? '<div class="ld">Пользователь не найден</div>' : "Not found", { status: 404, headers: { "content-type": "text/html; charset=utf-8" } });
  const u = groupUsers(rows, now)[0];
  const bans = (await db.prepare(`SELECT * FROM bans WHERE until IS NULL OR until > ?1 ORDER BY ts DESC`).bind(Date.now()).all()).results || [];
  u.bans = userBan(u, bans);
  u.banned = u.bans.length > 0;
  u.banFull = u.bans.some(b => b.full);
  const live = groupUsers(allRows.filter(r => !r.uninstalled_at), now);
  const R = verRank(live);
  const ids = rows.map(r => r.id), devs = [...new Set(rows.map(r => r.device).filter(Boolean))];
  const ph = (arr, s) => arr.map((_, i) => "?" + (i + s)).join(",") || "NULL";
  const accs = (await db.prepare(`SELECT * FROM acc WHERE device IN (${ph(devs, 1)}) OR uid IN (${ph(ids, devs.length + 1)}) ORDER BY seen DESC`).bind(...devs, ...ids).all()).results || [];
  const a = accs[0] || null;
  u.acc = a;
  u.st = ustat(u, a, now);
  const k = encodeURIComponent(key);
  const PII = can(req, "pii"), HW = can(req, "hw"), BAN = can(req, "ban"), FB = can(req, "fb"), BDG = can(req, "badge");
  const marks = ids.map((_, i) => "?" + (i + 2)).join(",");
  const q = async (sql, ...b) => (await db.prepare(sql).bind(...b).all()).results || [];
  const log = await q(`SELECT * FROM log WHERE uid = ?1 OR install IN (${marks}) ORDER BY ts DESC LIMIT 300`, uid, ...ids);
  const ufb = await q(`SELECT rowid AS rid, * FROM feedback WHERE (uid = ?1 OR install IN (${marks})) AND deleted_at IS NULL ORDER BY ts DESC LIMIT 50`, uid, ...ids);
  const iph = await q(`SELECT * FROM ips WHERE uid = ?1 OR uid IN (${marks}) ORDER BY last DESC LIMIT 10`, uid, ...ids);
  const dact = new Set((await q(`SELECT day FROM daily WHERE id IN (${ph(ids.concat(devs), 1)}) AND day >= ?${ids.length + devs.length + 1}`, ...ids, ...devs, dayOf(now - 29 * DAY))).map(r => r.day));
  // ---- аккаунт: привязки, друзья, рейды, с кем играет
  let links = [], friends = [], mates = [], rday = {}, r7 = 0, r7f = 0, ov7 = 0;
  const userOf = x => x.device || x.uid || "";
  if (a) {
    links = await q(`SELECT provider p, ext_id ext, name FROM acc_links WHERE acc = ?1`, a.id);
    friends = await q(`SELECT a.id, a.nick, a.device, a.uid, a.seen, a.game, a.loc FROM acc_friends f JOIN acc a ON a.id = CASE WHEN f.a = ?1 THEN f.b ELSE f.a END
      WHERE (f.a = ?1 OR f.b = ?1) AND f.status = 1 ORDER BY a.seen DESC`, a.id);
    for (const r of await q(`SELECT start FROM acc_raids WHERE acc = ?1 AND start >= ?2`, a.id, now - 30 * DAY)) { const d = dayOf(r.start); rday[d] = (rday[d] || 0) + 1; }
    const E = "MIN(COALESCE(x.end, x.start + ?3), x.start + ?3, ?2)", E2 = "MIN(COALESCE(y.end, y.start + ?3), y.start + ?3, ?2)";
    const OV = `MIN(${E}, ${E2}) - MAX(x.start, y.start)`;
    mates = await q(`SELECT y.acc id, m.nick, m.device, m.uid, COUNT(*) n, SUM(${OV}) t, MAX(MAX(x.start, y.start)) last
      FROM acc_raids x JOIN acc_raids y ON y.raid = x.raid AND y.acc <> x.acc JOIN acc m ON m.id = y.acc
      WHERE x.acc = ?1 AND ${OV} > 60000 GROUP BY y.acc ORDER BY n DESC, t DESC LIMIT 20`, a.id, now, RAID_CAP);
    if (mates.length) {
      const res = await db.batch(mates.map(m => db.prepare(`SELECT MAX(x.start, y.start) s, ${OV} t FROM acc_raids x JOIN acc_raids y ON y.raid = x.raid AND y.acc = ?4
        WHERE x.acc = ?1 AND ${OV} > 60000 ORDER BY s DESC LIMIT 12`).bind(a.id, now, RAID_CAP, m.id)));
      mates.forEach((m, i) => m.list = res[i].results || []);
    }
    const w = await q(`SELECT x.start, (SELECT COUNT(*) FROM acc_raids y WHERE y.raid = x.raid AND y.acc <> x.acc) o FROM acc_raids x WHERE x.acc = ?1 AND x.start >= ?2`, a.id, now - 7 * DAY);
    r7 = w.length; r7f = w.filter(r => r.o > 0).length;
  }
  const fmtD = ts => new Date(ts).toLocaleDateString("ru-RU", { timeZone: "Asia/Almaty", day: "2-digit", month: "2-digit", year: "numeric" });
  const fmtT = ts => new Date(ts).toLocaleTimeString("ru-RU", { timeZone: "Asia/Almaty", hour: "2-digit", minute: "2-digit" });
  const hm = ms => { const m = Math.round(ms / 60000); return m >= 60 ? Math.floor(m / 60) + " ч " + (m % 60) + " мин" : m + " мин"; };
  const title = u.nick || (a && a.nick) || u.name || "без ника";
  const stLine = u.st.v === 6 && a.raid_at ? `в рейде · ${Math.max(1, Math.round((now - a.raid_at) / 60000))} мин` : u.st.t === "не в сети" && u.stoppedAt ? "не в сети · закрыл программу " + ago(u.stoppedAt, now) : u.st.t === "удалил" ? u.status : u.st.t;
  const avc = u.banFull ? "ban" : u.st.v === 6 ? "raid" : u.st.v >= 4 ? "on" : "";
  const L = p => links.find(l => l.p === p);
  const lnk = l => l ? `<a href="${esc(linkUrl(l.p, l.ext, l.name) || "#")}" target="_blank" rel="noopener">${esc(l.name || l.ext)} ↗</a>` : '<span class="s">не привязан</span>';
  const lang = u.lang === "en" ? "English" : u.lang === "de" ? "Deutsch" : "Русский";
  const head = `<div class="uh"><div class="av ${avc}">${a && a.avatar ? `<img src="${esc(a.avatar)}" alt="">` : esc((title[0] || "?").toUpperCase())}</div>
<div><div class="nm">${esc(title)}${u.name && u.name !== title ? ` <span class="s" style="font-size:13px">${esc(u.name)}</span>` : ""}</div>
<div class="ss">${schip(u.st)}${u.st.t !== stLine ? `<span>${esc(stLine)}</span>` : ""}${userTags2(u)}</div></div></div>`;
  const kv = `<div class="p"><h3>Данные</h3><div class="kv">
<span>Аккаунт</span><span>${a ? `${a.num ? "#" + a.num + " · " : ""}создан ${fmtD(a.created)}${!PII ? "" : ` <span class="s" title="ID аккаунта" style="cursor:pointer" onclick="navigator.clipboard.writeText('${a.id}');toast('ID аккаунта скопирован')">${a.id.slice(0, 4)}…${a.id.slice(-4)} ⧉</span>`}${accs.length > 1 ? ` <span class="s">(аккаунтов на ПК: ${accs.length})</span>` : ""}` : '<span class="s">нет аккаунта</span>'}</span>
${PII ? `<span>ID ПК</span><span class="s" style="cursor:pointer" title="Нажми, чтобы скопировать" onclick="navigator.clipboard.writeText('${u.uid}');toast('ID ПК скопирован')">${u.uid.slice(0, 4)}…${u.uid.slice(-4)} ⧉</span>` : ""}
<span>Версия</span><span>${vchip(u.version, R)}</span>
<span>Страна / язык</span><span>${esc([u.country, PII ? u.city : ""].filter(Boolean).join(", ") || "-")} · ${lang}</span>
${a && PII ? `<span>Steam</span><span>${lnk(L("steam"))}</span><span>Discord</span><span>${lnk(L("discord"))}</span>${links.filter(l => !["steam", "discord"].includes(l.p)).map(l => `<span>${esc(A_NAMES[l.p] || l.p)}</span><span>${lnk(l)}</span>`).join("")}` : ""}
${HW ? `<span>Экран</span><span>${esc(u.res || "-")}${u.hz ? ", " + u.hz + " Гц" : ""}${u.mon > 1 ? ", мониторов: " + u.mon : ""}</span>` : ""}
<span>Первый запуск</span><span>${fmt(u.first)}</span><span>Последний раз</span><span>${u.st.v >= 4 ? "сейчас" : fmt(u.last) + " · " + ago(u.last, now)}</span>
<span>Установок / запусков</span><span>${u.installs.length} / ${u.starts}</span></div></div>`;
  const days = [];
  for (let i = 29; i >= 0; i--) days.push(dayOf(now - i * DAY));
  const mx = Math.max(1, ...days.map(d => rday[d] || 0));
  const actv = `<div class="p"><h3>Активность за 30 дней <span class="s">${a ? "рейдов в день" : "дни, когда запускал"}</span></h3>
<div class="ch" style="height:80px">${days.map(d => { const n = rday[d] || 0, on = dact.has(d); return `<div class="b" title="${d}: ${a ? "рейдов " + n : on ? "запускал" : "не запускал"}"><i style="height:${a ? Math.max(on ? 6 : 0, n / mx * 100) : on ? 100 : 0}%;${!n && on ? "background:#2E3A4E" : ""}"></i></div>`; }).join("")}</div>
${a ? `<div class="kv" style="margin-top:12px"><span>Рейдов за 7 дн</span><span>${r7}${r7 ? ` (с другими игроками ${r7f})` : ""}</span><span>Рейдов всего</span><span>${a.raids || 0}</span>
<span>Время в рейдах</span><span>${hm((a.raid_min || 0) * 60000)}</span><span>В Сперанце</span><span>${hm((a.sper_min || 0) * 60000)}</span>${a.arc_min ? `<span>ARC Raiders в Steam</span><span>${Math.round(a.arc_min / 60)} ч всего, ${Math.round((a.arc_2w || 0) / 60)} ч за 2 недели</span>` : ""}</div>` : ""}</div>`;
  const by = b => [b.device || b.fp_u || b.fp_m || b.fp_v ? "ПК" : "", b.ip ? "IP " + b.ip : ""].filter(Boolean).join(" и ");
  const fpN = [u.fp_u, u.fp_m, u.fp_v].filter(Boolean).length;
  const banHtml = u.banned ? `<div class="p banbox"><h3 style="color:#ff8a8a">⛔ ${u.banFull ? "Заблокирован" : "Заблокирована обратная связь"}</h3>
${u.bans.map(b => `<div style="margin-bottom:8px">Причина: <b>${esc(b.reason || "не указана")}</b> · ${b.until ? "до <b>" + fmt(b.until) + "</b> (осталось " + ago(now - (b.until - now), now).replace(" назад", "") + ")" : "<b>навсегда</b>"}<div class="s">${fmt(b.ts)}${b.by ? " · " + esc(b.by) : ""}${PII ? " · по: " + esc(by(b)) : ""}${b.uid !== u.uid ? " · совпадение с блокировкой " + esc(b.nick || b.uid.slice(0, 8)) : ""}</div></div>`).join("")}
<div class="acts banui"><button class="btn g" onclick="banAct('${u.uid}','unban')">${u.banFull ? "Разблокировать" : "Снять блокировку обратной связи"}</button></div></div>`
    : !BAN ? "" : `<div class="p"><h3>Блокировка</h3><div class="frm">
<label><input type="radio" name="bk" value="1" checked> Заблокировать - программа покажет причину и закроется</label>
<label><input type="radio" name="bk" value="0"> Блокировка обратной связи - программа работает, писать нельзя</label>
${PII ? `<label><input type="checkbox" id="bip"> Также по IP${u.ip ? " (" + esc(u.ip) + ")" : ""}</label>
<div class="warn">IP часто общий у многих (мобильный интернет) и меняется - по IP только если понимаешь риск.</div>` : '<input type="checkbox" id="bip" hidden>'}
<input type="text" id="breason" maxlength="200" placeholder="Причина - её увидит пользователь">
<label style="gap:10px">Срок <select class="q" id="bdays" onchange="document.getElementById('bdate').style.display=this.value==='d'?'':'none'"><option value="1">1 день</option><option value="3">3 дня</option><option value="7">7 дней</option><option value="14">14 дней</option><option value="30">30 дней</option><option value="90">90 дней</option><option value="0" selected>навсегда</option><option value="d">до даты…</option></select>
<input type="datetime-local" id="bdate" class="q" style="display:none"></label>
<div><button class="btn d" onclick="banAct('${u.uid}','ban')">Применить</button></div>
<div class="s">По ПК: номер компьютера и отпечаток (${fpN ? fpN + " из 3" : "нет - версия до 2.4.1"}). Переустановка не снимает.</div></div></div>`;
  const mxN = Math.max(1, ...mates.map(m => m.n));
  const mHtml = `<div class="p"><h3>С кем играет <span class="s">${mates.length}</span><span class="rt s">вместе в рейдах, всё время</span></h3>${mates.length ? mates.map(m => `<div class="mate"><div class="mh" onclick="if(!event.target.closest('a'))this.parentNode.classList.toggle('op')">
<span>${lnkU(userOf(m), k, esc(m.nick || "?"))}<div class="mbar"><i style="width:${Math.round(m.n / mxN * 100)}%"></i></div></span><span>${m.n}<span class="s">рейдов</span></span><span>${hm(m.t)}<span class="s">вместе</span></span><i>›</i></div>
<div class="rl">${m.list.map(r => `<div class="rr"><span>${fmtD(r.s)}</span><span>${fmtT(r.s)}</span><b>${hm(r.t)}</b></div>`).join("")}${m.n > m.list.length ? `<div class="rr"><span class="s" style="grid-column:1/4">показаны последние ${m.list.length} из ${m.n}</span></div>` : ""}</div></div>`).join("")
    : `<div class="s">${a ? "пока ни одного общего рейда с другими пользователями Lockstep" : "нет аккаунта - рейды не записываются"}</div>`}</div>`;
  const fHtml = a ? `<div class="p"><h3>Друзья <span class="s">${friends.length}</span></h3>${friends.length ? `<div style="display:flex;flex-wrap:wrap;gap:6px">${friends.map(f => `<span class="chip ${accOnline(f, now) ? "on" : ""}">${lnkU(userOf(f), k, esc(f.nick))}</span>`).join("")}</div>` : '<div class="s">друзей нет</div>'}</div>` : "";
  const fbHtml = `<div class="p"><h3>Обратная связь <span class="s">${ufb.length}</span></h3>${ufb.length ? ufb.slice(0, 10).map(f => `<div class="ft"><a href="/stats/fb?v=${f.status === 3 ? "done" : "inbox"}#fb${f.rid}" title="${esc(f.body || "")}">${esc(f.subject || "(без темы)")}</a><span class="pill s${f.status || 0}">${FB_ST[f.status || 0]}</span></div>`).join("") : '<div class="s">не писал</div>'}</div>`;
  const pc = `<div class="p"><h3>Компьютер и настройки</h3><div class="kv">
<span>Процессор</span><span>${esc(u.cpu || "-")}</span><span>Видеокарта</span><span>${esc(u.gpu || "-")}</span><span>ОЗУ</span><span>${u.ram ? u.ram + " ГБ" : "-"}</span><span>Windows</span><span>${esc(u.os || "-")}</span>
<span>Язык Windows</span><span>${esc(u.sl || "-")}</span><span>Часовой пояс</span><span>${esc(u.tz || "-")}</span><span>Синхронизация</span><span>${u.ntp == null ? "-" : u.ntp < 0 ? "нет NTP" : "±" + u.ntp + " мс"}</span>
${u.cfg ? `<span>Звук</span><span>${u.cfg.snd ? esc(SOUNDS[u.cfg.sty] || "вкл") : "выключен"}</span><span>Секунда старта</span><span>:${String(u.cfg.tgt).padStart(2, "0")}</span><span>Тема</span><span>${u.cfg.thm ? "светлая" : "тёмная"}</span><span>Размер оверлея</span><span>${u.cfg.scl}%</span><span>Только поверх игры</span><span>${u.cfg.game ? "да" : "нет"}</span>` : ""}</div></div>`;
  const net = `<div class="p"><h3>Сеть</h3><div class="kv"><span>IP</span><span>${esc(u.ip || "-")}</span><span>Город</span><span>${esc([u.city, u.region].filter(Boolean).join(", ") || "-")}</span><span>Провайдер</span><span>${esc(u.org || "-")}</span></div>
${iph.length > 1 ? `<div class="lbl">История IP</div><div style="overflow-x:auto"><table><tr><th>IP</th><th>Город</th><th>Последний раз</th><th>Раз</th></tr>${iph.map(r => `<tr><td>${esc(r.ip)}</td><td>${esc(r.city || "-")}</td><td>${fmt(r.last)}</td><td>${r.n}</td></tr>`).join("")}</table></div>` : ""}</div>`;
  const inst = rows.map((r, i) => `<tr class="${r.uninstalled_at ? "off" : ""}"><td>${i + 1}</td><td>${fmt(r.first_seen)}</td><td>${r.uninstalled_at ? fmt(r.uninstalled_at) : "-"}</td><td>${esc(r.version || "")}</td><td>${r.starts || 0}</td></tr>`).join("");
  const lg = log.map(e => `<tr><td>${fmt(e.ts)}</td><td><span class="tag ${e.ev}">${EV_RU[e.ev] || e.ev}</span></td><td>${esc(e.version || "")}</td><td>${esc(e.country || "")}</td></tr>`).join("");
  const hist = `<div class="p"><details><summary style="cursor:pointer;font-weight:600">Установки и журнал событий <span class="s">${rows.length} уст., ${log.length} событий</span></summary>
<div style="overflow-x:auto;margin-top:10px"><table><tr><th>#</th><th>Установил</th><th>Удалил</th><th>Версия</th><th>Запусков</th></tr>${inst}</table></div>
<div style="overflow-x:auto;margin-top:12px"><table><tr><th>Время</th><th>Событие</th><th>Версия</th><th>Страна</th></tr>${lg || '<tr><td colspan="4" class="s">нет событий</td></tr>'}</table></div></details></div>`;
  const vm = u.sandbox ? '<div class="p" style="border-color:#6b5520">Похоже на автоматическую проверку антивирусом: виртуальная видеокарта/процессор и нет ника. В цифрах сводки не учитывается.</div>' : "";
  let bdHtml = "";
  if (a) {
    const have = new Map(((await db.prepare(`SELECT badge, at, by FROM acc_badges WHERE acc = ?1`).bind(a.id).all()).results || []).map(x => [x.badge, x]));
    bdHtml = `<div class="p"><h3>Значки <span class="s">${have.size}</span></h3>${Object.entries(BADGES).map(([bk, x]) => { const h = have.get(bk);
      return `<div class="ft"><span><b>${esc(x.t)}</b> <span class="s">${h ? "выдан " + fmtD(h.at) + (h.by ? " · " + esc(h.by) : "") : "нет"}</span></span>${BDG ? `<button class="btn ${h ? "g" : "a"}" onclick="bdSet('${a.id}','${bk}',${h ? 0 : 1},'${u.uid}')">${h ? "Забрать" : "Выдать"}</button>` : ""}</div>`; }).join("")}</div>`;
  }
  const html = `${head}${vm}<div class="dcols"><div>${kv}${bdHtml}${actv}${banHtml}${HW ? pc : ""}${PII ? net : ""}</div><div>${mHtml}${fHtml}${FB ? fbHtml : ""}${hist}</div></div>`;
  await alog(db, req, "card", u.uid, title + (PII ? " · с личными данными" : "") , 60000);
  if (frag) return new Response(html, { headers: { "content-type": "text/html; charset=utf-8", "cache-control": "no-store" } });
  const nc = await navCounts(db);
  return page(`Lockstep - ${title}`, `<div class="sub"><a href="/stats/users">← все пользователи</a></div>${html}`, { adm: req.adm, unread: nc.n, bans: nc.b, tab: "users" });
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
<div class="meta"><span>От: <b><a href="/stats/u?u=${esc(f.uid)}">${esc(f.nick)}</a></b>${f.name ? " (" + esc(f.name) + ")" : ""}</span>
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
  const url = new URL(req.url), key = "";
  if (!authed(req)) return new Response("Not found", { status: 404 });
  const db = env.DB;
  await ensureSchema(db);
  await alog(db, req, "view", "/stats/fb", viewDetail(url), 60000);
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
    const p = new URLSearchParams({ v: view });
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
${view === "trash" && counts.trash ? `<button class="btn danger" onclick="uiConfirm('Все сообщения из корзины удалятся без возможности восстановить.',{title:'Очистить корзину?',ok:'Очистить',danger:1}).then(x=>x&&fa(0,'emptytrash'))">Очистить корзину</button>` : ""}</div>
<div class="seg" style="margin-bottom:10px">${views}</div>
<div class="tools"><div class="seg">${cats}</div></div>
<form class="tools" method="get" action="/stats/fb"><input type="hidden" name="key" value="${esc(key)}"><input type="hidden" name="v" value="${view}">
${cat !== null ? `<input type="hidden" name="c" value="${esc(cat)}">` : ""}<input class="q" name="q" value="${esc(q)}" placeholder="Поиск по теме, тексту, нику, заметке...">
<button class="btn">Найти</button>${q ? `<a href="${link({ q: null })}">сбросить</a>` : ""}<span style="flex:1"></span>
<div class="seg"><a class="${sort === "DESC" ? "on" : ""}" href="${link({ s: null })}">Сначала новые</a><a class="${sort === "ASC" ? "on" : ""}" href="${link({ s: "old" })}">Сначала старые</a></div></form>
${rows.length ? rows.map(f => fbCard(f, k, now)).join("") : `<div class="p empty">${emptyText}${q || cat !== null ? " (с учетом фильтра)" : ""}</div>`}`,
    { adm: req.adm, tab: "fb", unread: counts.new, bans: (await navCounts(db)).b, view });
}

// POST /stats/fb/act?key=...  {rid, a, view, note}
async function handleFbAct(req, env) {
  const url = new URL(req.url);
  if (!authed(req)) return new Response("Not found", { status: 404 });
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
  if (a === "readall" || a === "emptytrash") {
    const n0 = ((await db.prepare(a === "readall" ? `SELECT COUNT(*) n FROM feedback WHERE status = 0 AND deleted_at IS NULL` : `SELECT COUNT(*) n FROM feedback WHERE deleted_at IS NOT NULL`).first()) || {}).n || 0;
    await alog(db, req, "fb:" + a, "", a === "readall" ? `статус: Новое → Прочитано у ${n0} сообщений` : `удалено навсегда из корзины: ${n0} сообщений`);
  }
  else if (Number.isInteger(rid)) {
    const f0 = await db.prepare(`SELECT nick, subject, status, fav, note, deleted_at FROM feedback WHERE rowid = ?1`).bind(rid).first();
    if (f0) {
      const ST = x => FB_ST[x || 0] || "?", nn = String(b.note || "").trim();
      const ch = { read: `статус: ${ST(f0.status)} → ${ST(1)}`, unread: `статус: ${ST(f0.status)} → ${ST(0)}`, progress: `статус: ${ST(f0.status)} → ${ST(2)}`, done: `статус: ${ST(f0.status)} → ${ST(3)}`,
        fav: `избранное: ${f0.fav ? "да" : "нет"} → да`, unfav: `избранное: ${f0.fav ? "да" : "нет"} → нет`, delete: `корзина: ${f0.deleted_at ? "да" : "нет"} → да`, restore: `корзина: ${f0.deleted_at ? "да" : "нет"} → нет`,
        note: `заметка: «${f0.note || "пусто"}» → «${nn || "пусто"}»`, purge: "удалено навсегда вместе с вложениями" }[a] || a;
      await alog(db, req, "fb:" + a, "#" + rid, `«${f0.subject || "(без темы)"}» от ${f0.nick || "?"} · ${ch}`);
    }
  }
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
      html = fbCard(f, "", now);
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
  if (!authed(req) || !env.FILES) return new Response("Not found", { status: 404 });
  const fid = String(url.searchParams.get("f") || "");
  if (!/^[0-9a-f]{32}$/.test(fid)) return new Response("Not found", { status: 404 });
  const db = env.DB;
  await ensureSchema(db);
  await alog(db, req, "file", fid, "", 60000);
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
    const u = `/stats/file?f=${x.fid}`;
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
  if (ban && !appeal) return new Response(JSON.stringify(banJson(ban)), { status: 403, headers: { "content-type": "application/json; charset=utf-8" } });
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
async function handleBansPage(req, env) {
  const c = await adminCtx(req, env);
  if (!c) return new Response("Not found", { status: 404 });
  const { users, k, now, R, db } = c;
  const list = users.filter(u => u.banned).sort((a, b) => (b.bans[0].ts || 0) - (a.bans[0].ts || 0));
  const aps = (await db.prepare(`SELECT uid, install, status FROM feedback WHERE subject LIKE '[Обжалование блокировки]%' AND deleted_at IS NULL`).all()).results || [];
  for (const u of list) {
    const ids = new Set([u.uid, ...u.installs.map(r => r.id)]);
    const mine = aps.filter(f => ids.has(f.uid) || ids.has(f.install));
    u.ap = mine.length; u.apNew = mine.filter(f => (f.status || 0) === 0).length;
  }
  const nf = list.filter(u => u.banFull).length, nb = list.length - nf, waiting = list.reduce((s, u) => s + u.apNew, 0);
  const tr = list.map(u => {
    const b = u.bans.find(x => x.full) || u.bans[0];
    return `<tr class="lnk" data-u data-uid="${u.uid}" data-f="${u.banFull ? "full" : "fb"}" data-s="${esc(((u.nick || "") + " " + (b.reason || "") + " " + u.uid).toLowerCase())}">
<td class="ck"><input type="checkbox" class="uck" value="${u.uid}"></td><td class="nk">${lnkU(u.uid, k, esc(u.nick || (u.acc && u.acc.nick) || "-"))}</td>
<td data-v="${u.banFull ? 1 : 0}"><span class="chip ban">${u.banFull ? "заблокирован" : "обратная связь заблокирована"}</span></td>
<td data-l="Причина" style="white-space:normal;min-width:160px">${esc(b.reason || "не указана")}</td><td data-l="С" data-v="${b.ts || 0}">${fmt(b.ts)}${b.by ? ` <span class="s">${esc(b.by)}</span>` : ""}</td><td data-l="До" data-v="${b.until || 9e15}">${b.until ? fmt(b.until) : "навсегда"}</td>
<td data-l="Обжалования" data-v="${u.ap}">${u.ap ? u.ap + (u.apNew ? ` · <span class="wa">ждёт ответа</span>` : "") : "-"}</td><td data-l="Страна">${esc(u.country || "-")}</td><td data-l="Версия" data-v="${verNum(u.version)}">${vchip(u.version, R)}</td></tr>`;
  }).join("");
  const b = (f, l, n, on) => `<button class="${on ? "on" : ""}" onclick="bf('${f}',this)">${l}<em>${n}</em></button>`;
  return page("Lockstep - блокировки", `<div class="hd"><h1>Блокировки</h1><span class="s">активных: ${list.length}${waiting ? ` · обжалований ждут ответа: <span class="wa">${waiting}</span> · <a href="/stats/fb?q=${encodeURIComponent("[Обжалование")}">открыть</a>` : ""}</span></div>
<div class="p"><h3>Список<span class="rt seg" id="bfl">${b("all", "все", list.length, 1)}${b("full", "заблокированы", nf)}${b("fb", "заблокирована обратная связь", nb)}</span></h3>
<div class="tools"><input class="q" id="bq" placeholder="Ник, причина, ID ПК" oninput="bfApply()"></div>
${bulkBar("bans")}<div style="overflow-x:auto"><table class="srt cards hasck"><tr><th class="ck"><input type="checkbox" class="ckall"></th><th>Ник</th><th>Что заблокировано</th><th>Причина</th><th>С</th><th>До</th><th>Обжалования</th><th>Страна</th><th>Версия</th></tr>
${tr || '<tr><td colspan="9" class="empty">заблокированных нет</td></tr>'}</table></div></div>`, { ...c.nav, tab: "bans" });
}

async function handleRaids(req, env) {
  const c = await adminCtx(req, env);
  if (!c) return new Response("Not found", { status: 404 });
  const { users, accs, now, k, db } = c;
  const real = users.filter(u => !u.sandbox), active = real.filter(u => u.active);
  const on = accs.filter(a => accOnline(a, now)), game = on.filter(a => a.game);
  const raid = game.filter(a => a.loc === 2), sper = game.filter(a => a.loc === 1), poly = game.filter(a => a.loc === 3);
  const grp = Object.values(raid.reduce((m, a) => ((m[a.raid || a.id] ||= []).push(a), m), {})).sort((a, b) => b.length - a.length);
  const uOf = a => a.device || a.uid || "";
  const nm = a => lnkU(uOf(a), k, esc(a.nick));
  const r24 = (await db.prepare(`SELECT acc, raid, start, end FROM acc_raids WHERE start >= ?1`).bind(now - DAY).all()).results || [];
  const byRaid = r24.reduce((m, r) => ((m[r.raid] ||= new Set()).add(r.acc), m), {});
  const durs = r24.map(r => Math.min(r.end || now, r.start + RAID_CAP) - r.start).filter(x => x > 60000);
  const avg = durs.length ? Math.round(durs.reduce((a, b) => a + b, 0) / durs.length / 60000) : 0;
  const top7 = [...accs].filter(a => a.r7).sort((a, b) => b.r7 - a.r7).slice(0, 10);
  const prov = p => accs.filter(a => a.lk.some(l => l.p === p)).length;
  const withFr = accs.filter(a => a.fr > 0).length, frAvg = withFr ? (accs.reduce((s, a) => s + a.fr, 0) / withFr).toFixed(1) : "-";
  const a7 = accs.filter(a => now - (a.seen || 0) < 7 * DAY).length;
  const cnt = f => countBy(active, f);
  const P = (t, inner, s = "") => `<div class="p"><h3>${t}${s ? ` <span class="s">${s}</span>` : ""}</h3>${inner}</div>`;
  const ft = (l, v) => `<div class="ft"><span>${l}</span><b>${v}</b></div>`;
  return page("Lockstep - рейды и функции", `<div class="hd"><h1>Рейды и функции</h1><span class="s">аккаунтов: ${accs.length}, активны за 7 дн: ${a7}</span></div>
<div class="g"><div class="c hl"><div class="t"><span class="dot on"></span>В сети с аккаунтом</div><div class="v">${on.length}</div><div class="s">в игре: ${game.length}</div></div>
<div class="c"><div class="t"><span class="dot raid"></span>В рейде</div><div class="v">${raid.length}</div><div class="s">групп: ${grp.filter(g => g.length > 1).length}</div></div>
<div class="c"><div class="t">В Сперанце</div><div class="v">${sper.length}</div><div class="s">на полигоне: ${poly.length}</div></div>
<div class="c"><div class="t">Нокнуты сейчас</div><div class="v">${raid.filter(a => a.down).length}</div><div class="s">ХП видно у ${raid.filter(a => a.hp != null).length} из ${raid.length}</div></div>
<div class="c"><div class="t">Рейдов за 24 ч</div><div class="v">${r24.length}</div><div class="s">средний ${avg ? avg + " мин" : "-"}</div></div></div>
<div class="row2"><div class="p"><h3>Сейчас в рейде</h3>${grp.length ? grp.map(g => `<div class="ft"><span>${g.map(nm).join(", ")}</span><b>${g.length > 1 ? "вместе · " : ""}${Math.max(1, Math.round((now - Math.min(...g.map(a => a.raid_at || now))) / 60000))} мин</b></div>`).join("") : '<div class="s">сейчас никого в рейде</div>'}
${sper.length ? `<div class="lbl">В Сперанце</div><div style="display:flex;flex-wrap:wrap;gap:6px">${sper.map(a => `<span class="chip on">${nm(a)}</span>`).join("")}</div>` : ""}</div>
${P("Больше всех рейдов за 7 дн", top7.length ? top7.map(a => ft(nm(a), a.r7)).join("") : '<div class="s">пока нет</div>')}</div>
<div class="row3">${P("Аккаунты", ft("Steam", pctOf(prov("steam"), accs.length)) + ft("Discord", pctOf(prov("discord"), accs.length)) + ft("Telegram", pctOf(prov("telegram"), accs.length)) + ft("Twitch / YouTube", prov("twitch") + " / " + prov("youtube")) + ft("Есть друзья", pctOf(withFr, accs.length)) + ft("Друзей в среднем", frAvg))}
${P("Рейды за 24 ч", ft("Всего", r24.length) + ft("Вместе с другими", pctOf(r24.filter(r => byRaid[r.raid].size > 1).length, r24.length)) + ft("Игроков", new Set(r24.map(r => r.acc)).size) + ft("Средняя длительность", avg ? avg + " мин" : "-"))}
${P("Настройки программы", barList(cnt(u => !u.cfg ? null : u.cfg.snd ? "звук включен" : "звук выключен")) + barList(cnt(u => !u.cfg ? null : u.cfg.game ? "только поверх игры" : "всегда поверх")) + barList(cnt(u => !u.cfg ? null : u.cfg.thm ? "светлая тема" : "тёмная тема")), "у кого установлена")}</div>
<h2>Железо и система <span class="s">у кого установлена</span></h2>
<div class="two">${P("Видеокарты", barList(cnt(u => u.gpu || null), { max: 10 }))}${P("Процессоры", barList(cnt(u => u.cpu || null), { max: 10 }))}
${P("Разрешение экрана", barList(cnt(u => u.res || null)))}${P("Частота экрана", barList(cnt(u => u.hz ? u.hz + " Гц" : null)))}
${P("Оперативная память", barList(cnt(u => u.ram ? u.ram + " ГБ" : null)))}${P("Windows", barList(cnt(u => u.os || null)))}
${P("Язык программы", barList(cnt(u => u.lang === "en" ? "English" : u.lang === "de" ? "Deutsch" : "Русский")))}${P("Звук отсчёта", barList(cnt(u => !u.cfg ? null : SOUNDS[u.cfg.sty] || "?")))}
${P("Секунда старта", barList(cnt(u => !u.cfg ? null : ":" + String(u.cfg.tgt).padStart(2, "0"))))}${P("Точность синхронизации", barList(cnt(u => u.ntp == null ? null : u.ntp < 0 ? "нет NTP" : u.ntp <= 20 ? "до 20 мс" : u.ntp <= 50 ? "20-50 мс" : "больше 50 мс")))}</div>`, { ...c.nav, tab: "raids" });
}

async function handleAccAdmin(req, env, url) {
  const c = await adminCtx(req, env);
  if (!c) return new Response("Not found", { status: 404 });
  const { accs, users, now, k, R } = c;
  const uByKey = new Map();
  for (const u of users) for (const x of [u.uid, ...u.installs.map(r => r.id), ...u.installs.map(r => r.device)]) if (x) uByKey.set(x, u);
  const list = [...accs].sort((a, b) => (b.seen || 0) - (a.seen || 0));
  const tr = list.map(a => {
    const u = uByKey.get(a.device) || uByKey.get(a.uid);
    const st = u ? u.st : accOnline(a, now) ? { c: "on", t: "в сети", v: 4 } : { c: "", t: "не в сети", v: 2 };
    return `<tr class="lnk" data-u ${u ? `data-uid="${u.uid}"` : ""} data-f="" data-s="${esc((a.nick + " " + a.lk.map(l => l.name).join(" ") + " " + (a.num || "")).toLowerCase())}">
<td class="nk">${a.num ? `<span class="s">#${a.num}</span> ` : ""}${u ? lnkU(u.uid, k, esc(a.nick)) : esc(a.nick)}</td><td data-v="${st.v}">${schip(st)}</td>
<td data-l="Привязки" style="white-space:normal">${a.lk.map(l => `<span class="tag">${esc(A_NAMES[l.p] || l.p)}</span>`).join(" ") || "-"}</td><td data-l="Друзей" data-v="${a.fr}">${a.fr}</td>
<td data-l="Рейдов 7 дн" data-v="${a.r7}">${a.r7}</td><td data-l="Версия" data-v="${verNum(a.ver)}">${vchip(a.ver, R)}</td><td data-l="Создан" data-v="${a.created || 0}">${fmt(a.created)}</td><td data-l="Был" data-v="${a.seen || 0}">${st.v >= 4 ? "сейчас" : ago(a.seen, now)}</td></tr>`;
  }).join("");
  return page("Lockstep - аккаунты", `<div class="hd"><h1>Аккаунты</h1><span class="s">всего: ${accs.length} · показано: <span id="ushown">${accs.length}</span></span></div>
<div class="tools"><input class="q" id="uq" placeholder="Ник, номер, Steam, Discord" oninput="filterUsers()"></div>
<div class="p" style="padding:6px 8px;overflow-x:auto"><table class="srt cards"><tr><th>Ник</th><th>Статус</th><th>Привязки</th><th>Друзей</th><th>Рейдов 7 дн</th><th>Версия</th><th>Создан</th><th>Последний раз</th></tr>
${tr || '<tr><td colspan="8" class="empty">аккаунтов нет</td></tr>'}</table></div>`, { ...c.nav, tab: "acc" });
}

async function handleBan(req, env) {
  const url = new URL(req.url);
  if (!authed(req)) return new Response("Not found", { status: 404 });
  let b;
  try { b = await req.json(); } catch { return new Response("bad json", { status: 400 }); }
  const uids = (Array.isArray(b.us) ? b.us : [b.u]).map(String).filter(x => HEX.test(x)).slice(0, 500);
  if (!uids.length) return new Response("bad data", { status: 400 });
  const db = env.DB;
  await ensureSchema(db);
  const now = Date.now();
  const { users } = await loadUsers(db, now);
  const st = [], logs = [];
  let done = 0;
  if (b.a === "unban") {
    // kind: "fb" - снять только блокировку обратной связи; иначе - все блокировки пользователя.
    // Свои блокировки удаляются; чужая, совпавшая только по общему IP, - с нее снимается IP (сама остается)
    for (const uid of uids) {
      const u = users.find(x => x.uid === uid);
      if (!u) continue;
      const ids = new Set(u.installs.map(r => r.id).concat([uid]));
      const devs = new Set(u.installs.map(r => r.device).filter(Boolean));
      const fps = new Set(u.installs.flatMap(r => [r.fp_u, r.fp_m, r.fp_v]).filter(Boolean));
      const mine = u.bans.filter(x => b.kind !== "fb" || !x.full);
      if (mine.length) { done++; logs.push([b.kind === "fb" ? "unbanfb" : "unban", uid, (u.nick || "?") + " · снято: " + mine.map(x => `${x.full ? "полная блокировка" : "блокировка обратной связи"} от ${fmt(x.ts)}${x.until ? ", срок до " + fmt(x.until) : ", навсегда"} (причина: ${x.reason || "не указана"}${x.ip ? ", была и по IP" : ""})`).join("; ") + `; было: ${u.banFull ? "заблокирован" : "заблокирована обратная связь"} → стало: ${u.bans.length === mine.length ? "без блокировок" : "осталась блокировка обратной связи"}${uids.length > 1 ? `; массово, всего выбрано ${uids.length}` : ""}`]); }
      for (const x of mine) {
        const own = ids.has(x.uid) || (x.device && devs.has(x.device)) || [x.fp_u, x.fp_m, x.fp_v].some(f => f && fps.has(f));
        st.push(own ? db.prepare(`DELETE FROM bans WHERE rid = ?1`).bind(x.rid) : db.prepare(`UPDATE bans SET ip = NULL WHERE rid = ?1`).bind(x.rid));
      }
    }
  } else if (b.a === "ban") {
    const reason = String(b.reason || "").replace(/[\u0000-\u001f\u007f]/g, " ").trim().slice(0, 200);
    // срок: days (0 - навсегда) или until (мс); не больше 10 лет
    const until = +b.until > now ? Math.min(+b.until, now + 3650 * DAY) : +b.days > 0 ? now + Math.min(+b.days, 3650) * DAY : null;
    const untilTxt = until ? "до " + fmt(until) : "навсегда";
    for (const uid of uids) {
      const u = users.find(x => x.uid === uid);
      if (!u || (u.banFull && b.full) || (u.banned && !b.full)) continue;  // уже заблокирован так же или строже
      const latest = [...u.installs].sort((x, y) => (y.last_seen || 0) - (x.last_seen || 0));
      const pick = f => (latest.find(r => r[f]) || {})[f] || null;
      // одна строка на каждую установку без номера компьютера (старые версии) + основная строка с ПК и отпечатком
      st.push(db.prepare(`INSERT INTO bans (uid, nick, device, fp_u, fp_m, fp_v, ip, full, reason, ts, until, by) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12)`)
        .bind(uid, u.nick || null, pick("device"), pick("fp_u"), pick("fp_m"), pick("fp_v"), b.ip ? u.ip || null : null, b.full ? 1 : 0, reason, now, until, req.adm ? req.adm.login : null));
      for (const r of u.installs) if (!r.device && r.id !== uid)
        st.push(db.prepare(`INSERT INTO bans (uid, nick, full, reason, ts, until, by) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7)`).bind(r.id, u.nick || null, b.full ? 1 : 0, reason, now, until, req.adm ? req.adm.login : null));
      done++;
      logs.push([b.full ? "ban" : "fbban", uid, `${u.nick || "?"} · было: ${u.banned ? "заблокирована обратная связь" : "без блокировок"} → стало: ${b.full ? "заблокирован полностью" : "заблокирована обратная связь"} · срок: ${untilTxt} · причина: ${reason || "не указана"} · по: ПК${b.ip && u.ip ? " и IP " + u.ip : ""}${uids.length > 1 ? ` · массово, всего выбрано ${uids.length}` : ""}`]);
    }
  } else return new Response("bad data", { status: 400 });
  if (st.length) await db.batch(st);
  for (const [a, t, d] of logs.slice(0, 100)) await alog(db, req, a, t, d);
  return new Response(JSON.stringify({ ok: true, n: done }), { headers: { "content-type": "application/json" } });
}

// ===== журнал панели: кто и что делал в админке =====
const ALOG_DAYS = 180;
const ALOG_PAGES = { "/stats": "Сводка", "/stats/users": "Пользователи", "/stats/raids": "Рейды и функции", "/stats/fb": "Обратная связь", "/stats/acc": "Аккаунты",
  "/stats/bans": "Блокировки", "/stats/log": "Журнал", "/stats/u": "Карточка пользователя", "/stats/file": "Вложение", "/stats/me": "Профиль", "/stats/admins": "Админы и роли" };
const ALOG_QS = { "f=online": "в сети", "f=old": "старые версии", "v=done": "Решено", "v=new": "Новые", "v=fav": "Избранное", "v=progress": "В работе", "v=trash": "Корзина", "v=inbox": "Входящие" };
const ALOG_RU = { view: "открыл страницу", card: "открыл карточку", ban: "заблокировал", fbban: "заблокировал обратную связь", unban: "разблокировал",
  unbanfb: "снял блокировку обратной связи", badge: "выдал значок", unbadge: "забрал значок", csv: "выгрузил CSV", file: "открыл вложение", badkey: "неверный ключ",
  "fb:read": "ОС: прочитано", "fb:unread": "ОС: новое", "fb:progress": "ОС: в работу", "fb:done": "ОС: решено", "fb:fav": "ОС: в избранное", "fb:unfav": "ОС: из избранного",
  "fb:delete": "ОС: в корзину", "fb:restore": "ОС: восстановлено", "fb:note": "ОС: заметка", "fb:purge": "ОС: удалено навсегда", "fb:readall": "ОС: всё прочитано", "fb:emptytrash": "ОС: корзина очищена" };
Object.assign(ALOG_RU, { login: "вошёл", logout: "вышел", loginfail: "неудачный вход", login2fa: "подключил код", denied: "нет доступа",
  adm_add: "добавил админа", adm_role: "сменил роль админу", adm_resetpw: "сбросил пароль админу", adm_reset2fa: "сбросил код админу", adm_kick: "завершил сессии админа",
  adm_off: "отключил админа", adm_on: "включил админа", adm_del: "удалил админа", role_perm: "изменил права роли", role_add: "добавил роль", role_del: "удалил роль",
  me_pw: "сменил свой пароль", me_rcodes: "новые резервные коды", me_kick: "вышел на других устройствах" });
const ALOG_KIND = a => a === "view" || a === "card" || a === "file" ? "view" : a === "badkey" || a === "loginfail" || a === "denied" ? "bad" : ["login", "logout", "login2fa", "me_kick"].includes(a) ? "auth" : "act";
// параметры адреса страницы - по-русски, для журнала
function viewDetail(url) {
  const P = url.searchParams, o = [];
  const F = { online: "в сети", game: "в игре", raid: "в рейде", inst: "установлена", old: "старая версия", removed: "удалили", nonick: "без ника", vm: "антивирус", ban: "заблокированы" };
  const PER = { a1: "активны за сутки", a7: "активны за 7 дней", a30: "активны за 30 дней", n7: "новые за 7 дней", n30: "новые за 30 дней" };
  const V = { inbox: "Входящие", new: "Новые", fav: "Избранное", progress: "В работе", done: "Решено", trash: "Корзина" };
  if (P.get("f")) o.push("фильтр: " + (F[P.get("f")] || P.get("f")));
  if (P.get("per")) o.push("период: " + (PER[P.get("per")] || P.get("per")));
  if (P.get("d")) o.push("график: " + P.get("d") + " дней");
  if (P.get("v")) o.push("вкладка: " + (V[P.get("v")] || P.get("v")));
  if (P.get("c")) o.push("категория: " + P.get("c"));
  if (P.get("q")) o.push("поиск: «" + P.get("q").slice(0, 80) + "»");
  if (P.get("s") === "old") o.push("сначала старые");
  return o.join("; ");
}
// POST /stats/badge {k, v: 1|0, acc} или {k, v, us: [uid...]} - выдать / забрать значок
async function handleBadge(req, env) {
  const db = env.DB, b = await readJson(req), now = Date.now();
  const J2 = (o, s = 200) => new Response(JSON.stringify(o), { status: s, headers: { "content-type": "application/json" } });
  await ensureSchema(db); await ensureAcc(db);
  const k = String(b.k || "");
  if (!BADGES[k]) return J2({ err: "Нет такого значка" }, 400);
  let accs = [];
  if (HEX.test(String(b.acc || ""))) accs = [await db.prepare(`SELECT id, nick FROM acc WHERE id = ?1`).bind(b.acc).first()].filter(Boolean);
  else if (Array.isArray(b.us)) {
    const allRows = (await db.prepare(`SELECT id, device, nick FROM installs`).all()).results || [];
    const keys = userKeys(allRows), want = new Set(b.us.map(String).slice(0, 500));
    const rows = allRows.filter(r => want.has(keys.get(r.id)) || want.has(r.id));
    const ids = rows.map(r => r.id), devs = [...new Set(rows.map(r => r.device).filter(Boolean))];
    const seen = new Set();
    for (let i = 0; i < Math.max(ids.length, devs.length); i += 40) {
      const a = ids.slice(i, i + 40), d = devs.slice(i, i + 40);
      if (!a.length && !d.length) continue;
      const ph = (n, o) => Array.from({ length: n }, (_, j) => "?" + (j + o)).join(",") || "NULL";
      const r = (await db.prepare(`SELECT id, nick FROM acc WHERE uid IN (${ph(a.length, 1)}) OR device IN (${ph(d.length, a.length + 1)})`).bind(...a, ...d).all()).results || [];
      for (const x of r) if (!seen.has(x.id)) { seen.add(x.id); accs.push(x); }
    }
  }
  if (!accs.length) return J2({ err: "У выбранных нет аккаунта" }, 400);
  const v = b.v ? 1 : 0, by = req.adm ? req.adm.login : null;
  await db.batch(accs.map(a => v ? db.prepare(`INSERT OR IGNORE INTO acc_badges (acc, badge, at, by) VALUES (?1, ?2, ?3, ?4)`).bind(a.id, k, now, by)
                                 : db.prepare(`DELETE FROM acc_badges WHERE acc = ?1 AND badge = ?2`).bind(a.id, k)));
  for (const a of accs) await alog(db, req, v ? "badge" : "unbadge", a.id, `${a.nick || "?"} · «${BADGES[k].t}»`);
  return J2({ ok: 1, n: accs.length });
}

async function alog(db, req, act, target = "", detail = "", throttleMs = 0) {
  try {
    const ip = req.headers.get("cf-connecting-ip") || "", cf = req.cf || {};
    if (throttleMs) {
      const r = await db.prepare(`SELECT 1 FROM admin_log WHERE ip = ?1 AND act = ?2 AND target = ?3 AND detail = ?5 AND ts > ?4 LIMIT 1`).bind(ip, act, target, Date.now() - throttleMs, String(detail).slice(0, 3000)).first();
      if (r) return;
    }
    await db.prepare(`INSERT INTO admin_log (ts, who, ip, cc, city, ua, act, target, detail) VALUES (?1, ?9, ?2, ?3, ?4, ?5, ?6, ?7, ?8)`)
      .bind(Date.now(), ip, cf.country || "", cf.city || "", String(req.headers.get("user-agent") || "").slice(0, 300), act, String(target).slice(0, 200), String(detail).slice(0, 3000), req.adm && act !== "loginfail" && act !== "badkey" ? req.adm.login || "" : "").run();
  } catch (e) { /* журнал не должен ломать панель */ }
}
function uaShort(ua) {
  const os = /iPhone|iPad/.test(ua) ? "iPhone/iPad" : /Android/.test(ua) ? "Android" : /Windows/.test(ua) ? "Windows" : /Mac OS/.test(ua) ? "Mac" : /Linux/.test(ua) ? "Linux" : "?";
  const br = /Edg\//.test(ua) ? "Edge" : /OPR\/|Opera/.test(ua) ? "Opera" : /YaBrowser/.test(ua) ? "Яндекс" : /Firefox\//.test(ua) ? "Firefox" : /Chrome\//.test(ua) ? "Chrome" : /Safari\//.test(ua) ? "Safari" : "";
  return os + (br ? " · " + br : "");
}
async function handleLogPage(req, env) {
  const c = await adminCtx(req, env);
  if (!c) return new Response("Not found", { status: 404 });
  const { db, k, now } = c;
  if (Math.random() < 0.05) await db.prepare(`DELETE FROM admin_log WHERE ts < ?1`).bind(now - ALOG_DAYS * DAY).run();
  const rows = (await db.prepare(`SELECT * FROM admin_log ORDER BY ts DESC LIMIT 1000`).all()).results || [];
  const n = f => rows.filter(r => ALOG_KIND(r.act) === f).length;
  const ips = [...new Set(rows.filter(r => ALOG_KIND(r.act) !== "bad").map(r => r.ip))];
  const tr = rows.map(r => {
    const kd = ALOG_KIND(r.act);
    if (r.act === "view" || r.act === "badkey") { const [pa, qs] = String(r.target || "").split("?"); r.target = (ALOG_PAGES[pa] || pa) + (qs ? " · " + (ALOG_QS[qs] || qs) : ""); }
    const tgt = HEX.test(r.target || "") ? lnkU(r.target, k, esc(r.detail.split(" · ")[0] || r.target.slice(0, 8))) : esc(r.target || "");
    const det = HEX.test(r.target || "") ? r.detail.split(" · ").slice(1).join(" · ") : r.detail;
    return `<tr data-u data-f="${kd}" data-ver="${esc(r.who || "")}" data-s="${esc((r.act + " " + (ALOG_RU[r.act] || "") + " " + (r.who || "") + " " + r.target + " " + r.detail + " " + r.ip + " " + r.city).toLowerCase())}">
<td data-v="${r.ts}">${fmt(r.ts)}</td><td class="nk"><span class="chip ${kd === "bad" ? "ban" : kd === "act" ? "vl" : kd === "auth" ? "vp" : ""}">${esc(ALOG_RU[r.act] || r.act)}</span></td>
<td data-l="Кто">${esc(r.who || "-")}</td><td data-l="Что" style="white-space:normal;min-width:260px;max-width:560px">${tgt}${det ? `<div class="s" style="font-size:12px;color:#aab3c2;margin-top:2px;line-height:1.5">${esc(det).replace(/; /g, ";<br>")}</div>` : ""}</td>
<td data-l="Откуда" title="${esc(r.ua)}">${esc(r.ip)} <span class="s">${esc([r.city, r.cc].filter(Boolean).join(", "))}</span></td><td data-l="Устройство">${esc(uaShort(r.ua || ""))}</td></tr>`;
  }).join("");
  const b = (f, l, cnt, on) => `<button class="${on ? "on" : ""}" onclick="uf('${f}',this)">${l}<em>${cnt}</em></button>`;
  return page("Lockstep - журнал", `<div class="hd"><h1>Журнал панели</h1><span class="s">последние ${rows.length} записей, хранятся ${ALOG_DAYS} дней · входили с ${ips.length} IP</span></div>
<div class="tools"><div class="seg" id="ufl">${b("all", "Всё", rows.length, 1)}${b("act", "Действия", n("act"))}${b("auth", "Входы", n("auth"))}${b("view", "Просмотры", n("view"))}${b("bad", "Отказы и ошибки входа", n("bad"))}</div>
<select class="q" id="uver" onchange="filterUsers()"><option value="">Все админы</option>${[...new Set(rows.map(r => r.who).filter(Boolean))].map(w => `<option value="${esc(w)}">${esc(w)} (${rows.filter(r => r.who === w).length})</option>`).join("")}</select>
<input class="q" id="uq" placeholder="Поиск: действие, ник, IP, город, текст изменения" oninput="filterUsers()"><span class="s">показано: <span id="ushown">${rows.length}</span></span></div>
<div class="p" style="padding:6px 8px;overflow-x:auto"><table class="srt cards"><tr><th>Время</th><th>Действие</th><th>Кто</th><th>Что</th><th>Откуда</th><th>Устройство</th></tr>
${tr || '<tr><td colspan="5" class="empty">записей пока нет</td></tr>'}</table></div>`, { ...c.nav, tab: "log" });
}
async function handleLogPost(req, env) {
  const url = new URL(req.url);
  if (!authed(req)) return new Response("Not found", { status: 404 });
  const b = await readJson(req);
  if (b.act === "csv") await alog(env.DB, req, "csv", String(b.what || "").slice(0, 40), `${b.n | 0} строк${b.sel ? " (только отмеченные)" : " (все показанные)"}${b.f ? "; фильтр: " + String(b.f).slice(0, 200) : ""}${b.names ? "; кто: " + String(b.names).slice(0, 1500) : ""}`);
  return new Response("{}", { headers: { "content-type": "application/json" } });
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
    // значки: выдает и забирает только админ
    db.prepare(`CREATE TABLE IF NOT EXISTS acc_badges (acc TEXT, badge TEXT, at INTEGER, by TEXT, PRIMARY KEY (acc, badge))`),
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
      "hp INTEGER", "ar INTEGER DEFAULT 0", "an INTEGER DEFAULT 0", "num INTEGER"]) {
    try { await db.prepare(`ALTER TABLE acc ADD COLUMN ${col}`).run(); } catch {}
  }
  // порядковый номер аккаунта (#1, #2, ...): выдается один раз и не меняется; номер удаленного аккаунта больше не выдается.
  // Аккаунтам без номера (созданным до появления номеров) - по дате создания, после самого большого номера
  const noNum = (await db.prepare(`SELECT id FROM acc WHERE num IS NULL ORDER BY created, id`).all()).results || [];
  if (noNum.length) {
    const mx = ((await db.prepare(`SELECT MAX(num) m FROM acc`).first()) || {}).m || 0;
    for (let i = 0; i < noNum.length; i += 50)
      await db.batch(noNum.slice(i, i + 50).map((r, j) => db.prepare(`UPDATE acc SET num = ?1 WHERE id = ?2 AND num IS NULL`).bind(mx + i + j + 1, r.id)));
  }
  try { await db.prepare(`CREATE UNIQUE INDEX IF NOT EXISTS acc_num ON acc (num)`).run(); } catch {}
  // счетчик номеров: только растет, поэтому номер удаленного аккаунта не достанется новому
  await db.prepare(`CREATE TABLE IF NOT EXISTS meta (k TEXT PRIMARY KEY, v INTEGER)`).run();
  await db.prepare(`INSERT OR IGNORE INTO meta (k, v) VALUES ('accnum', (SELECT COALESCE(MAX(num), 0) FROM acc))`).run();
  accReady = true;
}

// последняя версия программы - из latest.json на GitHub (API без кэша CDN, с ETag; раз в минуту на экземпляр воркера).
// Отдается в сигнале тем, у кого версия старее: программа сразу показывает уведомление об обновлении
const UPD_SRC = "https://api.github.com/repos/horr1zzon/lockstep_prod_releases/contents/latest.json";
const UPD_RAW = "https://raw.githubusercontent.com/horr1zzon/lockstep_prod_releases/main/latest.json";
const updCache = { at: 0, v: null, etag: "", apiOff: 0 };
const hbBdCache = new Map();
const verN = s => String(s || "").replace(/^v/i, "").split(".").reduce((a, x, i) => a + (parseInt(x) || 0) * [1e6, 1e3, 1][i], 0);
async function latestVer() {
  const now = Date.now();
  if (now - updCache.at < 60000) return updCache.v;
  updCache.at = now;
  const take = j => { if (j && j.version && /^https:\/\/(raw\.githubusercontent\.com|github\.com)\/horr1zzon\//.test(String(j.url || ""))) updCache.v = { v: String(j.version).replace(/^v/i, ""), url: String(j.url) }; };
  try {
    const r = now < updCache.apiOff ? null : await fetch(UPD_SRC, { headers: { "user-agent": "lockstep-worker", accept: "application/vnd.github.raw+json", ...(updCache.etag ? { "if-none-match": updCache.etag } : {}) } });
    if (r && r.status === 304) return updCache.v;
    if (r && r.ok) { updCache.etag = r.headers.get("etag") || ""; take(await r.json()); return updCache.v; }
    if (r && (r.status === 403 || r.status === 429)) updCache.apiOff = now + 15 * 60000;  // лимит GitHub без ключа - 60 в час
    const r2 = await fetch(UPD_RAW + "?t=" + now, { cf: { cacheTtl: 0 } });
    if (r2.ok) take(await r2.json());
  } catch {}
  return updCache.v;
}

// значки: код -> название и описание (картинка - в программе, по коду)
const BADGES = { beta: { t: "Бета-тестер", d: "Участник тестирования Lockstep" } };
async function badgesOf(db, id) {
  const r = ((await db.prepare(`SELECT badge, at FROM acc_badges WHERE acc = ?1 ORDER BY at`).bind(id).all()).results) || [];
  return r.filter(x => BADGES[x.badge]).map(x => ({ k: x.badge, t: BADGES[x.badge].t, d: BADGES[x.badge].d, at: x.at || 0 }));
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
    st.push(db.prepare(`UPDATE meta SET v = MAX(v, (SELECT COALESCE(MAX(num), 0) FROM acc)) + 1 WHERE k = 'accnum'`));
    st.push(db.prepare(`INSERT INTO acc (id, nick, nick_lc, created, seen, device, uid, avatar, av_at, num) VALUES (?1, ?2, ?3, ?4, ?4, ?5, ?6, ?7, ?8, (SELECT v FROM meta WHERE k = 'accnum'))`)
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
    raids: u.raids || 0, raidMin: Math.round(u.raid_min || 0), sperMin: Math.round(u.sper_min || 0), week: w.m.map(Math.round), badges: await badgesOf(db, id) };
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
const hbBanAt = new Map();  // аккаунт -> когда последний раз проверяли блокировку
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
      a.steam_st, a.steam_at, (SELECT GROUP_CONCAT(badge) FROM acc_badges g WHERE g.acc = a.id) bd,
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
  // строка человека для списка (друзья и участники группы - одинаково)
  const rowOf = r => {
    const online = now - (r.seen || 0) < A_ONLINE_MS;
    const st = online ? (r.game ? 2 : 1) : 0;
    const same = online && raid && r.game && (r.loc === 2 || r.loc === 3) && r.raid === raid && now - (r.raid_at || 0) < A_RAID_TTL && now - myRaidAt < A_RAID_TTL ? 1 : 0;
    return { id: r.id, nick: r.nick, av: r.avatar || "", sid: r.sid || "", bd: r.bd || "", st, loc: st === 2 ? (r.loc || 0) : 0,
      rt: st === 2 && r.loc === 2 && r.raid && r.raid_at ? Math.max(0, Math.floor((now - r.raid_at) / 60000)) : -1,  // минут в рейде
      ss: online ? ssOf(r.id, r.steam_st) : 0, same, down: online && r.game && r.down ? 1 : 0, idle: online && r.idle ? 1 : 0, seen: online ? 0 : Math.round((now - (r.seen || 0)) / 60000),
      // здоровье и броня - только тем, кто с другом в одном рейде
      ...(same && r.hp !== null && r.hp !== undefined ? { hp: r.hp, ar: r.ar || 0, an: r.an || 0 } : {}) };
  };
  for (const r of rows) {
    if (r.status === 0) { (r.a === acc.id ? out : inc).push({ id: r.id, nick: r.nick, av: r.avatar || "", bd: r.bd || "" }); continue; }
    friends.push(rowOf(r));
  }
  friends.sort((x, y) => y.same - x.same || y.st - x.st || x.nick.localeCompare(y.nick));
  // блокировка ПК: проверяем не чаще раза в 15 с на аккаунт - программа покажет окно сразу, а не через 5 минут
  let ban = null;
  const bk = hbBanAt.get(acc.id) || 0;
  if (now - bk > 30000 && (acc.device || acc.uid)) {
    hbBanAt.set(acc.id, now);
    if (hbBanAt.size > 5000) hbBanAt.clear();
    const bn = await findBan(db, acc.uid || "", acc.device || "", { u: null, m: null, v: null }, netOf(req).ip);
    if (bn) ban = banJson(bn).ban;
  }
  let myBd = hbBdCache.get(acc.id);  // свои значки меняются редко - раз в минуту
  if (!myBd || now - myBd.at > 60000) {
    myBd = { at: now, v: ((await db.prepare(`SELECT GROUP_CONCAT(badge) b FROM acc_badges WHERE acc = ?1`).bind(acc.id).first()) || {}).b || "" };
    hbBdCache.set(acc.id, myBd);
    if (hbBdCache.size > 5000) hbBdCache.clear();
  }
  myBd = myBd.v;
  // новая версия: только тем, у кого старее (сравнение по номеру)
  let upd = null;
  if (b.v) { const lv = await latestVer(); if (lv && verN(lv.v) > verN(b.v)) upd = lv; }
  const lite = b.gf === undefined ? null : { gf: b.gf | 0, ig: b.ig | 0, gv: b.gv | 0 };
  const gp = await gHbPart(db, acc, now, b.gm, rowOf, b.gr, lite);
  return J({ nick: acc.nick, av: myAv, ss: ssOf(acc.id, acc.steam_st), bd: myBd, friends, inc, out, ...gp, ...(upd ? { upd } : {}), ...(ban ? { ban } : {}) });
}

// ================= Группы (docs/GROUPS.md) =================
// Пока доставка через сигнал /a/hb (раз в секунду при видимом оверлее) и POST /a/grp; логика не зависит от транспорта -
// позже можно отдать то же состояние через WebSocket (Durable Objects).
// Один человек - одна группа (grp_mem.acc - PRIMARY KEY). Группа живет, пока в ней >= 2 человек.
// Вылет/сон/обрыв - не выход: из группы убирают только "Покинуть", исключение лидером и расформирование.
const G_INV_WAIT = 180000;  // приглашение ждет доставки до 3 мин (программа спрашивает сервер не каждую секунду); 1 минута на ответ - с момента доставки
const G_INV_TTL = 60000, G_INV_GAP = 5000, G_MSG_MAX = 300, G_MSG_KEEP = 200, G_HIST = 20, G_ANIM_MS = 3400;
let grpReady = false;
async function ensureGrp(db) {
  if (grpReady) return;
  await db.batch([
    db.prepare(`CREATE TABLE IF NOT EXISTS grp (id TEXT PRIMARY KEY, name TEXT, leader TEXT, inv INTEGER DEFAULT 0, chat INTEGER DEFAULT 1,
      ready INTEGER DEFAULT 0, max INTEGER DEFAULT 0, code TEXT UNIQUE, created INTEGER, ver INTEGER DEFAULT 0,
      cd INTEGER DEFAULT 10, cd_at INTEGER DEFAULT 0, view INTEGER DEFAULT 0, view_at INTEGER DEFAULT 0, rc_until INTEGER DEFAULT 0)`),
    db.prepare(`CREATE TABLE IF NOT EXISTS grp_mem (acc TEXT PRIMARY KEY, gid TEXT, joined INTEGER, ready INTEGER DEFAULT 0)`),
    db.prepare(`CREATE INDEX IF NOT EXISTS grp_mem_g ON grp_mem (gid)`),
    db.prepare(`CREATE TABLE IF NOT EXISTS grp_inv (gid TEXT, to_acc TEXT, from_acc TEXT, at INTEGER, exp INTEGER, PRIMARY KEY (gid, to_acc))`),
    db.prepare(`CREATE TABLE IF NOT EXISTS grp_note (acc TEXT, at INTEGER, txt TEXT)`),
    db.prepare(`CREATE TABLE IF NOT EXISTS grp_msg (id INTEGER PRIMARY KEY AUTOINCREMENT, gid TEXT, at INTEGER, acc TEXT, nick TEXT, txt TEXT, sys INTEGER DEFAULT 0, reply INTEGER, react TEXT)`),
    db.prepare(`CREATE INDEX IF NOT EXISTS grp_msg_g ON grp_msg (gid, id)`),
    db.prepare(`CREATE TABLE IF NOT EXISTS acc_noinv (acc TEXT, who TEXT, PRIMARY KEY (acc, who))`),  // acc запретил приглашать себя человеку who
  ]);
  for (const col of ["noinv INTEGER DEFAULT 0", "noinv_allow TEXT"]) { try { await db.prepare(`ALTER TABLE acc ADD COLUMN ${col}`).run(); } catch {} }
  try { await db.prepare(`ALTER TABLE grp_inv ADD COLUMN seen INTEGER`).run(); } catch {}
  try { await db.prepare(`ALTER TABLE grp_msg ADD COLUMN rt INTEGER DEFAULT 0`).run(); } catch {}  // когда менялись реакции
  grpReady = true;
}
const gName = s => String(s || "").replace(/[\u0000-\u001f\u007f<>]/g, "").replace(/\s+/g, " ").trim();
const gNameOk = s => s.length >= 1 && [...s].length <= 16 && /^[\p{L}\p{N} _\-.!?#()\[\]+&'*:~|@$%^=]+$/u.test(s);
const gCode = () => Array.from(crypto.getRandomValues(new Uint8Array(6)), b => "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"[b % 32]).join("");
async function gOf(db, accId) {
  const m = await db.prepare(`SELECT g.*, m.ready my_ready FROM grp_mem m JOIN grp g ON g.id = m.gid WHERE m.acc = ?1`).bind(accId).first();
  return m || null;
}
const gCount = async (db, gid) => ((await db.prepare(`SELECT COUNT(*) n FROM grp_mem WHERE gid = ?1`).bind(gid).first()) || {}).n || 0;
const gSys = (db, gid, txt) => db.prepare(`INSERT INTO grp_msg (gid, at, acc, nick, txt, sys) VALUES (?1, ?2, '', '', ?3, 1)`).bind(gid, Date.now(), txt);
const gNote = (db, acc, txt) => db.prepare(`INSERT INTO grp_note (acc, at, txt) VALUES (?1, ?2, ?3)`).bind(acc, Date.now(), txt);
const gBump = (db, gid) => db.prepare(`UPDATE grp SET ver = ver + 1 WHERE id = ?1`).bind(gid);
// расформировать: всем участникам - уведомление, всё удалить
async function gDisband(db, g, why) {
  const mem = (await db.prepare(`SELECT acc FROM grp_mem WHERE gid = ?1`).bind(g.id).all()).results || [];
  await db.batch([...mem.map(m => gNote(db, m.acc, why)),
    db.prepare(`DELETE FROM grp_mem WHERE gid = ?1`).bind(g.id), db.prepare(`DELETE FROM grp_inv WHERE gid = ?1`).bind(g.id),
    db.prepare(`DELETE FROM grp_msg WHERE gid = ?1`).bind(g.id), db.prepare(`DELETE FROM grp WHERE id = ?1`).bind(g.id)]);
}
// убрать человека из группы (выход/исключение); лидер ушел или остался 1 - расформировать
async function gRemove(db, g, acc, sysTxt, noteTxt) {
  if (g.leader === acc.id) return gDisband(db, g, `Группа «${g.name}» расформирована: лидер покинул группу`);
  await db.batch([db.prepare(`DELETE FROM grp_mem WHERE acc = ?1`).bind(acc.id), gSys(db, g.id, sysTxt), gBump(db, g.id), ...(noteTxt ? [gNote(db, acc.id, noteTxt)] : [])]);
  if (await gCount(db, g.id) < 2) await gDisband(db, g, `Группа «${g.name}» расформирована: в ней остался один человек`);
}
// можно ли пригласить: возвращает текст причины или ""
async function gInviteBlock(db, g, from, to, now) {
  if (!to) return "Пользователь не найден";
  if (now - (to.seen || 0) >= A_ONLINE_MS) return "Не в сети";
  if (await db.prepare(`SELECT 1 FROM grp_mem WHERE acc = ?1 AND gid = ?2`).bind(to.id, g.id).first()) return "Уже в этой группе";
  if (to.banned) return "Заблокирован";
  if (to.device || to.uid) { const bn = await findBan(db, to.uid || "", to.device || "", { u: null, m: null, v: null }, ""); if (bn && bn.full) return "Заблокирован"; }
  if (await db.prepare(`SELECT 1 FROM acc_noinv WHERE acc = ?1 AND who = ?2`).bind(to.id, from.id).first()) return "Запретил приглашать себя";
  if (to.noinv) { let allow = []; try { allow = JSON.parse(to.noinv_allow || "[]"); } catch {} if (!allow.includes(from.id)) return "Запретил приглашать себя в группы"; }
  if (g.max > 0 && await gCount(db, g.id) >= g.max) return "Группа заполнена";
  return "";
}
async function gJoin(db, g, acc, now) {
  if (g.max > 0 && await gCount(db, g.id) >= g.max) return "Группа заполнена";
  await db.batch([db.prepare(`INSERT INTO grp_mem (acc, gid, joined, ready) VALUES (?1, ?2, ?3, 0)`).bind(acc.id, g.id, now),
    db.prepare(`DELETE FROM grp_inv WHERE to_acc = ?1`).bind(acc.id), gSys(db, g.id, `${acc.nick} присоединился(-ась) к группе`), gBump(db, g.id)]);
  return "";
}
const G_SET_RU = { inv: ["Приглашают", ["только лидер", "все участники"]], chat: ["Чат", ["пишет только лидер", "пишут все"]], ready: ["Готовность", ["свободная", "по таймеру"]] };
async function aGroup(req, acc, db) {
  await ensureGrp(db);
  const b = await readJson(req), a = String(b.a || ""), now = Date.now();
  const g = await gOf(db, acc.id), isLead = g && g.leader === acc.id;
  const need = (c, e, s = 400) => c ? null : J({ err: e }, s);
  const friendOk = async id => !!(await db.prepare(`SELECT 1 FROM acc_friends WHERE status = 1 AND ((a = ?1 AND b = ?2) OR (a = ?2 AND b = ?1))`).bind(acc.id, id).first());
  switch (a) {
    case "create": {
      if (g) return J({ err: "Вы уже в группе «" + g.name + "»" }, 409);
      const name = gName(b.name);
      if (!gNameOk(name)) return J({ err: "Название: 1–16 символов, буквы, цифры и обычные знаки" }, 400);
      let code = gCode();
      for (let i = 0; i < 5 && await db.prepare(`SELECT 1 FROM grp WHERE code = ?1`).bind(code).first(); i++) code = gCode();
      const id = randHex(12), max = Math.max(0, b.max | 0);
      await db.batch([db.prepare(`INSERT INTO grp (id, name, leader, inv, chat, ready, max, code, created, cd) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, 10)`)
        .bind(id, name, acc.id, b.inv ? 1 : 0, b.chat === 0 ? 0 : 1, b.ready ? 1 : 0, max === 1 ? 2 : max, code, now),
        db.prepare(`INSERT INTO grp_mem (acc, gid, joined) VALUES (?1, ?2, ?3)`).bind(acc.id, id, now), gSys(db, id, `${acc.nick} создал(а) группу «${name}»`)]);
      return J({ ok: 1, id });
    }
    case "set": {
      const e = need(isLead, "Менять настройки может только лидер", 403); if (e) return e;
      const ch = [], st = [];
      const name = b.name !== undefined ? gName(b.name) : g.name;
      if (!gNameOk(name)) return J({ err: "Название: 1–16 символов, буквы, цифры и обычные знаки" }, 400);
      if (name !== g.name) ch.push(`название «${name}»`);
      const nv = { inv: b.inv === undefined ? g.inv : b.inv ? 1 : 0, chat: b.chat === undefined ? g.chat : b.chat ? 1 : 0, ready: b.ready === undefined ? g.ready : b.ready ? 1 : 0 };
      for (const k of ["inv", "chat", "ready"]) if (nv[k] !== g[k]) ch.push(`${G_SET_RU[k][0].toLowerCase()}: ${G_SET_RU[k][1][nv[k]]}`);
      let max = b.max === undefined ? g.max : Math.max(0, b.max | 0); if (max === 1) max = 2;
      if (max !== g.max) ch.push(max ? `лимит: ${max}` : "лимит: без ограничений");
      if (!ch.length) return J({ ok: 1 });
      st.push(db.prepare(`UPDATE grp SET name = ?1, inv = ?2, chat = ?3, ready = ?4, max = ?5, ver = ver + 1 WHERE id = ?6`).bind(name, nv.inv, nv.chat, nv.ready, max, g.id), gSys(db, g.id, "Настройки изменены: " + ch.join(", ")));
      if (nv.ready !== g.ready) st.push(db.prepare(`UPDATE grp_mem SET ready = 0 WHERE gid = ?1`).bind(g.id), db.prepare(`UPDATE grp SET rc_until = 0 WHERE id = ?1`).bind(g.id));
      await db.batch(st);
      return J({ ok: 1 });
    }
    case "invite": {
      if (!g) return J({ err: "Сначала создайте группу" }, 409);
      if (!isLead && !g.inv) return J({ err: "Приглашать может только лидер" }, 403);
      const to = await db.prepare(`SELECT * FROM acc WHERE id = ?1`).bind(String(b.to || "")).first();
      if (!to || !(await friendOk(to.id))) return J({ err: "Можно пригласить только друга" }, 403);
      const why = await gInviteBlock(db, g, acc, to, now);
      if (why) return J({ err: why }, 409);
      const prev = await db.prepare(`SELECT at FROM grp_inv WHERE gid = ?1 AND to_acc = ?2`).bind(g.id, to.id).first();
      if (prev && now - prev.at < G_INV_GAP) return J({ err: "Не чаще раза в 5 секунд" }, 429);
      await db.prepare(`INSERT OR REPLACE INTO grp_inv (gid, to_acc, from_acc, at, exp, seen) VALUES (?1, ?2, ?3, ?4, ?5, NULL)`).bind(g.id, to.id, acc.id, now, now + G_INV_WAIT).run();
      return J({ ok: 1 });
    }
    case "answer": {
      const inv = await db.prepare(`SELECT i.*, g.name, g.max, g.leader, g.id gid2 FROM grp_inv i JOIN grp g ON g.id = i.gid WHERE i.gid = ?1 AND i.to_acc = ?2`).bind(String(b.gid || ""), acc.id).first();
      if (!inv || inv.exp < now) return J({ err: "Приглашение истекло" }, 410);
      const from = await db.prepare(`SELECT nick FROM acc WHERE id = ?1`).bind(inv.from_acc).first();
      if (!b.ok) {
        await db.batch([db.prepare(`DELETE FROM grp_inv WHERE gid = ?1 AND to_acc = ?2`).bind(inv.gid, acc.id), gNote(db, inv.from_acc, `${acc.nick} отклонил(а) приглашение в группу «${inv.name}»`),
          gSys(db, inv.gid, `${acc.nick} отклонил(а) приглашение`)]);
        return J({ ok: 1 });
      }
      if (g && g.id !== inv.gid && !b.leave) return J({ need: "leave", cur: g.name, to: inv.name });
      if (g && g.id !== inv.gid) await gRemove(db, g, acc, `${acc.nick} покинул(а) группу`);
      const tg = await db.prepare(`SELECT * FROM grp WHERE id = ?1`).bind(inv.gid).first();
      if (!tg) return J({ err: "Группа уже расформирована" }, 410);
      const e = await gJoin(db, tg, acc, now);
      return e ? J({ err: e }, 409) : J({ ok: 1 });
    }
    case "join": {  // по коду
      const tg = await db.prepare(`SELECT * FROM grp WHERE code = ?1`).bind(String(b.code || "").toUpperCase().replace(/[^A-Z0-9]/g, "")).first();
      if (!tg) return J({ err: "Группа с таким кодом не найдена" }, 404);
      if (g && g.id === tg.id) return J({ ok: 1 });
      if (g && !b.leave) return J({ need: "leave", cur: g.name, to: tg.name });
      if (g) await gRemove(db, g, acc, `${acc.nick} покинул(а) группу`);
      const e = await gJoin(db, tg, acc, now);
      return e ? J({ err: e }, 409) : J({ ok: 1 });
    }
    case "leave": {
      if (!g) return J({ ok: 1 });
      await gRemove(db, g, acc, `${acc.nick} покинул(а) группу`);
      return J({ ok: 1 });
    }
    case "disband": {
      const e = need(isLead, "Расформировать может только лидер", 403); if (e) return e;
      await gDisband(db, g, `Группа «${g.name}» расформирована лидером`);
      return J({ ok: 1 });
    }
    case "kick": case "lead": {
      const e = need(isLead, "Это может только лидер", 403); if (e) return e;
      const t = await db.prepare(`SELECT a.id, a.nick FROM grp_mem m JOIN acc a ON a.id = m.acc WHERE m.acc = ?1 AND m.gid = ?2`).bind(String(b.to || ""), g.id).first();
      if (!t || t.id === acc.id) return J({ err: "Участник не найден" }, 404);
      if (a === "lead") { await db.batch([db.prepare(`UPDATE grp SET leader = ?1, ver = ver + 1 WHERE id = ?2`).bind(t.id, g.id), gSys(db, g.id, `Лидер теперь ${t.nick}`)]); return J({ ok: 1 }); }
      await gRemove(db, g, t, `${t.nick} исключён(а) из группы`, `Вас исключили из группы «${g.name}»`);
      return J({ ok: 1 });
    }
    case "code": {  // новый код (лидер)
      const e = need(isLead, "Это может только лидер", 403); if (e) return e;
      const code = gCode();
      await db.prepare(`UPDATE grp SET code = ?1, ver = ver + 1 WHERE id = ?2`).bind(code, g.id).run();
      return J({ ok: 1, code });
    }
    case "ready": {
      if (!g) return J({ err: "Вы не в группе" }, 409);
      if (g.ready && !(g.rc_until > now)) return J({ err: "Готовность отмечается во время проверки" }, 409);
      await db.batch([db.prepare(`UPDATE grp_mem SET ready = ?1 WHERE acc = ?2`).bind(b.v ? 1 : 0, acc.id), gBump(db, g.id)]);
      return J({ ok: 1 });
    }
    case "rcheck": {  // проверка готовности на 30 с (режим "по таймеру")
      const e = need(isLead, "Проверку готовности запускает лидер", 403); if (e) return e;
      await db.batch([db.prepare(`UPDATE grp_mem SET ready = 0 WHERE gid = ?1`).bind(g.id), db.prepare(`UPDATE grp SET rc_until = ?1, ver = ver + 1 WHERE id = ?2`).bind(now + 30000, g.id)]);
      return J({ ok: 1, until: now + 30000 });
    }
    case "cd": {  // обратный отсчет: значение (с), старт, отмена
      const e = need(isLead, "Отсчёт задаёт лидер", 403); if (e) return e;
      if (b.sec !== undefined) { const sec = Math.max(1, Math.min(600, b.sec | 0)); await db.prepare(`UPDATE grp SET cd = ?1, cd_at = 0, ver = ver + 1 WHERE id = ?2`).bind(sec, g.id).run(); return J({ ok: 1, sec }); }
      if (b.start) { const at = now + 800; await db.prepare(`UPDATE grp SET cd_at = ?1, ver = ver + 1 WHERE id = ?2`).bind(at, g.id).run(); return J({ ok: 1, at, now }); }
      await db.prepare(`UPDATE grp SET cd_at = 0, ver = ver + 1 WHERE id = ?1`).bind(g.id).run(); return J({ ok: 1 });
    }
    case "view": {  // экран таймер (0) / отсчет (1): у остальных - через 1 с после конца анимации у лидера
      const e = need(isLead, "Экран переключает лидер", 403); if (e) return e;
      const v = b.v ? 1 : 0, at = now + G_ANIM_MS + 1000;
      await db.prepare(`UPDATE grp SET view = ?1, view_at = ?2, ver = ver + 1 WHERE id = ?3`).bind(v, at, g.id).run();
      return J({ ok: 1, at });
    }
    case "msg": {
      if (!g) return J({ err: "Вы не в группе" }, 409);
      if (!g.chat && !isLead) return J({ err: "В этой группе пишет только лидер" }, 403);
      const txt = String(b.txt || "").replace(/[\u0000-\u0008\u000b-\u001f\u007f]/g, "").trim();
      if (!txt) return J({ err: "Пустое сообщение" }, 400);
      if ([...txt].length > G_MSG_MAX) return J({ err: "Не больше 300 символов" }, 400);
      const n10 = ((await db.prepare(`SELECT COUNT(*) n FROM grp_msg WHERE gid = ?1 AND acc = ?2 AND at > ?3`).bind(g.id, acc.id, now - 10000).first()) || {}).n || 0;
      if (n10 >= 5) return J({ err: "Не больше 5 сообщений за 10 секунд" }, 429);
      const reply = b.reply ? (b.reply | 0) : null;
      await db.batch([db.prepare(`INSERT INTO grp_msg (gid, at, acc, nick, txt, reply) VALUES (?1, ?2, ?3, ?4, ?5, ?6)`).bind(g.id, now, acc.id, acc.nick, txt, reply),
        db.prepare(`DELETE FROM grp_msg WHERE gid = ?1 AND id <= (SELECT id FROM grp_msg WHERE gid = ?1 ORDER BY id DESC LIMIT 1 OFFSET ?2)`).bind(g.id, G_MSG_KEEP)]);
      return J({ ok: 1 });
    }
    case "react": {  // реакция смайликом: повторное нажатие снимает
      if (!g) return J({ err: "Вы не в группе" }, 409);
      const m = await db.prepare(`SELECT id, react FROM grp_msg WHERE id = ?1 AND gid = ?2`).bind(b.id | 0, g.id).first();
      const em = String(b.e || "").slice(0, 16);
      if (!m || !em) return J({ err: "Сообщение не найдено" }, 404);
      let r = {}; try { r = JSON.parse(m.react || "{}"); } catch {}
      const l = new Set(r[em] || []); l.has(acc.id) ? l.delete(acc.id) : l.add(acc.id);
      if (l.size) r[em] = [...l]; else delete r[em];
      await db.prepare(`UPDATE grp_msg SET react = ?1, rt = ?3 WHERE id = ?2`).bind(JSON.stringify(r), m.id, now).run();
      return J({ ok: 1 });
    }
    case "noinv": {  // запрет приглашать меня: всем (с исключениями) или конкретному человеку
      if (b.to) { const st = b.v ? db.prepare(`INSERT OR IGNORE INTO acc_noinv (acc, who) VALUES (?1, ?2)`) : db.prepare(`DELETE FROM acc_noinv WHERE acc = ?1 AND who = ?2`); await st.bind(acc.id, String(b.to)).run(); return J({ ok: 1 }); }
      const allow = (Array.isArray(b.allow) ? b.allow : []).map(String).filter(x => /^[0-9a-f]{16,64}$/.test(x)).slice(0, 200);
      await db.prepare(`UPDATE acc SET noinv = ?1, noinv_allow = ?2 WHERE id = ?3`).bind(b.all ? 1 : 0, JSON.stringify(allow), acc.id).run();
      return J({ ok: 1 });
    }
    case "canInvite": {  // для серых пунктов меню: причина, почему нельзя
      if (!g) return J({ why: "Сначала создайте группу" });
      if (!isLead && !g.inv) return J({ why: "Приглашать может только лидер" });
      const to = await db.prepare(`SELECT * FROM acc WHERE id = ?1`).bind(String(b.to || "")).first();
      return J({ why: await gInviteBlock(db, g, acc, to, now) });
    }
  }
  return J({ err: "unknown action" }, 400);
}
// часть сигнала /a/hb: моя группа, приглашения мне, уведомления. rowOf - строка участника как у друзей
// Облегченный сигнал (2.7.5+): программа шлет ig (я в группе), gf (полный ответ: раз в 30 с и после своих действий), gv (версия группы).
// Не полный и не в группе - групповую часть не собираем вовсе; не полный в группе - без приглашений и запретов,
// а участников - только если группа поменялась (ver). Старые версии gf не шлют - им всегда полный.
async function gHbPart(db, acc, now, gm, rowOf, gr, lite) {
  await ensureGrp(db);
  const out = {};
  const full = !lite || lite.gf !== 0;
  if (!full && !lite.ig) return out;
  if (full) {
  const inv = (await db.prepare(`SELECT i.gid, i.exp, i.seen, g.name, a.nick fnick, a.id fid, (SELECT COUNT(*) FROM grp_mem m WHERE m.gid = i.gid) n
      FROM grp_inv i JOIN grp g ON g.id = i.gid JOIN acc a ON a.id = i.from_acc WHERE i.to_acc = ?1 AND i.exp > ?2`).bind(acc.id, now).all()).results || [];
  if (inv.length) {
    out.ginv = [];
    for (const r of inv.slice(0, 5)) {  // с превью: последние сообщения чата группы
      if (!r.seen) { r.exp = now + G_INV_TTL; await db.prepare(`UPDATE grp_inv SET seen = ?1, exp = ?2 WHERE gid = ?3 AND to_acc = ?4`).bind(now, r.exp, r.gid, acc.id).run(); }
      const pv = ((await db.prepare(`SELECT nick, txt, sys FROM grp_msg WHERE gid = ?1 ORDER BY id DESC LIMIT 5`).bind(r.gid).all()).results || []).reverse();
      out.ginv.push({ gid: r.gid, name: r.name, from: r.fnick, fromId: r.fid, n: r.n, exp: r.exp, now, pv });
    }
  }
  // мои запреты приглашать (для меню друга): кому запретил, запрет всем и исключения
  const nb = (await db.prepare(`SELECT who FROM acc_noinv WHERE acc = ?1`).bind(acc.id).all()).results || [];
  out.gno = { all: acc.noinv ? 1 : 0, ids: nb.map(x => x.who) };
  try { out.gno.allow = JSON.parse(acc.noinv_allow || "[]"); } catch { out.gno.allow = []; }
  }
  const notes = (await db.prepare(`SELECT rowid, txt FROM grp_note WHERE acc = ?1 ORDER BY at`).bind(acc.id).all()).results || [];
  if (notes.length) { out.gnote = notes.map(n => n.txt); await db.prepare(`DELETE FROM grp_note WHERE acc = ?1 AND rowid <= ?2`).bind(acc.id, notes[notes.length - 1].rowid).run(); }
  const g = await gOf(db, acc.id);
  if (!g) return out;
  const memSame = !full && lite && lite.gv === g.ver;  // группа не менялась - участников не шлем (программа оставит прежних)
  const mem = memSame ? null : (await db.prepare(`SELECT m.ready, m.joined, a.id, a.nick, a.seen, a.game, a.raid, a.raid_at, a.avatar, a.idle, a.loc, a.down, a.hp, a.ar, a.an, a.steam_st, (SELECT GROUP_CONCAT(badge) FROM acc_badges bg WHERE bg.acc = a.id) bd,
      (SELECT ext_id FROM acc_links l WHERE l.acc = a.id AND l.provider = 'steam') sid FROM grp_mem m JOIN acc a ON a.id = m.acc WHERE m.gid = ?1 ORDER BY m.joined`).bind(g.id).all()).results || [];
  const since = Math.max(0, gm | 0);
  // новые сообщения и те, у которых с прошлого сигнала поменялись реакции (gr - время сервера в прошлом ответе)
  const rsince = Math.max(0, +gr || 0);
  const msgs = (await db.prepare(since ? `SELECT * FROM grp_msg WHERE gid = ?1 AND (id > ?2 OR rt > ?3) ORDER BY id LIMIT 100` : `SELECT * FROM (SELECT * FROM grp_msg WHERE gid = ?1 ORDER BY id DESC LIMIT ${G_HIST}) ORDER BY id`)
    .bind(...(since ? [g.id, since, rsince || now] : [g.id])).all()).results || [];
  const isLead = g.leader === acc.id;
  out.grp = { id: g.id, name: g.name, lead: g.leader, me: acc.id, inv: g.inv, chat: g.chat, ready: g.ready, max: g.max, ver: g.ver,
    code: isLead || g.inv ? g.code : "", cd: g.cd, cdAt: g.cd_at, view: g.view, viewAt: g.view_at, rc: g.rc_until > now ? g.rc_until : 0, now,
    ...(mem ? { mem: mem.map(r => ({ ...rowOf(r), rd: r.ready ? 1 : 0, ld: r.id === g.leader ? 1 : 0, me: r.id === acc.id ? 1 : 0 })) } : {}),
    msgs: msgs.map(m => ({ id: m.id, at: m.at, from: m.acc, nick: m.nick, txt: m.txt, sys: m.sys, reply: m.reply || 0, react: m.react ? JSON.parse(m.react) : undefined })) };
  return out;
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
  if (req.method === "POST" && p === "/a/grp") return aGroup(req, acc, db);
  return J({ err: "not found" }, 404);
}

// GET /stats/acc?key=... - аккаунты (тест): ник, привязки, друзья, когда был в сети
// ======================= сайт: cadentastudio.com и cadentastudio.com/lockstep =======================
// Отдается этим же воркером по адресам сайта (SITE_HOSTS) и по /lockstep, /download на любом адресе.
// Файлы установщиков - в хранилище R2 (привязка REL): при первом скачивании новой версии воркер сам
// забирает ее с GitHub, кладет в R2 и дальше отдает со своего домена. Без привязки REL - отдает через себя с GitHub.
// Ссылки (Telegram, Discord, поддержать) - в SITE_LINKS; пустая - кнопка не показывается.
const SITE_HOSTS = ["cadentastudio.com", "www.cadentastudio.com", "lockstep.cadentastudio.com"];
const SITE_LINKS = { tg: "", discord: "", donate: "", mail: "" };
const SITE_LANGS = ["ru", "en", "de"];

// список изменений: показывается только то, что уже вышло (версия не новее latest.json)
const CHANGELOG = [
  { v: "2.7.3", d: "2026-12-08",
    ru: { n: ["Переключение между таймером и обратным отсчётом с анимацией."] },
    en: { n: ["Switching between the timer and the countdown is now animated."] },
    de: { n: ["Der Wechsel zwischen Timer und Countdown ist jetzt animiert."] } },
  { v: "2.7.2", d: "2026-12-08",
    ru: { n: ["Обратный отсчёт на оверлее: Ctrl+Alt+C - переключить, Ctrl+Alt+X - старт и стоп.", "В группе отсчёт запускает лидер, у всех участников он идёт одновременно.", "Горячие клавиши в настройках разбиты по блокам."] },
    en: { n: ["Countdown on the overlay: Ctrl+Alt+C to switch, Ctrl+Alt+X to start and stop.", "In a group the leader starts the countdown and it runs for everyone at the same time.", "Hotkeys in the settings are grouped into sections."] },
    de: { n: ["Countdown im Overlay: Strg+Alt+C zum Umschalten, Strg+Alt+X zum Starten und Stoppen.", "In einer Gruppe startet der Leiter den Countdown, er läuft bei allen gleichzeitig.", "Tastenkürzel in den Einstellungen sind in Bereiche gegliedert."] } },
  { v: "2.7.1", d: "2026-12-08",
    ru: { n: ["Смайлики и быстрые реакции в чате группы.", "Вход в группу по коду."], f: ["Реакции на сообщения не были видны другим участникам."] },
    en: { n: ["Emoji and quick reactions in the group chat.", "Joining a group by code."], f: ["Reactions to messages were not visible to other members."] },
    de: { n: ["Emojis und schnelle Reaktionen im Gruppenchat.", "Gruppenbeitritt per Code."], f: ["Reaktionen auf Nachrichten waren für andere Mitglieder nicht sichtbar."] } },
  { v: "2.7.0", d: "2026-12-08",
    ru: { n: ["Группы: чат, список участников, отметка «Готов» и проверка готовности.", "Лидер может передать лидерство или исключить участника.", "О новой версии программа сообщает уведомлением, когда вы не в рейде."] },
    en: { n: ["Groups: chat, member list, ready marks and ready check.", "The leader can pass leadership or remove a member.", "The app tells you about a new version with a notification when you are not in a raid."] },
    de: { n: ["Gruppen: Chat, Mitgliederliste, Bereit-Markierung und Bereitschaftsprüfung.", "Der Leiter kann die Leitung abgeben oder ein Mitglied entfernen.", "Über eine neue Version informiert das Programm per Benachrichtigung, wenn du nicht im Raid bist."] } },
  { v: "2.6.13", d: "2026-12-08",
    ru: { n: ["Значки у ника в списке друзей и в профиле. Первый - «Бета-тестер»."] },
    en: { n: ["Badges next to the nickname in the friends list and in the profile. The first one is Beta tester."] },
    de: { n: ["Abzeichen neben dem Namen in der Freundesliste und im Profil. Das erste ist Betatester."] } },
  { v: "2.6.12", d: "2026-12-08",
    ru: { n: ["Число заявок в друзья на кнопке друзей у таймера и уведомление о новой заявке."] },
    en: { n: ["The number of friend requests on the friends button and a notification about a new request."] },
    de: { n: ["Anzahl der Freundschaftsanfragen auf der Freunde-Taste und eine Benachrichtigung bei neuen Anfragen."] } },
  { v: "2.6.10", d: "2026-12-07",
    ru: { f: ["При повторном скрытии таймера панель друзей возвращается на прежнее место."] },
    en: { f: ["When the timer is hidden again, the friends panel returns to where it was."] },
    de: { f: ["Wird der Timer erneut ausgeblendet, kehrt das Freunde-Panel an seinen Platz zurück."] } },
];

const ST = {
  ru: {
    langName: "Русский", nav: ["Возможности", "Изменения", "Поддержать"], dl: "Скачать",
    title: "Lockstep - общий старт для отряда в ARC Raiders",
    desc: "Бесплатный оверлей для ARC Raiders: сверенный таймер для одновременного старта, друзья поверх игры, группы и обратный отсчёт.",
    h1: "Весь отряд нажимает «Играть» в одну и ту же секунду",
    lead: "Lockstep - оверлей для ARC Raiders. Он сверяет время с атомными часами, поэтому у всех, кто ждёт одну секунду старта, цифры совпадают до десятой доли.",
    dlBtn: "Скачать для Windows", dlMeta: (v, s) => `Версия ${v}, ${s}. Windows 10 и 11, бесплатно`,
    demoCap: "Это не запись: таймер идёт по сверенному времени, как в программе. Откройте страницу на двух устройствах - цифры совпадут.",
    startAt: "старт :", ntp: "сверено", demoTip: (s) => `До старта ${s} с`, demoGo: "Жми",
    howH: "Как договориться о старте",
    how: [["Выберите секунду", "Например, :30. Её видят все, у кого стоит Lockstep, - в группе её задаёт лидер."], ["Смотрите на цифры", "За пять секунд до старта они становятся жёлтыми, на нужной секунде - зелёными."], ["Нажмите «Играть»", "Все попадают в подбор одновременно и чаще оказываются в одном рейде."]],
    fH: "Что ещё умеет Lockstep",
    f: [
      ["Друзья поверх игры", "Кто в рейде, кто в Сперанце, сколько минут идёт рейд. Друг в одном рейде с вами отмечен золотом, видно его здоровье и броню."],
      ["Группы", "Чат, отметка «Готов» и проверка готовности - не нужно спрашивать голосом. Вход по приглашению или по коду."],
      ["Обратный отсчёт", "Лидер ставит, например, 10 секунд и нажимает «Старт». Отсчёт идёт у всех одновременно, по сверенному времени."],
      ["Свой внешний вид", "Шрифты, размеры и цвета каждого элемента. Готовый стиль можно передать другу одной строкой."],
    ],
    fr: { you: "Вы", raid: "В рейде, 14 мин", same: "В твоём рейде", sper: "В Сперанце", off: "Не в сети", head: "Друзья, 3 в сети" },
    gr: { name: "Отряд «Север»", m1: "Через минуту стартуем", m2: "Готов", m3: "Ставлю отсчёт на 10", ready: "Готовы 3 из 4" },
    cd: { label: "Отсчёт группы", go: "Старт" },
    lookCode: "Код стиля",
    chH: "Изменения", chNew: "Новое", chFix: "Исправлено", chAll: "Все версии", chLess: "Свернуть",
    supH: "Lockstep бесплатный и без рекламы",
    sup: "Программу делает один разработчик в свободное время. Если Lockstep помогает вам стартовать вместе с друзьями, поддержите разработку - так новые версии выходят чаще.",
    supBtn: "Поддержать разработку", supTg: "Канал с обновлениями", supDs: "Discord",
    foot: "Lockstep не связан с Embark Studios. ARC Raiders - товарный знак Embark Studios.", by: "Студия Cadenta",
    studioLead: "Делаем небольшие программы для игроков: аккуратные, быстрые и без лишнего.",
    studioOpen: "Открыть", studioLs: "Оверлей для ARC Raiders: общий старт, друзья поверх игры, группы.",
    dlNote: "Если загрузка не началась, нажмите на ссылку ещё раз.",
  },
  en: {
    langName: "English", nav: ["Features", "Changelog", "Support"], dl: "Download",
    title: "Lockstep - squad start sync for ARC Raiders",
    desc: "Free overlay for ARC Raiders: a synced timer to start together, friends on top of the game, groups and a countdown.",
    h1: "Your whole squad presses Play in the same second",
    lead: "Lockstep is an overlay for ARC Raiders. It syncs with atomic time, so everyone waiting for the same start second sees the same digits, down to a tenth.",
    dlBtn: "Download for Windows", dlMeta: (v, s) => `Version ${v}, ${s}. Windows 10 and 11, free`,
    demoCap: "This is not a recording: the timer runs on synced time, just like the app. Open the page on two devices and the digits will match.",
    startAt: "start :", ntp: "synced", demoTip: (s) => `${s} s to start`, demoGo: "Go",
    howH: "How to agree on a start",
    how: [["Pick a second", "For example :30. Everyone with Lockstep sees it - in a group the leader sets it."], ["Watch the digits", "Five seconds before the start they turn yellow, on the second itself - green."], ["Press Play", "Everyone enters matchmaking at once and is more likely to land in the same raid."]],
    fH: "What else Lockstep does",
    f: [
      ["Friends on top of the game", "Who is in a raid, who is in Speranza, how long the raid has been going. A friend in your raid is marked in gold, with health and armor."],
      ["Groups", "Chat, a ready mark and a ready check - no need to ask on voice. Join by invite or by code."],
      ["Countdown", "The leader sets, say, 10 seconds and presses Start. The countdown runs for everyone at the same time, on synced time."],
      ["Your own look", "Fonts, sizes and colors of every element. Share a finished style with a friend as a single line."],
    ],
    fr: { you: "You", raid: "In raid, 14 min", same: "In your raid", sper: "In Speranza", off: "Offline", head: "Friends, 3 online" },
    gr: { name: "Squad North", m1: "Starting in a minute", m2: "Ready", m3: "Setting a 10 s countdown", ready: "3 of 4 ready" },
    cd: { label: "Group countdown", go: "Go" },
    lookCode: "Style code",
    chH: "Changelog", chNew: "New", chFix: "Fixed", chAll: "All versions", chLess: "Show less",
    supH: "Lockstep is free and has no ads",
    sup: "One developer builds the app in his spare time. If Lockstep helps you start together with friends, support the development - new versions come out faster that way.",
    supBtn: "Support development", supTg: "Updates channel", supDs: "Discord",
    foot: "Lockstep is not affiliated with Embark Studios. ARC Raiders is a trademark of Embark Studios.", by: "Cadenta Studio",
    studioLead: "We make small apps for players: neat, fast and nothing extra.",
    studioOpen: "Open", studioLs: "Overlay for ARC Raiders: start together, friends on top of the game, groups.",
    dlNote: "If the download did not start, click the link again.",
  },
  de: {
    langName: "Deutsch", nav: ["Funktionen", "Änderungen", "Unterstützen"], dl: "Herunterladen",
    title: "Lockstep - gemeinsamer Start für ARC Raiders",
    desc: "Kostenloses Overlay für ARC Raiders: synchronisierter Timer für den gemeinsamen Start, Freunde im Spiel, Gruppen und Countdown.",
    h1: "Der ganze Trupp drückt in derselben Sekunde auf Spielen",
    lead: "Lockstep ist ein Overlay für ARC Raiders. Es gleicht die Zeit mit Atomuhren ab, deshalb sehen alle, die auf dieselbe Startsekunde warten, dieselben Ziffern - auf die Zehntelsekunde genau.",
    dlBtn: "Für Windows herunterladen", dlMeta: (v, s) => `Version ${v}, ${s}. Windows 10 und 11, kostenlos`,
    demoCap: "Das ist keine Aufnahme: Der Timer läuft nach der abgeglichenen Zeit, genau wie im Programm. Öffne die Seite auf zwei Geräten - die Ziffern stimmen überein.",
    startAt: "Start :", ntp: "abgeglichen", demoTip: (s) => `Noch ${s} s bis zum Start`, demoGo: "Los",
    howH: "So verabredet ihr den Start",
    how: [["Sekunde wählen", "Zum Beispiel :30. Alle mit Lockstep sehen sie - in einer Gruppe legt sie der Leiter fest."], ["Auf die Ziffern achten", "Fünf Sekunden vor dem Start werden sie gelb, in der Startsekunde grün."], ["Auf Spielen drücken", "Alle gehen gleichzeitig ins Matchmaking und landen öfter im selben Raid."]],
    fH: "Was Lockstep noch kann",
    f: [
      ["Freunde im Spiel", "Wer im Raid ist, wer in Speranza, wie lange der Raid schon läuft. Ein Freund in deinem Raid ist golden markiert, mit Gesundheit und Rüstung."],
      ["Gruppen", "Chat, Bereit-Markierung und Bereitschaftsprüfung - ohne im Voice nachzufragen. Beitritt per Einladung oder Code."],
      ["Countdown", "Der Leiter stellt zum Beispiel 10 Sekunden ein und drückt Start. Der Countdown läuft bei allen gleichzeitig."],
      ["Eigenes Aussehen", "Schriften, Größen und Farben jedes Elements. Einen fertigen Stil teilst du mit einer einzigen Zeile."],
    ],
    fr: { you: "Du", raid: "Im Raid, 14 Min", same: "In deinem Raid", sper: "In Speranza", off: "Offline", head: "Freunde, 3 online" },
    gr: { name: "Trupp Nord", m1: "Wir starten in einer Minute", m2: "Bereit", m3: "Ich stelle 10 s Countdown ein", ready: "3 von 4 bereit" },
    cd: { label: "Gruppen-Countdown", go: "Los" },
    lookCode: "Stil-Code",
    chH: "Änderungen", chNew: "Neu", chFix: "Behoben", chAll: "Alle Versionen", chLess: "Weniger anzeigen",
    supH: "Lockstep ist kostenlos und ohne Werbung",
    sup: "Ein einzelner Entwickler baut das Programm in seiner Freizeit. Wenn Lockstep dir hilft, mit Freunden gemeinsam zu starten, unterstütze die Entwicklung - so erscheinen neue Versionen schneller.",
    supBtn: "Entwicklung unterstützen", supTg: "Update-Kanal", supDs: "Discord",
    foot: "Lockstep steht in keiner Verbindung zu Embark Studios. ARC Raiders ist eine Marke von Embark Studios.", by: "Cadenta Studio",
    studioLead: "Wir machen kleine Programme für Spieler: sauber, schnell und ohne Überflüssiges.",
    studioOpen: "Öffnen", studioLs: "Overlay für ARC Raiders: gemeinsamer Start, Freunde im Spiel, Gruppen.",
    dlNote: "Falls der Download nicht startet, klicke erneut auf den Link.",
  },
};

const siteEsc = s => String(s).replace(/[&<>"]/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" }[c]));
function siteLang(req, url) {
  const q = url.searchParams.get("lang");
  if (SITE_LANGS.includes(q)) return q;
  const ck = (req.headers.get("cookie") || "").match(/(?:^|;\s*)lang=(ru|en|de)/);
  if (ck) return ck[1];
  const al = (req.headers.get("accept-language") || "").toLowerCase();
  for (const part of al.split(",")) { const l = part.trim().slice(0, 2); if (l === "ru" || l === "kk" || l === "uk" || l === "be") return "ru"; if (l === "de") return "de"; if (l === "en") return "en"; }
  return "ru";
}
// логотип - тот же атом, что у программы (векторная перерисовка)
const siteLogo = (s, id) => `<svg width="${s}" height="${s}" viewBox="0 0 512 512" aria-hidden="true"><defs>
<radialGradient id="c${id}" cx=".38" cy=".32" r=".75"><stop offset="0" stop-color="#d8edff"/><stop offset=".25" stop-color="#6fb6ff"/><stop offset=".65" stop-color="#2a6fe0"/><stop offset="1" stop-color="#0f2f8a"/></radialGradient>
<linearGradient id="o${id}" x1="0" x2="1"><stop offset="0" stop-color="#7cc0ff" stop-opacity=".15"/><stop offset=".4" stop-color="#5aa9ff"/><stop offset="1" stop-color="#7cc0ff" stop-opacity=".2"/></linearGradient>
<linearGradient id="p${id}" x1="0" x2="1"><stop offset="0" stop-color="#fff" stop-opacity=".1"/><stop offset=".5" stop-color="#c9d4e6" stop-opacity=".6"/><stop offset="1" stop-color="#fff" stop-opacity=".12"/></linearGradient></defs>
<g transform="translate(256 256)"><ellipse rx="200" ry="70" transform="rotate(-14)" fill="none" stroke="url(#p${id})" stroke-width="9"/>
<ellipse rx="200" ry="70" transform="rotate(16)" fill="none" stroke="url(#o${id})" stroke-width="12" stroke-linecap="round" stroke-dasharray="560 720" stroke-dashoffset="-40"/>
<circle r="84" fill="url(#c${id})"/><path d="M-48 -38 A62 62 0 0 1 12 -64" fill="none" stroke="#fff" stroke-width="8" stroke-linecap="round" opacity=".85"/>
<g fill="#fff"><g transform="rotate(-14)"><circle cx="-200" r="14"/><circle cx="200" r="14"/></g><g transform="rotate(16)"><circle cx="-200" r="14"/><circle cx="200" r="14"/></g></g></g></svg>`;

const SITE_CSS = `
@import url("https://cdn.jsdelivr.net/npm/@fontsource/unbounded@5/500.css");
@import url("https://cdn.jsdelivr.net/npm/@fontsource/unbounded@5/700.css");
@import url("https://cdn.jsdelivr.net/npm/@fontsource/montserrat@5/400.css");
@import url("https://cdn.jsdelivr.net/npm/@fontsource/montserrat@5/600.css");
:root{--night:#060a14;--deep:#0b1222;--panel:#111a2e;--line:#1f2b45;--ink:#eaf0fa;--mute:#8d9ab2;--signal:#4da3ff;--signal2:#2f6fe0;--go:#3ddc84;--warn:#ffc42e;--gold:#e9b949;
--disp:"Unbounded","Montserrat",system-ui,sans-serif;--body:"Montserrat",system-ui,-apple-system,"Segoe UI",sans-serif}
*{box-sizing:border-box}html{scroll-behavior:smooth}
body{margin:0;background:var(--night);color:var(--ink);font:400 16px/1.6 var(--body);-webkit-font-smoothing:antialiased;overflow-x:hidden}
a{color:inherit}img,svg{display:block}
:focus-visible{outline:2px solid var(--signal);outline-offset:3px;border-radius:6px}
.wrap{width:min(1160px,100% - 48px);margin:0 auto}
/* небо: тонкая сетка орбит за первым экраном */
.sky{position:absolute;inset:0 0 auto 0;height:980px;pointer-events:none;overflow:hidden;z-index:0}
.sky:before{content:"";position:absolute;left:50%;top:-340px;width:1500px;height:1500px;transform:translateX(-50%);border-radius:50%;
 background:radial-gradient(closest-side,rgba(47,111,224,.32),rgba(47,111,224,.08) 55%,transparent 75%)}
.sky i{position:absolute;left:50%;top:430px;border:1px solid rgba(125,170,255,.13);border-radius:50%;transform:translate(-50%,-50%) rotate(-12deg)}
.sky i:nth-child(1){width:980px;height:330px}.sky i:nth-child(2){width:1380px;height:470px;transform:translate(-50%,-50%) rotate(9deg);border-color:rgba(125,170,255,.08)}
.sky i:nth-child(3){width:1800px;height:620px;border-color:rgba(125,170,255,.05)}
header.top{position:sticky;top:0;z-index:20;backdrop-filter:blur(14px);background:rgba(6,10,20,.72);border-bottom:1px solid rgba(31,43,69,.6)}
.bar{display:flex;align-items:center;gap:28px;height:68px}
.brand{display:flex;align-items:center;gap:12px;text-decoration:none;font:700 17px/1 var(--disp);letter-spacing:.08em}
.nav{display:flex;gap:26px;margin-left:auto}.nav a{text-decoration:none;color:var(--mute);font-weight:600;font-size:14px}.nav a:hover{color:var(--ink)}
.lang{display:flex;gap:2px;background:var(--deep);border:1px solid var(--line);border-radius:10px;padding:3px}
.lang a{font:600 12px/1 var(--body);padding:7px 9px;border-radius:7px;text-decoration:none;color:var(--mute);text-transform:uppercase}
.lang a[aria-current]{background:var(--panel);color:var(--ink)}
.btn{display:inline-flex;align-items:center;gap:10px;font:600 15px/1 var(--body);text-decoration:none;border-radius:14px;padding:16px 24px;border:0;cursor:pointer;transition:transform .15s,box-shadow .2s,background .2s}
.btn.prime{color:#fff;background:linear-gradient(180deg,#5aaeff,#2f6fe0);box-shadow:0 10px 30px -10px rgba(77,163,255,.7),inset 0 1px 0 rgba(255,255,255,.35)}
.btn.prime:hover{transform:translateY(-1px);box-shadow:0 14px 40px -10px rgba(77,163,255,.85),inset 0 1px 0 rgba(255,255,255,.35)}
.btn.small{padding:11px 16px;font-size:14px;border-radius:11px}
.btn.ghost{color:var(--ink);background:transparent;border:1px solid var(--line)}.btn.ghost:hover{border-color:#34466b}
.btn.gold{color:#1d1503;background:linear-gradient(180deg,#ffd774,#d9a335);box-shadow:0 10px 30px -12px rgba(233,185,73,.8),inset 0 1px 0 rgba(255,255,255,.5)}
.btn.gold:hover{transform:translateY(-1px)}
main{position:relative;z-index:1}
/* первый экран: заголовок и живой таймер */
.hero{display:grid;grid-template-columns:1.05fr .95fr;gap:56px;align-items:center;padding:88px 0 72px}
.hero h1{font:700 clamp(34px,4.6vw,58px)/1.08 var(--disp);letter-spacing:-.01em;margin:0 0 22px;max-width:14ch}
.hero p.lead{color:#b9c4d8;font-size:18px;max-width:52ch;margin:0 0 34px}
.cta{display:flex;flex-wrap:wrap;align-items:center;gap:14px}
.meta{color:var(--mute);font-size:13.5px;margin-top:14px}
.instr{position:relative}
.ov{position:relative;width:100%;max-width:470px;margin-left:auto;border-radius:22px;padding:22px 26px 20px;
 background:linear-gradient(180deg,rgba(23,32,54,.94),rgba(12,18,32,.96));border:1px solid rgba(120,160,230,.2);
 box-shadow:0 40px 90px -30px rgba(0,0,0,.8),0 0 0 1px rgba(255,255,255,.02) inset,0 1px 0 rgba(255,255,255,.06) inset}
.ov .hd{display:flex;align-items:center;justify-content:space-between;font:700 12px/1 var(--disp);letter-spacing:.14em;color:#dfe7f6}
.ov .hd small{display:block;font:600 9.5px/1 var(--body);letter-spacing:.02em;color:var(--mute);margin-top:5px}
.dig{display:flex;justify-content:center;align-items:baseline;gap:6px;margin:14px 0 8px;font:700 clamp(84px,11vw,128px)/1 var(--disp);font-variant-numeric:tabular-nums;letter-spacing:-.02em;transition:color .25s}
.dig .t{font-size:.34em;color:var(--mute);letter-spacing:0}
.dig.warn{color:var(--warn)}.dig.go{color:var(--go);text-shadow:0 0 40px rgba(61,220,132,.45)}
.trk{height:5px;border-radius:5px;background:#1b2740;overflow:hidden}.trk b{display:block;height:100%;width:0;background:linear-gradient(90deg,#3d8bff,#6fb6ff);border-radius:5px}
.trk.warn b{background:var(--warn)}.trk.go b{background:var(--go)}
.ovf{display:flex;justify-content:space-between;align-items:center;margin-top:14px;font-size:12.5px;color:var(--mute)}
.pill{display:inline-flex;align-items:center;gap:7px;font-weight:600;color:var(--go)}.pill:before{content:"";width:7px;height:7px;border-radius:50%;background:currentColor;box-shadow:0 0 10px currentColor}
.cap{max-width:470px;margin:18px 0 0 auto;color:var(--mute);font-size:13px}
/* остальные секции */
section{padding:84px 0}
h2{font:700 clamp(26px,3vw,38px)/1.15 var(--disp);margin:0 0 14px;letter-spacing:-.005em}
.how{display:grid;grid-template-columns:repeat(3,1fr);gap:0;margin-top:40px;border-top:1px solid var(--line)}
.how div{padding:28px 28px 0 0;position:relative}
.how div+div{padding-left:28px;border-left:1px solid var(--line)}
.how b{display:block;font:700 15px/1 var(--disp);color:var(--signal);margin-bottom:14px}
.how h3{margin:0 0 8px;font:600 19px/1.3 var(--body)}.how p{margin:0;color:var(--mute)}
.feat{display:grid;grid-template-columns:1fr 1fr;gap:72px;align-items:center;padding:40px 0}
.feat+.feat{border-top:1px solid rgba(31,43,69,.7)}
.feat.flip .vis{order:-1}
.feat h3{font:700 26px/1.2 var(--disp);margin:0 0 14px}.feat p{color:#b3bed2;font-size:17px;margin:0;max-width:44ch}
.vis{position:relative;border-radius:22px;padding:22px;background:radial-gradient(120% 90% at 20% 0%,#16223b,#0b1222 70%);border:1px solid var(--line);min-height:250px;display:flex;align-items:center;justify-content:center}
/* копия панели друзей */
.fr{width:100%;max-width:400px;background:rgba(10,15,27,.92);border:1px solid #24324f;border-radius:16px;padding:12px 14px}
.fr .h{font:600 11px/1 var(--body);color:var(--mute);padding:4px 4px 10px}
.row{display:flex;align-items:center;gap:12px;padding:8px 6px;border-radius:11px}
.row.same{background:linear-gradient(90deg,rgba(233,185,73,.16),rgba(233,185,73,.03));box-shadow:inset 0 0 0 1px rgba(233,185,73,.45)}
.av{width:34px;height:34px;border-radius:50%;display:grid;place-items:center;font:700 13px/1 var(--body);color:#0b1222;flex:none;box-shadow:0 0 0 2px #0a0f1b,0 0 0 4px var(--r)}
.row .n{font-weight:600;font-size:14px}.row .s{font-size:12px;color:var(--r)}
.row .hp{margin-left:auto;width:96px}.hp i{display:block;height:5px;border-radius:3px;background:#2a3550;overflow:hidden;margin-top:4px}.hp i b{display:block;height:100%}
/* группа */
.gw{width:100%;max-width:430px;display:grid;grid-template-columns:1fr 130px;gap:12px}
.chat,.mem{background:rgba(10,15,27,.92);border:1px solid #24324f;border-radius:14px;padding:12px}
.chat .m{margin-bottom:10px;font-size:13px}.chat .m b{display:block;font-size:12px;color:var(--signal)}.chat .m b.l{color:var(--gold)}
.re{display:inline-block;margin-top:5px;font-size:12px;background:#18233a;border-radius:10px;padding:1px 8px}
.mem div{display:flex;align-items:center;gap:7px;font-size:12px;margin-bottom:8px}.mem div:before{content:"";width:8px;height:8px;border-radius:50%;background:#3a4763}.mem div.ok:before{background:var(--go);box-shadow:0 0 8px var(--go)}
.mem p{font-size:11px;color:var(--mute);margin:8px 0 0}
/* отсчёт */
.cdv .dig{font-size:96px;margin:6px 0}
/* стиль */
.sw{display:flex;gap:10px;margin-bottom:16px}.sw i{width:34px;height:34px;border-radius:50%;box-shadow:inset 0 0 0 2px rgba(255,255,255,.15)}
.code{font:500 12px/1.5 ui-monospace,Consolas,monospace;color:#9fb2d4;background:#0a0f1b;border:1px solid #24324f;border-radius:10px;padding:10px 12px;word-break:break-all}
.code span{display:block;font:600 11px/1 var(--body);color:var(--mute);margin-bottom:6px}
/* изменения */
.log{margin-top:34px;position:relative;padding-left:28px;border-left:1px solid var(--line)}
.ver{position:relative;padding:0 0 30px}
.ver:before{content:"";position:absolute;left:-34px;top:6px;width:11px;height:11px;border-radius:50%;background:var(--night);border:2px solid var(--signal)}
.ver h3{display:flex;align-items:baseline;gap:14px;margin:0 0 8px;font:700 18px/1 var(--disp)}.ver h3 time{font:400 13px/1 var(--body);color:var(--mute)}
.ver h4{margin:10px 0 4px;font:600 13px/1 var(--body);color:var(--mute)}
.ver ul{margin:0;padding-left:18px;color:#c3cde0}.ver li{margin:3px 0}
.ver.more{display:none}.log.all .ver.more{display:block}
/* поддержать */
.sup{position:relative;overflow:hidden;border-radius:28px;padding:56px;border:1px solid rgba(233,185,73,.35);
 background:radial-gradient(90% 140% at 100% 0%,rgba(233,185,73,.16),transparent 60%),linear-gradient(180deg,#121a2c,#0b1120)}
.sup p{color:#c3cde0;max-width:58ch;font-size:17px;margin:0 0 28px}
.sup .cta{gap:12px}
footer{border-top:1px solid var(--line);padding:36px 0 48px;color:var(--mute);font-size:13px}
footer .wrap{display:flex;flex-wrap:wrap;gap:18px;justify-content:space-between;align-items:center}
footer nav{display:flex;gap:20px}footer a{text-decoration:none}footer a:hover{color:var(--ink)}
/* студия */
.studio{padding:120px 0 80px}.studio h1{font:700 clamp(40px,6vw,76px)/1.02 var(--disp);margin:0 0 22px;letter-spacing:-.02em}
.studio p.lead{font-size:20px;color:#b9c4d8;max-width:46ch;margin:0}
.prod{display:grid;grid-template-columns:auto 1fr auto;gap:28px;align-items:center;margin-top:70px;padding:30px 34px;border-radius:24px;border:1px solid var(--line);
 background:linear-gradient(180deg,#111a2e,#0b1222);text-decoration:none;transition:border-color .2s}
.prod:hover{border-color:#34507f}.prod h2{margin:0 0 6px;font-size:26px}.prod p{margin:0;color:var(--mute)}
@media (max-width:900px){.hero,.feat{grid-template-columns:1fr;gap:36px}.feat.flip .vis{order:0}.ov,.cap{margin-left:0}.how{grid-template-columns:1fr}.how div+div{border-left:0;padding-left:0;border-top:1px solid var(--line)}.how div{padding:24px 0}
 .nav{display:none}.bar{gap:14px}.bar .lang{margin-left:auto}.sup{padding:34px 26px}.prod{grid-template-columns:1fr}.gw{grid-template-columns:1fr}}
@media (max-width:560px){.bar>.btn{display:none}.dig{font-size:84px}}
@media (prefers-reduced-motion:reduce){*{transition:none!important;scroll-behavior:auto!important}}
`;

function sitePage(lang, url, title, desc, body, script) {
  const others = SITE_LANGS.map(l => `<link rel="alternate" hreflang="${l}" href="${url.origin}${url.pathname}?lang=${l}">`).join("");
  return new Response(`<!doctype html><html lang="${lang}"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>${siteEsc(title)}</title><meta name="description" content="${siteEsc(desc)}"><meta name="theme-color" content="#060a14">
<meta property="og:title" content="${siteEsc(title)}"><meta property="og:description" content="${siteEsc(desc)}"><meta property="og:type" content="website">
<link rel="icon" href="/favicon.svg" type="image/svg+xml">${others}<style>${SITE_CSS}</style></head><body>${body}
<script>document.querySelectorAll('.lang a').forEach(a=>a.addEventListener('click',()=>{document.cookie='lang='+a.dataset.l+';path=/;max-age=31536000;samesite=lax'}));${script || ""}</script></body></html>`,
    { headers: { "content-type": "text/html; charset=utf-8", "cache-control": "public, max-age=300", "content-language": lang } });
}
const siteLangSw = (lang, path) => `<div class="lang" role="group" aria-label="Language">${SITE_LANGS.map(l => `<a href="${path}?lang=${l}" data-l="${l}" hreflang="${l}"${l === lang ? ' aria-current="true"' : ""}>${l}</a>`).join("")}</div>`;
const siteFoot = (t, lang) => `<footer><div class="wrap"><div>© 2026 <a href="/?lang=${lang}">${t.by}</a>. ${t.foot}</div><nav>${SITE_LINKS.tg ? `<a href="${SITE_LINKS.tg}" rel="noopener">Telegram</a>` : ""}${SITE_LINKS.discord ? `<a href="${SITE_LINKS.discord}" rel="noopener">Discord</a>` : ""}${SITE_LINKS.mail ? `<a href="mailto:${SITE_LINKS.mail}">${SITE_LINKS.mail}</a>` : ""}</nav></div></footer>`;
const siteSize = b => b ? (b / 1048576).toFixed(1).replace(".", ",") + (b >= 1048576 ? " МБ" : " MB") : "";

async function siteLockstep(req, env, url, lang) {
  const t = ST[lang];
  const lv = await latestVer();
  const ver = lv ? lv.v : "";
  let size = 0;
  if (env.REL && ver) { try { const h = await env.REL.head(`Lockstep-Setup_v${ver}.exe`); if (h) size = h.size; } catch {} }
  const sz = size ? (lang === "ru" ? (size / 1048576).toFixed(1).replace(".", ",") + " МБ" : (size / 1048576).toFixed(1) + " MB") : (lang === "ru" ? "1,1 МБ" : "1.1 MB");
  const vn = s => s.split(".").reduce((a, x, i) => a + (parseInt(x) || 0) * [1e6, 1e3, 1][i], 0);
  const log = CHANGELOG.filter(c => !ver || vn(c.v) <= vn(ver));
  const fmtD = d => new Date(d + "T12:00:00Z").toLocaleDateString(lang === "ru" ? "ru-RU" : lang === "de" ? "de-DE" : "en-GB", { day: "numeric", month: "long", year: "numeric" });
  const P = "/lockstep";
  const body = `<div class="sky"><i></i><i></i><i></i></div>
<header class="top"><div class="wrap bar"><a class="brand" href="${P}?lang=${lang}">${siteLogo(38, "h")}LOCKSTEP</a>
<nav class="nav"><a href="#features">${t.nav[0]}</a><a href="#changes">${t.nav[1]}</a><a href="#support">${t.nav[2]}</a></nav>
${siteLangSw(lang, P)}<a class="btn prime small" href="/download">${t.dl}</a></div></header>
<main>
<div class="wrap hero">
 <div><h1>${t.h1}</h1><p class="lead">${t.lead}</p>
  <div class="cta"><a class="btn prime" href="/download"><svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round"><path d="M12 4v11M7 10l5 5 5-5M5 20h14"/></svg>${t.dlBtn}</a></div>
  <div class="meta">${ver ? t.dlMeta(ver, sz) : ""}</div></div>
 <div class="instr"><div class="ov" id="ov"><div class="hd"><div>LOCKSTEP<small>by horr1zzon</small></div>${siteLogo(26, "o")}</div>
  <div class="dig" id="dg"><span id="ds">--</span><span class="t" id="dt">.-</span></div><div class="trk" id="tr"><b id="tb"></b></div>
  <div class="ovf"><span class="pill" id="pl">${t.ntp}</span><span id="st">${t.startAt}30</span></div></div>
  <p class="cap">${t.demoCap}</p></div>
</div>
<section id="how"><div class="wrap"><h2>${t.howH}</h2><div class="how">${t.how.map((h, i) => `<div><b>${i + 1}</b><h3>${h[0]}</h3><p>${h[1]}</p></div>`).join("")}</div></div></section>
<section id="features"><div class="wrap"><h2>${t.fH}</h2>
 <div class="feat"><div><h3>${t.f[0][0]}</h3><p>${t.f[0][1]}</p></div><div class="vis"><div class="fr"><div class="h">${t.fr.head}</div>
  <div class="row same" style="--r:#e9b949"><div class="av" style="background:#8fb6ff">A</div><div><div class="n">Andrew</div><div class="s">${t.fr.same}</div></div><div class="hp"><i><b style="width:78%;background:#f2f4f8"></b></i><i><b style="width:60%;background:#4aa3ff"></b></i></div></div>
  <div class="row" style="--r:#3ddc84"><div class="av" style="background:#9be3b8">K</div><div><div class="n">kirill_k</div><div class="s">${t.fr.raid}</div></div></div>
  <div class="row" style="--r:#4da3ff"><div class="av" style="background:#c7b0ff">V</div><div><div class="n">Vlad</div><div class="s">${t.fr.sper}</div></div></div>
  <div class="row" style="--r:#5d6a82;opacity:.7"><div class="av" style="background:#6d7890">S</div><div><div class="n">Saltymoth</div><div class="s">${t.fr.off}</div></div></div></div></div></div>
 <div class="feat flip"><div><h3>${t.f[1][0]}</h3><p>${t.f[1][1]}</p></div><div class="vis"><div class="gw"><div class="chat">
  <div class="m"><b class="l">horr1zzon</b>${t.gr.m1}</div><div class="m"><b>Andrew</b>${t.gr.m2}<br><span class="re">👍 2</span></div><div class="m"><b class="l">horr1zzon</b>${t.gr.m3}</div></div>
  <div class="mem"><div class="ok">horr1zzon</div><div class="ok">Andrew</div><div class="ok">kirill_k</div><div>Vlad</div><p>${t.gr.ready}</p></div></div></div></div>
 <div class="feat"><div><h3>${t.f[2][0]}</h3><p>${t.f[2][1]}</p></div><div class="vis cdv"><div class="ov" style="max-width:360px;margin:0"><div class="hd"><div>${t.cd.label}</div></div>
  <div class="dig" id="cd"><span id="cds">10</span><span class="t" id="cdt">.0</span></div><div class="trk" id="ct"><b id="cb" style="width:100%"></b></div></div></div></div>
 <div class="feat flip"><div><h3>${t.f[3][0]}</h3><p>${t.f[3][1]}</p></div><div class="vis"><div style="width:100%;max-width:380px">
  <div class="sw"><i style="background:#4da3ff"></i><i style="background:#3ddc84"></i><i style="background:#ffc42e"></i><i style="background:#ff5d6c"></i><i style="background:#c7b0ff"></i><i style="background:#eaf0fa"></i></div>
  <div class="code"><span>${t.lookCode}</span>ARCSYNC1:I3NlYwkwCmRpZ2l0cwkJQmFobnNjaHJpZnQJMTEwCTEJMAkjNGRhM2ZmCmJhcgkJCTEwMAkwCTAJIzNkZGM4NAo=</div></div></div></div>
</div></section>
<section id="changes"><div class="wrap"><h2>${t.chH}</h2><div class="log" id="log">${log.map((c, i) => { const x = c[lang] || c.ru;
  return `<article class="ver${i > 2 ? " more" : ""}"><h3>${c.v}<time datetime="${c.d}">${fmtD(c.d)}</time></h3>${x.n ? `<h4>${t.chNew}</h4><ul>${x.n.map(s => `<li>${siteEsc(s)}</li>`).join("")}</ul>` : ""}${x.f ? `<h4>${t.chFix}</h4><ul>${x.f.map(s => `<li>${siteEsc(s)}</li>`).join("")}</ul>` : ""}</article>`; }).join("")}</div>
 ${log.length > 3 ? `<button class="btn ghost small" id="more" type="button" aria-expanded="false">${t.chAll}</button>` : ""}</div></section>
<section id="support"><div class="wrap"><div class="sup"><h2>${t.supH}</h2><p>${t.sup}</p><div class="cta">
 ${SITE_LINKS.donate ? `<a class="btn gold" href="${SITE_LINKS.donate}" rel="noopener">${t.supBtn}</a>` : ""}
 ${SITE_LINKS.tg ? `<a class="btn ghost" href="${SITE_LINKS.tg}" rel="noopener">${t.supTg}</a>` : ""}${SITE_LINKS.discord ? `<a class="btn ghost" href="${SITE_LINKS.discord}" rel="noopener">${t.supDs}</a>` : ""}
 <a class="btn prime" href="/download">${t.dlBtn}</a></div></div></div></section>
</main>${siteFoot(t, lang)}`;
  // живой таймер по времени сервера (поправка на часы устройства); секунда старта - ближайшая :00/:30 впереди
  const script = `(function(){var skew=${Date.now()}-Date.now(),T=${JSON.stringify({ tip: "", go: t.demoGo, at: t.startAt })};
var ds=document.getElementById('ds'),dt=document.getElementById('dt'),dg=document.getElementById('dg'),tb=document.getElementById('tb'),tr=document.getElementById('tr'),st=document.getElementById('st');
var cds=document.getElementById('cds'),cdt=document.getElementById('cdt'),cd=document.getElementById('cd'),cb=document.getElementById('cb'),ct=document.getElementById('ct');
var red=matchMedia('(prefers-reduced-motion: reduce)').matches;
function tick(){var now=Date.now()+skew,s=(now/1000)%60,sec=Math.floor(s),ten=Math.floor((s-sec)*10),target=s<30?30:0;
 var left=(target-s+60)%60;ds.textContent=(sec<10?'0':'')+sec;dt.textContent='.'+ten;st.textContent=T.at+(target<10?'0':'')+target;
 var w=left<=5&&left>0.0001,g=sec===target%60;dg.className='dig'+(g?' go':w?' warn':'');tr.className='trk'+(g?' go':w?' warn':'');tb.style.width=(s/60*100)+'%';
 var c=(now/1000)%14,r=Math.max(0,10-c);var rs=Math.floor(r),rt=Math.floor((r-rs)*10);
 cds.textContent=r<=0?'00':(rs<10?'0':'')+rs;cdt.textContent='.'+(r<=0?0:rt);cd.className='dig'+(r<=0?' go':r<=5?' warn':'');ct.className='trk'+(r<=0?' go':r<=5?' warn':'');cb.style.width=(r/10*100)+'%';}
tick();setInterval(tick,red?1000:50);
var mb=document.getElementById('more');if(mb)mb.addEventListener('click',function(){var l=document.getElementById('log'),o=l.classList.toggle('all');mb.setAttribute('aria-expanded',o);mb.textContent=o?${JSON.stringify(t.chLess)}:${JSON.stringify(t.chAll)};});})();`;
  return sitePage(lang, url, t.title, t.desc, body, script);
}

function siteStudio(req, env, url, lang) {
  const t = ST[lang];
  const body = `<div class="sky"><i></i><i></i><i></i></div>
<header class="top"><div class="wrap bar"><a class="brand" href="/?lang=${lang}">CADENTA</a><div style="margin-left:auto"></div>${siteLangSw(lang, "/")}</div></header>
<main><div class="wrap studio"><h1>${t.by}</h1><p class="lead">${t.studioLead}</p>
<a class="prod" href="/lockstep?lang=${lang}">${siteLogo(72, "s")}<div><h2>Lockstep</h2><p>${t.studioLs}</p></div><span class="btn ghost small">${t.studioOpen}</span></a></div></main>${siteFoot(t, lang)}`;
  return sitePage(lang, url, t.by, t.studioLead, body, "");
}

// скачивание: /download - последняя версия, /download/2.7.3 - конкретная. Файл - из R2, если нет - забрать с GitHub и положить в R2.
async function siteDownload(req, env, url, ctx) {
  const m = url.pathname.match(/^\/(?:lockstep\/)?download(?:\/(\d+\.\d+\.\d+))?\/?$/);
  let ver = m && m[1];
  if (!ver) { const lv = await latestVer(); if (!lv) return new Response("Версия недоступна, попробуйте позже", { status: 503 }); ver = lv.v; }
  const name = `Lockstep-Setup_v${ver}.exe`;
  const hdr = (size) => ({ "content-type": "application/vnd.microsoft.portable-executable", "content-disposition": `attachment; filename="${name}"`,
    "cache-control": "public, max-age=3600", ...(size ? { "content-length": String(size) } : {}) });
  if (env.REL) {
    try { const o = await env.REL.get(name); if (o) return new Response(o.body, { headers: hdr(o.size) }); } catch {}
  }
  const src = `https://raw.githubusercontent.com/horr1zzon/lockstep_prod_releases/main/releases/${name}`;
  const r = await fetch(src);
  if (!r.ok) {
    const arch = await fetch(`https://raw.githubusercontent.com/horr1zzon/lockstep_prod_releases/main/archive/${name}`).catch(() => null);
    if (!arch || !arch.ok) return new Response("Такой версии нет", { status: 404 });
    return new Response(arch.body, { headers: hdr(0) });
  }
  if (env.REL && ctx) {  // копия себе: дальше файл отдается из R2 со своего домена
    const [a, b] = r.body.tee();
    const len = +r.headers.get("content-length") || 0;
    ctx.waitUntil(new Response(b).arrayBuffer().then(buf => (!len || buf.byteLength === len) ? env.REL.put(name, buf, { httpMetadata: { contentType: "application/vnd.microsoft.portable-executable" } }) : null).catch(() => {}));
    return new Response(a, { headers: hdr(len) });
  }
  return new Response(r.body, { headers: hdr(+r.headers.get("content-length") || 0) });
}

async function siteHandle(req, env, url, ctx) {
  const host = url.hostname.toLowerCase();
  const isSite = SITE_HOSTS.includes(host);
  const p = url.pathname.replace(/\/+$/, "") || "/";
  if (/^\/(lockstep\/)?download(\/\d+\.\d+\.\d+)?$/.test(p)) return siteDownload(req, env, url, ctx);
  if (p === "/favicon.svg") return new Response(siteLogo(64, "f").replace('<svg ', '<svg xmlns="http://www.w3.org/2000/svg" '), { headers: { "content-type": "image/svg+xml", "cache-control": "public, max-age=86400" } });
  if (p === "/lockstep/latest.json") { const lv = await latestVer(); return new Response(JSON.stringify(lv ? { version: lv.v, url: `${url.origin}/download/${lv.v}` } : {}), { headers: { "content-type": "application/json", "cache-control": "public, max-age=60" } }); }
  const lang = siteLang(req, url);
  if (p === "/lockstep" || (isSite && p === "/" && host.startsWith("lockstep."))) return siteLockstep(req, env, url, lang);
  if (isSite && p === "/") return siteStudio(req, env, url, lang);
  return null;
}

export default {
  async fetch(req, env, ctx) {
    const url = new URL(req.url);
    try {
      if (SITE_HOSTS.includes(url.hostname.toLowerCase()) || /^\/(lockstep|download|favicon\.svg)/.test(url.pathname)) {
        const r = await siteHandle(req, env, url, ctx);
        if (r) return r;
      }
      if (url.pathname.startsWith("/a/")) return await handleAccounts(req, env, url);
      if (url.pathname === "/stats" || url.pathname.startsWith("/stats/")) {
        req.adm = await admAuth(req, env);
        if (url.pathname === "/stats/login") return await handleLogin(req, env);
        if (url.pathname === "/stats/logout") return await handleLogout(req, env);
        if (!req.adm) {
          if (url.searchParams.has("key")) await alog(env.DB, req, "badkey", url.pathname, "старая ссылка с ключом", 10 * 60000);
          if (req.method === "GET" && !url.searchParams.has("frag")) return Response.redirect(url.origin + "/stats/login" + (url.searchParams.has("key") ? "?key=" + encodeURIComponent(url.searchParams.get("key")) : ""), 302);
          return new Response("Войди заново", { status: 401 });
        }
        if (req.method === "POST" && (req.headers.get("origin") || url.origin) !== url.origin) return new Response("bad origin", { status: 403 });
        if (url.searchParams.has("key")) return Response.redirect(url.origin + url.pathname, 302);  // убрать старый ключ из адреса
        if (url.pathname === "/stats/me") return await handleMe(req, env);
        const rt = ADM_ROUTES.find(([m, pth]) => m === req.method && pth === url.pathname);
        if (rt && !can(req, rt[2])) {
          if (req.method === "GET" && url.pathname === "/stats") return Response.redirect(url.origin + admHome(req.adm), 302);
          await alog(env.DB, req, "denied", url.pathname, "нет права: " + (ADM_PERMS.find(p => p[0] === rt[2]) || [0, rt[2]])[1]);
          return req.method === "GET" && !url.searchParams.has("frag") ? page("Lockstep - нет доступа", `<div class="p empty">У твоей роли нет доступа к этому разделу.</div>`, { adm: req.adm }) : new Response("Нет доступа", { status: 403 });
        }
      }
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
      if (req.method === "POST" && url.pathname === "/stats/badge") return await handleBadge(req, env);
      if (req.method === "GET" && url.pathname === "/stats/acc") return await handleAccAdmin(req, env, url);
      if (req.method === "GET" && url.pathname === "/stats/bans") return await handleBansPage(req, env);
      if (req.method === "GET" && url.pathname === "/stats/admins") return await handleAdminsPage(req, env);
      if (req.method === "POST" && url.pathname === "/stats/admins") return await handleAdminsPost(req, env);
      if (req.method === "GET" && url.pathname === "/stats/raids") return await handleRaids(req, env);
      if (req.method === "GET" && url.pathname === "/stats/log") return await handleLogPage(req, env);
      if (req.method === "POST" && url.pathname === "/stats/log") return await handleLogPost(req, env);
    } catch (e) {
      return new Response("error: " + String(e && e.message || e).slice(0, 300), { status: 500 });
    }
    return new Response("Lockstep", { status: 200 });
  },
};
