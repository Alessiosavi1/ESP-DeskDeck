// Keep the Arduino IDE sketch as the single firmware entry point.
#include <Arduino.h>
// Expose bundled libraries to the PlatformIO dependency scanner.
#include <WiFi.h>
#include <WebServer.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <ESPmDNS.h>
#include <ArduinoOTA.h>
#include "../ESP32_Meteo_C3_IP_Version9/ESP32_Meteo_C3_IP_Version9.ino"
