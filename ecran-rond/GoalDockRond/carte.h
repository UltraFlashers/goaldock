// Waveshare ESP32-S3-Touch-LCD-2.8C : écran rond ST7701 480x480, tactile GT911, rétroéclairage, carte SD.
// Pilote adapté de MeteoPlaneRadar, (c) 2026 Petr / chiptron.cz, licence MIT (voir LICENCE-pilote.txt).
#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <SD_MMC.h>
#include "driver/spi_master.h"
#include "driver/rmt_tx.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_rgb.h"

#define LCD_N      480
#define PIN_SDA    15
#define PIN_SCL    7
#define PIN_BL     6                     // rétroéclairage
#define PIN_CMD_CK 2                     // réglage de l'écran (SPI), partagé avec la carte SD
#define PIN_CMD_D  1
#define PIN_SD_D0  42
#define PIN_T_INT  16                    // tactile
#define PIN_LED    43                    // LED WS2812B : broche TXD du connecteur, active seulement avec le port USB-C « USB »
                                         // (avec le port « UART », la carte l'envoie ailleurs ; IO0 a un condensateur de 1 µF, trop lent)
#define LED_NB     15                    // nombre de LED ; 0 si pas de LED
#define LED_MA     400                   // courant maximum des LED (mA), pour rester sur un port USB
#define EXIO_ADDR  0x20                  // TCA9554 : sorties supplémentaires
#define EX_LCD_RST 1
#define EX_T_RST   2
#define EX_LCD_CS  3
#define EX_SD_D3   4
#define EX_BUZZER  8

// ---------- Sorties supplémentaires ----------
static uint8_t exOut = 0x7F;             // tout à 1, buzzer coupé
static bool exWrite(uint8_t reg, uint8_t v) {
  Wire.beginTransmission(EXIO_ADDR);
  Wire.write(reg); Wire.write(v);
  return Wire.endTransmission() == 0;
}
static void exSet(int pin, bool high) {
  if (high) exOut |= 1 << (pin - 1); else exOut &= ~(1 << (pin - 1));
  if (!exWrite(1, exOut)) { delay(2); exWrite(1, exOut); }
}

// ---------- Écran ----------
// commande, nombre de valeurs, valeurs... ; 0xFE, 0xFE = pause de 120 ms
static const uint8_t LCD_INIT[] = {
  0xFF, 5, 0x77, 0x01, 0x00, 0x00, 0x13,
  0xEF, 1, 0x08,
  0xFF, 5, 0x77, 0x01, 0x00, 0x00, 0x10,
  0xC0, 2, 0x3B, 0x00,
  0xC1, 2, 0x10, 0x0C,
  0xC2, 2, 0x07, 0x0A,
  0xC7, 1, 0x00,
  0xCC, 1, 0x10,
  0xCD, 1, 0x08,
  0xB0, 16, 0x05, 0x12, 0x98, 0x0E, 0x0F, 0x07, 0x07, 0x09, 0x09, 0x23, 0x05, 0x52, 0x0F, 0x67, 0x2C, 0x11,
  0xB1, 16, 0x0B, 0x11, 0x97, 0x0C, 0x12, 0x06, 0x06, 0x08, 0x08, 0x22, 0x03, 0x51, 0x11, 0x66, 0x2B, 0x0F,
  0xFF, 5, 0x77, 0x01, 0x00, 0x00, 0x11,
  0xB0, 1, 0x5D,
  0xB1, 1, 0x3E,
  0xB2, 1, 0x81,
  0xB3, 1, 0x80,
  0xB5, 1, 0x4E,
  0xB7, 1, 0x85,
  0xB8, 1, 0x20,
  0xC1, 1, 0x78,
  0xC2, 1, 0x78,
  0xD0, 1, 0x88,
  0xE0, 3, 0x00, 0x00, 0x02,
  0xE1, 11, 0x06, 0x30, 0x08, 0x30, 0x05, 0x30, 0x07, 0x30, 0x00, 0x33, 0x33,
  0xE2, 12, 0x11, 0x11, 0x33, 0x33, 0xF4, 0x00, 0x00, 0x00, 0xF4, 0x00, 0x00, 0x00,
  0xE3, 4, 0x00, 0x00, 0x11, 0x11,
  0xE4, 2, 0x44, 0x44,
  0xE5, 16, 0x0D, 0xF5, 0x30, 0xF0, 0x0F, 0xF7, 0x30, 0xF0, 0x09, 0xF1, 0x30, 0xF0, 0x0B, 0xF3, 0x30, 0xF0,
  0xE6, 4, 0x00, 0x00, 0x11, 0x11,
  0xE7, 2, 0x44, 0x44,
  0xE8, 16, 0x0C, 0xF4, 0x30, 0xF0, 0x0E, 0xF6, 0x30, 0xF0, 0x08, 0xF0, 0x30, 0xF0, 0x0A, 0xF2, 0x30, 0xF0,
  0xE9, 2, 0x36, 0x01,
  0xEB, 7, 0x00, 0x01, 0xE4, 0xE4, 0x44, 0x88, 0x40,
  0xED, 16, 0xFF, 0x10, 0xAF, 0x76, 0x54, 0x2B, 0xCF, 0xFF, 0xFF, 0xFC, 0xB2, 0x45, 0x67, 0xFA, 0x01, 0xFF,
  0xEF, 6, 0x08, 0x08, 0x08, 0x45, 0x3F, 0x54,
  0xFF, 5, 0x77, 0x01, 0x00, 0x00, 0x00,
  0x11, 0,
  0xFE, 0xFE,                              // pause
  0x3A, 1, 0x66,
  0x36, 1, 0x00,
  0x35, 1, 0x00,
  0x29, 0,
};
static esp_lcd_panel_handle_t panel = nullptr;
static SemaphoreHandle_t vsync = nullptr;
static volatile uint32_t vsyncUs = 0;    // moment du dernier retour en haut de l'écran
static uint16_t* ecranBuf[2] = {nullptr, nullptr};
static int ecranBack = 0;

static bool IRAM_ATTR onVsync(esp_lcd_panel_handle_t, const esp_lcd_rgb_panel_event_data_t*, void*) {
  BaseType_t hp = pdFALSE;
  vsyncUs = (uint32_t)esp_timer_get_time();
  xSemaphoreGiveFromISR(vsync, &hp);
  return hp == pdTRUE;
}

static void lcdSend(spi_device_handle_t dev, bool data, uint8_t v) {
  spi_transaction_t t = {};
  t.cmd = data ? 1 : 0;
  t.addr = v;
  spi_device_transmit(dev, &t);
}

bool ecranInit() {
  exSet(EX_LCD_RST, false); delay(10);
  exSet(EX_LCD_RST, true); delay(50);

  spi_bus_config_t bus = {};
  bus.mosi_io_num = PIN_CMD_D; bus.sclk_io_num = PIN_CMD_CK;
  bus.miso_io_num = bus.quadwp_io_num = bus.quadhd_io_num = -1;
  bus.max_transfer_sz = 64;
  spi_device_interface_config_t cfg = {};
  cfg.command_bits = 1; cfg.address_bits = 8; cfg.mode = 0;
  cfg.clock_speed_hz = 10 * 1000 * 1000;
  cfg.spics_io_num = -1; cfg.queue_size = 1;
  spi_device_handle_t dev;
  if (spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO) != ESP_OK || spi_bus_add_device(SPI2_HOST, &cfg, &dev) != ESP_OK) return false;
  exSet(EX_LCD_CS, false); delay(10);
  for (size_t i = 0; i < sizeof(LCD_INIT);) {
    uint8_t c = LCD_INIT[i++], n = LCD_INIT[i++];
    if (c == 0xFE && n == 0xFE) { delay(120); continue; }
    lcdSend(dev, false, c);
    while (n--) lcdSend(dev, true, LCD_INIT[i++]);
  }
  exSet(EX_LCD_CS, true); delay(10);
  spi_bus_remove_device(dev);            // les deux broches servent ensuite à la carte SD
  spi_bus_free(SPI2_HOST);

  esp_lcd_rgb_panel_config_t p = {};
  p.clk_src = LCD_CLK_SRC_DEFAULT;
  p.timings.pclk_hz = 8 * 1000 * 1000;   // volontairement bas : image stable même quand le Wi-Fi travaille
  p.timings.h_res = p.timings.v_res = LCD_N;
  p.timings.hsync_pulse_width = 8; p.timings.hsync_back_porch = 10; p.timings.hsync_front_porch = 50;
  p.timings.vsync_pulse_width = 2; p.timings.vsync_back_porch = 18; p.timings.vsync_front_porch = 8;
  p.data_width = 16; p.bits_per_pixel = 16;
  p.num_fbs = 1;                         // une seule image affichée : après un recalage, le pilote repart toujours de la première
  p.bounce_buffer_size_px = 0;           // sans tampon intermédiaire : après une écriture en flash, le recalage
                                         // remet vraiment l'image en place (avec tampon, elle restait décalée)
  p.psram_trans_align = 64;
  p.hsync_gpio_num = 38; p.vsync_gpio_num = 39; p.de_gpio_num = 40; p.pclk_gpio_num = 41; p.disp_gpio_num = -1;
  const int D[16] = {5, 45, 48, 47, 21, 14, 13, 12, 11, 10, 9, 46, 3, 8, 18, 17};   // B0-4, G0-5, R0-4
  for (int i = 0; i < 16; i++) p.data_gpio_nums[i] = D[i];
  p.flags.fb_in_psram = true;
  if (esp_lcd_new_rgb_panel(&p, &panel) != ESP_OK) return false;   // PSRAM pas réglée sur « OPI PSRAM » ?
  vsync = xSemaphoreCreateBinary();
  esp_lcd_rgb_panel_event_callbacks_t cb = {};
  cb.on_vsync = onVsync;
  esp_lcd_rgb_panel_register_event_callbacks(panel, &cb, nullptr);
  esp_lcd_panel_reset(panel);
  esp_lcd_panel_init(panel);
  // On dessine dans une image cachée, recopiée dans l'image affichée juste après le retour en haut de l'écran
  ecranBuf[0] = ecranBuf[1] = (uint16_t*)heap_caps_aligned_alloc(64, LCD_N * LCD_N * 2, MALLOC_CAP_SPIRAM);
  ecranBack = 0;
  return ecranBuf[0] != nullptr;
}

// Montre les lignes y0 à y1 de l'image qui vient d'être dessinée ; on redessine ensuite dans la même image cachée.
// La recopie se fait par bandes, chacune juste après que l'écran l'a lue : l'écran et la recopie ne se gênent
// jamais au même endroit, et la mémoire n'est pas accaparée (sinon de petites lignes apparaissent en haut).
uint16_t* ecranMontre(int y0 = 0, int y1 = LCD_N) {
  const int BANDE = 16, LIGNE_US = 69;                             // une ligne : 548 points à 8 MHz
  xSemaphoreTake(vsync, 0);
  xSemaphoreTake(vsync, pdMS_TO_TICKS(100));                       // attend le retour en haut de l'écran
  uint32_t t0 = micros();
  for (int y = y0; y < y1; y += BANDE) {
    int fin = min(y + BANDE, y1);
    int32_t reste = (20 + fin + 8) * LIGNE_US - (int32_t)(micros() - t0);   // 20 lignes de marge en haut, 8 de sécurité
    if (reste > 1500) delay(reste / 1000);
    while ((int32_t)(micros() - t0) < (20 + fin + 8) * LIGNE_US) {}
    esp_lcd_panel_draw_bitmap(panel, 0, y, LCD_N, fin, ecranBuf[0] + y * LCD_N);
  }
  return ecranBuf[0];
}

// Remet l'envoi de l'image à zéro, juste au début d'une image : corrige un glissement sans qu'on le voie.
// Avec le Wi-Fi, la mémoire peut prendre un instant de retard et l'image se décaler pour de bon.
void ecranRecale() {
  esp_err_t e = esp_lcd_rgb_panel_restart(panel);   // fait au prochain retour d'image, par le pilote
  static bool dit = false;
  if (e != ESP_OK && !dit) { dit = true; Serial.printf("Recalage de l'écran impossible : %s\n", esp_err_to_name(e)); }
}

// Vrai juste après le retour en haut : il reste environ 1 ms avant que l'écran relise la mémoire.
// Une image dure 34,8 ms ; si le retour est tout proche, on l'attend (3 ms au plus).
bool ecranPause() {
  auto age = [] { return (uint32_t)esp_timer_get_time() - vsyncUs; };
  if (age() > 32000 && age() < 40000) { xSemaphoreTake(vsync, 0); xSemaphoreTake(vsync, pdMS_TO_TICKS(4)); }
  return age() < 500;
}

void ecranLumiere(int pc) { ledcWrite(PIN_BL, constrain(pc, 0, 100) * 1023 / 100); }

// ---------- Tactile ----------
static uint8_t tAddr = 0;
static bool tRead(uint8_t ad, uint16_t reg, uint8_t* b, int n) {
  Wire.beginTransmission(ad);
  Wire.write(reg >> 8); Wire.write(reg & 255);
  if (Wire.endTransmission(false) != 0 || (int)Wire.requestFrom((int)ad, n) != n) return false;
  for (int i = 0; i < n; i++) b[i] = Wire.read();
  return true;
}

bool tactileInit() {
  pinMode(PIN_T_INT, OUTPUT);            // INT à 0 pendant le démarrage : choisit l'adresse 0x5D
  digitalWrite(PIN_T_INT, LOW); delay(10);
  exSet(EX_T_RST, false); delay(10);
  exSet(EX_T_RST, true); delay(200);
  pinMode(PIN_T_INT, INPUT_PULLUP); delay(50);
  uint8_t id[4];
  for (uint8_t ad : {0x5D, 0x14}) if (tRead(ad, 0x8140, id, 4)) { tAddr = ad; return true; }
  return false;                          // carte sans tactile : tout marche, sauf le doigt
}

// 1 : doigt posé (x, y), 0 : doigt levé, -1 : rien de nouveau
int tactileLit(int& x, int& y) {
  uint8_t st, b[4];
  if (!tAddr || !tRead(tAddr, 0x814E, &st, 1) || !(st & 0x80)) return -1;
  int n = st & 15;
  bool ok = n >= 1 && n <= 5 && tRead(tAddr, 0x8150, b, 4);
  Wire.beginTransmission(tAddr);         // rend la main au tactile
  Wire.write(0x81); Wire.write(0x4E); Wire.write(0);
  Wire.endTransmission();
  if (n == 0) return 0;
  if (!ok) return -1;
  x = b[0] | b[1] << 8; y = b[2] | b[3] << 8;
  return x < LCD_N && y < LCD_N ? 1 : -1;
}

// ---------- LED WS2812B ----------
// Toutes les données partent d'un seul bloc, par DMA. Sans DMA, la mémoire d'envoi ne contient que 2 LED (48 bits) :
// l'écran retarde parfois la suite, et les LED suivantes ne reçoivent rien.
static rmt_channel_handle_t ledCanal = nullptr;
static rmt_encoder_handle_t ledCodeur = nullptr;
static uint8_t ledOctets[LED_NB * 3 + 1];                          // vert, rouge, bleu

bool ledInit() {
  rmt_tx_channel_config_t c = {};
  c.gpio_num = (gpio_num_t)PIN_LED;
  c.clk_src = RMT_CLK_SRC_DEFAULT;
  c.resolution_hz = 10 * 1000 * 1000;                              // un pas = 0,1 µs
  c.mem_block_symbols = max(1024, LED_NB * 48);                    // deux moitiés : tout tient dans la première
  c.trans_queue_depth = 1;
  c.flags.with_dma = true;
  rmt_bytes_encoder_config_t e = {};
  e.bit0.level0 = 1; e.bit0.duration0 = 3; e.bit0.level1 = 0; e.bit0.duration1 = 9;
  e.bit1.level0 = 1; e.bit1.duration0 = 8; e.bit1.level1 = 0; e.bit1.duration1 = 4;
  e.flags.msb_first = 1;
  esp_err_t r = rmt_new_tx_channel(&c, &ledCanal);
  if (r == ESP_OK) r = rmt_new_bytes_encoder(&e, &ledCodeur);
  if (r == ESP_OK) r = rmt_enable(ledCanal);
  if (r != ESP_OK) { ledCanal = nullptr; Serial.printf("LED non démarrées : %s\n", esp_err_to_name(r)); }
  return r == ESP_OK;
}

void ledCouleur(int i, uint32_t c) { ledOctets[i * 3] = c >> 8; ledOctets[i * 3 + 1] = c >> 16; ledOctets[i * 3 + 2] = c; }

bool ledPret() { return ledCanal && rmt_tx_wait_all_done(ledCanal, 0) == ESP_OK; }   // envoi précédent terminé

void ledEnvoie() {
  rmt_transmit_config_t t = {};                                    // une fois, puis la ligne reste à 0
  if (ledCanal) rmt_transmit(ledCanal, ledCodeur, ledOctets, LED_NB * 3, &t);
}

// ---------- Démarrage ----------
bool sdInit() {                          // carte SD facultative, pour ses propres écussons
  exSet(EX_SD_D3, true); delay(10);
  SD_MMC.setPins(PIN_CMD_CK, PIN_CMD_D, PIN_SD_D0);
  return SD_MMC.begin("/sdcard", true);
}

bool carteInit() {
  Wire.begin(PIN_SDA, PIN_SCL, 400000);
  exWrite(1, exOut);                     // valeurs d'abord, puis sorties : le buzzer reste muet
  exWrite(3, 0x00);
  ledcAttach(PIN_BL, 20000, 10);
  ecranLumiere(0);
  bool ok = ecranInit();
  tactileInit();
  return ok;
}
