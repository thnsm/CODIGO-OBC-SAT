#pragma once
#include <Arduino.h>

// Pinagem conferida direto no EsquematicoOBC.pdf que recebi.
// Placa no Arduino IDE: "WEMOS D1 MINI ESP32".

// SPI #1 (VSPI) - exclusivo do cartao microSD (slot J3)
// Um detalhe que reparei olhando o esquematico: no padrao do ESP32 o SCK e 18 e o MISO e 19,
// mas no esquematico eles estao trocados (MISO no 18 e SCK no 19).
// Nesta pasta eu mantive exatamente como esta desenhado no esquematico e passo na mao no SPI.begin().
constexpr int PIN_SD_CS   = 5;   // IO_05 -> pino 2 do slot SD
constexpr int PIN_SD_MISO = 18;  // IO_18 -> pino 7 do slot SD (invertido em relacao ao padrao do ESP32)
constexpr int PIN_SD_SCK  = 19;  // IO_19 -> pino 5 do slot SD (invertido em relacao ao padrao do ESP32)
constexpr int PIN_SD_MOSI = 23;  // IO_23 -> pino 3 do slot SD

// UART (Serial2) - saida pro conversor RS-485 da avionica (conector J1 pinos 7 e 8)
// Outro ponto que notei: nao tem pino DE/RE ligado no conector J1 do esquematico.
// Entao aqui deixei -1 assumindo que a placa de interface vai usar conversor com auto-direction.
// Se na bancada formos usar aquele MAX485 azul manual, da pra trocar -1 por 26 (IO_26 esta livre).
constexpr int PIN_RS485_TX   = 32; // IO_32 -> J1 pino 7
constexpr int PIN_RS485_RX   = 4;  // IO_04 -> J1 pino 8
constexpr int PIN_RS485_DERE = -1; // -1 = sem pino DE/RE (auto-direction)

// LED azul da propria placa Wemos (IO_02 esta livre no esquematico, aproveitei pra status visual)
constexpr int PIN_STATUS_LED = 2;

// Pinos do modulo de coleta (COM) - so anotados aqui pra eu nao encostar neles por engano:
//   SPI #2 (HSPI): MISO=16, CLK=17, MOSI=33
//   Chip Selects:  IEMA=13, LORA=21, PIBIC=22
//   LoRa:          DIO0=34, DIO1=35
//   I2C (INA219):  SDA=25,  SCL=27
