// ===== TERMOFER - ALICI (kombi yani) =====
// Verici ile ESP-NOW, internetle Firebase (bulut.h), kombi ile role. Kontrol mantigi: mantik.h
// Arduino-ESP32 core 3.x, kutuphane: ArduinoJson v7. Bolum semasi: "Minimal SPIFFS (1.9MB APP with OTA)"

#include <WiFi.h>
#include <esp_now.h>
#include <time.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include "mantik.h"
#include "protokol.h"
#include "bulut.h"

#define FW_VERSION       "2.0"
#if CONFIG_IDF_TARGET_ESP32C3   // ESP32-C3 Super Mini
#define RELAY_PIN        5
#define RESET_PIN        9      // karttaki BOOT tusu
#define LED_PIN          8
#define LED_YAN          LOW    // bu kartta mavi LED ters calisir
#else                           // klasik ESP32
#define RELAY_PIN        26
#define RESET_PIN        0      // karttaki BOOT tusu
#define LED_PIN          2
#define LED_YAN          HIGH
#endif
// BOOT tusu: kisa bas = yeni verici tanit, 5 sn = Wi-Fi sil, 15 sn = fabrika ayari
#define RELAY_ACTIVE_LOW true   // optokuplorlu role modulleri genelde LOW'da calisir
#define ESLES_SURE_MS    120000UL

struct Gelen { uint8_t mac[6]; uint8_t tip; uint8_t veri[40]; };   // Arduino on-tanimlari icin en ustte
enum WifiState { WST_CONNECTING, WST_CONNECTED, WST_PORTAL };

Termostat T;
Preferences prefs, durumKasa;     // "wifi": ag bilgisi   "durum": hedef, mod, ayarlar, verici adresi
uint32_t sonN = 0;                // uygulanan son komutun numarasi
String ayarMetin;                 // en son uygulanan ayarlar (JSON)
int8_t kalib = -128;              // vericiye giden sensor ofseti (-128 = henuz bilinmiyor)
uint32_t sonHareketEp = 0, sonPaket = 0;
uint16_t sonSira = 0;              // vericiden uygulanan son degisikligin numarasi

void led(bool yan) { digitalWrite(LED_PIN, yan ? LED_YAN : !LED_YAN); }
uint32_t epoch() { time_t t = time(nullptr); return t > 1700000000 ? (uint32_t)t : 0; }

// ================= Verici haberlesmesi (ESP-NOW) =================
QueueHandle_t kuyruk;
uint8_t vericiMac[6]; bool vericiVar = false;
uint32_t eslesBas = 0; bool eslesAcik = false;

void onRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  Gelen g; g.tip = paketTipi(data, len);
  if (!g.tip || len > (int)sizeof(g.veri)) return;
  memcpy(g.mac, info->src_addr, 6); memcpy(g.veri, data, len);
  xQueueSend(kuyruk, &g, 0);
}
bool esEkle(const uint8_t *mac) {
  if (esp_now_is_peer_exist(mac)) return true;
  esp_now_peer_info_t p = {}; memcpy(p.peer_addr, mac, 6); p.channel = 0; p.ifidx = WIFI_IF_STA; p.encrypt = false;
  return esp_now_add_peer(&p) == ESP_OK;
}

WifiState wifiState = WST_CONNECTING;

void vericiyeYaz() {
  if (!vericiVar) return;
  DurumPaketi p = {}; p.b = baslik(TIP_DURUM);
  p.target = T.etkinHedef(); p.power = T.acik(); p.heating = T.heating; p.calib = kalib; p.onay = sonSira;
  p.bulut = wifiState == WST_PORTAL ? BULUT_WIFI_KURULUM : bulut::bagli ? BULUT_VAR : BULUT_YOK;
  { bulut::Kilit _; memcpy(p.kod, bulut::kod, sizeof(p.kod)); }
  esp_now_send(vericiMac, (uint8_t *)&p, sizeof(p));
}

void vericiPaketi(const Gelen &g) {
  uint32_t ms = millis();
  if (g.tip == TIP_ESLES_ISTE) {          // yeni verici: henuz verici yoksa ya da BOOT tusuyla izin verildiyse kabul et
    bool ayni = vericiVar && !memcmp(g.mac, vericiMac, 6);
    if (vericiVar && !ayni && !eslesAcik) return;
    if (!ayni) {
      if (vericiVar) esp_now_del_peer(vericiMac);
      memcpy(vericiMac, g.mac, 6); vericiVar = true; eslesAcik = false; durumKasa.putBytes("verici", vericiMac, 6);
      Serial.printf("Verici eslesti: %02X:%02X:%02X:%02X:%02X:%02X\n", g.mac[0], g.mac[1], g.mac[2], g.mac[3], g.mac[4], g.mac[5]);
    }
    esEkle(vericiMac); EslesPaketi k = {baslik(TIP_ESLES_KABUL)}; esp_now_send(vericiMac, (uint8_t *)&k, sizeof(k));
    return;
  }
  if (g.tip != TIP_VERI || !vericiVar || memcmp(g.mac, vericiMac, 6)) return;   // sadece kendi vericimiz (komsununki degil)
  VeriPaketi v; memcpy(&v, g.veri, sizeof(v)); sonPaket = ms;
  T.olcum(v.temp, v.hum, ms);
  if (v.motion) { T.hareket(ms); sonHareketEp = epoch(); }
  if (v.changed && v.sira != sonSira) {   // ayni degisiklik onay gelene kadar tekrar tekrar gonderilir: bir kez uygula
    sonSira = v.sira; T.elle(v.target, v.power, ms, epoch());
    Serial.printf("Vericiden: hedef=%.1f guc=%d\n", v.target, v.power);
  }
  vericiyeYaz();
}

// ================= Komut ve durum (JSON) =================
void ayarUygula(JsonObject a) {
  Ayarlar y;
  if (!a.isNull()) {
    strlcpy(y.prog, a["prog"] | "tasarruf", sizeof(y.prog));
    y.temps[0] = a["temps"]["ev"] | 22.0f; y.temps[1] = a["temps"]["uyku"] | 20.0f; y.temps[2] = a["temps"]["disari"] | 18.0f;
    y.cwdN = dilimOku(a["cwd"] | "", y.cwd); y.cweN = dilimOku(a["cwe"] | "", y.cwe);
    y.awayEnabled = a["awayEnabled"] | false; y.awayMinutes = constrain((int)(a["awayMinutes"] | 180), 10, 1440); y.awayTemp = a["awayTemp"] | 17.0f;
    y.windowDetect = a["windowDetect"] | false; y.calib = a["calib"] | 0.0f;
    y.boostUntil = a["boostUntil"] | 0UL; y.boostTemp = a["boostTemp"] | 24.0f;
    y.holFrom = a["holFrom"] | 0UL; y.holTo = a["holTo"] | 0UL; y.holTemp = a["holTemp"] | 15.0f;
  }
  T.ayarla(y);
  int8_t k = (int8_t)constrain((int)lroundf(y.calib * 10.0f), -50, 50);
  if (k != kalib) { kalib = k; vericiyeYaz(); Serial.printf("Kalibrasyon ofseti: %.1f C\n", k / 10.0f); }
}

void komutUygula(const String &j) {
  JsonDocument d;
  if (deserializeJson(d, j)) return;
  String a; if (!d["ayar"].isNull()) serializeJson(d["ayar"], a);
  if (a != ayarMetin) { ayarMetin = a; durumKasa.putString("ayar", a); ayarUygula(d["ayar"].as<JsonObject>()); Serial.println("Ayarlar guncellendi"); }
  JsonObject h = d["hedef"]; uint32_t n = h["n"] | 0UL;
  if (h.isNull() || n == 0 || n == sonN) return;
  sonN = n; T.kaydet = true; T.degisti = true;
  float t = h["t"] | 21.0f; uint8_t m = modNo(h["m"] | "manual"); uint32_t z = (uint32_t)((h["z"] | 0.0) / 1000.0);
  bool ok = T.komut(t, m, z, millis(), epoch());
  Serial.printf("Uygulamadan: hedef=%.1f mod=%s%s\n", t, modAdi(m), ok ? "" : " (eski komut, atlandi)");
  vericiyeYaz();
}

void durumHazirla() {
  JsonDocument d; uint32_t ms = millis();
  if (T.taze(ms)) { d["currentTemp"] = roundf(T.temp * 10) / 10; if (!isnan(T.hum)) d["humidity"] = roundf(T.hum * 10) / 10; }
  d["targetTemp"] = T.etkinHedef(); d["base"] = T.hedef; d["power"] = T.acik(); d["mode"] = modAdi(T.mod); d["heating"] = T.heating;
  d["lastSeen"][".sv"] = "timestamp"; d["n"] = sonN; d["sensor"] = T.taze(ms);
  d["away"] = T.away; d["lastMotion"] = sonHareketEp; d["frost"] = T.frost; d["windowOpen"] = T.windowOpen; d["preheat"] = T.preheat;
  d["boostOn"] = T.boostOn; d["holOn"] = T.holOn; d["rssi"] = WiFi.RSSI(); d["uptime"] = ms / 1000; d["fw"] = FW_VERSION;
  JsonObject h = d["health"].to<JsonObject>();
  h["noRise"] = T.noRise; h["runMin"] = T.bugunDakika(ms); h["cycles"] = T.cyclesToday; h["rate"] = roundf(T.heatRate * 100) / 100;
  String s; serializeJson(d, s);
  bulut::Kilit _; bulut::gidenDurum = s; bulut::durumVar = true;
}

// Gecmis kaydi: 10 dk'da bir; 90 gunden eskisi ayni anda silinir
void gecmisHazirla() {
  static uint32_t sonKova = 0; uint32_t ep = epoch(), b = ep / 600;
  if (!ep || b == sonKova || !T.taze(millis())) return;
  sonKova = b;
  char y[12], e[12]; snprintf(y, sizeof(y), "%08u", (unsigned)b); snprintf(e, sizeof(e), "%08u", (unsigned)(b - 90 * 144));
  JsonDocument d; JsonObject k = d[y].to<JsonObject>();
  k["t"] = roundf(T.temp * 10) / 10; if (!isnan(T.hum)) k["h"] = roundf(T.hum * 10) / 10; k["g"] = T.etkinHedef(); k["o"] = T.heating ? 1 : 0;
  d[e] = nullptr;
  String s; serializeJson(d, s);
  bulut::Kilit _; bulut::gidenGecmis = s; bulut::gecmisVar = true;
}

void hafizaOku() {
  T.hedef = hedefSinirla(durumKasa.getFloat("hedef", 21.0f)); T.mod = durumKasa.getUChar("mod", MOD_MANUEL);
  T.boostSeen = durumKasa.getUInt("artirma", 0); T.yerelDegisim = durumKasa.getUInt("yerel", 0); T.heatRate = sinirla(durumKasa.getFloat("hiz", 1.5f), 0.3f, 6.0f);
  sonN = durumKasa.getUInt("n", 0);
  ayarMetin = durumKasa.getString("ayar", "");
  JsonDocument d; if (ayarMetin.length() && !deserializeJson(d, ayarMetin)) ayarUygula(d.as<JsonObject>());   // internet olmadan da program calissin
  if (durumKasa.getBytesLength("verici") == 6) { durumKasa.getBytes("verici", vericiMac, 6); vericiVar = true; }
  T.kaydet = false;
}
void hafizaYaz() {                         // art arda basislarda hafizayi yipratmamak icin 3 sn'de bir
  static uint32_t son = 0;
  if (!T.kaydet || millis() - son < 3000) return;
  son = millis(); T.kaydet = false;
  durumKasa.putFloat("hedef", T.hedef); durumKasa.putUChar("mod", T.mod); durumKasa.putUInt("artirma", T.boostSeen);
  durumKasa.putUInt("yerel", T.yerelDegisim); durumKasa.putFloat("hiz", T.heatRate); durumKasa.putUInt("n", sonN);
}

// ================= WiFi KURULUM (telefonla ag secme) =================
// Kayitli ag yoksa / bulunamazsa "Termofer-Kurulum-XXXX" agi acilir. Telefonla baglan, acilan sayfadan agi sec.
WebServer server(80);
DNSServer dns;
String savedSsid, savedPass, apAdi;
unsigned long stateSince = 0, lostSince = 0, lastHttp = 0, retryAt = 0, retryStart = 0;
bool retrying = false, ntpStarted = false, dusukGuc = false;

String esc(String s) {
  s.replace("&", "&amp;"); s.replace("<", "&lt;"); s.replace(">", "&gt;"); s.replace("\"", "&quot;");
  return s;
}

void handleRoot() {
  lastHttp = millis();
  String h = "<!doctype html><html lang=tr><head><meta charset=utf-8><meta name=viewport content=\"width=device-width,initial-scale=1\"><title>Termofer Wi-Fi</title>"
             "<style>body{font-family:system-ui,sans-serif;max-width:420px;margin:auto;padding:16px;background:#121212;color:#eee}"
             "h2{margin-top:0}.n{padding:12px;margin:6px 0;background:#222;border-radius:8px}"
             "input,button{width:100%;box-sizing:border-box;padding:12px;margin:6px 0;border-radius:8px;border:0;font-size:16px}"
             "button{background:#ff5733;color:#fff;font-weight:bold}a{color:#ffab40}small{color:#999}</style></head><body>"
             "<h2>Termofer Wi-Fi Kurulumu</h2><p>Bağlanmak istediğin ağa dokun, şifreyi yaz ve kaydet.</p>";
  int n = WiFi.scanComplete();
  if (n > 0) {
    String seen;
    for (int i = 0; i < n; i++) {
      String ss = WiFi.SSID(i);
      if (ss.length() == 0 || seen.indexOf("\n" + ss + "\n") >= 0) continue;
      seen += "\n" + ss + "\n";
      h += "<div class=n data-s=\"" + esc(ss) + "\">" + esc(ss) + " <small>(" + String(WiFi.RSSI(i)) + " dBm)" +
           (WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "" : " 🔒") + "</small></div>";
    }
  } else {
    h += "<p><small>Ağ bulunamadı. Aşağıdan yeniden tara veya ağ adını elle yaz.</small></p>";
  }
  h += "<form method=POST action=/save><input id=ssid name=ssid placeholder=\"Ağ adı\" required>"
       "<input id=pass name=pass type=password placeholder=\"Şifre\"><button>Kaydet ve bağlan</button></form>"
       "<a href=/scan>Ağları yeniden tara</a><p><small>Sadece 2.4 GHz ağlar görünür.</small></p>"
       "<script>document.querySelectorAll('.n').forEach(function(e){e.onclick=function(){"
       "document.getElementById('ssid').value=e.dataset.s;document.getElementById('pass').focus()}})</script></body></html>";
  server.send(200, "text/html; charset=utf-8", h);
}
void handleScan() {
  lastHttp = millis();
  WiFi.scanDelete();
  WiFi.scanNetworks();
  server.sendHeader("Location", "/");
  server.send(302, "text/plain", "");
}
void handleSave() {
  lastHttp = millis();
  String ssid = server.arg("ssid"), pass = server.arg("pass");
  if (ssid.length() == 0) { server.sendHeader("Location", "/"); server.send(302, "text/plain", ""); return; }
  prefs.putString("ssid", ssid);
  prefs.putString("pass", pass);
  server.send(200, "text/html; charset=utf-8",
              "<!doctype html><meta charset=utf-8><meta name=viewport content=\"width=device-width,initial-scale=1\">"
              "<body style=\"font-family:sans-serif;padding:24px;background:#121212;color:#eee\"><h2>Kaydedildi ✓</h2>"
              "<p>Cihaz yeniden başlıyor ve ağa bağlanıyor. Oda ünitesinin ekranında eşleştirme kodu çıkınca uygulamada <b>Cihaz Ekle</b> sayfasına yaz. "
              "Bağlanamazsa <b>" + apAdi + "</b> ağı yeniden açılır.</p></body>");
  delay(1500);
  ESP.restart();
}

void startPortal() {
  wifiState = WST_PORTAL; bulut::agHazir = false;
  lastHttp = millis(); retrying = false; retryAt = millis() + 60000;
  WiFi.disconnect();
  WiFi.mode(WIFI_AP_STA); WiFi.setSleep(false);
  WiFi.softAP(apAdi.c_str());
  delay(200);
  dns.start(53, "*", WiFi.softAPIP());
  server.on("/", handleRoot);
  server.on("/scan", handleScan);
  server.on("/save", HTTP_POST, handleSave);
  server.onNotFound(handleRoot);           // telefonun "oturum ac" penceresini tetikler
  server.begin();
  WiFi.scanNetworks();
  Serial.printf("WiFi kurulum portali ACIK: telefonda '%s' agina baglan (192.168.4.1)\n", apAdi.c_str());
}

void onConnected() {
  wifiState = WST_CONNECTED; lostSince = 0;
  Serial.printf("WiFi baglandi: %s  IP: %s  kanal: %d\n", WiFi.SSID().c_str(), WiFi.localIP().toString().c_str(), (int)WiFi.channel());
  if (!ntpStarted) { configTime(TZ_OFFSET_S, 0, "pool.ntp.org", "time.google.com"); ntpStarted = true; }
}

void tusKontrol() {
  static uint32_t bas = 0;
  if (digitalRead(RESET_PIN) == LOW) {
    if (!bas) bas = millis() | 1;
    uint32_t s = millis() - bas;           // 5 sn: LED sabit yanar, 15 sn: hizli yanip soner
    if (s > 15000) led((millis() / 60) % 2); else if (s > 5000) led(true);
    return;
  }
  if (!bas) return;
  uint32_t s = millis() - bas; bas = 0;    // islem tus BIRAKILINCA yapilir (basiliyken reset olursa ESP32 yukleme moduna girer)
  if (s > 15000) {
    Serial.println("FABRIKA AYARI: kullanicilar, ayarlar, verici ve Wi-Fi siliniyor");
    prefs.clear(); durumKasa.clear();
    Preferences k; k.begin("kimlik", false); k.putBool("fabrika", true); k.end();   // buluttaki veriyi baglaninca siler
    delay(300); ESP.restart();
  } else if (s > 5000) {
    Serial.println("Wi-Fi ayarlari silindi"); prefs.clear(); delay(300); ESP.restart();
  } else if (s > 50) {
    eslesAcik = true; eslesBas = millis(); Serial.println("Yeni verici 2 dakika boyunca tanitilabilir");
  }
}

void wifiTask() {
  switch (wifiState) {
    case WST_CONNECTING:
      led((millis() / 250) % 2);
      if (WiFi.status() == WL_CONNECTED) onConnected();
#if CONFIG_IDF_TARGET_ESP32C3
      // Bazi Super Mini kartlarin anteni tam gucte baglanamaz: 10 sn'de olmadiysa dusuk gucle bir kez dene
      else if (!dusukGuc && millis() - stateSince > 10000) {
        dusukGuc = true; WiFi.disconnect(); WiFi.setTxPower(WIFI_POWER_8_5dBm); WiFi.begin(savedSsid.c_str(), savedPass.c_str());
        stateSince = millis(); Serial.println("Baglanamadi, dusuk yayin gucuyle deneniyor");
      }
#endif
      else if (millis() - stateSince > 25000) { Serial.println("Kayitli ag bulunamadi/baglanilamadi"); startPortal(); }
      break;
    case WST_CONNECTED:
      led(false);
      if (WiFi.status() == WL_CONNECTED) lostSince = 0;
      else {
        if (lostSince == 0) lostSince = millis();
        if (millis() - lostSince > 120000) { Serial.println("WiFi 2 dk'dir yok"); startPortal(); }
      }
      break;
    case WST_PORTAL:
      led((millis() / 100) % 2);
      dns.processNextRequest();
      server.handleClient();
      if (WiFi.status() == WL_CONNECTED) { hafizaYaz(); ESP.restart(); }   // kayitli ag geri geldi (ornegin modem gec acildi)
      // Kayitli ag varsa ve portalda kimse yoksa dakikada bir 15 sn tekrar dene
      if (savedSsid.length() && WiFi.softAPgetStationNum() == 0 && millis() - lastHttp > 60000) {
        if (!retrying && millis() > retryAt) { WiFi.begin(savedSsid.c_str(), savedPass.c_str()); retrying = true; retryStart = millis(); }
        else if (retrying && millis() - retryStart > 15000) { WiFi.disconnect(); retrying = false; retryAt = millis() + 60000; }
      }
      break;
  }
  bulut::agHazir = wifiState == WST_CONNECTED && WiFi.status() == WL_CONNECTED;
}

void setup() {
  digitalWrite(RELAY_PIN, RELAY_ACTIVE_LOW ? HIGH : LOW);
  pinMode(RELAY_PIN, OUTPUT);
  digitalWrite(RELAY_PIN, RELAY_ACTIVE_LOW ? HIGH : LOW);
  Serial.begin(115200);
#if CONFIG_IDF_TARGET_ESP32C3
  Serial.setTxTimeoutMs(0);   // USB'de bilgisayar yokken yazi beklemesin
#endif
  pinMode(RESET_PIN, INPUT_PULLUP);
  pinMode(LED_PIN, OUTPUT);
  Serial.printf("\nTERMOFER alici v%s\n", FW_VERSION);

  prefs.begin("wifi", false); durumKasa.begin("durum", false);
  savedSsid = prefs.getString("ssid", ""); savedPass = prefs.getString("pass", "");
  kuyruk = xQueueCreate(8, sizeof(Gelen));
  bulut::basla();
  hafizaOku();

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);      // ONEMLI: guc tasarrufu acikken radyo ara ara uyur ve vericinin paketleri kaybolur ("BAGLANTI YOK")
  String mac = WiFi.macAddress(); mac.replace(":", ""); apAdi = "Termofer-Kurulum-" + mac.substring(8);

  // ESP-NOW internet beklemeden hemen baslar: Wi-Fi olmasa da verici-role haberlesmesi (kombi) calisir
  if (esp_now_init() != ESP_OK) { Serial.println("ESP-NOW hata"); ESP.restart(); }
  esp_now_register_recv_cb(onRecv);
  if (vericiVar) esEkle(vericiMac); else Serial.println("Henuz verici tanimli degil: ilk acilan verici otomatik eslesir");

  if (savedSsid.length()) {
    Serial.printf("Kayitli aga baglaniliyor: %s\n", savedSsid.c_str());
    WiFi.begin(savedSsid.c_str(), savedPass.c_str());
    wifiState = WST_CONNECTING; stateSince = millis();
  } else {
    Serial.println("Kayitli WiFi yok.");
    startPortal();
  }
  T.hareket(millis());       // acilista evde biri var say
}

void loop() {
  tusKontrol(); wifiTask();
  if (eslesAcik && millis() - eslesBas > ESLES_SURE_MS) eslesAcik = false;

  Gelen g; while (xQueueReceive(kuyruk, &g, 0) == pdTRUE) vericiPaketi(g);

  String k; bool var;
  { bulut::Kilit _; var = bulut::gelenVar; if (var) { k = bulut::gelenKomut; bulut::gelenVar = false; } }
  if (var) komutUygula(k);
  if (bulut::ayarSil) {      // son kullanici ayrildi: eski evin ayarlari kalmasin (verici eslesmesi ve Wi-Fi kalir)
    bulut::ayarSil = false; ayarMetin = ""; durumKasa.remove("ayar"); ayarUygula(JsonObject()); sonN = 0; T.elle(21.0f, true, millis(), epoch());
  }

  static bool oncekiIsi = false; static uint32_t sonDurum = 0, sonTeshis = 0;
  T.calis(millis(), epoch());
  bool seviye = RELAY_ACTIVE_LOW ? !T.heating : T.heating;
  digitalWrite(RELAY_PIN, seviye ? HIGH : LOW);
  if (T.heating != oncekiIsi) { oncekiIsi = T.heating; vericiyeYaz(); }

  static float sonT = NAN;   // durum: bir sey degisince hemen, oda sicakligi 0.1 C oynayinca en cok 5 sn'de bir, hicbir sey olmasa 30 sn'de bir
  bool tDegisti = !isnan(T.temp) && !(fabsf(T.temp - sonT) < 0.05f) && millis() - sonDurum > 5000;
  if (T.degisti || tDegisti || millis() - sonDurum > 30000) { T.degisti = false; sonDurum = millis(); sonT = T.temp; durumHazirla(); }
  gecmisHazirla(); hafizaYaz();

  if (millis() - sonTeshis > 5000) {
    sonTeshis = millis();
    Serial.printf("[durum] wifi=%s kanal=%d rssi=%d bulut=%s uye=%s verici=%s sonPaket=%lu ms once | oda=%.1f hedef=%.1f %s | bos bellek=%u\n",
                  WiFi.status() == WL_CONNECTED ? "BAGLI" : "YOK", (int)WiFi.channel(), (int)WiFi.RSSI(), bulut::bagli ? "BAGLI" : "YOK", bulut::uyeVar ? "VAR" : "YOK",
                  vericiVar ? "VAR" : "YOK", sonPaket ? (unsigned long)(millis() - sonPaket) : 0UL, T.temp, T.etkinHedef(), T.heating ? "ISITIYOR" : "bekliyor", (unsigned)ESP.getFreeHeap());
  }
  delay(2);
}
