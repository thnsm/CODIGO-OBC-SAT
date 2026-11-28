#pragma once
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "configuracoes_gerais_obc.h"
#include "contrato_pacotes_e_filas_obc.h"

// Interface da maquina de estados da OBC (transicoes de voo, travas de seguranca e comandos de bancada)

void fsmInit();

// Funcoes seguras pra qualquer task consultar o estado atual sem dar conflito entre os 2 nucleos
EstadoVooOBC fsmObterEstadoAtual();
bool fsmSensoresLiberadosParaLeitura(); // devolve false na rampa e true em voo ou teste de solo
bool fsmTelecomandosLiberados();        // so libera em solo; em voo sempre bloqueia
bool fsmGravacaoSdAtiva();              // controla quando a fila do SD recebe pacotes

// Interpreta os comandos digitados no Serial Monitor ou recebidos no RS-485 (so aceita em solo)
void fsmProcessGroundCommand(const String& cmd);

// Task principal da FSM no FreeRTOS
void taskFlightFsm(void* pvParameters);
