#include <WiFi.h>
#include <PubSubClient.h>

#define RX_PIN 16
#define TX_PIN 17

HardwareSerial radarSerial(2);

const char* ssid = "KLEF";
const char* password = "";

const char* mqtt_server = "10.32.0.250";

WiFiClient espClient;
PubSubClient client(espClient);

byte frame[10];
int pos = 0;

int lastRaw = 0;
float ema = 0;

bool present = false;
bool moving = false;

unsigned long lastPresenceTime = 0;
unsigned long lastMotionTime = 0;

const float ALPHA = 0.3;

const int MOVING_THRESHOLD = 45;
const int PRESENCE_THRESHOLD = 8;

void setup_wifi() {

  delay(10);

  Serial.println();
  Serial.print("Connecting to WiFi");

  WiFi.begin(ssid, password);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println("");
  Serial.println("WiFi connected");
}

void reconnect() {

  while (!client.connected()) {

    Serial.print("Connecting MQTT...");

    if (client.connect("ESP32RadarClient")) {
      Serial.println("connected");
    } else {
      Serial.print("failed rc=");
      Serial.print(client.state());
      delay(2000);
    }
  }
}

void setup() {

  Serial.begin(115200);

  radarSerial.begin(115200, SERIAL_8N1, RX_PIN, TX_PIN);

  setup_wifi();

  client.setServer(mqtt_server, 1883);

  Serial.println("Radar MQTT System Started");
}

void loop() {

  if (!client.connected()) {
    reconnect();
  }

  client.loop();

  while (radarSerial.available()) {

    byte b = radarSerial.read();

    if (pos == 0 && b != 0x53) continue;
    if (pos == 1 && b != 0x59) {
      pos = 0;
      continue;
    }

    frame[pos++] = b;

    if (pos == 10) {

      pos = 0;

      if (frame[8] != 0x54 || frame[9] != 0x43)
        return;

      int raw = frame[6];

      if (raw > lastRaw + 70)
        raw = lastRaw;

      lastRaw = raw;

      if (ema == 0) ema = raw;
      ema = ALPHA * raw + (1 - ALPHA) * ema;

      unsigned long now = millis();

      if (ema > PRESENCE_THRESHOLD) {
        present = true;
        lastPresenceTime = now;
      }

      if (ema > MOVING_THRESHOLD) {
        moving = true;
        lastMotionTime = now;
      }

      if (moving && now - lastMotionTime > 1500)
        moving = false;

      if (present && now - lastPresenceTime > 5000) {
        present = false;
        moving = false;
      }

      String state;

      if (!present)
        state = "EMPTY";
      else if (moving)
        state = "MOVING";
      else
        state = "STILL";

      client.publish("home/radar/value", String(raw).c_str());
      client.publish("home/radar/state", state.c_str());
      client.publish("home/radar/presence", present ? "true" : "false");

      Serial.print("Raw: ");
      Serial.print(raw);

      Serial.print(" | EMA: ");
      Serial.print((int)ema);

      Serial.print(" | State: ");
      Serial.println(state);
    }
  }
}