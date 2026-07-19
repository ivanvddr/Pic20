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
#ifndef VIC20LOADER_H
#define VIC20LOADER_H

#include "cpu.h"
#include "LittleFS.h"
#include <SD.h>
 
enum FSType {
    FS_NONE,
    FS_SD,
    FS_LITTLEFS
};
 
class Vic20Loader {
private:
    cpu* _cpu;
 
    // Stato PRG caricato
    bool     _prgCaricato        = false;
    uint16_t _indirizzoInizioPRG = 0;
    uint16_t _indirizzoFinePRG   = 0;
 
    // Filesystem
    FSType _currentFS       = FS_NONE;
    bool   _filesystemReady = false;
    char   _selectedGamePath[128];
 
    bool initSD();
 
    // Verifica che il range $inizio-$fine cada in RAM valida
    // per la configurazione di espansione attiva.
    bool verificaCompatibilita(uint16_t inizio, uint16_t fine);
 
    // Controlla se il PRG caricato è un programma BASIC tokenizzato
    // (analisi strutturale: load address noto + link riga valido).
    bool isPRGBasic() const;
 
public:
    explicit Vic20Loader(cpu* cpuRef);
 
    // ========================================
    // Filesystem
    // ========================================
    bool initFilesystem(FSType preferredFS = FS_LITTLEFS);
    FSType getCurrentFilesystem() const { return _currentFS; }
    bool   isFilesystemReady()    const { return _filesystemReady; }
    File   openFile(const char* path, const char* mode = "r");
    bool   fileExists(const char* path);
    void   closeFilesystem();
 
    // ========================================
    // Path gioco selezionato (dal browser)
    // ========================================
    void        setSelectedGame(const char* path);
    const char* getSelectedGame() const { return _selectedGamePath; }
 
    // ========================================
    // Caricamento PRG
    // ========================================
 
    // Carica da file su filesystem (alloca buffer temporaneo)
    bool caricaPRG(const char* nomeFile);
 
    // Carica da buffer già in RAM
    bool caricaPRGDaBuffer(uint8_t* buffer, size_t dimensione);
 
    // Carica in streaming (file aperto esternamente, per file grandi)
    bool caricaPRGStreaming(File& file);
 
    // Carica il gioco impostato con setSelectedGame()
    bool caricaGiocoSelezionato();
 
    // ========================================
    // Esecuzione PRG
    // ========================================
 
    // Imposta i puntatori BASIC nella zero page ($2B-$38).
    // IMPORTANTE: chiamare DOPO il warm start del BASIC, non prima,
    // perché il warm start (CLR) sovrascrive questi puntatori.
    void inizializzaPerPRG();
 
    // Avvia un PRG BASIC iniettando RUN nel keyboard buffer e
    // saltando al warm start. Funziona per PRG agli indirizzi
    // standard ($0401, $0801, $1001) dove il KERNAL reimposterebbe
    // TXTTAB allo stesso indirizzo durante il warm start.
    void eseguiRUN();
 
    // Variante sicura per PRG a indirizzi non standard:
    // sovrascrive $0281/$0282 (TXTTAB default usato da CLR)
    // prima del warm start, così CLR reimposta TXTTAB su indirizzo.
    void eseguiRUN_ConReinizializzazione();
 
    // Dispatcher automatico: rileva BASIC vs ML e sceglie il metodo.
    // Per ML: salta direttamente all'indirizzo di esecuzione.
    // Per BASIC: usa eseguiRUN() o eseguiRUN_ConReinizializzazione().
    // Se indirizzoInizio == 0, usa _indirizzoInizioPRG.
    void eseguiPRG(uint16_t indirizzoInizio = 0);
 
    // Salto diretto senza nessuna inizializzazione.
    // Per programmi ML che gestiscono da soli il setup.
    void eseguiPRGForzato(uint16_t indirizzo);
 
    // ========================================
    // Getters stato PRG
    // ========================================
    bool     isPrgCaricato()     const { return _prgCaricato; }
    uint16_t getIndirizzoInizio() const { return _indirizzoInizioPRG; }
    uint16_t getIndirizzoFine()   const { return _indirizzoFinePRG; }
 
    // ========================================
    // Debug
    // ========================================
    void elencaFilePRG();
    void debugMemoria(uint16_t inizio, uint16_t fine);
};

#endif