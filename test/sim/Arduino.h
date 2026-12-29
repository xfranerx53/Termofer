// Cihaz yazilimini (alici.ino / verici.ino) bilgisayarda calistirmak icin sahte Arduino ortami. Sadece test icindir.
#pragma once
#include <arpa/inet.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <fcntl.h>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <deque>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#define ARDUINOJSON_ENABLE_ARDUINO_STRING 0
using std::min; using std::max; using std::isnan;
inline std::string ortam(const char *k, const char *v = "") { const char *e = getenv(k); return e ? e : v; }
inline std::string oku(const std::string &ad) { std::ifstream f(ortam("SIM_DIR") + "/" + ad); std::stringstream s; s << f.rdbuf(); return s.str(); }
inline void yazDosya(const std::string &ad, const std::string &v) { std::string p = ortam("SIM_DIR") + "/" + ad; { std::ofstream f(p + ".y"); f << v; } rename((p + ".y").c_str(), p.c_str()); }

class String : public std::string {
 public:
  String() {} String(const char *s) : std::string(s ? s : "") {} String(const std::string &s) : std::string(s) {} String(char c) : std::string(1, c) {}
  String(int v) : std::string(std::to_string(v)) {} String(long v) : std::string(std::to_string(v)) {} String(unsigned v) : std::string(std::to_string(v)) {}
  unsigned length() const { return size(); }
  bool concat(const char *s) { append(s); return true; } bool concat(const char *s, unsigned n) { append(s, n); return true; }
  int indexOf(const String &s, int b = 0) const { auto i = find(s, b); return i == npos ? -1 : (int)i; } int indexOf(char c, int b = 0) const { auto i = find(c, b); return i == npos ? -1 : (int)i; }
  String substring(int a) const { return a >= (int)size() ? String() : String(substr(a)); } String substring(int a, int b) const { return a >= (int)size() || b <= a ? String() : String(substr(a, b - a)); }
  bool startsWith(const String &s) const { return rfind(s, 0) == 0; } bool endsWith(const String &s) const { return size() >= s.size() && compare(size() - s.size(), npos, s) == 0; }
  void replace(const String &a, const String &b) { size_t i = 0; while ((i = find(a, i)) != npos) { std::string::replace(i, a.size(), b); i += b.size(); } }
  void toLowerCase() { for (auto &c : *this) c = tolower(c); } void trim() { while (size() && isspace((unsigned char)back())) pop_back(); size_t i = 0; while (i < size() && isspace((unsigned char)(*this)[i])) i++; erase(0, i); }
  size_t write(uint8_t c) { push_back((char)c); return 1; } size_t write(const uint8_t *s, size_t n) { append((const char *)s, n); return n; }
  long toInt() const { return atol(c_str()); }
};
inline String operator+(const String &a, const String &b) { String r = a; r += b; return r; }
inline String operator+(const String &a, const char *b) { String r = a; r += b; return r; }
inline String operator+(const char *a, const String &b) { String r = a; r += b; return r; }

inline uint32_t millis() { static auto t0 = std::chrono::steady_clock::now(); return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count() + 1; }
inline void delay(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
template <class A, class B, class C> auto constrain(A v, B a, C b) { return v < a ? (A)a : v > b ? (A)b : v; }
inline uint32_t esp_random() { static std::mutex m; static std::random_device r; std::lock_guard<std::mutex> l(m); return r(); }
#ifndef strlcpy
inline size_t sim_strlcpy(char *d, const char *s, size_t n) { snprintf(d, n, "%s", s); return strlen(s); }
#define strlcpy sim_strlcpy
#endif
#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define INPUT_PULLDOWN 3
inline std::map<int, int> pinler;
inline void pinMode(int, int) {} inline void digitalWrite(int p, int v) { if (p == 26 && (!pinler.count(p) || pinler[p] != v)) yazDosya("role.txt", v == LOW ? "ACIK" : "KAPALI"); pinler[p] = v; }
inline int digitalRead(int p) { if (p == 27) return LOW; if (p == 0) return access((ortam("SIM_DIR") + "/boot").c_str(), F_OK) == 0 ? LOW : HIGH; return HIGH; }
inline int digitalPinToInterrupt(int p) { return p; }
struct SeriT { void begin(int) {} int available() { return 0; } int read() { return -1; } void println(const String &s) { printf("%s\n", s.c_str()); fflush(stdout); } void print(const String &s) { printf("%s", s.c_str()); }
  void printf_(const char *f, va_list a) { vprintf(f, a); fflush(stdout); } int printf(const char *f, ...) { va_list a; va_start(a, f); printf_(f, a); va_end(a); return 0; } };
inline SeriT Serial;
inline char **sim_argv;
struct EspT { void restart() { ::printf("### YENIDEN BASLIYOR\n"); fflush(stdout); for (int i = 3; i < 200; i++) close(i); execv("/proc/self/exe", sim_argv); _exit(1); } unsigned getFreeHeap() { return 200000; } };
inline EspT ESP;
#define ESP_OK 0

// --- FreeRTOS ---
typedef std::mutex *SemaphoreHandle_t; typedef int BaseType_t;
#define portMAX_DELAY 0xFFFFFFFF
#define pdTRUE 1
#define pdMS_TO_TICKS(x) (x)
inline SemaphoreHandle_t xSemaphoreCreateMutex() { return new std::mutex; } inline void xSemaphoreTake(SemaphoreHandle_t m, uint32_t) { m->lock(); } inline void xSemaphoreGive(SemaphoreHandle_t m) { m->unlock(); }
inline void vTaskDelay(int ms) { delay(ms); }
inline void xTaskCreatePinnedToCore(void (*f)(void *), const char *, int, void *a, int, void *, int) { std::thread(f, a).detach(); }
struct Kuyruk { std::mutex m; std::deque<std::vector<uint8_t>> q; size_t n, b; }; typedef Kuyruk *QueueHandle_t;
inline QueueHandle_t xQueueCreate(size_t n, size_t b) { auto k = new Kuyruk; k->n = n; k->b = b; return k; }
inline int xQueueSend(QueueHandle_t k, const void *p, int) { std::lock_guard<std::mutex> l(k->m); if (k->q.size() >= k->n) return 0; k->q.emplace_back((uint8_t *)p, (uint8_t *)p + k->b); return 1; }
inline int xQueueReceive(QueueHandle_t k, void *p, int) { std::lock_guard<std::mutex> l(k->m); if (k->q.empty()) return 0; memcpy(p, k->q.front().data(), k->b); k->q.pop_front(); return 1; }

// --- Kalici hafiza (dosyada) ---
class Preferences {
  std::string ad; static std::mutex &km() { static std::mutex m; return m; }
  std::map<std::string, std::string> al() { std::map<std::string, std::string> m; std::istringstream f(oku("nvs_" + ad)); std::string l; while (std::getline(f, l)) { auto i = l.find('='); std::string v; for (size_t k = i + 1; k + 1 < l.size(); k += 2) v += (char)strtol(l.substr(k, 2).c_str(), 0, 16); m[l.substr(0, i)] = v; } return m; }
  void ver(const std::map<std::string, std::string> &m) { std::string s; for (auto &[k, v] : m) { s += k + "="; char b[3]; for (unsigned char c : v) { snprintf(b, 3, "%02x", c); s += b; } s += "\n"; } yazDosya("nvs_" + ad, s); }
  void koy(const char *k, const std::string &v) { if (strlen(k) > 15) abort(); std::lock_guard<std::mutex> l(km()); auto m = al(); m[k] = v; ver(m); }
  bool bul(const char *k, std::string &v) { std::lock_guard<std::mutex> l(km()); auto m = al(); if (!m.count(k)) return false; v = m[k]; return true; }
  template <class T> void koyT(const char *k, T t) { koy(k, std::string((char *)&t, sizeof t)); } template <class T> T bulT(const char *k, T d) { std::string v; if (bul(k, v) && v.size() == sizeof d) memcpy(&d, v.data(), sizeof d); return d; }
 public:
  bool begin(const char *n, bool) { ad = n; return true; } void end() {} void clear() { std::lock_guard<std::mutex> l(km()); ver({}); } void remove(const char *k) { std::lock_guard<std::mutex> l(km()); auto m = al(); m.erase(k); ver(m); }
  void putString(const char *k, const String &v) { koy(k, v); } String getString(const char *k, const char *d) { std::string v; return bul(k, v) ? String(v) : String(d); }
  void putBool(const char *k, bool v) { koyT(k, v); } bool getBool(const char *k, bool d) { return bulT(k, d); } void putUInt(const char *k, uint32_t v) { koyT(k, v); } uint32_t getUInt(const char *k, uint32_t d) { return bulT(k, d); }
  void putULong(const char *k, uint32_t v) { koyT(k, v); } uint32_t getULong(const char *k, uint32_t d) { return bulT(k, d); } void putFloat(const char *k, float v) { koyT(k, v); } float getFloat(const char *k, float d) { return bulT(k, d); }
  void putUChar(const char *k, uint8_t v) { koyT(k, v); } uint8_t getUChar(const char *k, uint8_t d) { return bulT(k, d); } void putChar(const char *k, int8_t v) { koyT(k, v); } int8_t getChar(const char *k, int8_t d) { return bulT(k, d); }
  void putBytes(const char *k, const void *p, size_t n) { koy(k, std::string((const char *)p, n)); } size_t getBytesLength(const char *k) { std::string v; return bul(k, v) ? v.size() : 0; } size_t getBytes(const char *k, void *p, size_t n) { std::string v; if (!bul(k, v)) return 0; memcpy(p, v.data(), min(n, v.size())); return v.size(); }
};

// --- Wi-Fi: "wifi" dosyasi varsa internet var ---
struct IPAddress { String toString() const { return "127.0.0.1"; } };
enum { WIFI_STA, WIFI_AP_STA, WL_CONNECTED = 3, WL_DISCONNECTED = 6, WIFI_AUTH_OPEN = 0, WIFI_IF_STA = 0, WIFI_SECOND_CHAN_NONE = 0 };
inline std::atomic<int> simKanal{1};
struct WiFiT {
  bool istendi = false; void mode(int) {} void setSleep(bool) {} void begin(const char *, const char *) { istendi = true; } void disconnect() { istendi = false; } bool var() { return istendi && access((ortam("SIM_DIR") + "/wifi").c_str(), F_OK) == 0; }
  int status() { bool v = var(); if (v) simKanal = 6; return v ? WL_CONNECTED : WL_DISCONNECTED; } String macAddress() { return ortam("SIM_MAC"); } String SSID() { return "EvWifi"; } String SSID(int) { return "EvWifi"; } int RSSI() { return -55; } int RSSI(int) { return -55; }
  IPAddress localIP() { return {}; } IPAddress softAPIP() { return {}; } int channel() { return simKanal; } void softAP(const char *) { simKanal = 1; } int softAPgetStationNum() { return 0; } int scanComplete() { return 1; } int scanNetworks() { return 1; } void scanDelete() {} int encryptionType(int) { return 3; }
};
inline WiFiT WiFi;
inline void esp_wifi_set_channel(uint8_t k, int) { simKanal = k; }
inline void configTime(int, int, const char *, const char * = nullptr) {}
struct WebServer { WebServer(int) {} template <class... A> void on(A...) {} template <class F> void onNotFound(F) {} void begin() {} void handleClient() {} void send(int, const char *, const String &) {} void sendHeader(const char *, const char *) {} String arg(const char *) { return ""; } };
enum { HTTP_POST }; struct DNSServer { void start(int, const char *, IPAddress) {} void processNextRequest() {} };

// --- TLS yerine duz TCP: her adres sahte sunucuya gider ---
class WiFiClientSecure {
  int s = -1; std::string t; void doldur(int ms) { if (s < 0) return; pollfd p{s, POLLIN, 0}; if (poll(&p, 1, ms) > 0) { char b[4096]; int n = recv(s, b, sizeof b, 0); if (n <= 0) { close(s); s = -1; } else t.append(b, n); } } int zaman = 8000;
 public:
  ~WiFiClientSecure() { stop(); } void useBuiltinCACertBundle() {} void setHandshakeTimeout(int) {} void setTimeout(int ms) { zaman = ms; }
  int connect(const char *, int, int) { stop(); s = socket(AF_INET, SOCK_STREAM, 0); int b = 1; setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &b, 4); fcntl(s, F_SETFD, FD_CLOEXEC); sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(atoi(ortam("SIM_SUNUCU").c_str())); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); if (access((ortam("SIM_DIR") + "/wifi").c_str(), F_OK) || ::connect(s, (sockaddr *)&a, sizeof a)) { stop(); return 0; } return 1; }
  void stop() { if (s >= 0) close(s); s = -1; t.clear(); } bool connected() { if (t.size()) return true; doldur(0); return s >= 0 || t.size(); } int available() { doldur(0); return t.size(); }
  int read(uint8_t *b, int n) { n = min<int>(n, t.size()); memcpy(b, t.data(), n); t.erase(0, n); return n; } void print(const String &v) { if (s >= 0) ::send(s, v.data(), v.size(), MSG_NOSIGNAL); }
  String readStringUntil(char c) { uint32_t b = millis(); for (;;) { auto i = t.find(c); if (i != std::string::npos) { String r = t.substr(0, i); t.erase(0, i + 1); return r; } if (s < 0 || millis() - b > (uint32_t)zaman) { String r = t; t.clear(); return r; } doldur(50); } }
  String oku_(size_t n) { uint32_t b = millis(); while (t.size() < n && s >= 0 && millis() - b < (uint32_t)zaman) doldur(50); String r = t.substr(0, n); t.erase(0, n); return r; }
};
class HTTPClient {
  WiFiClientSecure *c = nullptr; String h, yol, bas, gov;
 public:
  bool begin(WiFiClientSecure &w, const char *host, int, const String &y, bool) { c = &w; h = host; yol = y; bas = ""; return true; } void setReuse(bool) {} void setConnectTimeout(int) {} void setTimeout(int) {} void addHeader(const char *a, const char *b) { bas += String(a) + ": " + b + "\r\n"; } void end() {}
  int sendRequest(const char *m, const String &g) { if (!c->connected() && !c->connect(h.c_str(), 443, 0)) return -1; c->print(String(m) + " " + yol + " HTTP/1.1\r\nHost: " + h + "\r\n" + bas + "Content-Length: " + String((int)g.size()) + "\r\n\r\n" + g);
    String l = c->readStringUntil('\n'); if (l.size() < 12) return -5; int k = l.substring(9, 12).toInt(), n = 0; for (;;) { l = c->readStringUntil('\n'); l.trim(); if (l.empty()) break; l.toLowerCase(); if (l.startsWith("content-length:")) n = l.substring(15).toInt(); } gov = n ? c->oku_(n) : String(); return k; }
  String getString() { return gov; } static String errorToString(int) { return "baglanti yok"; }
};

// --- ESP-NOW: ayni bilgisayardaki sahte cihazlar arasinda UDP; kanal ayni degilse paket ulasmaz ---
struct esp_now_recv_info_t { uint8_t *src_addr; }; struct esp_now_peer_info_t { uint8_t peer_addr[6]; uint8_t channel; int ifidx; bool encrypt; };
inline void (*simAlinca)(const esp_now_recv_info_t *, const uint8_t *, int); inline int simUdp = -1; inline std::vector<std::string> simEs;
inline void macOku(uint8_t *m) { unsigned v[6]; sscanf(ortam("SIM_MAC").c_str(), "%x:%x:%x:%x:%x:%x", v, v + 1, v + 2, v + 3, v + 4, v + 5); for (int i = 0; i < 6; i++) m[i] = v[i]; }
inline sockaddr_in simAdr(int p) { sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(p); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); return a; }
inline int esp_now_init() { simUdp = socket(AF_INET, SOCK_DGRAM, 0); fcntl(simUdp, F_SETFD, FD_CLOEXEC); auto a = simAdr(atoi(ortam("SIM_PORT").c_str())); if (bind(simUdp, (sockaddr *)&a, sizeof a)) { perror("bind"); return 1; }
  std::thread([] { uint8_t b[300], ben[6]; macOku(ben); for (;;) { int n = recv(simUdp, b, sizeof b, 0); if (n < 13 || b[12] != simKanal) continue; if (memcmp(b + 6, ben, 6) && memcmp(b + 6, "\xff\xff\xff\xff\xff\xff", 6)) continue; esp_now_recv_info_t i{b}; if (simAlinca) simAlinca(&i, b + 13, n - 13); } }).detach(); return 0; }
inline void esp_now_register_recv_cb(void (*f)(const esp_now_recv_info_t *, const uint8_t *, int)) { simAlinca = f; }
inline bool esp_now_is_peer_exist(const uint8_t *m) { for (auto &e : simEs) if (!memcmp(e.data(), m, 6)) return true; return false; }
inline int esp_now_add_peer(const esp_now_peer_info_t *p) { simEs.emplace_back((const char *)p->peer_addr, 6); return 0; } inline int esp_now_del_peer(const uint8_t *m) { for (size_t i = 0; i < simEs.size(); i++) if (!memcmp(simEs[i].data(), m, 6)) simEs.erase(simEs.begin() + i); return 0; }
inline int esp_now_send(const uint8_t *m, const uint8_t *d, size_t n) { if (simUdp < 0 || !esp_now_is_peer_exist(m)) return 1; uint8_t b[300]; macOku(b); memcpy(b + 6, m, 6); b[12] = simKanal; memcpy(b + 13, d, n); for (int p = 47001; p <= 47006; p++) if (p != atoi(ortam("SIM_PORT").c_str())) { auto a = simAdr(p); sendto(simUdp, b, n + 13, 0, (sockaddr *)&a, sizeof a); } return 0; }

// --- Verici cevre birimleri ---
#define WHITE 1
#define SSD1306_SWITCHCAPVCC 2
#define DHT22 22
struct WireT { void begin(int, int) {} }; inline WireT Wire;
struct Adafruit_SSD1306 { std::string b; Adafruit_SSD1306(int, int, WireT *, int) {} void begin(int, int) {} void clearDisplay() { b.clear(); } void setTextColor(int) {} void setTextSize(int) {} void setCursor(int, int) { b += "|"; } void print(const char *s) { b += s; } void print(float v, int d) { char t[20]; snprintf(t, 20, "%.*f", d, v); b += t; } void printf(const char *f, ...) { char t[99]; va_list a; va_start(a, f); vsnprintf(t, 99, f, a); va_end(a); b += t; } void display() { static std::string o; if (o != b) yazDosya("ekran.txt", b); o = b; } };
struct DHT { DHT(int, int) {} void begin() {} float readTemperature() { std::string s = oku("oda.txt"); return s.empty() ? NAN : atof(s.c_str()); } float readHumidity() { return 50; } };
struct RCSwitch { unsigned long v = 0; void enableReceive(int) {} bool available() { std::string s = oku("kumanda.txt"); if (s.empty()) return false; unlink((ortam("SIM_DIR") + "/kumanda.txt").c_str()); v = atol(s.c_str()); return v; } unsigned long getReceivedValue() { return v; } unsigned getReceivedBitlength() { return 24; } unsigned getReceivedProtocol() { return 1; } void resetAvailable() { v = 0; } };
void setup(); void loop();
#ifdef SIM_ANA
int main(int, char **v) { sim_argv = v; setup(); for (;;) { loop(); delay(1); } }
#endif
