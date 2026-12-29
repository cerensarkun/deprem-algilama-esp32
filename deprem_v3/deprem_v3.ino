#include <Wire.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include "esp_timer.h"

// ===== BUNLARI DOLDURUN =====
const char* WIFI_SSID  = "WIFI_ADI";
const char* WIFI_SIFRE = "WIFI_SIFRESI";
const char* BOT_TOKEN  = "BOT_TOKEN";
const char* CHAT_ID    = "CHAT_ID";
// ============================

// ---- Pinler ----
const int LED_KIRMIZI = 18;
const int LED_YESIL   = 19;
const int BUTON       = 26;
const int BUZZER      = 23;
const int SW420       = 25;
const int ROLE        = 32;

// ---- MPU6050 ----
const uint8_t MPU_ADDR = 0x68;
const float LSB_PER_G = 16384.0;

// ---- Ayarlar (g cinsinden) ----
const float ESIK_HAFIF    = 0.15;
const float ESIK_ORTA     = 0.40;
const float ESIK_SIDDETLI = 1.00;
const int   SAYAC_ESIK    = 8;                 // ~80 ms surekli sarsinti sart
const unsigned long BITIS_BEKLEME = 3000;      // 3 sn sakin kalinca alarm biter
const unsigned long SW_PENCERE    = 3000;      // SW-420 "etkin" sayilma suresi

// ---- Durum ----
float baseline = 1.0;
float sonFark = 0;
float maksFark = 0;
int sayac = 0;
int sinif = 0;
int gonderilenSinif = 0;
bool alarmVar = false;
bool sessiz = false;
bool roleAcikMi = false;
unsigned long sonHareket = 0, alarmBas = 0, sonYazdir = 0;
uint32_t swBaslangic = 0;

// ---- Kesme ve zamanlayici ile paylasilan degiskenler ----
volatile bool ornekZamani = false;             // esp_timer: her 10 ms
volatile uint32_t swKesmeSayisi = 0;           // SW-420 kesmesi
volatile unsigned long swSonKesme = 0;
volatile bool butonBayrak = false;             // buton kesmesi
volatile unsigned long butonSon = 0;
esp_timer_handle_t olcumZamanlayici;

void zamanlayiciCb(void* arg) { ornekZamani = true; }
void IRAM_ATTR swKesmesi() { swKesmeSayisi++; swSonKesme = millis(); }
void IRAM_ATTR butonKesmesi() {
  unsigned long t = millis();
  if (t - butonSon > 200) { butonSon = t; butonBayrak = true; }   // 200 ms sicrama engeli
}

bool swEtkin(unsigned long now) {
  return swKesmeSayisi > 0 && (now - swSonKesme) < SW_PENCERE;
}

float tampon[256];
unsigned long toplamOrnek = 0;

QueueHandle_t mesajKuyrugu;
WebServer server(80);

// ---------- Web sayfasi (D3.js) ----------
const char SAYFA[] PROGMEM = R"rawliteral(
<!DOCTYPE html><html lang="tr"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Deprem Algılama Paneli</title>
<script src="https://cdn.jsdelivr.net/npm/d3@7"></script>
<style>
:root{--bg:#0f172a;--kart:#1e293b;--yazi:#e2e8f0;--soluk:#94a3b8}
*{box-sizing:border-box}
body{margin:0;font-family:Arial,sans-serif;background:var(--bg);color:var(--yazi);padding:16px;max-width:1000px;margin:auto}
h1{font-size:20px;margin:0 0 4px}
.alt{color:var(--soluk);font-size:13px;margin-bottom:16px}
.satir{display:flex;gap:12px;flex-wrap:wrap;margin-bottom:12px}
.kart{background:var(--kart);border-radius:12px;padding:12px 16px;flex:1;min-width:130px}
.kart small{color:var(--soluk);display:block;margin-bottom:4px}
.kart b{font-size:22px}
#durum{color:#0f172a;text-align:center;transition:background .2s}
svg{width:100%;height:auto;background:var(--kart);border-radius:12px}
.eksen text{fill:#94a3b8;font-size:12px}
.eksen path,.eksen line{stroke:#475569}
</style></head><body>
<h1>ESP32 Deprem Algılama Paneli</h1>
<div class="alt">CENGaverler · BMM4105 Gömülü Sistemler · <span id="bag">Bağlanıyor...</span></div>
<div class="satir">
<div class="kart" id="durum"><small style="color:#0f172a">Durum</small><b id="durumYazi">SAKİN</b></div>
<div class="kart"><small>Anlık sarsıntı</small><b id="anlik">0.00 g</b></div>
<div class="kart"><small>Maksimum</small><b id="maks">0.00 g</b></div>
<div class="kart"><small>SW-420</small><b id="sw">—</b></div>
<div class="kart"><small>Röle</small><b id="role">KAPALI</b></div>
</div>
<svg id="grafik"></svg>
<script>
const RENK=['#22c55e','#eab308','#f97316','#ef4444'];
const AD=['SAKİN','HAFİF','ORTA','ŞİDDETLİ'];
const W=900,H=380,m={t:20,r:70,b:34,l:50};
const svg=d3.select('#grafik').attr('viewBox','0 0 '+W+' '+H);
const x=d3.scaleLinear().domain([-6,0]).range([m.l,W-m.r]);
const y=d3.scaleLinear().domain([0,1.2]).range([H-m.b,m.t]);
const gx=svg.append('g').attr('class','eksen').attr('transform','translate(0,'+(H-m.b)+')');
const gy=svg.append('g').attr('class','eksen').attr('transform','translate('+m.l+',0)');
const gEsik=svg.append('g');
const alan=svg.append('path').attr('fill','#38bdf8').attr('fill-opacity',0.18);
const cizgi=svg.append('path').attr('fill','none').attr('stroke','#38bdf8').attr('stroke-width',2);
svg.append('text').attr('x',m.l+6).attr('y',m.t+4).attr('fill','#94a3b8').attr('font-size',12).text('Sarsıntı şiddeti (g)');
let veri=[],son=0;
function ciz(esik){
  const n=veri.length; if(n<2) return;
  y.domain([0,Math.max(1.2,d3.max(veri)*1.1)]);
  const xs=function(i){return x((i-(n-1))/100);};
  gx.call(d3.axisBottom(x).ticks(6).tickFormat(function(d){return d+' sn';}));
  gy.call(d3.axisLeft(y).ticks(6));
  const hat=gEsik.selectAll('g').data(esik.map(function(v,i){return {v:v,ad:AD[i+1],r:RENK[i+1]};})).join(function(e){const g=e.append('g');g.append('line');g.append('text');return g;});
  hat.select('line').attr('x1',m.l).attr('x2',W-m.r).attr('y1',function(d){return y(d.v);}).attr('y2',function(d){return y(d.v);}).attr('stroke',function(d){return d.r;}).attr('stroke-dasharray','6 4');
  hat.select('text').attr('x',W-m.r+6).attr('y',function(d){return y(d.v)+4;}).attr('fill',function(d){return d.r;}).attr('font-size',12).text(function(d){return d.ad;});
  alan.attr('d',d3.area().x(function(d,i){return xs(i);}).y0(y(0)).y1(function(d){return y(d);})(veri));
  cizgi.attr('d',d3.line().x(function(d,i){return xs(i);}).y(function(d){return y(d);})(veri));
}
function guncelle(j){
  const s=j.alarm?j.sinif:0;
  const d=document.getElementById('durum');
  d.style.background=RENK[s];
  document.getElementById('durumYazi').textContent=AD[s];
  document.getElementById('anlik').textContent=(veri.length?veri[veri.length-1]:0).toFixed(2)+' g';
  document.getElementById('maks').textContent=Number(j.maks).toFixed(2)+' g';
  document.getElementById('sw').textContent=j.sw?'TİTREŞİM':'—';
  document.getElementById('role').textContent=j.role?'AÇIK':'KAPALI';
  document.getElementById('grafik').style.outline=j.alarm?('3px solid '+RENK[s]):'none';
  ciz(j.e);
}
async function cek(){
  try{
    const r=await fetch('/veri?from='+son,{cache:'no-store'});
    const j=await r.json();
    son=j.n;
    for(let i=0;i<j.d.length;i++) veri.push(j.d[i]);
    if(veri.length>600) veri.splice(0,veri.length-600);
    guncelle(j);
    document.getElementById('bag').textContent='Bağlı';
  }catch(e){
    document.getElementById('bag').textContent='Bağlantı yok';
  }
  setTimeout(cek,150);
}
cek();
</script></body></html>
)rawliteral";

void sayfaGonder() {
  server.send_P(200, "text/html; charset=utf-8", SAYFA);
}

void veriGonder() {
  unsigned long n = toplamOrnek;
  unsigned long from = server.hasArg("from") ? strtoul(server.arg("from").c_str(), NULL, 10) : 0;
  if (from > n) from = 0;
  if (n - from > 256) from = n - 256;
  String s;
  s.reserve(3000);
  s = "{\"n\":" + String(n);
  s += ",\"alarm\":" + String(alarmVar ? 1 : 0);
  s += ",\"sinif\":" + String(sinif);
  s += ",\"maks\":" + String(maksFark, 2);
  s += ",\"sw\":" + String(swEtkin(millis()) ? 1 : 0);
  s += ",\"role\":" + String(roleAcikMi ? 1 : 0);
  s += ",\"e\":[" + String(ESIK_HAFIF, 2) + "," + String(ESIK_ORTA, 2) + "," + String(ESIK_SIDDETLI, 2) + "]";
  s += ",\"d\":[";
  for (unsigned long i = from; i < n; i++) {
    if (i > from) s += ",";
    s += String(tampon[i % 256], 3);
  }
  s += "]}";
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", s);
}

// ---------- Telegram ----------
void telegramGonder(const char* metin) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Telegram: Wi-Fi yok, mesaj gonderilemedi.");
    return;
  }
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  String url = String("https://api.telegram.org/bot") + BOT_TOKEN + "/sendMessage";
  if (!http.begin(client, url)) return;
  http.addHeader("Content-Type", "application/json");
  String govde = String("{\"chat_id\":\"") + CHAT_ID + "\",\"text\":\"" + metin + "\"}";
  int kod = http.POST(govde);
  Serial.printf("Telegram yanit kodu: %d (200 = basarili)\n", kod);
  http.end();
}

void telegramGorevi(void* p) {
  char mesaj[160];
  for (;;) {
    if (xQueueReceive(mesajKuyrugu, mesaj, portMAX_DELAY) == pdTRUE) telegramGonder(mesaj);
  }
}

void mesajGonder(const char* m) {
  char buf[160];
  strncpy(buf, m, 159);
  buf[159] = 0;
  xQueueSend(mesajKuyrugu, buf, 0);
}

// ---------- Role ----------
void roleAc()    { if (!roleAcikMi) { pinMode(ROLE, OUTPUT); digitalWrite(ROLE, LOW); roleAcikMi = true; } }
void roleKapat() { if (roleAcikMi)  { pinMode(ROLE, INPUT); roleAcikMi = false; } }

// ---------- MPU6050 ----------
bool okuG(float &toplam) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(0x3B);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(MPU_ADDR, (uint8_t)6, (uint8_t)true) != 6) return false;
  int16_t rx = (Wire.read() << 8) | Wire.read();
  int16_t ry = (Wire.read() << 8) | Wire.read();
  int16_t rz = (Wire.read() << 8) | Wire.read();
  float ax = rx / LSB_PER_G, ay = ry / LSB_PER_G, az = rz / LSB_PER_G;
  toplam = sqrt(ax * ax + ay * ay + az * az);
  return true;
}

const char* sinifAdi(int s) {
  if (s == 3) return "SIDDETLI";
  if (s == 2) return "ORTA";
  if (s == 1) return "HAFIF";
  return "YOK";
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_KIRMIZI, OUTPUT);
  pinMode(LED_YESIL, OUTPUT);
  pinMode(BUZZER, OUTPUT);
  pinMode(BUTON, INPUT_PULLUP);
  pinMode(SW420, INPUT);
  roleKapat();

  Wire.begin(21, 22);
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(0x6B);
  Wire.write(0x00);
  if (Wire.endTransmission(true) != 0) {
    Serial.println("HATA: MPU6050 bulunamadi!");
    while (true) delay(1000);
  }

  Serial.println("Kalibrasyon: karti 1 saniye oynatmayin...");
  digitalWrite(LED_KIRMIZI, HIGH);
  digitalWrite(LED_YESIL, HIGH);
  float toplamSum = 0; int adet = 0;
  for (int i = 0; i < 100; i++) {
    float g;
    if (okuG(g)) { toplamSum += g; adet++; }
    delay(10);
  }
  if (adet > 0) baseline = toplamSum / adet;
  Serial.printf("Baseline = %.3f g.\n", baseline);

  mesajKuyrugu = xQueueCreate(5, 160);
  xTaskCreate(telegramGorevi, "telegram", 8192, NULL, 1, NULL);
  Serial.print("Wi-Fi baglaniyor");
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_SIFRE);
  unsigned long bas = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - bas < 15000) {
    delay(500);
    Serial.print(".");
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("\nWi-Fi baglandi.\n");
    Serial.printf(">>> PANEL ADRESI: http://%s/ <<<\n", WiFi.localIP().toString().c_str());
    mesajGonder("Deprem algilama sistemi acildi ve hazir.");
  } else {
    Serial.println("\nWi-Fi baglanamadi. Panel ve bildirim calismaz, sistem yine de calisir.");
  }

  server.on("/", sayfaGonder);
  server.on("/veri", veriGonder);
  server.begin();

  // Kesmeler: buton (susturma) ve SW-420 (titresim)
  attachInterrupt(digitalPinToInterrupt(BUTON), butonKesmesi, FALLING);
  attachInterrupt(digitalPinToInterrupt(SW420), swKesmesi, CHANGE);

  // Zamanlayici: 10 ms periyot = 100 Hz ornekleme
  esp_timer_create_args_t zArgs = {};
  zArgs.callback = &zamanlayiciCb;
  zArgs.name = "olcum";
  esp_timer_create(&zArgs, &olcumZamanlayici);
  esp_timer_start_periodic(olcumZamanlayici, 10000);

  Serial.println("Hazir. Karti elinizde sallayin.");
}

void isle(float fark, unsigned long now) {
  sonFark = fark;
  tampon[toplamOrnek % 256] = fark;
  toplamOrnek++;

  if (fark >= ESIK_HAFIF) {
    sayac = min(sayac + 1, 50);
    sonHareket = now;
    if (fark > maksFark) maksFark = fark;
  } else if (sayac > 0) {
    sayac--;
  }

  if (!alarmVar && sayac >= SAYAC_ESIK) {
    alarmVar = true;
    sessiz = false;
    gonderilenSinif = 0;
    alarmBas = now;
    swBaslangic = swKesmeSayisi;
    Serial.println(">>> SARSINTI ALGILANDI <<<");
    mesajGonder("DEPREM UYARISI! Sarsinti algilandi.");
  }

  if (alarmVar) {
    if (maksFark >= ESIK_SIDDETLI) sinif = 3;
    else if (maksFark >= ESIK_ORTA) sinif = 2;
    else sinif = 1;

    if (sinif == 3 && gonderilenSinif < 3) {
      gonderilenSinif = 3;
      mesajGonder("SIDDETLI sarsinti! Acil durum!");
    }

    if (now - sonHareket > BITIS_BEKLEME) {
      uint32_t swSayi = swKesmeSayisi - swBaslangic;
      char ozet[160];
      snprintf(ozet, sizeof(ozet), "Sarsinti bitti. Sinif: %s, maks: %.2f g, sure: %lu ms, SW-420: %s",
               sinifAdi(sinif), maksFark, (now - alarmBas), swSayi > 0 ? "titresim algiladi" : "algilamadi");
      Serial.printf("<<< %s >>>\n", ozet);
      mesajGonder(ozet);
      alarmVar = false;
      sinif = 0;
      sayac = 0;
      maksFark = 0;
      sessiz = false;
    }
  } else if (sayac == 0) {
    maksFark = 0;
  }
}

void cikislar(unsigned long now) {
  if (!alarmVar) {
    digitalWrite(LED_YESIL, HIGH);
    digitalWrite(LED_KIRMIZI, LOW);
    digitalWrite(BUZZER, LOW);
    roleKapat();
    return;
  }
  digitalWrite(LED_YESIL, LOW);
  roleAc();

  bool kirmizi;
  if (sinif == 3) kirmizi = true;
  else {
    unsigned long yarim = (sinif == 2) ? 150 : 300;
    kirmizi = ((now / yarim) % 2 == 0);
  }
  digitalWrite(LED_KIRMIZI, kirmizi);

  bool bz = false;
  if (!sessiz) bz = (sinif == 3) ? true : kirmizi;
  digitalWrite(BUZZER, bz);
}

void loop() {
  unsigned long now = millis();

  // Zamanlayici her 10 ms'de bayrak kaldirir
  if (ornekZamani) {
    ornekZamani = false;
    float g;
    if (okuG(g)) isle(fabs(g - baseline), now);
  }

  server.handleClient();

  // Buton kesmesi bayragi
  if (butonBayrak) {
    butonBayrak = false;
    if (alarmVar && !sessiz) {
      sessiz = true;
      Serial.println("Buzzer susturuldu (buton).");
    }
  }

  cikislar(now);

  unsigned long aralik = alarmVar ? 200 : 1000;
  if (now - sonYazdir >= aralik) {
    sonYazdir = now;
    if (alarmVar) Serial.printf("[%s] anlik: %.2f g, maks: %.2f g, SW-420: %s\n",
                                sinifAdi(sinif), sonFark, maksFark, swEtkin(now) ? "titresim" : "-");
    else Serial.printf("Sakin. fark: %.3f g\n", sonFark);
  }
}
