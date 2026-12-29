// ===== TERMOFER - verici <-> alici telsiz paketleri (ESP-NOW) =====
// DIKKAT: bu dosya alici/ ve verici/ klasorlerinde BIREBIR ayni olmali.
#pragma once
#include <stdint.h>

#define PROTO_IMZA 0x5446   // "TF"
#define PROTO_SURUM 2

enum PaketTipi : uint8_t { TIP_VERI = 1, TIP_DURUM = 2, TIP_ESLES_ISTE = 3, TIP_ESLES_KABUL = 4 };
enum BulutDurumu : uint8_t { BULUT_YOK = 0, BULUT_VAR = 1, BULUT_WIFI_KURULUM = 2 };

struct __attribute__((packed)) Baslik { uint16_t imza; uint8_t surum; uint8_t tip; };
struct __attribute__((packed)) VeriPaketi  { Baslik b; float temp; float hum; float target; uint8_t power; uint8_t changed; uint8_t motion; uint16_t sira; };   // verici -> alici. changed: kumanda/tusla degisti, sira: o degisikligin numarasi. target NAN = sadece ac/kapa degisti
struct __attribute__((packed)) DurumPaketi { Baslik b; float target; uint8_t power; uint8_t heating; int8_t calib; uint8_t bulut; uint16_t onay; char kod[9]; };   // alici -> verici. onay: uygulanan son degisikligin sira numarasi. calib: 0.1 C birimi, -128 = henuz bilinmiyor. kod: uygulamaya girilecek eslestirme kodu
struct __attribute__((packed)) EslesPaketi { Baslik b; };

inline Baslik baslik(uint8_t tip) { Baslik b = {PROTO_IMZA, PROTO_SURUM, tip}; return b; }
inline uint8_t paketTipi(const uint8_t *d, int n) {
  if (n < (int)sizeof(Baslik)) return 0;
  const Baslik *b = (const Baslik *)d;
  if (b->imza != PROTO_IMZA || b->surum != PROTO_SURUM) return 0;
  int bek = b->tip == TIP_VERI ? sizeof(VeriPaketi) : b->tip == TIP_DURUM ? sizeof(DurumPaketi) : sizeof(EslesPaketi);
  return n == bek ? b->tip : 0;
}
