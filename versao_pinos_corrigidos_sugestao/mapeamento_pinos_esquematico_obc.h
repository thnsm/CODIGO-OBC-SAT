#pragma once
#include <Arduino.h>

// Versao alternativa da pinagem que eu deixei pronta por garantia.
// Aqui eu mudei apenas dois pontos em relacao ao EsquematicoOBC.pdf:
//   1) SD usando o VSPI padrao nativo do ESP32 (SCK=18 e MISO=19, sem inversao)
//   2) Pino DE/RE do RS-485 ligado no GPIO 26 (que esta livre), caso o MAX485 precise de controle manual.
// Placa no Arduino IDE: "WEMOS D1 MINI ESP32".

// SPI #1 (VSPI padrao do ESP32) - exclusivo do cartao microSD
constexpr int PIN_SD_CS   = 5;   // IO_05
constexpr int PIN_SD_SCK  = 18;  // IO_18 (padrao nativo VSPI do ESP32)
constexpr int PIN_SD_MISO = 19;  // IO_19 (padrao nativo VSPI do ESP32)
constexpr int PIN_SD_MOSI = 23;  // IO_23

// UART (Serial2) - saida pro conversor RS-485 da avionica (J1 pinos 7 e 8)
// Aqui eu ativei o GPIO 26 como pino DE/RE porque o proprio ESP32 controla a direcao half-duplex no hardware.
// Se a placa final usar conversor auto-direction, basta usar a outra pasta (ou mudar 26 para -1).
constexpr int PIN_RS485_TX   = 32; // IO_32 -> J1 pino 7
constexpr int PIN_RS485_RX   = 4;  // IO_04 -> J1 pino 8
constexpr int PIN_RS485_DERE = 26; // IO_26 (livre no esquematico) -> DE+RE do MAX485

// LED azul da propria placa Wemos (IO_02 livre no esquematico)
constexpr int PIN_STATUS_LED = 2;

// Pinos do modulo de coleta (COM) - so anotados aqui pra eu nao encostar neles por engano:
//   SPI #2 (HSPI): MISO=16, CLK=17, MOSI=33
//   Chip Selects:  IEMA=13, LORA=21, PIBIC=22
//   LoRa:          DIO0=34, DIO1=35
//   I2C (INA219):  SDA=25,  SCL=27
