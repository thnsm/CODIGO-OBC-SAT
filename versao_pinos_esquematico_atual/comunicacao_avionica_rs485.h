#pragma once
#include <Arduino.h>
#include "configuracoes_gerais_obc.h"

// Modulo da comunicacao RS-485 com a avionica (STM32H750) usando a Serial2 (TX=IO32, RX=IO4)

void rs485Init();

// Task do FreeRTOS que manda o GPS em 4 Hz e escuta comandos quando estamos em solo
void taskRs485(void* pvParameters);
