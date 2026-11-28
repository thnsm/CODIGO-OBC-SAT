// Arquivo principal da OBC do BF-01 (Sirius Sat - modulo SEQ)
// Aqui eu inicializo o hardware, crio as filas do FreeRTOS, ligo o Watchdog e subo cada task no seu nucleo.

#include <Arduino.h>
#include <WiFi.h>
#include <esp_bt.h>
#include <esp_task_wdt.h>

#include "configuracoes_gerais_obc.h"
#include "mapeamento_pinos_esquematico_obc.h"
#include "contrato_pacotes_e_filas_obc.h"
#include "maquina_de_estados_voo_fsm.h"
#include "armazenamento_cartao_microsd_sd.h"
#include "comunicacao_avionica_rs485.h"
#include "simulador_pacotes_voo_sim.h"

// Aqui eu crio de verdade os ponteiros das 3 filas que declarei no arquivo de contrato
QueueHandle_t fila_dados_coletados        = nullptr;
QueueHandle_t fila_gravacao_cartao_sd     = nullptr;
QueueHandle_t fila_transmissao_rs485_gnss = nullptr;

static void configureWatchdog() {
  esp_task_wdt_config_t wdtCfg = {
    .timeout_ms     = TEMPO_LIMITE_WATCHDOG_MS,
    .idle_core_mask = 0,     // preferi monitorar so as nossas tasks criticas pra evitar reset falso
    .trigger_panic  = true   // se alguma task travar, reinicia o ESP32 na hora
  };

  // No core 3.x do ESP32 o Watchdog as vezes ja vem ligado no boot, entao tento reconfigurar primeiro
  if (esp_task_wdt_reconfigure(&wdtCfg) == ESP_ERR_INVALID_STATE) {
    esp_task_wdt_init(&wdtCfg);
  }
  Serial.printf("[WDT] Watchdog ativo: timeout=%lu ms (reinicia se alguma task travar).\n",
                (unsigned long)TEMPO_LIMITE_WATCHDOG_MS);
}

void setup() {
  // Serial0 (USB) so pra acompanhar no computador e mandar comandos nos testes de bancada
  Serial.begin(115200);
  Serial.setTimeout(50); // coloquei timeout curto pra leitura serial nunca segurar a task
  delay(400);
  Serial.println("\n--- OBC BF-01 (Sirius Sat) :: Modulo SEQ ---");

  // Aqui eu desligo Wi-Fi e Bluetooth porque nao vamos usar no foguete, economiza bateria e evita ruido
  WiFi.mode(WIFI_OFF);
  btStop();

  // LED da placa pra sinalizacao visual
  pinMode(PIN_STATUS_LED, OUTPUT);
  digitalWrite(PIN_STATUS_LED, LOW);

  // Primeiro inicia a maquina de estados pra saber se foi boot normal ou volta de um Watchdog
  fsmInit();

  // Sobe o microSD (SPI #1) e a porta do RS-485 (Serial2)
  sdInit();
  rs485Init();

  // Cria as filas na RAM antes de ligar qualquer task
  // Na fila do RS-485 eu coloquei tamanho 1 de proposito (estilo mailbox): a avionica recebe sempre o GPS mais novo
  fila_dados_coletados        = xQueueCreate(CAPACIDADE_FILA_COLETA, sizeof(PacoteDadosOBC));
  fila_gravacao_cartao_sd     = xQueueCreate(CAPACIDADE_FILA_SD,     sizeof(PacoteDadosOBC));
  fila_transmissao_rs485_gnss = xQueueCreate(1,                      sizeof(PacoteGnssAvionica));

  if (!fila_dados_coletados || !fila_gravacao_cartao_sd || !fila_transmissao_rs485_gnss) {
    Serial.println("[ERRO] Nao consegui alocar as filas na RAM, reiniciando...");
    delay(1000);
    ESP.restart();
  }

  // Liga o Watchdog antes de subir as tasks (cada uma se inscreve nele logo quando comeca)
  configureWatchdog();

  // Dividi as tasks entre os 2 nucleos pra escrita do cartao SD nunca atrasar o envio do RS-485
  // Task_FSM ficou com prioridade 3 (maior) pra reagir rapido na decolagem e no pouso
  xTaskCreatePinnedToCore(taskFlightFsm, "Task_FSM",   4096, nullptr, 3, nullptr, 1);
  xTaskCreatePinnedToCore(taskSdLogger,  "Task_SD",    6144, nullptr, 2, nullptr, 1); // stack maior por causa do FAT32
  xTaskCreatePinnedToCore(taskRs485,     "Task_RS485", 4096, nullptr, 2, nullptr, 0);

#if ENABLE_SIMULATOR
  // Enquanto nao juntamos com o modulo COM, essa task simula os pacotes entrando na fila
  xTaskCreatePinnedToCore(taskPacketSimulator, "Task_SIM", 4096, nullptr, 1, nullptr, 0);
  Serial.println("[SIM] Simulador ligado. Comandos no Serial: STATUS | TEST_ON | TEST_OFF | ARM | FORCE_WDT");
#endif

  // Encerro a loopTask padrao do Arduino porque daqui pra frente so o FreeRTOS roda
  vTaskDelete(nullptr);
}

void loop() {
  // Nao roda nada aqui porque a loopTask foi deletada no fim do setup()
}
