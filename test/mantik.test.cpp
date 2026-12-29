// Kontrol mantigi testi:  g++ -std=c++17 -Wall -I../alici mantik.test.cpp -o /tmp/m && /tmp/m
#include <cstdio>
#include <string>
#include "mantik.h"
static int n = 0, hata = 0;
#define OLMALI(k) do { n++; if (!(k)) { hata++; printf("HATA satir %d: %s\n", __LINE__, #k); } } while (0)
#define YAKIN(a, b) OLMALI(fabs((a) - (b)) < 0.02)

// 2026-12-28 pazartesi 00:00 Turkiye saati
const uint32_t PZT = 1798405200;
struct Sim {
  Termostat t; uint32_t ms = 1000, ep = PZT + 12 * 3600;
  void git(uint32_t sn, float temp = NAN, uint32_t adim = 2) {
    for (uint32_t i = 0; i < sn; i += adim) { ms += adim * 1000; if (ep) ep += adim; if (!isnan(temp)) t.olcum(temp, 50, ms); t.calis(ms, ep); }
  }
};
int main() {
  { // temel isitma ve histerezis
    Sim s; s.t.hedef = 21; s.git(4, 20.8); OLMALI(!s.t.heating); s.git(4, 20.6); OLMALI(s.t.heating);
    s.git(4, 21.2); OLMALI(s.t.heating); s.git(4, 21.4); OLMALI(!s.t.heating); s.git(4, 20.8); OLMALI(!s.t.heating);
  }
  { // verici susarsa kapanir
    Sim s; s.git(4, 18); OLMALI(s.t.heating); s.git(110); OLMALI(s.t.heating); s.git(14); OLMALI(!s.t.heating);
  }
  { // kapaliyken isitmaz, don korumasi calisir
    Sim s; s.t.elle(21, false, s.ms, s.ep); s.git(4, 15); OLMALI(!s.t.heating); OLMALI(!s.t.acik());
    s.git(4, 4.8); OLMALI(s.t.heating && s.t.frost); s.git(4, 5.5); OLMALI(s.t.heating); s.git(4, 6.1); OLMALI(!s.t.heating && !s.t.frost);
  }
  { // program: pazartesi (tasarruf) 0-7 uyku 20, 7-18 disari 18, 18-24 ev 22
    Sim s; s.ep = PZT + 3 * 3600; s.t.komut(21, MOD_PROGRAM, s.ep, s.ms, s.ep); YAKIN(s.t.hedef, 20);
    s.ep = PZT + 8 * 3600; s.git(60, 23); YAKIN(s.t.hedef, 18);
    s.ep = PZT + 18 * 3600 + 60; s.git(60, 23); YAKIN(s.t.hedef, 22);
    s.ep = PZT + 5 * 86400 + 8 * 3600; s.git(60, 23); YAKIN(s.t.hedef, 20);   // cumartesi 08:00 uyku
    s.ep = PZT + 5 * 86400 + 10 * 3600; s.git(60, 23); YAKIN(s.t.hedef, 22);
    s.ep = PZT + 23 * 3600 + 3599; s.git(60, 23); YAKIN(s.t.hedef, 20);       // gece yarisi gecisi
  }
  { // on isitma: 18:00'de 22 isteniyor, oda 20.5, hiz 1.5 C/saat -> 60 dk; ~17:00 civari baslar
    Sim s; s.ep = PZT + 15 * 3600; s.t.komut(21, MOD_PROGRAM, s.ep, s.ms, s.ep); s.git(1800, 20.5, 10); YAKIN(s.t.hedef, 18); OLMALI(!s.t.preheat);
    uint32_t bas = 0; while (s.ep < PZT + 18 * 3600) { s.git(60, 20.5, 10); if (s.t.preheat && !bas) bas = s.ep; }
    OLMALI(bas > PZT + 16 * 3600 + 2400 && bas < PZT + 17 * 3600 + 900); YAKIN(s.t.hedef, 22);
  }
  { // elle degisiklik programdan cikarir
    Sim s; s.t.komut(21, MOD_PROGRAM, s.ep, s.ms, s.ep); s.t.elle(23.5, true, s.ms, s.ep); s.git(60, 21); OLMALI(s.t.mod == MOD_MANUEL); YAKIN(s.t.etkinHedef(), 23.5);
  }
  { // gecici artirma: biter ve eski hedefe doner; kapaliyken de acar, sonra kapaliya doner
    Sim s; s.t.hedef = 20; Ayarlar a; a.boostUntil = s.ep + 3600; a.boostTemp = 25; s.t.ayarla(a);
    s.git(10, 21); OLMALI(s.t.boostOn); YAKIN(s.t.etkinHedef(), 25); OLMALI(s.t.heating);
    s.git(3600, 21, 10); OLMALI(!s.t.boostOn); YAKIN(s.t.etkinHedef(), 20); OLMALI(!s.t.heating);
    s.t.elle(20, false, s.ms, s.ep); a.boostUntil = s.ep + 600; s.t.ayarla(a); s.git(10, 15); OLMALI(s.t.acik() && s.t.heating);
    s.git(700, 15); OLMALI(!s.t.acik() && !s.t.heating);
  }
  { // artirma uygulamadan iptal; elle degistirince biter ve yeniden baslamaz
    Sim s; Ayarlar a; a.boostUntil = s.ep + 3600; s.t.ayarla(a); s.git(10, 21); OLMALI(s.t.boostOn);
    a.boostUntil = 0; s.t.ayarla(a); s.git(10, 21); OLMALI(!s.t.boostOn);
    a.boostUntil = s.ep + 3600; s.t.ayarla(a); s.git(10, 21); OLMALI(s.t.boostOn);
    s.t.elle(19, true, s.ms, s.ep); s.git(60, 21); OLMALI(!s.t.boostOn); YAKIN(s.t.etkinHedef(), 19);
    uint32_t g = s.t.boostSeen; Termostat y; y.boostSeen = g; y.ayarla(a); y.calis(s.ms, s.ep); OLMALI(!y.boostOn);   // yeniden baslatmada da baslamaz
  }
  { // tatil: dusurur, elle degistirilebilir, bitince temel hedefe doner
    Sim s; s.t.hedef = 22; Ayarlar a; a.holFrom = s.ep + 60; a.holTo = s.ep + 7200; a.holTemp = 15; s.t.ayarla(a);
    s.git(30, 20); OLMALI(!s.t.holOn); s.git(60, 20); OLMALI(s.t.holOn); YAKIN(s.t.etkinHedef(), 15); OLMALI(!s.t.heating);
    s.t.elle(18, true, s.ms, s.ep); s.git(10, 20); YAKIN(s.t.etkinHedef(), 18); OLMALI(s.t.holOn);
    s.git(7200, 20, 10); OLMALI(!s.t.holOn); YAKIN(s.t.etkinHedef(), 22);
  }
  { // bos ev: hareket yoksa duser, hareketle doner; elle degisiklik sayaci sifirlar
    Sim s; s.t.hedef = 22; s.t.hareket(s.ms); Ayarlar a; a.awayEnabled = true; a.awayMinutes = 30; a.awayTemp = 17; s.t.ayarla(a);
    s.git(1700, 21, 10); OLMALI(!s.t.away); s.git(200, 21, 10); OLMALI(s.t.away); YAKIN(s.t.etkinHedef(), 17);
    s.t.hareket(s.ms); s.git(10, 21); OLMALI(!s.t.away); YAKIN(s.t.etkinHedef(), 22);
    s.git(1900, 21, 10); OLMALI(s.t.away); s.t.elle(23, true, s.ms, s.ep); s.git(600, 21, 10); OLMALI(!s.t.away); YAKIN(s.t.etkinHedef(), 23);
    a.awayTemp = 25; s.t.ayarla(a); s.git(1900, 21, 10); OLMALI(s.t.away); YAKIN(s.t.etkinHedef(), 23);   // bos ev hedefi yukseltmez
    a.awayEnabled = false; s.t.ayarla(a); s.git(4, 21); OLMALI(!s.t.away);
  }
  { // pencere: 5 dk'da 1 C dusus -> 20 dk durur
    Sim s; s.t.hedef = 25; Ayarlar a; a.windowDetect = true; s.t.ayarla(a); s.git(360, 22, 10); OLMALI(s.t.heating && !s.t.windowOpen);
    float v = 22; for (int i = 0; i < 6; i++) { v -= 0.3; s.git(60, v, 10); } OLMALI(s.t.windowOpen && !s.t.heating);
    s.git(1000, v, 10); OLMALI(s.t.windowOpen); s.git(300, v, 10); OLMALI(!s.t.windowOpen && s.t.heating);
  }
  { // kombi arizasi uyarisi ve isinma hizi ogrenme
    Sim s; s.t.hedef = 25; s.git(2300, 20, 10); OLMALI(!s.t.noRise); s.git(200, 20, 10); OLMALI(s.t.noRise);
    Sim q; q.t.hedef = 22; for (int i = 0; i <= 60; i++) q.git(60, 20 + i * 0.04f, 10);   // 2.4 C/saat
    OLMALI(!q.t.heating); OLMALI(q.t.heatRate > 1.6 && q.t.heatRate < 2.0); OLMALI(q.t.cyclesToday == 1); OLMALI(q.t.bugunDakika(q.ms) > 50);
  }
  { // tatil/artirma sirasinda sadece ac-kapa: temel hedef bozulmaz
    Sim s; s.t.hedef = 22; Ayarlar a; a.holFrom = s.ep; a.holTo = s.ep + 7200; a.holTemp = 15; s.t.ayarla(a); s.git(4, 20); OLMALI(s.t.holOn);
    s.t.elle(NAN, false, s.ms, s.ep); s.git(4, 10); OLMALI(!s.t.heating); s.t.elle(NAN, true, s.ms, s.ep); s.git(4, 10); YAKIN(s.t.etkinHedef(), 15); OLMALI(s.t.heating); YAKIN(s.t.hedef, 22);
  }
  { // eski komut: cihaz cevrimdisiyken verilip sonra elle degistirildiyse uygulanmaz
    Sim s; s.t.elle(23, true, s.ms, s.ep); OLMALI(!s.t.komut(18, MOD_MANUEL, s.ep - 100, s.ms, s.ep)); YAKIN(s.t.hedef, 23);
    OLMALI(s.t.komut(18, MOD_MANUEL, s.ep + 5, s.ms, s.ep)); YAKIN(s.t.hedef, 18);
    OLMALI(s.t.komut(99, MOD_MANUEL, s.ep + 6, s.ms, s.ep)); YAKIN(s.t.hedef, 30);
  }
  { // saat bilinmiyorken (internet yok) elle kontrol calisir, program/artirma beklemede
    Sim s; s.ep = 0; Ayarlar a; a.boostUntil = PZT; s.t.ayarla(a); s.t.mod = MOD_PROGRAM; s.t.hedef = 21; s.git(60, 20); OLMALI(s.t.heating && !s.t.boostOn); YAKIN(s.t.hedef, 21);
  }
  { // millis() tasmasi (49 gun)
    Sim s; s.ms = 0xFFFFFFFF - 20000; s.t.hareket(s.ms); s.git(4, 18); OLMALI(s.t.heating); s.git(60, 18); OLMALI(s.t.heating); s.git(130); OLMALI(!s.t.heating);
  }
  { // ozel program metni
    Dilim d[8]; OLMALI(dilimOku("0:1,7.5:2,18:0", d) == 3); YAKIN(d[1].h, 7.5); OLMALI(d[2].m == 0); OLMALI(dilimOku("", d) == 0); OLMALI(dilimOku("abc", d) == 0); OLMALI(dilimOku("0:9", d) == 1 && d[0].m == 2);
    OLMALI(dilimOku("0:0,1:0,2:0,3:0,4:0,5:0,6:0,7:0,8:0,9:0", d) == 8);
    Ayarlar a; strcpy(a.prog, "ozel"); a.cwdN = dilimOku("0:1,7.5:2,18:0", a.cwd); OLMALI(programModu(a, false, 7.4f) == 1 && programModu(a, false, 7.6f) == 2 && programModu(a, true, 12) == 0);
  }
  { // canli akis: duz ve parcali (rastgele bolunmus)
    std::string olay = "event: put\ndata: {\"path\":\"/\",\"data\":{\"a\":1}}\n\nevent: keep-alive\ndata: null\n\nevent: patch\r\ndata: {}\r\n\r\nevent: auth_revoked\ndata: credential is no longer valid\n\n";
    auto say = [](bool ch, const std::string &h) { AkisAyristirici p; p.sifirla(ch); std::string r; for (char c : h) switch (p.ver(c)) { case AkisAyristirici::DEGISTI: r += 'D'; break; case AkisAyristirici::CANLI: r += 'C'; break; case AkisAyristirici::KAPANDI: r += 'K'; break; default: break; } return r; };
    OLMALI(say(false, olay) == "DCDK");
    for (size_t boy = 1; boy < 40; boy++) { std::string c; for (size_t i = 0; i < olay.size(); i += boy) { std::string p = olay.substr(i, boy); char u[16]; snprintf(u, 16, "%zx\r\n", p.size()); c += u + p + "\r\n"; } OLMALI(say(true, c) == "DCDK"); OLMALI(say(true, c + "0\r\n\r\n").substr(0, 5) == "DCDKK"); }
    OLMALI(say(false, "data: " + std::string(5000, 'x') + "\n\nevent: put\ndata: 1\n\n") == "D");
  }
  printf(hata ? "%d/%d test BASARISIZ\n" : "Kontrol mantigi: %d hata, %d testin hepsi gecti\n", hata, n);
  return hata ? 1 : 0;
}
