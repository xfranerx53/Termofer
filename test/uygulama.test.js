// Uctan uca uygulama testi: gercek index.html (tarayicida) + gercek cihaz yazilimi (benzetim) + gercek kurallar
//   bash derle-sim.sh && node uygulama.test.js
const fs = require("fs"), path = require("path"), http = require("http"), sahte = require("./sahte-firebase"), { cihaz, bekle, surecler } = require("./cihaz.test.js");
const { chromium } = (() => { try { return require("playwright"); } catch { return require("/opt/npm-tools/node_modules/playwright"); } })();
let n = 0, hata = 0; const KOK = path.join(__dirname, ".."), RES = process.env.RESIM || "/tmp/resim"; fs.mkdirSync(RES, { recursive: true });
const olmali = (ad, k) => { n++; if (!k) hata++; console.log(k ? "  ✓" : "  ✗ HATA", ad); };
const kadar = async (ad, f, sn = 12) => { const b = Date.now(); let v; while (Date.now() - b < sn * 1000) { try { v = await f(); } catch { v = null; } if (v) break; await bekle(80); } olmali(ad, !!v); return v; };
(async () => {
  const fb = sahte(); await new Promise(r => fb.listen(0, "127.0.0.1", r)); const S = String(fb.address().port);
  const web = http.createServer((q, r) => { const y = path.join(KOK, decodeURIComponent(q.url.split("?")[0]).replace(/\/$/, "/index.html")); fs.readFile(y, (e, b) => { r.writeHead(e ? 404 : 200, { "content-type": /\.js$/.test(y) ? "text/javascript" : /html$/.test(y) ? "text/html" : /png$/.test(y) ? "image/png" : "application/json" }); r.end(b); }); }); await new Promise(r => web.listen(0, "127.0.0.1", r));
  const A = cihaz("alici", "01", 47001, true), V = cihaz("verici", "02", 47002); A.sunucu = V.sunucu = S; V.yaz("oda.txt", "20.4"); A.ac(); V.ac();
  const kodAl = eski => kadar("kod ekranda", () => { const m = V.oku("ekran.txt").match(/EKLE\|(\w{4})\|(\w{4})/); return m && m[1] + m[2] !== eski && m[1] + m[2]; }, 20);
  const tar = await chromium.launch({ executablePath: "/usr/bin/google-chrome", args: ["--no-sandbox"] }), konsol = [];
  const telefon = async ad => {
    const c = await tar.newContext({ viewport: { width: 390, height: 844 }, locale: "tr-TR", timezoneId: "Europe/Istanbul", serviceWorkers: "block" }), p = await c.newPage();
    p.on("pageerror", e => konsol.push(ad + ": " + e.message)); await p.addInitScript(s => { window.__SAHTE = s; }, "http://127.0.0.1:" + S);
    await p.route(/gstatic\.com\/firebasejs/, r => r.fulfill({ contentType: "text/javascript", headers: { "access-control-allow-origin": "*" }, body: fs.readFileSync(path.join(__dirname, "sim-web", path.basename(new URL(r.request().url()).pathname)), "utf8") }));
    await p.route(/open-meteo\.com/, r => { const s = Array.from({ length: 48 }, (_, i) => new Date(Date.now() - (47 - i) * 36e5).toISOString().slice(0, 13) + ":00"); r.fulfill({ json: { current: { temperature_2m: 8.3, relative_humidity_2m: 70, wind_speed_10m: 12, weather_code: 2 }, hourly: { time: s, temperature_2m: s.map((_, i) => 6 + i % 5) }, results: [{ name: "Silivri", admin1: "İstanbul", country: "Türkiye", latitude: 41.07, longitude: 28.24 }] }, headers: { "access-control-allow-origin": "*" } }); });
    await p.route(/fonts\.g/, r => r.abort()); await p.goto(`http://127.0.0.1:${web.address().port}/`); p.gor = i => p.locator("#" + i).isVisible(); p.yazi = i => p.locator("#" + i).innerText(); p.cek = a => p.screenshot({ path: `${RES}/${a}.png` }); return p;
  };
  const uid = async () => Object.keys(fb.al("uyeler") || {})[0];

  console.log("Kayit ve cihaz ekleme");
  const p = await telefon("ali"); await kadar("giris ekrani", () => p.gor("login")); await p.cek("01-giris");
  await p.click("#toReg"); await p.fill("#email", "ali@ornek.com"); await p.fill("#pass", "123"); await p.click("#loginBtn"); await kadar("kisa sifre uyarisi", async () => /en az 6/.test(await p.yazi("loginErr")));
  await p.fill("#pass", "sifre123"); await p.click("#loginBtn"); await kadar("kayittan sonra Cihaz Ekle acilir", () => p.gor("add")); await p.cek("02-cihaz-ekle");
  await p.fill("#aCode", "ABCD2345"); await p.click("#aGo"); await kadar("yanlis kod uyarisi", async () => /bulunamadı/.test(await p.yazi("aErr")));
  const k1 = await kodAl(); await p.locator("#aCode").pressSequentially(k1.toLowerCase()); olmali("kod kutusu kendisi bicimlendirir", true); await p.fill("#aCode", ""); await p.locator("#aCode").pressSequentially(k1.toLowerCase()); olmali("  " + await p.inputValue("#aCode"), await p.inputValue("#aCode") === k1.slice(0, 4) + "-" + k1.slice(4));
  await p.fill("#aName", "Silivri Ev"); await p.click("#aGo"); await kadar("ana ekrana gecer, sicaklik gelir", async () => await p.gor("home") && (await p.yazi("now")) === "20,4°", 15); await kadar("cihaz cevrimici", async () => (await p.yazi("devTxt")) === "Cihaz"); await p.cek("03-ana-ekran");
  const d = await uid(), D = () => fb.al(`cihazlar/${d}/durum`); olmali("sahip olarak eklendi", Object.values(fb.al("uyeler/" + d))[0].rol === "sahip"); olmali("ev adi", /SILIVRI EV|SİLİVRİ EV/i.test(await p.yazi("hname")));

  console.log("Kontrol");
  await p.click("#plus"); await p.click("#plus"); await kadar("+ + : hedef 22, cihaz uyguladi", () => D().targetTemp === 22); await kadar("ekranda 22,0", async () => (await p.yazi("tgt")) === "22,0°");
  V.kumanda("A"); await kadar("kumandadan 22,5 telefona yansir", async () => (await p.yazi("tgt")) === "22,5°");
  await p.click('[data-m="off"]'); await kadar("Kapali", async () => D().power === false && (await p.yazi("tgt")) === "Kapalı"); await p.click('[data-m="manual"]'); await kadar("yeniden acinca hedef ayni (22,5)", async () => D().power && D().targetTemp === 22.5 && (await p.yazi("tgt")) === "22,5°");
  await p.click('[data-m="program"]'); await kadar("haftalik program", () => D().mode === "program"); await bekle(800); const h = D().targetTemp; await kadar("ekran cihazla ayni hedefi gosterir", async () => (await p.yazi("tgt")) === h.toFixed(1).replace(".", ",") + "°");
  await p.click("#goSet"); await p.click('[data-go="temps"]'); for (const k of ["ev", "uyku", "disari"]) for (let i = 0; i < 3; i++) await p.click(`#tlist [data-k="${k}"][data-d="1"]`); await p.click("#saveT"); await kadar("sicaklik ayari degisince program hedefi de degisir", () => D().targetTemp === h + 1.5);
  await p.click('[data-go="boost"]'); await p.click('[data-bh="1"]'); await kadar("gecici artirma", () => D().boostOn && D().targetTemp === 24); await p.click("#back"); await p.click("#back"); await kadar("ana ekranda artirma bilgisi", async () => /Geçici artırma/.test(await p.yazi("alerts"))); await p.cek("04-artirma");
  await p.click("#minus"); await kadar("artirma sirasinda azalt: 23,5 ve artirma biter", async () => !D().boostOn && D().targetTemp === 23.5 && (await p.yazi("tgt")) === "23,5°");
  await p.click("#goSet"); await p.click('[data-go="calib"]'); await p.fill("#cRef", "21.0"); await p.click("#cRefGo"); await p.click("#saveCal"); await kadar("kalibrasyon: 20,4 -> 21,0", () => D().currentTemp === 21); await p.click("#back");
  await p.click('[data-go="homeset"]'); await p.fill("#adr", "Silivri"); await p.click("#srch"); await p.click("#res button"); await p.fill("#hn", "Yazlık <b>x</b>"); await p.click("#saveH"); await kadar("konum kaydedildi", () => fb.al(`cihazlar/${d}/ayar/home/lat`) === 41.07); await p.click("#back"); await kadar("dis sicaklik", async () => (await p.yazi("out")) === "8,3°"); olmali("ev adi guvenli gosterilir", /<B>X<\/B>/i.test(await p.yazi("hname")));
  const b0 = Math.floor(Date.now() / 600000); for (let i = 1; i < 300; i++) fb.al(`cihazlar/${d}/gecmis`)[String(b0 - i).padStart(8, "0")] = { t: 20 + Math.sin(i / 20), h: 50, g: 21, o: i % 3 ? 0 : 1 };
  await p.click("#goRep"); await kadar("rapor cizildi", async () => /°C/.test(await p.yazi("rstat")) && await p.locator("#chart svg").count() === 1); await p.cek("05-rapor"); await p.click("#back");

  console.log("Aile uyesi");
  await p.click("#goSet"); await p.cek("06-ayarlar"); await p.click('[data-go="members"]'); await p.click("#mGo"); await kadar("davet kodu", () => p.gor("mCode")); const dk = await p.yazi("mCode"); await p.cek("07-aile");
  const q = await telefon("ayse"); await kadar("ikinci telefon", () => q.gor("login")); await q.click("#toReg"); await q.fill("#email", "ayse@ornek.com"); await q.fill("#pass", "sifre456"); await q.click("#loginBtn"); await kadar("cihaz ekle", () => q.gor("add")); await q.fill("#aCode", dk); await q.click("#aGo");
  await kadar("aile uyesi evi gorur", async () => await q.gor("home") && (await q.yazi("now")) === "21,0°", 15); olmali("rolu uye", Object.values(fb.al("uyeler/" + d)).some(m => m.ad === "ayse@ornek.com" && m.rol === "uye"));
  await q.click("#plus"); await kadar("uye kontrol edebilir, sahip telefonda gorur", async () => D().targetTemp === 24 && fb.al("eslesme") == null);
  await q.click("#goSet"); await q.click('[data-go="members"]'); olmali("uye davet edemez", !(await q.gor("mInv")) && await q.locator("[data-rm]").count() === 0);
  await kadar("sahip uyeyi listede gorur", async () => /ayse@ornek.com/.test(await p.yazi("mList"))); await p.click("[data-rm]"); await p.click("[data-rm]"); await kadar("cikarilan uyenin erisimi aninda kesilir", async () => await q.gor("add") && /kaldırılmış/.test(await q.yazi("aErr"))); await q.cek("08-erisim-kalkti");
  await q.fill("#aCode", dk); await q.click("#aGo"); await kadar("eski davet kodu bir daha calismaz", async () => /bulunamadı|dolmuş/.test(await q.yazi("aErr")));

  console.log("Kesinti, cikis, silme");
  A.kapat(); fb.koy(`cihazlar/${d}/durum/lastSeen`, Date.now() - 200000); await p.click("#back"); await p.click("#back"); await kadar("cevrimdisi uyarisi", async () => /çevrimdışı/.test(await p.yazi("alerts"))); await p.click("#plus"); await kadar("cevrimdisiyken verilen komut icin bilgi", async () => /Bağlanınca/.test(await p.yazi("toast")), 16); await p.cek("09-cevrimdisi"); A.ac(); await kadar("cihaz donunce komut uygulanir", () => D().targetTemp === 24.5, 20);
  await p.click("#goSet"); await p.click('[data-go="acc"]'); await p.cek("10-hesap"); await p.click("#logout"); await kadar("cikis", () => p.gor("login")); await p.reload(); await kadar("cikis kalici", () => p.gor("login")); await p.fill("#email", "ali@ornek.com"); await p.fill("#pass", "yanlis1"); await p.click("#loginBtn"); await kadar("yanlis sifre", async () => /hatalı/.test(await p.yazi("loginErr"))); await p.fill("#pass", "sifre123"); await p.click("#loginBtn"); await kadar("giris, cihaz duruyor", async () => await p.gor("home") && (await p.yazi("now")) === "21,0°", 15);
  await p.click("#goSet"); await p.click('[data-go="acc"]'); await p.fill("#delPw", "sifre123"); await p.click("#delGo"); await kadar("hesap silindi", async () => await p.gor("login") && !fb.hesap["ali@ornek.com"]); await bekle(3000);
  olmali("silinen hesaptan veri kalmadi", !JSON.stringify([fb.al("uyeler"), fb.al("cihazlar"), fb.al("kullanicilar")]).includes(d) && fb.al(`cihazlar/${d}`) == null); await kodAl(k1);
  olmali("sayfada hata yok " + konsol.join(" | "), !konsol.length); const r = fb.red.filter(x => x.y !== "" && !/^(cihazlar|uyeler)/.test(x.y)); olmali("beklenmeyen yetki reddi yok", !r.length); if (r.length) console.log(r);
  console.log(hata ? `${hata}/${n} test BAŞARISIZ` : `Uygulama: ${n} testin hepsi geçti`); if (hata) { await p.cek("hata-ali"); await q.cek("hata-ayse"); console.log(A.log.split("\n").filter(l => !/^\[durum/.test(l)).slice(-15).join("\n")); }
  await tar.close(); surecler.forEach(x => x.kill("SIGKILL")); process.exit(hata ? 1 : 0);
})().catch(e => { console.error(e); surecler.forEach(x => x.kill("SIGKILL")); process.exit(1); });
