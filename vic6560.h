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
#include "audio_out.h"     // audioBegin() / audioPush(): uscita I2S (MAX98357) oppure PWM (PAM8403)

// MOS 6560/6561 VIC-I: registri, rendering a righe raster, audio (3 voci + rumore)
#if VIC_PAL
  #define CPU_HZ     1108404UL
  #define CYC_LINE   71
  #define N_LINES    312
  #define H_ORG_DEF  0x0C
  #define V_ORG_DEF  0x26
#else
  #define CPU_HZ     1022727UL
  #define CYC_LINE   65
  #define N_LINES    261
  #define H_ORG_DEF  0x05
  #define V_ORG_DEF  0x19
#endif

// framebuffer 8 bit (indice colore), 208x232 -> scalato 1.5x in orizzontale = 312x232
#define FB_W   208
#define FB_H   232
#define FB_TOP (V_ORG_DEF * 2 - 24)


// ---- stato del chip
static uint8_t vic[16];
static uint8_t colorRam[0x400];      // 1K x 4 bit, $9400
static int rasterLine = 0;

// il VIC legge la memoria attraverso il bus (definita in bus.h)
static inline uint8_t vicRd(uint16_t a);

static uint16_t pal565[16];
static void palInit() {
  static const uint8_t c[16][3] = {
    {0,0,0},{255,255,255},{120,41,34},{135,214,221},{170,95,182},{85,160,73},{64,49,141},{191,206,114},
    {170,116,73},{234,180,137},{184,105,98},{199,255,255},{234,159,246},{148,224,137},{128,113,204},{255,255,178}};
  for (int i = 0; i < 16; i++) {
    uint16_t v = ((c[i][0] & 0xF8) << 8) | ((c[i][1] & 0xFC) << 3) | (c[i][2] >> 3);
    pal565[i] = (v << 8) | (v >> 8);   // byte-swapped: pronto per pushPixels
  }
}

// ------------------------------------------------------------ audio
static uint32_t sPh[4], sStep[4]; static uint32_t lfsr = 0x7FFF; static int32_t dcAcc = 0;
static uint32_t sndAcc = 0;

static void sndRecalc() {
  for (int v = 0; v < 3; v++) {
    uint64_t x = vic[10 + v] & 0x7F, D = (uint64_t)(64 >> v) * (128 - x);
    uint64_t st = ((uint64_t)CPU_HZ << 32) / (D * SAMPLE_RATE);
    sStep[v] = st > 0x7FFFFFFFULL ? 0 : (uint32_t)st;
  }
  uint64_t x = vic[13] & 0x7F, D = 8ULL * (128 - x);
  uint64_t st = ((uint64_t)CPU_HZ << 32) / (D * SAMPLE_RATE);
  sStep[3] = st > 0x7FFFFFFFULL ? 0 : (uint32_t)st;
}
static inline int16_t sndMix() {
  int vol = vic[14] & 0xF, sum = 0;
  for (int v = 0; v < 3; v++) { sPh[v] += sStep[v]; if (vic[10 + v] & 0x80) sum += (sPh[v] >> 31); }
  uint32_t o = sPh[3]; sPh[3] += sStep[3];
  if (sPh[3] < o) { uint32_t b = ((lfsr >> 0) ^ (lfsr >> 1) ^ (lfsr >> 3) ^ (lfsr >> 12)) & 1; lfsr = (lfsr >> 1) | (b << 15); }
  if (vic[13] & 0x80) sum += (lfsr & 1);
  int32_t x = sum * vol * AUDIO_GAIN;
  dcAcc += (x - dcAcc) >> 9;
  int32_t y = x - dcAcc;
  if (y > 32767) y = 32767; if (y < -32768) y = -32768;
  return (int16_t)y;
}

// ------------------------------------------------------------ video
static uint8_t fbuf[2][FB_W * FB_H];
static uint8_t *fbCur = fbuf[0];
static int curIdx = 0;
static volatile bool videoRun = false, videoBusy = false;
static volatile int showIdx = -1;
static bool headless = false;

static void __not_in_flash_func(renderLine)(int L) {
  int y = L - FB_TOP;
  if (y < 0 || y >= FB_H) return;
  uint8_t *row = fbCur + y * FB_W;
  uint8_t bor = vic[15] & 7, bg = vic[15] >> 4, aux = vic[14] >> 4;
  memset(row, bor, FB_W);
  int cols = vic[2] & 0x7F, rows = (vic[3] >> 1) & 0x3F; bool dbl = vic[3] & 1; int ch = dbl ? 16 : 8;
  if (cols > 40) cols = 40;
  int sy = ((int)vic[1] - V_ORG_DEF) * 2 + 24;
  int ry = y - sy;
  if (ry < 0 || ry >= rows * ch) return;
  int r = ry / ch, ln = ry % ch;
  int sx = ((int)(vic[0] & 0x7F) - H_ORG_DEF) * 4 + 16;
  uint16_t scrA = ((vic[2] & 0x80) << 2) | ((vic[5] & 0xF0) << 6);
  uint16_t chrA = (vic[5] & 0x0F) << 10;
  int cbase = (vic[2] & 0x80) ? 0x200 : 0;
  bool normal = vic[15] & 8;
  uint8_t pix[8];
  for (int c = 0; c < cols; c++) {
    int x = sx + c * 8; if (x <= -8 || x >= FB_W) continue;
    int idx = r * cols + c;
    uint8_t code = vicRd(scrA + idx);
    uint8_t col = colorRam[(cbase + idx) & 0x3FF] & 0xF;
    uint8_t d = vicRd(chrA + (dbl ? code * 16 : code * 8) + ln);
    uint8_t fg = col & 7;
    if (col & 8) {
      for (int i = 0; i < 4; i++) {
        uint8_t b = (d >> (6 - 2 * i)) & 3;
        uint8_t cc = b == 0 ? bg : b == 1 ? bor : b == 2 ? fg : aux;
        pix[2 * i] = pix[2 * i + 1] = cc;
      }
    } else {
      uint8_t on = normal ? fg : bg, off = normal ? bg : fg;
      for (int i = 0; i < 8; i++) pix[i] = (d & (0x80 >> i)) ? on : off;
    }
    for (int i = 0; i < 8; i++) { int xi = x + i; if (xi >= 0 && xi < FB_W) row[xi] = pix[i]; }
  }
}

static inline void audioLine() {
  sndAcc += CYC_LINE * SAMPLE_RATE;
  while (sndAcc >= CPU_HZ) {
    sndAcc -= CPU_HZ;
    int16_t s = sndMix();
    audioPush(s);                    // bloccante: l'audio fa da clock dell'emulazione
  }
}

