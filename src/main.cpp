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
const uint16_t mqtt_port = 1883;
const char* device_id = "NodeMCU_Ayman";
const char* device_token = "wyhi31!";

// bucket / topic settings
//const char* bucket_name = "NodeMCU_Data";
//const char* bucket_topic = "NodeMCU_MQTT_TOPIC"; // topic published to (Thinger.io console should be configured to accept bucket data)
const char* servo_bucket = "ServoBucket";
const char* servo_topic = "SERVOCONTROL";

// NEW: separate humidity topic (so humidity can be subscribed to independently)
const char* humidity_topic = "NODEMCU_HUMIDITY";
const char* bucket_topic = "NODEMCUCONTROL";

DHTesp dht;                     // DHT object
const uint8_t DHT_PIN = D4;     // NodeMCU common pin for DHT; change to your pin if different

// Servo pin (no library)
const uint8_t SERVO_PIN = D2;   // servo signal pin

// intervals (made faster)
const unsigned long STATUS_INTERVAL_MS = 1000;   // print status every 1s
const unsigned long DHT_INTERVAL_MS    = 1100;   // read DHT every 1.1s (DHT11 minimum ~1s)
const unsigned long MQTT_RETRY_DELAY_MS = 500;   // retry MQTT connect faster

// network clients (both plain and secure available)
WiFiClient wifiClient;
#if defined(ESP8266)
BearSSL::WiFiClientSecure wifiClientSecure;
#else
WiFiClientSecure wifiClientSecure;
#endif
PubSubClient mqtt; // client set at runtime based on port/protocol

// Servo control state (manual PWM generation, 50Hz)
volatile unsigned int servoPulseWidth = 1500; // microseconds (1000..2000)
unsigned long servoPulseStart = 0;
unsigned long lastServoCycleMicros = 0;
bool servoPulseActive = false;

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

  // setup servo pin
  pinMode(SERVO_PIN, OUTPUT);
  digitalWrite(SERVO_PIN, LOW);
  Serial.print("Servo pin set to ");
  Serial.println(SERVO_PIN);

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

  // MQTT client setup: choose secure client only for TLS port (8883)
  mqtt.setServer(mqtt_server, mqtt_port);
  mqtt.setCallback(mqttCallback);

  if (mqtt_port == 8883) {
#if defined(ESP8266) || defined(ESP32)
    // disable cert verification for quick testing (NOT recommended for production)
    wifiClientSecure.setInsecure();
#endif
    mqtt.setClient(wifiClientSecure);
    Serial.println("Using secure TLS MQTT client");
  } else {
    mqtt.setClient(wifiClient); // plain TCP client for port 1883
    Serial.println("Using plain TCP MQTT client");
  }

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

  // Servo manual PWM generation (non-blocking)
  // 50 Hz => period 20,000 us. We set the pin HIGH for servoPulseWidth then LOW,
  // repeating every ~20000 us.
  unsigned long now = micros();
  if (!servoPulseActive) {
    if (now - lastServoCycleMicros >= 20000UL) {
      // start pulse
      digitalWrite(SERVO_PIN, HIGH);
      servoPulseStart = now;
      servoPulseActive = true;
    }
  } else {
    // currently pulsing; end pulse when duration reached
    if (now - servoPulseStart >= servoPulseWidth) {
      digitalWrite(SERVO_PIN, LOW);
      servoPulseActive = false;
      lastServoCycleMicros = now;
    }
  }

  // periodic WiFi / MQTT status (only show when there's an issue)
  if (millis() - lastStatus > STATUS_INTERVAL_MS) {
    lastStatus = millis();
    if (WiFi.status() != WL_CONNECTED) {
      Serial.print("WiFi NOT connected (status ");
      Serial.print(WiFi.status());
      Serial.println(")");
    }
    if (!mqtt.connected()) {
      Serial.println("MQTT not connected");
    }
  }

  // read DHT at faster interval (respecting DHT11 ~1s min)
  if (millis() - lastDHT > DHT_INTERVAL_MS) {
    lastDHT = millis();

    // Do the sensor read (DHTesp caches internally)
    float t = dht.getTemperature();
    float h = dht.getHumidity();
    String dhtStatus = dht.getStatusString();

    // Always publish sensor values when they are valid numbers.
    // Only print status messages when there's an issue.
    if (!isnan(t) && !isnan(h)) {
      // publish temperature (JSON) to NODEMCUCONTROL
      char tempPayload[128];
      int tlen = snprintf(tempPayload, sizeof(tempPayload),
        "{\"device\":\"%s\",\"temperature\":%.1f}",
        device_id, t);

      // publish humidity separately to NODEMCU_HUMIDITY (as JSON)
      char humPayload[64];
      int hlen = snprintf(humPayload, sizeof(humPayload),
        "{\"device\":\"%s\",\"humidity\":%.1f}",
        device_id, h);

      // ensure mqtt loop runs to keep connection healthy before publish
      if (mqtt.connected()) mqtt.loop();

      bool okTemp = mqtt.publish(bucket_topic, tempPayload, tlen);
      bool okHum  = mqtt.publish(humidity_topic, humPayload, hlen);

      Serial.printf("Temperature: %.1f °C  Humidity: %.1f %%\r\n", t, h);
      Serial.print("Published to topic '");
      Serial.print(bucket_topic);
      Serial.print("': ");
      Serial.println(okTemp ? "OK" : "FAILED");
      Serial.print("Published humidity to '");
      Serial.print(humidity_topic);
      Serial.print("': ");
      Serial.println(okHum ? "OK" : "FAILED");

      if (!okTemp || !okHum) {
        Serial.println("Publish failed — MQTT may be disconnected or broker rejected message.");
      }
    } else {
      Serial.print("DHT issue: ");
      Serial.println(dhtStatus);
      if (isnan(t) || isnan(h)) {
        Serial.println("DHT read failed (NaN).");
      }
    }
  }
}

// MQTT callback
void mqttCallback(char* topic, byte* payload, unsigned int length) {
  // build message string from payload
  String msg;
  for (unsigned int i = 0; i < length; i++) {
    msg += (char)payload[i];
  }

  // Always print topic and raw payload
  Serial.print("MQTT msg on [");
  Serial.print(topic);
  Serial.print("] : '");
  Serial.print(msg);
  Serial.println("'");

  // handle servo commands coming on SERVOTOPIC
  if (strcmp(topic, servo_topic) == 0) {
    // Expect payload as a numeric value 0..100 (Thinger.io slider)
    int val = atoi(msg.c_str()); // parse integer
    if (val < 0) val = 0;
    if (val > 100) val = 100;

    // map 0..100 to 1000..2000 microseconds
    unsigned int newPulse = 1000 + (unsigned int)val * 10u;
    servoPulseWidth = newPulse;

    // compute approximate angle 0..180 for display
    int angle = (int)((val * 180) / 100);

    // Display parsed/converted values clearly
    Serial.print("Parsed value: ");
    Serial.print(val);
    Serial.print(" (slider 0-100)  -> angle ");
    Serial.print(angle);
    Serial.print(" deg  -> pulse ");
    Serial.print(servoPulseWidth);
    Serial.println(" us");

    // Optionally acknowledge / forward the received value back to a bucket/topic
    if (mqtt.connected()) {
      char ack[64];
      int alen = snprintf(ack, sizeof(ack), "{\"device\":\"%s\",\"servo\":%d}", device_id, val);
      mqtt.publish(servo_bucket, ack, alen);
    }
  }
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
    // subscribe to servo topic
    mqtt.subscribe(servo_topic);
    // publish a test message to the bucket topic on connect
    mqtt.publish(bucket_topic, "{\"status\":\"connected\"}");
  } else {
    Serial.print("MQTT connect failed, rc=");
    Serial.println(mqtt.state());
  }
  delay(MQTT_RETRY_DELAY_MS);
}

// put function definitions here:
int myFunction(int x, int y) {
  return x + y;
}