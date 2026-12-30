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
// PIC20 - Commodore VIC20 emulator per Raspberry Pi Pico (core arduino-pico)
// Librerie: TFT_eSPI, TJpg_Decoder (SD/LittleFS/I2S sono nel core)
// Board: Raspberry Pi Pico, Flash Size con FS (es. 2MB: Sketch 1MB / FS 1MB), CPU 300MHz
#include <SPI.h>
#include <SD.h>
#include <LittleFS.h>
#include <TFT_eSPI.h>
#include <TJpg_Decoder.h>
#include "hardware/vreg.h"
#include "pico/stdlib.h"
#include "config.h"
#include "vfs.h"
#include "d64.h"
#include "emu.h"
#include "ui.h"

TFT_eSPI tft;

// ============================================================ video su core 1
#define OUT_W 312
#define OUT_X ((320 - OUT_W) / 2)
#define OUT_Y ((240 - FB_H) / 2)
static uint16_t lineBuf[OUT_W * 8];

static void pushFrame(const uint8_t *fb) {
  tft.startWrite();
  tft.setAddrWindow(OUT_X, OUT_Y, OUT_W, FB_H);
  for (int y = 0; y < FB_H; y += 8) {
    uint16_t *o = lineBuf;
    for (int r = 0; r < 8; r++) {
      const uint8_t *s = fb + (y + r) * FB_W;
      for (int x = 0; x < FB_W; x += 2) {
        uint16_t a = pal565[s[x] & 15], b = pal565[s[x + 1] & 15];
        *o++ = a; *o++ = a; *o++ = b;          // 2 pixel -> 3 (scala 1.5x)
      }
    }
    tft.pushPixels(lineBuf, OUT_W * 8);
  }
  tft.endWrite();
}

void setup1() {}
void loop1() {
  if (videoRun && showIdx >= 0) {
    int i = showIdx; videoBusy = true; showIdx = -1;
    pushFrame(fbuf[i]);
    videoBusy = false;
  } else delayMicroseconds(300);
}

// ============================================================ sessione di emulazione
static bool machineLive = false;      // true dopo il primo avvio: abilita RESUME

static void loadBasicFromDisk() {     // F10: carica un .prg da /Pic20/disk nella macchina in corso
  size_t len = 0; uint8_t *b = uiPickDisk(len);
  if (b) { loadPrg(b, len, false); free(b); }
}

// Esegue l'emulazione finche' l'utente non torna al menu (F12 / tasto menu).
static void emuSession() {
  for (;;) {
    tft.fillScreen(TFT_BLACK); tft.setSwapBytes(false);
    int r = emuRun();                       // 0 = menu, 1 = salva (F9), 2 = carica (F10)
    tft.setSwapBytes(true);
    if (r == EMU_SAVE) saveBasic();
    else if (r == EMU_LOAD) loadBasicFromDisk();
    else break;
  }
  machineLive = true;
  gMainSel = ACT_RESUME;                    // al ritorno nel menu il cursore e' su RESUME
}

static void launch(int exp, uint8_t *prg, size_t len, bool autorun) {
  bool cart = prg && len > 2 && prg[0] == 0x00 && prg[1] == 0xA0;     // PRG a $A000
  machineInit(exp, cart);
  if (prg) {
    if (cart) memcpy(ramA, prg + 2, min(len - 2, (size_t)0x2000));
    else { emuBootHeadless(120); loadPrg(prg, len, autorun); }
  }
  emuSession();
}

// ============================================================ setup / loop
static void fatal(const char *a, const char *b) {
  tft.fillScreen(TFT_BLACK);
  drawStr(a, 6, 80, 1, TFT_RED, TL_DATUM); drawStr(b, 6, 100, 1, TFT_RED, TL_DATUM);
  for (;;) delay(1000);
}

void setup() {
#if PS2_DEBUG
  Serial.begin(115200);
#endif
#if OVERCLOCK_KHZ
  if (rp2040.f_cpu() < (uint32_t)OVERCLOCK_KHZ * 1000UL) {
    vreg_set_voltage(VREG_VOLTAGE_1_30); delay(5);
    set_sys_clock_khz(OVERCLOCK_KHZ, false);
  }
#endif
  const uint8_t jp[] = {JOY_UP, JOY_DOWN, JOY_LEFT, JOY_RIGHT, JOY_FIRE, BTN_MENU};
  for (uint8_t p : jp) pinMode(p, INPUT_PULLUP);
  ps2Begin();
  tft.init(); tft.setRotation(TFT_ROTATION); tft.fillScreen(TFT_BLACK); tft.setSwapBytes(true);
  uiInit();
  palInit();

  SPI1.setSCK(SD_SCK); SPI1.setTX(SD_MOSI); SPI1.setRX(SD_MISO);
  if (SD.begin(SD_CS, SPI1)) fsList[nFs++] = &vfsSD;
  if (LittleFS.begin()) fsList[nFs++] = &vfsLfs;
  if (!nFs) fatal("NO FILESYSTEM", "SD / LittleFS not available");

  if (!loadRom("basic.bin", romBasic, 0x2000)) fatal("ROM MISSING:", ROOT_DIR "/roms/basic.bin (8192 B)");
  if (!loadRom("kernal.bin", romKernal, 0x2000)) fatal("ROM MISSING:", ROOT_DIR "/roms/kernal.bin (8192 B)");
  if (!loadRom("char.bin", romChar, 0x1000)) fatal("ROM MISSING:", ROOT_DIR "/roms/char.bin (4096 B)");
  audioBegin();
}

void loop() {
  size_t len = 0; uint8_t *buf; int e;
  switch (uiMainMenu(machineLive)) {
    case ACT_BASIC: {                                 // BASIC con o senza espansione
      static int be = 0;
      e = uiExpansionMenu("START BASIC", be);
      if (e >= 0) { be = e; launch(e, nullptr, 0, true); }
      break;
    }
    case ACT_GAMES: {                                 // giochi: scelta espansione -> browser copertine
      static int ge = 0;
      for (;;) {
        ge = uiExpansionMenu("PLAY GAMES", ge);
        if (ge < 0) { ge = 0; break; }
        while ((buf = uiPickGame(ge, len)) != nullptr) { launch(ge, buf, len, true); free(buf); }
      }
      break;
    }
    case ACT_LOADBAS:                                 // BASIC + programma da /Pic20/disk (senza RUN)
      e = uiExpansionMenu("LOAD BASIC FILE", 0);
      if (e >= 0 && (buf = uiPickDisk(len)) != nullptr) { launch(e, buf, len, false); free(buf); }
      break;
    case ACT_RESUME:                                  // riprende la macchina senza reset
      emuSession();
      break;
  }
}
