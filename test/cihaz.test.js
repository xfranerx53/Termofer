// Uctan uca cihaz testi: gercek alici.ino ve verici.ino (sahte Arduino ortaminda) + gercek kurallar + sahte Firebase
//   bash derle-sim.sh && node cihaz.test.js
const { spawn } = require("child_process"), fs = require("fs"), os = require("os"), path = require("path"), sahte = require("./sahte-firebase");
const bekle = ms => new Promise(r => setTimeout(r, ms)), surecler = [];
let n = 0, hata = 0;
const olmali = (ad, k) => { n++; if (!k) hata++; console.log(k ? "  ✓" : "  ✗ HATA", ad); };
const kadar = async (ad, f, sn = 12) => { const b = Date.now(); let v; while (Date.now() - b < sn * 1000) { try { v = f(); } catch { v = null; } if (v) break; await bekle(40); } olmali(ad + (v ? ` (${((Date.now() - b) / 1000).toFixed(1)} sn)` : ""), !!v); return v; };
function cihaz(tur, no, port, wifi) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), `termofer-${tur}-`)), c = { dir, log: "", yaz: (a, v) => fs.writeFileSync(path.join(dir, a), v), sil: a => fs.rmSync(path.join(dir, a), { force: true }), oku: a => { try { return fs.readFileSync(path.join(dir, a), "utf8"); } catch { return ""; } } };
  if (wifi) { c.yaz("wifi", "1"); c.yaz("nvs_wifi", "ssid=" + Buffer.from("EvWifi").toString("hex") + "\npass=61\n"); }
  c.yaz("oda.txt", "20.0");
  c.ac = () => { c.p = spawn("/tmp/sim_" + tur, [], { env: { ...process.env, ASAN_OPTIONS: "detect_leaks=0", SIM_DIR: dir, SIM_MAC: "88:F1:55:32:03:" + no, SIM_PORT: port, SIM_SUNUCU: c.sunucu } }); surecler.push(c.p); for (const o of [c.p.stdout, c.p.stderr]) o.on("data", d => c.log += d); };
  c.kapat = () => c.p.kill("SIGKILL"); c.kumanda = k => c.yaz("kumanda.txt", String({ A: 753832, B: 753828, C: 753826, D: 753825 }[k]));
  return c;
}
module.exports = { cihaz, bekle, surecler };
if (require.main === module) (async () => {
  const fb = sahte(); await new Promise(r => fb.listen(0, "127.0.0.1", r)); const S = String(fb.address().port), U = `http://127.0.0.1:${S}`;
  const TS = { ".sv": "timestamp" }, post = (y, b) => fetch(U + y, { method: "POST", body: JSON.stringify(b) }).then(r => r.json());
  const yaz = (m, y, v, t) => fetch(`${U}/${y}.json?auth=${t}`, { method: m, body: JSON.stringify(v) }).then(r => r.status);
  const A = cihaz("alici", "01", 47001, true), V = cihaz("verici", "02", 47002), A2 = cihaz("alici", "03", 47003, true), V2 = cihaz("verici", "04", 47004);
  for (const c of [A, V, A2, V2]) c.sunucu = S;
  const ekran = () => V.oku("ekran.txt"), nvs = (c, ns, k) => { const l = c.oku("nvs_" + ns).split("\n").find(x => x.startsWith(k + "=")); return l && Buffer.from(l.slice(k.length + 1), "hex").toString(); };

  console.log("Ilk kurulum");
  A.ac(); V.ac();
  await kadar("verici aliciyi kendisi buldu", () => /Alici ile eslesti: 88:F1:55:32:03:01/.test(V.log));
  const uid = await kadar("cihaz kendi hesabini acti", () => nvs(A, "kimlik", "uid"));
  const kod = await kadar("eslestirme kodu verici ekraninda", () => { const m = ekran().match(/EKLE\|(\w{4})\|(\w{4})/); return m && m[1] + m[2]; });
  olmali("kod veritabaninda bu cihaza ait", fb.al("eslesme/" + kod)?.dev === uid);
  olmali("sahipsizken durum/gecmis yazilmadi", fb.al("cihazlar") == null);
  await kadar("internet yokmus gibi kombi yine calisiyor (oda 20, hedef 21)", () => A.oku("role.txt") === "ACIK");

  console.log("Komsunun cihazi");
  A2.ac(); await bekle(300); V2.ac(); await kadar("ikinci takim kendi arasinda eslesti", () => /03:03/.test(V2.log.match(/Alici ile eslesti: (.*)/)?.[1] || "") && /03:04/.test(A2.log.match(/Verici eslesti: (.*)/)?.[1] || ""));
  olmali("ilk alici hala kendi vericisinde", (A.log.match(/Verici eslesti/g) || []).length === 1);
  V2.yaz("oda.txt", "5.5"); A2.kapat();

  console.log("Kullanici eklenmesi");
  const ali = await post("/v1/accounts:signUp?key=x", { email: "ali@x.com", password: "123456" }), T = ali.idToken, L = ali.localId;
  olmali("kodla sahiplenme", await yaz("PATCH", "", { [`uyeler/${uid}/${L}`]: { rol: "sahip", kod, ad: "ali", z: TS }, [`eslesme/${kod}`]: null, [`kullanicilar/${L}/cihazlar/${uid}`]: { ad: "Ev", z: 1 } }, T) === 200);
  await kadar("ekrandaki kod kayboldu", () => ekran() && !/EKLE/.test(ekran()) && /BAGLI/.test(ekran()));
  const D = () => fb.al(`cihazlar/${uid}/durum`);
  await kadar("durum geldi (20 derece)", () => D()?.currentTemp === 20);
  await kadar("gecmis kaydi yazildi", () => Object.values(fb.al(`cihazlar/${uid}/gecmis`) || {})[0]?.t === 20);
  await kadar("canli akis acildi (yonlendirmeyi izleyerek)", () => fb.akisSay() === 1);

  console.log("Komutlar");
  let nn = 100; const hedef = (t, m) => yaz("PUT", `cihazlar/${uid}/komut/hedef`, { t, m, n: ++nn, z: TS }, T);
  let b = Date.now(); await hedef(23.5, "manual"); await kadar("uygulamadan 23.5 cihaza ulasti ve onaylandi", () => D()?.n === nn && D().targetTemp === 23.5, 3); olmali("  gecikme 1.5 sn altinda", Date.now() - b < 1500);
  await kadar("verici ekraninda 23.5", () => /Hedef: 23.5/.test(ekran()), 4);
  V.kumanda("A"); await kadar("kumanda + : 24.0", () => D()?.targetTemp === 24, 4);
  V.kumanda("C"); await kadar("kumanda kapat", () => D()?.power === false && D().mode === "off" && A.oku("role.txt") === "KAPALI", 4);
  await bekle(900);   // ayni tus 0.7 sn icinde tekrar sayilmaz
  V.kumanda("C"); await kadar("kumanda ac, hedef korunur", () => D()?.power === true && D().targetTemp === 24, 4);
  V.kumanda("D"); await kadar("kumanda D: 22", () => D()?.targetTemp === 22, 4);
  await yaz("PUT", `cihazlar/${uid}/komut/ayar`, { prog: "ozel", cwd: "0:2", cwe: "0:2", temps: { ev: 22, uyku: 20, disari: 16, kullanici: 21 }, calib: 0.5 }, T);
  await kadar("kalibrasyon vericiye ulasti", () => /ofseti: 0.5/.test(V.log), 5);
  await hedef(20, "program"); await kadar("program: 16 derece, kombi durdu", () => D()?.mode === "program" && D().targetTemp === 16 && A.oku("role.txt") === "KAPALI", 4);
  await yaz("PATCH", `cihazlar/${uid}/komut/ayar`, { boostUntil: Math.floor(Date.now() / 1000) + 6, boostTemp: 25 }, T);
  await kadar("gecici artirma basladi", () => D()?.boostOn && D().targetTemp === 25 && A.oku("role.txt") === "ACIK", 4);
  await kadar("artirma bitti, programa dondu", () => D() && !D().boostOn && D().targetTemp === 16, 10);

  console.log("Kesintiler");
  fb.jetonlariBoz(); const t2 = (await post("/v1/accounts:signInWithPassword?key=x", { email: "ali@x.com", password: "123456" })).idToken; const h2 = (t, m) => yaz("PUT", `cihazlar/${uid}/komut/hedef`, { t, m, n: ++nn, z: TS }, t2);
  fb.akislariKes(); await bekle(1500); await h2(19, "manual"); await kadar("jeton suresi dolunca kendini yeniler, komut ulasir", () => D()?.n === nn && D().targetTemp === 19, 12);
  A.sil("wifi"); await bekle(500); await h2(26, "manual"); await bekle(2100); V.kumanda("A"); await kadar("internet yokken kumanda calisir", () => /Hedef: 19.5/.test(ekran()), 5); await bekle(1200);
  A.yaz("wifi", "1"); await kadar("internet gelince sonraki elle ayar gecerli kalir (eski komut ezmez)", () => D()?.targetTemp === 19.5 && D().n === nn, 25);
  await bekle(3500); A.kapat(); await bekle(300); const la = A.log.length, lv = V.log.length; A.ac(); const yeni = () => A.log.slice(la);
  await kadar("elektrik kesintisi sonrasi hedef hatirlanir", () => /\[durum\].*hedef=19.5/.test(yeni()), 12);
  await kadar("yeniden baslayinca canli akis ve durum gelir", () => /canli akis acik/.test(yeni()) && D()?.uptime < 15 && D().targetTemp === 19.5, 12);
  await kadar("verici baglantisi suruyor", () => /sensor/.test(JSON.stringify(D())) && D().sensor === true && D().currentTemp === 20.5 && !/KOPTU/.test(V.log.slice(lv)), 12);
  await bekle(3000);
  const st0 = fb.st.get; await bekle(10000); olmali(`bosta sorgu yok denecek kadar az (10 sn'de ${fb.st.get - st0} okuma; eskiden 5)`, fb.st.get - st0 <= 1);
  A.kapat(); await kadar("alici kapaninca verici bunu gosterir", () => /BAGLANTI YOK/.test(ekran()), 15); A.ac(); await kadar("alici acilinca verici tarayip yeniden bulur", () => /^\|BAGLI/.test(ekran()), 20);

  console.log("Devir");
  await yaz("PATCH", "", { [`uyeler/${uid}`]: null, [`cihazlar/${uid}`]: null, [`kullanicilar/${L}/cihazlar/${uid}`]: null }, t2);
  const kod2 = await kadar("birakilinca yeni kod cikti", () => { const m = ekran().match(/EKLE\|(\w{4})\|(\w{4})/); return m && m[1] + m[2] !== kod && m[1] + m[2]; }, 15);
  await bekle(1500); olmali("eski evin verisi silindi", fb.al(`cihazlar/${uid}`) == null); olmali("eski kullanici artik okuyamaz", await fetch(`${U}/cihazlar/${uid}.json?auth=${t2}`).then(r => r.status) === 401);
  await yaz("PATCH", "", { [`uyeler/${uid}/${L}`]: { rol: "sahip", kod: kod2, ad: "ali", z: TS }, [`eslesme/${kod2}`]: null }, t2); await kadar("yeniden sahiplenildi, ayarlar sifirlandi", () => D()?.targetTemp === 21 && D().mode === "manual", 10);
  A.yaz("boot", "1"); await bekle(15600); A.sil("boot"); await kadar("fabrika ayari: Wi-Fi silindi, yeniden basladi", () => /FABRIKA AYARI/.test(A.log) && /Kayitli WiFi yok/.test(A.log), 5);
  A.kapat(); A.yaz("nvs_wifi", "ssid=4576\npass=61\n"); A.ac(); await kadar("fabrika ayari buluttaki kullanicilari sildi", () => fb.al(`uyeler/${uid}`) == null && fb.al(`cihazlar/${uid}`) == null, 12);

  olmali("cihaz hicbir yetkisiz istek yapmadi", fb.red.filter(r => r.uid === uid).length === 0); if (fb.red.length) console.log(fb.red.filter(r => r.uid === uid).slice(0, 3));
  for (const [ad, c] of Object.entries({ A, V, A2, V2 })) olmali("bellek hatasi yok: " + ad, !/AddressSanitizer|runtime error/.test(c.log));
  if (hata || process.env.LOG) for (const [ad, c] of Object.entries({ A, V })) console.log("-----", ad, "\n" + c.log.split("\n").filter(l => !/^\[durum\]/.test(l)).slice(-60).join("\n"));
  console.log(hata ? `${hata}/${n} test BAŞARISIZ` : `Cihaz: ${n} testin hepsi geçti`);
  surecler.forEach(p => p.kill("SIGKILL")); process.exit(hata ? 1 : 0);
})();
