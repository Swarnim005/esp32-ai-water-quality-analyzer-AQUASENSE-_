#include <WiFi.h>
#include <WebServer.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SH110X.h>

// 1. ONLY EDIT THESE 2 LINES (YOUR PASSWORD & GEMINI KEY):
const char* ssid = " ";
const char* password = " ";
const char* geminiApiKey = " ";

// Built-in Web Server on Port 80 for Phone Browser
WebServer server(80);

// 0.96" SH1106 OLED Display Setup (128x64 I2C)
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
Adafruit_SH1106G display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);
const int oledPowerPin = 23;
const int oledGndPin = 19;

// Sensor Pins
const int phPin = 34;
const int turbidityPin = 35;
const int tdsPin = 32;
const int tdsPowerPin = 27;
const int tdsGndPin = 26;

// Latest Live Values for Phone Dashboard
float latestPh = 0.0;
float latestTurb = 0.0;
float latestTds = 0.0;
String latestNature = "Analyzing water...";
String latestImprove = "Please wait 10 seconds...";

void handleRoot() {
  String html = "<!DOCTYPE html><html><head><meta name='viewport' content='width=device-width, initial-scale=1'>";
  html += "<meta http-equiv='refresh' content='10'>";
  html += "<title>AI Water Quality Monitor</title>";
  html += "<style>body{font-family:sans-serif;background:#0f172a;color:#f8fafc;padding:18px;max-width:500px;margin:auto;}";
  html += ".card{background:#1e293b;border-radius:12px;padding:16px;margin-bottom:14px;box-shadow:0 4px 10px rgba(0,0,0,0.3);}";
  html += ".grid{display:flex;justify-content:space-between;text-align:center;}";
  html += ".val{font-size:24px;font-weight:bold;color:#38bdf8;} .lbl{font-size:12px;color:#94a3b8;}";
  html += "h2{color:#38bdf8;margin-top:0;} .nature{color:#fbbf24;font-weight:bold;} .improve{color:#4ade80;font-weight:bold;}</style></head><body>";
  html += "<h2>&#128167; AI Water Quality Analyzer</h2>";
  html += "<div class='card'><div class='grid'>";
  html += "<div><div class='val'>" + String(latestPh, 2) + "</div><div class='lbl'>pH Level</div></div>";
  html += "<div><div class='val'>" + String(latestTurb, 2) + "V</div><div class='lbl'>Turbidity</div></div>";
  html += "<div><div class='val'>" + String(latestTds, 0) + "</div><div class='lbl'>TDS (ppm)</div></div>";
  html += "</div></div>";
  html += "<div class='card'><div class='nature'>&#128269; WATER NATURE</div><p>" + latestNature + "</p></div>";
  html += "<div class='card'><div class='improve'>&#9989; HOW TO IMPROVE</div><p>" + latestImprove + "</p></div>";
  html += "<p style='font-size:12px;color:#64748b;text-align:center;'>Auto-refreshes every 10 seconds</p></body></html>";
  server.send(200, "text/html", html);
}

unsigned long lastAiCheck = 0;

void setup() {
  Serial.begin(115200);

  pinMode(oledPowerPin, OUTPUT);
  digitalWrite(oledPowerPin, HIGH);
  pinMode(oledGndPin, OUTPUT);
  digitalWrite(oledGndPin, LOW);

  pinMode(tdsPowerPin, OUTPUT);
  digitalWrite(tdsPowerPin, HIGH);
  pinMode(tdsGndPin, OUTPUT);
  digitalWrite(tdsGndPin, LOW);
  delay(200);

  Wire.begin(21, 22);
  if (display.begin(0x3C, true)) {
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SH110X_WHITE);
    display.setCursor(0, 10);
    display.println("AI Water Analyzer");
    display.println("Connecting Wi-Fi...");
    display.display();
  }

  Serial.print("Connecting to Wi-Fi");
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nConnected to Wi-Fi!");
  Serial.print("OPEN THIS IP IN PHONE CHROME -> http://");
  Serial.println(WiFi.localIP());

  server.on("/", handleRoot);
  server.begin();
}

void loop() {
  server.handleClient();

  if (millis() - lastAiCheck >= 12000 || lastAiCheck == 0) {
    lastAiCheck = millis();

    float phVoltage = analogRead(phPin) * (3.3 / 4095.0);
    latestPh = 7.0 + ((2.5 - phVoltage) / 0.18);

    int turbRaw = analogRead(turbidityPin);
    latestTurb = turbRaw * (3.3 / 4095.0);

    float tdsVoltage = analogRead(tdsPin) * (3.3 / 4095.0);
    latestTds = (133.42 * tdsVoltage * tdsVoltage * tdsVoltage
               - 255.86 * tdsVoltage * tdsVoltage
               + 857.39 * tdsVoltage) * 0.5;

    String aiReport = "Waiting for Gemini AI...";

    if (WiFi.status() == WL_CONNECTED) {
      WiFiClientSecure client;
      client.setInsecure();
      client.setHandshakeTimeout(30);
      client.setTimeout(15000);
      HTTPClient http;
      http.setTimeout(15000);

      String url = "https://";
      url += "generativelanguage";
      url += ".googleapis.com";
      url += "/v1beta/models/gemini-3.5-flash-lite:generateContent?key=";
      url += String(geminiApiKey);

      http.begin(client, url);
      http.addHeader("Content-Type", "application/json");

      String prompt = "You are a water quality specialist. Analyze these live sensor readings: "
                      "pH = " + String(latestPh, 2) +
                      ", Turbidity Voltage = " + String(latestTurb, 2) + "V (2.5V-3.3V means clear water, below 2.5V means cloudy/dirty), "
                      "TDS = " + String(latestTds, 0) + " ppm. "
                      "Reply in 2 very short lines without markdown or asterisks: "
                      "Line 1: 'NATURE: ' followed by water type (acidic/neutral/alkaline, clear/turbid, mineral level, and whether safe to drink). "
                      "Line 2: 'IMPROVE: ' followed by the exact treatment needed to make it safe/better.";

      String payload = "{\"contents\":[{\"parts\":[{\"text\":\"" + prompt + "\"}]}]}";

      int httpCode = http.POST(payload);
      if (httpCode > 0) {
        String response = http.getString();
        int textStart = response.indexOf("\"text\": \"");
        if (textStart != -1) {
          textStart += 9;
          int textEnd = response.indexOf("\"", textStart);
          aiReport = response.substring(textStart, textEnd);
          aiReport.replace("\\n", "\n");

          int impIdx = aiReport.indexOf("IMPROVE:");
          if (impIdx != -1) {
            latestNature = aiReport.substring(0, impIdx);
            latestNature.replace("NATURE:", "");
            latestNature.trim();
            latestImprove = aiReport.substring(impIdx + 8);
            latestImprove.trim();
          } else {
            latestNature = aiReport;
          }
        }
      }
      http.end();
    }

    Serial.println("\n=========================================");
    Serial.print("Phone URL -> http://");
    Serial.println(WiFi.localIP());
    Serial.printf("pH: %.2f | Turbidity: %.2fV | TDS: %.0f ppm\n", latestPh, latestTurb, latestTds);
    Serial.println(aiReport);
    Serial.println("=========================================");

    display.clearDisplay();
    display.setTextSize(1);
    display.setCursor(0, 0);
    display.printf("pH:%.1f TDS:%.0f T:%.1fV\n", latestPh, latestTds, latestTurb);
    display.print("IP:");
    display.println(WiFi.localIP());
    display.drawLine(0, 18, 128, 18, SH110X_WHITE);
    display.setCursor(0, 21);
    display.println(aiReport);
    display.display();
  }
}
