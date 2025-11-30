#pragma once
#include <Arduino.h>
#include <type_traits>
#include "rtos/RTOSTaskWrapper.h"
#include "rtos/RTOSSupplyUtils.h"
#include "CommandIdEnum.h"
#include "TypeArrayUtils.h"

#ifdef ESP8266

#include <ESP8266WiFi.h>
#include <espnow.h>

extern "C" {
#include <user_interface.h>
}

#elif ESP32

#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>

#endif

#ifndef ESP_NOW_TX_BUFFER_ALL_MSG_MAX_SIZE
#define ESP_NOW_TX_BUFFER_ALL_MSG_MAX_SIZE 1024
#endif

// https://docs.espressif.com/projects/esp-idf/zh_CN/v5.5.1/esp32/api-reference/network/esp_now.html
// v2.0 的设备支持的最大数据包长度为 1470, v1.0 的设备支持的最大数据包长度为 250
#ifndef ESP_NOW_TX_BUFFER_ONE_MSG_MAX_SIZE
#define ESP_NOW_TX_BUFFER_ONE_MSG_MAX_SIZE 256
#endif

#ifndef SECRET_WIFI_CHANNEL
#define SECRET_WIFI_CHANNEL 13
#endif

constexpr uint8_t BROADCAST_ADDRESS[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
constexpr size_t MAC_ADDRESS_SIZE = sizeof(BROADCAST_ADDRESS) / sizeof(BROADCAST_ADDRESS[0]);

inline String macArrayToStr(const uint8_t *const mac) {
    String macStr = "";
    for (int i = 0; i < MAC_ADDRESS_SIZE; i++) {
        if (mac[i] < 0x10)
            macStr += "0";
        macStr += String(mac[i], HEX);
        if (i < 5)
            macStr += ":";
    }
    macStr.toUpperCase();
    return macStr;
}

inline void strToMacArray(const String &macStr, uint8_t *const mac) {
    sscanf(macStr.c_str(), reinterpret_cast<const char *>(F("%hhX:%hhX:%hhX:%hhX:%hhX:%hhX"))
           , &mac[0], &mac[1], &mac[2], &mac[3], &mac[4], &mac[5]);
}

template<typename T>
class CommandEspnow : public RTOSTaskWrapper {
    static_assert(is_frame_data_value<T>::value,
                  "CommandEspnow<T>: T must be trivially copyable, Arduino String, or std::string");
    static_assert(std::is_default_constructible<T>::value,
                  "CommandEspnow<T>: T must have a public default constructor (T()).");

public:
    using Self = CommandEspnow<T>;

    static CommandEspnow<T> &instance() {
        static CommandEspnow<T> instance_;
        return instance_;
    }

    void sendFrame(const uint8_t *const sendBuffer, const size_t sendSize) {
        if (sendBuffer == nullptr || sendSize <= 0) {
            return;
        }
        lazyMessageBuffer();
        const size_t xBytesSent = xMessageBufferSend(
            m_sendMessageBuffer,
            sendBuffer,
            sendSize,
            0
        );
#ifdef LOG_DEBUG
        if (xBytesSent == 0) {
            Serial.print(F("CommandEspnow::sendData: xBytesSent == 0"));
            Serial.println();
        }
#endif
    }


    void sendDataAddress(T &t, const uint8_t *const address) {
        const size_t sendSize = MAC_ADDRESS_SIZE + sizeof(T);
        uint8_t data[sendSize];
        memcpy(data, address, MAC_ADDRESS_SIZE);
        memcpy(data + MAC_ADDRESS_SIZE, &t, sizeof(T));
        sendFrame(data, sendSize);
    }

    void sendDataBroadcast(T &t) {
        sendDataAddress(t, BROADCAST_ADDRESS);
    }

    const uint8_t *getLocalMacAddress() const {
        return localMacAddress;
    }

    CommandEspnow(const Self &) = delete;

    Self &operator=(const Self &) = delete;

private:
    T recvMessage;
    MessageBufferHandle_t m_sendMessageBuffer = nullptr;
    uint8_t m_txBuff[ESP_NOW_TX_BUFFER_ONE_MSG_MAX_SIZE];
    uint8_t localMacAddress[6] = {};

    CommandEspnow()
        : RTOSTaskWrapper("CommandEspnow", [this]() { this->setup(); }, [this]() { this->loop(); }) {
    }

    void lazyMessageBuffer() {
        if (m_sendMessageBuffer == nullptr) {
            m_sendMessageBuffer = xMessageBufferCreate(ESP_NOW_TX_BUFFER_ALL_MSG_MAX_SIZE);
#ifdef LOG_DEBUG
            Serial.print(F("CommandEspnow::lazyMessageBuffer"));
            Serial.print(F(", bufferSize: "));
            Serial.print(ESP_NOW_TX_BUFFER_ALL_MSG_MAX_SIZE);
            Serial.println();
#endif
        }
    }

    static void recvCallbackEntry(const uint8_t *mac_addr, const uint8_t *incomingData, int len) {
        CommandEspnow::instance().recvCallback(mac_addr, incomingData, len);
    }

    void recvCallback(const uint8_t *mac_addr, const uint8_t *incomingData, int len) {
        if (len < sizeof(T)) {
            return;
        }
        const size_t frameSize = 1/*commandId*/ + MAC_ADDRESS_SIZE/*mac_addr*/ + sizeof(T);
        uint8_t frame[frameSize];
        frame[0] = COMMAND_ESP_NOW_RECV;
        memcpy(frame + 1, mac_addr, MAC_ADDRESS_SIZE);
        memcpy(frame + MAC_ADDRESS_SIZE + 1, incomingData, sizeof(T));
        RTOSSupplyUtils::sendMessageBufferTask(frame, frameSize);
    }

    static void tryAddPeerAddress(const uint8_t *macAddress) {
        if (esp_now_is_peer_exist(macAddress)) {
            return;
        }
        esp_now_peer_info_t peerInfo = {};
        memcpy(peerInfo.peer_addr, macAddress, MAC_ADDRESS_SIZE);
        peerInfo.channel = SECRET_WIFI_CHANNEL;
        peerInfo.encrypt = false; // 不加密
        const esp_err_t add_result = esp_now_add_peer(&peerInfo);
#ifdef DEBUG_LOG
        Serial.print("CommandEspnow::tryAddPeerAddress, ");
        Serial.print(add_result == ESP_OK ? "success" : "failed");
        Serial.print(" , remoteMacAddress: ");
        Serial.print(macArrayToStr(macAddress));
        Serial.println();
#endif
    }

    static size_t sendEspnow(const uint8_t *buff, const size_t size) {
        const uint8_t *mac_addr = buff;

        tryAddPeerAddress(mac_addr);

        const size_t dataSize = size - MAC_ADDRESS_SIZE;
        const esp_err_t result = esp_now_send(mac_addr, buff + MAC_ADDRESS_SIZE, dataSize);
#ifdef DEBUG_LOG
        Serial.print(F("CommandEspnow::sendEspnow, "));
        Serial.print(result == ESP_OK ? F("success") : F("failed"));
        Serial.print(F(" , remoteMacAddress: "));
        Serial.print(macArrayToStr(mac_addr));
        Serial.print(F(" , size: "));
        Serial.print(dataSize);
        Serial.println();
#endif
        return dataSize;
    }

    void consumeTxData() {
        if (m_sendMessageBuffer == nullptr) {
            return;
        }
        size_t len = xMessageBufferReceive(m_sendMessageBuffer, m_txBuff, ESP_NOW_TX_BUFFER_ONE_MSG_MAX_SIZE, 0);
        while (len > 0) {
            sendEspnow(m_txBuff, len);
#ifdef LOG_DEBUG
            Serial.print(F("CommandEspnow::consumeTxData"));
            Serial.print(F(", len: "));
            Serial.print(len);
            Serial.println();
#endif
            len = xMessageBufferReceive(m_sendMessageBuffer, m_txBuff, ESP_NOW_TX_BUFFER_ONE_MSG_MAX_SIZE, 0);
        }
    }

    void initEspNow() {
        WiFi.mode(WIFI_STA);
#ifdef ESP8266
        wifi_set_channel(SECRET_WIFI_CHANNEL);
        const bool initSuccess = esp_now_init() == 0;
        // 获取本地mac地址
        wifi_get_macaddr(STATION_IF, localMacAddress);
#elif ESP32
        esp_wifi_set_promiscuous(true);
        esp_wifi_set_channel(SECRET_WIFI_CHANNEL, WIFI_SECOND_CHAN_NONE);
        esp_wifi_set_promiscuous(false);
        const bool initSuccess = esp_now_init() == ESP_OK;
        // 获取本地mac地址
        esp_wifi_get_mac(WIFI_IF_STA, localMacAddress);
#endif

        if (initSuccess) {
#ifdef ESP8266
            esp_now_set_self_role(ESP_NOW_ROLE_COMBO);
#endif
            esp_now_register_recv_cb(recvCallbackEntry);
        }

#ifdef LOG_DEBUG
        Serial.print(F("CommandEspnow::initEspNow "));
        Serial.print(F(", initSuccess: "));
        Serial.print(initSuccess ? F("success") : F("failed"));
        Serial.print(F(", channel: "));
        Serial.print(SECRET_WIFI_CHANNEL);
        Serial.print(F(", localMacAddress: "));
        Serial.println(macArrayToStr(localMacAddress));
#endif
    }

    void setup() {
        initEspNow();
    }

    void loop() {
        consumeTxData();
    }
};
