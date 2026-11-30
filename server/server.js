// Zone Studios collaboration server
// A small relay that lets several Zone Studios users edit one project together, live.
//  - No dependencies: plain Node.js (18+). Start with:  node server.js   (PORT env var, default 8080)
//  - Each session keeps the latest copy of every project "section" (a pattern, a channel, a mixer track...).
//    Clients send only the sections they changed; everyone else receives them through long-polling.
//  - Sounds (samples, recordings) are shared as content-addressed blobs (hash -> bytes).
"use strict";
const http = require("http");
const crypto = require("crypto");
const fs = require("fs");
const path = require("path");
const os = require("os");

const PORT = parseInt(process.env.PORT || "8080", 10);
const BLOB_DIR = process.env.BLOB_DIR || path.join(os.tmpdir(), "zone-collab-blobs");
const MAX_BLOB = 200 * 1024 * 1024;           // 200 MB per sound
const MAX_JSON = 20 * 1024 * 1024;            // 20 MB per edit message
const MAX_SESSION_BLOBS = 4 * 1024 * 1024 * 1024;   // 4 GB of sounds per session
const MAX_SESSIONS = 500;
const MAX_SECTIONS = 20000;
const MAX_BAD_TRIES = 20;                     // wrong passwords per session before it makes everyone wait
const BAD_TRY_WAIT_MS = 10 * 60 * 1000;
const MAX_CLIENTS = 8;
const SESSION_IDLE_MS = 48 * 3600 * 1000;     // forget sessions after 2 idle days
const CLIENT_TIMEOUT_MS = 70 * 1000;          // a client that stops polling is "gone"
const POLL_WAIT_MS = 25 * 1000;
const LOG_KEEP = 5000;
const COLOURS = ["#ff1f3d", "#2fe06a", "#3cc7ff", "#ffb020", "#b83cff", "#ff4fa3", "#c8ff3a", "#ff7a2e"];

fs.mkdirSync(BLOB_DIR, { recursive: true });

/** sessions: code -> { code, password, created, touched, seq, sections: Map(id -> {data, rev, by}),
 *                     log: [{seq,id,data,by,byName}], clients: Map(id -> {...}), waiters: Set, chat: [] } */
const sessions = new Map();

function now() { return Date.now(); }
function newCode() {
  const abc = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
  let c;
  do { c = ""; for (let i = 0; i < 6; i++) c += abc[crypto.randomInt(abc.length)]; } while (sessions.has(c));
  return c;
}
function send(res, status, obj, headers = {}) {
  const body = Buffer.isBuffer(obj) ? obj : Buffer.from(typeof obj === "string" ? obj : JSON.stringify(obj), "utf8");
  res.writeHead(status, Object.assign({ "Content-Type": Buffer.isBuffer(obj) ? "application/octet-stream" : (typeof obj === "string" ? "text/plain" : "application/json"),
                                        "Content-Length": body.length, "Cache-Control": "no-store" }, headers));
  res.end(body);
}
function readBody(req, limit) {
  return new Promise((resolve, reject) => {
    const chunks = []; let size = 0;
    req.on("data", (c) => { size += c.length; if (size > limit) { reject(Object.assign(new Error("too large"), { status: 413 })); req.destroy(); } else chunks.push(c); });
    req.on("end", () => resolve(Buffer.concat(chunks)));
    req.on("error", reject);
  });
}
async function readJson(req) {
  const b = await readBody(req, MAX_JSON);
  try { return JSON.parse(b.toString("utf8") || "{}"); } catch { throw Object.assign(new Error("bad json"), { status: 400 }); }
}
function clientList(s) {
  return [...s.clients.values()].map((c) => ({ id: c.id, name: c.name, colour: c.colour, activity: c.activity || "", view: c.view || "" }));
}
function pruneClients(s) {
  const t = now(); let changed = false;
  for (const [id, c] of s.clients) if (t - c.seen > CLIENT_TIMEOUT_MS) { s.clients.delete(id); changed = true; }
  return changed;
}
function wake(s) {
  for (const w of s.waiters) w();
  s.waiters.clear();
}
function snapshot(s) {
  const sections = {};
  for (const [id, v] of s.sections) sections[id] = { data: v.data, rev: v.rev, by: v.by };
  return sections;
}
function getSession(code, res) {
  const s = sessions.get(String(code || "").toUpperCase());
  if (!s) { send(res, 404, { error: "No session with that code. Check the code, or the session may have expired." }); return null; }
  s.touched = now();
  return s;
}
function samePassword(a, b) {
  const h = (x) => crypto.createHash("sha256").update(String(x || "")).digest();
  return crypto.timingSafeEqual(h(a), h(b));
}
function validHash(h) { return /^[a-f0-9]{16,64}$/.test(h); }

const server = http.createServer(async (req, res) => {
  try {
    const url = new URL(req.url, "http://x");
    const parts = url.pathname.split("/").filter(Boolean);       // api, s, CODE, action, ...
    if (req.method === "GET" && parts.length === 0) return send(res, 200, "Zone Studios collab server OK - " + sessions.size + " session(s)\n");
    if (parts[0] !== "api") return send(res, 404, { error: "not found" });

    // ---- create a session
    if (req.method === "POST" && parts[1] === "session" && parts.length === 2) {
      const body = await readJson(req);
      if (sessions.size >= MAX_SESSIONS) return send(res, 503, { error: "The server is full. Try again later." });
      const code = newCode();
      sessions.set(code, { code, password: String(body.password || ""), created: now(), touched: now(), seq: 0,
                           sections: new Map(), log: [], clients: new Map(), waiters: new Set(), chat: [], bad: 0, badAt: 0, blobBytes: 0 });
      return send(res, 200, { code });
    }
    if (parts[1] !== "s" || !parts[2]) return send(res, 404, { error: "not found" });
    const s = getSession(parts[2], res); if (!s) return;
    const action = parts[3];

    // ---- join: get an id, a colour and the full current project
    if (req.method === "POST" && action === "join") {
      const body = await readJson(req);
      if (s.password) {
        if (now() - s.badAt > BAD_TRY_WAIT_MS) s.bad = 0;
        if (s.bad >= MAX_BAD_TRIES) return send(res, 429, { error: "Too many wrong passwords. Wait a few minutes and try again." });
        if (!samePassword(body.password, s.password)) { s.bad++; s.badAt = now(); return send(res, 403, { error: "Wrong session password." }); }
      }
      pruneClients(s);
      let c = body.clientId && s.clients.get(body.clientId);
      if (!c) {
        if (s.clients.size >= MAX_CLIENTS) return send(res, 409, { error: "This session is full (" + MAX_CLIENTS + " people)." });
        const used = new Set([...s.clients.values()].map((x) => x.colour));
        const colour = COLOURS.find((x) => !used.has(x)) || COLOURS[s.clients.size % COLOURS.length];
        c = { id: crypto.randomBytes(8).toString("hex"), name: String(body.name || "Producer").slice(0, 32), colour, seen: now() };
        s.clients.set(c.id, c);
      }
      c.seen = now();
      wake(s);
      return send(res, 200, { clientId: c.id, colour: c.colour, seq: s.seq, sections: snapshot(s), clients: clientList(s), chat: s.chat.slice(-50) });
    }

    // ---- send edits: { clientId, ops: [{id, data}], presence?: {activity, view}, chat?: "text" }
    if (req.method === "POST" && action === "ops") {
      const body = await readJson(req);
      const c = s.clients.get(body.clientId);
      if (!c) return send(res, 401, { error: "not joined" });
      c.seen = now();
      if (body.presence) { c.activity = String(body.presence.activity || "").slice(0, 80); c.view = String(body.presence.view || "").slice(0, 40); }
      const seqs = [];
      for (const op of Array.isArray(body.ops) ? body.ops : []) {
        if (typeof op.id !== "string" || op.id.length > 64 || (!s.sections.has(op.id) && s.sections.size >= MAX_SECTIONS)) { seqs.push(0); continue; }
        const seq = ++s.seq;
        seqs.push(seq);
        if (op.data === null || op.data === undefined) s.sections.delete(op.id);
        else s.sections.set(op.id, { data: String(op.data), rev: seq, by: c.id });
        s.log.push({ seq, id: op.id, data: op.data === undefined ? null : op.data, by: c.id, byName: c.name });
      }
      if (typeof body.chat === "string" && body.chat.trim()) {
        const msg = { seq: ++s.seq, by: c.id, name: c.name, colour: c.colour, text: body.chat.slice(0, 1000), time: now() };
        s.chat.push(msg); if (s.chat.length > 500) s.chat.splice(0, s.chat.length - 500);
        s.log.push({ seq: msg.seq, id: "#chat", data: JSON.stringify(msg), by: c.id, byName: c.name });
      }
      if (s.log.length > LOG_KEEP) s.log.splice(0, s.log.length - LOG_KEEP);
      wake(s);
      return send(res, 200, { seq: s.seq, seqs });   // each op's place in the session's order (newest wins)
    }

    // ---- long-poll for edits after 'since'
    if (req.method === "GET" && action === "poll") {
      const c = s.clients.get(url.searchParams.get("client") || "");
      if (!c) return send(res, 401, { error: "not joined" });
      const since = parseInt(url.searchParams.get("since") || "0", 10);
      const known = url.searchParams.get("people") || "";
      const reply = () => {
        c.seen = now();
        pruneClients(s);
        if (s.log.length && since < s.log[0].seq - 1) return send(res, 200, { resync: true, seq: s.seq, sections: snapshot(s), clients: clientList(s), people: peopleSig() });
        const ops = s.log.filter((o) => o.seq > since && o.by !== c.id);
        return send(res, 200, { seq: s.seq, ops, clients: clientList(s), people: peopleSig() });
      };
      const peopleSig = () => crypto.createHash("md5").update(clientList(s).map((x) => x.id + x.activity + x.view).join("|")).digest("hex").slice(0, 12);
      if (s.seq > since || peopleSig() !== known) return reply();
      let done = false;
      const fire = () => { if (!done) { done = true; clearTimeout(timer); reply(); } };
      const timer = setTimeout(() => { s.waiters.delete(fire); fire(); }, POLL_WAIT_MS);
      s.waiters.add(fire);
      req.on("close", () => { if (!done) { done = true; clearTimeout(timer); s.waiters.delete(fire); } });
      return;
    }

    // ---- leave
    if (req.method === "POST" && action === "leave") {
      const body = await readJson(req);
      s.clients.delete(body.clientId); wake(s);
      return send(res, 200, { ok: true });
    }

    // ---- shared sounds: PUT/GET/HEAD /api/s/CODE/blob/HASH
    if (action === "blob" && parts[4]) {
      const h = parts[4].toLowerCase();
      if (!validHash(h)) return send(res, 400, { error: "bad hash" });
      if (s.password && !s.clients.has(url.searchParams.get("client") || "")) return send(res, 401, { error: "not joined" });   // sounds are behind the password too
      const file = path.join(BLOB_DIR, s.code + "-" + h);
      if (req.method === "PUT" || req.method === "POST") {
        const data = await readBody(req, MAX_BLOB);
        const check = crypto.createHash("sha256").update(data).digest("hex").slice(0, h.length);
        if (check !== h) return send(res, 400, { error: "hash mismatch" });
        const isNew = !fs.existsSync(file);
        if (isNew && s.blobBytes + data.length > MAX_SESSION_BLOBS) return send(res, 413, { error: "This session has too many sounds." });
        await fs.promises.writeFile(file, data);      // never stalls everyone else's edits
        if (isNew) s.blobBytes += data.length;
        return send(res, 200, { ok: true, size: data.length });
      }
      if (!fs.existsSync(file)) return send(res, 404, { error: "no such sound" });
      if (req.method === "HEAD") { res.writeHead(200, { "Content-Length": fs.statSync(file).size }); return res.end(); }
      res.writeHead(200, { "Content-Type": "application/octet-stream", "Content-Length": fs.statSync(file).size });
      return fs.createReadStream(file).pipe(res);
    }
    return send(res, 404, { error: "not found" });
  } catch (e) {
    if (!res.headersSent) send(res, e.status || 500, { error: e.message || "server error" });
  }
});

// housekeeping: drop idle sessions and their sounds
setInterval(() => {
  const t = now();
  for (const [code, s] of sessions) {
    if (pruneClients(s)) wake(s);
    if (t - s.touched > SESSION_IDLE_MS) {
      sessions.delete(code);
      for (const f of fs.readdirSync(BLOB_DIR)) if (f.startsWith(code + "-")) fs.rmSync(path.join(BLOB_DIR, f), { force: true });
    }
  }
}, 30 * 1000).unref();

server.keepAliveTimeout = 65 * 1000;
server.requestTimeout = 0;
server.listen(PORT, () => console.log("Zone Studios collab server listening on port " + PORT));
