#ifndef WIFI_CONFIG_H
#define WIFI_CONFIG_H

#include <Arduino.h>

// WiFi configuration module: manages STA credentials via NVS,
// provides AP fallback for initial setup.

void wifiConfigBegin();
void wifiConfigLoop();

bool wifiIsConnected();
bool wifiHasSavedCredentials();

String wifiCurrentSsid();
String wifiIpAddress();

// Save/forget WiFi credentials (NVS persisted)
bool wifiSaveCredentials(const String& ssid, const String& password);
void wifiForgetCredentials();

#endif // WIFI_CONFIG_H
