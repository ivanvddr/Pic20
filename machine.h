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
#include "config.h"
#include "ps2.h"
#include "bus.h"
#include "cpu6502.h"
#include "vic6560.h"

// Colla: avvio macchina, ciclo per riga/frame, caricamento PRG, loop di emulazione
// ------------------------------------------------------------ macchina
static int curExp = 0; static bool curCart = false;
static int cycAcc = 0;

static void machineInit(int exp, bool cart) {
  curExp = exp; curCart = cart;
  memset(ram32, 0, sizeof(ram32)); memset(ramA, 0, sizeof(ramA)); memset(colorRam, 0, sizeof(colorRam));
  memset(openBus, 0xFF, sizeof(openBus)); memset(vic, 0, sizeof(vic));
  memset(sPh, 0, sizeof(sPh)); sndRecalc(); sndAcc = 0; dcAcc = 0;
  memSetup(EXPS[exp], cart);
  via1.reset(); via2.reset();
  cpuReset(); cycAcc = 0;
}

static void restoreKey(bool down) {
  if ((((via1.pcr & 1) == 0) && down) || ((via1.pcr & 1) && !down)) via1.ifr |= 0x02;
}

static void joyPoll() {
  uint8_t j = 0;
  if (!digitalRead(JOY_UP)) j |= 1; if (!digitalRead(JOY_DOWN)) j |= 2;
  if (!digitalRead(JOY_LEFT)) j |= 4; if (!digitalRead(JOY_RIGHT)) j |= 8;
  if (!digitalRead(JOY_FIRE)) j |= 16;
  joyBits = j;
}

static void emuFrame() {
  for (int L = 0; L < N_LINES; L++) {
    rasterLine = L;
    while (cycAcc < CYC_LINE) {
      int c = cpuStep();
      via1.tick(c); via2.tick(c);
      bool n = nmiLine(); if (n && !nmiPrev) nmiPending = true; nmiPrev = n;
      cycAcc += c;
    }
    cycAcc -= CYC_LINE;
    if (!headless) { renderLine(L); audioLine(); }
  }
}

static void present() {
  if (showIdx < 0 && !videoBusy) { showIdx = curIdx; curIdx ^= 1; fbCur = fbuf[curIdx]; }
}

static void emuBootHeadless(int frames) {
  headless = true; for (int i = 0; i < frames; i++) emuFrame(); headless = false;
}

// ---- caricamento PRG dentro la macchina gia' avviata
static void typeKeys(const char *s) {
  uint8_t n = 0; while (*s && n < 10) wr(0x0277 + n++, *s++); wr(0xC6, n);
}
static void relinkBasic(uint16_t p) {
  for (int guard = 0; guard < 4000; guard++) {
    uint16_t l = rd(p); uint16_t link = l | (rd(p + 1) << 8);
    if (link == 0) break;
    uint16_t q = p + 4; while (rd(q) != 0 && q < 0xFFF0) q++;
    q++; wr(p, q & 0xFF); wr(p + 1, q >> 8); p = q;
  }
}
static void loadPrg(const uint8_t *d, size_t len, bool autorun = true) {
  if (len < 3) return;
  uint16_t la = d[0] | (d[1] << 8); const uint8_t *body = d + 2; size_t n = len - 2;
  uint16_t txt = rd(0x2B) | (rd(0x2C) << 8);
  bool basic = (la == 0x0401 || la == 0x1001 || la == 0x1201);
  uint16_t dst = basic ? txt : la;
  if ((size_t)dst + n > 0x10000) n = 0x10000 - dst;
  for (size_t i = 0; i < n; i++) wr(dst + i, body[i]);
  if (basic) {
    relinkBasic(dst);                           // rilocazione se il PRG era per un'altra configurazione
    uint16_t end = dst + n;
    wr(0x2D, end & 255); wr(0x2E, end >> 8); wr(0x2F, end & 255); wr(0x30, end >> 8);
    wr(0x31, end & 255); wr(0x32, end >> 8);
    if (autorun) typeKeys("RUN\r");
  } else if (autorun) {
    char b[16]; snprintf(b, sizeof(b), "SYS%u\r", la); typeKeys(b);
  }
}

// estrae il programma BASIC corrente (TXTTAB..VARTAB) come PRG; 0 = nessun programma
static size_t basicExtract(uint8_t *buf, size_t maxlen) {
  uint16_t s = rd(0x2B) | (rd(0x2C) << 8), e = rd(0x2D) | (rd(0x2E) << 8);
  if (e <= s + 2 || (size_t)(e - s) + 2 > maxlen) return 0;
  buf[0] = s & 0xFF; buf[1] = s >> 8;
  for (uint16_t a = s; a < e; a++) buf[2 + a - s] = rd(a);
  return (size_t)(e - s) + 2;
}

enum { EMU_MENU = 0, EMU_SAVE = 1, EMU_LOAD = 2 };

static int emuRun() {
  int ret = EMU_MENU;
  ps2ClearState();
  memset(fbuf, 0, sizeof(fbuf)); curIdx = 0; fbCur = fbuf[0]; showIdx = -1;
  videoRun = true;
  uint8_t hold = 0;
  for (;;) {
    joyPoll(); ps2Poll();
    if (restoreEvt) { restoreKey(restoreEvt == 1); restoreEvt = 0; }
    if (evMenu) { evMenu = false; break; }
    if (evSave) { evSave = false; ret = EMU_SAVE; break; }
    if (evLoad) { evLoad = false; ret = EMU_LOAD; break; }
    if (digitalRead(BTN_MENU) == LOW) { if (++hold > 5) break; } else hold = 0;
    if (evReset) { evReset = false; machineInit(curExp, false); }
    emuFrame();
    present();
  }
  videoRun = false;
  while (videoBusy) delay(1);
  return ret;
}
