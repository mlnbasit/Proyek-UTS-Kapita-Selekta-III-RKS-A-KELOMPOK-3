//TX SIMON

#include <SPI.h>
#include <LoRa.h>
#include <Wire.h>
#include <Adafruit_INA219.h>

// ==============================================================================
// KONFIGURASI KRIPTOGRAFI SIMON 64/128 (Mode CTR)
// ==============================================================================
#define ROTL32(x, r) (((x) << (r)) | ((x) >> (32 - (r))))
#define ROTR32(x, r) (((x) >> (r)) | ((x) << (32 - (r))))

// 1. Secret Key (128-bit / 4 x 32-bit). HARUS SAMA PERSIS DI RX!
uint32_t simon_key[4] = {0x01234567, 0x89ABCDEF, 0xDEADBEEF, 0xCAFEBABE};

// 2. Nonce/IV (64-bit / 2 x 32-bit). HARUS SAMA PERSIS DI RX!
uint32_t simon_nonce[2] = {0x11223344, 0x55667788};

uint32_t key_schedule[44]; // Array penyimpan sub-keys untuk 44 ronde

// Fungsi Ekspansi Kunci (Key Schedule) 
// Disederhanakan untuk efisiensi mikrokontroler tanpa library eksternal
void simon_key_schedule_calc(uint32_t key[4], uint32_t ks[44]) {
  for(int i = 0; i < 4; i++) ks[i] = key[i];
  for(int i = 4; i < 44; i++) {
    uint32_t tmp = ROTR32(ks[i-1], 3);
    tmp = tmp ^ ks[i-3];
    tmp = tmp ^ ROTR32(tmp, 1);
    ks[i] = ks[i-4] ^ tmp ^ 0xFFFFFFFC ^ (i % 3); 
  }
}

// Fungsi Utama Enkripsi Blok SIMON (Feistel Network)
void simon_encrypt_block(uint32_t pt[2], uint32_t ct[2], uint32_t ks[44]) {
  uint32_t x = pt[1];
  uint32_t y = pt[0];
  for (int i = 0; i < 44; i++) {
    uint32_t tmp = x;
    // f(x) = (x <<< 1) & (x <<< 8) ^ (x <<< 2)
    x = y ^ ((ROTL32(x, 1) & ROTL32(x, 8)) ^ ROTL32(x, 2)) ^ ks[i];
    y = tmp;
  }
  ct[0] = y;
  ct[1] = x;
}

// Wrapper Mode CTR: Mengubah string teks menjadi string Hex terenkripsi
String encrypt_simon_ctr(String plaintext) {
  String hexCipher = "";
  uint32_t counter_block[2];
  counter_block[0] = simon_nonce[0];
  counter_block[1] = simon_nonce[1];

  int len = plaintext.length();
  for (int i = 0; i < len; i += 8) {
    uint32_t keystream[2];
    simon_encrypt_block(counter_block, keystream, key_schedule);
    
    // Increment Counter
    counter_block[1]++;
    if(counter_block[1] == 0) counter_block[0]++; // Handle overflow

    // XOR Keystream dengan Plaintext
    uint8_t* ks_bytes = (uint8_t*)keystream;
    for (int j = 0; j < 8 && (i + j) < len; j++) {
      uint8_t pt_byte = plaintext[i + j];
      uint8_t ct_byte = pt_byte ^ ks_bytes[j];
      
      // Konversi hasil ke Hexadecimal (2 karakter per byte)
      char hex[3];
      sprintf(hex, "%02X", ct_byte);
      hexCipher += String(hex);
    }
  }
  return hexCipher;
}
// ==============================================================================

// Pin SPI ESP32-S3 untuk LoRa
#define LORA_SCK   16
#define LORA_MISO  15
#define LORA_MOSI  7
#define LORA_SS    6

// Pin kontrol LoRa
#define LORA_RST   4
#define LORA_DIO0  5

// Pin I2C ESP32-S3 untuk INA219 
#define I2C_SDA    2
#define I2C_SCL    1

#define LORA_FREQ  433E6

Adafruit_INA219 ina219;
unsigned long counter = 0;

void setup() {
  Serial.begin(115200);
  delay(1000);

  // Kalkulasi Sub-keys SIMON (Hanya perlu dipanggil sekali saat boot)
  simon_key_schedule_calc(simon_key, key_schedule);

  Wire.begin(I2C_SDA, I2C_SCL);
  if (!ina219.begin()) {
    Serial.println("[ERROR] INA219 tidak terdeteksi!");
    while (1) { delay(10); } 
  }

  SPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_SS);
  LoRa.setPins(LORA_SS, LORA_RST, LORA_DIO0);

  if (!LoRa.begin(LORA_FREQ)) {
    Serial.println("[ERROR] LoRa init gagal!");
    while (true);
  }

  LoRa.setSpreadingFactor(7);
  LoRa.setSignalBandwidth(125E3);
  LoRa.setCodingRate4(5);
  LoRa.setTxPower(17);

  Serial.println("\n=== ESP32-S3 LoRa TX (SIMON-CTR Encrypted) ===");
  Serial.println("-------------------------------------------------------------------------------------------------------------------------");
  Serial.println("| Waktu TX (H:M:S) | Volt (V) | Curr (mA) | Pwr (mW) | Ciphertext (Hex) yang Terbang di Udara                       |");
  Serial.println("-------------------------------------------------------------------------------------------------------------------------");
}
void loop() {
  counter++;
  
  // Kalkulasi Uptime TX
  unsigned long allSeconds = millis() / 1000;
  int runHours = allSeconds / 3600;
  int secsRemaining = allSeconds % 3600;
  int runMinutes = secsRemaining / 60;
  int runSeconds = secsRemaining % 60;

  char timeString[10];
  sprintf(timeString, "%02d:%02d:%02d", runHours, runMinutes, runSeconds);

  // Ambil Data INA219
  float busVoltage_V = ina219.getBusVoltage_V(); 
  float current_mA = ina219.getCurrent_mA();     
  float power_mW = ina219.getPower_mW();         

  // Susun Payload Asli (Plaintext)
  String pt_packet = "ts=" + String(timeString) + ";";
  pt_packet += "c=" + String(counter) + ";";
  pt_packet += "v=" + String(busVoltage_V, 2) + ";"; 
  pt_packet += "i=" + String(current_mA, 2) + ";";
  pt_packet += "p=" + String(power_mW, 2);

  // ENKRIPSI PAYLOAD
  String ct_packet = encrypt_simon_ctr(pt_packet);

  // Cetak ke Serial Monitor (Tampilkan Ciphertext agar Anda bisa melihat bentuk acaknya)
  Serial.printf("| %-16s | %-8.2f | %-9.2f | %-8.2f | %-60s |\n", 
                timeString, busVoltage_V, current_mA, power_mW, ct_packet.c_str());

  // Kirim Ciphertext via LoRa
  LoRa.beginPacket();
  LoRa.print(ct_packet);
  LoRa.endPacket();

  delay(2000); 
}