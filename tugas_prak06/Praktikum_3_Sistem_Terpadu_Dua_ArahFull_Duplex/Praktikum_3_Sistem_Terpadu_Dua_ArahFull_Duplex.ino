#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <DHT.h>

// Kredensial Jaringan Wi-Fi (Sesuai Praktikum 1)
const char* ssid = "MACHMUDALHASAN";
const char* password = "Dodol Garut";

// Konfigurasi Broker MQTT Publik
const char* mqttServer = "broker.hivemq.com";
const int mqttPort = 1883;

// IDENTITAS KLIEN (Ditambah penanda "_Full" agar tidak bentrok dengan perangkat/praktikum sebelumnya)
const char* clientId = "25782044_Full";

// Pembagian Topik Mandiri (Menggunakan hirarki topik milikmu: 25782044)
const char* topicPublish   = "Politeknik_Negeri_Lampung/labiot/25782044/telemetri";
const char* topicSubscribe = "Politeknik_Negeri_Lampung/labiot/25782044/kendali";

// Alokasi Pin Perangkat Keras
const byte dhtPin = 2; // Pin D4 (GPIO 2) untuk Sensor DHT
const byte ledPin = 5; // Pin D1 (GPIO 5) untuk LED Indikator

// Mengatur tipe DHT. (Ubah DHT11 menjadi DHT22 jika sensor yang kamu pakai berwarna putih)
#define DHTTYPE DHT22  

DHT dht(dhtPin, DHTTYPE);
WiFiClient espClient;
PubSubClient client(espClient);

unsigned long lastTelemetryTime = 0;
const unsigned long telemetryInterval = 4000; // Siklus kirim data suhu setiap 4 detik

// Callback otomatis: Dijalankan jika ada pesan masuk pada topik "kendali"
void callback(char* topic, byte* payload, unsigned int length) {
  char incomingBuffer[length + 1];
  memcpy(incomingBuffer, payload, length);
  incomingBuffer[length] = '\0';

  Serial.println("----------------------------------------");
  Serial.printf("[KONTROL DITERIMA] Topik: %s | Payload: %s\n", topic, incomingBuffer);

  StaticJsonDocument<256> doc;
  DeserializationError err = deserializeJson(doc, incomingBuffer);
  
  if (err) {
    Serial.println("Gagal membedah payload JSON!");
    return;
  }

  // Jika payload berisi {"led": 1} atau {"led": 0}, maka nyalakan/matikan LED
  if (doc.containsKey("led")) {
    int val = doc["led"];
    digitalWrite(ledPin, val == 1 ? HIGH : LOW);
    Serial.printf("--> [INDIKATOR] Status LED diubah: %s\n", val == 1 ? "MENYALA" : "PADAM");
  }
  Serial.println("----------------------------------------");
}

void reconnect() {
  while (!client.connected()) {
    Serial.print("Menghubungkan kembali ke Broker...");
    if (client.connect(clientId)) {
      Serial.println(" Sukses Terhubung!");
      // Segera daftarkan langganan (subscribe) topik perintah kendali
      client.subscribe(topicSubscribe);
      Serial.printf("Subskripsi Topik: %s\n", topicSubscribe);
    } else {
      Serial.printf("Gagal (rc=%d). Coba lagi dalam 4 detik...\n", client.state());
      delay(4000);
    }
  }
}

void setup() {
  Serial.begin(115200);
  
  // Konfigurasi pin
  pinMode(ledPin, OUTPUT);
  digitalWrite(ledPin, LOW); // Status awal LED mati

  dht.begin();

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  Serial.print("Menghubungkan Wi-Fi");
  
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWi-Fi Terkoneksi!");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());

  // Konfigurasi server MQTT dan penempatan callback
  client.setServer(mqttServer, mqttPort);
  client.setCallback(callback);
}

void loop() {
  if (!client.connected()) {
    reconnect();
  }
  client.loop(); // Wajib dipanggil terus-menerus untuk memproses callback yang masuk

  unsigned long now = millis();
  
  // Blok pengiriman telemetri: Dijalankan setiap 4 detik (tanpa memblokir loop utama)
  if (now - lastTelemetryTime >= telemetryInterval) {
    lastTelemetryTime = now;

    float t = dht.readTemperature();
    float h = dht.readHumidity();

    // Hanya kirim jika pembacaan sensor berhasil (bukan NaN)
    if (!isnan(t) && !isnan(h)) {
      StaticJsonDocument<256> docOut;
      docOut["node_id"] = clientId;
      docOut["suhu"] = serialized(String(t, 2));
      docOut["kelembapan"] = serialized(String(h, 2));
      docOut["status_led"] = digitalRead(ledPin);

      char buffer[256];
      serializeJson(docOut, buffer);
      
      bool success = client.publish(topicPublish, buffer);
      if (success) {
        Serial.printf("[TELEMETRI TERKIRIM] %s\n", buffer);
      } else {
        Serial.println("[ERROR] Gagal memublikasikan telemetri!");
      }
    }
  }
}