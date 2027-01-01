# NodeMCU Multitool (ESP8266)

Satu firmware ramping untuk NodeMCU ESP8266 tanpa CDN eksternal dan tanpa library pihak ketiga.

## Fitur Utama
1. **Jadwal Sholat (Hisab NU)** dengan pengaman *ihtiyath* +2 menit & timer otomatis pada pin GPIO.
2. **Wireless UART Bridge / Pengganti CH340** (`D7/RX`, `D8/TX`) via **WebSerial** dan **PuTTY Raw TCP (Port 2323)** dengan baudrate dinamis (`9600`–`921600`).
3. **Watchdog & Auto-Reboot** target (OpenWrt/B860H/modem) dengan TCP probe (port 80/22/53).
4. **Wi-Fi AP+STA Otomatis**, **Sync NTP Lokal OpenWrt**, **Backup/Restore `config.json`**, dan **OTA Update (`.bin` / `.bin.gz`)**.

## Pinout NodeMCU ESP8266
| Pin | GPIO | Fungsi |
|-----|------|--------|
| D1 | GPIO5 | Relay / Timer Sholat |
| D2 | GPIO4 | Relay / Timer Sholat |
| D5 | GPIO14 | Relay / Watchdog |
| D6 | GPIO12 | Relay / Bebas |
| D7 | GPIO13 | UART RX (sambung ke TX B860H / target 3.3V) |
| D8 | GPIO15 | UART TX (sambung ke RX B860H / target 3.3V) |
| GND | GND | Wajib disambungkan ke GND target |

> **Catatan:** Tambahkan resistor 1kΩ seri di jalur D8 jika target membuat NodeMCU gagal boot saat kabel terpasang.

## Cara Pakai PuTTY (TCP-to-Serial)
1. Buka **PuTTY**.
2. Connection type: **Raw**.
3. Host Name: IP NodeMCU (mis. `192.168.4.1` atau IP STA).
4. Port: **`2323`**.
5. Klik **Open**.

## Kompres Web UI & Compile di GitHub
- Untuk memperbarui `web_ui.h` secara manual:
  ```bash
  python3 tools/compress_ui.py
  ```
- Untuk compile firmware `.bin` dan `.bin.gz`:
  Buka tab **Actions** → pilih **Build NodeMCU** → klik **Run workflow**.
