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

// ---- Tastiera PS/2
#define PS2_CLOCK_PIN 14
#define PS2_DATA_PIN  15
#define PS2_DEBUG     0      // 1 = stampa sulla seriale (115200) fronti di clock e scancode

// ---- Joystick passivo (interruttori verso GND, pullup interni)
#define JOY_UP    2
#define JOY_DOWN  3
#define JOY_LEFT  4
#define JOY_RIGHT 5
#define JOY_FIRE  6
#define BTN_MENU  7      // torna al menu (tieni premuto ~0.1s)

// ---- SD su SPI1
#define SD_SCK  10
#define SD_MOSI 11
#define SD_MISO 12
#define SD_CS   13

// ---- Uscita audio: scegli UNA delle due (cambia solo la riproduzione dei campioni, il resto e' identico)
#define AUDIO_I2S 0           // MAX98357 via I2S (default)
#define AUDIO_PWM 1           // PAM8403 via PWM + filtro passa-basso, come nel vecchio Pic20
#ifndef AUDIO_OUTPUT
#define AUDIO_OUTPUT AUDIO_I2S
#endif

// AUDIO_I2S -> MAX98357  (LRCLK = I2S_BCLK + 1)
#define I2S_BCLK 26
#define I2S_DOUT 28
// AUDIO_PWM -> PAM8403: GPIO del segnale PWM verso il filtro RC (vedi README del vecchio Pic20: 1.5k + 22nF + 10uF)
#define AUDIO_PWM_PIN 15      // attenzione: GP15 e' anche LRCLK dell'I2S, quindi usare uno solo dei due

// ---- Emulazione
#define VIC_PAL      1        // 1 = PAL (50Hz, 1.108MHz)  0 = NTSC (60Hz, 1.022MHz)
#define SAMPLE_RATE  22050
#define AUDIO_GAIN_I2S 300    // volume dei campioni (0..~450 senza clipping)
#define AUDIO_GAIN_PWM 300
#if AUDIO_OUTPUT == AUDIO_PWM
#define AUDIO_GAIN AUDIO_GAIN_PWM
#else
#define AUDIO_GAIN AUDIO_GAIN_I2S
#endif
#define OVERCLOCK_KHZ 300000  // 0 = non toccare il clock
#define TFT_ROTATION 1

#define ROOT_DIR "/Pic20"     // /Pic20/roms/{basic,kernal,char}.bin  e  /Pic20/games/<exp>/
