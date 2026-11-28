#include "simulador_pacotes_voo_sim.h"
#include "contrato_pacotes_e_filas_obc.h"
#include "maquina_de_estados_voo_fsm.h"
#include <math.h>

// Esse simulador eu fiz so pra conseguir rodar e validar minha parte sem precisar esperar
// as placas fisicas chegarem. Ele joga pacotes na mesma fila_dados_coletados que o modulo COM vai usar.

void taskPacketSimulator(void* pvParameters) {
  (void)pvParameters;

  uint32_t contador_ciclos = 0;
  uint32_t horario_armado_ms = 0;
  TickType_t lastWake = xTaskGetTickCount();

  for (;;) {
    EstadoVooOBC st = fsmObterEstadoAtual();
    PacoteDadosOBC pacote = {}; // ja comeca zerado pra nao sobrar lixo na memoria
    pacote.tempo_desde_boot_ms = millis();
    pacote.numero_sequencia_pacote = ++contador_ciclos;
    pacote.status_placas_bits = BIT_PLACA_IEMA_OK | BIT_PLACA_PIBIC_OK | BIT_PLACA_TTC_LORA_OK | BIT_GNSS_SINAL_FIX_OK;

    // Salva a hora em que mandei ARM pra comecar a contar o voo simulado de 3 minutos
    if (st == ESTADO_ARMADO_PRE_VOO && horario_armado_ms == 0) {
      horario_armado_ms = pacote.tempo_desde_boot_ms;
    } else if (st == ESTADO_SEGURO_RAMPA) {
      horario_armado_ms = 0;
    }

    float t = (horario_armado_ms > 0) ? (pacote.tempo_desde_boot_ms - horario_armado_ms) / 1000.0f : 0.0f;

    // Curva simples imitando o voo do BF-01:
    // 0..5s rampa -> 5..20s subida de motor (8G) -> 20..50s apogeu ~3000m -> 50..53s drogue -> 53..180s descida -> solo
    float alt_m = 0.0f;
    float az_g = 1.0f;

    if (st == ESTADO_ARMADO_PRE_VOO || st == ESTADO_EM_VOO) {
      if (t < 5.0f) {
        alt_m = 0.0f;
        az_g = 1.0f;
      } else if (t < 20.0f) {
        float u = (t - 5.0f) / 15.0f;
        alt_m = 1200.0f * u * u;
        az_g = 8.0f; // aqui passa de 3G e dispara a transicao ARMADO -> EM_VOO
      } else if (t < 50.0f) {
        float u = (t - 20.0f) / 30.0f;
        alt_m = 1200.0f + 1800.0f * sinf(u * 1.5707963f);
        az_g = 0.2f;
      } else if (t < 53.0f) {
        alt_m = 2950.0f;
        az_g = 10.2f; // tranco do paraquedas drogue
      } else if (t < 180.0f) {
        float u = (t - 53.0f) / 127.0f;
        alt_m = 2950.0f * (1.0f - u);
        az_g = 1.1f;
      } else {
        alt_m = 0.2f; // fica parado aqui ate dar os 30 segundos e disparar o fechamento do CSV
        az_g = 1.0f;
      }
    } else if (st == ESTADO_TESTE_SOLO) {
      alt_m = 15.0f;
      az_g = 1.0f;
    }

    // Na rampa eu deixo os sensores zerados pra respeitar a regra de sensores desligados
    if (fsmSensoresLiberadosParaLeitura() || st == ESTADO_ARMADO_PRE_VOO) {
      pacote.iema_altitude_barometrica_m  = alt_m;
      pacote.iema_temperatura_celsius     = 29.0f - 0.0065f * alt_m;
      pacote.iema_umidade_relativa_pct    = 75.0f - 0.01f * alt_m;
      pacote.iema_pressao_atmosferica_hpa = 1013.25f * powf(1.0f - alt_m / 44330.0f, 5.255f);
      pacote.iema_aceleracao_eixo_x_g     = 0.02f;
      pacote.iema_aceleracao_eixo_y_g     = -0.01f;
      pacote.iema_aceleracao_eixo_z_g     = az_g;
      pacote.iema_giroscopio_eixo_x_dps   = (st == ESTADO_EM_VOO) ? 12.5f : 0.1f;
      pacote.iema_giroscopio_eixo_y_dps   = (st == ESTADO_EM_VOO) ? -8.3f : 0.0f;
      pacote.iema_giroscopio_eixo_z_dps   = (st == ESTADO_EM_VOO) ? 45.0f : 0.0f;
      pacote.iema_magnetometro_eixo_x_ut  = 24.5f;
      pacote.iema_magnetometro_eixo_y_ut  = -6.2f;
      pacote.iema_magnetometro_eixo_z_ut  = -12.8f;
    }

    // Coordenadas de exemplo saindo de Sao Luis / Alcantara (em graus * 10^7)
    pacote.pibic_gnss_latitude_e7   = -25553000 + (int32_t)(t * 15.0f);
    pacote.pibic_gnss_longitude_e7  = -443086000 + (int32_t)(t * 10.0f);
    pacote.pibic_gnss_altitude_m    = (uint16_t)fmaxf(0.0f, alt_m);
    pacote.pibic_gnss_horario_utc_s = 1795430400UL + (pacote.tempo_desde_boot_ms / 1000UL);

    xQueueSend(fila_dados_coletados, &pacote, 0);

    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(PERIODO_CICLO_SIMULACAO_MS));
  }
}
