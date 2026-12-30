/*
  Test des 15 LED de l'écran rond avec une bibliothèque standard, comme sur un ESP32 D1 mini.
  Les LED passent du rouge au vert, puis au bleu, chaque seconde. L'écran reste noir, c'est normal.
  Fil de données (DIN) sur TXD. Écran branché par le port USB-C « USB » seulement, pas par « UART ».
  Reprendre ici les réglages du programme qui marche déjà.
*/
#define AVEC_FASTLED 0                    // 0 : Adafruit NeoPixel   1 : FastLED
#define BROCHE 43                         // TXD = 43
#define NB 15                             // nombre de LED

#if AVEC_FASTLED
#include <FastLED.h>
CRGB leds[NB];
void prepare() { FastLED.addLeds<WS2812B, BROCHE, GRB>(leds, NB); }
void couleur(uint8_t r, uint8_t v, uint8_t b) { fill_solid(leds, NB, CRGB(r, v, b)); FastLED.show(); }
#else
#include <Adafruit_NeoPixel.h>
Adafruit_NeoPixel ruban(NB, BROCHE, NEO_GRB + NEO_KHZ800);
void prepare() { ruban.begin(); }
void couleur(uint8_t r, uint8_t v, uint8_t b) { ruban.fill(ruban.Color(r, v, b)); ruban.show(); }
#endif

void setup() {
  Serial.begin(115200);
  prepare();
}

void loop() {                             // lumière faible : environ 50 mA en tout
  couleur(40, 0, 0); Serial.println("rouge"); delay(1000);
  couleur(0, 40, 0); Serial.println("vert"); delay(1000);
  couleur(0, 0, 40); Serial.println("bleu"); delay(1000);
}
