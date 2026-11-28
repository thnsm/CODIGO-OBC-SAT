#include "armazenamento_cartao_microsd_sd.h"
#include "mapeamento_pinos_esquematico_obc.h"
#include "contrato_pacotes_e_filas_obc.h"
#include "maquina_de_estados_voo_fsm.h"
#include <SPI.h>
#include <SD.h>
#include <esp_task_wdt.h>

// Criei essa instancia no VSPI pra ficar totalmente separada do HSPI usado na comunicacao com as placas
static SPIClass s_spi_sd(VSPI);
static File     s_log_file;
static volatile bool s_sd_ok = false;
static volatile bool s_close_requested = false;

static bool openLogFile() {
  if (!s_sd_ok) return false;
  if (s_log_file) return true;

  bool fileExisted = SD.exists(SD_CAMINHO_ARQUIVO_CSV);
  // Usei FILE_APPEND de proposito: se der reset de Watchdog no voo, continua escrevendo sem apagar o que ja salvou
  s_log_file = SD.open(SD_CAMINHO_ARQUIVO_CSV, FILE_APPEND);
  if (!s_log_file) {
    Serial.println("[SD] Erro ao abrir o CSV em modo APPEND.");
    return false;
  }

  // Se o arquivo for novo eu escrevo o cabecalho; se ja existia, marco a linha de retomada
  if (!fileExisted || s_log_file.size() == 0) {
    s_log_file.println(
      "tempo_desde_boot_ms,numero_sequencia_pacote,estado_voo,"
      "iema_temperatura_celsius,iema_umidade_relativa_pct,iema_pressao_atmosferica_hpa,iema_altitude_barometrica_m,"
      "iema_aceleracao_eixo_x_g,iema_aceleracao_eixo_y_g,iema_aceleracao_eixo_z_g,"
      "iema_giroscopio_eixo_x_dps,iema_giroscopio_eixo_y_dps,iema_giroscopio_eixo_z_dps,"
      "iema_magnetometro_eixo_x_ut,iema_magnetometro_eixo_y_ut,iema_magnetometro_eixo_z_ut,"
      "status_placas_bits"
    );
  } else {
    s_log_file.println("# --- RETOMADA DE SESSAO / POS-RESET ---");
  }
  s_log_file.flush();
  return true;
}

bool sdInit() {
  // Passo os 4 pinos na mao aqui no begin() pra respeitar certinho a pinagem definida em mapeamento_pinos_esquematico_obc.h
  pinMode(PIN_SD_CS, OUTPUT);
  digitalWrite(PIN_SD_CS, HIGH);
  s_spi_sd.begin(PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);

  if (!SD.begin(PIN_SD_CS, s_spi_sd, SD_FREQUENCIA_SPI_HZ)) {
    Serial.println("[SD] Nao consegui montar o cartao microSD. Conferir cartao FAT32 e fios SCK/MISO.");
    s_sd_ok = false;
    return false;
  }

  s_sd_ok = true;
  Serial.printf("[SD] Cartao montado OK | Tipo=%u | Tamanho=%llu MB\n",
                SD.cardType(), SD.cardSize() / (1024ULL * 1024ULL));
  return true;
}

bool sdIsReady() {
  return s_sd_ok;
}

void sdRequestClose() {
  // So levanto essa flag aqui porque achei mais seguro deixar somente a Task_SD mexer no objeto s_log_file
  s_close_requested = true;
}

void taskSdLogger(void* pvParameters) {
  (void)pvParameters;
  esp_task_wdt_add(nullptr); // se o cartao travar o barramento SPI, o Watchdog reinicia o ESP32

  PacoteDadosOBC pacote;
  uint32_t ciclos_salvos = 0;
  uint32_t pico_escrita_us = 0; // guardo o maior tempo de escrita pra medir o desempenho do cartao na bancada

  for (;;) {
    esp_task_wdt_reset();

    // So fecha o arquivo depois de esvaziar todos os pacotes que ainda estavam esperando na fila
    if (s_close_requested && uxQueueMessagesWaiting(fila_gravacao_cartao_sd) == 0) {
      if (s_log_file) {
        s_log_file.flush();
        s_log_file.close();
        Serial.printf("[SD] Arquivo %s fechado certinho. Total=%lu ciclos | Pico=%lu us\n",
                      SD_CAMINHO_ARQUIVO_CSV, (unsigned long)ciclos_salvos, (unsigned long)pico_escrita_us);
      }
      s_close_requested = false;
    }

    // Dorme ate chegar pacote na fila (timeout de 200 ms so pra acordar e alimentar o Watchdog na rampa)
    if (xQueueReceive(fila_gravacao_cartao_sd, &pacote, pdMS_TO_TICKS(200)) == pdTRUE) {
      if (!s_sd_ok) continue;
      if (!openLogFile()) continue;

      uint32_t t0 = micros();

      // Gravo apenas horario, sequencia, estado, dados da IEMA e status (GNSS fica de fora como pede a ficha)
      s_log_file.printf(
        "%lu,%lu,%s,%.2f,%.2f,%.2f,%.2f,%.3f,%.3f,%.3f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,0x%02X\n",
        (unsigned long)pacote.tempo_desde_boot_ms,
        (unsigned long)pacote.numero_sequencia_pacote,
        nomeEstadoVoo(fsmObterEstadoAtual()),
        pacote.iema_temperatura_celsius, pacote.iema_umidade_relativa_pct,
        pacote.iema_pressao_atmosferica_hpa, pacote.iema_altitude_barometrica_m,
        pacote.iema_aceleracao_eixo_x_g, pacote.iema_aceleracao_eixo_y_g, pacote.iema_aceleracao_eixo_z_g,
        pacote.iema_giroscopio_eixo_x_dps, pacote.iema_giroscopio_eixo_y_dps, pacote.iema_giroscopio_eixo_z_dps,
        pacote.iema_magnetometro_eixo_x_ut, pacote.iema_magnetometro_eixo_y_ut, pacote.iema_magnetometro_eixo_z_ut,
        pacote.status_placas_bits
      );

      // Dou flush a cada ciclo pra garantir que nao perde dados se a energia cair do nada
      s_log_file.flush();

      uint32_t dt_us = micros() - t0;
      if (dt_us > pico_escrita_us) pico_escrita_us = dt_us;
      ciclos_salvos++;

      // A cada 20 ciclos mostro no Serial quanto tempo o cartao levou e quantos itens tem na fila
      if (ciclos_salvos % 20 == 0) {
        Serial.printf("[SD] Salvos=%lu | Ultimo=%lu us | Pico=%lu us | Fila=%u\n",
                      (unsigned long)ciclos_salvos,
                      (unsigned long)dt_us,
                      (unsigned long)pico_escrita_us,
                      (unsigned)uxQueueMessagesWaiting(fila_gravacao_cartao_sd));
      }
    }
  }
}
