#pragma once
#include <NimBLEDevice.h>

bool openB1(NimBLEClient* client, NimBLERemoteCharacteristic* channel);
bool printGoogleQR(unsigned widthMm, unsigned lengthMm);
