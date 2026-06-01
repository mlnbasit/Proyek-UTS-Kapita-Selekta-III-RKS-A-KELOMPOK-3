#include <SPI.h>
#include <LoRa.h>
#include <WiFi.h>
#include <WebServer.h>

// Pin SPI ESP32-S3
#define LORA_SCK   12
#define LORA_MISO  13
#define LORA_MOSI  11
#define LORA_SS    10

// Pin kontrol LoRa
#define LORA_RST   5
#define LORA_DIO0  4

#define LORA_FREQ  433E6
// Kredensial WiFi yang akan dipancarkan oleh RX

void setup() {
  Serial.begin(115200);
  delay(1000);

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
      receivedData += (char)LoRa.read();
    }

    int rssi = LoRa.packetRssi();
    float snr = LoRa.packetSnr();

    // Kalkulasi Waktu RX (Uptime)
    unsigned long allSeconds = millis() / 1000;
    char timeString[10];
    sprintf(timeString, "%02d:%02d:%02d", (int)(allSeconds / 3600), (int)((allSeconds % 3600) / 60), (int)(allSeconds % 60));

    // Mencetak output murni dalam format JSON agar mudah dibaca oleh Javascript di komputer
    Serial.printf("{\"payload\":\"%s\", \"rssi\":%d, \"snr\":%.2f, \"time\":\"%s\"}\n", 
                  receivedData.c_str(), rssi, snr, timeString);
  }
}