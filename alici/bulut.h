// ===== TERMOFER - internet tarafi (Firebase) =====
// Ayri bir gorevde (cekirdek 0) calisir; internet yavaslasa ya da kopsa bile kombi kontrolu ve verici haberlesmesi beklemez.
// - Her cihaz ilk acilista kendi Firebase hesabini kendisi acar; kimlik sadece bu cihazin hafizasinda durur.
// - Sahibi yoksa 8 haneli eslestirme kodu uretir (verici ekraninda gorunur, uygulamaya girilir).
// - Komutlar canli akisla (SSE) gelir: tek acik baglanti, degisiklik aninda ulasir. Akis kurulamazsa 5 sn'de bir sorulur.
#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include "ayar.h"
#include "mantik.h"

namespace bulut {

// ---- loop() ile paylasilanlar (kilit altinda) ----
SemaphoreHandle_t kilit;
String gelenKomut, gidenDurum, gidenGecmis;
bool gelenVar = false, durumVar = false, gecmisVar = false;
char kod[9] = "";                          // gosterilecek eslestirme kodu ("" = yok)
volatile bool agHazir = false;             // Wi-Fi + internet kullanilabilir (loop yazar)
volatile bool bagli = false;               // Firebase oturumu acik
volatile bool uyeVar = false;              // cihazin en az bir kullanicisi var
volatile bool ayarSil = false;             // son kullanici ayrildi: loop ayarlari varsayilana dondursun

struct Kilit { Kilit() { xSemaphoreTake(kilit, portMAX_DELAY); } ~Kilit() { xSemaphoreGive(kilit); } };

// ---- gorevin kendi durumu ----
Preferences kasa;
String uid, jeton, yenileJeton;
uint32_t jetonBitis = 0, oturumTekrar = 0, oturumBekle = 5000;
WiFiClientSecure tls, akis;
HTTPClient http;
String tlsHost;
AkisAyristirici ayristir;
bool akisAcik = false, komutOku = false, uyelikBak = true, uyelikBiliniyor = false;
uint32_t akisSon = 0, akisTekrar = 0, akisBekle = 2000, sonUyelik = 0, sonKomutOku = 0, sonDurum = 0, kodZaman = 0;
uint32_t okuBekle = 150, yazBekle = 700;
double sonUye = -1;

bool gecti(uint32_t bas, uint32_t sure) { return millis() - bas >= sure; }

int istek(const char *yontem, const char *host, const String &yol, const String &govde, String *cevap, const char *tip = "application/json") {
  if (tlsHost != host) { http.end(); tls.stop(); tlsHost = host; }
  int k = -1;
  for (int deneme = 0; deneme < 2; deneme++) {
    bool eskiBaglanti = tls.connected();
    if (!http.begin(tls, host, 443, yol, true)) return -100;
    http.setReuse(true); http.setConnectTimeout(8000); http.setTimeout(8000);
    if (govde.length()) http.addHeader("Content-Type", tip);
    k = http.sendRequest(yontem, govde);
    if (k > 0 && k != 204) { String c = http.getString(); if (cevap) *cevap = c; }
    http.end();
    if (k > 0) return k;
    tls.stop();
    if (!eskiBaglanti) break;              // acik baglanti sunucuda kapanmissa bir kez taze baglantiyla dene
  }
  return k;
}

void hataYaz(const char *ne, int k, const String &c) {
  static uint32_t son = 0; static bool ilk = true;
  if (!ilk && !gecti(son, 5000)) return;
  ilk = false; son = millis();
  Serial.printf("[bulut] %s HATA %d %s\n", ne, k, k < 0 ? HTTPClient::errorToString(k).c_str() : c.substring(0, 160).c_str());
}

// ---- Firebase oturumu ----
String rastgele(int n, const char *abc, int m) { String s; for (int i = 0; i < n; i++) s += abc[esp_random() % m]; return s; }

void jetonAl(JsonDocument &d, const char *id, const char *yen, const char *kim, const char *sure) {
  jeton = d[id].as<const char *>(); String y = d[yen] | "", u = d[kim] | "";
  if (y.length() && y != yenileJeton) { yenileJeton = y; kasa.putString("yenile", y); }
  if (u != uid) { uid = u; kasa.putString("uid", u); uyelikBiliniyor = false; }
  long sn = atol(d[sure] | "3600"); if (sn < 600) sn = 600;
  jetonBitis = millis() + (uint32_t)(sn - 300) * 1000UL;
  akis.stop(); akisAcik = false; akisTekrar = millis(); uyelikBak = true;
}

bool oturumAc() {
  String c; JsonDocument d;
  if (yenileJeton.length()) {
    int k = istek("POST", "securetoken.googleapis.com", "/v1/token?key=" FB_API_KEY, "grant_type=refresh_token&refresh_token=" + yenileJeton, &c, "application/x-www-form-urlencoded");
    if (k == 200 && !deserializeJson(d, c) && d["id_token"].is<const char *>()) { jetonAl(d, "id_token", "refresh_token", "user_id", "expires_in"); return true; }
    hataYaz("oturum yenileme", k, c);
    if (k != 400 && k != 401 && k != 403) return false;     // internet sorunu: kimligi koru, sonra tekrar dene
    yenileJeton = "";
  }
  String ep = kasa.getString("eposta", ""), sf = kasa.getString("sifre", "");
  if (!ep.length()) {                                       // ilk acilis: bu cihaza ozel kimlik
    String mac = WiFi.macAddress(); mac.replace(":", ""); mac.toLowerCase();
    ep = "t" + mac + "-" + rastgele(8, "abcdefghijkmnpqrstuvwxyz23456789", 32) + "@" CIHAZ_ALAN;
    sf = rastgele(40, "ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnpqrstuvwxyz23456789", 56);
    kasa.putString("eposta", ep); kasa.putString("sifre", sf); kasa.putBool("kayitli", false);
  }
  bool kayitli = kasa.getBool("kayitli", false);
  JsonDocument g; g["email"] = ep; g["password"] = sf; g["returnSecureToken"] = true;
  String govde; serializeJson(g, govde);
  int k = istek("POST", "identitytoolkit.googleapis.com", kayitli ? "/v1/accounts:signInWithPassword?key=" FB_API_KEY : "/v1/accounts:signUp?key=" FB_API_KEY, govde, &c);
  DeserializationError je = deserializeJson(d, c);
  if (k == 200 && !je && d["idToken"].is<const char *>()) {
    if (!kayitli) { kasa.putBool("kayitli", true); Serial.println("[bulut] Cihaz hesabi acildi"); }
    jetonAl(d, "idToken", "refreshToken", "localId", "expiresIn"); return true;
  }
  String m = d["error"]["message"] | "";
  if (!kayitli && m.startsWith("EMAIL_EXISTS")) kasa.putBool("kayitli", true);
  else if (kayitli && (m.startsWith("INVALID_LOGIN_CREDENTIALS") || m.startsWith("EMAIL_NOT_FOUND"))) { kasa.remove("eposta"); Serial.println("[bulut] Cihaz hesabi silinmis, yenisi acilacak"); }
  else if (m.startsWith("OPERATION_NOT_ALLOWED") || m.startsWith("CONFIGURATION_NOT_FOUND") || m.startsWith("ADMIN_ONLY")) Serial.println("[bulut] Firebase'de e-posta/parola girisi KAPALI. Konsolda Authentication > Sign-in method > Email/Password acilmali.");
  hataYaz("oturum acma", k, c);
  return false;
}

// ---- Veritabani ----
int db(const char *yontem, const String &yol, const String &govde, String *cevap, const char *ek = "") {
  String c; int k = istek(yontem, FB_HOST, "/" + yol + ".json?auth=" + jeton + ek, govde, &c);
  if (k == 401 && c.indexOf("ermission") < 0) jeton = "";     // "izin yok" disindaki 401: jeton eskimis, yenile
  if (k != 200 && k != 204) hataYaz(yol.c_str(), k, c);
  if (cevap) *cevap = c;
  return k;
}
bool tamam(int k) { return k == 200 || k == 204; }

// ---- Eslestirme ----
void kodBirak(bool sil) {
  char eski[9]; { Kilit _; strcpy(eski, kod); kod[0] = 0; }
  if (sil && eski[0]) db("DELETE", String("eslesme/") + eski, "", nullptr);
}
void kodUret() {
  kodBirak(true);
  String y = rastgele(8, "23456789ABCDEFGHJKLMNPQRSTUVWXYZ", 32);
  kodZaman = millis();
  if (!tamam(db("PUT", "eslesme/" + y, "{\"dev\":\"" + uid + "\",\"z\":{\".sv\":\"timestamp\"}}", nullptr, "&print=silent"))) { kodZaman = millis() - 590000UL; return; }   // 10 sn sonra tekrar
  { Kilit _; strcpy(kod, y.c_str()); }
  Serial.printf("[bulut] ESLESTIRME KODU: %s-%s (uygulamada Cihaz Ekle)\n", y.substring(0, 4).c_str(), y.substring(4).c_str());
}

void uyelikKontrol() {
  sonUyelik = millis(); String c;
  if (db("GET", "uyeler/" + uid, "", &c, "&shallow=true") != 200) return;
  uyelikBak = false; c.trim();
  bool var = c != "null", once = uyelikBiliniyor ? uyeVar : kasa.getBool("sahipli", false);
  if (!var && once) {                        // son kullanici cihazi birakti: eski evin verisi yeni sahibine kalmasin
    if (!tamam(db("DELETE", "cihazlar/" + uid, "", nullptr))) { uyelikBak = true; return; }
    ayarSil = true; akis.stop(); akisAcik = false; Serial.println("[bulut] Cihaz birakildi, veriler silindi");
  }
  if (var != once) kasa.putBool("sahipli", var);
  if (var && !uyeVar) { kodBirak(false); komutOku = true; akisTekrar = millis(); Serial.println("[bulut] Cihaz bir kullaniciya bagli"); }
  uyeVar = var; uyelikBiliniyor = true;
}

// ---- Canli akis ----
bool akisAc() {
  String host = FB_HOST, yol = "/cihazlar/" + uid + "/komut.json?auth=" + jeton;
  for (int yonlendirme = 0; yonlendirme < 3; yonlendirme++) {
    akis.stop(); akis.setTimeout(8000);
    if (!akis.connect(host.c_str(), 443, 8000)) return false;
    akis.print("GET " + yol + " HTTP/1.1\r\nHost: " + host + "\r\nAccept: text/event-stream\r\nCache-Control: no-cache\r\nConnection: keep-alive\r\n\r\n");
    String s = akis.readStringUntil('\n'); int k = s.length() > 12 ? s.substring(9, 12).toInt() : 0; bool parcali = false; String yer;
    for (;;) {
      s = akis.readStringUntil('\n'); if (!s.length() && !akis.connected()) return false;
      s.trim(); if (!s.length()) break;
      String kucuk = s; kucuk.toLowerCase();
      if (kucuk.startsWith("location:")) { yer = s.substring(9); yer.trim(); }
      if (kucuk.startsWith("transfer-encoding:") && kucuk.indexOf("chunked") > 0) parcali = true;
    }
    if (k == 200) { ayristir.sifirla(parcali); return true; }
    if ((k == 307 || k == 302 || k == 301) && yer.startsWith("https://")) {
      int b = yer.indexOf('/', 8); if (b < 0) return false;
      host = yer.substring(8, b); yol = yer.substring(b);
      if (!host.endsWith(".firebaseio.com") && !host.endsWith(".firebasedatabase.app")) return false;   // jeton baska yere gitmesin
      continue;
    }
    if (k == 401) jeton = "";
    Serial.printf("[bulut] canli akis HATA %d\n", k); return false;
  }
  return false;
}
void akisServis() {
  if (!akisAcik) {
    if ((int32_t)(millis() - akisTekrar) < 0) return;
    if (akisAc()) { akisAcik = true; akisSon = millis(); Serial.println("[bulut] canli akis acik"); }
    else { akis.stop(); akisTekrar = millis() + akisBekle + esp_random() % 1000; akisBekle = min<uint32_t>(akisBekle * 2, 60000); }
    return;
  }
  uint8_t b[256]; int n; bool kapat = false;
  while (!kapat && (n = akis.available()) > 0) {
    n = akis.read(b, min<int>(n, sizeof(b))); if (n <= 0) break;
    akisSon = millis();
    for (int i = 0; i < n && !kapat; i++) switch (ayristir.ver((char)b[i])) {
      case AkisAyristirici::DEGISTI: komutOku = true; akisBekle = 2000; break;
      case AkisAyristirici::KAPANDI: kapat = true; uyelikBak = true; break;
      default: break;
    }
  }
  if (kapat || !akis.connected() || gecti(akisSon, 75000)) {   // sunucu 30 sn'de bir "canliyim" gonderir
    akis.stop(); akisAcik = false; akisTekrar = millis() + 500; Serial.println("[bulut] canli akis kapandi, yeniden baglanilacak");
  }
}

void komutAl() {
  String c; sonKomutOku = millis();
  if (db("GET", "cihazlar/" + uid + "/komut", "", &c) != 200) { okuBekle = 4000; return; }
  komutOku = false; okuBekle = 150;
  if (c.startsWith("null")) uyelikBak = true;               // sahibi verileri sildi: cihaz birakilmis olabilir
  JsonDocument f, d; f["uye"] = true;
  if (!deserializeJson(d, c, DeserializationOption::Filter(f))) { double u = d["uye"] | 0.0; if (sonUye >= 0 && u != sonUye) uyelikBak = true; sonUye = u; }
  Kilit _; gelenKomut = c; gelenVar = true;
}

void gonder() {
  String s; bool var;
  { Kilit _; var = durumVar; if (var) { s = gidenDurum; durumVar = false; } }
  if (var) {
    sonDurum = millis(); yazBekle = 700;
    if (!tamam(db("PUT", "cihazlar/" + uid + "/durum", s, nullptr, "&print=silent"))) { yazBekle = 5000; Kilit _; if (!durumVar) { gidenDurum = s; durumVar = true; } }
  }
  { Kilit _; var = gecmisVar; if (var) { s = gidenGecmis; gecmisVar = false; } }
  if (!var) return;
  sonDurum = millis(); yazBekle = 700;
  if (!tamam(db("PATCH", "cihazlar/" + uid + "/gecmis", s, nullptr, "&print=silent"))) { yazBekle = 5000; Kilit _; if (!gecmisVar) { gidenGecmis = s; gecmisVar = true; } }
}

void gorev(void *) {
  tls.useBuiltinCACertBundle(); tls.setHandshakeTimeout(12);
  akis.useBuiltinCACertBundle(); akis.setHandshakeTimeout(12);
  kasa.begin("kimlik", false);
  yenileJeton = kasa.getString("yenile", ""); uid = kasa.getString("uid", "");
  bool fabrika = kasa.getBool("fabrika", false);
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(20));
    if (!agHazir) { if (akisAcik || bagli) { akis.stop(); tls.stop(); akisAcik = false; bagli = false; } continue; }
    if (!jeton.length() || (int32_t)(millis() - jetonBitis) >= 0) {
      if ((int32_t)(millis() - oturumTekrar) < 0) continue;
      if (!oturumAc()) { bagli = false; jeton = ""; oturumTekrar = millis() + oturumBekle + esp_random() % 3000; oturumBekle = min<uint32_t>(oturumBekle * 2, 300000); continue; }
      oturumBekle = 5000;
    }
    bagli = true;
    if (fabrika) {                            // fabrika ayarina donus: kullanicilari ve veriyi buluttan sil
      if (!tamam(db("DELETE", "uyeler/" + uid, "", nullptr)) || !tamam(db("DELETE", "cihazlar/" + uid, "", nullptr))) { vTaskDelay(pdMS_TO_TICKS(5000)); continue; }
      fabrika = false; kasa.putBool("fabrika", false); kasa.putBool("sahipli", false); uyeVar = false; uyelikBiliniyor = false; uyelikBak = true;
    }
    if (uyelikBak ? (!uyelikBiliniyor || gecti(sonUyelik, 1000)) : gecti(sonUyelik, uyeVar ? 1800000UL : 4000UL)) uyelikKontrol();
    if (!uyelikBiliniyor) { vTaskDelay(pdMS_TO_TICKS(2000)); continue; }
    if (!uyeVar) { if (!kod[0] ? (kodZaman == 0 || gecti(kodZaman, 600000UL)) : gecti(kodZaman, 600000UL)) kodUret(); continue; }
    akisServis();
    if (jeton.length() && (komutOku ? gecti(sonKomutOku, okuBekle) : (!akisAcik && gecti(sonKomutOku, 5000)))) komutAl();
    if (jeton.length() && gecti(sonDurum, yazBekle)) gonder();
  }
}

void basla() {
  kilit = xSemaphoreCreateMutex();
  xTaskCreatePinnedToCore(gorev, "bulut", 12288, nullptr, 1, nullptr, 0);
}

}  // namespace bulut
