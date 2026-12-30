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

enum { UI_NONE = 0, UI_UP, UI_DOWN, UI_LEFT, UI_RIGHT, UI_OK, UI_BACK };

// ---- stato condiviso con l'emulatore
static uint8_t keyDown[8];            // matrice VIC20: keyDown[g = linea PB selezionata a 0] bit r = bit PA letto a 0
static int8_t  shiftForce = 0;
static volatile bool    evMenu = false, evReset = false, evSave = false, evLoad = false;
static volatile uint8_t restoreEvt = 0;   // 1 = premuto, 2 = rilasciato

// ---- ring buffer scancode (ISR)
static volatile uint8_t  ps2q[64];
static volatile uint8_t  ps2h = 0, ps2t = 0, ps2bit = 0, ps2data = 0;
static volatile uint32_t ps2last = 0, ps2edges = 0;

static uint8_t uiq[16]; static uint8_t uih = 0, uit = 0;
static void uiPush(uint8_t k) { uint8_t n = (uih + 1) & 15; if (n != uit) { uiq[uih] = k; uih = n; } }
static bool uiPop(uint8_t &k) { if (uih == uit) return false; k = uiq[uit]; uit = (uit + 1) & 15; return true; }

static void ps2Isr() {
  uint32_t now = micros(); ps2edges++;
  if (now - ps2last > 2000) ps2bit = 0;
  ps2last = now;
  int d = digitalRead(PS2_DATA_PIN);
  if (ps2bit == 0) { if (d == 0) { ps2bit = 1; ps2data = 0; } }
  else if (ps2bit <= 8) { if (d) ps2data |= (1 << (ps2bit - 1)); ps2bit++; }
  else if (ps2bit == 9) { ps2bit++; }                       // parity (ignorata)
  else { ps2q[ps2h] = ps2data; ps2h = (ps2h + 1) & 63; ps2bit = 0; }  // stop
}

static void ps2Begin() {
  pinMode(PS2_CLOCK_PIN, INPUT_PULLUP);
  pinMode(PS2_DATA_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(PS2_CLOCK_PIN), ps2Isr, FALLING);
}

// ---- mappa PS/2 (set 2) -> matrice VIC20 (colonna g, riga r)
// KEY(g, r): g = linea di PB ($9120) selezionata a 0, r = bit di PA ($9121) che va a 0
#define KEY(g, r) (((g) << 3) | (r))
#define KNONE 0xFF

static uint8_t ps2Map(uint8_t sc, bool ext, bool &ns) {
  ns = false;
  if (ext) {
    switch (sc) {
      case 0x74: return KEY(2, 7);                // destra
      case 0x72: return KEY(3, 7);                // giu
      case 0x6B: ns = true; return KEY(2, 7);     // sinistra = SHIFT+destra
      case 0x75: ns = true; return KEY(3, 7);     // su = SHIFT+giu
      case 0x6C: return KEY(7, 6);                // HOME
      case 0x70: return KEY(6, 6);                // Ins = freccia su (^)
      case 0x71: return KEY(0, 7);                // Canc = DEL
      case 0x14: return KEY(2, 0);                // RCtrl = CTRL
      case 0x11: return KEY(5, 0);                // RAlt = C=
      case 0x5A: return KEY(1, 7);                // Invio tastierino
    }
    return KNONE;
  }
  switch (sc) {
    case 0x16: return KEY(0, 0); case 0x26: return KEY(0, 1); case 0x2E: return KEY(0, 2);
    case 0x3D: return KEY(0, 3); case 0x46: return KEY(0, 4); case 0x79: return KEY(0, 5);
    case 0x5D: return KEY(0, 6); case 0x66: return KEY(0, 7);
    case 0x0E: return KEY(1, 0); case 0x1D: return KEY(1, 1); case 0x2D: return KEY(1, 2);
    case 0x35: return KEY(1, 3); case 0x43: return KEY(1, 4); case 0x4D: return KEY(1, 5);
    case 0x7C: case 0x5B: return KEY(1, 6); case 0x5A: return KEY(1, 7);
    case 0x14: return KEY(2, 0); case 0x1C: return KEY(2, 1); case 0x23: return KEY(2, 2);
    case 0x34: return KEY(2, 3); case 0x3B: return KEY(2, 4); case 0x4B: return KEY(2, 5);
    case 0x4C: return KEY(2, 6);
    case 0x76: return KEY(3, 0); case 0x12: return KEY(3, 1); case 0x22: return KEY(3, 2);
    case 0x2A: return KEY(3, 3); case 0x31: return KEY(3, 4); case 0x41: return KEY(3, 5);   // ,
    case 0x4A: return KEY(3, 6);   // /
    case 0x29: return KEY(4, 0); case 0x1A: return KEY(4, 1); case 0x21: return KEY(4, 2);
    case 0x32: return KEY(4, 3); case 0x3A: return KEY(4, 4); case 0x49: return KEY(4, 5);
    case 0x59: return KEY(4, 6); case 0x05: return KEY(4, 7);
    case 0x06: ns = true; return KEY(4, 7);
    case 0x11: case 0x0D: return KEY(5, 0); case 0x1B: return KEY(5, 1); case 0x2B: return KEY(5, 2);
    case 0x33: return KEY(5, 3); case 0x42: return KEY(5, 4); case 0x52: return KEY(5, 5);
    case 0x55: return KEY(5, 6); case 0x04: return KEY(5, 7);
    case 0x0C: ns = true; return KEY(5, 7);
    case 0x15: return KEY(6, 0); case 0x24: return KEY(6, 1); case 0x2C: return KEY(6, 2);
    case 0x3C: return KEY(6, 3); case 0x44: return KEY(6, 4); case 0x54: return KEY(6, 5);
    case 0x03: return KEY(6, 7);
    case 0x0B: ns = true; return KEY(6, 7);
    case 0x1E: return KEY(7, 0); case 0x25: return KEY(7, 1); case 0x36: return KEY(7, 2);
    case 0x3E: return KEY(7, 3); case 0x45: return KEY(7, 4); case 0x4E: case 0x7B: return KEY(7, 5);   // -
    case 0x83: return KEY(7, 7);
    case 0x0A: ns = true; return KEY(7, 7);
  }
  return KNONE;
}

static uint8_t held[2][256];

static void ps2ClearState() {
  memset(keyDown, 0, sizeof(keyDown)); memset(held, 0, sizeof(held)); shiftForce = 0;
  evMenu = evReset = evSave = evLoad = false; restoreEvt = 0; uih = uit = 0;
}

static void ps2Handle(uint8_t sc, bool ext, bool make) {
  // tasti speciali: F12 = menu, F11 = reset, PgUp = RESTORE
  if (!ext && sc == 0x07) { if (make) evMenu = true; return; }
  if (!ext && sc == 0x78) { if (make) evReset = true; return; }
  if (!ext && sc == 0x01) { if (make) evSave = true; return; }   // F9  = salva BASIC
  if (!ext && sc == 0x09) { if (make) evLoad = true; return; }   // F10 = carica da /Pic20/disk
  if (ext && sc == 0x7D)  { restoreEvt = make ? 1 : 2; return; }
  if (make) {
    if (ext) { if (sc == 0x75) uiPush(UI_UP); else if (sc == 0x72) uiPush(UI_DOWN);
               else if (sc == 0x6B) uiPush(UI_LEFT); else if (sc == 0x74) uiPush(UI_RIGHT);
               else if (sc == 0x5A) uiPush(UI_OK); }
    else { if (sc == 0x5A || sc == 0x29) uiPush(UI_OK); else if (sc == 0x76 || sc == 0x66) uiPush(UI_BACK); }
  }
  bool ns; uint8_t k = ps2Map(sc, ext, ns);
  if (k == KNONE) return;
  uint8_t &h = held[ext ? 1 : 0][sc];
  if (make) { if (h) return; h = 1; keyDown[k >> 3] |= (1 << (k & 7)); if (ns) shiftForce++; }
  else      { if (!h) return; h = 0; keyDown[k >> 3] &= ~(1 << (k & 7)); if (ns) shiftForce--; }
}

static void ps2Poll() {
  static bool ext = false, brk = false;
#if PS2_DEBUG
  static uint32_t dbgT = 0;
  if (millis() - dbgT > 2000) {
    dbgT = millis();
    Serial.printf("PS2 fronti clock=%lu  CLK=%d DATA=%d\n", (unsigned long)ps2edges, digitalRead(PS2_CLOCK_PIN), digitalRead(PS2_DATA_PIN));
  }
#endif
  while (ps2h != ps2t) {
    uint8_t sc = ps2q[ps2t]; ps2t = (ps2t + 1) & 63;
#if PS2_DEBUG
    Serial.printf("PS2 scancode %02X\n", sc);
#endif
    if (sc == 0xE0) { ext = true; continue; }
    if (sc == 0xF0) { brk = true; continue; }
    if (sc == 0xE1 || sc == 0xAA || sc == 0xFA) continue;
    ps2Handle(sc, ext, !brk);
    ext = brk = false;
  }
}
