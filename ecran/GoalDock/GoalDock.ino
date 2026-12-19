/*
  GoalDock — écran de match et de rang pour Rocket League
  Waveshare ESP32-C6-LCD-1.47 (ST7789 172x320)
  ---------------------------------------------------------------
  - Affiche pseudo, mode, rang, division, MMR, stats
  - Icônes de rang lues sur la carte SD, dossier /icons :
      Bronze1.png ... Bronze3.png, Silver1-3, Gold1-3, Platinum1-3, Diamond1-3,
      Champion1-3, Grand_champion1-3, Supersonic_legend.png
  - Image de démarrage (optionnelle) : /boot.png à la racine de la carte SD, n'importe quelle taille
    (remplit tout l'écran, recadrée automatiquement au centre)
    (jusqu’à 512 px de large, réduites automatiquement) — sinon emblème dessiné
  - Page web pour tout modifier : http://rocket.local  (ou l'IP affichée en bas de l'écran)
  - Valeurs sauvegardées en flash (restent après coupure)
  - LED RGB de la carte + anneau WS2812B optionnel à la couleur du rang
  - Animation arc-en-ciel quand le rang monte
  - Match en direct (envoyé par l'application RL Bridge du PC de jeu) : GET /event?...
      type=live&b=2&o=1&t=187&ot=0&me=0     score bleu/orange, secondes, prolongation, mon équipe
      type=goal&mine=1&team=0&name=X&speed=96&assist=Y&self=1
      type=win | type=loss | type=end       fin de match, puis retour au rang
  - Historique : 100 derniers matchs en flash + totaux par mode ; GET /hist (JSON), /hist.csv (tableur)
  - API : GET /api (JSON)  |  GET /save?rank=4&tier=3&div=1&mmr=1180 (pour Home Assistant)

  Bibliothèques (Gestionnaire de bibliothèques Arduino) :
    - GFX Library for Arduino (moononournation)  "Arduino_GFX"
    - Adafruit NeoPixel (>= 1.12)
    - PNGdec (Larry Bank)
    - Adafruit GFX Library (pour les polices FreeSans)
  Carte : core ESP32 Arduino 3.3.x (pas 4.x : Arduino_GFX ne compile pas avec)  ->  "ESP32C6 Dev Module", USB CDC On Boot: Enabled
          Partition : "Default 4MB with spiffs" suffit (plus d'icônes dans le firmware)
*/

#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <SPI.h>
#include <SD.h>
#include <PNGdec.h>                      // bibliothèque "PNGdec" (Larry Bank)
#include <Arduino_GFX_Library.h>
#include <Adafruit_GFX.h>                // pour que l'IDE trouve les polices
#include <Fonts/FreeSansBold9pt7b.h>     // polices de la bibliothèque "Adafruit GFX Library"
#include <Fonts/FreeSans9pt7b.h>
#include <Adafruit_NeoPixel.h>
#include "board.h"                       // brochage de la carte
#include "web_assets.h"                  // site web compressé

#define VERSION "1.0.0"

// ====== Wi-Fi ======
// Rien à modifier : au premier démarrage, l'écran crée le réseau « GoalDock » et on choisit
// le Wi-Fi depuis le téléphone. Facultatif : un fichier secret.h (voir secret.example.h).
#if __has_include("secret.h")
#include "secret.h"
#endif
#ifndef WIFI_SSID
#define WIFI_SSID ""
#endif
#ifndef WIFI_PASS
#define WIFI_PASS ""
#endif
#ifndef AP_PASS
#define AP_PASS "goaldock"               // mot de passe du réseau de réglage (8 caractères minimum)
#endif
const char* AP_SSID = "GoalDock";
// ========================

// Bus SPI matériel partagé écran + carte SD
Arduino_DataBus *bus = new Arduino_HWSPI(LCD_DC, LCD_CS, LCD_SCLK, LCD_MOSI, SD_MISO, &SPI, true);
Arduino_GFX *gfx = new Arduino_ST7789(bus, LCD_RST, 0 /*rotation*/, true /*IPS*/,
                                      172, 320, 34, 0, 34, 0);

Adafruit_NeoPixel ring(RING_COUNT, RING_PIN, NEO_GRB + NEO_KHZ800);
WebServer server(80);
Preferences prefs;

// Types déclarés avant la première fonction (l'IDE Arduino place ses prototypes juste avant celle-ci)
struct Match {                            // 20 octets, enregistré tel quel en flash
  uint32_t ts;                            // heure locale du PC (secondes)
  uint8_t mode, us, them, flags;          // flags : 1 victoire, 2 prolongation, 4 classé, 8 équipe orange
  uint8_t g, a, sv, sh;                   // mes buts, passes, arrêts, tirs
  uint16_t pts, top;                      // mes points, ma frappe la plus rapide (km/h)
  uint16_t tg, spare;                     // mon but le plus rapide (km/h)
};
struct Record { uint16_t v, spare; uint32_t ts; };   // vitesse en km/h et date
struct Totals { uint32_t n, w, gf, ga, g, a, sv, sh; };

// ---------- Données ----------
const char* RANKS[] = {"BRONZE", "SILVER", "GOLD", "PLATINUM", "DIAMOND",
                       "CHAMPION", "GRAND CHAMPION", "SUPERSONIC LEGEND"};
const uint8_t RANK_RGB[][3] = {
  {205, 127, 50}, {190, 195, 210}, {255, 200, 40}, {70, 220, 220},
  {40, 130, 255}, {170, 70, 255}, {255, 40, 70}, {255, 255, 255}};
const int NRANKS = 8;

const char* MODES[] = {"1v1 Duel", "2v2 Doubles", "3v3 Standard", "Hoops",
                       "Rumble", "Dropshot", "Snow Day", "Heatseeker"};
const int NMODES = 8;

struct Data {
  String pseudo = "Joueur";
  int mode = 1;        // 2v2
  int rank = 0;        // Bronze
  int tier = 1;        // I
  int div  = 1;        // Division I
  int mmr  = 0;
  int bright = 80;     // luminosité écran (%)
  int ledBright = 60;  // luminosité LED (%)
} d;

// Rang par mode de jeu (d.rank/tier/div/mmr = copie de travail du mode affiché d.mode)
// Valeurs de départ, à régler ensuite sur le site
int mR[8] = {0, 0, 0, 0, 0, 0, 0, 0};          // rang
int mT[8] = {1, 1, 1, 1, 1, 1, 1, 1};          // tier
int mD[8] = {1, 1, 1, 1, 1, 1, 1, 1};          // division
int mM[8] = {0, 0, 0, 0, 0, 0, 0, 0};          // MMR
bool mShow[8] = {true, true, true, false, false, false, false, false};  // modes affichés à l'écran
int rotSec = 8;                                // changement de page (secondes)
unsigned long lastRot = 0;

void loadMode(int i) {                          // le mode i devient le mode affiché / modifié
  i = constrain(i, 0, 7);
  d.mode = i; d.rank = mR[i]; d.tier = mT[i]; d.div = mD[i]; d.mmr = mM[i];
}
void storeMode() {                              // recopie la copie de travail dans le mode d.mode
  mR[d.mode] = d.rank; mT[d.mode] = d.tier; mD[d.mode] = d.div; mM[d.mode] = d.mmr;
}

unsigned long rankUpUntil = 0;

// Effets de match (envoyés par RL Bridge via /event) : 1 but pour moi, 2 but adverse, 3 victoire, 4 défaite
unsigned long fxUntil = 0;
int fxType = 0;
uint8_t fxR = 0, fxG = 0, fxB = 0;
String ipText;

// ---------- Match en direct ----------
#define V_RANK 0                          // rang (écran normal)
#define V_LIVE 1                          // score + chrono
#define V_GOAL 2                          // but marqué
#define V_END  3                          // victoire / défaite
#define V_POP  4                          // poteau, arrêt, démolition
#define LIVE_TIMEOUT 20000UL              // sans nouvelles du PC pendant 20 s -> retour au rang
int view = V_RANK;
bool liveOn = false, liveDirty = false, viewRedraw = false;
unsigned long liveLast = 0, goalUntil = 0, endUntil = 0, popUntil = 0;
int popType = 0, popN = 0, popSpeed = 0;  // 1 poteau, 2 arrêt, 3 démolition
String popName;
int popGoal = -1, popX = 0, popZ = 0;     // but touché (-1 : inconnu), position en % vue par le tireur
bool popBar = false;                      // barre transversale plutôt que poteau
int scB = 0, scO = 0, gameT = 300, myTeam = -1;   // myTeam : 0 bleu, 1 orange, -1 inconnu
bool overtime = false;
String goalName, goalAssist;
int goalSpeed = 0, goalTeam = 0;
int goalId = 0;                           // augmente à chaque but (le site surveille ce numéro)
bool goalMine = false, goalSelf = false, endWin = false;

// ---------- Historique des matchs ----------
#define HIST_MAX 100
#define NTOT 9                            // 8 modes + « autre »
Match hist[HIST_MAX];                     // du plus ancien au plus récent
int histN = 0;
int histRev = 1, cfgRev = 1;              // augmentent à chaque changement (pour le site)
Totals tot[NTOT];
Record recHit = {}, recGoal = {};         // records, gardés même quand le match sort de la liste

// Pages de l'écran : 0-7 = rang du mode, 8-10 = stats 1v1/2v2/3v3, 11 = 5 derniers matchs
#define P_STATS 8
#define P_LAST5 11
#define NPAGES  12
int pageNo = 0;
bool pShow[4] = {true, true, true, true};  // pages 8 à 11 affichées à l'écran

void addTotals(const Match& m, int k) {   // k = 1 ajoute, -1 retire
  Totals& t = tot[min((int)m.mode, NTOT - 1)];
  t.n += k; t.w += (m.flags & 1) ? k : 0;
  t.gf += k * m.us; t.ga += k * m.them;
  t.g += k * m.g; t.a += k * m.a; t.sv += k * m.sv; t.sh += k * m.sh;
}

void saveHist() {
  histRev++;
  Preferences p;
  p.begin("rlhist", false);
  p.putBytes("tot", tot, sizeof(tot));
  p.putBytes("rh", &recHit, sizeof(Record));
  p.putBytes("rg", &recGoal, sizeof(Record));
  if (histN) p.putBytes("m", hist, histN * sizeof(Match));
  else p.remove("m");
  p.end();
}

void loadHist() {
  Preferences p;
  p.begin("rlhist", false);               // false : crée l'espace au premier démarrage
  if (p.getBytesLength("tot") == sizeof(tot)) p.getBytes("tot", tot, sizeof(tot));
  if (p.getBytesLength("rh") == sizeof(Record)) p.getBytes("rh", &recHit, sizeof(Record));
  if (p.getBytesLength("rg") == sizeof(Record)) p.getBytes("rg", &recGoal, sizeof(Record));
  size_t len = p.getBytesLength("m");
  if (len && len <= sizeof(hist) && len % sizeof(Match) == 0) {
    p.getBytes("m", hist, len);
    histN = len / sizeof(Match);
  }
  p.end();
}

void addRecords(const Match& m) {
  if (m.top > recHit.v) { recHit.v = m.top; recHit.ts = m.ts; }
  if (m.tg > recGoal.v) { recGoal.v = m.tg; recGoal.ts = m.ts; }
}

void addMatch(const Match& m) {
  for (int i = 0; i < histN; i++)
    if (hist[i].ts == m.ts) return;       // déjà reçu
  if (histN == HIST_MAX) {                // plein : le plus ancien sort (les totaux le gardent)
    memmove(hist, hist + 1, (HIST_MAX - 1) * sizeof(Match));
    histN--;
  }
  hist[histN++] = m;
  addTotals(m, 1);
  addRecords(m);
  saveHist();
}

int streakOf(int mode) {                  // +3 = 3 victoires de suite, -2 = 2 défaites
  int s = 0;
  for (int i = histN - 1; i >= 0; i--) {
    if (hist[i].mode != mode) continue;
    bool w = hist[i].flags & 1;
    if (s == 0) s = w ? 1 : -1;
    else if (w == (s > 0)) s += w ? 1 : -1;
    else break;
  }
  return s;
}

// Date lisible depuis les secondes : full ? "18/12/2026 20:31" : "18/12 20:31"
String dateText(uint32_t ts, bool full) {
  long z = ts / 86400L + 719468L;
  long era = z / 146097L, doe = z - era * 146097L;
  long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  long doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
  int dd = doy - (153 * mp + 2) / 5 + 1, mm = mp < 10 ? mp + 3 : mp - 9;
  int yy = yoe + era * 400 + (mm <= 2 ? 1 : 0), mn = (ts % 86400UL) / 60;
  char b[40];
  if (full) snprintf(b, sizeof(b), "%02d/%02d/%04d %02d:%02d", dd, mm, yy, mn / 60, mn % 60);
  else snprintf(b, sizeof(b), "%02d/%02d %02d:%02d", dd, mm, mn / 60, mn % 60);
  return String(b);
}

// ---------- Utilitaires ----------
const char* roman(int n) {
  static const char* R[] = {"", "I", "II", "III", "IV"};
  return (n >= 1 && n <= 4) ? R[n] : "";
}

uint16_t to565(uint8_t r, uint8_t g, uint8_t b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

uint16_t rankColor(int div = 1) {
  const uint8_t* c = RANK_RGB[d.rank];
  return to565(c[0] / div, c[1] / div, c[2] / div);
}

// Centre un texte ; réduit la taille si trop large
void centerText(const String& s, int y, uint8_t size, uint16_t color) {
  while (size > 1 && (int)s.length() * 6 * size > 168) size--;
  gfx->setTextSize(size);
  gfx->setTextColor(color);
  int w = s.length() * 6 * size;
  gfx->setCursor((172 - w) / 2, y);
  gfx->print(s);
}

// Texte centré avec une police lisse (baseline = ligne de base du texte)
void centerFont(const String& s, int baseline, const GFXfont* f, uint16_t color) {
  gfx->setFont(f);
  gfx->setTextSize(1);
  gfx->setTextColor(color);
  int16_t x1, y1; uint16_t w, h;
  gfx->getTextBounds(s.c_str(), 0, baseline, &x1, &y1, &w, &h);
  gfx->setCursor((172 - (int)w) / 2 - x1, baseline);
  gfx->print(s);
  gfx->setFont((const GFXfont*)NULL);     // retour à la police de base
}

void applyBrightness() {
  ledcWrite(LCD_BL, map(d.bright, 0, 100, 0, 255));
  if (RING_COUNT) ring.setBrightness(map(d.ledBright, 0, 100, 0, 255));
}

void loadData() {
  prefs.begin("rlrank", true);
  d.pseudo = prefs.getString("pseudo", d.pseudo);
  d.mode   = prefs.getInt("mode", d.mode);
  d.rank   = prefs.getInt("rank", d.rank);
  d.tier   = prefs.getInt("tier", d.tier);
  d.div    = prefs.getInt("div", d.div);
  d.mmr    = prefs.getInt("mmr", d.mmr);
  d.bright = prefs.getInt("bright", d.bright);
  d.ledBright = prefs.getInt("ledb", d.ledBright);
  rotSec   = prefs.getInt("rot", rotSec);
  bool perMode = prefs.isKey("r0");
  for (int i = 0; i < 8; i++) {
    String n = String(i);
    mR[i] = prefs.getInt(("r" + n).c_str(), mR[i]);
    mT[i] = prefs.getInt(("t" + n).c_str(), mT[i]);
    mD[i] = prefs.getInt(("v" + n).c_str(), mD[i]);
    mM[i] = prefs.getInt(("m" + n).c_str(), mM[i]);
    mShow[i] = prefs.getBool(("s" + n).c_str(), mShow[i]);
  }
  for (int i = 0; i < 4; i++) pShow[i] = prefs.getBool(("p" + String(i)).c_str(), pShow[i]);
  prefs.end();
  // Ancienne version (un seul rang) : on le range dans le mode qui était choisi
  if (!perMode) { mR[d.mode] = d.rank; mT[d.mode] = d.tier; mD[d.mode] = d.div; mM[d.mode] = d.mmr; }
  loadMode(d.mode);
  pageNo = d.mode;
}

void saveData() {
  cfgRev++;
  prefs.begin("rlrank", false);
  prefs.putString("pseudo", d.pseudo);
  prefs.putInt("mode", d.mode);
  prefs.putInt("rank", d.rank);
  prefs.putInt("tier", d.tier);
  prefs.putInt("div", d.div);
  prefs.putInt("mmr", d.mmr);
  prefs.putInt("bright", d.bright);
  prefs.putInt("ledb", d.ledBright);
  prefs.putInt("rot", rotSec);
  storeMode();
  for (int i = 0; i < 8; i++) {
    String n = String(i);
    prefs.putInt(("r" + n).c_str(), mR[i]);
    prefs.putInt(("t" + n).c_str(), mT[i]);
    prefs.putInt(("v" + n).c_str(), mD[i]);
    prefs.putInt(("m" + n).c_str(), mM[i]);
    prefs.putBool(("s" + n).c_str(), mShow[i]);
  }
  for (int i = 0; i < 4; i++) prefs.putBool(("p" + String(i)).c_str(), pShow[i]);
  prefs.end();
}

// ---------- Affichage ----------
// Emblème original (gemme) + barres = tier
void drawEmblem(int cx, int cy) {
  uint16_t c = rankColor(), dk = rankColor(3);
  // gemme extérieure
  gfx->fillTriangle(cx - 40, cy - 40, cx + 40, cy - 40, cx + 60, cy - 15, c);
  gfx->fillTriangle(cx - 40, cy - 40, cx + 60, cy - 15, cx - 60, cy - 15, c);
  gfx->fillTriangle(cx - 60, cy - 15, cx + 60, cy - 15, cx, cy + 50, c);
  // gemme intérieure
  gfx->fillTriangle(cx - 26, cy - 28, cx + 26, cy - 28, cx + 40, cy - 10, dk);
  gfx->fillTriangle(cx - 26, cy - 28, cx + 40, cy - 10, cx - 40, cy - 10, dk);
  gfx->fillTriangle(cx - 40, cy - 10, cx + 40, cy - 10, cx, cy + 32, dk);
  // barres de tier
  int n = (d.rank == 7) ? 3 : d.tier;
  int total = n * 8 + (n - 1) * 6;
  int x0 = cx - total / 2;
  for (int i = 0; i < n; i++)
    gfx->fillRect(x0 + i * 14, cy - 20, 8, 28, c);
}

// ---------- Icônes PNG sur carte SD : /icons/<rang>_<tier>.png ----------
bool sdOk = false;
extern bool setupMode;                    // défini plus bas, avec le Wi-Fi
PNG png;
File pngFile;
#define ICON_SIZE 140                     // taille max de l'icône à l'écran (px)
#define ICON_CY   124                     // centre vertical de l'icône
uint16_t pngFull[1024];                   // ligne source décodée (jusqu'à 1024 px)
uint16_t* pngBuf = nullptr;               // image pré-réduite en RAM avant redimensionnement
int pngW = 0, pngK = 1, pngBW = 0, pngBH = 0;
bool pngKey = true;                       // remplacer le fond uni (icônes) ou non (image de démarrage)
uint16_t accR[512], accG[512], accB[512]; // cumul pour la pré-réduction

// Noms des fichiers sur la carte SD : /icons/Bronze1.png ... /icons/Supersonic_legend.png
const char* SD_NAMES[] = {"Bronze", "Silver", "Gold", "Platinum", "Diamond",
                          "Champion", "Grand_champion", "Supersonic_legend"};

void* pngOpen(const char* fn, int32_t* size) {
  pngFile = SD.open(fn, FILE_READ);
  if (!pngFile) return nullptr;
  *size = pngFile.size();
  return &pngFile;
}
void pngClose(void*) { if (pngFile) pngFile.close(); }
int32_t pngRead(PNGFILE*, uint8_t* buf, int32_t len) { return pngFile ? pngFile.read(buf, len) : 0; }
int32_t pngSeek(PNGFILE*, int32_t pos) { return (pngFile && pngFile.seek(pos)) ? pos : -1; }

int pngDraw(PNGDRAW* p) {
  // transparence mélangée avec le fond de l'écran (10,18,45)
  png.getLineAsRGB565(p, pngFull, PNG_RGB565_LITTLE_ENDIAN, 0x0A122D);

  // Fond non transparent (blanc, gris…) : la couleur du coin haut-gauche est
  // considérée comme fond et remplacée par le bleu de l'écran (avec tolérance).
  static uint16_t keyColor, bg565;
  if (p->y == 0) { keyColor = pngFull[0]; bg565 = to565(10, 18, 45); }
  if (pngKey && keyColor != bg565) {
    int kr = keyColor >> 11, kg = (keyColor >> 5) & 0x3F, kb = keyColor & 0x1F;
    for (int x = 0; x < p->iWidth; x++) {
      uint16_t c = pngFull[x];
      if (abs((c >> 11) - kr) <= 3 && abs(((c >> 5) & 0x3F) - kg) <= 6 && abs((c & 0x1F) - kb) <= 3)
        pngFull[x] = bg565;
    }
  }
  // Pré-réduction entière (pngK x pngK) pour les grandes images
  if (pngK == 1) {
    memcpy(pngBuf + p->y * pngBW, pngFull, pngBW * 2);
    return 1;
  }
  for (int x = 0; x < pngBW; x++)
    for (int j = 0; j < pngK; j++) {
      uint16_t c = pngFull[x * pngK + j];
      accR[x] += c >> 11; accG[x] += (c >> 5) & 0x3F; accB[x] += c & 0x1F;
    }
  if (p->y % pngK == pngK - 1) {
    int by = p->y / pngK, n = pngK * pngK;
    for (int x = 0; x < pngBW; x++) {
      if (by < pngBH)
        pngBuf[by * pngBW + x] = ((accR[x] / n) << 11) | ((accG[x] / n) << 5) | (accB[x] / n);
      accR[x] = accG[x] = accB[x] = 0;
    }
  }
  return 1;
}

// Affiche un PNG de la carte SD centré en (cx, cy), réduit pour tenir dans maxW x maxH
bool drawPngFile(const String& fn, int cx, int cy, int maxW, int maxH, bool key, bool cover = false);

// Chemin de l'icône d'un rang sur la carte SD ("" si absente)
String sdIconPath(int rank, int tier) {
  if (!sdOk) return "";
  String fn = (rank == 7) ? String("/icons/Supersonic_legend.png")
                          : "/icons/" + String(SD_NAMES[rank]) + String(tier) + ".png";
  if (!SD.exists(fn)) fn = "/icons/" + String(rank) + "_" + String(tier) + ".png";  // ancien nommage
  return SD.exists(fn) ? fn : "";
}

bool drawSdIcon(int rank, int tier) {
  String fn = sdIconPath(rank, tier);
  if (fn == "") return false;
  return drawPngFile(fn, 86, ICON_CY, ICON_SIZE, ICON_SIZE, true);
}

bool drawPngFile(const String& fn, int cx, int cy, int maxW, int maxH, bool key, bool cover) {
  if (!sdOk || !SD.exists(fn)) return false;
  pngKey = key;
  Serial.printf("[PNG] ouverture %s\n", fn.c_str()); Serial.flush();
  int rc = png.open(fn.c_str(), pngOpen, pngClose, pngRead, pngSeek, pngDraw);
  if (rc != PNG_SUCCESS) {
    if (pngFile) pngFile.close();                 // PNGdec ne ferme pas le fichier en cas d'échec
    if (rc == PNG_TOO_BIG)
      Serial.printf("%s : trop large pour PNGdec (max ~316 px de large en PNG transparent)\n", fn.c_str());
    else
      Serial.printf("%s : PNG illisible (erreur %d)\n", fn.c_str(), rc);
    return false;
  }
  int w = png.getWidth(), h = png.getHeight();
  Serial.printf("[PNG] %dx%d, bpp %d, type %d, heap libre %u\n", w, h, png.getBpp(), png.getPixelType(),
                ESP.getFreeHeap());
  Serial.flush();
  if (w > 1024) {
    Serial.printf("%s trop large (%dx%d), max 1024 px\n", fn.c_str(), w, h);
    png.close();
    return false;
  }
  pngK = 1;
  while ((long)(w / pngK) * (h / pngK) > 60000 || w / pngK > 512) pngK++;   // pré-réduction si grande image
  pngW = w; pngBW = w / pngK; pngBH = h / pngK;
  pngBuf = (uint16_t*)malloc(pngBW * pngBH * 2);
  if (!pngBuf) {
    Serial.printf("%s : pas assez de mémoire\n", fn.c_str());
    png.close();
    return false;
  }
  memset(accR, 0, sizeof(accR)); memset(accG, 0, sizeof(accG)); memset(accB, 0, sizeof(accB));
  Serial.printf("[PNG] décodage (pré-réduction /%d -> %dx%d)\n", pngK, pngBW, pngBH); Serial.flush();
  rc = png.decode(nullptr, 0);
  png.close();
  if (rc != PNG_SUCCESS) {
    Serial.printf("%s : erreur de décodage %d\n", fn.c_str(), rc);
    free(pngBuf); pngBuf = nullptr;
    return false;
  }
  Serial.printf("%s : %dx%d affichée (pré-réduction /%d)\n", fn.c_str(), w, h, pngK);
  w = pngBW; h = pngBH;

  // Redimensionnement (moyenne de zones)
  //  cover = false : l'image entière tient dans maxW x maxH (bandes si besoin)
  //  cover = true  : l'image remplit maxW x maxH, le surplus est recadré au centre
  float sc = cover ? max((float)maxW / w, (float)maxH / h) : min((float)maxW / w, (float)maxH / h);
  int ow = max(1, (int)(w * sc)), oh = max(1, (int)(h * sc));
  int cropX = max(0, (ow - maxW) / 2), cropY = max(0, (oh - maxH) / 2);
  int vw = min(ow, maxW), vh = min(oh, maxH);          // partie visible
  static uint16_t line[172];
  for (int vy = 0; vy < vh; vy++) {
    int oy = vy + cropY;
    int y0 = oy * h / oh, y1 = max(y0 + 1, (oy + 1) * h / oh);
    for (int vx = 0; vx < vw; vx++) {
      int ox = vx + cropX;
      int x0 = ox * w / ow, x1 = max(x0 + 1, (ox + 1) * w / ow);
      uint32_t r = 0, g = 0, b = 0, n = 0;
      for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
          uint16_t c = pngBuf[y * w + x];
          r += c >> 11; g += (c >> 5) & 0x3F; b += c & 0x1F; n++;
        }
      line[vx] = ((r / n) << 11) | ((g / n) << 5) | (b / n);
    }
    gfx->draw16bitRGBBitmap(cx - vw / 2, cy - vh / 2 + vy, line, vw, 1);
  }
  free(pngBuf);
  pngBuf = nullptr;
  return true;
}

// Priorité : 1) icône sur la carte SD  2) emblème dessiné
bool drawIcon() {
  int t = (d.rank == 7) ? 1 : d.tier;
  return drawSdIcon(d.rank, t);
}

// Page « statistiques » d'un mode (0 = 1v1, 1 = 2v2, 2 = 3v3)
void drawStats(int m) {
  const uint16_t BG = to565(10, 18, 45), GREY = to565(180, 200, 230), BLUE = to565(124, 200, 255);
  const uint16_t GREEN = to565(0, 220, 90), RED = to565(255, 70, 70);
  const Totals& t = tot[m];
  gfx->fillScreen(BG);
  gfx->drawRoundRect(1, 1, 170, 318, 20, BLUE);
  centerFont(MODES[m], 28, &FreeSansBold9pt7b, 0xFFFF);
  centerText("STATISTIQUES", 42, 1, BLUE);
  if (t.n == 0) {
    centerText("Aucun match", 140, 2, GREY);
    centerText("pour le moment", 164, 1, GREY);
    return;
  }
  int pc = (t.w * 100 + t.n / 2) / t.n;
  centerText(String(pc) + "%", 64, 5, pc >= 50 ? GREEN : RED);
  centerText("de victoires", 110, 1, GREY);
  gfx->fillRect(16, 126, 140, 8, RED);
  gfx->fillRect(16, 126, (int)(140L * t.w / t.n), 8, GREEN);
  centerText(String((int)t.w) + " V  " + String((int)(t.n - t.w)) + " D", 146, 2, 0xFFFF);
  auto row = [&](int y, const char* name, const String& v, uint16_t c) {
    gfx->setTextSize(1);
    gfx->setTextColor(GREY);
    gfx->setCursor(14, y + 4);
    gfx->print(name);
    gfx->setTextSize(2);
    gfx->setTextColor(c);
    gfx->setCursor(158 - (int)v.length() * 12, y);
    gfx->print(v);
  };
  auto avg = [&](uint32_t s) { char b[16]; snprintf(b, sizeof(b), "%.1f", (float)s / t.n); return String(b); };
  row(180, "Mes buts/match", avg(t.g), 0xFFFF);
  row(202, "Passes/match", avg(t.a), 0xFFFF);
  row(224, "Arrets/match", avg(t.sv), 0xFFFF);
  row(246, "Moyenne", avg(t.gf) + "-" + avg(t.ga), 0xFFFF);
  int s = streakOf(m);
  if (recHit.v) row(290, "Record km/h", String((int)recHit.v), to565(255, 200, 40));
  if (s) row(268, "Serie en cours", String(abs(s)) + (s > 0 ? " V" : " D"), s > 0 ? GREEN : RED);
}

// Page « 5 derniers matchs », tous modes confondus
void drawLast5() {
  const uint16_t BG = to565(10, 18, 45), GREY = to565(180, 200, 230), BLUE = to565(124, 200, 255);
  gfx->fillScreen(BG);
  gfx->drawRoundRect(1, 1, 170, 318, 20, BLUE);
  centerFont("5 derniers", 28, &FreeSansBold9pt7b, 0xFFFF);
  if (histN == 0) {
    centerText("Aucun match", 140, 2, GREY);
    centerText("pour le moment", 164, 1, GREY);
    return;
  }
  for (int i = 0; i < 5 && i < histN; i++) {
    const Match& m = hist[histN - 1 - i];
    int y = 42 + i * 53;
    bool w = m.flags & 1;
    uint16_t c = w ? to565(0, 220, 90) : to565(255, 70, 70), bg = to565(20, 32, 74);
    gfx->fillRoundRect(8, y, 156, 48, 8, bg);
    gfx->fillRoundRect(8, y, 7, 48, 3, c);
    String sc = String((int)m.us) + "-" + String((int)m.them);
    int sz = sc.length() > 4 ? 2 : 3;
    gfx->setTextSize(sz);
    gfx->setTextColor(c);
    gfx->setCursor(22, y + (sz == 3 ? 7 : 11));
    gfx->print(sc);
    gfx->setTextSize(1);
    gfx->setTextColor(0xFFFF);
    gfx->setCursor(22, y + 36);
    String l = dateText(m.ts, false);
    if (m.flags & 2) l += "  prol.";
    gfx->print(l);
    String r = m.mode < NMODES ? String(MODES[m.mode]) : String("Autre");
    if (m.mode < 3) r = r.substring(0, 3);
    gfx->setTextColor(BLUE);
    gfx->setCursor(158 - (int)r.length() * 6, y + 8);
    gfx->print(r);
    r = String((int)m.g) + (m.g > 1 ? " buts" : " but");
    gfx->setTextColor(GREY);
    gfx->setCursor(158 - (int)r.length() * 6, y + 21);
    gfx->print(r);
  }
}

void drawScreen() {
  if (setupMode || view != V_RANK) return;               // match en cours : le rang sera redessiné après
  if (pageNo == P_LAST5) { drawLast5(); return; }
  if (pageNo >= P_STATS) { drawStats(pageNo - P_STATS); return; }
  const uint16_t BG = to565(10, 18, 45);
  gfx->fillScreen(BG);
  gfx->drawRoundRect(1, 1, 170, 318, 20, rankColor());

  centerFont(d.pseudo, 24, &FreeSansBold9pt7b, 0xFFFF);                   // pseudo
  centerFont(MODES[d.mode], 47, &FreeSans9pt7b, to565(124, 200, 255));     // mode

  if (!drawIcon()) drawEmblem(86, ICON_CY);  // icône SD sinon emblème dessiné

  // Rang + tier sur une ligne, ou deux lignes si trop long (GRAND CHAMPION III, SSL)
  String rn = RANKS[d.rank];
  if (d.rank < 7) rn += String(" ") + roman(d.tier);
  if ((int)rn.length() * 12 <= 168) {
    centerText(rn, 200, 2, rankColor());
  } else {
    int sp = rn.lastIndexOf(' ');
    centerText(rn.substring(0, sp), 196, 2, rankColor());
    centerText(rn.substring(sp + 1), 214, 2, rankColor());
  }
  if (d.rank < 7)
    centerText(String("Division ") + roman(d.div), 238, 2, to565(180, 200, 230));
  if (d.mmr > 0) centerText(String(d.mmr) + " MMR", 260, 2, 0xFFFF);

  centerText(ipText, 304, 1, 0xFFFF);
}

// ---------- Écrans de match ----------
const uint8_t TEAM_DEF[2][3] = {{30, 130, 255}, {255, 120, 0}};
uint8_t teamRGB[2][3] = {{30, 130, 255}, {255, 120, 0}};   // couleurs du match en cours

uint16_t teamColor(int team, int div = 1) {
  const uint8_t* c = teamRGB[team == 1 ? 1 : 0];
  return to565(c[0] / div, c[1] / div, c[2] / div);
}

void defaultColors() { memcpy(teamRGB, TEAM_DEF, sizeof(teamRGB)); }

// "1873FF-C26418" : couleurs envoyées par le jeu, ravivées pour les LED. Renvoie true si elles changent.
bool setTeamColors(const String& s) {
  if (s.length() != 13 || s[6] != '-') return false;
  uint8_t n[2][3];
  for (int t = 0; t < 2; t++) {
    long v = strtol(s.substring(t * 7, t * 7 + 6).c_str(), nullptr, 16);
    int c[3] = {(int)(v >> 16) & 255, (int)(v >> 8) & 255, (int)v & 255};
    int mx = max(c[0], max(c[1], c[2]));
    for (int i = 0; i < 3; i++) n[t][i] = mx < 40 ? TEAM_DEF[t][i] : c[i] * 255 / mx;   // trop sombre : couleur par défaut
  }
  if (memcmp(n, teamRGB, sizeof(n)) == 0) return false;
  memcpy(teamRGB, n, sizeof(n));
  return true;
}

// Texte centré en x sur cx, avec fond (réécrit par-dessus l'ancien sans clignoter)
void textAt(const String& s, int cx, int y, uint8_t size, uint16_t color, uint16_t bg) {
  gfx->setTextSize(size);
  gfx->setTextColor(color, bg);
  gfx->setCursor(cx - (int)s.length() * 3 * size, y);
  gfx->print(s);
}

String clockText() {
  int t = max(0, gameT);
  char b[12];
  snprintf(b, sizeof(b), "%s%d:%02d", overtime ? "+" : "", t / 60, t % 60);
  return String(b);
}

// full = true : tout redessiner ; false : seulement ce qui a changé
void drawLive(bool full) {
  static int oB, oO; static bool oOt; static String oT;
  const uint16_t BG = to565(10, 18, 45);
  if (full) {
    gfx->fillScreen(BG);
    gfx->drawRoundRect(1, 1, 170, 318, 20, myTeam < 0 ? 0xFFFF : teamColor(myTeam));
    centerFont(d.pseudo, 28, &FreeSansBold9pt7b, 0xFFFF);
    centerText("EN MATCH", 44, 1, to565(124, 200, 255));
    for (int t = 0; t < 2; t++) {
      int x = t ? 89 : 9;
      gfx->fillRoundRect(x, 66, 74, 96, 10, teamColor(t, 3));
      if (t == myTeam) {
        gfx->drawRoundRect(x, 66, 74, 96, 10, 0xFFFF);
        gfx->drawRoundRect(x + 1, 67, 72, 94, 9, 0xFFFF);
      }
      textAt(t == myTeam ? "NOUS" : myTeam >= 0 ? "EUX" : (t ? "ORANGE" : "BLEU"), x + 37, 144, 1, 0xFFFF, teamColor(t, 3));
    }
    centerText(ipText, 304, 1, 0xFFFF);
  }
  for (int t = 0; t < 2; t++) {
    int sc = constrain(t ? scO : scB, 0, 99), old = t ? oO : oB, cx = t ? 126 : 46;
    if (!full && sc == old) continue;
    gfx->fillRect(cx - 34, 82, 68, 48, teamColor(t, 3));
    textAt(String(sc), cx, sc > 9 ? 86 : 82, sc > 9 ? 5 : 6, 0xFFFF, teamColor(t, 3));
  }
  String ct = clockText();
  if (full || ct != oT || overtime != oOt) {
    if (full || ct.length() != oT.length() || overtime != oOt) {
      gfx->fillRect(6, 190, 160, 80, BG);
      if (overtime) centerText("PROLONGATION", 250, 2, to565(255, 200, 40));
    }
    bool last = !overtime && gameT <= 30;             // 30 dernières secondes en rouge
    textAt(ct, 86, 196, ct.length() > 5 ? 4 : 5, last ? to565(255, 70, 70) : 0xFFFF, BG);
  }
  oB = constrain(scB, 0, 99); oO = constrain(scO, 0, 99); oT = ct; oOt = overtime;
}

void drawGoal() {
  uint16_t bg = teamColor(goalTeam, 4), c = teamColor(goalTeam);
  gfx->fillScreen(bg);
  gfx->drawRoundRect(1, 1, 170, 318, 20, c);
  gfx->drawRoundRect(2, 2, 168, 316, 19, c);
  centerText("BUT !", 40, 5, 0xFFFF);
  centerText(goalSelf ? "BIEN JOUE !" : (goalMine ? "POUR NOUS" : "ADVERSAIRE"), 92, 2, c);
  if (goalName.length()) centerFont(goalName, 148, &FreeSansBold9pt7b, 0xFFFF);
  if (goalAssist.length()) {
    centerText("passe de", 162, 1, to565(180, 200, 230));
    centerFont(goalAssist, 190, &FreeSans9pt7b, to565(180, 200, 230));
  }
  if (goalSpeed > 0) {
    centerText(String(goalSpeed), 216, 6, 0xFFFF);
    centerText("km/h", 272, 2, c);
  }
}

// Poteau, arrêt ou démolition : un dessin simple, un mot, un chiffre
void drawPop() {
  const uint16_t BG = to565(10, 18, 45), W = 0xFFFF;
  uint16_t c = popType == 1 ? W : popType == 2 ? to565(0, 230, 160) : to565(255, 70, 40);
  gfx->fillScreen(BG);
  gfx->drawRoundRect(1, 1, 170, 318, 20, c);
  gfx->drawRoundRect(2, 2, 168, 316, 19, c);
  if (popType == 1) {                                // un but vu de face, la balle sur la barre
    uint16_t k = popGoal < 0 ? W : teamColor(popGoal);   // couleur de l'équipe qui défend ce but
    uint16_t in = popGoal < 0 ? to565(30, 38, 66) : teamColor(popGoal, 6), net = to565(120, 132, 165);
    gfx->fillRoundRect(26, 70, 120, 110, 14, k);     // cadre aux coins arrondis
    gfx->fillRoundRect(33, 77, 106, 100, 8, in);     // intérieur sombre
    gfx->fillRect(20, 154, 132, 30, BG);             // sol
    const int L = 52, R = 120, T = 92, B = 142;      // fond du but, plus petit : effet de profondeur
    for (int i = 0; i <= 8; i++) {                   // fond et toit
      int xb = L + (R - L) * i / 8, xf = 36 + 100 * i / 8;
      gfx->drawLine(xb, T, xb, B, net);
      gfx->drawLine(xb, T, xf, 78, net);
    }
    for (int i = 0; i <= 5; i++) {                   // fond et côtés
      int yb = T + (B - T) * i / 5, yf = 80 + 73 * i / 5;
      gfx->drawLine(L, yb, R, yb, net);
      gfx->drawLine(L, yb, 33, yf, net);
      gfx->drawLine(R, yb, 138, yf, net);
    }
    gfx->drawLine(43, 85, 129, 85, net);             // milieu du toit et des côtés
    gfx->drawLine(43, 85, 43, 147, net);
    gfx->drawLine(129, 85, 129, 147, net);
    gfx->fillRect(14, 154, 144, 2, to565(70, 84, 120));
    int bx = 111, by = 54;                           // position inconnue : posée sur la barre
    if (popGoal >= 0) { bx = 86 + 56 * popX / 100; by = min(154 - 80 * popZ / 100, 138); }
    const uint16_t DK = to565(40, 48, 72);           // ballon : ombre, pentagone et coutures
    gfx->fillRoundRect(bx - 17, by - 17, 34, 34, 17, BG);
    gfx->fillRoundRect(bx - 15, by - 15, 30, 30, 15, to565(150, 160, 185));
    gfx->fillRoundRect(bx - 15, by - 15, 27, 27, 13, W);
    for (int i = 0; i < 5; i++) {
      float a = i * 1.2566f - 1.5708f, n = a + 1.2566f;
      gfx->fillTriangle(bx, by, bx + cos(a) * 6, by + sin(a) * 6, bx + cos(n) * 6, by + sin(n) * 6, DK);
      gfx->drawLine(bx + cos(a) * 6, by + sin(a) * 6, bx + cos(a) * 11, by + sin(a) * 11, DK);
      gfx->fillTriangle(bx + cos(a) * 10, by + sin(a) * 10, bx + cos(a + 0.3f) * 14, by + sin(a + 0.3f) * 14,
                        bx + cos(a - 0.3f) * 14, by + sin(a - 0.3f) * 14, DK);
    }
  } else if (popType == 2) {                         // un mur qui arrête la balle
    for (int y = 0; y < 4; y++)
      for (int x = 0; x < 2; x++) gfx->fillRect(92 + x * 28 - (y % 2) * 10, 50 + y * 25, 25, 21, c);
    gfx->fillRoundRect(44, 85, 30, 30, 15, W);
  } else {                                           // un éclat
    for (int k = 0; k < 2; k++)                      // grande étoile, puis une petite au centre
      for (int i = 0; i < 8; i++) {
        float a = i * 0.785f + k * 0.39f, r = k ? 30 : (i % 2 ? 46 : 62), w = k ? 12 : 24;
        gfx->fillTriangle(86 + cos(a) * r, 104 + sin(a) * r, 86 + cos(a + 0.6f) * w, 104 + sin(a + 0.6f) * w,
                          86 + cos(a - 0.6f) * w, 104 + sin(a - 0.6f) * w, k ? to565(255, 200, 40) : c);
        gfx->fillTriangle(86, 104, 86 + cos(a + 0.6f) * w, 104 + sin(a + 0.6f) * w,
                          86 + cos(a - 0.6f) * w, 104 + sin(a - 0.6f) * w, k ? to565(255, 200, 40) : c);
      }
  }
  centerText(popType == 1 ? (popBar ? "BARRE !" : "POTEAU !") : popType == 2 ? "ARRET !" : "BOUM !", 176, 3, c);
  if (popType == 1) {
    if (popName.length()) centerFont(popName, 226, &FreeSansBold9pt7b, W);
    if (popSpeed > 0) centerText(String(popSpeed) + " km/h", 244, 3, W);
  } else {
    centerText(String(popN), 216, 6, W);
    centerText(popType == 2 ? (popN > 1 ? "arrets" : "arret") : (popN > 1 ? "demolitions" : "demolition"), 274, 2, c);
  }
}

void drawEnd() {
  uint16_t c = endWin ? to565(0, 230, 90) : to565(255, 70, 70);
  gfx->fillScreen(to565(10, 18, 45));
  gfx->drawRoundRect(1, 1, 170, 318, 20, c);
  gfx->drawRoundRect(2, 2, 168, 316, 19, c);
  centerText(endWin ? "VICTOIRE" : "DEFAITE", 80, 3, c);
  textAt(String(scB), 46, 150, 6, teamColor(0), to565(10, 18, 45));
  textAt("-", 86, 162, 3, 0xFFFF, to565(10, 18, 45));
  textAt(String(scO), 126, 150, 6, teamColor(1), to565(10, 18, 45));
  centerFont(d.pseudo, 250, &FreeSansBold9pt7b, 0xFFFF);
}

// Choisit l'écran à montrer : but > fin de match > score en direct > rang
void updateView() {
  unsigned long now = millis();
  if (liveOn && now - liveLast > LIVE_TIMEOUT) liveOn = false;
  int want = now < goalUntil ? V_GOAL : now < endUntil ? V_END : liveOn && now < popUntil ? V_POP : liveOn ? V_LIVE : V_RANK;
  if (want != view || viewRedraw) {
    view = want;
    viewRedraw = liveDirty = false;
    if (view == V_GOAL) drawGoal();
    else if (view == V_END) drawEnd();
    else if (view == V_POP) drawPop();
    else if (view == V_LIVE) drawLive(true);
    else { defaultColors(); drawScreen(); lastRot = millis(); }
  } else if (view == V_LIVE && liveDirty) {
    liveDirty = false;
    drawLive(false);
  }
}

// ---------- LEDs ----------
void updateLeds() {
  static unsigned long last = 0;
  if (millis() - last < 20) return;
  last = millis();

  uint8_t r, g, b;
  if (millis() < rankUpUntil) {                      // montée de rang : arc-en-ciel
    uint16_t hue = (millis() * 40) & 0xFFFF;
    for (int i = 0; i < RING_COUNT; i++)
      ring.setPixelColor(i, ring.gamma32(ring.ColorHSV(hue + i * 65536L / RING_COUNT)));
    uint32_t c = ring.gamma32(ring.ColorHSV(hue));
    r = c >> 16; g = c >> 8; b = c;
  } else if (millis() < fxUntil) {                   // effets de match
    if (fxType == 1 || fxType == 3) {                // but pour moi / victoire : flash + chenillard
      bool on = (millis() / 90) % 2;
      int head = RING_COUNT ? (millis() / 35) % RING_COUNT : 0;
      for (int i = 0; i < RING_COUNT; i++)
        ring.setPixelColor(i, (on || i == head || i == (head + RING_COUNT / 2) % max(1, RING_COUNT))
                                  ? ring.Color(fxR, fxG, fxB) : 0);
      r = on ? fxR : 0; g = on ? fxG : 0; b = on ? fxB : 0;
    } else if (fxType >= 5) {                        // poteau : éclairs / arrêt : tour qui se remplit / démolition : crépitement
      int left = fxUntil - millis();
      bool on = fxType == 5 ? (millis() / 60) % 2 : true;
      int fill = RING_COUNT ? (900 - min(left, 900)) * RING_COUNT / 600 : 0;
      r = g = b = 0;
      for (int i = 0; i < RING_COUNT; i++) {
        bool lit = fxType == 5 ? on : fxType == 6 ? i <= fill : random(3) == 0;
        ring.setPixelColor(i, lit ? ring.Color(fxR, fxG, fxB) : 0);
      }
      if (fxType == 7 ? random(2) == 0 : on) { r = fxR; g = fxG; b = fxB; }
    } else {                                         // but adverse / défaite : pulsation lente
      float k = 0.15 + 0.85 * (0.5 + 0.5 * sin(millis() / 160.0));
      r = fxR * k; g = fxG * k; b = fxB * k;
      for (int i = 0; i < RING_COUNT; i++) ring.setPixelColor(i, ring.Color(r, g, b));
    }
  } else {                                           // respiration couleur du rang (ou de l'équipe)
    float k = 0.35 + 0.65 * (0.5 + 0.5 * sin(millis() / 900.0));
    if (liveOn && myTeam >= 0) {                     // en match : couleur de mon équipe
      const uint8_t* c = teamRGB[myTeam];
      r = c[0] * k; g = c[1] * k; b = c[2] * k;
    } else {
      r = RANK_RGB[d.rank][0] * k;
      g = RANK_RGB[d.rank][1] * k;
      b = RANK_RGB[d.rank][2] * k;
    }
    for (int i = 0; i < RING_COUNT; i++) ring.setPixelColor(i, ring.Color(r, g, b));
  }
  if (RING_COUNT) ring.show();
  rgbLedWrite(RGB_PIN, r * d.ledBright / 600, g * d.ledBright / 600, b * d.ledBright / 600);  // LED embarquée
}

// ---------- Web ----------
// Le site est dans ecran/web, compressé dans web_assets.h par ecran/web/build.py
void handlePage() {
  server.sendHeader("Content-Encoding", "gzip");
  server.sendHeader("Cache-Control", "no-cache");
  server.send_P(200, "text/html; charset=utf-8", (const char*)WEB_GZ, WEB_GZ_LEN);
}

String jsonText(const String& s) {        // protège un texte placé dans du JSON
  String r;
  for (unsigned i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '"' || c == '\\') r += '\\';
    if ((uint8_t)c >= 32) r += c;
  }
  return r;
}

// Réglages : /config
void handleConfig() {
  String j = "{\"pseudo\":\"" + jsonText(d.pseudo) + "\",\"page\":[";
  for (int i = 0; i < 4; i++) j += String(i ? "," : "") + (pShow[i] ? "1" : "0");
  j += "],\"rot\":" + String(rotSec) + ",\"bright\":" + String(d.bright) + ",\"ledb\":" + String(d.ledBright) +
       ",\"ip\":\"" + jsonText(ipText) + "\",\"setup\":" + (setupMode ? "true" : "false") + ",\"wifi\":\"" + jsonText(setupMode ? String("") : WiFi.SSID()) + "\",\"sd\":" + (sdOk ? "true" : "false") + ",\"ver\":\"" + VERSION +
       "\",\"rssi\":" + String((int)WiFi.RSSI()) + ",\"up\":" + String(millis() / 1000UL) + "}";
  server.send(200, "application/json", j);
}

// État du match, interrogé chaque seconde par le site : /live
void handleLive() {
  String j = String("{\"on\":") + (liveOn ? "true" : "false") + ",\"b\":" + String(scB) + ",\"o\":" + String(scO) +
             ",\"t\":" + String(gameT) + ",\"ot\":" + (overtime ? "1" : "0") + ",\"me\":" + String(myTeam) +
             ",\"rev\":" + String(histRev) + ",\"cfg\":" + String(cfgRev) + ",\"goal\":{\"id\":" + String(goalId) +
             ",\"name\":\"" + jsonText(goalName) + "\",\"assist\":\"" + jsonText(goalAssist) + "\",\"speed\":" +
             String(goalSpeed) + ",\"team\":" + String(goalTeam) + ",\"mine\":" + (goalMine ? "true" : "false") + "}}";
  server.send(200, "application/json", j);
}

void handleSave() {
  if (server.hasArg("mode")) { storeMode(); loadMode(server.arg("mode").toInt()); }   // mode à modifier
  int oldScore = d.rank * 10 + d.tier;
  if (server.hasArg("pseudo")) d.pseudo = server.arg("pseudo").substring(0, 16);
  if (server.hasArg("rank"))   d.rank  = constrain(server.arg("rank").toInt(), 0, NRANKS - 1);
  if (server.hasArg("tier"))   d.tier  = constrain(server.arg("tier").toInt(), 1, 3);
  if (server.hasArg("div"))    d.div   = constrain(server.arg("div").toInt(), 1, 4);
  if (server.hasArg("mmr"))    d.mmr   = constrain(server.arg("mmr").toInt(), 0, 5000);
  if (server.hasArg("bright")) d.bright = constrain(server.arg("bright").toInt(), 5, 100);
  if (server.hasArg("ledb"))   d.ledBright = constrain(server.arg("ledb").toInt(), 0, 100);
  if (server.hasArg("rot"))    rotSec = constrain(server.arg("rot").toInt(), 2, 120);
  for (int i = 0; i < 8; i++)                        // s0..s7 : rangs affichés à l'écran
    if (server.hasArg("s" + String(i))) mShow[i] = server.arg("s" + String(i)) == "1";
  for (int i = 0; i < 4; i++)                        // p0..p3 : pages de statistiques
    if (server.hasArg("p" + String(i))) pShow[i] = server.arg("p" + String(i)) == "1";
  applyBrightness();
  if (server.hasArg("tmp")) { server.send(200, "text/plain", "ok"); return; }   // aperçu, rien n'est enregistré

  storeMode();
  saveData();
  if (server.hasArg("mode") || server.hasArg("rank") || server.hasArg("pseudo")) {
    pageNo = d.mode;
    drawScreen();
    lastRot = millis();                              // garder ce mode affiché un moment
  }
  if (d.rank * 10 + d.tier > oldScore) rankUpUntil = millis() + 4000;

  if (server.hasArg("js")) { server.send(200, "text/plain", "ok"); return; }   // appel depuis la page
  server.sendHeader("Location", "/rangs");
  server.send(303);
}

// /event?type=live&b=2&o=1&t=187&ot=0&me=0  |  type=goal&mine=1&team=0&name=X&speed=96
// /event?type=win  |  type=loss  |  type=end
void handleEvent() {
  String t = server.arg("type");
  if ((t == "win" || t == "loss") && server.hasArg("ts")) {     // fiche du match -> historique
    auto num = [&](const char* k, int mx) { return constrain(server.arg(k).toInt(), 0, mx); };
    bool org = server.arg("me") == "1";
    Match m = {};
    m.ts = strtoul(server.arg("ts").c_str(), nullptr, 10);
    m.mode = num("m", NTOT - 1);
    m.us = num(org ? "o" : "b", 99);
    m.them = num(org ? "b" : "o", 99);
    m.flags = (t == "win" ? 1 : 0) | (num("ot", 1) ? 2 : 0) | (num("rk", 1) ? 4 : 0) | (org ? 8 : 0);
    m.g = num("g", 99); m.a = num("a", 99); m.sv = num("sv", 99); m.sh = num("sh", 255);
    m.pts = num("pts", 9999);
    m.top = num("top", 250); m.tg = num("tg", 250);   // une balle ne dépasse pas 216 km/h
    addMatch(m);
    if (server.arg("late") == "1") {                 // reçu en retard : enregistré, sans animation
      server.send(200, "text/plain", "ok");
      return;
    }
  }
  if (t == "live") {
    int me = server.hasArg("me") ? constrain(server.arg("me").toInt(), -1, 1) : -1;
    if (me != myTeam) { myTeam = me; if (view == V_LIVE) viewRedraw = true; }
    if (setTeamColors(server.arg("c")) && view == V_LIVE) viewRedraw = true;
    scB = server.arg("b").toInt();
    scO = server.arg("o").toInt();
    gameT = server.arg("t").toInt();
    overtime = server.arg("ot") == "1";
    liveOn = liveDirty = true;
    liveLast = millis();
  } else if (t == "end") {                           // match quitté
    liveOn = false;
  } else if (t == "post" || t == "save" || t == "demo") {
    popType = t == "post" ? 1 : t == "save" ? 2 : 3;
    popN = constrain(server.arg("n").toInt(), 1, 99);
    popSpeed = constrain(server.arg("speed").toInt(), 0, 250);
    popName = server.arg("name").substring(0, 16);
    popGoal = server.hasArg("g") ? constrain(server.arg("g").toInt(), 0, 1) : -1;
    popX = constrain(server.arg("x").toInt(), -120, 120);
    popZ = constrain(server.arg("z").toInt(), 0, 120);
    popBar = server.arg("bar") == "1";
    popUntil = millis() + 2200;
    if (view == V_POP || view == V_LIVE) viewRedraw = true;
    if (millis() >= fxUntil || fxType >= 5) {        // ne coupe pas l'effet d'un but
      fxType = 4 + popType;
      fxR = popType == 2 ? 0 : 255; fxG = popType == 1 ? 255 : popType == 2 ? 230 : 60; fxB = popType == 1 ? 255 : popType == 2 ? 160 : 0;
      fxUntil = millis() + 900;
    }
  } else if (t == "goal") {
    bool mine = server.arg("mine") == "1";
    bool orange = server.arg("team") == "1";
    fxType = mine ? 1 : 2;
    const uint8_t* c = teamRGB[orange ? 1 : 0];
    fxR = c[0]; fxG = c[1]; fxB = c[2];
    popUntil = 0;
    fxUntil = millis() + (mine ? 3500 : 2000);
    goalMine = mine; goalTeam = orange ? 1 : 0;
    goalSelf = server.arg("self") == "1";
    goalName = server.arg("name").substring(0, 16);
    goalAssist = server.arg("assist").substring(0, 16);
    goalSpeed = constrain(server.arg("speed").toInt(), 0, 999);
    goalUntil = millis() + 4000;
    goalId++;
    viewRedraw = true;
  } else if (t == "win") {
    if (server.hasArg("b")) { scB = server.arg("b").toInt(); scO = server.arg("o").toInt(); }
    fxType = 3; fxR = 0; fxG = 255; fxB = 60; fxUntil = millis() + 6000;
    endWin = true; liveOn = false; goalUntil = 0; endUntil = millis() + 8000; viewRedraw = true;
  } else if (t == "loss") {
    if (server.hasArg("b")) { scB = server.arg("b").toInt(); scO = server.arg("o").toInt(); }
    fxType = 4; fxR = 255; fxG = 0; fxB = 0; fxUntil = millis() + 3000;
    endWin = false; liveOn = false; goalUntil = 0; endUntil = millis() + 8000; viewRedraw = true;
  } else {
    server.send(400, "text/plain", "type inconnu");
    return;
  }
  server.send(200, "text/plain", "ok");
}

// Historique : /hist (JSON, du plus récent au plus ancien) et /hist.csv (pour Excel)
void handleHist() {
  String j;
  j.reserve(histN * 145 + 800);
  j += "{\"tot\":[";
  for (int i = 0; i < NTOT; i++) {
    const Totals& t = tot[i];
    char b[120];
    snprintf(b, sizeof(b), "%s[%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu]", i ? "," : "", (unsigned long)t.n, (unsigned long)t.w,
             (unsigned long)t.gf, (unsigned long)t.ga, (unsigned long)t.g, (unsigned long)t.a,
             (unsigned long)t.sv, (unsigned long)t.sh);
    j += b;
  }
  j += "],\"rec\":{\"hit\":" + String((int)recHit.v) + ",\"hitd\":\"" + (recHit.v ? dateText(recHit.ts, false) : String("")) +
       "\",\"goal\":" + String((int)recGoal.v) + ",\"goald\":\"" + (recGoal.v ? dateText(recGoal.ts, false) : String("")) + "\"}";
  j += ",\"m\":[";
  for (int i = histN - 1; i >= 0; i--) {
    const Match& m = hist[i];
    char b[180];
    snprintf(b, sizeof(b), "%s{\"ts\":%lu,\"d\":\"%s\",\"m\":%d,\"u\":%d,\"t\":%d,\"w\":%d,\"org\":%d,\"ot\":%d,\"rk\":%d,\"g\":%d,\"a\":%d,\"sv\":%d,\"top\":%d}",
             i < histN - 1 ? "," : "", (unsigned long)m.ts, dateText(m.ts, false).c_str(), m.mode, m.us, m.them,
             m.flags & 1, (m.flags >> 3) & 1, (m.flags >> 1) & 1, (m.flags >> 2) & 1, m.g, m.a, m.sv, m.top);
    j += b;
  }
  server.send(200, "application/json", j + "]}");
}

void handleHistCsv() {
  String c = "\xEF\xBB\xBF" "Date;Mode;Classé;Résultat;Nous;Eux;Prolongation;Buts;Passes;Arrêts;Tirs;Points;Frappe max (km/h);But max (km/h)\r\n";
  c.reserve(histN * 75 + 200);
  for (int i = histN - 1; i >= 0; i--) {
    const Match& m = hist[i];
    char b[140];
    snprintf(b, sizeof(b), "%s;%s;%s;%s;%d;%d;%s;%d;%d;%d;%d;%d;%d;%d\r\n", dateText(m.ts, true).c_str(),
             m.mode < NMODES ? MODES[m.mode] : "Autre", m.flags & 4 ? "oui" : "non",
             m.flags & 1 ? "Victoire" : "Défaite", m.us, m.them, m.flags & 2 ? "oui" : "non",
             m.g, m.a, m.sv, m.sh, m.pts, m.top, m.tg);
    c += b;
  }
  server.sendHeader("Content-Disposition", "attachment; filename=matchs_rocket_league.csv");
  server.send(200, "text/csv; charset=utf-8", c);
}

void handleHistDel() {                               // retire un match et corrige les totaux
  uint32_t ts = strtoul(server.arg("ts").c_str(), nullptr, 10);
  for (int i = 0; i < histN; i++)
    if (hist[i].ts == ts) {
      addTotals(hist[i], -1);
      memmove(hist + i, hist + i + 1, (histN - 1 - i) * sizeof(Match));
      histN--;
      recHit = {}; recGoal = {};                     // records recalculés sur les matchs restants
      for (int k = 0; k < histN; k++) addRecords(hist[k]);
      saveHist();
      if (pageNo >= P_STATS) drawScreen();
      break;
    }
  server.send(200, "text/plain", "ok");
}

void handleHistClear() {
  histN = 0;
  recHit = {}; recGoal = {};
  memset(tot, 0, sizeof(tot));
  saveHist();
  if (pageNo >= P_STATS) drawScreen();
  server.send(200, "text/plain", "ok");
}

void handleApi();   // déclarée plus bas

// Boutons rapides : /step?what=div&v=1 (ou -1)  |  /step?what=mmr&v=10
void handleStep() {
  if (server.hasArg("m")) { storeMode(); loadMode(server.arg("m").toInt()); }
  String w = server.arg("what");
  int v = server.arg("v").toInt();
  int oldScore = d.rank * 10 + d.tier;
  if (w == "div") {
    if (v > 0) {                                     // monter d'une division
      if (d.rank == 7) { /* déjà SSL */ }
      else if (++d.div > 4) {
        d.div = 1;
        if (++d.tier > 3) { d.tier = 1; d.rank++; if (d.rank == 7) { d.tier = 1; d.div = 1; } }
      }
    } else if (v < 0) {                              // descendre d'une division
      if (d.rank == 7) { d.rank = 6; d.tier = 3; d.div = 4; }
      else if (--d.div < 1) {
        if (d.tier > 1) { d.tier--; d.div = 4; }
        else if (d.rank > 0) { d.rank--; d.tier = 3; d.div = 4; }
        else d.div = 1;                              // déjà Bronze I Div I
      }
    }
  } else if (w == "mmr") {
    d.mmr = constrain(d.mmr + v, 0, 5000);
  }
  storeMode();
  saveData();
  pageNo = d.mode;
  drawScreen();
  lastRot = millis();
  if (d.rank * 10 + d.tier > oldScore) rankUpUntil = millis() + 4000;
  handleApi();                                       // renvoie l'état à jour (JSON)
}

// Image du rang pour la page web : /icon?r=4&t=2 (lue sur la carte SD)
void handleIcon() {
  int r = constrain(server.arg("r").toInt(), 0, NRANKS - 1);
  int t = constrain(server.arg("t").toInt(), 1, 3);
  String fn = sdIconPath(r, r == 7 ? 1 : t);
  if (fn == "") { server.send(404, "text/plain", "pas d'icone"); return; }
  File f = SD.open(fn, FILE_READ);
  if (!f) { server.send(404, "text/plain", "pas d'icone"); return; }
  server.sendHeader("Cache-Control", "max-age=86400");      // le navigateur la garde 1 jour
  server.streamFile(f, "image/png");
  f.close();
}

// Tous les modes (pour la liste « Modes de jeu » de la page)
void handleAll() {
  storeMode();
  String j = "[";
  for (int i = 0; i < NMODES; i++) {
    if (i) j += ",";
    j += "{\"m\":" + String(i) + ",\"mode\":\"" + MODES[i] + "\",\"rank\":\"" + RANKS[mR[i]] +
         "\",\"r\":" + String(mR[i]) + ",\"tier\":" + String(mT[i]) + ",\"div\":" + String(mD[i]) +
         ",\"mmr\":" + String(mM[i]) + ",\"show\":" + (mShow[i] ? "true" : "false") + "}";
  }
  server.send(200, "application/json", j + "]");
}

void handleApi() {
  storeMode();
  int i = server.hasArg("m") ? constrain(server.arg("m").toInt(), 0, 7) : d.mode;
  String j = "{\"pseudo\":\"" + jsonText(d.pseudo) + "\",\"m\":" + String(i) + ",\"mode\":\"" + MODES[i] +
             "\",\"rank\":\"" + RANKS[mR[i]] + "\",\"r\":" + String(mR[i]) + ",\"tier\":" + String(mT[i]) +
             ",\"div\":" + String(mD[i]) + ",\"mmr\":" + String(mM[i]) + "}";
  server.send(200, "application/json", j);
}

// ---------- Wi-Fi : connexion et réglage depuis le téléphone ----------
DNSServer dns;
bool setupMode = false;                   // true : l'écran a créé son propre réseau
String wifiSsid, wifiPass;                // enregistrés depuis le site

bool tryWifi(const String& ssid, const String& pass) {
  if (ssid == "") return false;
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid.c_str(), pass.c_str());
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) delay(250);
  return WiFi.status() == WL_CONNECTED;
}

void drawSetup() {
  const uint16_t BG = to565(10, 18, 45), BLUE = to565(124, 200, 255), OR = to565(255, 150, 40);
  gfx->fillScreen(BG);
  gfx->drawRoundRect(1, 1, 170, 318, 20, OR);
  centerFont("Reglage Wi-Fi", 30, &FreeSansBold9pt7b, 0xFFFF);
  centerText("1. Sur ton telephone,", 56, 1, BLUE);
  centerText("rejoins le reseau", 68, 1, BLUE);
  centerText(AP_SSID, 86, 3, 0xFFFF);
  centerText("mot de passe", 120, 1, BLUE);
  centerText(AP_PASS, 134, 2, 0xFFFF);
  centerText("2. Ouvre la page", 176, 1, BLUE);
  centerText("192.168.4.1", 192, 2, 0xFFFF);
  centerText("3. Choisis ton Wi-Fi", 232, 1, BLUE);
  if (wifiSsid != "") {
    centerText("Connexion impossible a", 268, 1, OR);
    centerText(wifiSsid.substring(0, 26), 282, 1, OR);
  }
}

void startWifi() {
  Preferences p;
  p.begin("wifi", false);
  wifiSsid = p.getString("ssid", "");
  wifiPass = p.getString("pass", "");
  p.end();
  if (tryWifi(wifiSsid, wifiPass) || tryWifi(WIFI_SSID, WIFI_PASS)) {
    ipText = WiFi.localIP().toString();
    if (MDNS.begin("rocket")) ipText = "rocket.local  " + ipText;
    return;
  }
  setupMode = true;
  if (wifiSsid == "") wifiSsid = WIFI_SSID;
  WiFi.disconnect();
  WiFi.mode(WIFI_AP_STA);                 // AP + STA : permet de chercher les réseaux
  WiFi.softAP(AP_SSID, AP_PASS);
  dns.start(53, "*", WiFi.softAPIP());    // ouvre la page toute seule sur la plupart des téléphones
  ipText = "192.168.4.1";
}

void handleScan() {                       // /scan : réseaux visibles
  int n = WiFi.scanNetworks();
  String j = "[";
  for (int i = 0; i < n && i < 25; i++)
    j += String(i ? "," : "") + "{\"s\":\"" + jsonText(WiFi.SSID(i)) + "\",\"r\":" + String((int)WiFi.RSSI(i)) +
         ",\"l\":" + (WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "0" : "1") + "}";
  WiFi.scanDelete();
  server.send(200, "application/json", j + "]");
}

void handleWifi() {                       // POST /wifi : enregistre et redémarre
  String ssid = server.arg("ssid"), pass = server.arg("pass");
  if (ssid == "" || ssid.length() > 32 || pass.length() > 63) {
    server.send(400, "text/plain", "reseau invalide");
    return;
  }
  Preferences p;
  p.begin("wifi", false);
  p.putString("ssid", ssid);
  p.putString("pass", pass);
  p.end();
  server.send(200, "text/plain", "ok");
  delay(1200);
  ESP.restart();
}

void handleNotFound() {
  if (setupMode) {                        // portail de réglage
    server.sendHeader("Location", "http://192.168.4.1/wifi");
    server.send(302, "text/plain", "");
  } else server.send(404, "text/plain", "page inconnue");
}

// ---------- Setup / Loop ----------
void setup() {
  Serial.begin(115200);

  ledcAttach(LCD_BL, 5000, 8);                 // rétroéclairage en PWM
  ledcWrite(LCD_BL, 204);                      // 80 % pendant le démarrage
  gfx->begin();
  gfx->fillScreen(0);
  centerText("Connexion WiFi...", 150, 1, 0xFFFF);

  if (RING_COUNT) { ring.begin(); ring.setBrightness(120); ring.clear(); ring.show(); }

  loadData();
  loadHist();                                  // matchs enregistrés
  sdOk = SD.begin(SD_CS, SPI, 20000000);       // carte SD optionnelle (FAT32)
  Serial.println(sdOk ? "Carte SD OK" : "Pas de carte SD");

  // Image de démarrage : /boot.png à la racine de la carte SD (plein écran 172x320)
  if (sdOk && SD.exists("/boot.png")) {
    gfx->fillScreen(0);
    if (drawPngFile("/boot.png", 86, 160, 172, 320, false, true)) delay(3000);   // plein écran, recadré au centre
    gfx->fillScreen(0);
    centerText("Connexion WiFi...", 150, 1, 0xFFFF);
  }
  applyBrightness();                           // puis la luminosité enregistrée

  startWifi();

  for (const char* u : {"/", "/stats", "/rangs", "/reglages"}) server.on(u, handlePage);
  server.on("/wifi", HTTP_GET, handlePage);
  server.on("/wifi", HTTP_POST, handleWifi);
  server.on("/scan", handleScan);
  server.onNotFound(handleNotFound);
  server.on("/config", handleConfig);          // réglages
  server.on("/live", handleLive);              // match en direct
  server.on("/save", handleSave);              // GET ou POST
  server.on("/api", handleApi);
  server.on("/all", handleAll);                // liste des modes
  server.on("/icon", handleIcon);              // images des rangs (carte SD) pour la page
  server.on("/step", handleStep);              // boutons rapides +/− de la page
  server.on("/hist", handleHist);              // tableau des matchs
  server.on("/hist.csv", handleHistCsv);
  server.on("/histdel", HTTP_POST, handleHistDel);
  server.on("/histclear", HTTP_POST, handleHistClear);
  server.on("/event", handleEvent);            // effets de match (RL Bridge)
  server.begin();

  if (setupMode) drawSetup(); else drawScreen();
}

void loop() {
  server.handleClient();
  updateLeds();
  if (setupMode) {                                   // en attente du choix du Wi-Fi
    dns.processNextRequest();
    // box peut-être encore en train de démarrer : nouvel essai toutes les 5 min si personne n'est connecté
    if (wifiSsid != "" && millis() > 300000UL && WiFi.softAPgetStationNum() == 0) ESP.restart();
    return;
  }
  updateView();                                      // score, but, fin de match ou rang

  // Rotation des pages : passe au mode affiché suivant toutes les rotSec secondes
  if (view == V_RANK && millis() - lastRot > (unsigned long)rotSec * 1000UL && millis() > rankUpUntil) {
    lastRot = millis();
    for (int k = 1; k <= NPAGES; k++) {
      int n = (pageNo + k) % NPAGES;
      if (n < P_STATS ? mShow[n] : pShow[n - P_STATS]) {
        if (n != pageNo) {
          pageNo = n;
          if (n < P_STATS) { storeMode(); loadMode(n); }
          drawScreen();
        }
        break;
      }
    }
  }
}
