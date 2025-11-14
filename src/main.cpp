#include <Arduino.h>

#if defined(ESP8266)
#include <ESP8266WiFi.h>
#elif defined(ESP32)
#include <WiFi.h>
#else
#error "This sketch supports ESP8266 or ESP32 only"
#endif

// WiFi credentials
const char* ssid = "Ayman";
const char* password = "12345678";

// put function declarations here:
int myFunction(int, int);

void setup() {
  // initialize Serial for console output
  Serial.begin(115200);
  delay(100);
  Serial.println();
  Serial.println("Starting setup...");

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

  // example use of existing function and print result
  int result = myFunction(2, 3);
  Serial.print("myFunction(2,3) = ");
  Serial.println(result);
}

void loop() {
  // print WiFi status periodically
  static unsigned long last = 0;
  if (millis() - last > 5000) {
    last = millis();
    Serial.print("WiFi status: ");
    Serial.print(WiFi.status());
    if (WiFi.status() == WL_CONNECTED) {
      Serial.print("  IP: ");
      Serial.print(WiFi.localIP());
      Serial.print("  RSSI: ");
      Serial.print(WiFi.RSSI());
    }
    Serial.println();
  }
}

// put function definitions here:
int myFunction(int x, int y) {
  return x + y;
}