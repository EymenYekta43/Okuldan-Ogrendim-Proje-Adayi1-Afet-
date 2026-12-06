#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <Wire.h>

// --- 1. KULLANICI AYARLARI ---
const char* ssid = "WIFI_ADINIZ";
const char* password = "WIFI_SIFRENIZ";

// Web Uygulaması / Bildirim Sunucusu Adresi (Replit veya yerel sunucu adresiniz)
const char* appWebhookUrl = "http://192.168.1.100:5000/deprem-uyari";

// Okul veya Evinizin Konumu (Örnek: Ankara)
const float EV_ENLEM = 39.9334;
const float EV_BOYLAM = 32.8597;
const float MAX_MESAFE_KM = 50.0; // Kaç km yarıçaptaki depremler izlensin?
const float MIN_BUYUKLUK = 5.0;   // Kaç şiddetinden büyük depremler alarm versin?

// --- 2. PIN VE SENSÖR AYARLARI ---
const int MPU_addr = 0x68;
const int buzzerPin = D5;
const int redLedPin = D6;
const int greenLedPin = D7;

const float SHAKE_THRESHOLD = 2.2; // Fiziksel sarsıntı eşiği (Yanlış alarmları önler)
unsigned long sonApiKontrol = 0;
const unsigned long API_ARALIGI = 15000; // 15 saniyede bir uzak deprem verisi kontrolü

void setup() {
  Serial.begin(115200);
  Wire.begin(D2, D1); // SDA = D2, SCL = D1

  pinMode(buzzerPin, OUTPUT);
  pinMode(redLedPin, OUTPUT);
  pinMode(greenLedPin, OUTPUT);

  digitalWrite(buzzerPin, LOW);
  digitalWrite(redLedPin, LOW);
  digitalWrite(greenLedPin, HIGH); // Sistem hazır (Yeşil LED aktif)

  // MPU6050 Başlatma
  Wire.beginTransmission(MPU_addr);
  Wire.write(0x6B);
  Wire.write(0);
  Wire.endTransmission(true);

  // Wi-Fi Bağlantısı
  WiFi.begin(ssid, password);
  Serial.print("Wi-Fi baglaniyor");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nBaglandi! IP: " + WiFi.localIP().toString());
}

void loop() {
  // A) ANLIK FİZİKSEL SARSINTI KONTROLÜ (P Dalgası / Yerel Sarsıntı)
  float ivme = ivmeOku();
  if (ivme > SHAKE_THRESHOLD) {
    alarmTetikle("YEREL SARSINTI ALGILANDI! Ivme: " + String(ivme) + "G");
  }

  // B) UZAK ÇEVRE (>5.0 BÜYÜKLÜK) DEPREM ERKEN UYARI KONTROLÜ
  if (millis() - sonApiKontrol > API_ARALIGI) {
    sonApiKontrol = millis();
    uzakDepremKontrolEt();
  }

  delay(100);
}

float ivmeOku() {
  Wire.beginTransmission(MPU_addr);
  Wire.write(0x3B);
  Wire.endTransmission(false);
  Wire.requestFrom(MPU_addr, 6, true);

  int16_t ax = Wire.read() << 8 | Wire.read();
  int16_t ay = Wire.read() << 8 | Wire.read();
  int16_t az = Wire.read() << 8 | Wire.read();

  return sqrt(pow(ax, 2) + pow(ay, 2) + pow(az, 2)) / 16384.0;
}

void uzakDepremKontrolEt() {
  if (WiFi.status() != WL_CONNECTED) return;

  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;

  // Kandilli / açık kaynak deprem API örneği
  if (http.begin(client, "https://api.orhanaydogdu.com.tr/deprem/kandilli/live")) {
    int httpCode = http.GET();
    if (httpCode == 200) {
      String payload = http.getString();
      DynamicJsonDocument doc(4096);
      DeserializationError error = deserializeJson(doc, payload);

      if (!error) {
        JsonObject sonDeprem = doc["result"][0];
        float mag = sonDeprem["mag"];
        float lat = sonDeprem["geojson"]["coordinates"][1];
        float lon = sonDeprem["geojson"]["coordinates"][0];
        String yer = sonDeprem["title"];

        float mesafe = mesafeHesapla(EV_ENLEM, EV_BOYLAM, lat, lon);

        if (mag >= MIN_BUYUKLUK && mesafe <= MAX_MESAFE_KM) {
          alarmTetikle("ERKEN UYARI! " + String(mesafe, 1) + " km uzakta " + String(mag) + " buyuklugunde deprem: " + yer);
        }
      }
    }
    http.end();
  }
}

void alarmTetikle(String sebep) {
  Serial.println("ALARM: " + sebep);
  digitalWrite(greenLedPin, LOW);

  // Mobil Uygulamaya Bildirim Gönder
  if (WiFi.status() == WL_CONNECTED) {
    WiFiClient client;
    HTTPClient http;
    http.begin(client, appWebhookUrl);
    http.addHeader("Content-Type", "application/json");
    http.POST("{\"durum\":\"TEHLIKE\",\"mesaj\":\"" + sebep + "\"}");
    http.end();
  }

  // 5 Saniye Sesli ve Işıklı Uyarı
  for (int i = 0; i < 10; i++) {
    digitalWrite(buzzerPin, HIGH);
    digitalWrite(redLedPin, HIGH);
    delay(250);
    digitalWrite(buzzerPin, LOW);
    digitalWrite(redLedPin, LOW);
    delay(250);
  }

  digitalWrite(greenLedPin, HIGH);
}

// İki koordinat arası kuş uçuşu mesafe (Haversine Formülü - km)
float mesafeHesapla(float lat1, float lon1, float lat2, float lon2) {
  float R = 6371.0;
  float dLat = radians(lat2 - lat1);
  float dLon = radians(lon2 - lon1);
  float a = sin(dLat / 2) * sin(dLat / 2) +
            cos(radians(lat1)) * cos(radians(lat2)) *
            sin(dLon / 2) * sin(dLon / 2);
  float c = 2 * atan2(sqrt(a), sqrt(1 - a));
  return R * c;
}
