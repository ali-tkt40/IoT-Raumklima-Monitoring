# Autarkes IoT-Raumklima-Monitoring (SYT Semesterprojekt)

Dieses Repository enthält den kompletten Code, die Konfigurationsdateien und eine detaillierte Schritt-für-Schritt-Anleitung zum Aufbau eines autarken Raumklima-Monitoringsystems mit einem **ESP32**, **BMP280-Sensor**, **OLED-Display**, **ESPHome**, **Home Assistant (Docker)**, **Tailscale VPN** und einem automatisierten **Telegram-Kältealarm**.

---

## Was macht das Projekt?

1. **Messwerterfassung vor Ort**
   Ein **ESP32** liest alle 5 Sekunden über einen **BMP280-Sensor** (I2C Bus 1) die aktuelle **Raumtemperatur (°C)** und den **Luftdruck (hPa)** aus.
2. **Live-Anzeige am Gerät**
   Ein **0.96" OLED-Display (SSD1306)** (I2C Bus 0) zeigt Temperatur, Luftdruck und aktuelle IP-Adresse direkt am Sensor-Knoten an. Bei abgezogener Sensorleitung erscheint automatisch `--- SENSORFEHLER ---` (Testfall T-01).
3. **WLAN-Übertragung an Home Assistant**
   Über **ESPHome** überträgt der ESP32 alle Messwerte automatisch über die native API (ohne manuelle Tokens) per WLAN an **Home Assistant** — sowohl im Heimnetz als auch im WPA2-Enterprise-Schulnetz (`2.4 GHz`).
4. **Datenhaltung & Dashboard**
   Home Assistant läuft als **Docker-Container** auf einem **Debian GNU/Linux Server** (24/7-Betrieb ohne Standby, automatischer Neustart nach Reboot) und speichert alle Verlaufsdaten in seiner integrierten Datenbank (`home-assistant_v2.db`). Ein eigenes Dashboard (`Raumklima`) stellt die Werte als Live-Kurvendiagramm dar.
5. **Kälte-Alarm aufs Smartphone**
   Fällt die gemessene Raumtemperatur unter **18 °C**, löst Home Assistant automatisch eine Meldung in der Weboberfläche aus und sendet sofort eine Push-Nachricht über einen **Telegram-Bot** ans Smartphone.
6. **Sicherer Fernzugriff von unterwegs**
   Über **Tailscale VPN** (WireGuard-Mesh) sind Dashboard und ESPHome-Verwaltung ohne Portweiterleitung am Router von überall (z. B. aus der Schule oder über Mobilfunk) erreichbar.

---

## Systemarchitektur

```text
[ BMP280 Sensor ] ---(I2C Bus 1: GPIO 18/19)---> [ ESP32 (ESPHome) ] ---(I2C Bus 0: GPIO 21/22)---> [ OLED SSD1306 ]
                                                        |
                                            WLAN (2.4 GHz / Native API)
                                                        v
                                        +-------------------------------+
                                        |    Debian GNU/Linux Server    |
                                        |  +-------------------------+  |
                                        |  | Docker Compose Stack    |  |
                                        |  | - Home Assistant (:8123)|  |
                                        |  | - ESPHome        (:6052)|  |
                                        |  +-------------------------+  |
                                        |  - Tailscale Daemon (VPN)     |
                                        +-------------------------------+
                                                        |
                                            Tailscale WireGuard-Tunnel
                                                        v
                                        [ Laptop / Smartphone / Telegram ]
```

---

## Hardware & Pinbelegung (Getrennte I2C-Busse)

Um Adress- und Buskonflikte sauber zu trennen, laufen Display und Sensor auf zwei separaten Hardware-I2C-Bussen des ESP32.

| Komponente | I2C-Bus | Adresse | SDA-Pin | SCL-Pin | Stromversorgung |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **0.96" OLED (SSD1306, 128x64)** | Bus 0 | `0x3C` | **GPIO 21** | **GPIO 22** | `3V3` und `GND` |
| **BMP280 / BME280 Sensor** | Bus 1 | `0x76` | **GPIO 18** | **GPIO 19** | `3V3` und `GND` |

---

## Projektstruktur

```text
IoT_Raumklima_Monitoring/
├── README.md                          # Diese Gesamtanleitung
├── .gitignore                         # Schützt Secrets & Datenbankdateien vor Git
├── Sensor_Test/
│   └── Sensor_Test.ino                # Schritt 1: Hardware- & I2C-Test für Arduino IDE
├── ESPHome/
│   ├── esp32-klimaknoten.yaml         # Produktive ESP32-Firmware (ESPHome)
│   └── secrets.yaml.example           # Vorlage für eigene WLAN-Zugangsdaten
├── HomeAssistant/
│   ├── docker-compose.yml             # Docker-Stack (Home Assistant + ESPHome)
│   ├── configuration.yaml             # Home-Assistant-Konfiguration + Telegram REST-Command
│   └── automations.yaml               # Kälte-Alarm-Automation (< 18 °C)
└── ESP32_Firmware/
    └── ESP32_Firmware.ino             # Alternative C++-Firmware mit HTTP REST-API (ohne ESPHome)
```

---

## Schritt-für-Schritt-Anleitung für das gesamte Projekt

### Schritt 1: Hardware aufbauen und in Arduino IDE testen
Bevor der Server eingerichtet wird, prüft man zuerst, ob Sensor und Display korrekt verkabelt sind.

1. Verbinde **OLED** (`GPIO 21/22`) und **BMP280** (`GPIO 18/19`) laut Pin-Tabelle mit dem ESP32 (beide an `3V3` und `GND`).
2. Installiere in der **Arduino IDE** über den Bibliotheksverwalter folgende Libraries:
   - `Adafruit BMP280 Library` (inkl. `Adafruit Unified Sensor` & `Adafruit BusIO`)
   - `Adafruit SSD1306` (inkl. `Adafruit GFX Library`)
3. Öffne [`Sensor_Test/Sensor_Test.ino`](Sensor_Test/Sensor_Test.ino), wähle als Board `ESP32 Dev Module` sowie den richtigen COM-Port und lade den Sketch hoch.
4. Öffne den **Seriellen Monitor** mit **115200 Baud** und drücke kurz die **EN/RST-Taste** am ESP32.
5. **Ergebnis:** Der I2C-Scanner findet `0x76` (oder `0x77`), das OLED zeigt `KLIMA-MONITORING` samt Temperatur und Luftdruck, und beim Abziehen eines Sensorkabels erscheint `--- SENSORFEHLER ---`.

---

### Schritt 2: Debian-Server, Docker & Tailscale einrichten
Als Server dient ein Laptop/PC mit **Debian GNU/Linux**.

1. **24/7-Betrieb konfigurieren** (damit der Laptop beim Zuklappen nicht einschläft):
   In `/etc/systemd/logind.conf` setzen:
   ```ini
   HandleLidSwitch=ignore
   HandleLidSwitchExternalPower=ignore
   ```
   Danach `sudo systemctl restart systemd-logind` ausführen.
2. **Docker Engine & Docker Compose installieren:**
   ```bash
   sudo apt update
   sudo apt install -y ca-certificates curl gnupg
   curl -fsSL https://get.docker.com | sh
   sudo usermod -aG docker $USER
   ```
   *(Danach einmal neu einloggen, damit Docker ohne `sudo` läuft).*
3. **Tailscale VPN einrichten:**
   ```bash
   curl -fsSL https://tailscale.com/install.sh | sh
   sudo tailscale up
   ```
   Mit dem eigenen Konto anmelden — ab jetzt hat der Server eine feste Tailscale-IP (z. B. `100.x.x.x`), über die man von überall zugreifen kann.

---

### Schritt 3: Docker-Stack (Home Assistant & ESPHome) starten

1. Erstelle auf dem Debian-Server das Projektverzeichnis und kopiere die Dateien aus [`HomeAssistant/`](HomeAssistant/) und [`ESPHome/`](ESPHome/) hinein:
   ```bash
   mkdir -p ~/iot-stack/homeassistant ~/iot-stack/esphome
   ```
2. Lege die Dateien [`docker-compose.yml`](HomeAssistant/docker-compose.yml), [`configuration.yaml`](HomeAssistant/configuration.yaml) und [`automations.yaml`](HomeAssistant/automations.yaml) in `~/iot-stack` bzw. `~/iot-stack/homeassistant` ab.
3. Starte den gesamten Stack im Hintergrund:
   ```bash
   cd ~/iot-stack
   docker compose up -d
   ```
4. Prüfe mit `docker ps`, ob beide Container (`homeassistant` auf Port `8123` und `esphome` auf Port `6052`) laufen.
5. Öffne Home Assistant im Browser unter `http://<SERVER-IP>:8123` und lege beim ersten Start deinen Benutzeraccount an.

---

### Schritt 4: ESP32 mit ESPHome konfigurieren und flashen

1. Kopiere [`ESPHome/esp32-klimaknoten.yaml`](ESPHome/esp32-klimaknoten.yaml) auf den Server nach `~/iot-stack/esphome/`.
2. Erstelle im selben Ordner eine Datei `secrets.yaml` auf Basis von [`ESPHome/secrets.yaml.example`](ESPHome/secrets.yaml.example) und trage dein **2.4-GHz-Heim-WLAN** (und optional dein WPA2-Enterprise-Schul-WLAN) ein.
   > **Wichtig:** Der ESP32 unterstützt nur **2.4-GHz-WLAN** (z. B. `TGM2X`), keine reinen 5-GHz-Netze (`TGM5X`).
3. Öffne im Chrome- oder Edge-Browser das ESPHome-Dashboard unter `http://<SERVER-IP>:6052`.
4. Klicke bei `esp32-klimaknoten` auf **Install** -> **Plug into this computer**, verbinde den ESP32 per USB mit deinem PC und flashe die Firmware.
   *(Tipp: Beim allerersten Mal ggf. „Gerät vorher löschen“ anhaken).*
5. Sobald der ESP32 im Heimnetz verbunden ist, zeigt das OLED-Display Temperatur, Luftdruck und die lokale IP-Adresse an. Zukünftige Updates gehen ab sofort kabellos per **OTA (Over-The-Air)**.

---

### Schritt 5: ESP32 in Home Assistant integrieren & Dashboard erstellen

1. Öffne Home Assistant unter `http://<SERVER-IP>:8123`.
2. Gehe zu **Einstellungen** -> **Geräte & Dienste**.
3. Home Assistant erkennt den ESP32 automatisch im Heimnetz (**Entdeckt: ESP32 Raumklima**). Klicke auf **Konfigurieren** und **Absenden**.
   *(Die Entitäten heißen dann z. B. `sensor.esp32_raumklima_raumtemperatur` und `sensor.esp32_raumklima_luftdruck`).*
4. **Eigenes Kurvendiagramm-Dashboard anlegen:**
   - Gehe auf **Einstellungen** -> **Dashboards** -> **+ Dashboard hinzufügen** -> **Neues Dashboard erstellen** (Name z. B. `Raumklima`).
   - Öffne das neue Dashboard in der Seitenleiste, klicke oben rechts auf das **Stift-Symbol** und füge über **+ Karte hinzufügen** die Karten **Sensor** oder **Verlaufsdiagramm** für `Raumtemperatur` und `Luftdruck` hinzu.

---

### Schritt 6: Telegram-Kältealarm unter 18 °C einrichten

1. **Telegram Bot erstellen:**
   - Schreibe in Telegram an `@BotFather` den Befehl `/newbot`, vergib einen Namen und speichere den **API-Token**.
   - Starte deinen neuen Bot einmal mit `/start`, damit er dir schreiben darf.
   - Schreibe an `@userinfobot` den Befehl `/start` und notiere deine numerische **Chat-ID**.
2. **In Home Assistant eintragen:**
   - Trage in [`HomeAssistant/configuration.yaml`](HomeAssistant/configuration.yaml) deinen Bot-Token und deine Chat-ID im `rest_command`-Block ein.
   - Stelle sicher, dass [`HomeAssistant/automations.yaml`](HomeAssistant/automations.yaml) auf deine echte Sensor-Entity-ID (`sensor.esp32_raumklima_raumtemperatur`) mit `below: 18` triggert.
3. Starte Home Assistant neu:
   ```bash
   docker restart homeassistant
   ```

---

### Schritt 7: Fernzugriff über Tailscale (Laptop & Smartphone)

1. Installiere die **Tailscale-App** auf deinem Smartphone und Laptop und melde dich mit demselben Konto an.
2. Schalte Tailscale ein und öffne am Handy über die **Home Assistant App** (oder im Browser) die Adresse:
   `http://<TAILSCALE-IP-DES-SERVERS>:8123`
3. Damit kannst du auch über Mobilfunk (ohne heimisches WLAN) die Live-Kurven aus deinem Zimmer abrufen.

---

### Schritt 8: Verifikation & Testfälle

| Test-ID | Testfall | Durchführung | Erwartetes Ergebnis |
| :--- | :--- | :--- | :--- |
| **T-01** | Sensorleitung abziehen | SDA/SCL-Leitung am BMP280 im Betrieb abziehen | OLED zeigt `--- SENSORFEHLER ---`, Home Assistant setzt Sensor auf `Nicht verfügbar` (keine falschen Zahlenwerte) |
| **T-02** | Kaltstart des Servers | Debian-Server neu starten (ohne Login) | Docker, Home Assistant und ESPHome starten durch `restart: unless-stopped` automatisch |
| **T-03** | Fernzugriff via Mobilfunk | WLAN am Handy ausschalten, Mobilfunk + Tailscale an | Home-Assistant-Dashboard lädt live über die Tailscale-IP |
| **T-04** | Kälte-Alarm (< 18 °C) | Unter *Entwicklerwerkzeuge -> Zustände* Wert kurz auf `17.5` setzen (oder Sensor abkühlen) | Warnmeldung erscheint in Home Assistant und Telegram-Bot sendet sofort Push-Nachricht |

---

## Alternative: Eigenständige Arduino-Firmware (ohne ESPHome)
Falls statt ESPHome eine klassische C++-Firmware mit direktem HTTP-POST an die Home Assistant REST-API benötigt wird, liegt diese zusätzlich unter [`ESP32_Firmware/ESP32_Firmware.ino`](ESP32_Firmware/ESP32_Firmware.ino).
