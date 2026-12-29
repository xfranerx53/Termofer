// Firebase güvenlik kurallarının testi:  cd test && npm i && npm run kurallar
const fs = require("fs"), path = require("path"), targaryen = require("targaryen");
const rules = JSON.parse(fs.readFileSync(path.join(__dirname, "../firebase-rules.json"), "utf8"));
const NOW = 1800000000000, TS = { ".sv": "timestamp" }, K1 = "ABCD2345", K2 = "WXYZ6789", K3 = "EFGH2345";
const u = uid => uid && { uid, provider: "password", token: { sub: uid } };
const D = "cihaz1", D2 = "cihaz2", ALI = "ali", VELI = "veli", KOTU = "kotu";
const uye = (rol, kod) => ({ rol, kod, ad: "x@y.z", z: TS });
const HEDEF = { t: 21.5, m: "manual", n: 5, z: TS };

const bos = { eslesme: { [K1]: { dev: D, z: NOW - 1000 }, [K3]: { dev: D, z: NOW - 1000000 } } };
const dolu = {
  uyeler: { [D]: { [ALI]: { rol: "sahip", kod: "x", ad: "ali", z: 1 }, [VELI]: { rol: "uye", kod: "x", ad: "veli", z: 1 } }, [D2]: { [KOTU]: { rol: "sahip", kod: "x", ad: "k", z: 1 } } },
  cihazlar: { [D]: { durum: { currentTemp: 21 }, komut: { hedef: { t: 20, m: "manual", n: 1, z: 1 } }, gecmis: { "03000000": { t: 20 } } }, [D2]: { durum: { currentTemp: 5 } } },
  kullanicilar: { [ALI]: { cihazlar: { [D]: { ad: "Ev" } } } },
  eslesme: { [K2]: { dev: D, z: NOW - 1000 } },
};
let n = 0, hata = 0;
const db = data => targaryen.database(rules, JSON.parse(JSON.stringify(data)), NOW);
function kontrol(ad, beklenen, sonuc) { n++; if (sonuc.allowed !== beklenen) { hata++; console.log("HATA:", ad, "| beklenen", beklenen, "\n", sonuc.info); } }
const oku = (ad, bek, data, kim, yol) => kontrol(ad, bek, db(data).as(u(kim)).read(yol, { now: NOW }));
const yaz = (ad, bek, data, kim, yol, v) => kontrol(ad, bek, db(data).as(u(kim)).write(yol, v, { now: NOW }));
const cok = (ad, bek, data, kim, v) => kontrol(ad, bek, db(data).as(u(kim)).update("/", v, { now: NOW }));

// --- Eşleştirme ---
const al = (kim, rol, kod, dev = D) => ({ [`uyeler/${dev}/${kim}`]: uye(rol, kod), [`eslesme/${kod}`]: null, [`kullanicilar/${kim}/cihazlar/${dev}`]: { ad: "Ev", z: 1 } });
cok("ilk kişi kodla sahip olur", true, bos, ALI, al(ALI, "sahip", K1));
cok("ilk kişi 'uye' olamaz (sahipsiz cihaz kalmasın)", false, bos, ALI, al(ALI, "uye", K1));
cok("kodsuz/yanlış kodla olmaz", false, bos, ALI, al(ALI, "sahip", K2));
cok("süresi geçmiş kodla olmaz", false, bos, ALI, al(ALI, "sahip", K3));
cok("kod silinmeden kullanılamaz (tek kullanımlık)", false, bos, ALI, { [`uyeler/${D}/${ALI}`]: uye("sahip", K1) });
cok("başka cihazın koduyla olmaz", false, bos, ALI, al(ALI, "sahip", K1, D2));
cok("başkası adına üye eklenemez", false, bos, KOTU, al(ALI, "sahip", K1));
cok("girişsiz olmaz", false, bos, null, al(ALI, "sahip", K1));
cok("davet koduyla aile üyesi", true, dolu, "ayse", al("ayse", "uye", K2));
cok("davetle 'sahip' olunamaz", false, dolu, "ayse", al("ayse", "sahip", K2));
yaz("cihaz kendi kodunu yazar", true, {}, D, `eslesme/${K1}`, { dev: D, z: TS });
yaz("başka cihaz adına kod yazılamaz", false, {}, KOTU, `eslesme/${K1}`, { dev: D, z: TS });
yaz("başka cihazın geçerli kodu ezilemez", false, bos, KOTU, `eslesme/${K1}`, { dev: KOTU, z: TS });
yaz("süresi geçmiş kod ezilebilir", true, bos, "cihaz9", `eslesme/${K3}`, { dev: "cihaz9", z: TS });
yaz("kod ileri tarihli yazılamaz", false, {}, D, `eslesme/${K1}`, { dev: D, z: NOW + 1e9 });
yaz("sahip davet kodu üretir", true, dolu, ALI, `eslesme/${K1}`, { dev: D, z: TS });
yaz("üye davet kodu üretemez", false, dolu, VELI, `eslesme/${K1}`, { dev: D, z: TS });
yaz("yabancı kod silemez", false, bos, KOTU, `eslesme/${K1}`, null);
yaz("cihaz kendi kodunu siler", true, bos, D, `eslesme/${K1}`, null);
yaz("biçimsiz kod olmaz", false, {}, D, "eslesme/abc", { dev: D, z: TS });
oku("kodlar listelenemez", false, bos, KOTU, "eslesme");
oku("tek kod okunur", true, bos, ALI, `eslesme/${K1}`);
oku("girişsiz kod okunamaz", false, bos, null, `eslesme/${K1}`);

// --- Veri gizliliği ---
for (const y of ["", "/durum", "/gecmis", "/komut"]) {
  oku("sahip okur" + y, true, dolu, ALI, `cihazlar/${D}${y}`); oku("üye okur" + y, true, dolu, VELI, `cihazlar/${D}${y}`);
  oku("yabancı okuyamaz" + y, false, dolu, KOTU, `cihazlar/${D}${y}`); oku("girişsiz okuyamaz" + y, false, dolu, null, `cihazlar/${D}${y}`);
  oku("başka cihaz okuyamaz" + y, false, dolu, D2, `cihazlar/${D}${y}`);
}
oku("kök okunamaz", false, dolu, ALI, "/"); oku("cihaz listesi okunamaz", false, dolu, ALI, "cihazlar"); oku("üye listesi (tümü) okunamaz", false, dolu, ALI, "uyeler");
oku("üyeler: üye görür", true, dolu, VELI, `uyeler/${D}`); oku("üyeler: cihaz görür", true, dolu, D, `uyeler/${D}`); oku("üyeler: yabancı göremez", false, dolu, KOTU, `uyeler/${D}`);
oku("kullanıcı kendi listesi", true, dolu, ALI, `kullanicilar/${ALI}`); oku("başkasının listesi", false, dolu, VELI, `kullanicilar/${ALI}`);
yaz("başkasının listesine yazamaz", false, dolu, KOTU, `kullanicilar/${ALI}/cihazlar/${D2}`, { ad: "x", z: 1 });

// --- Komut ve durum ---
yaz("üye hedef verir", true, dolu, VELI, `cihazlar/${D}/komut/hedef`, HEDEF);
yaz("yabancı hedef veremez", false, dolu, KOTU, `cihazlar/${D}/komut/hedef`, HEDEF);
yaz("cihaz komut yazamaz", false, dolu, D, `cihazlar/${D}/komut/hedef`, HEDEF);
yaz("35 derece olmaz", false, dolu, ALI, `cihazlar/${D}/komut/hedef`, { ...HEDEF, t: 35 });
yaz("bilinmeyen mod olmaz", false, dolu, ALI, `cihazlar/${D}/komut/hedef`, { ...HEDEF, m: "x" });
yaz("zaman uydurulamaz", false, dolu, ALI, `cihazlar/${D}/komut/hedef`, { ...HEDEF, z: 5 });
yaz("ayar yazılır", true, dolu, ALI, `cihazlar/${D}/komut/ayar`, { prog: "ozel", cwd: "0:1,7:0", cwe: "0:1", temps: { ev: 22, uyku: 20, disari: 18, kullanici: 21 }, awayEnabled: true, awayMinutes: 180, awayTemp: 17, windowDetect: false, calib: -0.4, boostUntil: 0, boostTemp: 24, holFrom: 0, holTo: 0, holTemp: 15 });
yaz("bilinmeyen ayar olmaz", false, dolu, ALI, `cihazlar/${D}/komut/ayar/xyz`, 1);
yaz("ev bilgisi yazılır", true, dolu, ALI, `cihazlar/${D}/ayar`, { preset: "ev", home: { name: "Ev", lat: 41, lon: 28, place: "Silivri" }, cost: { m3h: 1.5, price: 9.5 } });
const DURUM = { currentTemp: 21.4, humidity: 50, targetTemp: 22, base: 22, power: true, heating: false, mode: "program", lastSeen: TS, away: false, frost: false, fw: "2.0", n: 5, health: { noRise: false, runMin: 3, cycles: 1, rate: 1.5 } };
yaz("cihaz durum yazar", true, dolu, D, `cihazlar/${D}/durum`, DURUM);
yaz("üye durum yazamaz", false, dolu, ALI, `cihazlar/${D}/durum`, DURUM);
yaz("başka cihaz durum yazamaz", false, dolu, D2, `cihazlar/${D}/durum`, DURUM);
yaz("durum içine uzun metin olmaz", false, dolu, D, `cihazlar/${D}/durum/x`, "metin");
cok("cihaz geçmiş yazar, eskisini siler", true, dolu, D, { [`cihazlar/${D}/gecmis/03000001`]: { t: 21, h: 50, g: 22, o: 1 }, [`cihazlar/${D}/gecmis/02987041`]: null });
yaz("üye geçmiş yazamaz", false, dolu, ALI, `cihazlar/${D}/gecmis/03000001`, { t: 21 });
yaz("cihaz altına başka dal açılamaz", false, dolu, D, `cihazlar/${D}/baska`, { a: 1 });
yaz("köke yazılamaz", false, dolu, ALI, "baska", 1);

// --- Çıkarma / devir ---
yaz("sahip üyeyi çıkarır", true, dolu, ALI, `uyeler/${D}/${VELI}`, null);
yaz("üye kendisi ayrılır", true, dolu, VELI, `uyeler/${D}/${VELI}`, null);
yaz("üye sahibi çıkaramaz", false, dolu, VELI, `uyeler/${D}/${ALI}`, null);
yaz("sahip tek başına ayrılamaz (cihazı bırakmalı)", false, dolu, ALI, `uyeler/${D}/${ALI}`, null);
yaz("üye kendini sahip yapamaz", false, dolu, VELI, `uyeler/${D}/${VELI}/rol`, "sahip");
cok("sahip cihazı bırakır", true, dolu, ALI, { [`uyeler/${D}`]: null, [`cihazlar/${D}/komut/uye`]: 1, [`kullanicilar/${ALI}/cihazlar/${D}`]: null });
yaz("üye cihazı tümden bırakamaz", false, dolu, VELI, `uyeler/${D}`, null);
yaz("yabancı üyeleri silemez", false, dolu, KOTU, `uyeler/${D}`, null);
yaz("cihaz (fabrika ayarı) üyeleri siler", true, dolu, D, `uyeler/${D}`, null);
yaz("cihaz kendi verisini siler", true, dolu, D, `cihazlar/${D}`, null);
yaz("sahip cihaz verisini siler (hesap silme)", true, dolu, ALI, `cihazlar/${D}`, null);
yaz("üye cihaz verisini silemez", false, dolu, VELI, `cihazlar/${D}`, null);
yaz("yabancı cihaz verisini silemez", false, dolu, KOTU, `cihazlar/${D}`, null);
cok("sahip cihazı verisiyle bırakır", true, dolu, ALI, { [`uyeler/${D}`]: null, [`cihazlar/${D}`]: null, [`kullanicilar/${ALI}/cihazlar/${D}`]: null });

console.log(hata ? `${hata}/${n} test BAŞARISIZ` : `Kurallar: ${n} testin hepsi geçti`);
process.exit(hata ? 1 : 0);
