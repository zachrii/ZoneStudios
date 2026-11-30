// automated test of the collab server: two clients, edits, chat, sounds, presence, errors
const { spawn } = require("child_process");
const crypto = require("crypto");
const PORT = 18765, B = "http://127.0.0.1:" + PORT;
let fails = 0; const ok = (c, m) => { console.log((c ? "PASS " : "FAIL ") + m); if (!c) fails++; };
const j = async (method, p, body, raw) => {
  const r = await fetch(B + p, { method, body: raw ? body : (body ? JSON.stringify(body) : undefined) });
  const ct = r.headers.get("content-type") || "";
  return { status: r.status, body: ct.includes("json") ? await r.json() : Buffer.from(await r.arrayBuffer()) };
};
(async () => {
  const srv = spawn("node", ["server.js"], { env: { ...process.env, PORT } });
  await new Promise((r) => setTimeout(r, 500));
  try {
    const health = await fetch(B + "/"); ok(health.status === 200, "health check");
    const { body: { code } } = await j("POST", "/api/session", { password: "snake" });
    ok(/^[A-Z2-9]{6}$/.test(code), "session code " + code);
    const bad = await j("POST", `/api/s/${code}/join`, { name: "X", password: "nope" }); ok(bad.status === 403, "wrong password refused");
    const nos = await j("POST", `/api/s/ZZZZZZ/join`, { name: "X" }); ok(nos.status === 404, "unknown session refused");
    const A = (await j("POST", `/api/s/${code}/join`, { name: "Zech", password: "snake" })).body;
    ok(A.clientId && A.colour, "A joined with colour " + A.colour);
    await j("POST", `/api/s/${code}/ops`, { clientId: A.clientId, ops: [{ id: "meta", data: "<Meta bpm='140'/>" }, { id: "pat/0", data: "<P n='1'/>" }] });
    const Bc = (await j("POST", `/api/s/${code}/join`, { name: "Mike", password: "snake" })).body;
    ok(Bc.sections["meta"] && Bc.sections["pat/0"].data === "<P n='1'/>", "B gets full project on join");
    ok(Bc.clients.length === 2 && Bc.colour !== A.colour, "presence: 2 people, different colours");
    // long-poll: B waits, A edits -> B wakes quickly
    const t0 = Date.now();
    const pollP = j("GET", `/api/s/${code}/poll?client=${Bc.clientId}&since=${Bc.seq}&people=x`);
    let first = await pollP;  // presence sig mismatch returns at once
    const pollP2 = j("GET", `/api/s/${code}/poll?client=${Bc.clientId}&since=${first.body.seq}&people=${first.body.people}`);
    await new Promise((r) => setTimeout(r, 300));
    await j("POST", `/api/s/${code}/ops`, { clientId: A.clientId, ops: [{ id: "pat/0", data: "<P n='2'/>" }], chat: "yo check the hook" });
    const got = await pollP2;
    ok(Date.now() - t0 < 3000, "long-poll woke in " + (Date.now() - t0) + " ms");
    ok(got.body.ops.some((o) => o.id === "pat/0" && o.data === "<P n='2'/>" && o.byName === "Zech"), "B received A's pattern edit");
    ok(got.body.ops.some((o) => o.id === "#chat" && JSON.parse(o.data).text === "yo check the hook"), "B received chat");
    // A does not get its own ops back
    const aPoll = await j("GET", `/api/s/${code}/poll?client=${A.clientId}&since=0&people=x`);
    ok(!aPoll.body.ops.some((o) => o.by === A.clientId), "no echo of own edits");
    // delete section
    await j("POST", `/api/s/${code}/ops`, { clientId: Bc.clientId, ops: [{ id: "pat/0", data: null }] });
    const rejoin = (await j("POST", `/api/s/${code}/join`, { name: "Zech", password: "snake", clientId: A.clientId })).body;
    ok(!rejoin.sections["pat/0"] && rejoin.clientId === A.clientId, "section deletion + rejoin keeps id");
    // blobs
    const data = crypto.randomBytes(300000); const h = crypto.createHash("sha256").update(data).digest("hex").slice(0, 32);
    const put = await j("PUT", `/api/s/${code}/blob/${h}?client=${A.clientId}`, data, true); ok(put.status === 200, "upload sound");
    const wrong = await j("PUT", `/api/s/${code}/blob/${"0".repeat(32)}?client=${A.clientId}`, data, true); ok(wrong.status === 400, "corrupt upload rejected");
    const head = await fetch(B + `/api/s/${code}/blob/${h}?client=${A.clientId}`, { method: "HEAD" }); ok(head.status === 200, "sound exists check");
    const got2 = await j("GET", `/api/s/${code}/blob/${h}?client=${A.clientId}`); ok(Buffer.compare(got2.body, data) === 0, "download sound byte-identical");
    const sneak = await j("GET", `/api/s/${code}/blob/${h}`); ok(sneak.status === 401, "sounds can't be downloaded without joining a password session");
    const open = (await j("POST", "/api/session", {})).body.code;
    const put2 = await j("PUT", `/api/s/${open}/blob/${h}`, data, true); ok(put2.status === 200, "sessions without a password still work with older versions of the app");
    const lock = (await j("POST", "/api/session", { password: "a" })).body.code; let last;
    for (let i = 0; i < 21; i++) last = await j("POST", `/api/s/${lock}/join`, { name: "x", password: "b" });
    ok(last.status === 429, "password guessing is stopped");
    // presence update wakes the other side
    const sig = (await j("GET", `/api/s/${code}/poll?client=${Bc.clientId}&since=999999&people=x`)).body.people;
    const p3 = j("GET", `/api/s/${code}/poll?client=${Bc.clientId}&since=999999&people=${sig}`);
    await new Promise((r) => setTimeout(r, 200));
    await j("POST", `/api/s/${code}/ops`, { clientId: A.clientId, ops: [], presence: { activity: "editing Pattern 2", view: "Piano Roll" } });
    const p3r = await p3; ok(p3r.body.clients.some((c) => c.activity === "editing Pattern 2"), "presence activity delivered");
    // capacity
    for (let i = 0; i < 6; i++) await j("POST", `/api/s/${code}/join`, { name: "P" + i, password: "snake" });
    const full = await j("POST", `/api/s/${code}/join`, { name: "late", password: "snake" }); ok(full.status === 409, "session full at 8 people");
    // big message
    const big = await j("POST", `/api/s/${code}/ops`, { clientId: A.clientId, ops: [{ id: "pat/9", data: "x".repeat(2_000_000) }] }); ok(big.status === 200, "2 MB pattern accepted");
    // many ops then resync for a client far behind
    for (let i = 0; i < 60; i++) await j("POST", `/api/s/${code}/ops`, { clientId: A.clientId, ops: Array.from({ length: 100 }, (_, k) => ({ id: "c/" + k, data: "v" + i })) });
    const rs = await j("GET", `/api/s/${code}/poll?client=${Bc.clientId}&since=1&people=x`);
    ok(rs.body.resync === true && rs.body.sections["c/5"].data === "v59", "far-behind client gets a full resync");
  } catch (e) { ok(false, "exception " + e.stack); }
  srv.kill();
  console.log(fails ? fails + " FAILED" : "ALL PASS");
  process.exit(fails ? 1 : 0);
})();
