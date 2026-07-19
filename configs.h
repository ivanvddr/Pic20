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
#ifndef CONFIGS_H
#define CONFIGS_H

#include <stdint.h>
#include <TFT_eSPI.h>
#include "ps2.h"

// =====================
// Configurazione HW
// =====================

// Display SPI (ILI9341)
#define TFT_CS   17
#define TFT_DC   21
#define TFT_RST  20  // Se non usato, metti -1

// VIC-20 PAL: 1.108 MHz CPU clock
#define VIC20_CPU_HZ 1108405
#define CYCLES_PER_FRAME (VIC20_CPU_HZ / 50)  // 50 Hz PAL = 22168 cicli/frame
#define CYCLES_PER_LINE (CYCLES_PER_FRAME / 312)  // ca 71 cicli/linea

// Display ILI9341
#define DISPLAY_WIDTH 320
#define DISPLAY_HEIGHT 240

//overclock
#define PICO_CLOCK_KHZ 276000
//#define PICO_CLOCK_KHZ 300000

// PS/2 Keyboard
#define PS2_DATA_PIN 27
#define PS2_CLK_PIN  28
#define SKIP_DEBOUNCE_MS 300
#define KB_LAYOUT PS2_LAYOUT_IT

#define AUDIO_PIN  15

#define AUDIO_SAMPLE_RATE  22050

// SD Card
#define SD_CS      13
#define SD_MISO      12
#define SD_MOSI      11
#define SD_SCLK      10

#define REBOOT_BUTTON_PIN 26

// ============================================================================
// VIC-20 COLOR PALETTE (16 colori RGB565)
// ============================================================================
inline const uint16_t vic20_palette[16] = {
    0x0000,  // 0  - Black
    0xFFFF,  // 1  - White
    0xC800,  // 2  - Red
    0x07FF,  // 3  - Cyan
    0xC81F,  // 4  - Purple
    0x07E0,  // 5  - Green
    0x001F,  // 6  - Blue
    0xFFE0,  // 7  - Yellow
    0xFB60,  // 8  - Orange
    0xFD60,  // 9  - Light Orange
    0xFCE0,  // 10 - Pink
    0x87FF,  // 11 - Light Cyan
    0xFC1F,  // 12 - Light Purple
    0x87F0,  // 13 - Light Green
    0x841F,  // 14 - Light Blue
    0xFFF0   // 15 - Light Yellow
};

#endif