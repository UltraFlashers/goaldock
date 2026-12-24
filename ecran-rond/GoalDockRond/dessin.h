// Moteur de dessin de l'écran rond : formes lissées, dégradés, lettres et images transparentes.
// Tout est dessiné dans « px », une image de 480 x 480 points en 565.
#pragma once
#pragma GCC optimize("O2")              // vitesse plutôt que taille, pour tout le dessin
#include <Arduino.h>
#include <PNGdec.h>
#include "images.h"
#define N480 480

struct Rgb { uint8_t r, g, b; };
struct Img { int w, h; uint8_t* p; };    // 4 octets par point : rouge, vert, bleu, transparence (ou lumière)

static uint16_t* px = nullptr;
static const uint8_t TRAME[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};   // évite les paliers dans les dégradés

static inline uint16_t c565(int r, int g, int b) { return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3; }
static inline uint16_t tramee(int x, int y, int r, int g, int b) {
  int t = TRAME[y & 3][x & 3];
  return c565(min(255, r + (t >> 1)), min(255, g + (t >> 2)), min(255, b + (t >> 1)));
}
static inline void melange(uint16_t* d, int r, int g, int b, int a) {   // a : 0 à 255
  if (a <= 0) return;
  if (a >= 255) { *d = c565(r, g, b); return; }
  int v = *d, R = (v >> 8) & 0xF8, G = (v >> 3) & 0xFC, B = (v << 3) & 0xF8;
  R |= R >> 5; G |= G >> 6; B |= B >> 5;
  *d = c565(R + (r - R) * a / 255, G + (g - G) * a / 255, B + (b - B) * a / 255);
}
static inline void point(int x, int y, Rgb c, int a) { if (x >= 0 && y >= 0 && x < N480 && y < N480) melange(px + y * N480 + x, c.r, c.g, c.b, a); }
static Rgb mixe(Rgb a, Rgb b, float t) {
  t = constrain(t, 0.f, 1.f);
  return {(uint8_t)(a.r + (b.r - a.r) * t), (uint8_t)(a.g + (b.g - a.g) * t), (uint8_t)(a.b + (b.b - a.b) * t)};
}

// Fond : dégradé du centre (cx, cy) vers le bord ; t0 = part du rayon où il commence
static void fond(Rgb c, Rgb bord, int cy = 240, float t0 = 0, int R = 240) {
  static uint16_t lut[8][512];             // couleurs prêtes, une ligne par valeur de trame
  for (int i = 0; i < 512; i++) {
    Rgb v = mixe(c, bord, (sqrtf(i / 256.f) - t0) / (1 - t0));
    for (int t = 0; t < 8; t++) lut[t][i] = c565(min(255, v.r + t), min(255, v.g + (t >> 1)), min(255, v.b + t));
  }
  uint32_t k = (256u << 16) / (uint32_t)(R * R);
  for (int y = 0; y < N480; y++) {
    int dy = y - cy;
    uint16_t* d = px + y * N480;
    const uint16_t* l[4];
    for (int i = 0; i < 4; i++) l[i] = lut[TRAME[y & 3][i] >> 1];
    uint32_t q = (240 * 240 + dy * dy) * k;            // avance de point en point, sans multiplication
    int32_t pas = -479 * (int32_t)k;
    for (int x = 0; x < N480; x++) {
      d[x] = l[x & 3][min((uint32_t)511, q >> 16)];
      q += pas; pas += 2 * k;
    }
  }
}

// Disque ou couronne lissés, avec halo facultatif ; r0 = 0 pour un disque plein
static void couronne(float cx, float cy, float r0, float r1, Rgb c, int a = 255, int halo = 0) {
  float R = r1 + halo + 1;
  for (int y = max(0, (int)(cy - R)); y <= min(N480 - 1, (int)(cy + R) + 1); y++) {
    float dy = y - cy, in = r0 - halo - 1;
    float w2 = R * R - dy * dy;
    if (w2 < 0) continue;
    int w = (int)sqrtf(w2) + 1, v = in > 0 && in * in > dy * dy ? (int)sqrtf(in * in - dy * dy) - 1 : -1;
    for (int x = max(0, (int)cx - w); x <= min(N480 - 1, (int)cx + w); x++) {
      if (v > 0 && x > cx - v && x < cx + v) { x = (int)(cx + v); continue; }   // saute le creux
      float dx = x - cx, r = sqrtf(dx * dx + dy * dy), d = r0 > 0 ? max(r0 - r, r - r1) : r - r1;
      if (d <= -.5f) point(x, y, c, a);
      else {
        float k = constrain(.5f - d, 0.f, 1.f);
        if (halo && d < halo) { float h = 1 - d / halo; k = max(k, h * h * .55f); }
        point(x, y, c, (int)(k * a));
      }
    }
  }
}
static void disque(float cx, float cy, float r, Rgb c, int a = 255) { couronne(cx, cy, 0, r, c, a); }

// Arc au bord de l'écran, bouts ronds ; angles en degrés, 0 en haut, sens horaire
static void arc(float a0, float a1, float r, float ep, Rgb c, int a = 255, int halo = 0) {
  if (a1 <= a0) return;
  float s0 = (a0 - 90) * DEG_TO_RAD, s1 = (a1 - 90) * DEG_TO_RAD, e = ep / 2;
  float x0 = cosf(s0), y0 = sinf(s0), x1 = cosf(s1), y1 = sinf(s1);
  bool grand = a1 - a0 > 180;
  float R = r + e + halo + 1, in = r - e - halo - 1;
  float loin = (e + max(halo, 1)) * (e + max(halo, 1));   // au-delà des bouts, rien à dessiner
  for (int y = max(0, (int)(240 - R)); y <= min(N480 - 1, (int)(240 + R)); y++) {
    float dy = y - 240.f;
    int w = (int)sqrtf(max(0.f, R * R - dy * dy)), v = in * in > dy * dy ? (int)sqrtf(in * in - dy * dy) - 1 : -1;
    for (int x = max(0, 240 - w); x <= min(N480 - 1, 240 + w); x++) {
      if (v > 0 && x > 240 - v && x < 240 + v) { x = 240 + v; continue; }
      float dx = x - 240.f;
      bool p = x0 * dy - y0 * dx >= 0, q = dx * y1 - dy * x1 >= 0, dans = grand ? p || q : p && q;
      float d;
      if (dans) d = fabsf(sqrtf(dx * dx + dy * dy) - r);
      else {                                       // distance au bout le plus proche
        float ax = dx - x0 * r, ay = dy - y0 * r, bx = dx - x1 * r, by = dy - y1 * r;
        d = min(ax * ax + ay * ay, bx * bx + by * by);
        if (d >= loin) continue;
        d = sqrtf(d);
      }
      d -= e;
      float k = constrain(.5f - d, 0.f, 1.f);
      if (halo && d < halo && d > 0) { float h = 1 - d / halo; k = max(k, h * h * .55f); }
      point(x, y, c, (int)(k * a));
    }
  }
}

static void boite(int x, int y, int w, int h, int r, Rgb c, int a = 255) {   // rectangle à coins ronds
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) {
      float dx = max(r - .5f - i, i - (w - r - .5f)), dy = max(r - .5f - j, j - (h - r - .5f));
      int k = a;
      if (dx > 0 && dy > 0) k = (int)(a * constrain(r + .5f - sqrtf(dx * dx + dy * dy), 0.f, 1.f));
      point(x + i, y + j, c, k);
    }
}

// ---------- PNG -> mémoire ----------
static PNG png;
static uint8_t* pngDst;
static int pngCan;                       // 1 : lettres (gris), 4 : images
static int pngLigne(PNGDRAW* p) {
  uint8_t *s = p->pPixels, *d = pngDst + p->y * p->iWidth * pngCan;
  int w = p->iWidth, bpp = p->iBpp;
  if (pngCan == 1) { memcpy(d, s, w); return 1; }
  for (int x = 0; x < w; x++, d += 4) {
    d[3] = 255;
    if (p->iPixelType == PNG_PIXEL_TRUECOLOR_ALPHA) memcpy(d, s + x * 4, 4);
    else if (p->iPixelType == PNG_PIXEL_TRUECOLOR) memcpy(d, s + x * 3, 3);
    else if (p->iPixelType == PNG_PIXEL_GRAY_ALPHA) { d[0] = d[1] = d[2] = s[x * 2]; d[3] = s[x * 2 + 1]; }
    else {                                         // gris ou palette, 1 à 8 bits par point
      int v = bpp == 8 ? s[x] : (s[x * bpp / 8] >> (8 - bpp - (x * bpp) % 8)) & ((1 << bpp) - 1);
      if (p->iPixelType == PNG_PIXEL_INDEXED) { memcpy(d, p->pPalette + v * 3, 3); if (p->iHasAlpha) d[3] = p->pPalette[768 + v]; }
      else d[0] = d[1] = d[2] = bpp == 8 ? v : v * 255 / ((1 << bpp) - 1);
    }
  }
  return 1;
}
static bool pngFini(int can, int& w, int& h, uint8_t*& out) {
  w = png.getWidth(); h = png.getHeight();
  pngCan = can;
  out = w <= 1024 && h <= 1024 && png.getBpp() <= 8 ? (uint8_t*)ps_malloc(w * h * can) : nullptr;
  if (!out) { png.close(); return false; }
  pngDst = out;
  int rc = png.decode(nullptr, 0);
  png.close();
  if (rc == PNG_SUCCESS) return true;
  free(out); out = nullptr;
  return false;
}
static Img imageDe(const uint8_t* d, uint32_t n) {
  Img i = {0, 0, nullptr};
  if (png.openFLASH((uint8_t*)d, n, pngLigne) == PNG_SUCCESS) pngFini(4, i.w, i.h, i.p);
  return i;
}

// Image transparente centrée en (cx, cy), à l'échelle k (agrandie ou réduite en douceur)
static void image(const Img& m, float cx, float cy, float k = 1, int a = 255) {
  if (!m.p || k <= 0) return;
  float W = m.w * k, H = m.h * k;
  int x0 = (int)floorf(cx - W / 2), y0 = (int)floorf(cy - H / 2);
  for (int y = max(0, y0); y < min(N480, y0 + (int)ceilf(H)); y++)
    for (int x = max(0, x0); x < min(N480, x0 + (int)ceilf(W)); x++) {
      if (k == 1) {
        const uint8_t* s = m.p + ((y - y0) * m.w + x - x0) * 4;
        if (s[3]) melange(px + y * N480 + x, s[0], s[1], s[2], s[3] * a / 255);
        continue;
      }
      float u = (x - x0 + .5f) / k - .5f, v = (y - y0 + .5f) / k - .5f;
      int i = constrain((int)floorf(u), 0, m.w - 2), j = constrain((int)floorf(v), 0, m.h - 2);
      int fu = constrain((int)((u - i) * 256), 0, 256), fv = constrain((int)((v - j) * 256), 0, 256);
      const uint8_t *s = m.p + (j * m.w + i) * 4, *t = s + m.w * 4;
      int w0 = (256 - fu) * (256 - fv), w1 = fu * (256 - fv), w2 = (256 - fu) * fv, w3 = fu * fv;
      auto c = [&](int q) { return (int)((s[q] * w0 + s[q + 4] * w1 + t[q] * w2 + t[q + 4] * w3) >> 16); };
      melange(px + y * N480 + x, c(0), c(1), c(2), c(3) * a / 255);
    }
}

// ---------- Lettres ----------
static void policeCharge(Police& f) {
  int w, h;
  if (png.openFLASH((uint8_t*)f.png, f.taille, pngLigne) == PNG_SUCCESS) pngFini(1, w, h, f.pix);
}
static const Lettre* lettre(const Police& f, int c) {
  int a = 0, b = f.n - 1;
  while (a <= b) { int m = (a + b) / 2; if (f.l[m].c == c) return &f.l[m]; if (f.l[m].c < c) a = m + 1; else b = m - 1; }
  return nullptr;
}
static int suivant(const char*& s) {     // prochain caractère UTF-8
  uint8_t c = *s++;
  if (c < 0x80) return c;
  int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1, v = c & (0x3F >> n);
  while (n-- && (*s & 0xC0) == 0x80) v = v << 6 | (*s++ & 0x3F);
  return v;
}
static int largeur(const Police& f, const String& t) {
  int w = 0;
  for (const char* s = t.c_str(); *s;) { const Lettre* l = lettre(f, suivant(s)); if (l) w += l->av; }
  return w;
}
// y = ligne de base ; al : 0 centré, -1 à gauche, 1 à droite
static void texte(const Police& f, const String& t, int x, int y, Rgb c, int al = 0, int a = 255) {
  if (!f.pix) return;
  x -= al == 0 ? largeur(f, t) / 2 : al > 0 ? largeur(f, t) : 0;
  for (const char* s = t.c_str(); *s;) {
    const Lettre* l = lettre(f, suivant(s));
    if (!l) continue;
    for (int j = 0; j < l->h; j++) {
      int Y = y + l->dy + j;
      if (Y < 0 || Y >= N480) continue;
      const uint8_t* q = f.pix + (l->y + j) * f.W + l->x;
      for (int i = 0; i < l->w; i++) {
        int X = x + l->dx + i;
        if (q[i] && X >= 0 && X < N480) melange(px + Y * N480 + X, c.r, c.g, c.b, q[i] * a / 255);
      }
    }
    x += l->av;
  }
}
// Prend la plus grande police de la liste qui tient dans la largeur donnée
static void texteMax(std::initializer_list<const Police*> fs, const String& t, int x, int y, int larg, Rgb c) {
  const Police* f = nullptr;
  for (const Police* p : fs) { f = p; if (largeur(*p, t) <= larg) break; }
  texte(*f, t, x, y, c);
}
