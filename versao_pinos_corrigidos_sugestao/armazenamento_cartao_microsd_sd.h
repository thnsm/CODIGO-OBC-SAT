#pragma once
#include <Arduino.h>
#include "configuracoes_gerais_obc.h"

// Modulo responsavel por montar o cartao microSD (SPI #1 / VSPI) e gravar o CSV da placa IEMA.
// Por regra da missao, dados de GNSS e avionica nao entram nesse arquivo.

bool sdInit();
bool sdIsReady();

// A FSM chama isso quando confirma o pouso pra task do SD finalizar e fechar o arquivo certinho
void sdRequestClose();

// Task do FreeRTOS dedicada a gravar no cartao sem travar o resto do sistema
void taskSdLogger(void* pvParameters);
