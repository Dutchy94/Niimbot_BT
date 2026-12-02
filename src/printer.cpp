#include "printer.h"
#include <Arduino.h>
#include <freertos/stream_buffer.h>
#include <initializer_list>

namespace {
NimBLEClient* printerClient;
NimBLERemoteCharacteristic* port;
StreamBufferHandle_t incoming;
uint8_t reply[255];
unsigned replySize;

// QR version 2, generated with Segno for https://www.google.com.
// Each word contains one 25-module row, most significant module first.
constexpr uint32_t qr[] = {
    0x1fc1c7f, 0x105b441, 0x175375d, 0x1752f5d, 0x174b95d,
    0x1041d41, 0x1fd557f, 0x001d300, 0x1053ece, 0x13316be,
    0x04fabfb, 0x07897a9, 0x13d9141, 0x1ebcba2, 0x10dbffb,
    0x17b62ad, 0x1176df4, 0x0015910, 0x1fc6951, 0x1045710,
    0x174d3f7, 0x1748643, 0x174f00d, 0x104a1b1, 0x1fd1d89
};

void onData(NimBLERemoteCharacteristic*, uint8_t* bytes, size_t count, bool) {
    xStreamBufferSend(incoming, bytes, count, 0);
}

bool writeBytes(const uint8_t* bytes, size_t count) {
    while (count && printerClient->isConnected()) {
        size_t chunk = std::min(count, size_t(printerClient->getMTU() - 3));
        if (!port->writeValue(bytes, chunk, false)) return false;
        bytes += chunk;
        count -= chunk;
        delay(12);
    }
    return count == 0;
}

bool frame(uint8_t cmd, const uint8_t* data, uint8_t size) {
    uint8_t bytes[64] = {0x55, 0x55, cmd, size};
    if (size + 7 > sizeof(bytes)) return false;
    memcpy(bytes + 4, data, size);
    uint8_t sum = cmd ^ size;
    for (unsigned i = 0; i < size; ++i) sum ^= data[i];
    bytes[4 + size] = sum;
    bytes[5 + size] = bytes[6 + size] = 0xaa;
    return writeBytes(bytes, size + 7);
}

bool request(uint8_t cmd, std::initializer_list<uint8_t> data, uint8_t expected,
             unsigned timeout = 2500) {
    uint8_t buf[262];
    while (xStreamBufferReceive(incoming, buf, sizeof(buf), 0)) {}
    if (!frame(cmd, data.begin(), data.size())) {
        Serial.printf("ERR BLE-Schreiben fuer Befehl %02X fehlgeschlagen\n", cmd);
        return false;
    }
    size_t used = 0;
    uint32_t start = millis();
    while (printerClient->isConnected() && millis() - start < timeout) {
        uint8_t b;
        if (!xStreamBufferReceive(incoming, &b, 1, pdMS_TO_TICKS(20))) continue;
        if (used < 2 && b != 0x55) { used = 0; continue; }
        buf[used++] = b;
        if (used < 4 || used < 7u + buf[3]) continue;
        uint8_t sum = 0;
        for (size_t i = 2; i < used - 2; ++i) sum ^= buf[i];
        if (!sum && buf[used-2] == 0xaa && b == 0xaa && buf[2] == expected) {
            replySize = buf[3];
            memcpy(reply, buf + 4, replySize);
            return true;
        }
        used = 0;
    }
    Serial.printf("ERR Antwort %02X auf %02X fehlt\n", expected, cmd);
    return false;
}

bool acknowledged(uint8_t cmd, std::initializer_list<uint8_t> data, uint8_t expected,
                  unsigned timeout = 2500) {
    if (!request(cmd, data, expected, timeout)) return false;
    if (replySize && reply[0]) return true;
    Serial.printf("ERR B1 lehnt Befehl %02X ab\n", cmd);
    return false;
}

bool sendRows(unsigned width, unsigned height) {
    const unsigned scale = std::min(width, height) / 33; // 25 modules + two quiet zones of 4
    const unsigned left = (width - 25 * scale) / 2;
    const unsigned top = (height - 25 * scale) / 2;
    for (unsigned y = 0; y < height;) {
        uint8_t row[54] = {uint8_t(y >> 8), uint8_t(y)};
        bool blank = y < top || y >= top + 25 * scale;
        unsigned run = blank ? std::min(200u, y < top ? top - y : height - y) : scale;
        if (blank) {
            row[2] = run;
            if (!frame(0x84, row, 3)) return false;
        } else {
            unsigned black = 0;
            uint32_t modules = qr[(y - top) / scale];
            for (unsigned x = 0; x < 25 * scale; ++x) {
                if (modules & (1u << (24 - x / scale))) {
                    row[6 + (left + x) / 8] |= 0x80 >> ((left + x) % 8);
                    ++black;
                }
            }
            row[3] = black;
            row[4] = black >> 8;
            row[5] = run;
            if (!frame(0x85, row, 6 + (width + 7) / 8)) return false;
        }
        y += run;
    }
    return true;
}
}

bool openB1(NimBLEClient* client, NimBLERemoteCharacteristic* channel) {
    printerClient = client;
    port = channel;
    if (!incoming) incoming = xStreamBufferCreate(2048, 1);
    if (!incoming) {
        Serial.println("ERR Empfangspuffer konnte nicht angelegt werden");
        return false;
    }
    if (!port->subscribe(true, onData, true)) {
        Serial.println("ERR BLE-Benachrichtigungen abonnieren fehlgeschlagen");
        return false;
    }
    const uint8_t hello[] = {3, 0x55, 0x55, 0xc1, 1, 1, 0xc1, 0xaa, 0xaa};
    if (!writeBytes(hello, sizeof(hello))) {
        Serial.println("ERR B1-Begruessung konnte nicht gesendet werden");
        return false;
    }
    delay(100);
    if (!request(0xa5, {1}, 0xb5)) return false;
    for (uint8_t sub : {8, 11, 13, 10, 7, 3, 12, 9}) {
        if (!request(0x40, {sub}, 0x40 + sub)) return false;
        if (sub == 8 && (!replySize || reply[0] != 0x10 || (replySize > 1 && reply[1]))) {
            Serial.println("ERR Geraet ist kein Niimbot B1 (Modell 0x1000)");
            return false;
        }
    }
    return request(0xdc, {4}, 0xd9);
}

bool printGoogleQR(unsigned widthMm, unsigned lengthMm) {
    const unsigned w = std::min(384u, widthMm * 8);
    const unsigned h = lengthMm * 8;
    if (!acknowledged(0x21, {3}, 0x31) || !acknowledged(0x23, {1}, 0x33) ||
        !acknowledged(0x01, {0,1,0,0,0,0,0}, 0x02) || !acknowledged(0x03, {1}, 0x04) ||
        !acknowledged(0x13, {uint8_t(h >> 8), uint8_t(h), uint8_t(w >> 8), uint8_t(w), 0,1}, 0x14) ||
        !sendRows(w, h) || !acknowledged(0xe3, {1}, 0xe4, 10000)) return false;
    uint32_t start = millis();
    while (millis() - start < 30000) {
        delay(250);
        if (!request(0xa3, {1}, 0xb3)) return false;
        if (replySize >= 2 && (reply[0] || reply[1])) return acknowledged(0xf3, {1}, 0xf4);
    }
    Serial.println("ERR Druckende nicht bestaetigt");
    return false;
}
