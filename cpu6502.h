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
#include "bus.h"

// MOS 6502 (opcode documentati; gli illegali sono NOP). Vede solo rd()/wr(), irqLine() e stk()
#define P_C 0x01
#define P_Z 0x02
#define P_I 0x04
#define P_D 0x08
#define P_B 0x10
#define P_U 0x20
#define P_V 0x40
#define P_N 0x80

static uint8_t rA, rX, rY, rS, rP; static uint16_t rPC;
static bool nmiPending = false, nmiPrev = false; static int pgx = 0;

static const uint8_t CYC_TAB[256] = {
  7,6,2,8,3,3,5,5,3,2,2,2,4,4,6,6, 2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
  6,6,2,8,3,3,5,5,4,2,2,2,4,4,6,6, 2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
  6,6,2,8,3,3,5,5,3,2,2,2,3,4,6,6, 2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
  6,6,2,8,3,3,5,5,4,2,2,2,5,4,6,6, 2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
  2,6,2,6,3,3,3,3,2,2,2,2,4,4,4,4, 2,6,2,6,4,4,4,4,2,5,2,5,5,5,5,5,
  2,6,2,6,3,3,3,3,2,2,2,2,4,4,4,4, 2,5,2,5,4,4,4,4,2,4,2,4,4,4,4,4,
  2,6,2,8,3,3,5,5,2,2,2,2,4,4,6,6, 2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
  2,6,2,8,3,3,5,5,2,2,2,2,4,4,6,6, 2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7};

static inline void setNZ(uint8_t v) { rP = (rP & ~(P_N | P_Z)) | (v & 0x80) | (v == 0 ? P_Z : 0); }
static inline void push(uint8_t v) { stk(rS) = v; rS--; }
static inline uint8_t pull() { rS++; return stk(rS); }
static inline uint8_t fetch8() { return rd(rPC++); }
static inline uint16_t fetch16() { uint16_t l = rd(rPC++); uint16_t h = rd(rPC++); return l | (h << 8); }
static inline uint16_t a_abx() { uint16_t a = fetch16(), b = a + rX; pgx = ((a ^ b) >> 8) & 1; return b; }
static inline uint16_t a_aby() { uint16_t a = fetch16(), b = a + rY; pgx = ((a ^ b) >> 8) & 1; return b; }
static inline uint16_t a_inx() { uint8_t z = fetch8() + rX; uint16_t l = rd(z); return l | (rd((uint8_t)(z + 1)) << 8); }
static inline uint16_t a_iny() { uint8_t z = fetch8(); uint16_t l = rd(z); uint16_t a = l | (rd((uint8_t)(z + 1)) << 8), b = a + rY; pgx = ((a ^ b) >> 8) & 1; return b; }

static void irqEnter(uint16_t vec) {
  push(rPC >> 8); push(rPC & 0xFF); push((rP & ~P_B) | P_U); rP |= P_I;
  uint16_t l = rd(vec); rPC = l | (rd(vec + 1) << 8);
}
static void adc(uint8_t v) {
  uint8_t c = rP & P_C;
  if (rP & P_D) {
    uint16_t bin = rA + v + c;
    uint8_t al = (rA & 0xF) + (v & 0xF) + c; if (al > 9) al += 6;
    uint8_t ah = (rA >> 4) + (v >> 4) + (al > 0xF);
    rP &= ~(P_N | P_V | P_Z | P_C);
    if ((bin & 0xFF) == 0) rP |= P_Z;
    if (ah & 8) rP |= P_N;
    if (~(rA ^ v) & (rA ^ (ah << 4)) & 0x80) rP |= P_V;
    if (ah > 9) ah += 6;
    if (ah > 0xF) rP |= P_C;
    rA = (ah << 4) | (al & 0xF);
  } else {
    uint16_t s = rA + v + c; rP &= ~(P_C | P_V);
    if (s > 0xFF) rP |= P_C;
    if (~(rA ^ v) & (rA ^ s) & 0x80) rP |= P_V;
    rA = s; setNZ(rA);
  }
}
static void sbc(uint8_t v) {
  if (rP & P_D) {
    uint8_t c = rP & P_C; uint8_t nv = v ^ 0xFF;
    uint16_t bin = rA + nv + c;
    int al = (rA & 0xF) - (v & 0xF) - (1 - c), ah = (rA >> 4) - (v >> 4);
    if (al & 0x10) { al -= 6; ah--; }
    if (ah & 0x10) ah -= 6;
    rP &= ~(P_N | P_V | P_Z | P_C);
    if (bin > 0xFF) rP |= P_C;
    if (~(rA ^ nv) & (rA ^ bin) & 0x80) rP |= P_V;
    if ((bin & 0xFF) == 0) rP |= P_Z; if (bin & 0x80) rP |= P_N;
    rA = ((ah << 4) | (al & 0xF)) & 0xFF;
  } else adc(v ^ 0xFF);
}
static inline void cmpOp(uint8_t r, uint8_t v) {
  uint16_t t = r - v; rP = (rP & ~P_C) | (r >= v ? P_C : 0); setNZ(t & 0xFF);
}
static uint8_t shiftOp(uint8_t op, uint8_t v) {
  uint8_t c;
  switch (op) {
    case 0: c = v >> 7; v <<= 1; break;
    case 1: c = v >> 7; v = (v << 1) | (rP & 1); break;
    case 2: c = v & 1; v >>= 1; break;
    default: c = v & 1; v = (v >> 1) | ((rP & 1) << 7); break;
  }
  rP = (rP & ~P_C) | c; setNZ(v); return v;
}

static void cpuReset() { rA = rX = rY = 0; rS = 0xFD; rP = P_I | P_U; uint16_t l = rd(0xFFFC); rPC = l | (rd(0xFFFD) << 8); nmiPending = nmiPrev = false; }

static int __not_in_flash_func(cpuStep)() {
  if (nmiPending) { nmiPending = false; irqEnter(0xFFFA); return 7; }
  if (irqLine() && !(rP & P_I)) { irqEnter(0xFFFE); return 7; }
  uint8_t op = rd(rPC++); int cyc = CYC_TAB[op]; pgx = 0;

  if ((op & 0x1F) == 0x10) {                      // branch
    int8_t off = (int8_t)fetch8(); uint8_t f;
    switch (op >> 6) { case 0: f = rP & P_N; break; case 1: f = rP & P_V; break; case 2: f = rP & P_C; break; default: f = rP & P_Z; }
    if ((f != 0) == (((op >> 5) & 1) != 0)) { uint16_t t = rPC + off; cyc += 1 + (((rPC ^ t) >> 8) & 1); rPC = t; }
    return cyc;
  }
  switch (op) {
    case 0x00: rPC++; push(rPC >> 8); push(rPC & 0xFF); push(rP | P_B | P_U); rP |= P_I;
               { uint16_t l = rd(0xFFFE); rPC = l | (rd(0xFFFF) << 8); } return cyc;
    case 0x20: { uint16_t t = fetch16(); rPC--; push(rPC >> 8); push(rPC & 0xFF); rPC = t; return cyc; }
    case 0x40: rP = (pull() & ~P_B) | P_U; { uint16_t l = pull(); rPC = l | (pull() << 8); } return cyc;
    case 0x60: { uint16_t l = pull(); rPC = (l | (pull() << 8)) + 1; return cyc; }
    case 0x08: push(rP | P_B | P_U); return cyc;
    case 0x28: rP = (pull() & ~P_B) | P_U; return cyc;
    case 0x48: push(rA); return cyc;
    case 0x68: rA = pull(); setNZ(rA); return cyc;
    case 0x88: rY--; setNZ(rY); return cyc;
    case 0xA8: rY = rA; setNZ(rY); return cyc;
    case 0xC8: rY++; setNZ(rY); return cyc;
    case 0xE8: rX++; setNZ(rX); return cyc;
    case 0x18: rP &= ~P_C; return cyc;
    case 0x38: rP |= P_C; return cyc;
    case 0x58: rP &= ~P_I; return cyc;
    case 0x78: rP |= P_I; return cyc;
    case 0x98: rA = rY; setNZ(rA); return cyc;
    case 0xB8: rP &= ~P_V; return cyc;
    case 0xD8: rP &= ~P_D; return cyc;
    case 0xF8: rP |= P_D; return cyc;
    case 0x8A: rA = rX; setNZ(rA); return cyc;
    case 0x9A: rS = rX; return cyc;
    case 0xAA: rX = rA; setNZ(rX); return cyc;
    case 0xBA: rX = rS; setNZ(rX); return cyc;
    case 0xCA: rX--; setNZ(rX); return cyc;
    case 0xEA: return cyc;
    case 0x4C: rPC = fetch16(); return cyc;
    case 0x6C: { uint16_t p = fetch16(), h = (p & 0xFF00) | ((p + 1) & 0xFF); uint16_t l = rd(p); rPC = l | (rd(h) << 8); return cyc; }
  }

  uint8_t aaa = op >> 5, bbb = (op >> 2) & 7;
  switch (op & 3) {
    case 1: {
      uint16_t ea;
      switch (bbb) {
        case 0: ea = a_inx(); break; case 1: ea = fetch8(); break; case 2: ea = rPC++; break;
        case 3: ea = fetch16(); break; case 4: ea = a_iny(); break;
        case 5: ea = (uint8_t)(fetch8() + rX); break; case 6: ea = a_aby(); break; default: ea = a_abx(); break;
      }
      switch (aaa) {
        case 0: rA |= rd(ea); setNZ(rA); cyc += pgx; break;
        case 1: rA &= rd(ea); setNZ(rA); cyc += pgx; break;
        case 2: rA ^= rd(ea); setNZ(rA); cyc += pgx; break;
        case 3: adc(rd(ea)); cyc += pgx; break;
        case 4: if (bbb != 2) wr(ea, rA); break;
        case 5: rA = rd(ea); setNZ(rA); cyc += pgx; break;
        case 6: cmpOp(rA, rd(ea)); cyc += pgx; break;
        default: sbc(rd(ea)); cyc += pgx; break;
      }
      break;
    }
    case 2: {
      if (aaa < 4 || aaa > 5) {                    // ASL ROL LSR ROR DEC INC
        if (bbb == 2) { if (aaa < 4) rA = shiftOp(aaa, rA); break; }
        if (bbb == 0 || bbb == 4 || bbb == 6) { if (bbb == 0) fetch8(); break; }
        uint16_t ea;
        switch (bbb) { case 1: ea = fetch8(); break; case 3: ea = fetch16(); break;
                       case 5: ea = (uint8_t)(fetch8() + rX); break; default: ea = a_abx(); break; }
        uint8_t v = rd(ea);
        if (aaa < 4) v = shiftOp(aaa, v); else if (aaa == 6) { v--; setNZ(v); } else { v++; setNZ(v); }
        wr(ea, v);
      } else {                                      // STX / LDX
        uint16_t ea;
        switch (bbb) {
          case 0: if (aaa == 4) { fetch8(); return cyc; } ea = rPC++; break;
          case 1: ea = fetch8(); break; case 3: ea = fetch16(); break;
          case 5: ea = (uint8_t)(fetch8() + rY); break; case 7: ea = a_aby(); break;
          default: return cyc;
        }
        if (aaa == 4) wr(ea, rX); else { rX = rd(ea); setNZ(rX); cyc += pgx; }
      }
      break;
    }
    case 0: {
      uint16_t ea;
      switch (bbb) { case 0: ea = rPC++; break; case 1: ea = fetch8(); break; case 3: ea = fetch16(); break;
                     case 5: ea = (uint8_t)(fetch8() + rX); break; default: ea = a_abx(); break; }
      switch (aaa) {
        case 1: if (bbb == 1 || bbb == 3) { uint8_t v = rd(ea); rP &= ~(P_N | P_V | P_Z);
                  if (!(rA & v)) rP |= P_Z; rP |= (v & 0xC0); } break;
        case 4: if (bbb == 1 || bbb == 3 || bbb == 5) wr(ea, rY); break;
        case 5: rY = rd(ea); setNZ(rY); cyc += pgx; break;
        case 6: if (bbb <= 3) cmpOp(rY, rd(ea)); break;
        case 7: if (bbb <= 3) cmpOp(rX, rd(ea)); break;
        default: break;
      }
      break;
    }
    default: break;   // opcode illegali "x3": trattati come NOP
  }
  return cyc;
}

