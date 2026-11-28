#include "maquina_de_estados_voo_fsm.h"
#include "mapeamento_pinos_esquematico_obc.h"
#include "armazenamento_cartao_microsd_sd.h"
#include <esp_system.h>
#include <esp_task_wdt.h>

// Essa parte da memoria RTC eu coloquei pra sobreviver a um reset do Watchdog.
// Se o ESP32 travar no meio do voo e reiniciar sozinho, ele le daqui e volta direto pra EM_VOO
// em vez de ficar preso na rampa. Quando desliga a bateria de verdade, isso aqui zera normal.
constexpr uint32_t RTC_MAGIC = 0x53495231; // assinatura "SIR1" so pra saber se a memoria RTC tem dado valido
RTC_NOINIT_ATTR static uint32_t     s_rtc_magic;
RTC_NOINIT_ATTR static EstadoVooOBC s_rtc_estado_salvo;
RTC_NOINIT_ATTR static uint32_t     s_rtc_contagem_boots;

// Como varias tasks consultam o estado em paralelo nos 2 nucleos, protegi com Mutex pra nao dar leitura errada
static EstadoVooOBC      s_estado_atual = ESTADO_SEGURO_RAMPA;
static SemaphoreHandle_t s_mutex_estado = nullptr;
static bool              s_recuperado_watchdog = false;
static bool              s_forcar_travamento_wdt = false; // uso no comando FORCE_WDT pra testar o Watchdog na bancada

// Variaveis auxiliares pra contar tempo de decolagem e estabilidade no pouso
static uint8_t  s_amostras_decolagem = 0;
static uint32_t s_inicio_voo_ms = 0;
static float    s_altitude_referencia_m = 0.0f;
static uint32_t s_inicio_estabilidade_ms = 0;

const char* nomeEstadoVoo(EstadoVooOBC estado) {
  switch (estado) {
    case ESTADO_SEGURO_RAMPA:      return "SEGURO_RAMPA";
    case ESTADO_ARMADO_PRE_VOO:    return "ARMADO_PRE_VOO";
    case ESTADO_EM_VOO:            return "EM_VOO";
    case ESTADO_POUSO_CONFIRMADO:  return "POUSO_CONFIRMADO";
    case ESTADO_RECUPERACAO_FAROL: return "RECUPERACAO_FAROL";
    case ESTADO_TESTE_SOLO:        return "TESTE_SOLO";
    default:                       return "DESCONHECIDO";
  }
}

static void definirEstadoInterno(EstadoVooOBC proximo_estado, const char* motivo) {
  if (xSemaphoreTake(s_mutex_estado, pdMS_TO_TICKS(50)) == pdTRUE) {
    if (s_estado_atual != proximo_estado) {
      EstadoVooOBC anterior = s_estado_atual;
      s_estado_atual = proximo_estado;
      // Toda vez que muda de estado eu ja salvo na RTC tambem, pra garantir caso de reset
      s_rtc_magic = RTC_MAGIC;
      s_rtc_estado_salvo = proximo_estado;
      Serial.printf("[FSM] %s -> %s (%s)\n",
                    nomeEstadoVoo(anterior), nomeEstadoVoo(proximo_estado), motivo);
    }
    xSemaphoreGive(s_mutex_estado);
  }
}

void fsmInit() {
  s_mutex_estado = xSemaphoreCreateMutex();
  esp_reset_reason_t reason = esp_reset_reason();

  // Aqui eu checo o motivo do boot: se foi Watchdog/Panic e a assinatura RTC bate, retomo de onde parou
  if ((reason == ESP_RST_TASK_WDT || reason == ESP_RST_INT_WDT || reason == ESP_RST_PANIC)
      && s_rtc_magic == RTC_MAGIC) {
    s_recuperado_watchdog = true;
    s_rtc_contagem_boots++;
    s_estado_atual = s_rtc_estado_salvo;
    Serial.printf("[FSM] Voltou de um reset de Watchdog (#%lu). Retomando estado: %s\n",
                  (unsigned long)s_rtc_contagem_boots, nomeEstadoVoo(s_estado_atual));
  } else {
    // Ligou na bateria pela primeira vez (boot frio): sempre comeca seguro na rampa
    s_recuperado_watchdog = false;
    s_rtc_magic = RTC_MAGIC;
    s_rtc_contagem_boots = 1;
    s_rtc_estado_salvo = ESTADO_SEGURO_RAMPA;
    s_estado_atual = ESTADO_SEGURO_RAMPA;
    Serial.println("[FSM] Boot frio -> iniciando em SEGURO_RAMPA (sensores e radio desligados).");
  }
}

EstadoVooOBC fsmObterEstadoAtual() {
  EstadoVooOBC copia = ESTADO_SEGURO_RAMPA;
  if (s_mutex_estado && xSemaphoreTake(s_mutex_estado, pdMS_TO_TICKS(20)) == pdTRUE) {
    copia = s_estado_atual;
    xSemaphoreGive(s_mutex_estado);
  }
  return copia;
}

bool fsmSensoresLiberadosParaLeitura() {
  EstadoVooOBC st = fsmObterEstadoAtual();
  // Na rampa os sensores nao podem ficar ligados, entao so libero em voo ou teste de solo
  return (st == ESTADO_EM_VOO || st == ESTADO_TESTE_SOLO);
}

bool fsmTelecomandosLiberados() {
  EstadoVooOBC st = fsmObterEstadoAtual();
  // Sem telecomando em voo: so aceita comando na rampa ou no modo teste de bancada
  return (st == ESTADO_SEGURO_RAMPA || st == ESTADO_TESTE_SOLO);
}

bool fsmGravacaoSdAtiva() {
  EstadoVooOBC st = fsmObterEstadoAtual();
  return (st == ESTADO_ARMADO_PRE_VOO || st == ESTADO_EM_VOO || st == ESTADO_TESTE_SOLO);
}

void fsmProcessGroundCommand(const String& rawCmd) {
  String cmd = rawCmd;
  cmd.trim();
  cmd.toUpperCase();
  if (cmd.isEmpty()) return;

  // Trava pra garantir que nenhum comando entra depois que armou ou decolou
  if (!fsmTelecomandosLiberados()) {
    Serial.printf("[CMD] Bloqueado no estado %s (telecomandos so funcionam no solo).\n",
                  nomeEstadoVoo(fsmObterEstadoAtual()));
    return;
  }

  if (cmd == "TEST_ON") {
    definirEstadoInterno(ESTADO_TESTE_SOLO, "comando de bancada: modo teste ligado");
  } else if (cmd == "TEST_OFF") {
    sdRequestClose();
    definirEstadoInterno(ESTADO_SEGURO_RAMPA, "comando de bancada: voltou para rampa");
  } else if (cmd == "ARM") {
    // Na pratica, ainda vamos confirmar se o ARM real vem pelo RS-485 da avionica ou cabo de teste
    s_amostras_decolagem = 0;
    definirEstadoInterno(ESTADO_ARMADO_PRE_VOO, "habilitacao pre-voo (ARM)");
  } else if (cmd == "FORCE_WDT") {
    // Deixei esse comando de proposito pra gente travar a task na bancada e provar que o Watchdog reseta
    Serial.println("[CMD] Travando a Task_FSM de proposito pra testar o Watchdog...");
    s_forcar_travamento_wdt = true;
  } else if (cmd == "STATUS") {
    Serial.printf("[STATUS] Estado=%s | Sensores=%s | SD=%s | Heap livre=%lu B\n",
                  nomeEstadoVoo(fsmObterEstadoAtual()),
                  fsmSensoresLiberadosParaLeitura() ? "ON" : "OFF",
                  sdIsReady() ? "OK" : "ERRO",
                  (unsigned long)ESP.getFreeHeap());
  } else {
    Serial.printf("[CMD] Comando desconhecido: '%s' (use: TEST_ON, TEST_OFF, ARM, FORCE_WDT, STATUS)\n",
                  cmd.c_str());
  }
}

void taskFlightFsm(void* pvParameters) {
  (void)pvParameters;
  esp_task_wdt_add(nullptr); // inscreve essa task no Watchdog

  PacoteDadosOBC pacote;
  uint32_t ultimo_led_ms = 0;
  bool led_ligado = false;

  for (;;) {
    esp_task_wdt_reset(); // avisa pro Watchdog que a task esta viva

    // Se eu mandei FORCE_WDT no teste, fico travado aqui sem resetar o Watchdog ate o ESP32 reiniciar
    while (s_forcar_travamento_wdt) {
      vTaskDelay(pdMS_TO_TICKS(100));
    }

    // Checa se alguem digitou algum comando no Serial Monitor USB
    if (Serial.available()) {
      String line = Serial.readStringUntil('\n');
      fsmProcessGroundCommand(line);
    }

    // Fica esperando chegar um pacote da coleta (ou do simulador) por ate 100 ms sem gastar CPU
    if (xQueueReceive(fila_dados_coletados, &pacote, pdMS_TO_TICKS(100)) == pdTRUE) {
      // Aqui eu completo o byte de status com os 2 bits que sao responsabilidade do meu modulo
      if (s_recuperado_watchdog) {
        pacote.status_placas_bits |= BIT_RECUPERADO_WATCHDOG;
      }
      if (sdIsReady()) {
        pacote.status_placas_bits |= BIT_CARTAO_SD_OK;
      }

      EstadoVooOBC st = fsmObterEstadoAtual();

      // Transicoes automaticas da maquina de estados
      if (st == ESTADO_ARMADO_PRE_VOO) {
        // Exige aceleracao acima do limiar por algumas amostras seguidas pra ignorar ruido isolado
        if (pacote.iema_aceleracao_eixo_z_g >= LIMIAR_DECOLAGEM_ACELERACAO_Z_G) {
          s_amostras_decolagem++;
          if (s_amostras_decolagem >= AMOSTRAS_CONSECUTIVAS_DECOLAGEM) {
            s_inicio_voo_ms = pacote.tempo_desde_boot_ms;
            s_altitude_referencia_m = pacote.iema_altitude_barometrica_m;
            s_inicio_estabilidade_ms = 0;
            definirEstadoInterno(ESTADO_EM_VOO, "decolagem detectada por aceleracao Z sustentada");
            st = ESTADO_EM_VOO;
          }
        } else {
          s_amostras_decolagem = 0;
        }
      } else if (st == ESTADO_EM_VOO) {
        // Detecta pouso quando a altitude barometrica fica parada dentro da margem por 30 segundos
        if (fabsf(pacote.iema_altitude_barometrica_m - s_altitude_referencia_m) <= LIMIAR_POUSO_VARIACAO_ALTITUDE_M) {
          if (s_inicio_estabilidade_ms == 0) {
            s_inicio_estabilidade_ms = pacote.tempo_desde_boot_ms;
          } else if ((pacote.tempo_desde_boot_ms - s_inicio_estabilidade_ms) >= TEMPO_ESTABILIDADE_POUSO_MS) {
            definirEstadoInterno(ESTADO_POUSO_CONFIRMADO, "pouso confirmado por altitude estavel");
            sdRequestClose(); // pede pra task do SD descarregar tudo e fechar o arquivo
            st = ESTADO_POUSO_CONFIRMADO;
          }
        } else {
          s_altitude_referencia_m = pacote.iema_altitude_barometrica_m;
          s_inicio_estabilidade_ms = 0;
        }

        // Plano B: se o barometro falhar no voo, fecha o SD depois de 4 minutos pra nao perder os dados
        if (st == ESTADO_EM_VOO && (pacote.tempo_desde_boot_ms - s_inicio_voo_ms) >= TEMPO_MAXIMO_VOO_CONTINGENCIA_MS) {
          definirEstadoInterno(ESTADO_POUSO_CONFIRMADO, "contingencia: bateu o tempo maximo de voo");
          sdRequestClose();
          st = ESTADO_POUSO_CONFIRMADO;
        }
      } else if (st == ESTADO_POUSO_CONFIRMADO) {
        // Depois de mandar fechar o CSV, ja entra no modo de recuperacao
        definirEstadoInterno(ESTADO_RECUPERACAO_FAROL, "CSV finalizado -> modo recuperacao");
        st = ESTADO_RECUPERACAO_FAROL;
      }

      // 1) Manda uma copia pra fila do microSD (so nos estados em que pode gravar)
      if (fsmGravacaoSdAtiva()) {
        if (xQueueSend(fila_gravacao_cartao_sd, &pacote, 0) != pdTRUE) {
          Serial.println("[FSM] Aviso: fila do SD encheu, um pacote acabou sendo descartado.");
        }
      }

      // 2) Extrai so os dados de GPS e sobrescreve a vaga unica da fila do RS-485
      // Achei melhor usar xQueueOverwrite aqui porque assim a avionica nunca recebe coordenada velha
      PacoteGnssAvionica gnss;
      gnss.tempo_desde_boot_ms = pacote.tempo_desde_boot_ms;
      gnss.latitude_e7         = pacote.pibic_gnss_latitude_e7;
      gnss.longitude_e7        = pacote.pibic_gnss_longitude_e7;
      gnss.altitude_m          = pacote.pibic_gnss_altitude_m;
      gnss.horario_utc_s       = pacote.pibic_gnss_horario_utc_s;
      gnss.sinal_valido        = (pacote.status_placas_bits & BIT_GNSS_SINAL_FIX_OK) ? 1 : 0;
      xQueueOverwrite(fila_transmissao_rs485_gnss, &gnss);
    }

    // Pisca o LED sem usar delay() pra nao travar a task
    uint32_t periodo_pisca_ms = (fsmObterEstadoAtual() == ESTADO_EM_VOO) ? LED_PERIODO_VOO_MS : LED_PERIODO_SOLO_MS;
    if (millis() - ultimo_led_ms >= periodo_pisca_ms) {
      ultimo_led_ms = millis();
      led_ligado = !led_ligado;
      digitalWrite(PIN_STATUS_LED, led_ligado ? HIGH : LOW);
    }
  }
}
