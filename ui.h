/*
 * Questo file fa parte del progetto Pic20.
 *
 * Copyright (C) 2026 Ivan Vettori
 *
 * Questo file è opera originale dell'autore e viene rilasciato
 * sotto licenza GNU General Public License v3.0.
 * Puoi ridistribuirlo e/o modificarlo secondo i termini della GPLv3.
 *
 * Questo programma è distribuito nella speranza che sia utile,
 * ma SENZA ALCUNA GARANZIA; senza neppure la garanzia implicita
 * di COMMERCIABILITÀ o IDONEITÀ PER UN PARTICOLARE SCOPO.
 * Vedi la licenza GPLv3 per maggiori dettagli.
 */
#pragma once
#include <Arduino.h>
#include <TFT_eSPI.h>
#include <TJpg_Decoder.h>
#include "config.h"
#include "vfs.h"
#include "d64.h"
#include "emu.h"
#include "Pic20Logo.h"

// Menu nello stile di Pic20: sfondo bianco, testo blu, voce selezionata = barra blu con testo bianco,
// loghi originali, copertine JPG 200x150 su campo blu con nome in ciano. Solo font 1 (setTextSize per ingrandire).
// Percorsi: /Pic20/roms  /Pic20/games/<exp>/  /Pic20/disk   (SD oppure LittleFS)

extern TFT_eSPI tft;                 // definito nello sketch

#define MAXG   96
#define MAXPRG 40000
#define MAXJPG 40000

#define UI_BG     TFT_WHITE
#define UI_FG     TFT_BLUE
#define UI_OFF    TFT_DARKGREY

static Vfs *fsList[2]; static int nFs = 0;
static char gNames[MAXG][40];
static int  gIdx[N_EXP];             // ultimo gioco selezionato per ogni espansione

// ============================================================ testo, footer, messaggi
static void drawStr(const char *s, int x, int y, int size, uint16_t col, uint8_t datum) {
  tft.setTextSize(size); tft.setTextColor(col); tft.setTextDatum(datum); tft.setTextPadding(0);
  tft.drawString(s, x, y, 1);
}
static void drawCredits() { drawStr("@IV COMMODORE VIC20 emulator", 315, 235, 1, UI_FG, BR_DATUM); }
static void drawHint(const char *h) { drawStr(h, 5, 235, 1, UI_FG, BL_DATUM); }
static void msg(const char *a, const char *b) {          // come showError di Pic20: schermo bianco, testo rosso
  tft.fillScreen(UI_BG);
  drawStr(a, 160, 120, 2, TFT_RED, MC_DATUM);
  drawStr(b, 160, 148, 1, TFT_RED, MC_DATUM);
  delay(1500);
}

// ============================================================ file system
static bool findFile(const char *path, Vfs *&fsOut) {
  for (int i = 0; i < nFs; i++) if (fsList[i]->exists(path)) { fsOut = fsList[i]; return true; }
  return false;
}
static bool loadRom(const char *name, uint8_t *dst, size_t len) {
  char p[48]; snprintf(p, sizeof(p), "%s/roms/%s", ROOT_DIR, name);
  Vfs *fs; if (!findFile(p, fs)) return false;
  File f = fs->open(p, "r"); if (!f) return false;
  size_t n = f.read(dst, len); f.close(); return n == len;
}
static uint8_t *readAlloc(Vfs *fs, const char *p, size_t &len, size_t maxlen) {
  File f = fs->open(p, "r"); size_t sz = f ? f.size() : 0;
  if (!f || sz < 3 || sz > maxlen) { if (f) f.close(); return nullptr; }
  uint8_t *b = (uint8_t *)malloc(sz); if (!b) { f.close(); return nullptr; }
  f.read(b, sz); f.close(); len = sz; return b;
}
static bool endsWith(const char *s, const char *e) {
  int a = strlen(s), b = strlen(e); if (a < b) return false; return strcasecmp(s + a - b, e) == 0;
}
static int listDir(Vfs *fs, const char *path, bool withD64) {
  int n = 0; File d = fs->open(path, "r"); if (!d) return 0;
  File e;
  while ((e = d.openNextFile()) && n < MAXG) {
    const char *nm = e.name(); const char *sl = strrchr(nm, '/'); if (sl) nm = sl + 1;
    if (!e.isDirectory() && nm[0] != '.' && nm[0] != '_' && (endsWith(nm, ".prg") || (withD64 && endsWith(nm, ".d64"))) && strlen(nm) < 39)
      strcpy(gNames[n++], nm);
    e.close();
  }
  d.close();
  for (int i = 1; i < n; i++) {                   // insertion sort
    char t[40]; strcpy(t, gNames[i]); int j = i - 1;
    while (j >= 0 && strcasecmp(gNames[j], t) > 0) { strcpy(gNames[j + 1], gNames[j]); j--; }
    strcpy(gNames[j + 1], t);
  }
  return n;
}
static void baseName(const char *file, char *out) {      // senza estensione
  strncpy(out, file, 39); out[39] = 0; char *dot = strrchr(out, '.'); if (dot) *dot = 0;
}
// cartella dei giochi per un'espansione: prima il nome nuovo (es. 08k), poi quello del vecchio Pic20 (8k)
static Vfs *gamesDir(int exp, char *out, size_t n) {
  const char *names[2] = {EXPS[exp].dir, EXPS[exp].alt};
  for (int k = 0; k < 2; k++) {
    if (!names[k]) continue;
    snprintf(out, n, "%s/games/%s", ROOT_DIR, names[k]);
    for (int i = 0; i < nFs; i++) if (fsList[i]->exists(out)) return fsList[i];
  }
  snprintf(out, n, "%s/games/%s", ROOT_DIR, EXPS[exp].dir);
  return nullptr;
}

// ============================================================ immagini JPG e loghi
static bool tftOut(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t *bmp) {
  if (y >= tft.height()) return 0;
  tft.setSwapBytes(true); tft.pushImage(x, y, w, h, bmp); return 1;
}
static void uiInit() { TJpgDec.setJpgScale(1); TJpgDec.setCallback(tftOut); }

static bool drawJpg(Vfs *fs, const char *p, int ax, int ay, int aw, int ah) {
  File f = fs->open(p, "r"); if (!f) return false;
  size_t sz = f.size(); if (!sz || sz > MAXJPG) { f.close(); return false; }
  uint8_t *b = (uint8_t *)malloc(sz); if (!b) { f.close(); return false; }
  f.read(b, sz); f.close();
  uint16_t w, h;
  if (TJpgDec.getJpgSize(&w, &h, b, sz) != JDR_OK) { free(b); return false; }
  uint8_t sc = 1; while ((w / sc > aw || h / sc > ah) && sc < 8) sc <<= 1;
  TJpgDec.setJpgScale(sc);
  int x = ax + (aw - w / sc) / 2, y = ay + (ah - h / sc) / 2;
  if (x < ax) x = ax; if (y < ay) y = ay;
  TJpgDec.drawJpg(x, y, b, sz); free(b); return true;
}
// Logo su sfondo bianco, disegnato in modo OPACO: il nero (0x0000, trasparente nell'array) viene sostituito
// col colore di sfondo in un buffer RAM e inviato a blocchi di 8 righe con una sola finestra SPI per blocco.
// (pushImage con colore trasparente apre una finestra per ogni tratto di ogni riga: troppo fragile a SPI veloce.)
static void drawLogo(int x, int y, int w, int h, const unsigned short *d) {
  static uint16_t buf[LOGO_PIC20_W * 8];
  tft.setSwapBytes(true);
  for (int r = 0; r < h; r += 8) {
    int n = (h - r < 8) ? h - r : 8, cnt = n * w; const unsigned short *s = d + r * w;
    for (int i = 0; i < cnt; i++) buf[i] = s[i] ? s[i] : 0xFFFF;
    tft.pushImage(x, y + r, w, n, buf);
  }
}
static void drawLogoBig() { drawLogo((320 - LOGO_PIC20_W) / 2, 10, LOGO_PIC20_W, LOGO_PIC20_H, logoPic20); }   // menu principale
static void drawLogoSmall() { drawLogo(5, 5, LOGO_PIC20_SMALL_W, LOGO_PIC20_SMALL_H, logoPic20_small); }       // altre schermate

// ============================================================ input (PS/2 + joystick + tasto menu)
enum { J_UP = 1, J_DOWN = 2, J_LEFT = 4, J_RIGHT = 8, J_FIRE = 16, J_MENU = 32 };
static uint8_t uiPrev = 0;
static uint8_t uiJoy() { joyPoll(); uint8_t j = joyBits; if (digitalRead(BTN_MENU) == LOW) j |= J_MENU; return j; }
// svuota la coda tasti e ignora i pulsanti ancora premuti (evita lanci istantanei dopo il click di apertura)
static void uiClear() { uih = uit = 0; uiPrev = uiJoy(); }
static int uiPoll() {
  uint8_t k; ps2Poll(); if (uiPop(k)) return k;
  static uint32_t t0 = 0, tr = 0;
  uint8_t j = uiJoy(); uint32_t now = millis(); int out = UI_NONE;
  uint8_t pr = j & ~uiPrev;
  if (pr) { t0 = now; tr = now; }
  uint8_t use = pr;
  if ((j & (J_UP | J_DOWN)) && now - t0 > 350 && now - tr > 110) { use = j & (J_UP | J_DOWN); tr = now; }
  uiPrev = j;
  if (use & J_UP) out = UI_UP; else if (use & J_DOWN) out = UI_DOWN; else if (use & J_LEFT) out = UI_LEFT;
  else if (use & J_RIGHT) out = UI_RIGHT; else if (use & J_FIRE) out = UI_OK; else if (use & J_MENU) out = UI_BACK;
  return out;
}

// ============================================================ voce di menu (barra blu / testo blu)
// h = altezza barra; center = testo centrato col cursore ">", altrimenti allineato a sinistra
static void drawBarItem(const char *t, int y, int h, bool sel, bool en, bool center) {
  tft.fillRect(0, y, 320, h, (sel && en) ? UI_FG : UI_BG);
  int ty = y + (h - 16) / 2;
  uint16_t col = !en ? UI_OFF : (sel ? TFT_WHITE : UI_FG);
  if (center) {
    if (sel && en) drawStr(">", (320 - (int)strlen(t) * 12) / 2 - 20, ty, 2, col, TC_DATUM);
    drawStr(t, 160, ty, 2, col, TC_DATUM);
  } else {
    if (sel && en) drawStr(">", 8, ty, 2, col, TL_DATUM);
    drawStr(t, 30, ty, 2, col, TL_DATUM);
  }
}

// ============================================================ menu principale
enum { ACT_BASIC = 0, ACT_GAMES, ACT_LOADBAS, ACT_RESUME, N_ACT };
static const char *const ACT_TXT[N_ACT] = {"START BASIC", "PLAY GAMES", "LOAD BASIC FILE", "RESUME"};
static int gMainSel = 0;
static int mainY(int i) { return 83 + i * 26; }          // barra alta 22 px, passo 26

static int uiMainMenu(bool resumeOk) {
  if (!resumeOk && gMainSel == ACT_RESUME) gMainSel = ACT_BASIC;
  tft.setSwapBytes(true); tft.fillScreen(UI_BG);
  drawLogoBig();
  for (int i = 0; i < N_ACT; i++) drawBarItem(ACT_TXT[i], mainY(i), 22, i == gMainSel, i != ACT_RESUME || resumeOk, true);
  drawStr("In emulation: F9 save  F10 load  F11 reset  F12 menu", 160, 215, 1, UI_FG, TC_DATUM);
  drawCredits();
  uiClear();
  for (;;) {
    int k = uiPoll();
    if (k == UI_UP || k == UI_DOWN) {
      int d = (k == UI_UP) ? -1 : 1, n = gMainSel;
      do { n = (n + d + N_ACT) % N_ACT; } while (n == ACT_RESUME && !resumeOk);
      if (n != gMainSel) {
        drawBarItem(ACT_TXT[gMainSel], mainY(gMainSel), 22, false, true, true);
        gMainSel = n;
        drawBarItem(ACT_TXT[gMainSel], mainY(gMainSel), 22, true, true, true);
      }
    } else if (k == UI_OK) {
      drawBarItem(ACT_TXT[gMainSel], mainY(gMainSel), 22, false, true, true); delay(100);
      drawBarItem(ACT_TXT[gMainSel], mainY(gMainSel), 22, true, true, true); delay(100);
      return gMainSel;
    }
    delay(4);
  }
}

// ============================================================ scelta espansione (BASIC + EXPANSION)
static int uiExpansionMenu(const char *title, int sel) {
  auto y = [](int i) { return 62 + i * 22; };
  tft.setSwapBytes(true); tft.fillScreen(UI_BG);
  drawLogoSmall();
  drawStr(title, 315, 14, 2, UI_FG, TR_DATUM);
  for (int i = 0; i < N_EXP; i++) drawBarItem(EXPS[i].label, y(i), 20, i == sel, true, true);
  drawHint("FIRE: ok  MENU: back");
  drawCredits();
  uiClear();
  for (;;) {
    int k = uiPoll();
    if (k == UI_UP || k == UI_DOWN) {
      int n = (sel + (k == UI_UP ? N_EXP - 1 : 1)) % N_EXP;
      drawBarItem(EXPS[sel].label, y(sel), 20, false, true, true);
      sel = n; drawBarItem(EXPS[sel].label, y(sel), 20, true, true, true);
    } else if (k == UI_OK) return sel;
    else if (k == UI_BACK) return -1;
    delay(4);
  }
}

// ============================================================ lista testuale (D64, programmi su disco)
static void drawCounter(int idx, int total) {
  char b[16]; snprintf(b, sizeof(b), "%d/%d", idx + 1, total);
  tft.fillRect(228, 4, 92, 18, UI_BG);
  drawStr(b, 315, 5, 2, UI_FG, TR_DATUM);
}
static int uiFileList(const char *title, const char *const *items, int n, int sel) {
  const int rows = 8; int top = 0; bool redraw = true;
  tft.setSwapBytes(true); tft.fillScreen(UI_BG);
  drawLogoSmall(); drawStr(title, 315, 36, 1, UI_FG, TR_DATUM);
  drawHint("FIRE: ok  MENU: back"); drawCredits();
  uiClear();
  for (;;) {
    if (redraw) {
      if (sel < top) top = sel; if (sel >= top + rows) top = sel - rows + 1;
      for (int i = 0; i < rows; i++) {
        int yy = 44 + i * 22;
        if (top + i < n) { char nm[24]; strncpy(nm, items[top + i], 22); nm[22] = 0; drawBarItem(nm, yy, 20, top + i == sel, true, false); }
        else tft.fillRect(0, yy, 320, 20, UI_BG);
      }
      drawCounter(sel, n); redraw = false;
    }
    int k = uiPoll();
    if (k == UI_UP) { sel = (sel + n - 1) % n; redraw = true; }
    else if (k == UI_DOWN) { sel = (sel + 1) % n; redraw = true; }
    else if (k == UI_LEFT) { sel = max(0, sel - rows); redraw = true; }
    else if (k == UI_RIGHT) { sel = min(n - 1, sel + rows); redraw = true; }
    else if (k == UI_OK) return sel;
    else if (k == UI_BACK) return -1;
    delay(4);
  }
}

// ============================================================ browser giochi con copertine
static uint8_t *pickFromD64(Vfs *fs, const char *fpath, size_t &len) {
  File f = fs->open(fpath, "r"); if (!f) { msg("CANNOT OPEN DISK", fpath); return nullptr; }
  static D64Entry ent[40]; int n = d64List(f, ent, 40);
  if (!n) { f.close(); msg("NO PRG IN DISK", ""); return nullptr; }
  static char lbl[40][20]; const char *items[40];
  for (int i = 0; i < n; i++) { strncpy(lbl[i], ent[i].name, 19); lbl[i][19] = 0; items[i] = lbl[i]; }
  int sel = 0;
  for (;;) {
    sel = uiFileList("D64 DISK", items, n, sel);
    if (sel < 0) { f.close(); return nullptr; }
    uint8_t *buf = (uint8_t *)malloc(MAXPRG); if (!buf) { msg("OUT OF MEMORY", ""); continue; }
    size_t l = d64ReadFile(f, ent[sel].t, ent[sel].s, buf, MAXPRG);
    if (l < 3) { free(buf); msg("READ ERROR", ""); continue; }
    f.close(); len = l; return buf;
  }
}

static void gbDrawImage(Vfs *fs, const char *dir, const char *file) {
  const int iw = 200, ih = 150, ix = 60, iy = 40;
  tft.fillRect(ix, iy, iw, ih, UI_FG);                    // campo blu come in Pic20
  char base[40]; baseName(file, base);
  char p[96]; bool ok = false;
  snprintf(p, sizeof(p), "%s/%s.jpg", dir, base);
  if (fs->exists(p)) ok = drawJpg(fs, p, ix, iy, iw, ih);
  if (!ok) { snprintf(p, sizeof(p), "%s/noImage.jpg", dir); if (fs->exists(p)) ok = drawJpg(fs, p, ix, iy, iw, ih); }
  if (!ok) { tft.drawRect(ix, iy, iw, ih, TFT_CYAN); drawStr("NO IMAGE", 160, iy + ih / 2, 2, TFT_CYAN, MC_DATUM); }
}
static void gbDrawName(const char *file) {                 // nome in ciano su barra blu
  char base[40]; baseName(file, base);
  tft.fillRect(0, 200, 320, 20, UI_FG);
  drawStr(base, 160, 200, strlen(base) * 12 > 316 ? 1 : 2, TFT_CYAN, TC_DATUM);
}
static void gbDrawAll(Vfs *fs, const char *dir, int n, int idx) {
  tft.setSwapBytes(true); tft.fillScreen(UI_BG);
  drawLogoSmall();
  gbDrawImage(fs, dir, gNames[idx]); gbDrawName(gNames[idx]);
  if (n > 1) { drawStr("<", 20, 120, 4, UI_FG, MC_DATUM); drawStr(">", 300, 120, 4, UI_FG, MC_DATUM); }
  drawCounter(idx, n);
  drawHint("FIRE: play  MENU: back"); drawCredits();
}

// Restituisce il programma scelto (malloc, da liberare) oppure nullptr se l'utente torna indietro.
static uint8_t *uiPickGame(int exp, size_t &len) {
  char dir[48]; Vfs *fs = gamesDir(exp, dir, sizeof(dir));
  if (!fs) { msg("FOLDER NOT FOUND", dir); return nullptr; }
  int n = listDir(fs, dir, true);
  if (!n) { msg("NO GAMES FOUND", dir); return nullptr; }
  int idx = gIdx[exp]; if (idx >= n) idx = 0;
  gbDrawAll(fs, dir, n, idx);
  uiClear();
  for (;;) {
    int k = uiPoll();
    if (k == UI_LEFT || k == UI_UP || k == UI_RIGHT || k == UI_DOWN) {
      idx = (k == UI_LEFT || k == UI_UP) ? (idx + n - 1) % n : (idx + 1) % n;
      gbDrawImage(fs, dir, gNames[idx]); gbDrawName(gNames[idx]); drawCounter(idx, n);
    } else if (k == UI_BACK) { gIdx[exp] = idx; return nullptr; }
    else if (k == UI_OK) {
      gIdx[exp] = idx;
      char fp[96]; snprintf(fp, sizeof(fp), "%s/%s", dir, gNames[idx]);
      uint8_t *buf = nullptr;
      if (endsWith(gNames[idx], ".d64")) buf = pickFromD64(fs, fp, len);
      else { buf = readAlloc(fs, fp, len, MAXPRG); if (!buf) msg("INVALID FILE", gNames[idx]); }
      if (buf) return buf;
      gbDrawAll(fs, dir, n, idx); uiClear();          // errore o ritorno dal D64: ridisegna il browser
    }
    delay(4);
  }
}

// ============================================================ programmi BASIC su /Pic20/disk
#define DISK_DIR ROOT_DIR "/disk"
static Vfs *diskFs(bool create) {
  for (int i = 0; i < nFs; i++) if (fsList[i]->exists(DISK_DIR)) return fsList[i];
  if (create && nFs) { fsList[0]->mkdir(ROOT_DIR); fsList[0]->mkdir(DISK_DIR); return fsList[0]; }
  return nullptr;
}
static void saveBasic() {
  uint8_t *buf = (uint8_t *)malloc(MAXPRG); if (!buf) { msg("OUT OF MEMORY", ""); return; }
  size_t len = basicExtract(buf, MAXPRG);
  if (!len) { free(buf); msg("NO BASIC PROGRAM", "NOTHING TO SAVE"); return; }
  Vfs *fs = diskFs(true); if (!fs) { free(buf); msg("NO FILESYSTEM", ""); return; }
  char p[48]; int i;
  for (i = 1; i < 1000; i++) { snprintf(p, sizeof(p), DISK_DIR "/BASIC%03d.prg", i); if (!fs->exists(p)) break; }
  File f = fs->open(p, "w");
  if (!f || f.write(buf, len) != len) { if (f) f.close(); free(buf); msg("WRITE ERROR", ""); return; }
  f.close(); free(buf);
  char m[40]; snprintf(m, sizeof(m), "SAVED BASIC%03d.PRG", i);
  msg(m, fs->sd ? "ON SD" : "ON FLASH");
}
// Restituisce il programma scelto in /Pic20/disk (malloc) oppure nullptr
static uint8_t *uiPickDisk(size_t &len) {
  Vfs *fs = diskFs(false); if (!fs) { msg("FOLDER NOT FOUND", DISK_DIR); return nullptr; }
  int n = listDir(fs, DISK_DIR, false);
  if (!n) { msg("NO PROGRAMS IN", DISK_DIR); return nullptr; }
  const char *items[MAXG]; for (int i = 0; i < n; i++) items[i] = gNames[i];
  int sel = uiFileList("LOAD BASIC FILE", items, n, 0);
  if (sel < 0) return nullptr;
  char p[96]; snprintf(p, sizeof(p), DISK_DIR "/%s", gNames[sel]);
  uint8_t *b = readAlloc(fs, p, len, MAXPRG);
  if (!b) msg("INVALID FILE", gNames[sel]);
  return b;
}
