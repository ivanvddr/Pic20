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
#include <SD.h>
#include <LittleFS.h>

// Adattatore unico per SD (SDClass) e LittleFS, che nel core non condividono una classe base
struct Vfs {
  bool sd;
  File open(const char *p, const char *m = "r") { return sd ? SD.open(p, m) : LittleFS.open(p, m); }
  bool exists(const char *p)                      { return sd ? SD.exists(p) : LittleFS.exists(p); }
  bool mkdir(const char *p)                       { return sd ? SD.mkdir(p) : LittleFS.mkdir(p); }
};
static Vfs vfsSD  = { true };
static Vfs vfsLfs = { false };
