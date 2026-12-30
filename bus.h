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
#include "via6522.h"
#include "vic6560.h"

// Bus del VIC20: mappa di memoria, I/O (VIC, VIA1, VIA2), tastiera e joystick
// ------------------------------------------------------------ espansioni
struct ExpCfg { const char *dir; const char *label; bool k3, b1, b2, b3, b5; const char *alt; };
static const ExpCfg EXPS[] = {
  {"0k",  "No expansion",    0, 0, 0, 0, 0, nullptr},
  {"03k", "+3K",             1, 0, 0, 0, 0, "3k"},
  {"08k", "+8K",             0, 1, 0, 0, 0, "8k"},
  {"16k", "+16K",            0, 1, 1, 0, 0, nullptr},
  {"24k", "+24K",            0, 1, 1, 1, 0, nullptr},
  {"32k", "+32K",            0, 1, 1, 1, 1, nullptr},
  {"35k", "+35K (3K+32K)",   1, 1, 1, 1, 1, nullptr},
};
static const int N_EXP = sizeof(EXPS) / sizeof(EXPS[0]);

// ------------------------------------------------------------ memoria
static uint8_t ram32[0x8000];      // $0000-$7FFF
static uint8_t ramA[0x2000];       // $A000-$BFFF
static uint8_t romChar[0x1000], romBasic[0x2000], romKernal[0x2000];
static uint8_t openBus[0x400];
static uint8_t *rdP[64], *wrP[64];
static volatile uint8_t joyBits = 0;   // 1 su, 2 giu, 4 sx, 8 dx, 16 fire

static Via via1, via2;     // via1 -> NMI (RESTORE), via2 -> IRQ (tastiera, timer 60Hz)

// linee di interrupt verso la CPU
static inline bool irqLine() { return via2.irq(); }
static inline bool nmiLine() { return via1.irq(); }
// la pagina 1 (stack) e' sempre RAM
static inline uint8_t &stk(uint8_t sp) { return ram32[0x100 + sp]; }

// LSHIFT = gruppo 3, bit 1
static inline uint8_t keyEff(int g) { return keyDown[g] | ((g == 3 && shiftForce > 0) ? 0x02 : 0); }

static uint8_t via1Read(uint8_t r) {
  if (r == 0) return (via1.orb & via1.ddrb) | (0xFF & ~via1.ddrb);
  if (r == 1 || r == 15) {
    if (r == 1) via1.ifr &= ~0x03;
    uint8_t in = 0xFF;
    if (joyBits & 1) in &= ~0x04; if (joyBits & 2) in &= ~0x08;
    if (joyBits & 4) in &= ~0x10; if (joyBits & 16) in &= ~0x20;
    return (via1.ora & via1.ddra) | (in & ~via1.ddra);
  }
  return via1.read(r);
}
static uint8_t via2Read(uint8_t r) {
  if (r == 0) {
    via2.ifr &= ~0x18;
    uint8_t in = 0xFF; if (joyBits & 8) in &= ~0x80;
    return (via2.orb & via2.ddrb) | (in & ~via2.ddrb);
  }
  if (r == 1 || r == 15) {
    if (r == 1) via2.ifr &= ~0x03;
    uint8_t drive = (via2.orb & via2.ddrb) | ~via2.ddrb, rows = 0xFF;
    for (int g = 0; g < 8; g++) if (!((drive >> g) & 1)) rows &= ~keyEff(g);
    return (via2.ora & via2.ddra) | (rows & ~via2.ddra);
  }
  return via2.read(r);
}

static uint8_t ioRead(uint16_t a) {
  if (a < 0x9010) {
    uint8_t r = a & 0xF;
    if (r == 3) return (vic[3] & 0x7F) | ((rasterLine & 1) << 7);
    if (r == 4) return (rasterLine >> 1) & 0xFF;
    if (r >= 6 && r <= 9) return 0;
    return vic[r];
  }
  if ((a & 0xFFF0) == 0x9110) return via1Read(a & 0xF);
  if ((a & 0xFFF0) == 0x9120) return via2Read(a & 0xF);
  return 0xFF;
}
static void ioWrite(uint16_t a, uint8_t v) {
  if (a < 0x9010) { uint8_t r = a & 0xF; vic[r] = v; if (r >= 10 && r <= 14) sndRecalc(); return; }
  if ((a & 0xFFF0) == 0x9110) { via1.write(a & 0xF, v); return; }
  if ((a & 0xFFF0) == 0x9120) { via2.write(a & 0xF, v); return; }
}

static uint8_t rdSpecial(uint16_t a) {
  uint8_t b = a >> 10;
  if (b == 36) return ioRead(a);
  if (b == 37) return colorRam[a & 0x3FF];
  return 0xFF;
}
static void wrSpecial(uint16_t a, uint8_t v) {
  uint8_t b = a >> 10;
  if (b == 36) ioWrite(a, v);
  else if (b == 37) colorRam[a & 0x3FF] = v & 0x0F;
}
static inline uint8_t rd(uint16_t a) { uint8_t *p = rdP[a >> 10]; return p ? p[a & 0x3FF] : rdSpecial(a); }
static inline void wr(uint16_t a, uint8_t v) { uint8_t *p = wrP[a >> 10]; if (p) p[a & 0x3FF] = v; else wrSpecial(a, v); }

// lettura del VIC (bus a 14 bit, A13 invertito verso la CPU)
static inline uint8_t vicRd(uint16_t a) {
  a &= 0x3FFF;
  uint16_t cpu = (a & 0x1FFF) | ((~a & 0x2000) << 2);
  uint8_t *p = rdP[cpu >> 10];
  return p ? p[cpu & 0x3FF] : 0;
}

static void memSetup(const ExpCfg &e, bool cart) {
  for (int i = 0; i < 64; i++) { rdP[i] = openBus; wrP[i] = nullptr; }
  auto mapRam = [](int b0, int n) { for (int b = b0; b < b0 + n; b++) { rdP[b] = wrP[b] = &ram32[b << 10]; } };
  mapRam(0, 1); mapRam(4, 4);
  if (e.k3) mapRam(1, 3);
  if (e.b1) mapRam(8, 8);
  if (e.b2) mapRam(16, 8);
  if (e.b3) mapRam(24, 8);
  if (e.b5) for (int b = 40; b < 48; b++) rdP[b] = wrP[b] = &ramA[(b - 40) << 10];
  else if (cart) for (int b = 40; b < 48; b++) rdP[b] = &ramA[(b - 40) << 10];
  for (int b = 32; b < 36; b++) rdP[b] = &romChar[(b - 32) << 10];
  rdP[36] = nullptr; rdP[37] = nullptr;
  for (int b = 48; b < 56; b++) rdP[b] = &romBasic[(b - 48) << 10];
  for (int b = 56; b < 64; b++) rdP[b] = &romKernal[(b - 56) << 10];
}

