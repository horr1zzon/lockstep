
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
  ]);
  // аватарка из Steam (добавлено позже - для уже созданной таблицы)
  for (const col of ["avatar TEXT", "av_at INTEGER", "idle INTEGER DEFAULT 0"]) {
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
  const url = p === "telegram" ? `https://t.me/${env.TG_BOT_NAME}?start=l_${code}` : `${origin}/a/go?c=${code}`;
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
  if (!pd || Date.now() - pd.created > A_PENDING_MS || pd.status) return accPage("Ссылка устарела", "Начните вход заново в программе Arc Sync.", false);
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
      redirect_uri: cb, scope: "identify", state: code, prompt: "none" });
  } else if (pd.provider === "twitch") {
    to = `https://id.twitch.tv/oauth2/authorize?` + new URLSearchParams({ client_id: env.TWITCH_CLIENT_ID, response_type: "code",
      redirect_uri: cb, scope: "", state: code });
  } else if (pd.provider === "youtube") {
    to = `https://accounts.google.com/o/oauth2/v2/auth?` + new URLSearchParams({ client_id: env.GOOGLE_CLIENT_ID, response_type: "code",
      redirect_uri: cb, scope: "https://www.googleapis.com/auth/youtube.readonly", state: code, prompt: "select_account" });
  } else {
    return accPage("Ошибка", "Этот способ не открывается в браузере.", false);
  }
  return Response.redirect(to, 302);
}

async function aCallback(url, env, db, origin, provider) {
  const code = url.searchParams.get(provider === "steam" ? "c" : "state") || "";
  const pd = /^[0-9a-f]{32}$/.test(code) ? await db.prepare(`SELECT * FROM acc_pending WHERE code = ?1`).bind(code).first() : null;
  if (!pd || pd.provider !== provider || Date.now() - pd.created > A_PENDING_MS || pd.status)
    return accPage("Ссылка устарела", "Начните вход заново в программе Arc Sync.", false);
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
  return accPage(pd.mode === "login" ? "Вход выполнен" : `${A_NAMES[provider]} привязан`, "Можно закрыть эту вкладку и вернуться в Arc Sync.", true);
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
      const err = `Этот ${A_NAMES[provider]} уже привязан к другому аккаунту Arc Sync`;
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
    // новый аккаунт: ник - из имени Steam (если подходит), иначе тот, что введен в программе
    const want = (provider === "steam" && nickFromSteam(name)) || pd.nick || "";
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
const AV_RE = /^https:\/\/(avatars\.steamstatic\.com|avatars\.akamai\.steamstatic\.com|avatars\.cloudflare\.steamstatic\.com|steamcdn-a\.akamaihd\.net)\/[0-9a-zA-Z_./-]{10,200}$/;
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
async function steamName(env, sid) { return (await steamProfile(env, sid)).name; }

// ник из имени Steam: пробелы -> "_", остальное, что не подходит под правила, выбрасываем
function nickFromSteam(name) {
  let n = String(name || "").normalize("NFC").replace(/\s+/g, "_").replace(/[^0-9A-Za-z\u0400-\u04FF_.-]/gu, "");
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

async function aMe(acc, db) {
  return J({ id: acc.id, nick: acc.nick, av: acc.avatar || "", links: await links(db, acc.id) });
}

async function aNick(req, acc, db) {
  const b = await readJson(req);
  const n = clean(b.nick, 32);
  const e = nickError(n);
  if (e) return J({ err: e });
  if (n === acc.nick) return J({ ok: true, nick: n });
  const t = await db.prepare(`SELECT id FROM acc WHERE nick_lc = ?1`).bind(n.toLowerCase()).first();
  if (t && t.id !== acc.id) return J({ err: "Этот никнейм уже занят" });
  await db.prepare(`UPDATE acc SET nick = ?1, nick_lc = ?2 WHERE id = ?3`).bind(n, n.toLowerCase(), acc.id).run();
  return J({ ok: true, nick: n });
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

async function aFriends(req, acc, db) {
  const b = await readJson(req);
  const now = Date.now();
  const act = String(b.act || "");
  if (act === "add") {
    const n = clean(b.nick, 32).toLowerCase();
    if (!n) return J({ err: "Введите никнейм друга" });
    const t = await db.prepare(`SELECT id, nick FROM acc WHERE nick_lc = ?1 AND banned = 0`).bind(n).first();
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

async function aHeartbeat(req, acc, db, env) {
  const b = await readJson(req);
  const now = Date.now();
  const game = b.game ? 1 : 0;
  const idle = b.idle ? 1 : 0;  // нет мыши/клавиатуры/геймпада больше 5 минут
  const raid = /^[0-9a-f]{64}$/.test(String(b.raid || "")) ? b.raid : "";
  const ver = clean(b.v, 16);
  const raidChanged = raid !== (acc.raid || "");
  if (raidChanged || game !== (acc.game || 0) || idle !== (acc.idle || 0) || now - (acc.seen || 0) > A_SEEN_WRITE_MS || ver !== (acc.ver || "")) {
    await db.prepare(`UPDATE acc SET seen = ?1, game = ?2, raid = ?3, raid_at = ?4, ver = ?5, idle = ?6 WHERE id = ?7`)
      .bind(now, game, raid || null, raid ? (raidChanged ? now : acc.raid_at) : null, ver || null, idle, acc.id).run();
  }
  // аватарка из Steam обновляется раз в сутки
  let myAv = acc.avatar || "";
  if (now - (acc.av_at || 0) > 24 * 3600000) {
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
  const rows = ((await db.prepare(`SELECT f.a, f.b, f.status, a.id, a.nick, a.seen, a.game, a.raid, a.raid_at, a.avatar, a.idle FROM acc_friends f
      JOIN acc a ON a.id = CASE WHEN f.a = ?1 THEN f.b ELSE f.a END WHERE f.a = ?1 OR f.b = ?1`).bind(acc.id).all()).results) || [];
  const myRaidAt = raid ? (raidChanged ? now : acc.raid_at || now) : 0;
  const friends = [], inc = [], out = [];
  for (const r of rows) {
    if (r.status === 0) { (r.a === acc.id ? out : inc).push({ id: r.id, nick: r.nick, av: r.avatar || "" }); continue; }
    const online = now - (r.seen || 0) < A_ONLINE_MS;
    const st = online ? (r.game ? 2 : 1) : 0;
    const same = online && raid && r.raid === raid && now - (r.raid_at || 0) < A_RAID_TTL && now - myRaidAt < A_RAID_TTL ? 1 : 0;
    friends.push({ id: r.id, nick: r.nick, av: r.avatar || "", st, same, idle: online && r.idle ? 1 : 0, seen: online ? 0 : Math.round((now - (r.seen || 0)) / 60000) });
  }
  friends.sort((x, y) => y.same - x.same || y.st - x.st || x.nick.localeCompare(y.nick));
  return J({ nick: acc.nick, av: myAv, friends, inc, out });
}

function accPage(title, text, ok) {
  const esc = s => String(s).replace(/[&<>"]/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" }[c]));
  return new Response(`<!doctype html><html lang="ru"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Arc Sync</title><style>body{margin:0;min-height:100vh;display:grid;place-items:center;background:#11151c;color:#e8edf4;font:16px/1.5 "Segoe UI",system-ui,sans-serif}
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
  return J({ err: "not found" }, 404);
}
