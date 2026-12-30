/*
  GoalDock Rond — la version ronde et tactile de GoalDock
  Waveshare ESP32-S3-Touch-LCD-2.8C (ST7701 480x480, GT911, 16 Mo de flash, 8 Mo de PSRAM)
  ---------------------------------------------------------------
  - Mêmes fonctions que le petit écran (ecran/GoalDock) : match en direct, buts, rangs, statistiques, site
  - Site : http://rocket.local ; on change de page en glissant le doigt ou en touchant l'écran
  - Écussons dans le programme ; carte SD facultative pour ses propres images, dans /icons et /boot.png (voir ecran/carte-sd)
  - Reçoit les matchs de l'application RL Bridge, comme le petit écran : voir docs/api.md

  Bibliothèque (Gestionnaire de bibliothèques Arduino) : PNGdec (Larry Bank)
  Mises à jour par Wi-Fi : site, page Réglages, puis accord au doigt sur l'écran (voir « Mise à jour par Wi-Fi »)
  LED WS2812B facultatives : données sur GPIO43 (TXD), nombre à régler dans carte.h (LED_NB)
  Carte : core ESP32 Arduino 3.3.x -> "ESP32S3 Dev Module", Flash Size 16MB, PSRAM "OPI PSRAM",
          Partition Scheme "16M Flash (3MB APP/9.9MB FATFS)", USB CDC On Boot: Enabled
*/

#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <mdns.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <Update.h>
#include <esp_ota_ops.h>
#include "carte.h"                       // écran, tactile, carte SD
#include "dessin.h"                      // moteur de dessin, lettres et images
#include "web_assets.h"                  // site web compressé (le même que le petit écran)

#define VERSION "1.3.1"
const char MARQUE[] = "GoalDockRond-version:" VERSION ";";   // reconnue par le site et par l'écran dans un fichier de mise à jour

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
const char* NOM = "rocket";              // adresse : http://rocket.local
// ========================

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
const char* RANG_NOM[] = {"Bronze", "Silver", "Gold", "Platinum", "Diamond", "Champion", "Grand Champion", "Supersonic Legend"};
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
unsigned long lastRot = 0, pauseRot = 0;         // pauseRot : on vient de toucher l'écran

void loadMode(int i) {                          // le mode i devient le mode affiché / modifié
  i = constrain(i, 0, 7);
  d.mode = i; d.rank = mR[i]; d.tier = mT[i]; d.div = mD[i]; d.mmr = mM[i];
}
void storeMode() {                              // recopie la copie de travail dans le mode d.mode
  mR[d.mode] = d.rank; mT[d.mode] = d.tier; mD[d.mode] = d.div; mM[d.mode] = d.mmr;
}

unsigned long rankUpUntil = 0;

String ipText;

// ---------- Match en direct ----------
#define V_RANK 0                          // rang (écran normal)
#define V_LIVE 1                          // score + chrono
#define V_GOAL 2                          // but marqué
#define V_END  3                          // victoire / défaite
#define V_POP  4                          // poteau, arrêt, démolition
#define V_MAJ  5                          // mise à jour par Wi-Fi
#define LIVE_TIMEOUT 20000UL              // sans nouvelles du PC pendant 20 s -> retour au rang
int view = V_RANK;
bool liveOn = false, liveDirty = false, viewRedraw = false;
unsigned long viewT0 = 0, lastDraw = 0;   // début de la page, dernière image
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
Match endM = {};                          // fiche du match affichée à la fin
bool endOk = false;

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
  ecranRecale();                                     // l'écriture en flash met l'image en retard : on la recale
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

void applyBrightness() { ecranLumiere(d.bright); }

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
  ecranRecale();                                     // l'écriture en flash met l'image en retard : on la recale
}

// ---------- Écussons ----------
bool sdOk = false;
extern bool setupMode;                    // défini plus bas, avec le Wi-Fi
// Noms des fichiers sur la carte SD : /icons/Bronze1.png ... /icons/Supersonic_legend.png
const char* SD_NAMES[] = {"Bronze", "Silver", "Gold", "Platinum", "Diamond", "Champion", "Grand_champion", "Supersonic_legend"};

String sdIconPath(int rank, int tier) {
  if (!sdOk) return "";
  String fn = (rank == 7) ? String("/icons/Supersonic_legend.png") : "/icons/" + String(SD_NAMES[rank]) + String(tier) + ".png";
  return SD_MMC.exists(fn) ? fn : "";
}

Img icone = {0, 0, nullptr};              // écusson du rang affiché, gardé en mémoire
int iconeNo = -1;

// Image de la carte SD, ou vide
Img imageSd(const String& fn) {
  Img i = {0, 0, nullptr};
  File f = SD_MMC.open(fn, FILE_READ);
  if (!f) return i;
  uint32_t n = f.size();
  uint8_t* b = n > 0 && n < 3000000 ? (uint8_t*)ps_malloc(n) : nullptr;
  if (b && f.read(b, n) == n) i = imageDe(b, n);
  free(b);
  f.close();
  return i;
}

void chargeIcone(int rank, int tier) {
  int no = rank == 7 ? 21 : rank * 3 + tier - 1;
  if (no == iconeNo) return;
  iconeNo = no;
  free(icone.p);
  icone = {0, 0, nullptr};
  String fn = sdIconPath(rank, tier);
  if (fn != "") {
    icone = imageSd(fn);
    if (icone.p && icone.p[3] == 255) {                // fond uni : la couleur du coin devient transparente
      uint8_t k[3] = {icone.p[0], icone.p[1], icone.p[2]};
      for (int i = 0; i < icone.w * icone.h; i++) {
        uint8_t* q = icone.p + i * 4;
        if (abs(q[0] - k[0]) < 24 && abs(q[1] - k[1]) < 24 && abs(q[2] - k[2]) < 24) q[3] = 0;
      }
    }
  }
  if (!icone.p) icone = imageDe(ICONES[no].d, ICONES[no].n);
}

// ---------- Pages ----------
const Rgb NUIT = {10, 18, 45}, BLANC = {255, 255, 255}, GRIS = {169, 182, 214}, VERT = {20, 224, 138}, ROUGE = {255, 77, 94}, JAUNE = {255, 200, 40};
const Rgb CIEL = {21, 35, 79}, OMBRE = {6, 12, 32};
const Rgb TEAM_DEF[2] = {{30, 130, 255}, {255, 120, 0}};
Rgb team[2] = {TEAM_DEF[0], TEAM_DEF[1]};  // couleurs du match en cours
Img mBut, mBoum, mBalle124, mBalle84;      // images d'origine
Img but, balle;                            // copies éclairées à la couleur de l'équipe
uint16_t* duel = nullptr;                  // fond de la page du match, gardé prêt
bool duelOk = false;
uint16_t* propre = nullptr;                // page sans le réglage de luminosité : évite de tout redessiner
bool propreOk = false;

bool dessinInit() {
  px = ecranBuf[ecranBack];
  duel = (uint16_t*)ps_malloc(N480 * N480 * 2);
  propre = (uint16_t*)ps_malloc(N480 * N480 * 2);
  for (Police* f : {&F220, &F150, &F124, &F74, &F56, &F46, &F34, &F26}) { policeCharge(*f); if (!f->pix) return false; }
  mBut = imageDe(IMG_but, sizeof(IMG_but));
  mBoum = imageDe(IMG_boum, sizeof(IMG_boum));
  mBalle124 = imageDe(IMG_balle124, sizeof(IMG_balle124));
  mBalle84 = imageDe(IMG_balle84, sizeof(IMG_balle84));
  but.p = (uint8_t*)ps_malloc(mBut.w * mBut.h * 4);
  balle.p = (uint8_t*)ps_malloc(124 * 124 * 4);
  return duel && mBut.p && mBoum.p && mBalle124.p && mBalle84.p && but.p && balle.p;
}

unsigned long lumAEnregistrer = 0;         // luminosité réglée au doigt, à enregistrer à cet instant
unsigned long lumJusque = 0;               // réglage de la luminosité affiché jusqu'à cet instant

// Luminosité réglée au doigt : arc à droite qui se remplit, et sa valeur
void drawLuminosite() {
  arc(48, 132, 204, 36, {7, 15, 39}, 225);
  arc(54, 126, 204, 12, BLANC, 60);
  arc(126 - 72 * d.bright / 100.f, 126, 204, 12, JAUNE, 255, 8);
  boite(250, 214, 112, 52, 14, {7, 15, 39}, 225);
  texte(F34, String(d.bright) + " %", 306, 252, BLANC);
}

void montre(int y0 = 0, int y1 = N480) {      // y0 à y1 : lignes qui ont changé
  bool lum = millis() < lumJusque;
  if (lum && !propreOk && propre) { memcpy(propre, px, N480 * N480 * 2); propreOk = true; }
  if (lum) drawLuminosite();
  px = ecranMontre(y0, y1);
  lastDraw = millis();
}

bool pageVisible(int n) { return n < P_STATS ? mShow[n] : pShow[n - P_STATS]; }

void points() {                            // un point par page, celui de la page affichée est plus gros
  int n = 0, i = 0;
  for (int k = 0; k < NPAGES; k++) n += pageVisible(k) || k == pageNo;
  if (n < 2) return;
  for (int k = 0; k < NPAGES; k++)
    if (pageVisible(k) || k == pageNo) disque(240 - (n - 1) * 8 + 16 * i++, 440, k == pageNo ? 5 : 3.5f, BLANC, k == pageNo ? 255 : 100);
}

void defaultColors() { team[0] = TEAM_DEF[0]; team[1] = TEAM_DEF[1]; duelOk = false; }

// "1873FF-C26418" : couleurs envoyées par le jeu, ravivées. Renvoie true si elles changent.
bool setTeamColors(const String& s) {
  if (s.length() != 13 || s[6] != '-') return false;
  bool change = false;
  for (int t = 0; t < 2; t++) {
    long v = strtol(s.substring(t * 7, t * 7 + 6).c_str(), nullptr, 16);
    int r = (v >> 16) & 255, g = (v >> 8) & 255, b = v & 255, mx = max(r, max(g, b));
    Rgb n = mx < 40 ? TEAM_DEF[t] : Rgb{(uint8_t)(r * 255 / mx), (uint8_t)(g * 255 / mx), (uint8_t)(b * 255 / mx)};
    if (memcmp(&n, &team[t], 3)) { team[t] = n; change = true; }
  }
  if (change) duelOk = false;
  return change;
}

Rgb encre(Rgb f) { return f.r * 30 + f.g * 59 + f.b * 11 > 18500 ? Rgb{7, 15, 39} : BLANC; }   // texte lisible sur la couleur f
float elan(unsigned long t, int duree) { float k = min(1.f, (float)t / duree); return 1 - (1 - k) * (1 - k) * (1 - k); }

// Éclaire les images avec la couleur de l'équipe
void eclaireBut(Rgb c) {
  but.w = mBut.w; but.h = mBut.h;
  for (int i = 0; i < but.w * but.h; i++) {
    const uint8_t* s = mBut.p + i * 4; uint8_t* q = but.p + i * 4;
    q[0] = min(255, s[0] + c.r * s[3] / 255); q[1] = min(255, s[1] + c.g * s[3] / 255); q[2] = min(255, s[2] + c.b * s[3] / 255); q[3] = 255;
  }
}
void eclaireBalle(const Img& m, Rgb c) {               // moitié gauche : image, moitié droite : lumière
  int n = m.h;
  balle.w = balle.h = n;
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++) {
      const uint8_t* s = m.p + (y * m.w + x) * 4; uint8_t* q = balle.p + (y * n + x) * 4; int l = s[n * 4];
      q[0] = min(255, s[0] + c.r * l / 255); q[1] = min(255, s[1] + c.g * l / 255); q[2] = min(255, s[2] + c.b * l / 255); q[3] = s[3];
    }
}

void anneau(Rgb c, float force = 1) {                  // lumière sur tout le tour de l'écran
  couronne(240, 240, 222, 236, c, 255, 10 + (int)(22 * force));
  couronne(240, 240, 227, 231, BLANC, 90 + (int)(120 * force));
}

void drawBoot(const String& t, const String& t2 = "") {
  fond(CIEL, OMBRE);
  eclaireBalle(mBalle124, TEAM_DEF[0]);
  arc(-176, -4, 228, 10, TEAM_DEF[0], 255, 16);
  arc(4, 176, 228, 10, TEAM_DEF[1], 255, 16);
  image(balle, 240, 166);
  texte(F74, "GOALDOCK", 240, 306, BLANC);
  texte(F34, t, 240, 356, t2 == "" ? GRIS : BLANC);
  texte(F34, t2, 240, 398, GRIS);
  montre();
}

// Adresse du site. Si un autre GoalDock s'appelle déjà rocket.local, l'ESP32 se renomme seul en rocket-2
String adresse() {
  char n[MDNS_NAME_BUF_LEN] = "";
  return (mdns_hostname_get(n) == ESP_OK && n[0] ? String(n) : String(NOM)) + ".local";
}

// Image de démarrage de la carte SD (/boot.png) : remplit le rond, le surplus est coupé
Img mBoot = {0, 0, nullptr};
void drawBootSd(const String& t) {
  fond({0, 0, 0}, {0, 0, 0});
  image(mBoot, 240, 240, max(480.f / mBoot.w, 480.f / mBoot.h));
  if (t != "") {                                       // adresses du site, par-dessus
    int w = largeur(F26, t) + 40;
    boite(240 - w / 2, 384, w, 44, 14, {7, 15, 39}, 215);
    texte(F26, t, 240, 415, BLANC);
  }
  montre();
}

// Rang d'un mode
void drawRank(unsigned long t) {
  Rgb c = {RANK_RGB[d.rank][0], RANK_RGB[d.rank][1], RANK_RGB[d.rank][2]};
  fond(mixe(OMBRE, c, .42), OMBRE, 200, 0, 215);
  int n = d.rank == 7 ? 4 : d.div;                     // un quart d'anneau par division
  float k = elan(t, 700) * n;
  if (millis() < rankUpUntil) {                        // montée de rang : arc-en-ciel qui tourne
    for (int i = 0; i < 24; i++) {
      float h = fmodf(i / 24.f + millis() / 1500.f, 1) * 6; int q = (int)h; uint8_t f = (h - q) * 255, g = 255 - f;
      const Rgb R[6] = {{255, f, 0}, {g, 255, 0}, {0, 255, f}, {0, g, 255}, {f, 0, 255}, {255, 0, g}};
      arc(i * 15, i * 15 + 15, 228, 14, R[q]);
    }
  } else for (int i = 0; i < 4; i++) {
    float a = -130 + i * 66.5f;
    arc(a, a + 60.5f, 228, 10, BLANC, 34);
    if (k > i) arc(a, a + 60.5f * min(1.f, k - i), 228, 10, c, 255, 14);
  }
  texteMax({&F34, &F26}, d.pseudo, 240, 64, 250, BLANC);
  texte(F26, MODES[d.mode], 240, 96, GRIS);
  if (icone.p) image(icone, 240, 206, icone.w == 204 && icone.h == 204 ? 1 : 204.f / max(icone.w, icone.h));
  String r = RANG_NOM[d.rank];
  if (d.rank < 7) r += String(" ") + roman(d.tier);
  texteMax({&F46, &F34}, r, 240, 352, 350, BLANC);
  String s = d.rank < 7 ? String("Division ") + d.div : String("");
  if (d.mmr > 0) s += String(s.length() ? ", " : "") + d.mmr + " MMR";
  texte(F34, s, 240, 394, mixe(c, BLANC, .45));
  texte(F26, adresse(), 240, 425, GRIS, 0, 150);
  points();
  montre();
}

String virgule(float v) { char b[16]; snprintf(b, sizeof(b), "%.1f", v); String s = b; s.replace('.', ','); return s; }
void trio(int y, const String& a, const String& b, const String& c, const char* la, const char* lb, const char* lc, Rgb g) {
  const String v[3] = {a, b, c}; const char* l[3] = {la, lb, lc};
  for (int i = 0; i < 3; i++) { texte(F46, v[i], 124 + i * 116, y, BLANC); texte(F26, l[i], 124 + i * 116, y + 30, g); }
}

// Statistiques d'un mode (0 = 1v1, 1 = 2v2, 2 = 3v3)
void drawStats(int m, unsigned long t) {
  const Totals& q = tot[m];
  fond(CIEL, OMBRE);
  texte(F34, MODES[m], 240, 82, GRIS);
  if (q.n == 0) {
    couronne(240, 240, 224, 232, BLANC, 34);
    texte(F46, "Aucun match", 240, 244, BLANC);
    texte(F26, "pour le moment", 240, 282, GRIS);
    points();
    montre();
    return;
  }
  float g = 360.f * q.w / q.n, k = elan(t, 700);       // anneau : part de victoires et de défaites
  if (q.w == q.n || q.w == 0) arc(0, 359.9f * k, 226, 12, q.w ? VERT : ROUGE, 255, 14);
  else {
    g = constrain(g, 14.f, 346.f);
    arc(4, 4 + (g - 8) * k, 226, 12, VERT, 255, 14);
    arc(356 - (352 - g) * k, 356, 226, 12, ROUGE, 255, 14);
  }
  texte(F124, String((int)((q.w * 100 + q.n / 2) / q.n)) + " %", 240, 206, BLANC);
  int df = q.n - q.w;
  texte(F26, String((int)q.w) + (q.w > 1 ? " victoires, " : " victoire, ") + df + (df > 1 ? " défaites" : " défaite"), 240, 244, GRIS);
  trio(314, virgule((float)q.g / q.n), virgule((float)q.a / q.n), virgule((float)q.sv / q.n), "buts", "passes", "arrêts", GRIS);
  int no[5], n = 0;                                    // 5 derniers matchs de ce mode
  for (int i = histN - 1; i >= 0 && n < 5; i--) if (hist[i].mode == m) no[n++] = i;
  for (int i = 0; i < n; i++) {
    int x = 240 - (n - 1) * 22 + (n - 1 - i) * 44; bool w = hist[no[i]].flags & 1;
    disque(x, 398, 18, w ? VERT : ROUGE);
    texte(F26, w ? "V" : "D", x, 407, w ? Rgb{6, 35, 26} : BLANC);
  }
  points();
  montre();
}

// 5 derniers matchs, tous modes confondus
void drawLast5() {
  fond(CIEL, OMBRE);
  couronne(240, 240, 224, 232, BLANC, 34);
  texte(F34, "Derniers matchs", 240, 84, GRIS);
  if (histN == 0) texte(F46, "Aucun match", 240, 256, BLANC);
  for (int i = 0; i < 5 && i < histN; i++) {
    const Match& m = hist[histN - 1 - i];
    int y = 138 + i * 61; bool w = m.flags & 1;
    disque(112, y - 1, 21, w ? VERT : ROUGE);
    texte(F26, w ? "V" : "D", 112, y + 8, w ? Rgb{6, 35, 26} : BLANC);
    texte(F46, String((int)m.us) + " - " + (int)m.them, 198, y + 15, BLANC);
    String r = m.mode < NMODES ? String(MODES[m.mode]) : String("Autre");
    if (m.mode < 3) r = r.substring(0, 3);
    texte(F26, r, 268, y - 4, BLANC, -1);
    texte(F26, dateText(m.ts, false), 268, y + 24, GRIS, -1);
  }
  points();
  montre();
}

void drawScreen(unsigned long t) {
  if (pageNo == P_LAST5) drawLast5();
  else if (pageNo >= P_STATS) drawStats(pageNo - P_STATS, t);
  else { chargeIcone(d.rank, d.tier); drawRank(t); }
}
void montrePage() { if (view == V_RANK) viewRedraw = true; }

// ---------- Pages de match ----------
String clockText() {
  int t = max(0, gameT);
  char b[16];
  snprintf(b, sizeof(b), "%s%d:%02d", overtime ? "+" : "", t / 60, t % 60);
  return String(b);
}

void prepareDuel() {                                   // deux moitiés en biais, plus sombres vers le bord
  for (int y = 0; y < N480; y++) {
    float lim = 318 - y * .325f;
    for (int x = 0; x < N480; x++) {
      float e = (x - lim) * .951f;                     // distance à la séparation
      int dx = x - 240, dy = y - 240;
      float v = constrain((sqrtf(dx * dx + dy * dy) / 240.f - .35f) / .65f, 0.f, 1.f) * .55f;
      Rgb c = mixe(team[e > 0], {0, 0, 0}, v);
      float s = constrain(6.5f - fabsf(e), 0.f, 1.f);
      if (s > 0) c = mixe(c, {7, 15, 39}, s);
      duel[y * N480 + x] = tramee(x, y, c.r, c.g, c.b);
    }
  }
  duelOk = true;
}

void drawLive(bool complet) {                          // complet : tout redessiner, sinon seulement le chrono s'il suffit
  static int vuB = -1, vuO = -1, vuMoi = -2;
  static String vuCt;
  static uint16_t vuF = 0;
  const int Y0 = 384, Y1 = 452;                        // lignes du cadre du chrono
  if (!duelOk || scB != vuB || scO != vuO || myTeam != vuMoi) complet = true;
  vuB = scB; vuO = scO; vuMoi = myTeam;
  if (!duelOk) prepareDuel();
  if (complet) memcpy(px, duel, N480 * N480 * 2);
  else memcpy(px + Y0 * N480, duel + Y0 * N480, (Y1 - Y0) * N480 * 2);
  for (int t = 0; complet && t < 2; t++) {
    int sc = constrain(t ? scO : scB, 0, 99), x = t ? 362 : 118, y = t ? 322 : 262;
    Rgb c = encre(team[t]);
    if (sc > 9) texte(F150, String(sc), x, y - 18, c);
    else texte(F220, String(sc), x, y, c);
    texte(F34, t == myTeam ? "NOUS" : myTeam >= 0 ? "EUX" : t ? "ORANGE" : "BLEU", x, y + 42, c);
  }
  String ct = clockText();
  bool fin = !overtime && gameT <= 30;                 // 30 dernières secondes en rouge, prolongation en jaune
  Rgb f = overtime ? JAUNE : fin ? Rgb{214, 24, 48} : Rgb{7, 15, 39};
  bool pareil = ct == vuCt && c565(f.r, f.g, f.b) == vuF;
  vuCt = ct; vuF = c565(f.r, f.g, f.b);
  int w = largeur(F56, ct) + 52;
  boite(240 - w / 2, Y0, w, Y1 - Y0, 14, f);
  texte(F56, ct, 240, 438, encre(f));
  if (complet) montre();
  else if (!pareil) montre(Y0, Y1);                    // rien de nouveau : l'écran n'est pas touché
}

void drawGoal(unsigned long t) {
  Rgb c = team[goalTeam];
  fond(mixe(NUIT, c, .12), mixe(NUIT, c, .8), 240, .15);
  anneau(c, .5f + .5f * sinf(t / 110.f));
  if (t < 40) eclaireBalle(mBalle124, c);
  image(balle, 240, 108, 2.4f - 1.4f * elan(t, 420));  // la balle arrive vers nous
  texte(F124, "BUT !", 240, 272, BLANC);
  if (goalName.length()) texteMax({&F46, &F34, &F26}, goalName, 240, 324, 370, mixe(c, BLANC, .8));
  if (goalSpeed > 0) texte(F56, String(goalSpeed) + " km/h", 240, 384, BLANC);
  String s = goalAssist.length() ? "passe de " + goalAssist : goalSelf ? String("Bien joué !") : String("");
  texte(F26, s, 240, 424, mixe(c, BLANC, .7));
  montre();
}

// Poteau, arrêt ou démolition
void drawPop(unsigned long t) {
  fond(NUIT, NUIT);
  Rgb c = popType == 1 ? BLANC : popType == 2 ? VERT : Rgb{255, 70, 40};
  if (popType == 3) {                                  // explosion : grossit puis tremble
    float s = t < 600 ? (600 - t) / 75.f : 0;
    image(mBoum, 240 + s * sinf(t / 17.f), 168 + s * cosf(t / 13.f), .55f + .45f * elan(t, 260));
  } else {                                             // but, balle à l'endroit touché, éclat
    float bx = 240, by = 238;                          // arrêt : devant mon but
    Rgb e = team[myTeam == 1 ? 1 : 0];
    if (popType == 1) {
      bx = popGoal < 0 ? 286 : 240 + 106.4f * popX / 100; by = popGoal < 0 ? 108 : min(298.f - 152 * popZ / 100, 258.f);
      e = popGoal < 0 ? Rgb{225, 232, 245} : team[popGoal];
    }
    if (t < 40) { eclaireBut(e); eclaireBalle(mBalle84, e); }
    image(but, 240, 177);
    couronne(bx, by, 0, 30, {255, 236, 190}, 70 + (int)(150 * (1 - elan(t, 900))), 46);
    image(balle, bx, by, popType == 2 ? 1.2f - .2f * elan(t, 250) : 1);
  }
  couronne(240, 240, 228, 235, c, 255, 4 + (int)(26 * (1 - elan(t, 900))));
  if (popType == 1) {
    texte(F74, popBar ? "BARRE !" : "POTEAU !", 240, 364, c);
    texte(F26, popName, 240, 396, GRIS);
    if (popSpeed > 0) texte(F46, String(popSpeed) + " km/h", 240, 440, BLANC);
  } else {
    texte(F74, popType == 2 ? "ARRÊT !" : "BOUM !", 240, 372, c);
    texte(F34, String(popN) + (popType == 2 ? (popN > 1 ? " arrêts" : " arrêt") : (popN > 1 ? " démolitions" : " démolition")), 240, 418, BLANC);
  }
  montre();
}

void drawEnd(unsigned long t) {
  Rgb c = endWin ? VERT : ROUGE;
  fond(NUIT, mixe(NUIT, c, .5), 240, .35);
  anneau(c, endWin ? .5f + .5f * sinf(t / 200.f) : .3f);
  texte(F74, endWin ? "VICTOIRE" : "DÉFAITE", 240, 144, mixe(c, BLANC, .2));
  texte(F124, String(scB), 152, 270, mixe(team[0], BLANC, .25));
  texte(F124, String(scO), 328, 270, mixe(team[1], BLANC, .25));
  boite(218, 220, 44, 10, 5, BLANC, 110);
  if (endOk) {
    trio(340, String((int)endM.g), String((int)endM.a), String((int)endM.sv), endM.g > 1 ? "buts" : "but", endM.a > 1 ? "passes" : "passe", endM.sv > 1 ? "arrêts" : "arrêt", GRIS);
    int s = streakOf(endM.mode);
    if (abs(s) > 1) texte(F26, String(abs(s)) + (s > 0 ? " victoires de suite" : " défaites de suite"), 240, 422, mixe(c, BLANC, .35));
  } else texteMax({&F46, &F34}, d.pseudo, 240, 350, 340, BLANC);
  montre();
}

// ---------- Mise à jour par Wi-Fi : la page ----------
#define MAJ_RIEN    0
#define MAJ_DEMANDE 1                      // on attend le doigt sur l'écran
#define MAJ_ACCORD  2                      // acceptée, le fichier va arriver
#define MAJ_RECOIT  3
#define MAJ_ECRIT   4
#define MAJ_FINIE   5
int majEtat = MAJ_RIEN, majPart = 0;       // majPart : avancement en %
unsigned long majFin = 0;                  // la demande expire à cet instant
String majCle, majVersion;                 // clé de la demande en cours, version annoncée

void majChange(int etat, unsigned long duree = 0) { majEtat = etat; majFin = millis() + duree; viewRedraw = true; }

void drawMaj() {
  Rgb c = majEtat == MAJ_FINIE ? VERT : TEAM_DEF[0];
  fond(CIEL, OMBRE);
  if (majEtat == MAJ_DEMANDE) {
    couronne(240, 240, 224, 232, TEAM_DEF[1], 255, 12);
    texte(F46, "Mise à jour", 240, 150, BLANC);
    if (majVersion != "") texte(F34, "Version " + majVersion, 240, 196, GRIS);
    boite(90, 232, 300, 70, 18, TEAM_DEF[1]);
    texte(F34, "Touche l'écran", 240, 278, encre(TEAM_DEF[1]));
    texte(F26, "pour l'installer", 240, 338, BLANC);
    texte(F26, "Glisse pour refuser", 240, 388, GRIS);
  } else if (majEtat == MAJ_ECRIT) {                   // prévient avant d'éteindre
    couronne(240, 240, 224, 232, TEAM_DEF[0], 255, 12);
    texte(F46, "Installation", 240, 170, BLANC);
    texte(F34, "L'écran va s'éteindre", 240, 232, BLANC);
    texte(F34, "environ 10 secondes", 240, 272, BLANC);
    texte(F34, "Ne débranche pas", 240, 338, JAUNE);
  } else {
    arc(-180, 180, 228, 10, BLANC, 34);
    if (majPart > 0) arc(0, 3.6f * majPart, 228, 10, c, 255, 14);
    texte(F124, String(majPart) + "%", 240, 236, BLANC);
    texte(F46, majEtat == MAJ_FINIE ? "Terminé" : "Mise à jour", 240, 306, BLANC);
    texte(F26, majEtat == MAJ_FINIE ? "L'écran redémarre" : "Réception du fichier", 240, 350, GRIS);
  }
  montre();
}

// Choisit la page : mise à jour > but > fin de match > poteau, arrêt, démolition > score en direct > rang
void updateView() {
  unsigned long now = millis();
  if (liveOn && now - liveLast > LIVE_TIMEOUT) liveOn = false;
  int want = majEtat ? V_MAJ : now < goalUntil ? V_GOAL : now < endUntil ? V_END : liveOn && now < popUntil ? V_POP : liveOn ? V_LIVE : V_RANK;
  bool neuf = want != view || viewRedraw;
  if (neuf) {
    if (want == V_RANK && view != V_RANK) { defaultColors(); lastRot = now; }
    view = want;
    viewRedraw = false;
    viewT0 = now;
  }
  unsigned long t = now - viewT0;
  // durée d'animation de chaque page ; ensuite, plus rien n'est redessiné
  unsigned long anim = view == V_GOAL ? 4000 : view == V_END ? 8000 : view == V_POP ? 950 : view == V_RANK && pageNo != P_LAST5 ? 800 : 0;
  static bool finie = false;
  if (neuf) finie = false;
  bool dessine = neuf || (view == V_LIVE && liveDirty);
  if (view == V_RANK && now < rankUpUntil) { dessine = dessine || now - lastDraw > 45; finie = false; }
  else if (anim && !finie && now - lastDraw > 45) { dessine = true; finie = t > anim; }
  bool page = dessine;                                 // la page elle-même a changé
  static bool lum = false;                             // luminosité : redessine pendant le réglage, puis une fois pour l'effacer
  if (now < lumJusque ? now - lastDraw > 80 : lum) dessine = true;   // moins d'images pendant le réglage : la mémoire respire
  if (!dessine) return;
  lum = now < lumJusque;
  if (!page && propreOk) {                             // seule la luminosité bouge : on repart de la page gardée
    memcpy(px, propre, N480 * N480 * 2);
    montre();
    return;
  }
  bool complet = neuf || propreOk || now < lumJusque;  // page nouvelle, ou réglage de luminosité encore à l'image
  propreOk = false;
  liveDirty = false;
  if (view == V_MAJ) drawMaj();
  else if (view == V_GOAL) drawGoal(neuf ? 0 : t);
  else if (view == V_END) drawEnd(t);
  else if (view == V_POP) drawPop(neuf ? 0 : t);
  else if (view == V_LIVE) drawLive(complet);
  else drawScreen(t);
}

// ---------- LED ----------
// Elles suivent la page affichée : but, fin de match, action, match en cours ou rang
bool demarre = true;                       // jusqu'à la fin de setup()

void updateLeds() {
  static unsigned long last = 0;
  unsigned long now = millis();
  if (!LED_NB || now - last < 20 || !ledPret() || !ecranPause()) return;   // entre deux images, pour ne pas gêner l'écran
  last = now;

  const int n = max(1, LED_NB);
  static uint32_t c[max(1, LED_NB)];
  auto teinte = [](Rgb v, float k) { return (uint32_t)(v.r * k) << 16 | (uint32_t)(v.g * k) << 8 | (uint32_t)(v.b * k); };
  auto toutes = [&](uint32_t v) { for (int i = 0; i < n; i++) c[i] = v; };
  float lente = .6f + .4f * (.5f + .5f * sinf(now / 900.f)), vive = .15f + .85f * (.5f + .5f * sinf(now / 160.f));
  unsigned long t = now - viewT0;

  if (demarre) {                                              // démarrage : une traînée bleue et une orange qui tournent
    int tete = (now / 60) % n;
    for (int i = 0; i < n; i++) {
      int recul = (tete - i + n) % n, moitie = max(1, (n + 1) / 2);
      c[i] = teinte(TEAM_DEF[recul >= moitie], 1.f - .75f * (recul % moitie) / moitie);
    }
  } else if (setupMode) toutes(teinte(TEAM_DEF[1], lente));   // réglage du Wi-Fi : orange
  else if (view == V_MAJ) {                                   // mise à jour : orange en attendant le doigt, puis se remplit
    if (majEtat == MAJ_DEMANDE) toutes(teinte(TEAM_DEF[1], lente));
    else for (int i = 0; i < n; i++) c[i] = i * 100 < majPart * n ? teinte(majEtat == MAJ_FINIE ? VERT : TEAM_DEF[0], 1) : 0;
  } else if (view == V_GOAL || view == V_END) {
    Rgb v = view == V_GOAL ? team[goalTeam] : endWin ? VERT : ROUGE;
    if (view == V_GOAL ? goalMine : endWin) {                 // mon but, victoire : éclairs et deux points qui tournent
      bool on = (now / 90) % 2;
      int tete = (now / 35) % n;
      for (int i = 0; i < n; i++) c[i] = on || i == tete || i == (tete + n / 2) % n ? teinte(v, 1) : 0;
    } else toutes(teinte(v, vive));                           // autre but, défaite : pulsation
  } else if (view == V_POP) {
    if (popType == 1) toutes((now / 60) % 2 ? teinte(BLANC, 1) : 0);                                      // poteau : éclairs
    else if (popType == 2) for (int i = 0; i < n; i++) c[i] = (unsigned long)i * 600 <= t * n ? teinte(VERT, 1) : 0;   // arrêt : se remplit
    else for (int i = 0; i < n; i++) c[i] = random(3) ? 0 : teinte({255, 70, 40}, 1);                     // démolition : crépite
  } else if (view == V_LIVE && myTeam >= 0) toutes(teinte(team[myTeam], lente));   // en match : couleur de mon équipe
  else if (now < rankUpUntil) for (int i = 0; i < n; i++) {
    int h = (now * 40 + i * 65536UL / n) % 65536 * 1530 / 65536, x = h % 255;      // 6 parts de 255 teintes
    const Rgb a[] = {{255, (uint8_t)x, 0}, {(uint8_t)(255 - x), 255, 0}, {0, 255, (uint8_t)x}, {0, (uint8_t)(255 - x), 255}, {(uint8_t)x, 0, 255}, {255, 0, (uint8_t)(255 - x)}};
    c[i] = teinte(a[h / 255], 1);
  }   // montée de rang : arc-en-ciel
  else toutes(teinte({RANK_RGB[d.rank][0], RANK_RGB[d.rank][1], RANK_RGB[d.rank][2]}, lente));             // couleur du rang

  uint32_t somme = 0;                                         // une couleur à fond (255) prend environ 20 mA
  for (int i = 0; i < n; i++) {
    auto g = [&](int d) { return (uint32_t)(powf((c[i] >> d & 255) / 255.f, 2.6f) * 255 + .5f); };   // couleurs fidèles à l'œil
    uint32_t r = g(16), v = g(8), b = g(0);
    c[i] = r << 16 | v << 8 | b;
    somme += r + v + b;
  }
  float k = d.ledBright / 100.f, ma = somme * 20.f / 255;     // 100 % = le courant maximum : le réglage agit sur toute sa plage
  if (ma > LED_MA) k *= LED_MA / ma;
  static uint32_t vu[max(1, LED_NB)];
  static unsigned long envoi = 0;
  bool change = now - envoi > 1000;                           // sinon, rien n'est envoyé si rien n'a changé
  for (int i = 0; i < n; i++) {
    uint32_t v = teinte({(uint8_t)(c[i] >> 16), (uint8_t)(c[i] >> 8), (uint8_t)c[i]}, k);
    if (v != vu[i]) { vu[i] = v; change = true; }
    ledCouleur(i, v);
  }
  if (change) { envoi = now; ledEnvoie(); }
}

void attends(unsigned long ms) {           // comme delay(), en gardant les LED animées
  unsigned long t0 = millis();
  do { updateLeds(); delay(1); } while (millis() - t0 < ms);
}

void redemarre() {                         // éteint les LED et libère leur broche
  if (LED_NB) {
    delay(5);
    for (int i = 0; i < LED_NB; i++) ledCouleur(i, 0);
    ledEnvoie();
    delay(5);
    gpio_reset_pin((gpio_num_t)PIN_LED);
  }
  ESP.restart();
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
       ",\"ip\":\"" + jsonText(ipText) + "\",\"setup\":" + (setupMode ? "true" : "false") + ",\"wifi\":\"" + jsonText(setupMode ? String("") : WiFi.SSID()) + "\",\"sd\":" + (sdOk ? "true" : "false") + ",\"led\":" + (LED_NB ? "true" : "false") + ",\"maj\":true,\"ver\":\"" + VERSION +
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
    montrePage();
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
    if (server.arg("late") != "1") { endM = m; endOk = true; }
    if (server.arg("late") == "1") {                 // reçu en retard : enregistré, sans animation
      server.send(200, "text/plain", "ok");
      return;
    }
  }
  if ((t == "win" || t == "loss") && !server.hasArg("ts")) endOk = false;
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
  } else if (t == "goal") {
    bool mine = server.arg("mine") == "1";
    bool orange = server.arg("team") == "1";
    popUntil = 0;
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
    endWin = true; liveOn = false; goalUntil = 0; endUntil = millis() + 8000; viewRedraw = true;
  } else if (t == "loss") {
    if (server.hasArg("b")) { scB = server.arg("b").toInt(); scO = server.arg("o").toInt(); }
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
      if (pageNo >= P_STATS) montrePage();
      break;
    }
  server.send(200, "text/plain", "ok");
}

void handleHistClear() {
  histN = 0;
  recHit = {}; recGoal = {};
  memset(tot, 0, sizeof(tot));
  saveHist();
  if (pageNo >= P_STATS) montrePage();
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
  montrePage();
  lastRot = millis();
  if (d.rank * 10 + d.tier > oldScore) rankUpUntil = millis() + 4000;
  handleApi();                                       // renvoie l'état à jour (JSON)
}

// Image du rang pour la page web : /icon?r=4&t=2 (carte SD, sinon celle du programme)
void handleIcon() {
  int r = constrain(server.arg("r").toInt(), 0, NRANKS - 1);
  int t = constrain(server.arg("t").toInt(), 1, 3);
  server.sendHeader("Cache-Control", "max-age=86400");      // le navigateur la garde 1 jour
  String fn = sdIconPath(r, r == 7 ? 1 : t);
  File f;
  if (fn != "") f = SD_MMC.open(fn, FILE_READ);
  if (f) { server.streamFile(f, "image/png"); f.close(); return; }
  const Fichier& i = ICONES[r == 7 ? 21 : r * 3 + t - 1];
  server.send_P(200, "image/png", (const char*)i.d, i.n);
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
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) attends(250);
  return WiFi.status() == WL_CONNECTED;
}

void drawSetup(int etape) {                // QR codes : rejoindre le réseau, puis ouvrir la page
  fond(CIEL, OMBRE);
  couronne(240, 240, 224, 232, TEAM_DEF[1], 255, 12);
  bool rate = wifiSsid != "" && etape == 0;
  texte(F34, rate ? "Wi-Fi introuvable" : "Réglage du Wi-Fi", 240, 76, rate ? Rgb{255, 150, 40} : BLANC);
  const uint8_t* q = etape ? QR_PAGE : QR_WIFI;
  int n = etape ? QR_PAGE_N : QR_WIFI_N, k = 200 / n, w = n * k + 24, x0 = 240 - n * k / 2, y0 = 206 - n * k / 2;
  if (etape || String(AP_PASS) == "goaldock") {
    boite(240 - w / 2, 206 - w / 2, w, w, 12, BLANC);
    for (int y = 0; y < n * k; y++) for (int x = 0; x < n * k; x++) if (q[y / k * n + x / k]) point(x0 + x, y0 + y, {0, 0, 0}, 255);
  }
  texte(F34, etape ? "2. Scanne pour ouvrir" : "1. Scanne pour rejoindre", 240, 358, BLANC);
  texte(F26, etape ? String("ou ouvre 192.168.4.1") : String("ou réseau ") + AP_SSID, 240, 392, GRIS);
  texte(F26, etape ? String("et choisis ton Wi-Fi") : String("mot de passe ") + AP_PASS, 240, 422, GRIS);
  montre();
}

void startWifi() {
  Preferences p;
  p.begin("wifi", false);
  wifiSsid = p.getString("ssid", "");
  wifiPass = p.getString("pass", "");
  p.end();
  if (tryWifi(wifiSsid, wifiPass) || tryWifi(WIFI_SSID, WIFI_PASS)) {
    ipText = WiFi.localIP().toString();
    if (MDNS.begin(NOM)) ipText = String(NOM) + ".local  " + ipText;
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
  redemarre();
}

// ---------- Mise à jour par Wi-Fi ----------
// 1. Le site demande (POST /maj/demande) ; 2. on touche l'écran pour accepter ; 3. le site envoie le fichier (POST /maj).
// Il faut donc être devant l'écran : personne d'autre sur le réseau ne peut changer son programme.
// Le fichier est d'abord reçu en entier en PSRAM et vérifié. Il est ensuite écrit à côté du programme actuel,
// qui reste intact : si le nouveau ne démarre pas, l'ESP32 reprend l'ancien (voir verifyRollbackLater).
uint8_t* majBuf = nullptr;
size_t majTaille = 0, majRecu = 0;
bool majValable = false;                   // l'envoi en cours porte la bonne clé
String majErreur;

void majTexte(int code, const String& t) { server.send(code, "text/plain; charset=utf-8", t); }

void majArrete() { free(majBuf); majBuf = nullptr; majValable = false; majCle = ""; majChange(MAJ_RIEN); }

void majMontre(int part) {                 // pendant l'envoi et l'écriture, loop() ne tourne pas
  majPart = part;
  drawMaj();
  ecranRecale();
}

void handleMajDemande() {                  // l'en-tête X-GoalDock empêche un autre site web d'envoyer la demande
  if (server.header("X-GoalDock") == "") return majTexte(403, "Demande refusée.");
  if (setupMode) return majTexte(409, "Connecte d'abord l'écran à ton Wi-Fi.");
  if (liveOn) return majTexte(409, "Un match est en cours. Réessaie quand il est fini.");
  if (majEtat) return majTexte(409, "Une mise à jour est déjà demandée. Réessaie dans une minute.");
  char cle[33];
  snprintf(cle, sizeof(cle), "%08lx%08lx%08lx%08lx", (unsigned long)esp_random(), (unsigned long)esp_random(), (unsigned long)esp_random(), (unsigned long)esp_random());
  majCle = cle;
  majVersion = "";
  for (char c : server.arg("v").substring(0, 12)) if (isdigit(c) || c == '.') majVersion += c;
  majPart = 0;
  majChange(MAJ_DEMANDE, 60000);
  majTexte(200, majCle);
}

void handleMajEtat() {
  bool moi = majCle != "" && server.header("X-GoalDock") == majCle;
  majTexte(200, moi && majEtat == MAJ_DEMANDE ? "attend" : moi && majEtat == MAJ_ACCORD ? "ok" : "non");
}

void majRecoit() {                         // appelée pour chaque morceau du fichier
  HTTPRaw& r = server.raw();
  if (r.status == RAW_START) {
    majValable = majEtat == MAJ_ACCORD && majCle != "" && server.header("X-GoalDock") == majCle;
    if (!majValable) return;
    const esp_partition_t* place = esp_ota_get_next_update_partition(nullptr);
    int n = server.clientContentLength();
    majRecu = 0; majTaille = 0; majErreur = "";
    if (!place) majErreur = "Cette carte n'a pas de place pour les mises à jour : règle Partition Scheme comme dans le guide.";
    else if (n < 100000 || (size_t)n > place->size) majErreur = "Ce fichier n'a pas la bonne taille.";
    else if (!(majBuf = (uint8_t*)ps_malloc(n))) majErreur = "Pas assez de mémoire. Redémarre l'écran, puis réessaie.";
    else majTaille = n;
    majChange(MAJ_RECOIT);
    view = V_MAJ;
    majMontre(0);
  } else if (!majValable) return;
  else if (r.status == RAW_WRITE) {
    if (!majBuf || majRecu + r.currentSize > majTaille) return;
    memcpy(majBuf + majRecu, r.buf, r.currentSize);
    majRecu += r.currentSize;
    int part = majRecu * 50 / majTaille;             // réception : première moitié
    if (part >= majPart + 5) majMontre(part);
    updateLeds();
  } else if (r.status == RAW_ABORTED) majArrete();   // connexion coupée : rien n'a été écrit
}

bool majInstalle() {
  uint32_t desc = 0;
  if (majRecu == majTaille && majTaille > 256) memcpy(&desc, majBuf + 32, 4);
  if (majErreur != "") return false;
  if (majRecu != majTaille) { majErreur = "Le fichier est arrivé incomplet. Réessaie."; return false; }
  // un programme (0xE9) pour ESP32-S3 (9), sans le démarreur (0xABCD5432), et bien celui de l'écran rond
  if (majBuf[0] != 0xE9 || majBuf[12] != 9 || desc != 0xABCD5432 || !memmem(majBuf, majTaille, MARQUE, strcspn(MARQUE, ":") + 1)) {
    majErreur = "Ce fichier n'est pas une mise à jour de l'écran rond.";
    return false;
  }
  majEtat = MAJ_ECRIT;
  majMontre(50);
  attends(3000);                                     // le temps de lire
  ecranLumiere(0);                                   // l'écriture en flash casse l'image : écran éteint, les LED montrent l'avancement
  bool ok = Update.begin(majTaille);
  for (size_t i = 0; ok && i < majTaille; i += 65536) {
    size_t n = min((size_t)65536, majTaille - i);
    ok = Update.write(majBuf + i, n) == n;
    majPart = 50 + (i + n) * 49 / majTaille;
    updateLeds();
  }
  if (ok) ok = Update.end();                         // vérifie l'empreinte du programme avant de le choisir
  if (!ok) { majErreur = String("L'écriture a échoué (") + Update.errorString() + "). L'ancienne version reste en place."; Update.abort(); }
  else { majEtat = MAJ_FINIE; majPart = 100; }
  ecranRecale();                                     // image remise en place avant de rallumer
  if (ok) drawMaj();
  attends(100);
  applyBrightness();
  return ok;
}

void handleMaj() {                         // fichier reçu : vérifie, écrit, redémarre
  if (!majValable) return majTexte(403, "Accord expiré. Recommence la mise à jour.");
  if (!majInstalle()) {
    majTexte(400, majErreur);
    majArrete();
    return;
  }
  majTexte(200, "ok");
  attends(2000);
  redemarre();
}

// Le nouveau programme n'est gardé qu'après 10 secondes de marche : s'il plante avant, l'ESP32 reprend l'ancien
extern "C" bool verifyRollbackLater() { return true; }
bool majEnEssai() {                        // premier démarrage après une mise à jour par Wi-Fi
  esp_ota_img_states_t e;
  return esp_ota_get_state_partition(esp_ota_get_running_partition(), &e) == ESP_OK && e == ESP_OTA_IMG_PENDING_VERIFY;
}
void majConfirme() {
  static bool fait = false;
  static unsigned long t0 = millis();
  if (fait || millis() - t0 < 10000) return;
  fait = true;
  if (!majEnEssai()) return;
  esp_ota_mark_app_valid_cancel_rollback();
  ecranRecale();
}

void handleNotFound() {
  if (setupMode) {                        // portail de réglage
    server.sendHeader("Location", "http://192.168.4.1/wifi");
    server.send(302, "text/plain", "");
  } else server.send(404, "text/plain", "page inconnue");
}

// ---------- Doigt : gauche ou toucher = page suivante, droite = page précédente, haut et bas = luminosité ----------
void pageSuivante(int sens) {
  for (int k = 1; k < NPAGES; k++) {
    int n = (pageNo + sens * k + NPAGES * NPAGES) % NPAGES;
    if (!pageVisible(n)) continue;
    pageNo = n;
    if (n < P_STATS) { storeMode(); loadMode(n); }
    montrePage();
    break;
  }
  lastRot = millis();
}

void doigt() {
  static unsigned long last = 0, vu = 0;
  static bool pose = false, vertical = false;
  static int x0, y0, x1, lum0;
  static unsigned long debut = 0;                    // moment où le doigt s'est posé
  if (millis() - last < 12) return;
  last = millis();
  int x, y, e = tactileLit(x, y);
  if (e == 1) {
    if (!pose) { pose = true; vertical = false; x0 = x; y0 = y; debut = millis(); }
    x1 = x; vu = millis();
    if (!vertical && abs(y - y0) > 30 && abs(y - y0) > abs(x - x0) * 3 / 2) { vertical = true; y0 = y; lum0 = d.bright; }
    if (vertical) {                                  // 300 points de course = toute la plage
      d.bright = constrain(lum0 + (y0 - y) / 3, 5, 100);
      applyBrightness();
      lumJusque = millis() + 900;
    }
  } else if (pose && (e == 0 || millis() - vu > 150)) {
    pose = false;
    if (view == V_MAJ) {                             // doigt posé après l'apparition de la demande : toucher accepte, glisser refuse
      if (majEtat != MAJ_DEMANDE || (long)(debut - viewT0) < 400) return;
      if (vertical || abs(x1 - x0) > 45) majArrete(); else majChange(MAJ_ACCORD, 30000);
      return;
    }
    if (vertical) { lumAEnregistrer = millis() + 2500; pauseRot = millis() + 5000; return; }   // enregistrée plus tard, une seule fois
    if (view != V_RANK) return;
    pauseRot = millis() + 20000;                     // laisse le temps de lire
    pageSuivante(x1 - x0 > 45 ? -1 : 1);
  }
}

// ---------- Démarrage et boucle ----------
void setup() {
  Serial.begin(115200);
  bool ok = carteInit();
  if (!ok || !dessinInit()) {
    Serial.println("Écran non démarré : PSRAM réglée sur OPI PSRAM ?");
    if (majEnEssai()) esp_ota_mark_app_invalid_rollback_and_reboot();   // après une mise à jour : reprend l'ancienne version
    while (true) delay(1000);
  }
  loadData();
  loadHist();                                  // matchs enregistrés
  drawBoot("Connexion au Wi-Fi…");
  applyBrightness();
  sdOk = sdInit();
  if (LED_NB) ledInit();                    // après l'écran et la carte SD, pour que rien ne reprenne la broche
  attends(80);                                 // les LED s'allument dès maintenant
  if (sdOk && SD_MMC.exists("/boot.png")) mBoot = imageSd("/boot.png");   // image de démarrage facultative
  unsigned long t0 = millis();
  if (mBoot.p) drawBootSd("");
  startWifi();
  if (mBoot.p && millis() - t0 < 3000) attends(3000 - (millis() - t0));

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
  server.on("/maj/demande", HTTP_POST, handleMajDemande);   // mise à jour par Wi-Fi
  server.on("/maj/etat", handleMajEtat);
  server.on("/maj", HTTP_POST, handleMaj, majRecoit);
  static const char* entetes[] = {"X-GoalDock"};
  server.collectHeaders(entetes, 1);
  server.on("/event", handleEvent);            // effets de match (RL Bridge)
  server.begin();

  if (!setupMode) {                            // adresses du site
    attends(1500);
    if (mBoot.p) drawBootSd(adresse() + "  " + WiFi.localIP().toString());
    else drawBoot(adresse(), WiFi.localIP().toString());
    attends(4000);
  }
  free(mBoot.p);
  mBoot.p = nullptr;
  demarre = false;
  viewT0 = millis();
  viewRedraw = true;
}

void loop() {
  server.handleClient();
  majConfirme();
  if ((majEtat == MAJ_DEMANDE || majEtat == MAJ_ACCORD) && (long)(millis() - majFin) > 0) majArrete();   // sans réponse
  updateLeds();
  if (setupMode) {                                   // en attente du choix du Wi-Fi
    static int etape = -1;
    int e = WiFi.softAPgetStationNum() > 0;          // 0 : rejoindre le réseau, 1 : ouvrir la page
    if (e != etape) { etape = e; drawSetup(e); }
    dns.processNextRequest();
    // box peut-être encore en train de démarrer : nouvel essai toutes les 5 min si personne n'est connecté
    if (wifiSsid != "" && millis() > 300000UL && e == 0) redemarre();
    return;
  }
  doigt();
  updateView();
  if (lumAEnregistrer && millis() > lumAEnregistrer && millis() > lumJusque + 300) {   // doigt levé et réglage effacé
    lumAEnregistrer = 0;
    prefs.begin("rlrank", false);
    prefs.putInt("bright", d.bright);                  // seulement la luminosité, pas tous les réglages
    prefs.end();
    ecranRecale();
  }
  static unsigned long recale = 0;                   // image fixe : recalée toutes les 2 secondes
  if (millis() - recale > 2000) { recale = millis(); ecranRecale(); }                                      // score, but, fin de match ou rang
  if (view == V_RANK && millis() > pauseRot && millis() - lastRot > (unsigned long)rotSec * 1000UL && millis() > rankUpUntil)
    pageSuivante(1);
}
