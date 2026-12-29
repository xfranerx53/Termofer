// ===== TERMOFER - kontrol mantigi =====
// Donanimdan ve internetten bagimsizdir; bilgisayarda test edilir (test/mantik.test.cpp).
// Zaman disaridan verilir: ms = millis(), ep = saniye cinsinden UTC (0 = saat henuz bilinmiyor)
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define HYST             0.3f      // histerezis (C)
#define DATA_TIMEOUT_MS  120000UL  // verici 2 dk susarsa kombi guvenlik icin kapanir
#define FROST_TEMP       5.0f      // DON KORUMASI: oda bu degerin altina inerse kapali olsa bile kombi calisir
#define FROST_HYST       1.0f
#define WINDOW_DROP      1.0f      // PENCERE ACIK: 5 dk'da bu kadar dusus
#define WINDOW_PAUSE_MS  1200000UL // pencere algilaninca isitma 20 dk durur
#define NORISE_MS        2400000UL // 40 dk isitip 0.3 C bile artmadiysa kombi/gaz uyarisi
#define LEARN_MIN_MS     900000UL  // isinma hizi en az 15 dk'lik isitmadan ogrenilir
#define TZ_OFFSET_S      (3 * 3600)// Turkiye UTC+3 (yaz saati yok)
#define HEDEF_MIN        10.0f
#define HEDEF_MAX        30.0f

enum Mod : uint8_t { MOD_MANUEL = 0, MOD_PROGRAM = 1, MOD_KAPALI = 2 };
inline const char *modAdi(uint8_t m) { return m == MOD_PROGRAM ? "program" : m == MOD_KAPALI ? "off" : "manual"; }
inline uint8_t modNo(const char *s) { return !s ? MOD_MANUEL : !strcmp(s, "program") ? MOD_PROGRAM : !strcmp(s, "off") ? MOD_KAPALI : MOD_MANUEL; }

inline float sinirla(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
inline float hedefSinirla(float v) { return isnan(v) ? 21.0f : sinirla(v, HEDEF_MIN, HEDEF_MAX); }

struct Dilim { float h; uint8_t m; };   // m: 0=ev 1=uyku 2=disari

// "saat:mod,saat:mod" ornek "0:1,7.5:2,18:0"
inline int dilimOku(const char *s, Dilim *out, int enFazla = 8) {
  int n = 0;
  while (s && *s && n < enFazla) {
    char *e; float h = strtof(s, &e);
    if (e == s || *e != ':') break;
    int m = atoi(e + 1);
    out[n].h = h; out[n].m = (uint8_t)(m < 0 ? 0 : m > 2 ? 2 : m); n++;
    const char *c = strchr(e, ','); if (!c) break;
    s = c + 1;
  }
  return n;
}

// Uygulamadan gelen ayarlar (tek yazan: uygulama)
struct Ayarlar {
  char prog[10] = "tasarruf";
  float temps[3] = {22.0f, 20.0f, 18.0f};   // ev, uyku, disari
  Dilim cwd[8], cwe[8]; int cwdN = 0, cweN = 0;
  bool awayEnabled = false; int awayMinutes = 180; float awayTemp = 17.0f;
  bool windowDetect = false;
  float calib = 0.0f;
  uint32_t boostUntil = 0; float boostTemp = 24.0f;
  uint32_t holFrom = 0, holTo = 0; float holTemp = 15.0f;
};

// Hazir programlar (uygulamadaki PROGS ile ayni)
inline int programModu(const Ayarlar &a, bool haftaSonu, float saat) {
  static const Dilim TAS_WD[] = {{0, 1}, {7, 2}, {18, 0}}, TAS_WE[] = {{0, 1}, {9, 0}};
  static const Dilim IS_WD[] = {{0, 1}, {7, 0}, {9, 2}, {18, 0}}, IS_WE[] = {{0, 1}, {9, 0}};
  static const Dilim KON[] = {{0, 1}, {7, 0}};
  const Dilim *s; int n;
  if (!strcmp(a.prog, "ozel")) { s = haftaSonu ? a.cwe : a.cwd; n = haftaSonu ? a.cweN : a.cwdN; if (n == 0) return 0; }
  else if (!strcmp(a.prog, "is")) { s = haftaSonu ? IS_WE : IS_WD; n = haftaSonu ? 2 : 4; }
  else if (!strcmp(a.prog, "konfor")) { s = KON; n = 2; }
  else { s = haftaSonu ? TAS_WE : TAS_WD; n = haftaSonu ? 2 : 3; }
  int m = s[0].m;
  for (int i = 0; i < n; i++) if (s[i].h <= saat) m = s[i].m;
  return m;
}
inline float programHedefi(const Ayarlar &a, uint32_t ep) {
  uint32_t y = ep + TZ_OFFSET_S;
  int gun = (int)((y / 86400 + 4) % 7);                 // 1 Ocak 1970 persembe; 0 = pazar
  float saat = (y % 86400) / 3600.0f;
  return hedefSinirla(a.temps[programModu(a, gun == 0 || gun == 6, saat)]);
}

struct Termostat {
  Ayarlar ayar;

  // Kullanicinin / programin istedigi temel hedef. Artirma, tatil ve bos ev bunu DEGISTIRMEZ; sadece ustune gecer.
  float hedef = 21.0f;
  uint8_t mod = MOD_MANUEL;

  float temp = NAN, hum = NAN;
  bool veriVar = false; uint32_t sonVeri = 0;

  bool heating = false, frost = false, windowOpen = false, away = false, boostOn = false, holOn = false, preheat = false, noRise = false;
  float holElle = NAN;                     // tatilde elle verilen gecici hedef
  uint32_t boostSeen = 0;                  // bitirilen/iptal edilen artirma yeniden baslamasin
  uint32_t sonHareket = 0;                 // ms
  uint32_t yerelDegisim = 0;               // elle (kumanda/tus) son degisiklik, epoch
  float heatRate = 1.5f;                   // oda isinma hizi C/saat (ogrenilir)
  uint32_t heatSecToday = 0, cyclesToday = 0;

  bool degisti = false;                    // bildirilecek bir sey degisti
  bool kaydet = false;                     // kalici saklanacak bir sey degisti

  bool acik() const { return mod != MOD_KAPALI || boostOn; }
  float etkinHedef() const {
    if (boostOn) return hedefSinirla(ayar.boostTemp);
    if (holOn) return isnan(holElle) ? hedefSinirla(ayar.holTemp) : holElle;
    if (away && ayar.awayTemp < hedef) return hedefSinirla(ayar.awayTemp);
    return hedef;
  }
  bool taze(uint32_t ms) const { return veriVar && !isnan(temp) && ms - sonVeri < DATA_TIMEOUT_MS; }

  void olcum(float t, float h, uint32_t ms) { if (isnan(t)) return; temp = t; hum = h; veriVar = true; sonVeri = ms; }
  void hareket(uint32_t ms) { sonHareket = ms; if (away) { away = false; degisti = true; } }

  // Kumanda / tus: hedef ve ac-kapa (t = NAN: hedef ayni kalsin, sadece ac/kapa)
  void elle(float t, bool guc, uint32_t ms, uint32_t ep) {
    degistir(t, guc ? MOD_MANUEL : MOD_KAPALI, ms);
    yerelDegisim = ep;
  }
  // Uygulama komutu. Cihaz cevrimdisiyken verilmis ve sonra elle degistirilmis eski komut uygulanmaz.
  bool komut(float t, uint8_t yeniMod, uint32_t komutEp, uint32_t ms, uint32_t ep) {
    if (komutEp && yerelDegisim && komutEp < yerelDegisim) return false;
    degistir(t, yeniMod, ms);
    if (mod == MOD_PROGRAM) program(ms, ep);
    return true;
  }

  // Ayarlar degisince cagrilir: suresi sifirlanan artirma/tatil hemen biter
  void ayarla(const Ayarlar &a) { ayar = a; progIlk = true; degisti = true; }

  // Her dongude
  void calis(uint32_t ms, uint32_t ep) {
    gunDonumu(ep); artirmaTatil(ms, ep); bosEv(ms); program(ms, ep); pencere(ms); role(ms);
  }

 private:
  uint32_t isiBas = 0; float isiBasT = NAN;
  float gecmisT[6]; uint8_t gecmisN = 0; uint32_t sonOrnek = 0, pencereBas = 0, sonProg = 0; bool progIlk = true, ornekVar = false;
  int32_t gun = -1;

  void degistir(float t, uint8_t yeniMod, uint32_t ms) {
    if (boostOn || ayar.boostUntil != boostSeen) { boostOn = false; boostSeen = ayar.boostUntil; }   // elle degisti: gecici artirma biter
    if (yeniMod != MOD_PROGRAM && !isnan(t)) { if (holOn) holElle = hedefSinirla(t); else hedef = hedefSinirla(t); }
    mod = yeniMod; away = false; sonHareket = ms;   // birisi evde demektir: bos ev sayaci bastan baslar
    progIlk = true; degisti = kaydet = true;
  }

  void gunDonumu(uint32_t ep) {
    if (!ep) return;
    int32_t g = (int32_t)((ep + TZ_OFFSET_S) / 86400);
    if (g != gun) { if (gun >= 0) degisti = true; gun = g; heatSecToday = 0; cyclesToday = 0; }
  }

  void artirmaTatil(uint32_t ms, uint32_t ep) {
    if (!ep) return;
    if (boostOn && ep >= ayar.boostUntil) { boostOn = false; boostSeen = ayar.boostUntil; degisti = kaydet = true; }     // sure doldu ya da iptal
    else if (!boostOn && ayar.boostUntil > ep && ayar.boostUntil != boostSeen) { boostOn = true; away = false; sonHareket = ms; degisti = true; }
    bool icinde = ayar.holFrom && ayar.holTo && ep >= ayar.holFrom && ep < ayar.holTo;
    if (icinde != holOn) { holOn = icinde; holElle = NAN; degisti = true; }
  }

  void bosEv(uint32_t ms) {
    bool olmali = ayar.awayEnabled && ms - sonHareket > (uint32_t)ayar.awayMinutes * 60000UL;
    if (olmali != away) { away = olmali; degisti = true; }
  }

  void program(uint32_t ms, uint32_t ep) {
    if (mod != MOD_PROGRAM) { preheat = false; return; }
    if (!progIlk && ms - sonProg < 30000) return;
    if (!ep) return;                               // saat henuz alinmadi
    progIlk = false; sonProg = ms;
    float iste = programHedefi(ayar, ep); bool on = false;
    if (!isnan(temp) && !away && !holOn && !boostOn) {         // ON ISITMA: yaklasan daha sicak dilime tam zamaninda ulas
      for (int k = 10; k <= 180; k += 10) {
        float g = programHedefi(ayar, ep + k * 60);
        if (g > iste) {
          if (g > temp && (g - temp) / heatRate * 60.0f >= k - 10) { iste = g; on = true; }
          break;
        }
      }
    }
    if (on != preheat) { preheat = on; degisti = true; }
    if (fabsf(iste - hedef) > 0.01f) { hedef = iste; degisti = true; }
  }

  // Dakikada bir ornek, 5 dk'da WINDOW_DROP kadar dusus -> isitma 20 dk durur
  void pencere(uint32_t ms) {
    if (!ayar.windowDetect) { if (windowOpen) { windowOpen = false; degisti = true; } gecmisN = 0; return; }
    if (windowOpen) { if (ms - pencereBas > WINDOW_PAUSE_MS) { windowOpen = false; gecmisN = 0; degisti = true; } return; }
    if (isnan(temp) || (ornekVar && ms - sonOrnek < 60000)) return;
    sonOrnek = ms; ornekVar = true;
    for (int i = 5; i > 0; i--) gecmisT[i] = gecmisT[i - 1];
    gecmisT[0] = temp; if (gecmisN < 6) gecmisN++;
    if (!frost && gecmisN >= 6 && gecmisT[5] - gecmisT[0] >= WINDOW_DROP) { windowOpen = true; pencereBas = ms; degisti = true; }
  }

  void role(uint32_t ms) {
    bool t = taze(ms), onceki = heating, oncekiDon = frost; float h = etkinHedef();
    if (t && temp < FROST_TEMP) frost = true;
    else if (!t || temp >= FROST_TEMP + FROST_HYST) frost = false;
    if (frost) heating = true;                                   // don korumasi her seyden once gelir
    else if (!acik() || !t || windowOpen) heating = false;
    else if (temp < h - HYST) heating = true;
    else if (temp >= h + HYST) heating = false;
    if (oncekiDon != frost) degisti = true;
    if (onceki != heating) {
      if (heating) { isiBas = ms; isiBasT = temp; cyclesToday++; }
      else {
        uint32_t sure = ms - isiBas; heatSecToday += sure / 1000;
        if (sure >= LEARN_MIN_MS && t && !windowOpen && !isnan(isiBasT)) {
          float r = (temp - isiBasT) / (sure / 3600000.0f);
          if (r >= 0.2f && r <= 8.0f) { heatRate = sinirla(heatRate * 0.7f + r * 0.3f, 0.3f, 6.0f); kaydet = true; }
        }
        noRise = false;
      }
      degisti = true;
    }
    if (heating && !frost && !noRise && !isnan(isiBasT) && ms - isiBas > NORISE_MS && temp - isiBasT < 0.3f) { noRise = true; degisti = true; }
  }

 public:
  uint32_t bugunDakika(uint32_t ms) const { return (heatSecToday + (heating ? (ms - isiBas) / 1000 : 0)) / 60; }
};

// ===== Firebase canli akis (SSE) ayristirici =====
// Sadece olay adini izler; veri parcali (chunked) gelse de satirlari dogru birlestirir.
struct AkisAyristirici {
  enum Olay { YOK, DEGISTI, CANLI, KAPANDI };
  bool parcali = false;
  void sifirla(bool chunked) { parcali = chunked; satirN = 0; olay = YOK; durum = 0; kalan = 0; }
  // Bir bayt ver, tamamlanan olayi dondurur
  Olay ver(char c) {
    if (parcali) {
      if (durum == 0) {                       // uzunluk satiri (hex)
        if (c == '\n') { durum = kalan ? 1 : 3; }
        else if (c == ';') durum = 4;
        else if (c != '\r') { int d = c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; if (d >= 0) kalan = kalan * 16 + d; }
        return YOK;
      }
      if (durum == 4) { if (c == '\n') durum = kalan ? 1 : 3; return YOK; }
      if (durum == 2) { if (c == '\n') { durum = 0; kalan = 0; } return YOK; }   // parca sonu CRLF
      if (durum == 3) return KAPANDI;                                           // son parca
      if (--kalan == 0) durum = 2;
    }
    return satir(c);
  }

 private:
  char buf[32]; int satirN = 0; Olay olay = YOK; int durum = 0; uint32_t kalan = 0;
  Olay satir(char c) {
    if (c == '\r') return YOK;
    if (c != '\n') { if (satirN < 31) buf[satirN] = c; satirN++; return YOK; }
    buf[satirN < 31 ? satirN : 31] = 0; bool bos = satirN == 0; satirN = 0;
    if (bos) { Olay o = olay; olay = YOK; return o; }   // bos satir: olay tamam
    if (!strncmp(buf, "event:", 6)) {
      const char *a = buf + 6; while (*a == ' ') a++;
      olay = !strcmp(a, "put") || !strcmp(a, "patch") ? DEGISTI : !strcmp(a, "keep-alive") ? CANLI : !strcmp(a, "cancel") || !strcmp(a, "auth_revoked") ? KAPANDI : YOK;
    }
    return YOK;
  }
};
