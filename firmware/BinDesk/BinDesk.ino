// Bin Desk v1.0 • LCDWIKI ES3C40P (ESP32-S3 N16R8), Arduino-ESP32 3.2.0
#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>
#include <Preferences.h>
#include <FS.h>
#include <SPIFFS.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <ESP_I2S.h>
#include <qrcode.h>
#include <esp_timer.h>
#include <esp_random.h>
#include <time.h>
#include <sys/time.h>
#include "Panel.h"
#include "Screen.h"
#include "Sound.h"
#include "Portal.h"
#include "Weather.h"
#include "Voice.h"
#include "App.h"

void setup(){Desk::begin();}
void loop(){Desk::tick();}
