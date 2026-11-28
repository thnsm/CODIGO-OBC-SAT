# Código da OBC — Carga Útil BF-01 (Sirius Sat)

Rascunho inicial da minha parte na OBC (`RQS-ATV-OBC-SEQ-261102`): gravação no cartão microSD, envio do GPS por RS-485 para a aviônica, máquina de estados de voo e Watchdog, tudo rodando em FreeRTOS no ESP32.

Como ainda estamos sem os componentes físicos na mão, eu já deixei um simulador de voo de 3 minutos rodando dentro do código para conseguir validar a lógica sozinho. Todos os valores que ainda são chutes iniciais (limiares de decolagem/pouso, frequência, baud rate, Watchdog) ficaram concentrados no `configuracoes_gerais_obc.h` para a gente mudar rápido na bancada ou depois de alinhar com o professor.

Também preferi deixar os nomes das pastas, dos arquivos e das variáveis bem extensos (com a sigla no final), para qualquer pessoa da equipe abrir o GitHub e entender de cara o que é cada coisa.

## Por que existem duas pastas iguais aqui

A única diferença entre as duas pastas está no arquivo `mapeamento_pinos_esquematico_obc.h`. Achei melhor deixar as duas prontas por garantia até testarmos na placa física:

1. `versao_pinos_esquematico_atual/` — segue exatamente o que está desenhado no `EsquematicoOBC.pdf`:
   - microSD com `MISO = 18` e `SCK = 19` (invertidos em relação ao padrão do ESP32, mas já remapeados na mão no `SPI.begin()`).
   - RS-485 sem pino `DE/RE` (`PIN_RS485_DERE = -1`), assumindo conversor auto-direction na placa de interface.
2. `versao_pinos_corrigidos_sugestao/` — mesma lógica, mas com a pinagem ajustada caso a revisão da PCB ou o teste em bancada use:
   - microSD no padrão nativo VSPI do ESP32 (`SCK = 18` e `MISO = 19`).
   - RS-485 com o pino `DE/RE` ligado no `GPIO 26` (que está livre no esquemático) para módulos MAX485 de controle manual.

## Como abrir e compilar no Arduino IDE

1. Escolha a pasta desejada e abra o `.ino` dela (`versao_pinos_esquematico_atual.ino` ou `versao_pinos_corrigidos_sugestao.ino`). O Arduino IDE carrega todas as outras abas sozinho.
2. Selecione a placa: `Tools -> Board -> esp32 -> WEMOS D1 MINI ESP32`.
3. Não precisa instalar nenhuma biblioteca externa (só o core oficial do ESP32).
4. Serial Monitor: `115200 baud`, final de linha `Newline`.

## O que tem em cada arquivo

- `configuracoes_gerais_obc.h`: todos os parâmetros ajustáveis juntos (Watchdog, tamanho das filas, limiares de voo, clock do SD, baud rate RS-485 e chave `ENABLE_SIMULATOR`).
- `mapeamento_pinos_esquematico_obc.h`: pinagem da placa, separando os pinos da minha parte dos pinos do módulo de coleta.
- `contrato_pacotes_e_filas_obc.h`: contrato compartilhado entre coleta (`COM`) e sequência (`SEQ`) — struct `PacoteDadosOBC`, bits `BIT_*` e handles das filas FreeRTOS.
- `maquina_de_estados_voo_fsm.h` / `.cpp`: os 6 estados de voo, bloqueio de sensores na rampa, bloqueio de telecomandos em voo e retomada de estado na RAM RTC caso o Watchdog reinicie o ESP32 no meio do voo.
- `armazenamento_cartao_microsd_sd.h` / `.cpp`: gravação em `/voo_bf01.csv` em modo `FILE_APPEND` com `flush()` a cada ciclo. Grava só dados da IEMA, horário e status (nunca GNSS).
- `comunicacao_avionica_rs485.h` / `.cpp`: envio dos dados GNSS em 4 Hz pela `Serial2` com checksum XOR (`$GNSS,...*CS\r\n`).
- `simulador_pacotes_voo_sim.h` / `.cpp`: simulador provisório que alimenta a fila de entrada enquanto o módulo `COM` não entra.

## Para integrar o módulo de coleta (`COM`)

Se alguém for puxar este repositório para montar a parte `RQS-ATV-OBC-COM-261101` (inclusive jogando o link numa IA para ajudar), os arquivos principais de contrato são `contrato_pacotes_e_filas_obc.h`, `mapeamento_pinos_esquematico_obc.h`, `configuracoes_gerais_obc.h` e `maquina_de_estados_voo_fsm.h`:

- **Entrada única:** a task de coleta preenche um `PacoteDadosOBC` e manda para a fila `fila_dados_coletados` usando `xQueueSend(fila_dados_coletados, &pacote, 0);`.
- **Bits de status (`status_placas_bits`):** o módulo `COM` marca `BIT_PLACA_IEMA_OK`, `BIT_PLACA_PIBIC_OK`, `BIT_PLACA_TTC_LORA_OK` e `BIT_GNSS_SINAL_FIX_OK`. Se uma placa não responder dentro do timeout, basta deixar o bit dela em `0` e seguir o ciclo. Os bits de SD e Watchdog eu marco do meu lado.
- **Regra da rampa:** consultar `fsmSensoresLiberadosParaLeitura()` antes de habilitar ou ler as placas (`false` na rampa, `true` em voo ou modo teste).
- **Barramentos SPI separados:** o microSD usa `SPIClass(VSPI)` nos pinos `5, 18, 19, 23`. A coleta das placas deve usar `SPIClass(HSPI)` nos pinos do conector J1 (`MISO=16, CLK=17, MOSI=33`, selects `IEMA=13, LORA=21, PIBIC=22`, LoRa `DIO0=34, DIO1=35`, INA219 I2C `SDA=25, SCL=27`). Nenhum pino é compartilhado entre os dois módulos.
- **Na hora de juntar os códigos:** mudar `#define ENABLE_SIMULATOR 1` para `0` em `configuracoes_gerais_obc.h` e criar a task real de coleta no `.ino`.

## Comandos para testar na bancada (Serial Monitor)

Só funcionam no solo (`ESTADO_SEGURO_RAMPA` e `ESTADO_TESTE_SOLO`); em voo são bloqueados:

- `STATUS` — mostra estado atual, sensores, SD e RAM livre.
- `TEST_ON` / `TEST_OFF` — entra e sai do modo teste de bancada.
- `ARM` — arma a OBC e dispara o perfil simulado de 3 minutos (rampa -> voo -> pouso -> fechamento do CSV).
- `FORCE_WDT` — trava a task de propósito para validar o reset do Watchdog em 5 segundos e a retomada na memória RTC.

## O que ainda falta fechar com a equipe e o professor

- Confirmar na placa física se os pinos `18` e `19` do microSD ficaram invertidos mesmo ou no padrão VSPI, e se a placa de interface vai usar auto-direction ou pino `DE/RE` no `GPIO 26`.
- Definir quem avisa a decolagem se a placa IEMA ficar totalmente desligada na rampa (PIBIC ou sinal da aviônica por RS-485).
- Fechar os valores finais de taxa de coleta (chute atual: 10 Hz), baud rate/formato do RS-485 com o pessoal da aviônica e limiares em `configuracoes_gerais_obc.h`.
