# ESP32 Tabanlı Deprem Sarsıntı Algılama ve Acil Durum Uyarı Sistemi

Balıkesir Üniversitesi, Bilgisayar Mühendisliği — BMM4105 Gömülü Sistemler Final Projesi (2026–2027 Güz)
Öğretim üyesi: Doç. Dr. Emre Ünsal · Takım: **CENGaverler**

ESP32, MPU6050 ivmeölçer ve SW-420 titreşim sensörüyle sarsıntıyı gerçek zamanlı algılayan, şiddetini üç sınıfa ayıran ve alarm üreten bir prototiptir. Alarm; LED, buzzer ve röle ile yerelde verilir, Telegram ile uzaktan bildirilir ve ESP32'nin kendi web sunucusunda D3.js ile canlı grafik olarak gösterilir.

> Bu bir erken uyarı sistemi değildir. Sarsıntıyı yerinde algılayan, eğitim amaçlı bir prototiptir.

## Özellikler

- 100 Hz ivme örnekleme (`esp_timer` zamanlayıcı kesmesi, 10 ms)
- Açılışta 1 s taban (yerçekimi) kalibrasyonu
- Üç şiddet sınıfı: **hafif** ≥ 0,15 g, **orta** ≥ 0,40 g, **şiddetli** ≥ 1,00 g
- Süre filtresi: en az 8 ardışık örnek (≈ 80 ms), kısa darbeler alarm üretmez
- Alarm 3 s sakin kalınca biter, özet mesaj gönderilir
- Buton kesmesiyle buzzer susturma (200 ms sekme engeli)
- SW-420 titreşim sensörü ikinci doğrulama olarak kesmeyle sayılır
- Telegram bildirimi (FreeRTOS görevi ve kuyruğu ile, örneklemeyi aksatmaz)
- ESP32 üzerinde web paneli: `/` canlı grafik, `/veri?from=n` JSON veri

## Donanım

| Bileşen | Bağlantı |
|---|---|
| ESP32 DevKit (WROOM-32D) | USB ile beslenir |
| MPU6050 (GY-521) | SDA → GPIO21, SCL → GPIO22, VCC → 3V3, GND |
| SW-420 | DO → GPIO25, VCC → 3V3, GND |
| Kırmızı LED + 220 Ω | GPIO18 |
| Yeşil LED + 220 Ω | GPIO19 |
| Aktif buzzer (5 V) | GPIO23 (+), (−) → GND |
| Röle modülü (1 kanal, düşük seviye tetikli) | IN → GPIO32, VCC → 5V, GND |
| Buton | GPIO26 (INPUT_PULLUP), diğer uç → GND |

Tüm GND uçları ortak bir GND rayında birleşir ve bu ray ESP32'nin GND pinine bağlanır (bağlanmazsa röle tetiklenmez). Röle çıkış tarafına yük ya da şebeke gerilimi bağlanmamıştır.

## Kurulum

1. Arduino IDE'yi kurun. Kart olarak **ESP32 Dev Module** ve doğru COM portunu seçin (gerekirse CP2102 USB sürücüsünü kurun).
2. Devreyi yukarıdaki tabloya göre kurun.
3. `deprem_v3/deprem_v3.ino` dosyasının başındaki alanları doldurun:
   ```cpp
   const char* WIFI_SSID  = "WIFI_ADI";
   const char* WIFI_SIFRE = "WIFI_SIFRESI";
   const char* BOT_TOKEN  = "BOT_TOKEN";
   const char* CHAT_ID    = "CHAT_ID";
   ```
   **Gerçek bilgilerinizi GitHub'a yüklemeyin.** ESP32 yalnızca 2,4 GHz Wi-Fi ağlarına bağlanır.
4. Telegram için: BotFather ile bir bot oluşturup token'ı alın, botunuza Telegram'da **Start** yazın, chat ID'nizi öğrenin.
5. Kodu yükleyin, seri monitörü **115200 baud**'a ayarlayın. Açılışta kartı yaklaşık 1 s sabit tutun.
6. Seri monitörde yazan **PANEL ADRESİ**'ni aynı Wi-Fi ağındaki bir tarayıcıda açın (D3.js internetten yüklendiği için tarayıcı cihazında internet de gerekir).
7. Kartı elinizde sallayarak alarmı deneyin.

## Test sonuçları (elle sallama, işlevsel doğrulama)

| Test | Sonuç |
|---|---|
| I²C taraması | MPU6050 0x68 adresinde kararlı bulundu |
| Sakin durum | Fark ≈ 0,00–0,04 g, alarm yok |
| Şiddetli sarsıntı | Sınıf ŞİDDETLİ, en büyük fark 1,28 g |
| Hafif sallama | Sınıf HAFİF, en büyük fark 0,31 g |
| Çıkışlar | Kırmızı LED, buzzer ve röle devreye girdi |
| SW-420 | Sallamada algıladı, sabitken algılamadı |
| Telegram | Mesaj yaklaşık 3 s içinde geldi |
| Web paneli | Grafik akıcı güncellendi, durum kartı ALARM oldu |

## Sınırlılıklar

- Sarsıntı elle oluşturulmuştur; gerçek deprem kaydı veya titreşim tablasıyla doğrulama yapılmamıştır, eşikler deneyseldir.
- P ve S dalgaları ayırt edilmez, bu yüzden erken uyarı sistemi değildir.
- Günlük titreşimler (araç geçişi, kapı çarpması) yanlış alarm üretebilir.
- Telegram internet, web paneli aynı yerel ağ ve internet (D3.js için) gerektirir.
- Telegram bağlantısında TLS sertifika doğrulaması yapılmaz (`setInsecure`).

## Bağlantılar

- Rapor ve sunum: ders teslimi kapsamında sunulmuştur.
- Demo videosu: *(buraya ekleyin)*

## Takım

| Üye | Ağırlıklı alan |
|---|---|
| Ceren Sarkun | Kod geliştirme, seri monitör testleri |
| Beyzanur Eliaçık | Devre kurulumu, donanım testleri |
| Verda Akca | Telegram, Wi-Fi, web paneli testi |

Kurulum, hata ayıklama ve testler üç üyeyle birlikte yürütülmüştür. Projede yapay zekâ aracı (Anthropic Claude) kullanılmıştır.
