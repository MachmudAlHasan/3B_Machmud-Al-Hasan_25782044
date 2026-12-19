#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <DHT.h>

// 1. Kredensial Jaringan
const char* ssid = "MACHMUDALHASAN";
const char* password = "Dodol Garut";

// 2. Konfigurasi Broker MQTT Publik
const char* mqttServer = "broker.hivemq.com";
const int mqttPort = 1883;

// 3. IDENTITAS KLIEN (Ditambah penanda "_TugasAkhir")
const char* clientId = "25782044_TugasAkhir";

// 4. Pembagian Topik Mandiri (Mengikuti Diagram 6.7)
const char* topicTelemetri = "Politeknik_Negeri_Lampung/labiot/25782044/telemetri";
const char* topicKendali   = "Politeknik_Negeri_Lampung/labiot/25782044/kendali";
const char* topicAlert     = "Politeknik_Negeri_Lampung/labiot/25782044/alert";
const char* topicStatus    = "Politeknik_Negeri_Lampung/labiot/25782044/status";

// 5. Alokasi Pin Perangkat Keras
const byte dhtPin = 2; // Pin D4 (GPIO 2)
const byte ledPin = 5; // Pin D1 (GPIO 5)
#define DHTTYPE DHT22  // Sesuaikan dengan sensor fisikmu

DHT dht(dhtPin, DHTTYPE);
WiFiClient espClient;
PubSubClient client(espClient);

unsigned long lastTelemetryTime = 0;
const unsigned long telemetryInterval = 4000; 

// Variabel Global untuk Logika Keselamatan (Closed-Loop)
bool alertTerkirim = false; // Penanda (latch) agar pesan alert tidak dikirim berkali-kali
float suhuSekarang = 0.0;

// ================= FUNGSI CALLBACK (KENDALI MANUAL OVERRIDE) =================
void callback(char* topic, byte* payload, unsigned int length) {
  char incomingBuffer[length + 1];
  memcpy(incomingBuffer, payload, length);
  incomingBuffer[length] = '\0';

  StaticJsonDocument<256> doc;
  DeserializationError err = deserializeJson(doc, incomingBuffer);
  if (err) return;

  // Hanya izinkan kendali manual jika suhu AMAN (<= 31.0 C)
  if (doc.containsKey("led") && String(topic) == String(topicKendali)) {
    if (suhuSekarang <= 31.0) {
      int val = doc["led"];
      digitalWrite(ledPin, val == 1 ? HIGH : LOW);
      Serial.printf("--> [KENDALI MANUAL] LED: %s\n", val == 1 ? "ON" : "OFF");
    } else {
      // Jika suhu panas, tolak perintah override
      Serial.println("--> [KENDALI DITOLAK] Sistem dalam mode proteksi BAHAYA OVERHEAT!");
    }
  }
}

// ================= FUNGSI KONEKSI & LAST WILL TESTAMENT (LWT) =================
void reconnect() {
  while (!client.connected()) {
    Serial.print("Menghubungkan ke MQTT Broker... ");
    
    // Siapkan Pesan Wasiat LWT (Dieksekusi Broker jika ESP tiba-tiba mati)
    String lwtPayload = "{\"status\":\"OFFLINE\",\"keterangan\":\"Perangkat Terputus Tak Terduga\"}";
    
    // Connect dengan parameter LWT
    if (client.connect(clientId, NULL, NULL, topicStatus, 1, true, lwtPayload.c_str())) {
      Serial.println("Sukses Terhubung!");
      
      // Langsung berlangganan topik kendali
      client.subscribe(topicKendali);
      
      // Saat baru nyala, kirim pesan status ONLINE (Retained Message)
      String onlinePayload = "{\"status\":\"ONLINE\",\"keterangan\":\"Perangkat Beroperasi Normal\"}";
      client.publish(topicStatus, onlinePayload.c_str(), true);
      
    } else {
      Serial.printf("Gagal (rc=%d). Coba lagi dalam 4 detik...\n", client.state());
      delay(4000);
    }
  }
}

// ================= FUNGSI SETUP =================
void setup() {
  Serial.begin(115200);
  pinMode(ledPin, OUTPUT);
  digitalWrite(ledPin, LOW);
  dht.begin();

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  Serial.print("Menghubungkan Wi-Fi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWi-Fi Terkoneksi!");

  client.setServer(mqttServer, mqttPort);
  client.setCallback(callback);
}

// ================= FUNGSI LOOP UTAMA (CLOSED-LOOP ENGINE) =================
void loop() {
  if (!client.connected()) {
    reconnect();
  }
  client.loop(); 

  unsigned long now = millis();
  
  if (now - lastTelemetryTime >= telemetryInterval) {
    lastTelemetryTime = now;
    
    float t = dht.readTemperature();
    float h = dht.readHumidity();

    if (!isnan(t) && !isnan(h)) {
      suhuSekarang = t; // Simpan ke variabel global untuk dicek oleh callback
      
      // 1. Tentukan Kondisi Suhu
      String kondisiSuhu = (t <= 31.0) ? "NORMAL" : "PANAS";

      // 2. Kirim Telemetri Rutin
      StaticJsonDocument<256> docTelemetri;
      docTelemetri["node_id"] = clientId;
      docTelemetri["suhu"] = serialized(String(t, 2));
      docTelemetri["kelembapan"] = serialized(String(h, 2));
      docTelemetri["status_led"] = digitalRead(ledPin);
      docTelemetri["kondisi_suhu"] = kondisiSuhu; // Menambahkan variabel baru
      docTelemetri["uptime_detik"] = millis() / 1000;

      char bufferTelemetri[256];
      serializeJson(docTelemetri, bufferTelemetri);
      client.publish(topicTelemetri, bufferTelemetri);
      Serial.printf("[TELEMETRI] %s\n", bufferTelemetri);

      // 3. EDGE SAFETY ENGINE (Logika Keputusan Mandiri)
      if (t > 31.0) {
        if (!alertTerkirim) { // Jika baru pertama kali panas
          digitalWrite(ledPin, HIGH); // Nyalakan LED otomatis sebagai peringatan
          
          // Kirim pesan ke topik ALERT
          StaticJsonDocument<256> docAlert;
          docAlert["status"] = "BAHAYA";
          docAlert["parameter"] = "OVERHEAT";
          docAlert["nilai_suhu"] = serialized(String(t, 2));
          
          char bufferAlert[256];
          serializeJson(docAlert, bufferAlert);
          client.publish(topicAlert, bufferAlert);
          
          Serial.printf("!!! [ALERT] Sistem Terlalu Panas! %s\n", bufferAlert);
          alertTerkirim = true; // Tandai agar tidak spam pesan alert
        }
      } 
      // 4. Jika suhu kembali aman (<= 31.0 C)
      else if (t <= 31.0 && alertTerkirim) {
        alertTerkirim = false;
        digitalWrite(ledPin, LOW); // Matikan LED bahaya
        Serial.println("[INFO] Suhu kembali normal. Sistem aman.");
      }
    }
  }
}