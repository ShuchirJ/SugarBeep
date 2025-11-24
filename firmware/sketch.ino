#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <time.h>

#define SDA_PIN 4
#define SCL_PIN 5
#define BUZZER_PIN 7
#define BUTTON_PIN 6

Adafruit_SSD1306 display(128, 32, &Wire, -1);

const char* ssid = "Wokwi-GUEST";
const char* password = "";

const char* dexcomUser = "shuchirjain";
const char* dexcomPass = "--";

const long gmtOffset_sec = -18000; // EST
const int daylightOffset_sec = 0; 
// --------------------------------------------

unsigned long lastFetch = -300000UL;
int lastValue = -1;
bool snoozed = false;
String sessionId = "";

// -------------- TIME ----------------
int getLocalHour() {
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo)) {
    return -1;
  }
  return timeinfo.tm_hour;
}

bool isNight() {
  int hour = getLocalHour();
  if (hour == -1) return false;
  return (hour >= 23 || hour < 7);
}

void showValue(int value) {
  display.clearDisplay();
  display.setTextSize(2);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.print("BG: ");
  display.print(value);
  display.display();
}

void ringBuzzer() {
  tone(BUZZER_PIN, 100);
}

void stopBuzzer() {
  noTone(BUZZER_PIN);
}

// ------------- DEXCOM AUTH ----------------
String authenticateDexcom(const char* accountName, const char* password) {
  HTTPClient http;
  http.begin("https://share1.dexcom.com/ShareWebServices/Services/General/LoginPublisherAccountByName");
  http.addHeader("Content-Type", "application/json");
  http.addHeader("User-Agent", "Dexcom%20Share/3.0.2.11 CFNetwork/672.0.2 Darwin/14.0.0");

  String postBody = "{\"accountName\":\"" + String(accountName) +
                    "\",\"applicationId\":\"d8665ade-9673-4e27-9ff6-92db4ce13d13\""
                    ",\"password\":\"" + String(password) + "\"}";

  int code = http.POST(postBody);
  if (code != 200) {
    http.end();
    Serial.printf("Auth failed: %d\n", code);
    return "";
  }

  String response = http.getString();
  response.replace("\"", "");
  http.end();

  return response;
}

// ------------- FETCH GLUCOSE ----------------
int fetchGlucose() {
  if (sessionId == "") return -1;

  Serial.println("in func " + sessionId);
  HTTPClient http;
  String url = "https://share1.dexcom.com/ShareWebServices/Services/Publisher/ReadPublisherLatestGlucoseValues?sessionId=" 
               + sessionId + "&minutes=1440&maxCount=1";
  http.begin(url);
  http.addHeader("User-Agent", "Dexcom%20Share/3.0.2.11 CFNetwork/672.0.2 Darwin/14.0.0");
  int code = http.POST("");
  if (code != 200) {
    Serial.println(code);
    http.end();
    return -1;
  }

  String payload = http.getString();
  http.end();

  DynamicJsonDocument doc(1024);
  DeserializationError err = deserializeJson(doc, payload);
  if (err) {
    return -1;
    Serial.println("error fetching!");
  }

  return doc[0]["Value"];
}

void setup() {
  Serial.begin(115200);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  stopBuzzer();

  Wire.begin(SDA_PIN, SCL_PIN);
  display.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  display.clearDisplay();
  display.display();

  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) delay(200);
  Serial.println("WiFi connected");

  // Initialize NTP
  configTime(gmtOffset_sec, daylightOffset_sec, "pool.ntp.org", "time.nist.gov");

  sessionId = authenticateDexcom(dexcomUser, dexcomPass);
  if (sessionId == "") {
    Serial.println("Could not get sessionId");
  } else {
    Serial.println("SessionId obtained");
  }
}

void loop() {
  unsigned long now = millis();

  if (digitalRead(BUTTON_PIN) == LOW) {
    snoozed = true;
    stopBuzzer();
  }

  if (now - lastFetch > 5UL * 60UL * 1000UL) {
    lastFetch = now;
    snoozed = false;
    Serial.println("fetching");
    int value = fetchGlucose();
    if (value != -1) {
      Serial.println(value);
      showValue(value);

      if (isNight()) {
        Serial.println("isnight");
        if (value < 70) {
          Serial.println("warn");
          bool shouldRing = false;

          if (lastValue == -1) {
            shouldRing = true;
          } else {
            shouldRing = (value <= lastValue);
          }

          if (!snoozed && shouldRing) {
            Serial.println("ringing");
            ringBuzzer();
          } else {
            Serial.println("stopping");
            stopBuzzer();
          }
        } else {
          Serial.println("stopping");
          stopBuzzer();
        }
      } else {
        Serial.println("stopping");
        stopBuzzer();
      }

      lastValue = value;
    }
  }
}
