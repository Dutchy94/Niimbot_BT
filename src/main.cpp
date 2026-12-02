#include <Arduino.h>
#include <Preferences.h>
#include "printer.h"

namespace {
Preferences prefs;
NimBLEClient* client;
NimBLEScan* scanner;
String saved;
bool paused = false;
bool ready = false;
uint32_t retryAt = 0;
unsigned widthMm = 30, lengthMm = 50;

void disconnect() {
    ready = false;
    if (client->isConnected()) client->disconnect();
}

void connectPrinter(const String& target) {
    if (client->isConnected()) {
        Serial.println("ERR Bitte zuerst DISCONNECT eingeben");
        return;
    }
    paused = false;
    Serial.printf("Verbinde %s ...\n", target.substring(0,17).c_str());
    NimBLEAddress address(target.substring(0,17).c_str(), target[17] - '0');
    if (client->connect(address)) {
        Serial.println("BLE verbunden, suche Niimbot-Dienst ...");
        auto* service = client->getService("e7810a71-73ae-499d-8c15-faa9aef0c3f2");
        auto* channel = service ? service->getCharacteristic("bef8d6c9-9c21-4c9e-b632-bd58c1009f9f") : nullptr;
        if (!service) Serial.println("ERR Niimbot-GATT-Dienst fehlt oder BLE-Verbindung verloren");
        else if (!channel) Serial.println("ERR Niimbot-Datenkanal nicht gefunden");
        else if (!channel->canNotify() || !channel->canWriteNoResponse())
            Serial.println("ERR Datenkanal unterstuetzt Notify/WriteNoResponse nicht");
        else if (openB1(client, channel)) {
            ready = true;
            if (saved != target) {
                if (!prefs.putString("printer", target)) {
                    Serial.println("ERR B1 verbunden, Speichern fehlgeschlagen");
                    return;
                }
                saved = target;
            }
            Serial.println("OK B1 verbunden und gespeichert");
            return;
        }
        disconnect();
    } else {
        Serial.printf("ERR BLE-Verbindungsaufbau zu %s (Adresstyp %u, NimBLE-Code %d)\n",
                      address.toString().c_str(), address.getType(), client->getLastError());
    }
    retryAt = millis() + 15000;
}

void scan() {
    Serial.println("Suche 5 Sekunden nach BLE-Geraeten ...");
    auto devices = scanner->start(5, false);
    for (int i = 0; i < devices.getCount(); ++i) {
        auto device = devices.getDevice(i);
        Serial.printf("%d  %s  %d dBm  %s\n", i+1, device.getAddress().toString().c_str(),
                      device.getRSSI(), device.getName().c_str());
    }
    Serial.printf("OK %d Treffer. CONNECT <Nummer> waehlt den Drucker.\n", devices.getCount());
}

bool validSize(unsigned w, unsigned h) {
    return w >= 10 && w <= 50 && h >= 10 && h <= 200;
}

void command(String line) {
    line.trim();
    line.toUpperCase();
    if (line.isEmpty()) return;
    if (line == "HELP" || line == "?") {
        Serial.println("SCAN | CONNECT <Nummer> | CONNECT (gespeicherter B1) | STATUS");
        Serial.println("DISCONNECT (Auto bis CONNECT/Neustart pausieren) | FORGET");
        Serial.println("LABEL <Breite-mm> <Laenge-mm> | PRINT QR (1 Google-Etikett)");
    } else if (line == "STATUS") {
        Serial.printf("B1=%s Ziel=%s Auto=%s Label=%ux%u mm\n",
            ready && client->isConnected() ? "verbunden" : "getrennt",
            saved.length() ? saved.substring(0,17).c_str() : "-",
            paused ? "pausiert" : (saved.length() ? "ein" : "ohne Ziel"), widthMm, lengthMm);
    } else if (line == "SCAN") {
        scan();
    } else if (line == "CONNECT") {
        if (saved.length()) connectPrinter(saved);
        else Serial.println("ERR Erst SCAN, dann CONNECT <Nummer>");
    } else if (line.startsWith("CONNECT ")) {
        unsigned index;
        char extra;
        auto devices = scanner->getResults();
        if (sscanf(line.c_str(), "CONNECT %u %c", &index, &extra) != 1 ||
            !index || index > devices.getCount()) {
            Serial.println("ERR Ungueltige Nummer aus SCAN");
            return;
        }
        auto device = devices.getDevice(index-1);
        connectPrinter(String(device.getAddress().toString().c_str()) + String(device.getAddressType()));
    } else if (line == "DISCONNECT") {
        paused = true;
        disconnect();
        Serial.println("OK Auto pausiert");
    } else if (line == "FORGET") {
        if (saved.length() && !prefs.remove("printer")) {
            Serial.println("ERR Loeschen fehlgeschlagen");
            return;
        }
        saved = "";
        paused = true;
        disconnect();
        Serial.println("OK Ziel geloescht");
    } else if (line.startsWith("LABEL ")) {
        unsigned w, h;
        char extra;
        if (sscanf(line.c_str(), "LABEL %u %u %c", &w, &h, &extra) != 2 || !validSize(w,h)) {
            Serial.println("ERR LABEL <10-50 mm Breite> <10-200 mm Vorschub>");
        } else if (!prefs.putUInt("size", w << 16 | h)) {
            Serial.println("ERR Labelgroesse konnte nicht gespeichert werden");
        } else {
            widthMm = w;
            lengthMm = h;
            Serial.printf("OK Label %ux%u mm gespeichert\n", w, h);
        }
    } else if (line == "PRINT QR") {
        if (!ready || !client->isConnected()) {
            Serial.println("ERR B1 nicht verbunden");
        } else if (printGoogleQR(widthMm, lengthMm)) {
            Serial.println("OK Druck vom B1 bestaetigt");
        } else {
            Serial.println("ERR Druck unbestaetigt. Etikett pruefen. Kein automatischer Nachdruck.");
            disconnect();
            retryAt = millis() + 15000;
        }
    } else Serial.println("ERR Unbekannter Befehl. HELP zeigt die Bedienung.");
}
}

void setup() {
    Serial.begin(115200);
    if (!prefs.begin("niimbot", false)) Serial.println("ERR NVS nicht verfuegbar");
    saved = prefs.getString("printer", "");
    if (saved.length() != 18) saved = "";
    unsigned size = prefs.getUInt("size", 0);
    if (validSize(size >> 16, size & 0xffff)) {
        widthMm = size >> 16;
        lengthMm = size & 0xffff;
    }
    NimBLEDevice::init("ESP32-B1");
    NimBLEDevice::setMTU(185);
    client = NimBLEDevice::createClient();
    client->setConnectTimeout(10);
    scanner = NimBLEDevice::getScan();
    scanner->setActiveScan(true);
    Serial.println("Niimbot B1 bereit. HELP zeigt die Befehle.");
}

void loop() {
    static String line;
    static bool overflow;
    while (Serial.available()) {
        char c = Serial.read();
        if (c == '\r' || c == '\n') {
            if (overflow) Serial.println("ERR Befehlszeile zu lang");
            else command(line);
            line = "";
            overflow = false;
        } else if (line.length() < 80) line += c;
        else overflow = true;
    }
    if (ready && !client->isConnected()) {
        ready = false;
        Serial.println("B1 getrennt");
        retryAt = millis();
    }
    if (!ready && !paused && saved.length() && !client->isConnected() &&
        static_cast<int32_t>(millis() - retryAt) >= 0) connectPrinter(saved);
    delay(5);
}
