// Arc Sync - сервер статистики (Cloudflare Worker + D1).
// POST /e  {"id":"<32 hex>","d":"<32 hex>","e":"install|start|update|uninstall|profile","v":"2.3.2","l":"ru|en","n":"имя","k":"ник"}
//   id - номер установки (новый после переустановки), d - номер компьютера (постоянный).
// GET  /stats?key=<ADMIN_KEY>          - панель: одна строка на пользователя (компьютер)
// GET  /stats/u?key=<ADMIN_KEY>&u=<id> - страница пользователя: установки и журнал событий
// Хранится: номера установки и компьютера, даты, версия, язык, страна (из Cloudflare), имя и никнейм -
// если человек сам их указал. IP не сохраняется.

const EVENTS = new Set(["install", "start", "update", "uninstall", "profile"]);
const EV_RU = { install: "установил", start: "запуск", update: "обновился", uninstall: "удалил", profile: "изменил имя/ник" };
const DAY = 86400000;
const SOUNDS = ["Мягкий", "Колокольчик", "Маримба", "Кристалл", "Капля", "Сканер", "Трофей", "Щелчок", "8-бит"];
const HEX = /^[0-9a-f]{32}$/;
const FB_CATS = ["Предложение по улучшению", "Ошибка в работе программы", "Вопрос", "Внешний вид и интерфейс", "Звуки и уведомления", "Другое"];

// Схема базы проверяется один раз на экземпляр воркера, а не на каждый запрос (лимиты бесплатного тарифа).
const COLS = { device: "TEXT", cpu: "TEXT", gpu: "TEXT", ram: "INTEGER", os: "TEXT", res: "TEXT", hz: "INTEGER", mon: "INTEGER",
               sl: "TEXT", tz: "TEXT", ntp: "INTEGER", cfg: "TEXT" };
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
  ]);
  // добавить только недостающие колонки (старые базы)
  const have = new Set(((await db.prepare(`PRAGMA table_info(installs)`).all()).results || []).map(c => c.name));
  const add = Object.entries(COLS).filter(([c]) => !have.has(c)).map(([c, t]) => db.prepare(`ALTER TABLE installs ADD COLUMN ${c} ${t}`));
  if (add.length) await db.batch(add);
  schemaReady = true;
}

function dayOf(ts) { return new Date(ts).toISOString().slice(0, 10); }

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
  const country = (req.cf && req.cf.country) || "??";
  const uid = dev || id;  // пользователь = компьютер; у старых версий программы - установка
  const db = env.DB;
  await ensureSchema(db);
  const st = [];
  if (ev === "uninstall") {
    st.push(db.prepare(`UPDATE installs SET uninstalled_at = ?1, last_seen = ?1 WHERE id = ?2`).bind(now, id));
  } else {
    st.push(db.prepare(`INSERT INTO installs (id, first_seen, last_seen, version, lang, country, starts, uninstalled_at, name, nick, device,
          cpu, gpu, ram, os, res, hz, mon, sl, tz, ntp, cfg)
        VALUES (?1, ?2, ?2, ?3, ?4, ?5, ?6, NULL, ?7, ?8, ?9, ?10, ?11, ?12, ?13, ?14, ?15, ?16, ?17, ?18, ?19, ?20)
        ON CONFLICT(id) DO UPDATE SET last_seen = ?2, version = ?3, lang = ?4, country = ?5,
          starts = starts + ?6, uninstalled_at = NULL, name = ?7, nick = ?8, device = COALESCE(?9, device),
          cpu = COALESCE(?10, cpu), gpu = COALESCE(?11, gpu), ram = COALESCE(?12, ram), os = COALESCE(?13, os),
          res = COALESCE(?14, res), hz = COALESCE(?15, hz), mon = COALESCE(?16, mon), sl = COALESCE(?17, sl),
          tz = COALESCE(?18, tz), ntp = COALESCE(?19, ntp), cfg = COALESCE(?20, cfg)`)
      .bind(id, now, v, l, country, ev === "start" ? 1 : 0, name, nick, dev,
            hw.cpu, hw.gpu, hw.ram, hw.os, hw.res, hw.hz, hw.mon, hw.sl, hw.tz, hw.ntp, cfg));
    if (ev === "start") st.push(db.prepare(`INSERT OR IGNORE INTO daily (day, id) VALUES (?1, ?2)`).bind(day, uid));
  }
  st.push(db.prepare(`INSERT INTO events (day, ev, n) VALUES (?1, ?2, 1) ON CONFLICT(day, ev) DO UPDATE SET n = n + 1`).bind(day, ev));
  st.push(db.prepare(`INSERT INTO log (ts, uid, install, ev, version, country) VALUES (?1, ?2, ?3, ?4, ?5, ?6)`)
    .bind(now, uid, id, ev, v, country));
  await db.batch(st);
  return new Response(null, { status: 204 });
}

function esc(s) { return String(s).replace(/[&<>"]/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" }[c])); }
const fmt = ts => ts ? new Date(ts).toLocaleString("ru-RU", { timeZone: "Asia/Almaty", day: "2-digit", month: "2-digit", year: "2-digit", hour: "2-digit", minute: "2-digit" }) : "-";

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
      for (const f of ["cpu", "gpu", "ram", "os", "res", "hz", "mon", "sl", "tz", "ntp"]) if (r[f] != null) u[f] = r[f];
      if (r.cfg) { try { u.cfg = JSON.parse(r.cfg); } catch (e) { /* */ } }
    }
  }
  for (const u of m.values()) {
    u.active = u.installs.some(r => !r.uninstalled_at);
    u.removedAt = u.active ? null : Math.max(...u.installs.map(r => r.uninstalled_at || 0));
    u.status = u.active ? (now - u.last < 30 * DAY ? "активен" : "неактивен") : "удалил " + fmt(u.removedAt);
  }
  return [...m.values()].sort((a, b) => (b.active - a.active) || (b.last - a.last));
}

const CSS = `body{margin:0;background:#0d1118;color:#e9eef7;font:15px/1.45 system-ui,Segoe UI,sans-serif}
.w{max-width:1000px;margin:0 auto;padding:28px 20px}h1{font-size:22px;margin:0 0 4px}.sub{color:#8a93a6;margin-bottom:22px}
a{color:#7fb2ff;text-decoration:none}a:hover{text-decoration:underline}
.g{display:grid;grid-template-columns:repeat(auto-fit,minmax(170px,1fr));gap:12px;margin-bottom:16px}
.c,.p{background:#151b26;border:1px solid #232c3b;border-radius:14px;padding:16px}.t{color:#8a93a6;font-size:13px}
.v{font-size:30px;font-weight:700;margin:2px 0}.s{color:#6f7a8f;font-size:12.5px}
.p h3{margin:0 0 10px;font-size:15px}.r{display:grid;grid-template-columns:minmax(70px,46%) 1fr 36px;align-items:center;gap:10px;margin:6px 0}
.r span{overflow:hidden;text-overflow:ellipsis;white-space:nowrap;font-size:13.5px}.r i{height:8px;border-radius:4px;background:#4c9aff}.r b{text-align:right}.two{display:grid;grid-template-columns:repeat(auto-fit,minmax(280px,1fr));gap:12px}
.ch{display:flex;align-items:flex-end;gap:4px;height:170px;margin-top:8px}.b{flex:1;display:flex;flex-direction:column;justify-content:flex-end;height:100%;align-items:center}
.b i{width:100%;background:linear-gradient(#5ee08a,#2f8f5a);border-radius:4px 4px 0 0;min-height:2px}.b span{font-size:10px;color:#6f7a8f;margin-top:4px}
table{border-collapse:collapse;width:100%;font-size:13.5px}th,td{text-align:left;padding:8px 10px;border-bottom:1px solid #232c3b;white-space:nowrap}
th{color:#8a93a6;font-weight:600}tr.off td{color:#6f7a8f}tr.lnk{cursor:pointer}tr.lnk:hover td{background:#1b2331}
.tag{display:inline-block;padding:1px 8px;border-radius:9px;font-size:12px;background:#232c3b}.tag.install{background:#1d3b2a;color:#7be3a3}
.fb{background:#151b26;border:1px solid #232c3b;border-radius:14px;padding:14px 16px;margin-bottom:10px}
.fbh{display:flex;flex-wrap:wrap;gap:8px 12px;align-items:center;margin-bottom:8px}.fbb{color:#cfd6e3;white-space:normal;line-height:1.5}
.flt{display:flex;flex-wrap:wrap;gap:8px;margin-bottom:14px}.flt a{background:#151b26;border:1px solid #232c3b;border-radius:16px;padding:4px 12px;font-size:13px}
.flt a.on{background:#24406b;border-color:#4c9aff;color:#fff}.tag.cat0{background:#1d3b2a;color:#7be3a3}.tag.cat1{background:#3b1d22;color:#ff9aa2}
.tag.cat2{background:#1d2a3b;color:#8fc0ff}.tag.cat3{background:#2f2640;color:#cdb4ff}.tag.cat4{background:#3b331d;color:#ffd47a}
.tag.uninstall{background:#3b1d22;color:#ff9aa2}.tag.update{background:#1d2a3b;color:#8fc0ff}.tag.profile{background:#2f2640;color:#cdb4ff}`;

function page(title, body) {
  return new Response(`<!doctype html><html lang="ru"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>${esc(title)}</title><style>${CSS}</style></head><body><div class="w">${body}</div></body></html>`,
    { headers: { "content-type": "text/html; charset=utf-8", "cache-control": "no-store" } });
}

const card = (t, v, s) => `<div class="c"><div class="t">${t}</div><div class="v">${v}</div><div class="s">${s}</div></div>`;

async function handleStats(req, env) {
  const url = new URL(req.url), key = url.searchParams.get("key");
  if (!env.ADMIN_KEY || key !== env.ADMIN_KEY) return new Response("Not found", { status: 404 });
  const db = env.DB;
  await ensureSchema(db);
  const now = Date.now();
  const one = async (sql, ...a) => (await db.prepare(sql).bind(...a).first()) || {};
  const all = async (sql, ...a) => (await db.prepare(sql).bind(...a).all()).results || [];
  const rows = await all(`SELECT * FROM installs`);
  const users = groupUsers(rows, now);
  const active = users.filter(u => u.active);
  const removed = users.length - active.length;
  // активность - по реальным людям: id в daily (установка или компьютер) переводим в пользователя
  const keys = userKeys(rows);
  const dl = await all(`SELECT day, id FROM daily WHERE day >= ?1`, dayOf(now - 29 * DAY));
  const uniq = (fromDay) => new Set(dl.filter(r => r.day >= fromDay).map(r => keys.get(r.id) || r.id)).size;
  const d1 = uniq(dayOf(now)), d7 = uniq(dayOf(now - 6 * DAY)), d30 = uniq(dayOf(now - 29 * DAY));
  const count = f => Object.entries(active.reduce((a, u) => (a[f(u)] = (a[f(u)] || 0) + 1, a), {}))
    .map(([k, n]) => ({ k, n })).sort((a, b) => b.n - a.n);
  const from = dayOf(now - 29 * DAY);
  const actSets = {};
  for (const r of dl) (actSets[r.day] ||= new Set()).add(keys.get(r.id) || r.id);
  const act = Object.fromEntries(Object.entries(actSets).map(([d, set]) => [d, set.size]));
  const evs = {};
  for (const r of await all(`SELECT day, ev, n FROM events WHERE day >= ?1`, from)) (evs[r.day] ||= {})[r.ev] = r.n;
  const days = [];
  for (let i = 29; i >= 0; i--) days.push(dayOf(now - i * DAY));
  const maxA = Math.max(1, ...days.map(d => act[d] || 0));

  const list = (title, rs, name = k => k) => {
    const m = Math.max(1, ...rs.map(r => r.n));
    return `<div class="p"><h3>${title}</h3>${rs.length ? rs.slice(0, 15).map(r =>
      `<div class="r"><span>${esc(name(r.k))}</span><i style="width:${(r.n / m) * 100}%"></i><b>${r.n}</b></div>`).join("") : '<div class="s">пока нет данных</div>'}</div>`;
  };
  const bars = days.map(d => {
    const a = act[d] || 0, e = evs[d] || {};
    return `<div class="b" title="${d}: активных ${a}, установок ${e.install || 0}, удалений ${e.uninstall || 0}">
      <i style="height:${(a / maxA) * 100}%"></i><span>${d.slice(8)}</span></div>`;
  }).join("");
  const fbTotal = (await one(`SELECT COUNT(*) n FROM feedback`)).n || 0;
  const fbWeek = (await one(`SELECT COUNT(*) n FROM feedback WHERE ts > ?1`, now - 7 * DAY)).n || 0;
  const fbLast = await all(`SELECT * FROM feedback ORDER BY ts DESC LIMIT 3`);
  const k = encodeURIComponent(key);
  const table = users.map(u => `<tr class="lnk ${u.active ? "" : "off"}" onclick="location.href='/stats/u?key=${k}&u=${u.uid}'">
<td><a href="/stats/u?key=${k}&u=${u.uid}">${esc(u.nick || "-")}</a></td><td>${esc(u.name || "-")}</td><td>${esc(u.version || "")}</td>
<td>${esc(u.country || "")}</td><td>${fmt(u.first)}</td><td>${fmt(u.last)}</td><td>${u.installs.length}</td><td>${u.starts}</td><td>${u.status}</td></tr>`).join("");

  return page("Arc Sync - статистика", `<h1>Arc Sync - статистика</h1>
<div class="sub">Обновлено: ${fmt(now)}. Пользователь = компьютер: переустановка на том же ПК не создает новую строку.</div>
<div class="g">${card("Пользуются сейчас", active.length, "пользователей, программа установлена")}
${card("Всего пользователей", users.length, "за все время")}${card("Удалили", removed, users.length ? Math.round(removed / users.length * 100) + "% от всех" : "-")}
${card("Активны сегодня", d1, "запускали программу")}${card("За 7 дней", d7, "уникальных пользователей")}${card("За 30 дней", d30, "уникальных пользователей")}</div>
<div class="p" style="margin-bottom:16px"><h3>Активные пользователи по дням (30 дней)</h3><div class="ch">${bars}</div></div>
<div class="p" style="margin-bottom:16px"><h3>Обратная связь: ${fbTotal} сообщений, за 7 дней - ${fbWeek} · <a href="/stats/fb?key=${k}">открыть все</a></h3>
${fbLast.length ? fbLast.map(f => fbItem(f, k)).join("") : '<div class="s">сообщений пока нет</div>'}</div>
<div class="two">${list("Версии", count(u => u.version))}${list("Страны", count(u => u.country))}${list("Язык программы", count(u => u.lang), x => x === "en" ? "English" : "Русский")}</div>
<h2 style="font-size:17px;margin:22px 0 10px">Железо (у тех, кто пользуется сейчас)</h2>
<div class="two">${list("Видеокарты", count(u => u.gpu || "нет данных"))}${list("Процессоры", count(u => u.cpu || "нет данных"))}
${list("Оперативная память", count(u => u.ram ? u.ram + " ГБ" : "нет данных"))}${list("Windows", count(u => u.os || "нет данных"))}
${list("Разрешение экрана", count(u => u.res || "нет данных"))}${list("Частота экрана", count(u => u.hz ? u.hz + " Гц" : "нет данных"))}
${list("Часовой пояс", count(u => u.tz || "нет данных"))}${list("Язык Windows", count(u => u.sl || "нет данных"))}
${list("Точность синхронизации", count(u => u.ntp == null ? "нет данных" : u.ntp < 0 ? "нет NTP" : u.ntp <= 20 ? "до 20 мс" : u.ntp <= 50 ? "20-50 мс" : "больше 50 мс"))}</div>
<h2 style="font-size:17px;margin:22px 0 10px">Какие настройки используют</h2>
<div class="two">${list("Звуковой отсчет", count(u => !u.cfg ? "нет данных" : u.cfg.snd ? "включен" : "выключен"))}
${list("Звук", count(u => !u.cfg ? "нет данных" : SOUNDS[u.cfg.sty] || "?"))}
${list("Секунда старта", count(u => !u.cfg ? "нет данных" : ":" + String(u.cfg.tgt).padStart(2, "0")))}
${list("Тема", count(u => !u.cfg ? "нет данных" : u.cfg.thm ? "светлая" : "темная"))}
${list("Компактный режим", count(u => !u.cfg ? "нет данных" : u.cfg.cmp ? "включен" : "выключен"))}
${list("Только поверх игры", count(u => !u.cfg ? "нет данных" : u.cfg.game ? "включено" : "выключено"))}</div>
<div class="p" style="margin-top:16px;overflow-x:auto"><h3>Пользователи - нажмите на строку, чтобы открыть историю</h3>
<table><tr><th>Никнейм</th><th>Имя</th><th>Версия</th><th>Страна</th><th>Впервые</th><th>Последний раз</th><th>Установок</th><th>Запусков</th><th>Статус</th></tr>
${table || '<tr><td colspan="9" class="s">пока нет данных</td></tr>'}</table></div>`);
}

async function handleUser(req, env) {
  const url = new URL(req.url), key = url.searchParams.get("key"), uid = String(url.searchParams.get("u") || "");
  if (!env.ADMIN_KEY || key !== env.ADMIN_KEY) return new Response("Not found", { status: 404 });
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
  const ufb = (await db.prepare(`SELECT * FROM feedback WHERE uid = ?1 OR install IN (${marks}) ORDER BY ts DESC LIMIT 50`)
    .bind(uid, ...ids).all()).results || [];
  const title = u.nick || u.name || "Пользователь";
  return page(`Arc Sync - ${title}`, `<div class="sub"><a href="/stats?key=${k}">← ко всем пользователям</a></div>
<h1>${esc(title)}${u.name && u.nick ? ` <span class="s" style="font-size:16px">${esc(u.name)}</span>` : ""}</h1>
<div class="sub">${u.status} · версия ${esc(u.version || "-")} · ${esc(u.country || "")} · ${u.lang === "en" ? "English" : "Русский"}</div>
<div class="g">${card("Впервые", `<span style="font-size:20px">${fmt(u.first)}</span>`, "первая установка")}${card("Последний раз", `<span style="font-size:20px">${fmt(u.last)}</span>`, "последнее событие")}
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
<div class="p" style="margin-bottom:16px;overflow-x:auto"><h3>Установки</h3><table><tr><th>#</th><th>Установил</th><th>Удалил</th><th>Версия</th><th>Запусков</th><th>Статус</th></tr>${inst}</table></div>
${ufb.length ? `<div style="margin-bottom:16px"><h3 style="font-size:15px">Обратная связь от пользователя</h3>${ufb.map(f => fbItem(f, k)).join("")}</div>` : ""}
<div class="p" style="overflow-x:auto"><h3>Журнал событий (последние 500)</h3><table><tr><th>Время</th><th>Событие</th><th>Версия</th><th>Страна</th></tr>
${lg || '<tr><td colspan="4" class="s">журнал ведется с этой версии сервера - более ранних событий здесь нет</td></tr>'}</table></div>`);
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
  const recent = (await db.prepare(`SELECT COUNT(*) n FROM feedback WHERE uid = ?1 AND ts > ?2`).bind(uid, now - DAY).first()) || {};
  if ((recent.n || 0) >= 10) return new Response("too many", { status: 429 });
  await db.prepare(`INSERT INTO feedback (ts, uid, install, nick, name, cat, subject, body, version, lang, country)
      VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11)`)
    .bind(now, uid, id, nick, name, cat, subject, body, v, l, (req.cf && req.cf.country) || "??").run();
  return new Response(null, { status: 204 });
}

function fbItem(f, k) {
  return `<div class="fb"><div class="fbh"><span class="tag cat${f.cat}">${esc(FB_CATS[f.cat] || "?")}</span>
<b>${esc(f.subject)}</b><span class="s">${fmt(f.ts)} · <a href="/stats/u?key=${k}&u=${esc(f.uid)}">${esc(f.nick)}</a>${f.name ? " (" + esc(f.name) + ")" : ""} · v${esc(f.version)} · ${esc(f.country)}</span></div>
<div class="fbb">${esc(f.body).replace(/\n/g, "<br>")}</div></div>`;
}

async function handleFbPage(req, env) {
  const url = new URL(req.url), key = url.searchParams.get("key");
  if (!env.ADMIN_KEY || key !== env.ADMIN_KEY) return new Response("Not found", { status: 404 });
  const db = env.DB;
  await ensureSchema(db);
  const cat = url.searchParams.get("c");
  const rows = (cat !== null && /^[0-9]$/.test(cat)
    ? await db.prepare(`SELECT * FROM feedback WHERE cat = ?1 ORDER BY ts DESC LIMIT 300`).bind(Number(cat)).all()
    : await db.prepare(`SELECT * FROM feedback ORDER BY ts DESC LIMIT 300`).all()).results || [];
  const counts = (await db.prepare(`SELECT cat, COUNT(*) n FROM feedback GROUP BY cat`).all()).results || [];
  const cn = Object.fromEntries(counts.map(r => [r.cat, r.n]));
  const k = encodeURIComponent(key);
  const total = counts.reduce((a, r) => a + r.n, 0);
  const filt = `<div class="flt"><a class="${cat === null ? "on" : ""}" href="/stats/fb?key=${k}">Все (${total})</a>` +
    FB_CATS.map((c, i) => `<a class="${cat === String(i) ? "on" : ""}" href="/stats/fb?key=${k}&c=${i}">${c} (${cn[i] || 0})</a>`).join("") + "</div>";
  return page("Arc Sync - обратная связь", `<div class="sub"><a href="/stats?key=${k}">← к статистике</a></div>
<h1>Обратная связь</h1><div class="sub">Сообщения из программы, новые сверху.</div>${filt}
${rows.length ? rows.map(f => fbItem(f, k)).join("") : '<div class="p s">сообщений пока нет</div>'}`);
}

export default {
  async fetch(req, env) {
    const url = new URL(req.url);
    try {
      if (req.method === "POST" && url.pathname === "/e") return await handleEvent(req, env);
      if (req.method === "GET" && url.pathname === "/stats") return await handleStats(req, env);
      if (req.method === "GET" && url.pathname === "/stats/u") return await handleUser(req, env);
      if (req.method === "POST" && url.pathname === "/fb") return await handleFeedback(req, env);
      if (req.method === "GET" && url.pathname === "/stats/fb") return await handleFbPage(req, env);
    } catch (e) {
      return new Response("error: " + String(e && e.message || e).slice(0, 300), { status: 500 });
    }
    return new Response("Arc Sync", { status: 200 });
  },
};
