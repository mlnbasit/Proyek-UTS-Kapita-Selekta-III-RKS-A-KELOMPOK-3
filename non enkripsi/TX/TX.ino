#include <SPI.h>
#include <LoRa.h>
#include <Wire.h>
#include <Adafruit_INA219.h>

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

// RA-02 SX1278 biasanya 433 MHz
#define LORA_FREQ  433E6

// Membuat objek sensor INA219
Adafruit_INA219 ina219;
unsigned long counter = 0;

void setup() {
  Serial.begin(115200);
  delay(1000);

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

  Serial.println("\n=== ESP32-S3 LoRa TX (Uptime Version) ===");
  Serial.println("-----------------------------------------------------------------------------------------------------------");
  Serial.println("| Waktu TX (H:M:S) | Voltage (V) | Current (mA) | Power (mW) | Payload Dikirim                              |");
  Serial.println("-----------------------------------------------------------------------------------------------------------");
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

  // Susun Payload
  String packet = "ts=" + String(timeString) + ";";
  packet += "c=" + String(counter) + ";";
  packet += "v=" + String(busVoltage_V, 2) + ";"; 
  packet += "i=" + String(current_mA, 2) + ";";
  packet += "p=" + String(power_mW, 2);

  Serial.printf("| %-16s | %-11.2f | %-12.2f | %-10.2f | %-42s |\n", 
                timeString, busVoltage_V, current_mA, power_mW, packet.c_str());

  LoRa.beginPacket();
  LoRa.print(packet);
  LoRa.endPacket();

  delay(2000); 
}