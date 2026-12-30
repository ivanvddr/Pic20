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

// Uscita audio. Il VIC genera sempre gli stessi campioni int16 (mono, centrati sullo zero) e li passa a
//   audioBegin()      : inizializza l'uscita (una volta, in setup)
//   audioPush(s)      : consegna un campione; BLOCCA quando il buffer e' pieno,
//                       cosi' l'audio fa da clock all'emulazione (50 Hz reali) in entrambe le modalita'.
// Si sceglie in config.h:  AUDIO_OUTPUT = AUDIO_I2S (MAX98357, default)  oppure  AUDIO_PWM (PAM8403).

#if AUDIO_OUTPUT == AUDIO_PWM
// ============================================================ PWM -> filtro RC -> PAM8403
// Come nel vecchio Pic20: la slice PWM va in wrap a SAMPLE_RATE, a ogni wrap un'interruzione preleva
// il campione successivo da un ring buffer e aggiorna il duty. Il campione int16 e' portato su 11 bit
// (silenzio = 1024) come nella versione precedente.
#include "hardware/pwm.h"
#include "hardware/irq.h"
#include "hardware/gpio.h"
#include "hardware/clocks.h"

#ifndef PWM_IRQ_WRAP
#define PWM_IRQ_WRAP PWM_IRQ_WRAP_0          // RP2350
#endif

#define APWM_BUF   1024                      // potenza di 2: ~46 ms a 22050 Hz
#define APWM_MASK  (APWM_BUF - 1)
#define APWM_MID   1024                      // silenzio (meta' scala a 11 bit)

static volatile uint16_t apwmBuf[APWM_BUF];
static volatile uint32_t apwmWr = 0, apwmRd = 0;
static uint32_t apwmSlice = 0, apwmWrap = 0, apwmLast = APWM_MID, apwmUnder = 0;

static void __not_in_flash_func(audioPwmIsr)() {
  pwm_clear_irq(apwmSlice);
  uint32_t r = apwmRd;
  if (r != apwmWr) { apwmLast = apwmBuf[r]; apwmRd = (r + 1) & APWM_MASK; apwmUnder = 0; }
  else if (++apwmUnder > 64) apwmLast = APWM_MID;          // buffer vuoto a lungo: torna al silenzio
  pwm_set_gpio_level(AUDIO_PWM_PIN, (apwmLast * apwmWrap) >> 11);
}

static void audioBegin() {
  for (int i = 0; i < APWM_BUF; i++) apwmBuf[i] = APWM_MID;
  apwmWr = apwmRd = 0;
  gpio_set_function(AUDIO_PWM_PIN, GPIO_FUNC_PWM);
  apwmSlice = pwm_gpio_to_slice_num(AUDIO_PWM_PIN);
  apwmWrap = clock_get_hz(clk_sys) / SAMPLE_RATE - 1;      // segue l'overclock effettivo
  pwm_set_wrap(apwmSlice, apwmWrap);
  pwm_set_clkdiv(apwmSlice, 1.0f);
  pwm_set_gpio_level(AUDIO_PWM_PIN, apwmWrap / 2);
  pwm_clear_irq(apwmSlice);
  pwm_set_irq_enabled(apwmSlice, true);
  irq_set_exclusive_handler(PWM_IRQ_WRAP, audioPwmIsr);
  irq_set_priority(PWM_IRQ_WRAP, 16);                      // alta priorita': timing stabile
  irq_set_enabled(PWM_IRQ_WRAP, true);
  pwm_set_enabled(apwmSlice, true);
}

static inline void audioPush(int16_t s) {
  uint16_t u = (uint16_t)(((int32_t)s + 32768) >> 5);      // 0..2047, zero -> 1024
  uint32_t w = apwmWr, n = (w + 1) & APWM_MASK;
  while (n == apwmRd) tight_loop_contents();               // buffer pieno: attende (pacing)
  apwmBuf[w] = u; apwmWr = n;
}

#else
// ============================================================ I2S -> MAX98357 (default)
#include <I2S.h>

static I2S i2s(OUTPUT);

static void audioBegin() {
  i2s.setBCLK(I2S_BCLK); i2s.setDATA(I2S_DOUT);
  i2s.setBitsPerSample(16); i2s.setBuffers(6, 256, 0);
  i2s.begin(SAMPLE_RATE);
}
static inline void audioPush(int16_t s) { i2s.write(s); i2s.write(s); }   // L e R

#endif
