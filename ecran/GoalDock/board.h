// Brochage de la carte. Pour un autre écran, c'est le premier fichier à adapter.
#pragma once

// Brochage Waveshare ESP32-C6-LCD-1.47
#define LCD_MOSI 6
#define LCD_SCLK 7
#define LCD_CS   14
#define LCD_DC   15
#define LCD_RST  21
#define LCD_BL   22
#define RGB_PIN  8                       // LED RGB embarquée
#define SD_CS    4                       // lecteur micro SD (bus SPI partagé avec l'écran)
#define SD_MISO  5                       // -> vérifier sur le wiki Waveshare de votre carte

#define RING_PIN   1                     // anneau WS2812B (GPIO libre ; PAS le 4 = SD_CS) — RING_COUNT 0 si pas d'anneau
#define RING_COUNT 16
