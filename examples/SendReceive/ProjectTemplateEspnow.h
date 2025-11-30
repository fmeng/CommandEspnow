#pragma once

#define COMMAND_ID_LIST \
X(COMMAND_ESP_NOW_RECV)     /*espnow*/  \
X(MAX_HOLDER_COUNT)

#include <Arduino.h>
#include "CommandIdEnum.h"
#include "CommandEspnow.h"
#include "rtos/RTOSLooperMessageBuffer.h"

struct EspnowData;

void consumeEspnowData(CommandIdEnum commandId, EspnowData &data, const uint8_t *const remoteMacAddress);

REGISTER_COMMAND_HANDLER(CommandIdEnum::COMMAND_ESP_NOW_RECV,
                         [](CommandIdEnum commandId, uint8_t *p_commandValue, size_t valueSize) {
                         uint8_t *remoteMacAddress = p_commandValue;
                         auto* p_data = reinterpret_cast<EspnowData*>(p_commandValue+MAC_ADDRESS_SIZE);
                         consumeEspnowData(commandId, *p_data, remoteMacAddress);
                         });
