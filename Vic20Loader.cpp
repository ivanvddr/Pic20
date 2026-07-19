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

#include "Vic20Loader.h"
#include "configs.h"
 
Vic20Loader::Vic20Loader(cpu* cpuRef) : _cpu(cpuRef) {
    if (!cpuRef) Serial.println("ERROR: Null CPU in Vic20Loader!");
    _selectedGamePath[0] = '\0';
}
 
// ============================================================
// FILESYSTEM
// ============================================================
 
bool Vic20Loader::initFilesystem(FSType preferredFS) {
    if (_filesystemReady) {
        Serial.printf("Filesystem already initialized (%s)\n",
                      _currentFS == FS_SD ? "SD" : "LittleFS");
        return true;
    }
    Serial.println("Filesystem initialization...");
    if (preferredFS == FS_LITTLEFS) {
        if (LittleFS.begin()) { _currentFS = FS_LITTLEFS; _filesystemReady = true; Serial.println("LittleFS OK"); return true; }
        if (initSD())          { _currentFS = FS_SD;       _filesystemReady = true; Serial.println("SD OK (fallback)"); return true; }
    } else if (preferredFS == FS_SD) {
        if (initSD())          { _currentFS = FS_SD;       _filesystemReady = true; Serial.println("SD OK"); return true; }
        if (LittleFS.begin())  { _currentFS = FS_LITTLEFS; _filesystemReady = true; Serial.println("LittleFS OK (fallback)"); return true; }
    }
    Serial.println("No filesystem available!");
    return false;
}
 
bool Vic20Loader::initSD() {
    SPI1.setRX(SD_MISO); SPI1.setTX(SD_MOSI);
    SPI1.setSCK(SD_SCLK); SPI1.setCS(SD_CS);
    SPI1.begin(); delay(100);
    // Forza un clock SPI basso e sicuro, invece del default
    const uint32_t SD_SPI_CLOCK = 10000000; // 10 MHz
    if (!SD.begin(SD_CS, SD_SPI_CLOCK, SPI1)) { Serial.println("SD init failed!"); return false; }
    return true;
}
 
File Vic20Loader::openFile(const char* path, const char* mode) {
    if (!_filesystemReady) { Serial.println("Filesystem not initialized!"); return File(); }
    if (_currentFS == FS_SD)       return SD.open(path, mode);
    if (_currentFS == FS_LITTLEFS) return LittleFS.open(path, mode);
    return File();
}
 
bool Vic20Loader::fileExists(const char* path) {
    if (!_filesystemReady) return false;
    if (_currentFS == FS_SD)       return SD.exists(path);
    if (_currentFS == FS_LITTLEFS) return LittleFS.exists(path);
    return false;
}
 
void Vic20Loader::closeFilesystem() {
    if (_currentFS == FS_SD) { Serial.println("SD closure..."); SD.end(); SPI1.end(); Serial.println("SD closed"); }
    _filesystemReady = false;
}
 
// ============================================================
// PATH GIOCO SELEZIONATO
// ============================================================
 
void Vic20Loader::setSelectedGame(const char* path) {
    if (path) {
        strncpy(_selectedGamePath, path, sizeof(_selectedGamePath) - 1);
        _selectedGamePath[sizeof(_selectedGamePath) - 1] = '\0';
        Serial.printf("Game selected: %s\n", _selectedGamePath);
    }
}
 
// ============================================================
// VERIFICA COMPATIBILITÀ PRG vs ESPANSIONE
// ============================================================
bool Vic20Loader::verificaCompatibilita(uint16_t inizio, uint16_t fine) {
    if (!_cpu) return false;
    uint8_t  exp    = _cpu->getRAMExpansion();
    uint16_t ramTop = _cpu->getRamTopLimit();
 
    if (exp == 0) {
        bool inRamBassa = (inizio < 0x0400 && fine < 0x0400);
        bool inRamAlta  = (inizio >= 0x1000 && fine < 0x2000);
        if (!inRamBassa && !inRamAlta) {
            Serial.printf("WARNING: PRG $%04X-$%04X incompatibile (non espanso)!\n", inizio, fine);
            return false;
        }
        return true;
    }
    if (fine < ramTop) return true;
    if (exp >= 4 && inizio >= 0xA000 && fine < 0xC000) return true;
 
    Serial.printf("WARNING: PRG $%04X-$%04X supera RAM $0000-$%04X\n", inizio, fine, ramTop - 1);
    return false;
}
 
// ============================================================
// CARICAMENTO PRG
// ============================================================
 
bool Vic20Loader::caricaPRG(const char* nomeFile) {
    if (!_cpu || (!_filesystemReady && !initFilesystem())) return false;
    File file = openFile(nomeFile, "r");
    if (!file) { Serial.printf("Cannot open: %s\n", nomeFile); return false; }
 
    size_t dim = file.size();
    if (dim < 3) { file.close(); return false; }
 
    uint8_t* buf = (uint8_t*)malloc(dim);
    if (!buf) { file.close(); return false; }
    file.read(buf, dim);
    file.close();
 
    bool ok = caricaPRGDaBuffer(buf, dim);
    free(buf);
    return ok;
}
 
bool Vic20Loader::caricaPRGDaBuffer(uint8_t* buffer, size_t dimensione) {
    if (!_cpu || dimensione < 3) return false;
 
    uint16_t loadAddr = buffer[0] | ((uint16_t)buffer[1] << 8);
    size_t   progSize = dimensione - 2;
    uint16_t endAddr  = loadAddr + (uint16_t)(progSize - 1);
 
    if ((uint32_t)loadAddr + progSize > 0x10000) {
        Serial.println("PRG too large"); return false;
    }
 
    Serial.printf("PRG: $%04X-$%04X (%u bytes)\n", loadAddr, endAddr, progSize);
 
    if (!verificaCompatibilita(loadAddr, endAddr)) {
        Serial.println("PRG aborted: incompatible RAM"); return false;
    }
 
    for (size_t i = 0; i < progSize; i++)
        _cpu->mem_write(loadAddr + (uint16_t)i, buffer[i + 2]);
 
    _indirizzoInizioPRG = loadAddr;
    _indirizzoFinePRG   = endAddr;
    _prgCaricato = true;
 
    Serial.printf("PRG loaded: $%04X-$%04X\n", loadAddr, endAddr);
    return true;
}
 
bool Vic20Loader::caricaPRGStreaming(File& file) {
    if (!_cpu || !file || file.available() < 3) return false;
 
    uint8_t  addrLow  = file.read();
    uint8_t  addrHigh = file.read();
    uint16_t loadAddr = addrLow | ((uint16_t)addrHigh << 8);
 
    size_t   fileSize = file.size();
    size_t   progSize = fileSize - 2;
    uint16_t endAddr  = (uint16_t)(loadAddr + progSize - 1);
 
    Serial.printf("PRG streaming: $%04X-$%04X (%u bytes)\n", loadAddr, endAddr, progSize);
 
    if (!verificaCompatibilita(loadAddr, endAddr)) {
        Serial.println("PRG aborted: incompatible RAM"); return false;
    }
 
    uint32_t addr = loadAddr;
    size_t   n    = 0;
    while (file.available() && addr <= 0xFFFF) {
        _cpu->mem_write((uint16_t)addr++, file.read());
        if (++n % 1024 == 0) Serial.printf("  ...%u KB\n", n / 1024);
    }
 
    _indirizzoInizioPRG = loadAddr;
    _indirizzoFinePRG   = (uint16_t)(addr - 1);
    _prgCaricato        = true;
 
    Serial.printf("PRG streaming OK: %u bytes ($%04X-$%04X)\n",
                  n, _indirizzoInizioPRG, _indirizzoFinePRG);
    return n > 0;
}
 
bool Vic20Loader::caricaGiocoSelezionato() {
    if (!_cpu || _selectedGamePath[0] == '\0') return false;
    Serial.printf("Loading: %s\n", _selectedGamePath);
    File f = openFile(_selectedGamePath, "r");
    if (!f) { Serial.println("ERROR opening file!"); return false; }
    bool ok = caricaPRGStreaming(f);
    f.close();
    Serial.println(ok ? "Game loaded!" : "Loading ERROR!");
    return ok;
}
 
// ============================================================
// INIZIALIZZAZIONE PUNTATORI BASIC
// ============================================================
// Imposta nella zero page i puntatori che descrivono al BASIC
// dove si trovano il programma e la memoria disponibile.
//
// NOTA: questa funzione NON chiama CLR né LINKPRG.
// CLR è pericoloso perché può reinizializzare il VIC e
// sovrascrivere il codice ML dei giochi.
// LINKPRG non è necessario se il PRG è caricato al suo
// indirizzo nativo (i link delle righe sono già corretti).
// ============================================================
void Vic20Loader::inizializzaPerPRG() {
    if (!_cpu || !_prgCaricato) return;
 
    uint16_t basicStart = _indirizzoInizioPRG;
    uint16_t endAddr    = _indirizzoFinePRG + 1;
 
    // Byte prima del programma = $00 (terminatore riga BASIC precedente)
    if (basicStart > 0) _cpu->mem_write(basicStart - 1, 0x00);
 
    // Top della memoria BASIC
    uint16_t memLimit = (_cpu->getRAMExpansion() == 0) ? 0x2000
                                                        : _cpu->getRamTopLimit();
 
    //CORRETTO: Usa mem_write() per rispettare il memory mapping
    _cpu->mem_write(0x2B, basicStart & 0xFF);   // TXTTAB lo
    _cpu->mem_write(0x2C, basicStart >> 8);     // TXTTAB hi
    _cpu->mem_write(0x2D, endAddr & 0xFF);      // VARTAB lo
    _cpu->mem_write(0x2E, endAddr >> 8);        // VARTAB hi
    _cpu->mem_write(0x2F, endAddr & 0xFF);      // ARYTAB lo
    _cpu->mem_write(0x30, endAddr >> 8);        // ARYTAB hi
    _cpu->mem_write(0x31, endAddr & 0xFF);      // STREND lo
    _cpu->mem_write(0x32, endAddr >> 8);        // STREND hi
    _cpu->mem_write(0x33, memLimit & 0xFF);     // FRETOP lo
    _cpu->mem_write(0x34, memLimit >> 8);       // FRETOP hi
    _cpu->mem_write(0x37, memLimit & 0xFF);     // MEMSIZ lo
    _cpu->mem_write(0x38, memLimit >> 8);       // MEMSIZ hi
 
    Serial.printf("inizializzaPerPRG: TXTTAB=$%04X VARTAB=$%04X MEMSIZ=$%04X\n",
                  basicStart, endAddr, memLimit);
}
 
// ============================================================
// RILEVAMENTO TIPO PRG
// ============================================================
bool Vic20Loader::isPRGBasic() const {
    if (!_prgCaricato || !_cpu) return false;
    uint16_t addr = _indirizzoInizioPRG;
    if (addr != 0x0401 && addr != 0x0801 && addr != 0x1001) return false;
    uint16_t link = _cpu->mem_read(addr) | ((uint16_t)_cpu->mem_read(addr + 1) << 8);
    return (link > addr && link <= _indirizzoFinePRG);
}
 

void Vic20Loader::eseguiRUN() {
    if (!_cpu || !_prgCaricato) return;
 
    Serial.printf("eseguiRUN: PRG=$%04X-$%04X\n",
                  _indirizzoInizioPRG, _indirizzoFinePRG);
 
    // --------------------------------------------------------
    // Step 1: inietta "RUN\r" nel keyboard buffer
    // --------------------------------------------------------
    _cpu->memory[0x0277] = 'R';
    _cpu->memory[0x0278] = 'U';
    _cpu->memory[0x0279] = 'N';
    _cpu->memory[0x027A] = 0x0D;  // Carriage Return
    _cpu->memory[0x00C6] = 4;     // NDX: 4 caratteri nel buffer
 
    // --------------------------------------------------------
    // Step 2: salta al main loop BASIC ($C474)
    // Non tocco sp: mantengo lo stack come lo ha lasciato
    // il KERNAL dopo il boot (Vic20setup ha già eseguito milioni
    // di cicli e il BASIC è fermo a READY con stack valido).
    // Non resettare sp a $FF: potrebbe rompere il BASIC loop.
    // --------------------------------------------------------
    _cpu->pc        = 0xC474;
    _cpu->cpustatus = FLAG_CONSTANT;  // FLAG_INTERRUPT=0 = interrupt abilitati
 
    Serial.printf("eseguiRUN: → $C474, NDX=%d buf='%c%c%c'\n",
                  _cpu->memory[0x00C6],
                  _cpu->memory[0x0277],
                  _cpu->memory[0x0278],
                  _cpu->memory[0x0279]);
    Serial.printf("  TXTTAB=$%04X VARTAB=$%04X MEMSIZ=$%04X SP=$%02X\n",
                  _cpu->memory[0x2B] | (_cpu->memory[0x2C] << 8),
                  _cpu->memory[0x2D] | (_cpu->memory[0x2E] << 8),
                  _cpu->memory[0x37] | (_cpu->memory[0x38] << 8),
                  _cpu->sp);
}
 
void Vic20Loader::eseguiRUN_ConReinizializzazione() {
    eseguiRUN();
}
 
// ============================================================
// ESECUZIONE GENERICA PRG (BASIC o ML)
// ============================================================
void Vic20Loader::eseguiPRG(uint16_t indirizzoInizio) {
    if (!_cpu) return;
    if (!_prgCaricato && indirizzoInizio == 0) { Serial.println("No PRG loaded"); return; }
 
    uint16_t addr = (indirizzoInizio != 0) ? indirizzoInizio : _indirizzoInizioPRG;
 
    bool isBasicAddr   = (addr == 0x0401 || addr == 0x0801 || addr == 0x1001);
    bool looksLikeBasic = isBasicAddr && isPRGBasic();
 
    if (looksLikeBasic) {
        Serial.printf("BASIC PRG at $%04X → eseguiRUN\n", addr);
        eseguiRUN();
    } else {
        Serial.printf("ML PRG at $%04X → direct jump\n", addr);
        inizializzaPerPRG();
        _cpu->pc        = addr;
        _cpu->a         = 0; _cpu->x = 0; _cpu->y = 0;
        _cpu->sp        = 0xFF;
        _cpu->cpustatus = FLAG_CONSTANT;
    }
}
 
void Vic20Loader::eseguiPRGForzato(uint16_t indirizzo) {
    if (!_cpu) return;
    Serial.printf("Forced exec at $%04X\n", indirizzo);
    _cpu->pc        = indirizzo;
    _cpu->a         = 0; _cpu->x = 0; _cpu->y = 0;
    _cpu->sp        = 0xFF;
    _cpu->cpustatus = FLAG_CONSTANT;
}

// ============================================================
// DEBUG
// ============================================================
 
void Vic20Loader::elencaFilePRG() {
    if (!_filesystemReady && !initFilesystem()) { Serial.println("No filesystem"); return; }
    Serial.println("PRG files:");
    if (_currentFS == FS_LITTLEFS) {
        Dir dir = LittleFS.openDir("/");
        while (dir.next()) {
            String nome = dir.fileName();
            if (nome.endsWith(".prg") || nome.endsWith(".PRG")) {
                File f = dir.openFile("r");
                if (f) { Serial.printf("  %s (%d bytes)\n", nome.c_str(), f.size()); f.close(); }
            }
        }
    } else if (_currentFS == FS_SD) {
        File root = SD.open("/");
        if (!root) { Serial.println("SD root error"); return; }
        File file = root.openNextFile();
        while (file) {
            if (!file.isDirectory()) {
                String nome = file.name();
                if (nome.endsWith(".prg") || nome.endsWith(".PRG"))
                    Serial.printf("  %s (%d bytes)\n", nome.c_str(), file.size());
            }
            file.close();
            file = root.openNextFile();
        }
        root.close();
    }
}
 
void Vic20Loader::debugMemoria(uint16_t inizio, uint16_t fine) {
    if (!_cpu) return;
    for (uint16_t addr = inizio; addr <= fine; addr += 16) {
        Serial.printf("$%04X: ", addr);
        for (int i = 0; i < 16 && (addr + i) <= fine; i++)
            Serial.printf("%02X ", _cpu->mem_read(addr + i));
        Serial.println();
    }
}