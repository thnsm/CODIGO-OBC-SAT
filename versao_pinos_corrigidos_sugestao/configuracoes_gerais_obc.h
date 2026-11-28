#pragma once
#include <Arduino.h>
#include <freertos/FreeRTOS.h>

// Aqui eu juntei todos os valores que a gente provavelmente vai ajustar depois na bancada
// ou na reuniao com o professor. Assim ninguem precisa ficar cacando numero espalhado no codigo.

// Simulador de bancada (enquanto as placas reais nao chegam)
// 1 = liga o simulador de 3 minutos | 0 = desliga na hora de integrar com o modulo de coleta (COM)
#define ENABLE_SIMULATOR 1
constexpr uint32_t PERIODO_CICLO_SIMULACAO_MS = 100; // chute inicial: 100 ms = 10 Hz (~1800 pacotes em 3 min)

// Watchdog e tamanho das filas do FreeRTOS
constexpr uint32_t    TEMPO_LIMITE_WATCHDOG_MS = 5000; // se alguma task travar por 5 s, o ESP32 reinicia sozinho
constexpr UBaseType_t CAPACIDADE_FILA_COLETA   = 16;   // fila que recebe os pacotes vindos da coleta
constexpr UBaseType_t CAPACIDADE_FILA_SD       = 32;   // coloquei 32 vagas pra aguentar quando o SD der engasgada gravando

// Limiares da maquina de estados (tudo chute inicial seguro pra gente testar e ajustar depois)
constexpr float    LIMIAR_DECOLAGEM_ACELERACAO_Z_G  = 3.0f;   // considera decolagem acima de 3G no eixo Z
constexpr uint8_t  AMOSTRAS_CONSECUTIVAS_DECOLAGEM  = 3;      // exige 3 leituras seguidas pra nao disparar com batida na rampa
constexpr float    LIMIAR_POUSO_VARIACAO_ALTITUDE_M = 2.0f;   // considera parado se a altitude variar no maximo 2 m...
constexpr uint32_t TEMPO_ESTABILIDADE_POUSO_MS      = 30000;  // ...por 30 segundos seguidos (como pede na ficha)
constexpr uint32_t TEMPO_MAXIMO_VOO_CONTINGENCIA_MS = 240000; // plano B: se o barometro travar, fecha o SD depois de 4 min

// Cartao microSD
constexpr uint32_t    SD_FREQUENCIA_SPI_HZ   = 4000000;        // deixei 4 MHz que funciona tranquilo em jumper; na PCB da pra testar mais alto
constexpr const char* SD_CAMINHO_ARQUIVO_CSV = "/voo_bf01.csv";

// Comunicacao RS-485 com a avionica
constexpr uint32_t RS485_VELOCIDADE_BAUD  = 115200; // chute inicial, falta confirmar qual baud o STM32 da avionica usa
constexpr uint32_t RS485_PERIODO_ENVIO_MS = 250;    // 250 ms = 4 Hz

// Pisca do LED da placa pra saber visualmente o que esta acontecendo
constexpr uint32_t LED_PERIODO_SOLO_MS = 800; // pisca devagar no solo
constexpr uint32_t LED_PERIODO_VOO_MS  = 150; // pisca rapido quando entrar em voo
