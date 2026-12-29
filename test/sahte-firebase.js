// Test icin sahte Firebase: gercek guvenlik kurallarini (firebase-rules.json) uygular, REST + canli akis + hesap islemlerini taklit eder.
const http = require("http"), fs = require("fs"), path = require("path"), targaryen = require("targaryen");
const rules = JSON.parse(fs.readFileSync(path.join(__dirname, "../firebase-rules.json"), "utf8"));
module.exports = function sunucu() {
  let kok = {}; const hesap = {}, jeton = {}, dinleyen = new Set(), red = [];
  const st = { istek: 0, get: 0 }, kopya = x => JSON.parse(JSON.stringify(x ?? null));
  const parca = y => y.split("/").filter(Boolean), al = (y, k = kok) => parca(y).reduce((o, p) => (o && typeof o === "object" ? o[p] ?? null : null), k);
  const sv = (v, now) => v && typeof v === "object" ? (v[".sv"] === "timestamp" ? now : Object.fromEntries(Object.entries(v).map(([k, x]) => [k, sv(x, now)]))) : v;
  const temizle = o => { if (o && typeof o === "object") { for (const k of Object.keys(o)) { o[k] = temizle(o[k]); if (o[k] == null) delete o[k]; } return Object.keys(o).length ? o : null; } return o ?? null; };
  const koy = (y, v) => { const p = parca(y); if (!p.length) { kok = v || {}; return; } let o = kok; for (const k of p.slice(0, -1)) o = o[k] && typeof o[k] === "object" ? o[k] : (o[k] = {}); o[p.at(-1)] = v; };
  const kim = t => t && jeton[t] ? { uid: jeton[t], provider: "password", token: { sub: jeton[t] } } : null;
  const veri = now => targaryen.database(rules, kopya(kok) || {}, now);
  function haber() { for (const d of [...dinleyen]) { const v = JSON.stringify(al(d.y)); const izin = veri(Date.now()).as(kim(d.t)).read("/" + d.y).allowed; if (!izin) { d.r.write("event: cancel\ndata: null\n\n"); dinleyen.delete(d); d.r.end(); } else if (v !== d.son) { d.son = v; d.r.write(`event: put\ndata: {"path":"/","data":${v}}\n\n`); } } }
  setInterval(() => { for (const d of dinleyen) d.r.write("event: keep-alive\ndata: null\n\n"); }, 5000).unref();
  const s = http.createServer(async (q, r) => {
    let g = ""; for await (const c of q) g += c;
    const u = new URL(q.url, "http://x"), host = q.headers.host || "", cevap = (k, o) => { const b = o === undefined ? "" : JSON.stringify(o); r.writeHead(k, { "content-type": "application/json", "content-length": Buffer.byteLength(b), "access-control-allow-origin": "*", "access-control-allow-headers": "*", "access-control-allow-methods": "*" }); r.end(b); };
    if (q.method === "OPTIONS") return cevap(200, {});
    st.istek++;
    if (u.pathname.startsWith("/v1/")) {
      const ver = uid => { const t = "jeton-" + uid + "-" + Math.random().toString(36).slice(2); jeton[t] = uid; return t; }, hata = m => cevap(400, { error: { code: 400, message: m } });
      if (s.girisKapali) return hata("OPERATION_NOT_ALLOWED");
      if (u.pathname === "/v1/token") { const uid = (new URLSearchParams(g).get("refresh_token") || "").replace("yen-", ""); return Object.values(hesap).some(h => h.uid === uid) ? cevap(200, { id_token: ver(uid), refresh_token: "yen-" + uid, user_id: uid, expires_in: s.sure || "3600" }) : hata("TOKEN_EXPIRED"); }
      const b = JSON.parse(g || "{}"), h = hesap[b.email], tamam = uid => cevap(200, { idToken: ver(uid), refreshToken: "yen-" + uid, localId: uid, expiresIn: s.sure || "3600", email: b.email });
      if (u.pathname.endsWith(":signUp")) { if (h) return hata("EMAIL_EXISTS"); const uid = "u" + (Object.keys(hesap).length + 1) + Math.random().toString(36).slice(2, 8); hesap[b.email] = { uid, sifre: b.password }; return tamam(uid); }
      if (u.pathname.endsWith(":signInWithPassword")) return h && h.sifre === b.password ? tamam(h.uid) : hata("INVALID_LOGIN_CREDENTIALS");
      if (u.pathname.endsWith(":delete")) { const uid = jeton[b.idToken]; for (const e of Object.keys(hesap)) if (hesap[e].uid === uid) delete hesap[e]; return cevap(200, {}); }
      return hata("?");
    }
    const y = decodeURIComponent(u.pathname).replace(/\.json$/, "").replace(/^\//, ""), t = u.searchParams.get("auth"), now = Date.now(), d = () => veri(now).as(kim(t));
    if (t && !jeton[t]) return cevap(401, { error: "Auth token is expired" });
    const izinYok = (ne, i) => { red.push({ ne, y, uid: jeton[t], g, i }); return cevap(401, { error: "Permission denied" }); };
    if (q.method === "GET") {
      st.get++;
      if ((q.headers.accept || "").includes("event-stream")) {
        if (/^cosa-app/.test(host)) { r.writeHead(307, { location: "https://s-test-1.firebaseio.com" + q.url, "content-length": 0 }); return r.end(); }   // gercekte de ilk baglanti yonlendirilir
        const z = d().read("/" + y); if (!z.allowed) return izinYok("akis", z.info);
        r.writeHead(200, { "content-type": "text/event-stream", "access-control-allow-origin": "*" });
        const v = JSON.stringify(al(y)), o = { y, t, r, son: v }; r.write(`event: put\ndata: {"path":"/","data":${v}}\n\n`); dinleyen.add(o); q.on("close", () => dinleyen.delete(o)); return;
      }
      const z = d().read("/" + y); if (!z.allowed) return izinYok("okuma", z.info);
      let v = al(y); if (u.searchParams.get("shallow") && v && typeof v === "object") v = Object.fromEntries(Object.keys(v).map(k => [k, true]));
      const a = u.searchParams.get("startAt"), b = u.searchParams.get("endAt"); if (a && v) v = Object.fromEntries(Object.entries(v).filter(([k]) => k >= JSON.parse(a) && k <= JSON.parse(b)));
      return cevap(200, v);
    }
    const v = q.method === "DELETE" ? null : JSON.parse(g), yama = q.method === "PATCH";
    const z = yama ? d().update("/" + y, v, { now }) : d().write("/" + y, v, { now }); if (!z.allowed) return izinYok("yazma", z.info);
    if (yama) for (const [k, x] of Object.entries(v)) koy(y + "/" + k, sv(x, now)); else koy(y, sv(v, now));
    kok = temizle(kok) || {}; haber();
    return u.searchParams.get("print") === "silent" ? cevap(204) : cevap(200, v);
  });
  Object.assign(s, { al, koy: (y, v) => { koy(y, v); kok = temizle(kok) || {}; haber(); }, hesap, red, st, jetonlariBoz: () => { for (const t of Object.keys(jeton)) delete jeton[t]; }, akisSay: () => dinleyen.size, akislariKes: () => { for (const d of dinleyen) d.r.destroy(); } });
  return s;
};
