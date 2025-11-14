#include <Arduino.h>

#if defined(ESP8266)
#include <ESP8266WiFi.h>
#include <WiFiClientSecureBearSSL.h>
#elif defined(ESP32)
#include <WiFi.h>
#include <WiFiClientSecure.h>
#else
#error "This sketch supports ESP8266 or ESP32 only"
#endif

#include <PubSubClient.h>
#include <DHTesp.h>   // add DHT library

// WiFi credentials
const char* ssid = "Ayman";
const char* password = "12345678";

// MQTT / Thinger.io
const char* mqtt_server = "maisonneuve.aws.thinger.io";
const uint16_t mqtt_port = 8883;
const char* device_id = "NodeMCU";
const char* device_token = "NquV52Ql9o!HrLmZ";

// bucket / topic settings
const char* bucket_name = "NodeMCU_Data";
const char* bucket_topic = "NodeMCU_MQTT_TOPIC"; // topic published to (Thinger.io console should be configured to accept bucket data)

DHTesp dht;                     // DHT object
const uint8_t DHT_PIN = D4;     // NodeMCU common pin for DHT; change to your pin if different

// intervals (made faster)
const unsigned long STATUS_INTERVAL_MS = 1000;   // print status every 1s
const unsigned long DHT_INTERVAL_MS    = 1100;   // read DHT every 1.1s (DHT11 minimum ~1s)
const unsigned long MQTT_RETRY_DELAY_MS = 500;   // retry MQTT connect faster

#if defined(ESP8266)
BearSSL::WiFiClientSecure net;
#else
WiFiClientSecure net;
#endif
PubSubClient mqtt(net);

// put function declarations here:
int myFunction(int, int);
void mqttCallback(char* topic, byte* payload, unsigned int length);
void mqttReconnect();

void setup() {
  // initialize Serial for console output
  Serial.begin(115200);
  delay(100);
  Serial.println();
  Serial.println("Starting setup...");

  // initialize DHT
  dht.setup(DHT_PIN, DHTesp::DHT11);
  dht.resetTimer();
  Serial.print("DHT initialized on pin ");
  Serial.println(DHT_PIN);

  // connect to WiFi
  Serial.print("Connecting to WiFi SSID: ");
  Serial.println(ssid);

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);

  unsigned long start = millis();
  const unsigned long timeout = 20000; // 20 seconds
  while (WiFi.status() != WL_CONNECTED && (millis() - start) < timeout) {
    Serial.print(".");
    delay(500);
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println();
    Serial.println("WiFi connected!");
    Serial.print("IP address: ");
    Serial.println(WiFi.localIP());
    Serial.print("RSSI: ");
    Serial.println(WiFi.RSSI());
  } else {
    Serial.println();
    Serial.println("Failed to connect within timeout.");
    Serial.print("Final WiFi status: ");
    Serial.println(WiFi.status());
  }

  // MQTT client setup
#if defined(ESP8266)
  net.setInsecure(); // easier for testing (NOT recommended for production)
#else
  net.setInsecure(); // ESP32: disable cert verification for quick test (NOT recommended for production)
#endif

  mqtt.setClient(net);
  mqtt.setServer(mqtt_server, mqtt_port);
  mqtt.setCallback(mqttCallback);

  // try connecting immediately (will retry in loop if fails)
  mqttReconnect();

  // example use of existing function and print result
  int result = myFunction(2, 3);
  Serial.print("myFunction(2,3) = ");
  Serial.println(result);
}

void loop() {
  // maintain MQTT connection and print WiFi/MQTT status periodically
  static unsigned long lastStatus = 0;
  static unsigned long lastDHT = 0;

  if (!mqtt.connected()) {
    mqttReconnect();
  } else {
    mqtt.loop();
  }

  // periodic WiFi / MQTT status (faster)
  if (millis() - lastStatus > STATUS_INTERVAL_MS) {
    lastStatus = millis();
    Serial.print("WiFi status: ");
    Serial.print(WiFi.status());
    if (WiFi.status() == WL_CONNECTED) {
      Serial.print("  IP: ");
      Serial.print(WiFi.localIP());
      Serial.print("  RSSI: ");
      Serial.print(WiFi.RSSI());
    }
    Serial.print("  MQTT connected: ");
    Serial.println(mqtt.connected() ? "yes" : "no");
  }

  // read DHT at faster interval (respecting DHT11 ~1s min)
  if (millis() - lastDHT > DHT_INTERVAL_MS) {
    lastDHT = millis();
    float t = dht.getTemperature();
    float h = dht.getHumidity();
    Serial.print("DHT status: ");
    Serial.println(dht.getStatusString());
    if (isnan(t) || isnan(h)) {
      Serial.println("DHT read failed (NaN).");
    } else {
      // temperature already in Celsius
      char payload[128];
      int len = snprintf(payload, sizeof(payload),
        "{\"device\":\"%s\",\"temperature\":%.1f,\"humidity\":%.1f}",
        device_id, t, h);
      Serial.printf("Temperature: %.1f °C  Humidity: %.1f %%\r\n", t, h);

      // publish to the bucket topic
      bool ok = mqtt.publish(bucket_topic, payload, len);
      Serial.print("Published to topic '");
      Serial.print(bucket_topic);
      Serial.print("': ");
      Serial.println(ok ? "OK" : "FAILED");
    }
  }
}

// MQTT callback
void mqttCallback(char* topic, byte* payload, unsigned int length) {
  Serial.print("MQTT msg on [");
  Serial.print(topic);
  Serial.print("] : ");
  for (unsigned int i = 0; i < length; i++) {
    Serial.write(payload[i]);
  }
  Serial.println();
}

// reconnect helper
void mqttReconnect() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi not connected, cannot connect MQTT");
    return;
  }

  if (mqtt.connected()) return;

  Serial.print("Connecting to MQTT ");
  Serial.print(mqtt_server);
  Serial.print(":");
  Serial.println(mqtt_port);

  // Use username provided: "aymand"
  if (mqtt.connect(device_id, "aymand", device_token)) {
    Serial.println("MQTT connected");
    // subscribe to topic(s) if needed
    mqtt.subscribe("test/topic"); // change to topics you need
    // publish a test message to the bucket topic on connect
    mqtt.publish(bucket_topic, "{\"status\":\"connected\"}");
  } else {
    Serial.print("MQTT connect failed, rc=");
    Serial.println(mqtt.state());
    delay(MQTT_RETRY_DELAY_MS);
  }
}

// put function definitions here:
int myFunction(int x, int y) {
  return x + y;
}