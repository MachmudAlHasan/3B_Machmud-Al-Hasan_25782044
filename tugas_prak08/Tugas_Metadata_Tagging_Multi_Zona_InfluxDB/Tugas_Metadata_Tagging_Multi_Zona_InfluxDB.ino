/*
 * ==============================================================================
 * TUGAS MODUL 8: IMPLEMENTASI METADATA TAGGING MULTI-ZONA & INFLUXDB V2
 * ==============================================================================
 */

#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <DHT.h>

// 1. Kredensial Jaringan Wi-Fi
const char* ssid     = "ADVAN V1 PRO-85313C";
const char* password = "F2E05CD3";

// 2. Konfigurasi Broker MQTT Lokal
const char* mqttServer = "192.168.0.196";
const int   mqttPort   = 1883;
const char* mqttUser   = "admin";
const char* mqttPass   = "rahasia123";

// 3. Konfigurasi Identitas Node, Zona, & Topik MQTT
const char* clientId      = "ESP8266_Local_Node01";
const char* zonaNode      = "Zona-A";
const char* lokasiNode    = "Gedung Industri A";
const char* tipeSensor    = "DHT22";
const char* topicPubTele  = "kampus/labiot/telemetri";
const char* topicSubCmd   = "kampus/labiot/kendali";

// 4. Konfigurasi Alokasi Pin Perangkat Keras
const byte dhtPin = 2; // Pin D4 (GPIO 2)
const byte ledPin = 5; // Pin D1 (GPIO 5)

#define DHTTYPE DHT22

DHT dht(dhtPin, DHTTYPE);
WiFiClient espClient;
PubSubClient client(espClient);

unsigned long lastTeleTime = 0;
const unsigned long teleInterval = 4000;

void onMessageCallback(char* topic, byte* payload, unsigned int length) {
  char incomingBuffer[length + 1];
  memcpy(incomingBuffer, payload, length);
  incomingBuffer[length] = '\0';

  Serial.println("\n----------------------------------------");
  Serial.printf("[KENDALI MASUK] Topik: %s\n", topic);
  Serial.printf("[PAYLOAD]       : %s\n", incomingBuffer);

  StaticJsonDocument<256> doc;
  DeserializationError err = deserializeJson(doc, incomingBuffer);

  if (err) {
    Serial.printf("[ERROR] Gagal parsing JSON instruksi: %s\n", err.c_str());
    return;
  }

  if (doc.containsKey("led")) {
    int stateLED = doc["led"];
    digitalWrite(ledPin, stateLED == 1 ? HIGH : LOW);
    Serial.printf("--> [AKTUATOR] Status LED diubah menjadi: %s\n", stateLED == 1 ? "MENYALA" : "PADAM");
  }
  Serial.println("----------------------------------------");
}

void connectToWiFi() {
  Serial.println();
  Serial.print("[Wi-Fi] Menghubungkan ke ");
  Serial.println(ssid);
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\n[Wi-Fi] Berhasil Terhubung!");
  Serial.print("[Wi-Fi] IP NodeMCU: ");
  Serial.println(WiFi.localIP());
}

void reconnectMQTT() {
  while (!client.connected()) {
    Serial.print("[MQTT] Menghubungkan ke Broker Lokal (");
    Serial.print(mqttServer);
    Serial.print(")...");

    if (client.connect(clientId, mqttUser, mqttPass)) {
      Serial.println(" Sukses Terhubung!");
      client.subscribe(topicSubCmd);
      Serial.printf("[MQTT] Berlangganan topik kendali: %s\n", topicSubCmd);
    } else {
      Serial.printf(" Gagal (rc=%d). Mencoba lagi dalam 4 detik...\n", client.state());
      delay(4000);
    }
  }
}

void setup() {
  Serial.begin(115200);

  pinMode(ledPin, OUTPUT);
  digitalWrite(ledPin, LOW);

  dht.begin();
  connectToWiFi();

  client.setServer(mqttServer, mqttPort);
  client.setCallback(onMessageCallback);
  client.setBufferSize(512);
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    connectToWiFi();
  }

  if (!client.connected()) {
    reconnectMQTT();
  }
  client.loop();

  unsigned long now = millis();
  if (now - lastTeleTime >= teleInterval) {
    lastTeleTime = now;

    float t = dht.readTemperature();
    float h = dht.readHumidity();

    if (!isnan(t) && !isnan(h)) {
      StaticJsonDocument<300> docOut;
      docOut["node_id"]     = clientId;
      docOut["zona"]        = zonaNode;
      docOut["lokasi"]      = lokasiNode;
      docOut["tipe_sensor"] = tipeSensor;
      docOut["suhu"]        = serialized(String(t, 2));
      docOut["kelembapan"]  = serialized(String(h, 2));
      docOut["status_led"]  = digitalRead(ledPin);

      char teleBuffer[300];
      serializeJson(docOut, teleBuffer);

      bool success = client.publish(topicPubTele, teleBuffer);
      if (success) {
        Serial.printf("[TELEMETRI TERKIRIM] %s\n", teleBuffer);
      } else {
        Serial.println("[ERROR] Gagal memublikasikan telemetri ke broker!");
      }
    } else {
      Serial.println("[ERROR] Gagal membaca data dari sensor fisik DHT!");
    }
  }
}
