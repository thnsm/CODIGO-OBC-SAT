#pragma once
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

// Esse arquivo e o ponto de encontro entre a parte de coleta (COM) e a minha parte (SEQ).
// A ideia e manter esse arquivo identico nos dois lados no Git.
// Eu preferi colocar nomes grandes nas variaveis (placa + grandeza + unidade) porque hoje em dia
// a gente nao perde tempo digitando e fica impossivel confundir o que e cada campo ou unidade.

// Estados da maquina de estados da OBC (chute inicial cobrindo tudo que a ficha pede)
enum EstadoVooOBC : uint8_t {
  ESTADO_SEGURO_RAMPA      = 0, // ligou na rampa: testa SD, mas sensores e radio ficam desligados
  ESTADO_ARMADO_PRE_VOO    = 1, // recebeu liberacao pre-voo, abre o CSV e fica esperando decolar
  ESTADO_EM_VOO            = 2, // decolou: grava dados da IEMA no SD e manda GPS por RS-485
  ESTADO_POUSO_CONFIRMADO  = 3, // altitude ficou parada por 30 s: salva tudo e fecha o CSV
  ESTADO_RECUPERACAO_FAROL = 4, // depois que fechou o SD, fica so esperando resgate
  ESTADO_TESTE_SOLO        = 5  // modo de bancada pra aceitar comandos pelo cabo (bloqueado em voo)
};

// Bits de status das placas empacotados em 1 byte so (fica bem leve ate pro pacote do LoRa).
// Se uma placa responder OK no ciclo, liga o bit dela; se falhar, deixa em 0.
constexpr uint8_t BIT_PLACA_IEMA_OK       = (1 << 0); // 0x01 - quem marca e a coleta (COM)
constexpr uint8_t BIT_PLACA_PIBIC_OK      = (1 << 1); // 0x02 - quem marca e a coleta (COM)
constexpr uint8_t BIT_PLACA_TTC_LORA_OK   = (1 << 2); // 0x04 - quem marca e a coleta (COM)
constexpr uint8_t BIT_CARTAO_SD_OK        = (1 << 3); // 0x08 - eu marco aqui do meu lado
constexpr uint8_t BIT_GNSS_SINAL_FIX_OK   = (1 << 4); // 0x10 - quem marca e a coleta (COM)
constexpr uint8_t BIT_RECUPERADO_WATCHDOG = (1 << 5); // 0x20 - eu marco aqui se voltou de um reset

// Pacote unico que a task de coleta preenche e joga na fila_dados_coletados
struct PacoteDadosOBC {
  uint32_t tempo_desde_boot_ms;          // horario do ciclo em ms (millis() ou sincronizado com GPS)
  uint32_t numero_sequencia_pacote;      // vai subindo 1, 2, 3... bom pra conferir no CSV se perdeu algum ciclo

  // Dados da placa IEMA (esses vao ser gravados no cartao microSD)
  float iema_temperatura_celsius;        // BME280 em graus Celsius
  float iema_umidade_relativa_pct;       // BME280 em %
  float iema_pressao_atmosferica_hpa;    // BME280 em hPa
  float iema_altitude_barometrica_m;     // BME280 em metros (eu uso esse campo pra detectar o pouso)
  float iema_aceleracao_eixo_x_g;        // MPU6050 eixo X em G
  float iema_aceleracao_eixo_y_g;        // MPU6050 eixo Y em G
  float iema_aceleracao_eixo_z_g;        // MPU6050 eixo Z em G (eu uso esse campo pra detectar a decolagem)
  float iema_giroscopio_eixo_x_dps;      // MPU6050 eixo X em graus/s
  float iema_giroscopio_eixo_y_dps;      // MPU6050 eixo Y em graus/s
  float iema_giroscopio_eixo_z_dps;      // MPU6050 eixo Z em graus/s
  float iema_magnetometro_eixo_x_ut;     // HMC5883L eixo X em uT
  float iema_magnetometro_eixo_y_ut;     // HMC5883L eixo Y em uT
  float iema_magnetometro_eixo_z_ut;     // HMC5883L eixo Z em uT

  // Dados de GPS vindos da PIBIC (so vao pro RS-485 da avionica, nao entram no SD)
  // Achei melhor usar inteiro multiplicado por 10^7 porque float perde precisao em coordenada
  int32_t  pibic_gnss_latitude_e7;       // ex: -25307000 representa -2.5307 graus
  int32_t  pibic_gnss_longitude_e7;
  uint16_t pibic_gnss_altitude_m;
  uint32_t pibic_gnss_horario_utc_s;

  // Byte juntando os bits de status definidos la em cima
  uint8_t status_placas_bits;
};

// Criei essa struct menor so pro RS-485 nao ficar copiando dados de acelerometro e giroscopio a toa
struct PacoteGnssAvionica {
  uint32_t tempo_desde_boot_ms;
  int32_t  latitude_e7;
  int32_t  longitude_e7;
  uint16_t altitude_m;
  uint32_t horario_utc_s;
  uint8_t  sinal_valido;
};

// Filas do FreeRTOS criadas no arquivo principal (.ino)
// A parte de coleta so precisa enxergar a primeira (fila_dados_coletados)
extern QueueHandle_t fila_dados_coletados;
extern QueueHandle_t fila_gravacao_cartao_sd;
extern QueueHandle_t fila_transmissao_rs485_gnss;

// Funcao simples pra imprimir o nome do estado em texto nos logs e no CSV
const char* nomeEstadoVoo(EstadoVooOBC estado);
