#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BMP280.h>

// OLED Konfiguration
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1
#define OLED_ADDR 0x3C

// Pinbelegung getrennte I2C-Busse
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
uint32_t counter = 0;

void zeigeText(const String& zeile1, const String& zeile2, const String& zeile3) {
  if (!displayOk) return;
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.println(zeile1);
  display.setCursor(0, 20);
  display.println(zeile2);
  display.setCursor(0, 40);
  display.println(zeile3);
  display.display();
}

void setup() {
  // Serielle Schnittstelle mit kurzer Startpause
  Serial.begin(115200);
  delay(1500);

  Serial.println();
  Serial.println("==================================================");
  Serial.println("         ESP32 SYSTEMSTART & HARDWARE-TEST        ");
  Serial.println("==================================================");
  Serial.println("Tipp: Falls nichts erscheint, 'EN'-Knopf druecken!");

  // 1. Bus 0 (OLED) starten
  Wire.begin(OLED_SDA, OLED_SCL, 400000);
  Wire.setTimeOut(100);

  if (display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR)) {
    displayOk = true;
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SSD1306_WHITE);
    display.setCursor(10, 10);
    display.println("ESP32 Start...");
    display.setCursor(10, 30);
    display.println("Display: OK");
    display.display();
    Serial.println("DISPLAY: Initialisierung erfolgreich auf 0x3C.");
  } else {
    Serial.println("WARNUNG: Display nicht auf 0x3C gefunden! Pins 21/22 pruefen.");
  }

  // 2. Bus 1 (Sensor) starten
  I2C_Sensor.begin(SENSOR_SDA, SENSOR_SCL, 100000);
  I2C_Sensor.setTimeOut(100);

  Serial.println("Scanne I2C-Sensorbus (GPIO 18 / 19)...");
  for (byte addr = 1; addr < 127; addr++) {
    I2C_Sensor.beginTransmission(addr);
    if (I2C_Sensor.endTransmission() == 0) {
      Serial.print("I2C-Geraet gefunden auf Adresse: 0x");
      Serial.println(addr, HEX);
      if (addr == 0x76 || addr == 0x77) {
        sensorAddr = addr;
      }
    }
  }

  // Sensor initialisieren
  if (sensorAddr != 0) {
    if (bmp.begin(sensorAddr)) {
      sensorOk = true;
    } else {
      uint8_t id = bmp.sensorID();
      if (id != 0 && id != 0xFF && bmp.begin(sensorAddr, id)) {
        sensorOk = true;
      }
    }
  } else {
    if (bmp.begin(0x76)) {
      sensorAddr = 0x76;
      sensorOk = true;
    } else if (bmp.begin(0x77)) {
      sensorAddr = 0x77;
      sensorOk = true;
    }
  }

  if (sensorOk) {
    Serial.print("SENSOR: BMP280 erfolgreich auf 0x");
    Serial.print(sensorAddr, HEX);
    Serial.println(" verbunden.");

    bmp.setSampling(Adafruit_BMP280::MODE_NORMAL,
                    Adafruit_BMP280::SAMPLING_X2,
                    Adafruit_BMP280::SAMPLING_X16,
                    Adafruit_BMP280::FILTER_X16,
                    Adafruit_BMP280::STANDBY_MS_500);

    zeigeText("SYSTEM BEREIT", "Sensor: OK (0x" + String(sensorAddr, HEX) + ")", "Messung startet...");
  } else {
    Serial.println("FEHLER: Sensor nicht gefunden! Leitungen 18/19 pruefen.");
    zeigeText("SYSTEMFEHLER", "Sensor fehlt!", "Leitungen pruefen!");
  }

  delay(2000);
}

void loop() {
  counter++;

  float temp = bmp.readTemperature();
  float pressure = bmp.readPressure() / 100.0F;

  Serial.println("----------------------------------------");
  Serial.print("Messung #");
  Serial.print(counter);
  Serial.println(":");

  bool fehler = isnan(temp) || isnan(pressure) || (temp == 0.0 && pressure == 0.0) || !sensorOk;

  if (fehler) {
    Serial.println("STATUS: SENSORFEHLER! Leitung pruefen!");

    if (displayOk) {
      display.clearDisplay();
      display.setTextSize(1);
      display.setTextColor(SSD1306_WHITE);
      display.setCursor(0, 0);
      display.println("--- SENSORFEHLER ---");
      display.setCursor(0, 20);
      display.println("Leitung pruefen!");
      display.setCursor(0, 45);
      display.print("Loop: #");
      display.println(counter);
      display.display();
    }
  } else {
    Serial.print("Temperatur: ");
    Serial.print(temp, 2);
    Serial.println(" °C");

    Serial.print("Luftdruck:  ");
    Serial.print(pressure, 2);
    Serial.println(" hPa");

    Serial.println("STATUS:     Aktiv & stabil");

    if (displayOk) {
      display.clearDisplay();
      display.setTextSize(1);
      display.setTextColor(SSD1306_WHITE);
      display.setCursor(0, 0);
      display.println("KLIMA-MONITORING");
      display.drawLine(0, 10, 127, 10, SSD1306_WHITE);

      display.setTextSize(2);
      display.setCursor(0, 18);
      display.print(temp, 1);
      display.setTextSize(1);
      display.print(" ");
      display.println("Grad C");

      display.setTextSize(1);
      display.setCursor(0, 40);
      display.print("Druck: ");
      display.print(pressure, 1);
      display.println(" hPa");

      display.setCursor(0, 54);
      display.print("Status: OK (#");
      display.print(counter);
      display.println(")");
      display.display();
    }
  }

  delay(2000);
}
