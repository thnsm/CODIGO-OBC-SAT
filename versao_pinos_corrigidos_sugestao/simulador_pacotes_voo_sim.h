#pragma once
#include <Arduino.h>
#include "configuracoes_gerais_obc.h"

// Simulador provisorio que eu montei pra conseguir testar um voo completo de 3 minutos na bancada
// enquanto as placas reais e o modulo de coleta (COM) nao estao prontos.
// Quando for juntar tudo, e so mudar ENABLE_SIMULATOR pra 0 em configuracoes_gerais_obc.h.

void taskPacketSimulator(void* pvParameters);
