#include "comunicacao_avionica_rs485.h"
#include "mapeamento_pinos_esquematico_obc.h"
#include "contrato_pacotes_e_filas_obc.h"
#include "maquina_de_estados_voo_fsm.h"
#include <esp_task_wdt.h>

// Uso a UART2 (Serial2) pro RS-485 pra deixar a Serial0 (USB) livre pro computador
static HardwareSerial s_rs485(2);

// Checksum XOR simples (igual NMEA) pra avionica descartar o quadro se chegar corrompido por ruido
static uint8_t computeXorChecksum(const char* payload) {
  uint8_t cs = 0;
  for (size_t i = 0; payload[i] != '\0'; i++) {
    cs ^= static_cast<uint8_t>(payload[i]);
  }
  return cs;
}

void rs485Init() {
  s_rs485.begin(RS485_VELOCIDADE_BAUD, SERIAL_8N1, PIN_RS485_RX, PIN_RS485_TX);
  s_rs485.setTimeout(50); // evita travar esperando '\n' se entrar ruido na linha

  // Se PIN_RS485_DERE for um GPIO valido (ex: 26), o proprio hardware do ESP32 controla o pino DE/RE do MAX485.
  // Se estiver em -1, funciona direto com conversor auto-direction.
  if (PIN_RS485_DERE >= 0) {
    s_rs485.setPins(PIN_RS485_RX, PIN_RS485_TX, -1, PIN_RS485_DERE);
    s_rs485.setMode(UART_MODE_RS485_HALF_DUPLEX);
    Serial.printf("[RS485] Half-Duplex com pino DE/RE no GPIO %d (%lu bps)\n",
                  PIN_RS485_DERE, (unsigned long)RS485_VELOCIDADE_BAUD);
  } else {
    Serial.printf("[RS485] Auto-Direction TX=IO%d RX=IO%d (%lu bps)\n",
                  PIN_RS485_TX, PIN_RS485_RX, (unsigned long)RS485_VELOCIDADE_BAUD);
  }
}

void taskRs485(void* pvParameters) {
  (void)pvParameters;
  esp_task_wdt_add(nullptr);

  PacoteGnssAvionica gnss;
  // Preferi buffers fixos na stack em vez de String pra nao fragmentar a RAM durante o voo
  char body[96];
  char frame[112];
  TickType_t lastWake = xTaskGetTickCount();

  for (;;) {
    esp_task_wdt_reset();

    // Se vier algum comando pela linha RS-485 na rampa, passo pro parser (em voo ele bloqueia)
    if (s_rs485.available()) {
      String rxLine = s_rs485.readStringUntil('\n');
      fsmProcessGroundCommand(rxLine);
    }

    // Pega o GPS mais novo da fila (nao bloqueia se ainda nao chegou nada)
    if (xQueueReceive(fila_transmissao_rs485_gnss, &gnss, 0) == pdTRUE) {
      // Aqui eu escolhi mandar em texto estilo NMEA com checksum XOR porque fica muito facil de ler
      // e testar no computador; se o pessoal da avionica preferir binario, e so ajustar essas linhas.
      snprintf(body, sizeof(body), "GNSS,%lu,%ld,%ld,%u,%lu,%u,%u",
               (unsigned long)gnss.tempo_desde_boot_ms,
               (long)gnss.latitude_e7,
               (long)gnss.longitude_e7,
               (unsigned)gnss.altitude_m,
               (unsigned long)gnss.horario_utc_s,
               (unsigned)gnss.sinal_valido,
               (unsigned)fsmObterEstadoAtual());

      uint8_t cs = computeXorChecksum(body);
      snprintf(frame, sizeof(frame), "$%s*%02X\r\n", body, cs);

      s_rs485.print(frame);
      s_rs485.flush(); // espera o ultimo bit sair fisicamente no TX antes de soltar o barramento
    }

    // Mantem a taxa fixa de envio (padrao 250 ms = 4 Hz) sem acumular atraso
    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(RS485_PERIODO_ENVIO_MS));
  }
}
