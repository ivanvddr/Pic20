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

// MOS 6522 VIA: solo registri e timer. Le porte (tastiera, joystick) sono collegate in bus.h
struct Via {
  uint8_t orb, ora, ddrb, ddra, acr, pcr, ifr, ier, sr, t2ll;
  uint16_t t1l; int32_t t1c, t2c; bool t1armed, t2armed;
  void reset() { orb = ora = ddrb = ddra = acr = pcr = ifr = ier = sr = t2ll = 0; t1l = 0xFFFF; t1c = t2c = 0xFFFF; t1armed = t2armed = false; }
  inline bool irq() const { return (ifr & ier & 0x7F) != 0; }
  inline void tick(int n) {
    t1c -= n;
    if (t1c < 0) {
      if (acr & 0x40) { int32_t per = t1l + 2; while (t1c < 0) { t1c += per; ifr |= 0x40; } }
      else { if (t1armed) { ifr |= 0x40; t1armed = false; } t1c &= 0xFFFF; }
    }
    t2c -= n;
    if (t2c < 0) { if (t2armed) { ifr |= 0x20; t2armed = false; } t2c &= 0xFFFF; }
  }
  void write(uint8_t r, uint8_t v) {
    switch (r) {
      case 0: orb = v; ifr &= ~0x18; break;
      case 1: ora = v; ifr &= ~0x03; break;
      case 15: ora = v; break;
      case 2: ddrb = v; break; case 3: ddra = v; break;
      case 4: case 6: t1l = (t1l & 0xFF00) | v; break;
      case 5: t1l = (t1l & 0x00FF) | (v << 8); t1c = t1l; ifr &= ~0x40; t1armed = true; break;
      case 7: t1l = (t1l & 0x00FF) | (v << 8); ifr &= ~0x40; break;
      case 8: t2ll = v; break;
      case 9: t2c = (v << 8) | t2ll; ifr &= ~0x20; t2armed = true; break;
      case 10: sr = v; break; case 11: acr = v; break; case 12: pcr = v; break;
      case 13: ifr &= ~(v & 0x7F); break;
      case 14: if (v & 0x80) ier |= (v & 0x7F); else ier &= ~(v & 0x7F); break;
    }
  }
  uint8_t read(uint8_t r) {
    switch (r) {
      case 4: ifr &= ~0x40; return t1c & 0xFF; case 5: return (t1c >> 8) & 0xFF;
      case 6: return t1l & 0xFF; case 7: return t1l >> 8;
      case 8: ifr &= ~0x20; return t2c & 0xFF; case 9: return (t2c >> 8) & 0xFF;
      case 2: return ddrb; case 3: return ddra;
      case 10: return sr; case 11: return acr; case 12: return pcr;
      case 13: return (ifr & 0x7F) | (irq() ? 0x80 : 0);
      case 14: return ier | 0x80;
    }
    return 0xFF;
  }
};
