// Test icin Firebase Realtime Database taklidi (sahte-firebase.js'e baglanir)
const S = window.__SAHTE, url = (y, ek = "") => `${S}/${y}.json?auth=${window.__jeton || ""}${ek}`;
const snap = (v, key) => ({ key, val: () => v, exists: () => v != null, forEach: f => { Object.keys(v || {}).sort().forEach(k => { f(snap(v[k], k)); }); } });
const kontrol = async r => { if (!r.ok) throw Object.assign(new Error("PERMISSION_DENIED: Permission denied"), { code: "PERMISSION_DENIED" }); return r.status === 204 ? null : r.json(); };
export const getDatabase = () => ({}), ref = (d, y = "") => ({ y }), serverTimestamp = () => ({ ".sv": "timestamp" });
export const orderByKey = () => "", startAt = v => `&startAt="${v}"`, endAt = v => `&endAt="${v}"`, query = (r, ...a) => ({ y: r.y, ek: a.join("") });
export const get = async r => snap(await kontrol(await fetch(url(r.y, r.ek))));
export const set = async (r, v) => { await kontrol(await fetch(url(r.y), { method: "PUT", body: JSON.stringify(v ?? null) })); };
export const update = async (r, v) => { await kontrol(await fetch(url(r.y), { method: "PATCH", body: JSON.stringify(v) })); };
export const onValue = (r, f, hata) => {
  if (r.y === ".info/connected") { setTimeout(() => f(snap(true)), 10); return () => {}; }
  if (r.y.startsWith(".info")) { setTimeout(() => f(snap(0)), 10); return () => {}; }
  let bitti = false; const e = new EventSource(url(r.y)), red = () => { if (bitti) return; bitti = true; e.close(); hata?.(Object.assign(new Error("permission_denied"), { code: "PERMISSION_DENIED" })); };
  e.addEventListener("put", m => { if (!bitti) f(snap(JSON.parse(m.data).data)); }); e.addEventListener("cancel", red); e.onerror = red;
  return () => { bitti = true; e.close(); };
};
