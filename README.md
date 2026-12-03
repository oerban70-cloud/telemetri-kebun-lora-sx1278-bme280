# Telemetri Kebun Jarak Jauh tanpa WiFi — ESP32 + LoRa SX1278 + BME280

Kebun yang jauh dari rumah tidak terjangkau WiFi, jadi suhunya tidak
terpantau. Alat ini memakai dua node radio LoRa: node **pemancar** di
kebun membaca suhu, kelembapan, dan tekanan dari sensor BME280, lalu
mengirim angkanya sebagai paket radio; node **penerima** di rumah
mendengarkan paket itu dan menampilkannya di LCD — tanpa WiFi, tanpa
internet, tanpa kabel.

> 🎥 **Video demo (YouTube Shorts):** https://youtube.com/shorts/dPwmHpn7lag

## Angka yang dipakai alat ini

- LoRa SX1278 (modul Ra-02): pita **433 MHz**, sensitivitas sampai
  **-148 dBm**, jangkauan sampai sekitar **10 km di lapangan terbuka**
  (line-of-sight), catu 3,3 V. Radio langsung antar modul.
- BME280 (Bosch): suhu akurat **±1 °C**, kelembapan **±3% RH**,
  tekanan **±1 hPa**.
- Paket dikirim tiap **10 detik**, format `T=28.50,H=65.20,P=1009.30`
  (suhu °C, kelembapan %RH, tekanan hPa); penerima menampilkan ketiganya
  plus RSSI dalam dBm.

## Cara kerja

Satu berkas sketch berisi kedua peran, dipilih dengan saklar
`IS_TRANSMITTER` di bagian atas sketch (1 = pemancar, 0 = penerima).

**Pemancar (kebun):** tiap 10 detik baca BME280, rangkai paket teks
`T=28.50,H=65.20,P=1009.30`, lalu kirim lewat `LoRa.beginPacket` /
`print` / `endPacket`. BME280 dicoba alamat 0x76 dulu, lalu 0x77 (dua
varian modul yang beredar).

**Penerima (rumah):** `LoRa.parsePacket` menunggu paket masuk; begitu
ada, paket dibaca dan diurai dengan `sscanf`. Paket yang formatnya
rusak atau angkanya di luar jangkauan sensor dibuang. Hasilnya tampil
di LCD: baris 1 suhu + kelembapan, baris 2 tekanan + RSSI. Sebelum
paket pertama tiba, LCD menampilkan pesan "Menunggu paket".

## Wiring

| Komponen | Pin modul | ESP32 / lain |
|---|---|---|
| Modul LoRa SX1278 (kedua node sama) | SCK | GPIO18 |
| Modul LoRa SX1278 | MISO | GPIO19 |
| Modul LoRa SX1278 | MOSI | GPIO23 |
| Modul LoRa SX1278 | NSS | GPIO5 |
| Modul LoRa SX1278 | RST | GPIO14 |
| Modul LoRa SX1278 | DIO0 | GPIO26 |
| Modul LoRa SX1278 | VCC | 3V3 |
| Modul LoRa SX1278 | GND | GND |
| Modul LoRa SX1278 | ANT | Antena 433 MHz |
| BME280 (pemancar saja) | SDA | GPIO21 |
| BME280 (pemancar saja) | SCL | GPIO22 |
| BME280 (pemancar saja) | VCC | 3V3 |
| BME280 (pemancar saja) | GND | GND |
| LCD 16x2 I2C (penerima saja, 0x27) | SDA | GPIO21 |
| LCD 16x2 I2C (penerima saja, 0x27) | SCL | GPIO22 |
| LCD 16x2 I2C (penerima saja, 0x27) | VCC | 5V |
| LCD 16x2 I2C (penerima saja, 0x27) | GND | GND |
| Kedua ESP32 | VIN | USB 5V |

Skema lengkap: [schematic.png](schematic.png)

## Konfigurasi

Semua pengaturan ada di bagian atas sketch, tanpa magic number:

- `IS_TRANSMITTER` — 1 pemancar (kebun), 0 penerima (rumah).
- `FREKUENSI_LORA_HZ` — 433 MHz.
- `INTERVAL_KIRIM_MS` — 10000 (kirim tiap 10 detik).
- `ALAMAT_BME280_A` / `ALAMAT_BME280_B` — 0x76 lalu 0x77.
- `ALAMAT_LCD` — 0x27 (sebagian modul memakai 0x3F).

## Compile terverifikasi

Diuji dengan arduino-cli 1.6.0, ESP32 core 4.0.0, board esp32:esp32:esp32:

| Peran | Flash | RAM |
|---|---|---|
| Pemancar (`IS_TRANSMITTER 1`) | 325.897 byte (24% dari 1.310.720) | 24.840 byte (7% dari 327.680) |
| Penerima (`IS_TRANSMITTER 0`) | 340.617 byte (25% dari 1.310.720) | 24.776 byte (7% dari 327.680) |

Sketch 8.481 byte.

## Library yang dipakai

Semua ada di folder [libraries/](libraries/) (folder library di top-level
zip, tinggal ekstrak ke folder libraries Arduino):

- LoRa 0.8.0 (Sandeep Mistry)
- Adafruit BME280 Library 2.3.0
- Adafruit Unified Sensor 1.1.15
- LiquidCrystal_I2C 1.1.2

## Lisensi

MIT — lihat [LICENSE](LICENSE).
