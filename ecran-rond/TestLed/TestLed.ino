/*
  Test des LED de l'écran rond : la couleur montre sur quelle broche est branché le fil de données (DIN).
    VERT = IO0 (GPIO0), la broche de GoalDockRond    ROUGE = TXD (GPIO43)    BLEU = RXD (GPIO44)
  Les LED clignotent chaque seconde. L'écran reste noir pendant ce test, c'est normal.
  Réglages de l'IDE Arduino : les mêmes que pour GoalDockRond. Aucune bibliothèque à installer.
  Ensuite, téléverser de nouveau GoalDockRond pour retrouver l'écran.
*/
const int NB = 15;                                   // nombre de LED
const uint8_t FORCE = 40;                            // lumière faible : environ 50 mA en tout
struct Broche { uint8_t pin, r, v, b; const char* nom; };
const Broche B[] = {{43, FORCE, 0, 0, "TXD (GPIO43) : rouge"}, {0, 0, FORCE, 0, "IO0 (GPIO0) : vert"}, {44, 0, 0, FORCE, "RXD (GPIO44) : bleu"}};

void envoie(const Broche& p, bool allume) {
  static rmt_data_t d[NB * 24];
  const uint8_t c[3] = {p.v, p.r, p.b};              // ordre des WS2812B : vert, rouge, bleu
  int n = 0;
  for (int i = 0; i < NB; i++)
    for (int k = 0; k < 3; k++)
      for (int bit = 7; bit >= 0; bit--) {
        bool un = allume && (c[k] >> bit & 1);
        d[n].level0 = 1; d[n].duration0 = un ? 8 : 3;   // pas de 0,1 µs
        d[n].level1 = 0; d[n].duration1 = un ? 4 : 9;
        n++;
      }
  if (!rmtWrite(p.pin, d, n, 100)) Serial.printf("Envoi raté sur %s\n", p.nom);
}

void setup() {
  Serial.begin(115200);
  for (const Broche& p : B)
    if (!rmtInit(p.pin, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_1, 10000000)) Serial.printf("Broche refusée : %s\n", p.nom);
}

void loop() {
  static bool allume = false;
  allume = !allume;
  for (const Broche& p : B) envoie(p, allume);
  Serial.println(allume ? "LED allumées : rouge = TXD, vert = IO0, bleu = RXD" : "LED éteintes");
  delay(allume ? 1000 : 300);
}
