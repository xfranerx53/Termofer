# Termofer
Uygulama: https://xfranerx53.github.io/Termofer/ · Karta yazılım yükleme: https://xfranerx53.github.io/Termofer/kurulum/

Akıllı termostat: oda içi **verici** (ESP32 + ekran), kombi yanı **alıcı** (ESP32 + röle) ve telefon uygulaması (PWA, Firebase). Çok kullanıcılıdır: her ev sadece kendi cihazını görür.

## Donanım
- **Verici:** ESP32, DHT22 (GPIO4), OLED SSD1306 (SDA21/SCL22), 433 MHz alıcı DATA (GPIO13, 3V3). İsteğe bağlı: tuşlar +/−/aç-kapa (GPIO32/33/25, diğer uç GND), PIR OUT (GPIO27).
- **Alıcı:** ESP32, röle (GPIO26, LOW'da çalışır), VIN 5V, kombi rölenin COM/NO uçlarında.

### ESP32-C3 Super Mini
Aynı yazılım bu kartta da çalışır; yükleme sayfası kartı kendisi tanır.
- **Verici:** DHT22 GPIO4, ekran SDA5/SCL6, 433 MHz DATA GPIO10, PIR GPIO7, tuşlar GPIO0/1/3.
- **Alıcı:** röle GPIO5. BOOT tuşu GPIO9, LED GPIO8.
- Elle derlerken: kart "ESP32C3 Dev Module", USB CDC On Boot **Enabled**, bölüm şeması Minimal SPIFFS.

## Kurulum (son kullanıcı)
1. `kurulum/` sayfasından iki karta yazılım yüklenir (Chrome/Edge, USB kablo). Arduino gerekmez, gizli anahtar gerekmez.
2. İki kart açılınca birbirini kendisi bulur ve hatırlar.
3. Alıcı Wi-Fi bilmiyorsa `Termofer-Kurulum-XXXX` ağını açar; telefondan ağa girip evin Wi-Fi'si seçilir.
4. Verici ekranında 8 haneli kod çıkar; uygulamada **Cihaz Ekle** sayfasına yazılır.

Alıcının BOOT tuşu: kısa basış = 2 dk yeni verici tanıtma, 5 sn = Wi-Fi sil, 15 sn = fabrika ayarı (buluttaki kullanıcılar ve kayıtlar da silinir). Vericinin BOOT tuşu 5 sn = alıcıyı unut.

## Veri yapısı (Realtime Database)
| Yol | Yazan | İçerik |
|---|---|---|
| `cihazlar/{cihaz}/durum` | cihaz | sıcaklık, etkin hedef, mod, uyarılar, `n` (uygulanan son komut) |
| `cihazlar/{cihaz}/gecmis/{10 dk'lık dilim}` | cihaz | son 90 gün |
| `cihazlar/{cihaz}/komut/hedef` | uygulama | `t` hedef, `m` mod, `n` komut numarası, `z` sunucu saati |
| `cihazlar/{cihaz}/komut/ayar` | uygulama | program, sıcaklıklar, artırma, tatil, boş ev, kalibrasyon |
| `cihazlar/{cihaz}/ayar` | uygulama | ev adı, konum, gaz fiyatı |
| `uyeler/{cihaz}/{kullanıcı}` | uygulama | `sahip` ya da `uye` |
| `eslesme/{kod}` | cihaz / sahip | 15 dk geçerli, tek kullanımlık kod |
| `kullanicilar/{kullanıcı}/cihazlar` | uygulama | kullanıcının cihaz listesi |

- Her alıcı ilk açılışta kendi Firebase hesabını açar (`...@cihaz.example.com`); parolası sadece kartın hafızasındadır. Ortak veritabanı anahtarı yoktur.
- Komutlar canlı akışla (SSE) gelir. Akış kurulamazsa 5 saniyede bir sorulur.
- Her veri yolunun tek yazanı vardır; bu yüzden uygulama ile kumanda birbirini ezmez.
- Ücretsiz Firebase planında aynı anda en fazla 100 bağlantı olur (her açık cihaz ve her açık uygulama birer bağlantı).

## Firebase ayarı
1. Realtime Database → Rules: `firebase-rules.json` içeriği yayınlanır. **Önce bu.**
2. Authentication → Sign-in method → Email/Password açılır; yeni kullanıcı kaydı **açık** kalmalıdır (müşteriler ve cihazlar hesap açar).

Google Cloud'da web anahtarına "HTTP yönlendiren" (web sitesi) kısıtı KONMAMALIDIR: cihazlar da aynı anahtarı kullanır.

## Dosyalar
`alici/mantik.h` kombi kontrol mantığı · `alici/bulut.h` internet görevi · `protokol.h` telsiz paketleri (iki klasörde birebir aynı olmalı) · `kurulum/` yükleme sayfası ve derlenmiş yazılımlar · `test/` otomatik testler

## Testler
```
g++ -std=c++17 -Ialici test/mantik.test.cpp -o /tmp/m && /tmp/m
cd test && npm i && node kurallar.test.js
bash derle-sim.sh && node cihaz.test.js && node uygulama.test.js
```
Son iki test gerçek cihaz yazılımını bilgisayarda çalıştırır; sahte Firebase gerçek güvenlik kurallarını uygular.

Yazılımı elle derlemek için: Arduino-ESP32 3.3.x, ArduinoJson 7, bölüm şeması **Minimal SPIFFS (1.9MB APP with OTA)**.
