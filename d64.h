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
#include <FS.h>

struct D64Entry { char name[17]; uint8_t t, s; };

static uint32_t d64Off(int t, int s) {
  int off = 0;
  for (int i = 1; i < t; i++) off += (i <= 17) ? 21 : (i <= 24) ? 19 : (i <= 30) ? 18 : 17;
  return (uint32_t)(off + s) * 256;
}

static bool d64ReadSector(File &f, int t, int s, uint8_t *buf) {
  if (t < 1 || t > 40) return false;
  if (!f.seek(d64Off(t, s))) return false;
  return f.read(buf, 256) == 256;
}

// elenca i file PRG nella directory (traccia 18, settore 1)
static int d64List(File &f, D64Entry *out, int maxn) {
  uint8_t sec[256]; int t = 18, s = 1, n = 0, guard = 0;
  while (t && guard++ < 20 && n < maxn) {
    if (!d64ReadSector(f, t, s, sec)) break;
    for (int i = 0; i < 8 && n < maxn; i++) {
      uint8_t *e = sec + i * 32; uint8_t type = e[2];
      if ((type & 0x07) != 2 || !(type & 0x80)) continue;
      out[n].t = e[3]; out[n].s = e[4];
      int len = 0;
      for (int k = 0; k < 16; k++) {
        uint8_t c = e[5 + k]; if (c == 0xA0) break;
        if (c >= 0xC1 && c <= 0xDA) c -= 0x80;
        if (c < 32 || c > 126) c = '?';
        out[n].name[len++] = c;
      }
      out[n].name[len] = 0; n++;
    }
    t = sec[0]; s = sec[1];
  }
  return n;
}

// legge un file (catena di settori). Restituisce i byte (incluso header load address)
static size_t d64ReadFile(File &f, int t, int s, uint8_t *dst, size_t maxlen) {
  uint8_t sec[256]; size_t n = 0; int guard = 0;
  while (t && guard++ < 700) {
    if (!d64ReadSector(f, t, s, sec)) return 0;
    int cnt = sec[0] ? 254 : (sec[1] > 1 ? sec[1] - 1 : 0);
    if (n + cnt > maxlen) return 0;
    memcpy(dst + n, sec + 2, cnt); n += cnt;
    t = sec[0]; s = sec[1];
  }
  return n;
}
