// ===== TERMOFER - VERICI (oda ici) =====
// DHT22 + OLED + 3 tus (+ / - / ac-kapa) + PIR hareket sensoru (HC-SR501) + 433 MHz kumanda, ESP-NOW ile aliciya baglanir.
// Alici adresi koda YAZILMAZ: ilk acilista yakindaki tanitilmamis alici ile otomatik eslesir ve hatirlar.
// Karttaki BOOT tusu 5 sn basili tutulursa alici unutulur (baska aliciyla eslestirmek icin).
// Arduino-ESP32 core 3.x, kutuphaneler: DHT sensor library, Adafruit SSD1306, Adafruit GFX, rc-switch

#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <DHT.h>
#include <RCSwitch.h>     // Kutuphane Yoneticisi: "rc-switch" (sui77)
#include <Preferences.h>
#include "protokol.h"

#define FW_VERSION "2.0"
#if CONFIG_IDF_TARGET_ESP32C3   // ESP32-C3 Super Mini
#define ESLES_PIN 9
#define DHT_PIN   4
#define BTN_UP    0
#define BTN_DOWN  1
#define BTN_POWER 3
#define PIR_PIN   7
#define RF_PIN    10
#define SDA_PIN   5
#define SCL_PIN   6
#else                           // klasik ESP32
#define ESLES_PIN 0
#define DHT_PIN   4
#define BTN_UP    32
#define BTN_DOWN  33
#define BTN_POWER 25
#define PIR_PIN   27
#define RF_PIN    13
#define SDA_PIN   21
#define SCL_PIN   22
#endif
// ESLES: BOOT tusu. BTN: tusun diger ucu GND. PIR: HC-SR501 OUT (hareket varken HIGH). RF: 433 MHz alicinin DATA ucu (modul 3V3'ten)
#define PIR_ENABLED 1  // 0: PIR yok / kapali
#define PIR_WARMUP_MS 60000  // sensor acilista ~1 dk kararsiz: bu sure hareket sayilmaz
#define RF_ENABLED 1   // 0: 433 MHz kumanda alicisi yok / kapali
#define RF_D_TEMP 22.0f  // D tusu: bu sicakliga ayarla ve ac
#define TEMP_OFFSET 0.0f  // sensor kalibrasyonu: gercek termometreyle fark varsa buraya yaz (ornek -0.7)
#define TEMP_MIN  10.0f
#define TEMP_MAX  30.0f
#define TEMP_STEP 0.5f
#define BTN_POLARITY 2   // 0: OTOMATIK (acilista tuslara DOKUNMA; bosta okunan seviye "basilmamis" kabul edilir)  1: basinca HIGH  2: basinca LOW
#define HOLD_REPEAT 0   // 1 yaparsan artir/azalt basili tutunca tekrar eder
#define DEBUG_PINS  0   // Serial'e saniyede bir tus pin durumlarini yazar (ham deger; basili seviye BTN_ACTIVE_HIGH'a gore degisir)

DHT dht(DHT_PIN, DHT22);
Adafruit_SSD1306 oled(128, 64, &Wire, -1);

uint8_t aliciMac[6]; bool aliciVar = false;      // eslesilen alici (kalici saklanir)
const uint8_t HERKES[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
Preferences agPrefs;

struct { float target = 21.0f; uint8_t power = 1, changed = 0; uint16_t sira = 0; bool hedefDegisti = false; } tx;
bool motionPending = false, pirWas = false;
DurumPaketi rx = {};
volatile bool rxFlag = false, eslesFlag = false;
volatile unsigned long lastReply = 0;
uint8_t eslesMac[6];
uint8_t bulutDurum = BULUT_YOK; char kod[9] = "";   // alicinin internet durumu ve uygulamaya girilecek eslestirme kodu

float temp = NAN, hum = NAN;
int8_t calibTenth = 0;   // uygulamadan gelen DHT22 kalibrasyonu (kalici saklanir)
Preferences calPrefs;
bool heating = false;
uint8_t channel = 1;
unsigned long lastSend = 0, lastRead = 0, lastPress = 0, lastScan = 0, lastDraw = 0;
unsigned long btnLast[3] = {0, 0, 0};
const uint8_t btnPins[3] = {BTN_UP, BTN_DOWN, BTN_POWER};

#if RF_ENABLED
// --- 433 MHz kumanda: A=+ B=- C=ac/kapa D=RF_D_TEMP. Kodlar ilk acilista kumandadan OGRENILIR ve kalici saklanir ---
RCSwitch rf; Preferences prefs;
const unsigned long RF_DEFAULT[4] = {753832, 753828, 753826, 753825};   // senin kumandanin A,B,C,D kodlari (rf_test ile okundu)
unsigned long rfCode[4] = {0, 0, 0, 0}, rfKeyT[4] = {0, 0, 0, 0}, rfLastVal = 0, rfLastT = 0;
uint8_t rfCnt = 0; int learnStep = -1;   // -1: normal, 0..3: o tusu ogreniyor
#endif

bool isLinked() { return aliciVar && lastReply != 0 && millis() - lastReply < 10000; }   // alici 2 sn'de bir cevap verir

void onRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  uint8_t t = paketTipi(data, len);
  if (t == TIP_ESLES_KABUL && !aliciVar) { memcpy(eslesMac, info->src_addr, 6); eslesFlag = true; }
  if (t == TIP_DURUM && aliciVar && !memcmp(info->src_addr, aliciMac, 6)) {
    memcpy(&rx, data, sizeof(rx));
    lastReply = millis();
    rxFlag = true;
  }
}

bool esEkle(const uint8_t *mac) {
  if (esp_now_is_peer_exist(mac)) return true;
  esp_now_peer_info_t p = {}; memcpy(p.peer_addr, mac, 6); p.channel = 0; p.ifidx = WIFI_IF_STA; p.encrypt = false;   // kanal 0 = mevcut kanal
  return esp_now_add_peer(&p) == ESP_OK;
}

void sendNow() {
  lastSend = millis();
  if (!aliciVar) { EslesPaketi e = {baslik(TIP_ESLES_ISTE)}; esp_now_send(HERKES, (uint8_t *)&e, sizeof(e)); return; }
  VeriPaketi p; p.b = baslik(TIP_VERI);
  p.temp = temp; p.hum = hum; p.target = tx.hedefDegisti ? tx.target : NAN; p.power = tx.power; p.changed = tx.changed; p.sira = tx.sira; p.motion = motionPending ? 1 : 0;
  esp_now_send(aliciMac, (uint8_t *)&p, sizeof(p));
  motionPending = false;   // PIR hala HIGH ise loop() tekrar isaretler
}

// PIR: hareket varken isaretle, ilk algilamada paketi hemen gonder (en fazla saniyede 1)
void handlePir() {
#if PIR_ENABLED
  if (millis() < PIR_WARMUP_MS) return;
  if (digitalRead(PIR_PIN) == HIGH) {
    motionPending = true;
    if (!pirWas) {
      pirWas = true;
      Serial.println("PIR: hareket");
      if (millis() - lastSend > 1000) sendNow();
    }
  } else {
    pirWas = false;
  }
#endif
}

void setChannel(uint8_t ch) {
  esp_wifi_set_channel(ch, WIFI_SECOND_CHAN_NONE);
}

bool bActiveHigh[3];
inline bool isPressed(int i) { return digitalRead(btnPins[i]) == (bActiveHigh[i] ? HIGH : LOW); }

// --- Tus yonetimi: 30 ms debounce, her basista tek islem, +/- icin 0.5 sn sonra tekrar ---
bool bRaw[3], bState[3], bBlocked[3];
unsigned long bT[3], bPressT[3], bRepT[3];

void applyButton(int i) {
  if (i == 0) tx.target = min(TEMP_MAX, tx.target + TEMP_STEP);
  if (i == 1) tx.target = max(TEMP_MIN, tx.target - TEMP_STEP);
  if (i == 2) tx.power = !tx.power;
  if (i == 3) { tx.target = RF_D_TEMP; tx.power = 1; }
  if (!tx.changed) tx.hedefDegisti = false;            // onceki degisiklik onaylandi: yeni degisiklik basliyor
  if (i != 2) tx.hedefDegisti = true;
  tx.changed = 1; tx.sira = (uint16_t)(esp_random() | 1);
  lastPress = millis();
  sendNow();
}

#if RF_ENABLED
void rfBegin() {
  prefs.begin("rf", false);
  bool ok = true;
  for (int i = 0; i < 4; i++) { char k[3] = {'k', (char)('0' + i), 0}; rfCode[i] = prefs.getULong(k, RF_DEFAULT[i]); if (!rfCode[i]) ok = false; }
  learnStep = ok ? -1 : 0;
  rf.enableReceive(digitalPinToInterrupt(RF_PIN));
  Serial.printf("RF hazir. %s\n", ok ? "Kumanda kodlari kayitli." : "Kumanda ogrenme modu: once A tusuna bas.");
}

void handleRf() {
  if (Serial.available() && Serial.read() == 'L') { learnStep = 0; Serial.println("RF ogrenme basladi: A tusuna bas"); }
  if (!rf.available()) return;
  unsigned long val = rf.getReceivedValue(); unsigned int bits = rf.getReceivedBitlength();
  unsigned int proto = rf.getReceivedProtocol(); rf.resetAvailable();
  if (val == 0 || bits < 12) return;
  unsigned long now = millis();
  if (val == rfLastVal && now - rfLastT < 400) { if (rfCnt < 255) rfCnt++; } else { rfLastVal = val; rfCnt = 1; }
  rfLastT = now;
  if (learnStep >= 0 && rfCnt < 2) return;   // sadece OGRENIRKEN gurultuyu ele (2 kez gelmeli); bilinen kod ilk alista calisir
  if (learnStep >= 0) {
    if (rfCnt != 2) return;
    for (int i = 0; i < learnStep; i++) if (rfCode[i] == val) return;   // ayni basisin tekrari
    rfCode[learnStep] = val;
    Serial.printf("Tus %c ogrenildi: %lu (%u bit, protokol %u)\n", 'A' + learnStep, val, bits, proto);
    if (++learnStep >= 4) {
      for (int i = 0; i < 4; i++) { char k[3] = {'k', (char)('0' + i), 0}; prefs.putULong(k, rfCode[i]); }
      learnStep = -1; Serial.println("Kumanda kaydedildi.");
    }
    return;
  }
  for (int k = 0; k < 4; k++) {
    if (rfCode[k] != val) continue;
    if (now - rfKeyT[k] < (k < 2 ? 300UL : 700UL)) return;   // A/B basili tutunca hizli, C/D tek tek
    rfKeyT[k] = now;
    Serial.printf("Kumanda %c\n", 'A' + k);
    applyButton(k);
    return;
  }
}
#endif

void initButtons() {
  for (int i = 0; i < 3; i++)
    pinMode(btnPins[i], BTN_POLARITY == 1 ? INPUT_PULLDOWN : BTN_POLARITY == 2 ? INPUT_PULLUP : INPUT);
  delay(150);
  for (int i = 0; i < 3; i++) {
    int high = 0;
    for (int k = 0; k < 20; k++) { high += digitalRead(btnPins[i]); delay(2); }
    if (BTN_POLARITY == 1) bActiveHigh[i] = true;
    else if (BTN_POLARITY == 2) bActiveHigh[i] = false;
    else bActiveHigh[i] = (high < 10);          // bosta LOW ise basinca HIGH gelir
    bRaw[i] = bState[i] = false;
    bBlocked[i] = (high > 2 && high < 18);     // kararsiz okuma: kablo bagli degil / yanlis
    Serial.printf("GPIO%d: bosta=%s, basinca=%s%s\n", btnPins[i], bActiveHigh[i] ? "LOW" : "HIGH",
                  bActiveHigh[i] ? "HIGH" : "LOW", bBlocked[i] ? "  UYARI: okuma kararsiz, kabloyu kontrol et!" : "");
  }
}

void handleButtons() {
  for (int i = 0; i < 3; i++) {
    bool raw = isPressed(i);
    if (raw != bRaw[i]) { bRaw[i] = raw; bT[i] = millis(); }
    if (millis() - bT[i] >= 30 && raw != bState[i]) {
      bState[i] = raw;
      Serial.printf("Tus GPIO%d: %s\n", btnPins[i], raw ? "BASILDI" : "BIRAKILDI");
      if (!raw) bBlocked[i] = false;
      else if (!bBlocked[i]) { bPressT[i] = bRepT[i] = millis(); applyButton(i); }
    }
    if (HOLD_REPEAT && i < 2 && bState[i] && !bBlocked[i] && millis() - bPressT[i] > 500 && millis() - bRepT[i] > 150) {
      bRepT[i] = millis();
      applyButton(i);
    }
  }
}

void draw() {
  oled.clearDisplay();
  oled.setTextColor(WHITE);
#if RF_ENABLED
  if (learnStep >= 0) {
    oled.setTextSize(1); oled.setCursor(0, 0); oled.print("KUMANDA OGRENME");
    oled.setTextSize(2); oled.setCursor(0, 22); oled.printf("%c tusuna", 'A' + learnStep);
    oled.setCursor(0, 42); oled.print("bas");
    oled.display(); return;
  }
#endif
  if (isLinked() && kod[0] && millis() % 9000 < 6000) {      // cihaz henuz kimseye ait degil: kodu goster (arada sicaklik ekrani)
    oled.setTextSize(1); oled.setCursor(0, 0); oled.print("UYGULAMADA CIHAZ EKLE");
    oled.setTextSize(3); oled.setCursor(28, 13); oled.printf("%.4s", kod);
    oled.setCursor(28, 40); oled.printf("%.4s", kod + 4);
    oled.display(); return;
  }
  oled.setTextSize(1);
  oled.setCursor(0, 0);
  if (!aliciVar) oled.print("ALICI ARANIYOR");
  else if (!isLinked()) oled.print("BAGLANTI YOK");
  else oled.print(bulutDurum == BULUT_VAR ? "BAGLI" : bulutDurum == BULUT_WIFI_KURULUM ? "WIFI KUR" : "NET YOK");   // NET YOK: kombi kontrolu calisir, sadece telefon erisemez
#if PIR_ENABLED
  if (pirWas) { oled.setCursor(66, 0); oled.print("*"); }   // hareket algilaniyor
#endif
  if (heating) { oled.setCursor(86, 0); oled.print("ISITMA"); }
  oled.setTextSize(3);
  oled.setCursor(0, 14);
  if (isnan(temp)) oled.print("--"); else oled.print(temp, 1);
  oled.setTextSize(1);
  oled.setCursor(0, 46);
  oled.printf("Hedef: %.1f C %s", tx.target, tx.power ? "" : "(KAPALI)");
  oled.setCursor(0, 56);
  oled.printf("Nem: %%%.0f", isnan(hum) ? 0.0 : hum);
  oled.display();
}

void setup() {
  Serial.begin(115200);
#if CONFIG_IDF_TARGET_ESP32C3
  Serial.setTxTimeoutMs(0);   // USB'de bilgisayar yokken yazi beklemesin
#endif
  Serial.printf("\nTERMOFER verici v%s\n", FW_VERSION);
  pinMode(ESLES_PIN, INPUT_PULLUP);
  agPrefs.begin("alici", false);
  if (agPrefs.getBytesLength("mac") == 6) { agPrefs.getBytes("mac", aliciMac, 6); aliciVar = true; }
  channel = constrain(agPrefs.getUChar("kanal", 1), 1, 13);   // son bilinen kanaldan basla: acilista tarama beklenmesin
  initButtons();
  calPrefs.begin("cal", false); calibTenth = calPrefs.getChar("c", 0);
#if RF_ENABLED
  rfBegin();
#endif
#if PIR_ENABLED
  pinMode(PIR_PIN, INPUT_PULLDOWN);   // bagli degilse kayan pin sahte hareket uretmesin
#endif
  dht.begin();
  Wire.begin(SDA_PIN, SCL_PIN);
  oled.begin(SSD1306_SWITCHCAPVCC, 0x3C);

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);      // radyo uyumasin: alicinin cevaplari kacmasin
  WiFi.disconnect();
  setChannel(channel);

  if (esp_now_init() != ESP_OK) { Serial.println("ESP-NOW hata"); ESP.restart(); }
  esp_now_register_recv_cb(onRecv);

  esEkle(HERKES);
  if (aliciVar) esEkle(aliciMac); else Serial.println("Alici tanimli degil: yakindaki yeni alici aranacak");
}

// BOOT tusu 5 sn: aliciyi unut (islem tus birakilinca yapilir)
void eslesTusu() {
  static unsigned long bas = 0;
  if (digitalRead(ESLES_PIN) == LOW) { if (!bas) bas = millis() | 1; return; }
  if (bas && millis() - bas > 5000) { Serial.println("Alici unutuldu, yeniden aranacak"); agPrefs.clear(); delay(200); ESP.restart(); }
  bas = 0;
}

void loop() {
  eslesTusu();
  handleButtons();
  handlePir();
#if RF_ENABLED
  handleRf();
#endif

#if DEBUG_PINS
  static unsigned long lastDbg = 0;
  if (millis() - lastDbg > 1000) {
    lastDbg = millis();
    Serial.printf("Pinler -> UP(32)=%d DOWN(33)=%d PWR(25)=%d | hedef=%.1f\n",
                  digitalRead(BTN_UP), digitalRead(BTN_DOWN), digitalRead(BTN_POWER), tx.target);
  }
#endif

  // Teshis: 5 sn'de bir baglanti durumu
  static unsigned long lastDiag = 0; static bool wasLinked = false;
  if (isLinked() != wasLinked) { wasLinked = isLinked(); Serial.printf(">>> BAGLANTI %s (kanal %d)\n", wasLinked ? "KURULDU" : "KOPTU", channel); }
  if (millis() - lastDiag > 5000) {
    lastDiag = millis();
    Serial.printf("[durum] kanal=%d %s sonCevap=%lu ms once oda=%.1f hedef=%.1f\n", channel, !aliciVar ? "ALICI-ARANIYOR" : isLinked() ? "BAGLI" : "BAGLANTI-YOK",
                  lastReply ? millis() - lastReply : 0UL, temp, tx.target);
  }

  // Sicaklik oku
  if (millis() - lastRead > 2000) {
    lastRead = millis();
    float t = dht.readTemperature(), h = dht.readHumidity();
    if (!isnan(t)) { temp = t + TEMP_OFFSET + calibTenth / 10.0f; hum = h; }
  }

  // Yeni alici eslesmeyi kabul etti
  if (eslesFlag) {
    eslesFlag = false;
    memcpy(aliciMac, eslesMac, 6); aliciVar = esEkle(aliciMac); agPrefs.putBytes("mac", aliciMac, 6);
    Serial.printf("Alici ile eslesti: %02X:%02X:%02X:%02X:%02X:%02X\n", aliciMac[0], aliciMac[1], aliciMac[2], aliciMac[3], aliciMac[4], aliciMac[5]);
    sendNow();
  }

  // Aliciden cevap geldi
  if (rxFlag) {
    rxFlag = false;
    DurumPaketi r = rx;
    heating = r.heating; bulutDurum = r.bulut; memcpy(kod, r.kod, 8); kod[8] = 0;
    static uint8_t kayitliKanal = 0;
    if (kayitliKanal != channel) { kayitliKanal = channel; if (agPrefs.getUChar("kanal", 0) != channel) agPrefs.putUChar("kanal", channel); }
    if (r.calib != -128 && r.calib != calibTenth) {   // uygulamadan yeni kalibrasyon geldi: uygula ve sakla
      calibTenth = r.calib; calPrefs.putChar("c", calibTenth);
      if (!isnan(temp)) lastRead = 0;   // hemen yeniden olc
      Serial.printf("Kalibrasyon ofseti: %.1f C\n", calibTenth / 10.0f);
    }
    if (tx.changed) {
      if (r.onay == tx.sira) tx.changed = 0;   // alici degisikligi uyguladi; o zamana kadar onun degerini KABUL ETME
    } else if (millis() - lastPress > 1500) {
      tx.target = r.target;   // uygulamadan gelen degisiklik
      tx.power = r.power;
    }
  }

  // Baglanti yoksa kanal tara (alici modemin kanalinda calisir; 13 kanal ~6 sn), varsa 2 sn'de bir gonder
  if (!isLinked()) {
    if (millis() - lastScan > 450) { lastScan = millis(); channel = channel % 13 + 1; setChannel(channel); }
    if (millis() - lastSend > 140) sendNow();
  } else {
    lastScan = millis();
    if (millis() - lastSend > (tx.changed ? 250 : 2000)) sendNow();   // bekleyen degisiklik onaylanana kadar 250 ms'de bir tekrar gonder
  }

  if (millis() - lastDraw > 200) { lastDraw = millis(); draw(); }
}
