/*
  Proyek Mini - Dashboard Node-RED untuk Kontrol Relay dan Monitoring Suhu
  - Kirim suhu DHT22 setiap 3 detik ke iot/[NIM]/sensor/suhu
  - Terima "ON"/"OFF" di iot/[NIM]/aktuator/relay  -> GPIO 26
  - Terima 0-255      di iot/[NIM]/aktuator/pwm    -> GPIO 2 (PWM)

  Library (Library Manager / libraries.txt di Wokwi):
  - PubSubClient
  - DHT sensor library (Adafruit)
*/

#include <WiFi.h>
#include <PubSubClient.h>
#include "DHT.h"

// ================= KONFIGURASI =================
const char* WIFI_SSID = "Wokwi-GUEST";   // ganti dengan WiFi asli jika pakai ESP32 fisik
const char* WIFI_PASS = "";              // password WiFi (kosong untuk Wokwi-GUEST)

const char* MQTT_SERVER = "broker.hivemq.com";
const int   MQTT_PORT   = 1883;

#define NIM "2410010248"
const char* TOPIC_SUHU  = "iot/" NIM "/sensor/suhu";
const char* TOPIC_RELAY = "iot/" NIM "/aktuator/relay";
const char* TOPIC_PWM   = "iot/" NIM "/aktuator/pwm";

#define DHT_PIN    4
#define DHT_TYPE   DHT22
#define RELAY_PIN  26
#define PWM_PIN    2

const unsigned long INTERVAL_PUBLISH = 3000;  // 3 detik

// Pengaturan PWM
const int PWM_FREQ = 5000;
const int PWM_RES  = 8;      // 8 bit -> 0-255
const int PWM_CH   = 0;      // dipakai pada core ESP32 versi 2.x

DHT dht(DHT_PIN, DHT_TYPE);
WiFiClient espClient;
PubSubClient client(espClient);
unsigned long lastPublish = 0;

// ================= FUNGSI PWM (kompatibel core 2.x dan 3.x) =================
void pwmSetup() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(PWM_PIN, PWM_FREQ, PWM_RES);
#else
  ledcSetup(PWM_CH, PWM_FREQ, PWM_RES);
  ledcAttachPin(PWM_PIN, PWM_CH);
#endif
}

void pwmWrite(int nilai) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(PWM_PIN, nilai);
#else
  ledcWrite(PWM_CH, nilai);
#endif
}

// ================= WIFI =================
void setupWifi() {
  Serial.print("Menghubungkan WiFi");
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  Serial.print("WiFi terhubung, IP: ");
  Serial.println(WiFi.localIP());
}

// ================= CALLBACK MQTT =================
void callback(char* topic, byte* payload, unsigned int length) {
  String message;
  for (unsigned int i = 0; i < length; i++) {
    message += (char)payload[i];
  }
  message.trim();

  Serial.print("[MQTT] Pesan masuk [");
  Serial.print(topic);
  Serial.print("]: ");
  Serial.println(message);

  if (String(topic) == TOPIC_RELAY) {
    if (message == "ON") {
      digitalWrite(RELAY_PIN, HIGH);
      Serial.println("[AKTUATOR] RELAY ON");
    } else if (message == "OFF") {
      digitalWrite(RELAY_PIN, LOW);
      Serial.println("[AKTUATOR] RELAY OFF");
    } else {
      Serial.println("[AKTUATOR] Perintah relay tidak dikenal");
    }
  }

  if (String(topic) == TOPIC_PWM) {
    int nilai = constrain(message.toInt(), 0, 255);
    pwmWrite(nilai);
    Serial.print("[AKTUATOR] PWM = ");
    Serial.println(nilai);
  }
}

// ================= RECONNECT MQTT =================
void reconnectMqtt() {
  while (!client.connected()) {
    Serial.print("Menghubungkan MQTT...");
    // Client ID unik agar tidak bentrok di broker publik
    String clientId = "ESP32-" NIM "-" + String(random(0xffff), HEX);
    if (client.connect(clientId.c_str())) {
      Serial.println("terhubung");
      client.subscribe(TOPIC_RELAY);
      client.subscribe(TOPIC_PWM);
      Serial.println("Subscribe: " + String(TOPIC_RELAY));
      Serial.println("Subscribe: " + String(TOPIC_PWM));
    } else {
      Serial.print("gagal, rc=");
      Serial.print(client.state());
      Serial.println(" coba lagi 3 detik");
      delay(3000);
    }
  }
}

// ================= SETUP & LOOP =================
void setup() {
  Serial.begin(115200);
  pinMode(RELAY_PIN, OUTPUT);
  digitalWrite(RELAY_PIN, LOW);
  pwmSetup();
  pwmWrite(0);

  dht.begin();
  setupWifi();

  client.setServer(MQTT_SERVER, MQTT_PORT);
  client.setCallback(callback);
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    setupWifi();
  }
  if (!client.connected()) {
    reconnectMqtt();
  }
  client.loop();

  unsigned long now = millis();
  if (now - lastPublish >= INTERVAL_PUBLISH) {
    lastPublish = now;

    float suhu = dht.readTemperature();
    if (isnan(suhu)) {
      Serial.println("[SENSOR] Gagal membaca DHT22");
      return;
    }

    char buf[10];
    dtostrf(suhu, 1, 1, buf);
    client.publish(TOPIC_SUHU, buf);
    Serial.print("[SENSOR] Publish suhu: ");
    Serial.print(TOPIC_SUHU);
    Serial.print(" -> ");
    Serial.print(buf);
    Serial.println(" C");
  }
}
