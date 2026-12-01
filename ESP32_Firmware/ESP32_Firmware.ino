#include <WiFi.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BMP280.h>
#include "esp_wpa2.h" // Optional fuer Schul-WLAN wie eduroam

// ================================================================
// KONFIGURATION (Hier deine Daten eintragen)
// ================================================================

// Standard-WLAN (Heimnetzwerk / Handy-Hotspot)
const char* WIFI_SSID = "DEIN_WLAN_NAME";
const char* WIFI_PASS = "DEIN_WLAN_PASSWORT";

// Home Assistant Server-Adresse (Port 8123)
// Tipp: Nutze die lokale IP des Laptops im selben WLAN (z.B. 192.168.1.50)
// oder die Tailscale-IP, falls Routing eingerichtet ist.
const char* HA_SERVER = "http://192.168.1.50:8123";

// Langlebiges Zugangs-Token aus Home Assistant (Profil -> Langlebige Zugangs-Token)
const char* HA_TOKEN = "HIER_DEIN_LANGLEBIGES_TOKEN_EINFUEGEN";

// Intervall fuer Datenuebertragung (5 Sekunden laut Pflichtenheft)
const unsigned long SEND_INTERVAL = 5000;

// ================================================================
// HARDWARE-PINBELEGUNG & INSTANZEN
// ================================================================
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1
#define OLED_ADDR 0x3C

#define OLED_SDA 21
#define OLED_SCL 22
#define SENSOR_SDA 18
#define SENSOR_SCL 19

// Display auf Standard-Bus Wire (Bus 0)
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// Sensor auf zweitem Hardware-Bus (Bus 1)
TwoWire I2C_Sensor = TwoWire(1);
Adafruit_BMP280 bmp(&I2C_Sensor);

bool displayOk = false;
bool sensorOk = false;
uint8_t sensorAddr = 0;
unsigned long lastSend = 0;
uint32_t packetCount = 0;

// Hilfsfunktion fuer Textausgabe auf dem OLED
void zeigeDisplay(const String& z1, const String& z2, const String& z3, const String& z4) {
  if (!displayOk) return;
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.println(z1);
  display.drawLine(0, 10, 127, 10, SSD1306_WHITE);
  display.setCursor(0, 16);
  display.println(z2);
  display.setCursor(0, 32);
  display.println(z3);
  display.setCursor(0, 48);
  display.println(z4);
  display.display();
}

// WLAN-Verbindung herstellen
void verbindeWlan() {
  Serial.print("Verbinde mit WLAN: ");
  Serial.println(WIFI_SSID);

  zeigeDisplay("NETZWERK", "Verbinde WLAN...", WIFI_SSID, "Bitte warten...");

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  int versuche = 0;
  while (WiFi.status() != WL_CONNECTED && versuche < 20) {
    delay(500);
    Serial.print(".");
    versuche++;
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("WLAN verbunden! Lokale IP: ");
    Serial.println(WiFi.localIP());
    zeigeDisplay("NETZWERK", "WLAN verbunden!", "IP: " + WiFi.localIP().toString(), "Starte Sensor...");
    delay(1000);
  } else {
    Serial.println("WLAN-Verbindung fehlgeschlagen!");
    zeigeDisplay("NETZWERKFEHLER", "WLAN Timeout!", "Pruefe Zugangsdaten", "Arbeite offline...");
    delay(2000);
  }
}

// REST-API Aufruf an Home Assistant
bool sendeAnHomeAssistant(const String& entityId, float wert, const String& einheit, const String& deviceClass, const String& friendlyName) {
  if (WiFi.status() != WL_CONNECTED) {
    return false;
  }

  HTTPClient http;
  String url = String(HA_SERVER) + "/api/states/" + entityId;

  http.begin(url);
  http.addHeader("Content-Type", "application/json");
  http.addHeader("Authorization", "Bearer " + String(HA_TOKEN));

  // JSON Payload zusammenstellen
  String payload = "{\"state\": \"" + String(wert, 2) + "\", \"attributes\": {\"unit_of_measurement\": \"" + einheit + "\", \"device_class\": \"" + deviceClass + "\", \"friendly_name\": \"" + friendlyName + "\"}}";

  int httpCode = http.POST(payload);
  bool success = (httpCode >= 200 && httpCode < 300);

  if (success) {
    Serial.print("HA-POST erfolgreich (" + entityId + "): ");
    Serial.println(wert);
  } else {
    Serial.print("HA-POST Fehler (" + entityId + ") Code: ");
    Serial.println(httpCode);
  }

  http.end();
  return success;
}

void setup() {
  Serial.begin(115200);
  delay(1500);

  Serial.println();
  Serial.println("==================================================");
  Serial.println("   ESP32 KLIMA-MONITORING -> HOME ASSISTANT       ");
  Serial.println("==================================================");

  // 1. OLED-Display starten (Bus 0)
  Wire.begin(OLED_SDA, OLED_SCL, 400000);
  Wire.setTimeOut(100);

  if (display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR)) {
    displayOk = true;
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SSD1306_WHITE);
    display.setCursor(0, 0);
    display.println("ESP32 INITIALISIERUNG");
    display.display();
    Serial.println("DISPLAY: OK");
  } else {
    Serial.println("WARNUNG: Display nicht gefunden auf 0x3C!");
  }

  // 2. Sensor starten (Bus 1)
  I2C_Sensor.begin(SENSOR_SDA, SENSOR_SCL, 100000);
  I2C_Sensor.setTimeOut(100);

  // Schneller Scan nach Sensor
  for (byte addr = 1; addr < 127; addr++) {
    I2C_Sensor.beginTransmission(addr);
    if (I2C_Sensor.endTransmission() == 0) {
      if (addr == 0x76 || addr == 0x77) {
        sensorAddr = addr;
        break;
      }
    }
  }

  if (sensorAddr == 0) {
    sensorAddr = 0x76; // Fallback
  }

  if (bmp.begin(sensorAddr)) {
    sensorOk = true;
  } else {
    uint8_t id = bmp.sensorID();
    if (id != 0 && id != 0xFF && bmp.begin(sensorAddr, id)) {
      sensorOk = true;
    }
  }

  if (sensorOk) {
    Serial.print("SENSOR: BMP280 verbunden auf 0x");
    Serial.println(sensorAddr, HEX);
    bmp.setSampling(Adafruit_BMP280::MODE_NORMAL,
                    Adafruit_BMP280::SAMPLING_X2,
                    Adafruit_BMP280::SAMPLING_X16,
                    Adafruit_BMP280::FILTER_X16,
                    Adafruit_BMP280::STANDBY_MS_500);
  } else {
    Serial.println("FEHLER: Sensor konnte nicht initialisiert werden!");
  }

  // 3. WLAN verbinden
  verbindeWlan();
}

void loop() {
  unsigned long jetzt = millis();

  if (jetzt - lastSend >= SEND_INTERVAL) {
    lastSend = jetzt;

    float temp = bmp.readTemperature();
    float pressure = bmp.readPressure() / 100.0F;

    // Testfall T-01: Sensorfehler erkennen
    bool fehler = isnan(temp) || isnan(pressure) || (temp == 0.0 && pressure == 0.0) || !sensorOk;

    if (fehler) {
      Serial.println("STATUS: SENSORFEHLER! Leitung pruefen!");

      // Bei Sensorfehler KEINE ungueltigen Daten an Home Assistant senden
      if (displayOk) {
        display.clearDisplay();
        display.setTextSize(1);
        display.setTextColor(SSD1306_WHITE);
        display.setCursor(0, 0);
        display.println("--- SENSORFEHLER ---");
        display.drawLine(0, 10, 127, 10, SSD1306_WHITE);
        display.setCursor(0, 22);
        display.println("Leitung pruefen!");
        display.setCursor(0, 40);
        display.println("Keine HA-Uebertragung");
        display.setCursor(0, 52);
        display.print("IP: ");
        display.println(WiFi.localIP());
        display.display();
      }
    } else {
      packetCount++;
      Serial.println("----------------------------------------");
      Serial.print("Paket #");
      Serial.print(packetCount);
      Serial.println(":");
      Serial.print("Temperatur: ");
      Serial.print(temp, 2);
      Serial.println(" °C");
      Serial.print("Luftdruck:  ");
      Serial.print(pressure, 2);
      Serial.println(" hPa");

      // An Home Assistant per REST-API senden
      bool haOkTemp = sendeAnHomeAssistant("sensor.esp32_temperatur", temp, "°C", "temperature", "ESP32 Raumtemperatur");
      bool haOkPress = sendeAnHomeAssistant("sensor.esp32_luftdruck", pressure, "hPa", "pressure", "ESP32 Luftdruck");

      // Display-Ausgabe
      if (displayOk) {
        display.clearDisplay();
        display.setTextSize(1);
        display.setTextColor(SSD1306_WHITE);
        display.setCursor(0, 0);
        display.println("KLIMA-MONITORING");
        display.drawLine(0, 9, 127, 9, SSD1306_WHITE);

        // Grosse Temperaturanzeige
        display.setTextSize(2);
        display.setCursor(0, 15);
        display.print(temp, 1);
        display.setTextSize(1);
        display.print(" ");
        display.println("Grad C");

        // Luftdruck
        display.setTextSize(1);
        display.setCursor(0, 36);
        display.print("Druck: ");
        display.print(pressure, 1);
        display.println(" hPa");

        // Statuszeile
        display.setCursor(0, 52);
        if (haOkTemp && haOkPress) {
          display.print("HA: OK (#");
        } else {
          display.print("HA: Err (#");
        }
        display.print(packetCount);
        display.println(")");
        display.display();
      }
    }

    // Falls WLAN getrennt wurde, Reconnect anstossen
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("WLAN verloren, versuche Reconnect...");
      WiFi.reconnect();
    }
  }
}
