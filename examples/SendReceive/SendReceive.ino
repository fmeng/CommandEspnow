#include "ProjectTemplateEspnow.h"

#define PRINT_RECV_DTO_DATA
#define SEND_DTO_DATA

#pragma pack(push, 1)  //// 确保结构体不会有额外填充, 开始 1 字节对齐
struct EspnowData {
    unsigned long sendTimeMs;
    bool b;
    int i;
    long l;
    float f;
    double d;
    uint8_t u;
};
#pragma pack(pop)  //// 确保结构体不会有额外填充, 恢复默认对齐

void consumeEspnowData(CommandIdEnum commandId, EspnowData &rxDTO, const uint8_t *const remoteMacAddress) {
#ifdef PRINT_RECV_DTO_DATA
    Serial.print("consumeLine ");
    Serial.print(", commandId: ");
    Serial.print(commandIdToStr(commandId));
    Serial.print(", remoteMacAddress: ");
    Serial.print(macArrayToStr(remoteMacAddress));
    Serial.print(", sendTimeMs: ");
    Serial.print(rxDTO.sendTimeMs);
    Serial.print(", b: ");
    Serial.print(rxDTO.b ? "true" : "false");
    Serial.print(", i: ");
    Serial.print(rxDTO.i);
    Serial.print(", l: ");
    Serial.print(rxDTO.l);
    Serial.print(", f: ");
    Serial.print(rxDTO.f);
    Serial.print(", d: ");
    Serial.print(rxDTO.d);
    Serial.print(", u: ");
    Serial.print(rxDTO.u);
    Serial.println();
#endif
}


void setup() {
    Serial.begin(115200);
    delay(1000);
    CommandEspnow<EspnowData>::instance().start(0, 3, -1, true);
}

void sendData() {
    static unsigned long lastSendTimeMs = millis();
    if (millis() - lastSendTimeMs > 1000) {
        lastSendTimeMs = millis();
        EspnowData rxDTO = {
            .sendTimeMs = lastSendTimeMs,
            .b = true,
            .i = 1,
            .l = 2,
            .f = 3.0,
            .d = 4.0,
            .u = 5,
        };
        uint8_t mac1[6] = {0xcc, 0x7b, 0x5c, 0x28, 0x7d, 0xe8};
        uint8_t mac2[6] = {0xec, 0xe3, 0x34, 0x7a, 0xcf, 0xf8};
        uint8_t *remoteMac = memcmp(mac1, CommandEspnow<EspnowData>::instance().getLocalMacAddress(),
                                    MAC_ADDRESS_SIZE) == 0
                                 ? mac2
                                 : mac1;
        CommandEspnow<EspnowData>::instance().sendDataAddress(rxDTO, remoteMac);
    }
}


void loop() {
    RTOSLooperMessageBuffer::instance().loop();
#ifdef SEND_DTO_DATA
    sendData();
#endif
}
