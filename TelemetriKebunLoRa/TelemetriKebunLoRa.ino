// TelemetriKebunLoRa — Telemetri kebun jarak jauh tanpa WiFi
// ESP32 + LoRa SX1278 + BME280 + LCD I2C 16x2
// ---------------------------------------------------------------------------
// Kebun yang jauh dari rumah tidak terjangkau WiFi, jadi suhunya tidak
// terpantau. Alat ini memakai dua node radio LoRa: node PEMANCAR di kebun
// membaca suhu, kelembapan, dan tekanan dari sensor BME280, lalu mengirim
// angkanya sebagai paket radio; node PENERIMA di rumah mendengarkan paket
// itu dan menampilkannya di LCD — tanpa WiFi, tanpa internet, tanpa kabel.
//
// Satu berkas ini berisi kedua peran. Pilih peran dengan saklar di bawah
// sebelum upload: IS_TRANSMITTER 1 = pemancar (kebun), 0 = penerima
// (rumah). Kedua peran sudah terverifikasi compile secara terpisah.
//
// Cara kerja pemancar: tiap 10 detik baca BME280, rangkai paket teks
// "T=28.50,H=65.20,P=1009.30" (suhu °C, kelembapan %RH, tekanan hPa),
// lalu kirim lewat LoRa.beginPacket / print / endPacket.
// Cara kerja penerima: LoRa.parsePacket menunggu paket masuk; begitu ada,
// paket dibaca, diurai dengan sscanf, lalu LCD menampilkan suhu,
// kelembapan, tekanan, dan RSSI (kuat sinyal dalam dBm).
//
// Wiring (lihat schematic.png):
//   Modul LoRa SX1278 (Ra-02, 433 MHz, catu 3V3) — kedua node sama:
//     SCK  -> GPIO18, MISO -> GPIO19, MOSI -> GPIO23 (SPI VSPI)
//     NSS  -> GPIO5,  RST  -> GPIO14, DIO0 -> GPIO26
//     VCC  -> 3V3,    GND  -> GND
//   BME280 (hanya pemancar, I2C): SDA -> GPIO21, SCL -> GPIO22,
//     VCC -> 3V3, GND -> GND. Alamat dicoba 0x76 dulu, lalu 0x77.
//   LCD 16x2 I2C (hanya penerima, alamat 0x27): SDA -> GPIO21,
//     SCL -> GPIO22, VCC -> 5V, GND -> GND.
//   Kedua ESP32 dicatu USB 5V.
//
// Library yang dipakai:
//   LoRa 0.8.0 (Sandeep Mistry) — lihat folder libraries/
//   Adafruit BME280 Library 2.3.0 + Adafruit Unified Sensor 1.1.15
//   LiquidCrystal_I2C 1.1.2
// ---------------------------------------------------------------------------

// ------------------------- Saklar peran ------------------------------------
// 1 = node PEMANCAR (di kebun, pakai BME280)
// 0 = node PENERIMA (di rumah, pakai LCD)
#define IS_TRANSMITTER 1

#include <LoRa.h>
#include <SPI.h>
#include <Wire.h>

#if IS_TRANSMITTER
#include <Adafruit_BME280.h>
#include <Adafruit_Sensor.h>
#else
#include <LiquidCrystal_I2C.h>
#endif

// ------------------------- Konfigurasi -------------------------------------
// Pin SPI VSPI untuk modul LoRa SX1278 (sama di kedua node).
constexpr uint8_t PIN_LORA_SCK  = 18;  // SCK modul LoRa
constexpr uint8_t PIN_LORA_MISO = 19;  // MISO modul LoRa
constexpr uint8_t PIN_LORA_MOSI = 23;  // MOSI modul LoRa
constexpr uint8_t PIN_LORA_NSS  = 5;   // NSS (chip select) modul LoRa
constexpr uint8_t PIN_LORA_RST  = 14;  // RST modul LoRa
constexpr uint8_t PIN_LORA_DIO0 = 26;  // DIO0 modul LoRa (interupsi paket)

// Frekuensi radio LoRa untuk Indonesia: 433 MHz.
constexpr long FREKUENSI_LORA_HZ = 433E6;

// Pin I2C (pin default Wire ESP32, dipakai BME280 dan LCD).
constexpr uint8_t PIN_I2C_SDA = 21;
constexpr uint8_t PIN_I2C_SCL = 22;

// Jeda antar pengiriman paket, dalam milidetik.
constexpr uint32_t INTERVAL_KIRIM_MS = 10000;

// Alamat I2C BME280: modul yang beredar memakai 0x76 atau 0x77.
constexpr uint8_t ALAMAT_BME280_A = 0x76;
constexpr uint8_t ALAMAT_BME280_B = 0x77;

// Alamat I2C LCD (sebagian modul memakai 0x3F).
constexpr uint8_t ALAMAT_LCD = 0x27;
constexpr uint8_t LCD_KOLOM  = 16;
constexpr uint8_t LCD_BARIS  = 2;

// Panjang maksimum satu paket teks "T=xx.xx,H=xx.xx,P=xxxx.xx".
constexpr uint8_t PANJANG_PAKET_MAKS = 40;

#if IS_TRANSMITTER
Adafruit_BME280 bme;  // Sensor suhu, kelembapan, tekanan (pemancar saja)
#else
// LCD 16x2 I2C (penerima saja).
LiquidCrystal_I2C lcd(ALAMAT_LCD, LCD_KOLOM, LCD_BARIS);
#endif

uint32_t waktuKirimTerakhirMs = 0;  // Pencatat jadwal kirim (pemancar)
bool paketPernahDiterima = false;   // LCD menunggu paket pertama (penerima)

// ------------------------- Fungsi bersama ----------------------------------
// Nyalakan radio LoRa. Berhenti bila modul tidak menjawab — tanpa radio
// kedua node tidak ada gunanya, jadi gagal di sini lebih baik daripada
// diam-diam tidak mengirim.
void setupLoRa() {
  LoRa.setPins(PIN_LORA_NSS, PIN_LORA_RST, PIN_LORA_DIO0);
  if (!LoRa.begin(FREKUENSI_LORA_HZ)) {
    Serial.println("LoRa gagal nyala, cek wiring NSS/RST/DIO0!");
    while (true) {
      delay(1000);
    }
  }
  Serial.println("LoRa nyala di 433 MHz.");
}

#if IS_TRANSMITTER
// ------------------------- Pemancar ----------------------------------------
// Cari BME280 di alamat 0x76 dulu, lalu 0x77. Berhenti bila tidak ketemu.
void setupBME280() {
  if (!bme.begin(ALAMAT_BME280_A) && !bme.begin(ALAMAT_BME280_B)) {
    Serial.println("BME280 tidak ketemu di 0x76 atau 0x77, cek wiring I2C!");
    while (true) {
      delay(1000);
    }
  }
  Serial.println("BME280 ketemu.");
}

// Baca sensor dan rangkai paket "T=28.50,H=65.20,P=1009.30".
// Tekanan BME280 dalam Pascal, dibagi 100 supaya jadi hektopaskal.
void kirimPaket() {
  const float suhu     = bme.readTemperature();       // derajat Celsius
  const float lembap   = bme.readHumidity();          // persen RH
  const float tekanan  = bme.readPressure() / 100.0f; // hektopaskal

  char paket[PANJANG_PAKET_MAKS];
  snprintf(paket, sizeof(paket), "T=%.2f,H=%.2f,P=%.2f",
           suhu, lembap, tekanan);

  LoRa.beginPacket();
  LoRa.print(paket);
  LoRa.endPacket();

  Serial.print("Kirim: ");
  Serial.println(paket);
}
#else
// ------------------------- Penerima ----------------------------------------
// Urai paket "T=28.50,H=65.20,P=1009.30" jadi tiga angka.
// Mengembalikan true bila formatnya lengkap dan angkanya masuk akal.
bool uraiPaket(const String &paket, float &suhu, float &lembap,
               float &tekanan) {
  if (sscanf(paket.c_str(), "T=%f,H=%f,P=%f", &suhu, &lembap, &tekanan) != 3) {
    return false;
  }
  // Tolak angka di luar jangkauan sensor supaya paket rusak tidak tampil.
  return suhu > -40.0f && suhu < 85.0f && lembap >= 0.0f && lembap <= 100.0f &&
         tekanan > 300.0f && tekanan < 1100.0f;
}

// Tulis hasil ukur + RSSI ke LCD (baris 1 suhu + lembap,
// baris 2 tekanan + kuat sinyal) dan ke Serial.
void tampilkanHasil(float suhu, float lembap, float tekanan, int rssiDbm) {
  char baris1[LCD_KOLOM + 1];
  char baris2[LCD_KOLOM + 1];
  snprintf(baris1, sizeof(baris1), "%.1fC %.0f%%", suhu, lembap);
  snprintf(baris2, sizeof(baris2), "%.0fhPa %ddBm", tekanan, rssiDbm);

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(baris1);
  lcd.setCursor(0, 1);
  lcd.print(baris2);

  Serial.print("Terima: ");
  Serial.print(baris1);
  Serial.print(" | ");
  Serial.print(baris2);
  Serial.println();
}

// Cek apakah ada paket LoRa masuk; kalau ada, urai dan tampilkan.
void terimaPaket() {
  const int ukuranPaket = LoRa.parsePacket();
  if (ukuranPaket <= 0) {
    return;
  }
  String paket;
  while (LoRa.available()) {
    paket += static_cast<char>(LoRa.read());
  }
  const int rssiDbm = LoRa.packetRssi();

  float suhu = 0.0f, lembap = 0.0f, tekanan = 0.0f;
  if (!uraiPaket(paket, suhu, lembap, tekanan)) {
    Serial.print("Paket rusak, dibuang: ");
    Serial.println(paket);
    return;
  }
  paketPernahDiterima = true;
  tampilkanHasil(suhu, lembap, tekanan, rssiDbm);
}
#endif

// ------------------------- setup / loop ------------------------------------
void setup() {
  Serial.begin(115200);
  delay(500);
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  setupLoRa();

#if IS_TRANSMITTER
  setupBME280();
  Serial.println("Node PEMANCAR siap (kebun).");
#else
  lcd.init();
  lcd.backlight();
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Menunggu paket");
  lcd.setCursor(0, 1);
  lcd.print("LoRa 433 MHz...");
  Serial.println("Node PENERIMA siap (rumah).");
#endif
}

void loop() {
#if IS_TRANSMITTER
  // Kirim tiap 10 detik, tanpa delay() supaya loop tetap responsif.
  const uint32_t sekarang = millis();
  if (sekarang - waktuKirimTerakhirMs >= INTERVAL_KIRIM_MS) {
    waktuKirimTerakhirMs = sekarang;
    kirimPaket();
  }
#else
  terimaPaket();
  // Beri tahu pemakai bila belum ada paket sama sekali (mis. pemancar
  // belum nyala atau di luar jangkauan): LCD tetap di pesan tunggu.
  if (!paketPernahDiterima) {
    static uint32_t waktuCekMs = 0;
    if (millis() - waktuCekMs >= 5000) {
      waktuCekMs = millis();
      Serial.println("Belum ada paket — cek pemancar di kebun.");
    }
  }
#endif
}
