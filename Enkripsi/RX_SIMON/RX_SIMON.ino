//RX SIMON

#include <SPI.h>
#include <LoRa.h>

// ==============================================================================
// KONFIGURASI KRIPTOGRAFI SIMON 64/128 (Mode CTR)
// ==============================================================================
#define ROTL32(x, r) (((x) << (r)) | ((x) >> (32 - (r))))
#define ROTR32(x, r) (((x) >> (r)) | ((x) << (32 - (r))))

// 1. Secret Key (128-bit). HARUS SAMA PERSIS DENGAN TX!
uint32_t simon_key[4] = {0x01234567, 0x89ABCDEF, 0xDEADBEEF, 0xCAFEBABE};

// 2. Nonce/IV (64-bit). HARUS SAMA PERSIS DENGAN TX!
uint32_t simon_nonce[2] = {0x11223344, 0x55667788};

uint32_t key_schedule[44];

// Fungsi Ekspansi Kunci
void simon_key_schedule_calc(uint32_t key[4], uint32_t ks[44]) {
  for(int i = 0; i < 4; i++) ks[i] = key[i];
  for(int i = 4; i < 44; i++) {
    uint32_t tmp = ROTR32(ks[i-1], 3);
    tmp = tmp ^ ks[i-3];
    tmp = tmp ^ ROTR32(tmp, 1);
    ks[i] = ks[i-4] ^ tmp ^ 0xFFFFFFFC ^ (i % 3); 
  }
}

// Fungsi Utama Blok SIMON
void simon_encrypt_block(uint32_t pt[2], uint32_t ct[2], uint32_t ks[44]) {
  uint32_t x = pt[1];
  uint32_t y = pt[0];
  for (int i = 0; i < 44; i++) {
    uint32_t tmp = x;
    x = y ^ ((ROTL32(x, 1) & ROTL32(x, 8)) ^ ROTL32(x, 2)) ^ ks[i];
    y = tmp;
  }
  ct[0] = y;
  ct[1] = x;
}

// Wrapper Dekripsi CTR: Mengubah string Hex kembali menjadi Plaintext
String decrypt_simon_ctr(String hexCiphertext) {
  String plaintext = "";
  uint32_t counter_block[2];
  counter_block[0] = simon_nonce[0];
  counter_block[1] = simon_nonce[1];

  int len = hexCiphertext.length();
  int byteLen = len / 2; // 2 karakter Hex = 1 Byte

  for (int i = 0; i < byteLen; i += 8) {
    uint32_t keystream[2];
    simon_encrypt_block(counter_block, keystream, key_schedule);
    
    // Increment Counter
    counter_block[1]++;
    if(counter_block[1] == 0) counter_block[0]++; 

    uint8_t* ks_bytes = (uint8_t*)keystream;
    for (int j = 0; j < 8 && (i + j) < byteLen; j++) {
      // Ambil 2 karakter Hex
      String hexByte = hexCiphertext.substring((i + j) * 2, (i + j) * 2 + 2);
      // Konversi karakter Hex menjadi integer/byte
      uint8_t ct_byte = (uint8_t) strtol(hexByte.c_str(), NULL, 16);
      
      // XOR Keystream dengan Ciphertext untuk mendapatkan Plaintext
      uint8_t pt_byte = ct_byte ^ ks_bytes[j];
      plaintext += (char)pt_byte;
    }
  }
  return plaintext;
}
// ==============================================================================

// Pin SPI ESP32-S3 (Sesuai dengan wiring RX yang kamu berikan)
#define LORA_SCK   12
#define LORA_MISO  13
#define LORA_MOSI  11
#define LORA_SS    10

// Pin kontrol LoRa
#define LORA_RST   5
#define LORA_DIO0  4

#define LORA_FREQ  433E6

void setup() {
  Serial.begin(115200);
  delay(1000);

  // Kalkulasi Sub-keys SIMON (Dipanggil sekali saat boot)
  simon_key_schedule_calc(simon_key, key_schedule);

  SPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_SS);
  LoRa.setPins(LORA_SS, LORA_RST, LORA_DIO0);

  if (!LoRa.begin(LORA_FREQ)) {
    Serial.println("{\"error\": \"LoRa init gagal\"}");
    while (true);
  }

  LoRa.setSpreadingFactor(7);
  LoRa.setSignalBandwidth(125E3);
  LoRa.setCodingRate4(5);
}

void loop() {
  int packetSize = LoRa.parsePacket();

  if (packetSize) {
    String receivedData = "";
    while (LoRa.available()) {
      receivedData += (char)LoRa.read(); // Ini menangkap string Hex (Ciphertext)
    }

    // DEKRIPSI PAYLOAD
    String plainTextData = decrypt_simon_ctr(receivedData);

    int rssi = LoRa.packetRssi();
    float snr = LoRa.packetSnr();

    // Kalkulasi Waktu RX (Uptime)
    unsigned long allSeconds = millis() / 1000;
    char timeString[10];
    sprintf(timeString, "%02d:%02d:%02d", (int)(allSeconds / 3600), (int)((allSeconds % 3600) / 60), (int)(allSeconds % 60));

    // Cetak Plaintext hasil dekripsi ke format JSON
    Serial.printf("{\"payload\":\"%s\", \"rssi\":%d, \"snr\":%.2f, \"time\":\"%s\"}\n", 
                  plainTextData.c_str(), rssi, snr, timeString);
  }
}