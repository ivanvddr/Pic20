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
#include "PS2Keyboard.h"

extern "C" {
#include "hardware/irq.h"
#include "hardware/sync.h"
#include "hardware/gpio.h"
}

// Variabili statiche
int PS2Keyboard::dataPin = 0;
int PS2Keyboard::clkPin = 0;
volatile uint8_t PS2Keyboard::keyMatrix[8] __attribute__((aligned(4))) = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
PS2KeyboardMode PS2Keyboard::currentMode = PS2_MODE_DISABLED;
PS2KeyboardLayout PS2Keyboard::currentLayout = PS2_LAYOUT_US;
PS2Keyboard* PS2Keyboard::instance = nullptr;
volatile bool PS2Keyboard::processingEnabled = true;

// Tracking tasti premuti
static uint8_t pressedKeys[16] = {0};
static uint8_t pressedCount = 0;

volatile uint32_t PS2Keyboard::isrCallCount = 0;
volatile uint32_t PS2Keyboard::scancodeCount = 0;
volatile uint32_t PS2Keyboard::matrixUpdateCount = 0;

PS2Keyboard::PS2Keyboard() {
    instance = this;
}

void PS2Keyboard::begin(int data, int clk, PS2KeyboardLayout layout) {
    dataPin = data;
    clkPin = clk;
    currentLayout = layout;

    for (int i = 0; i < 8; i++) {
        keyMatrix[i] = 0xFF;
    }
    
    pressedCount = 0;

    for (int i = 0; i < 16; i++) {
        pressedKeys[i] = 0;
    }
    
    bool isrWasActive = (isrCallCount > 0);
    
    if (!isrWasActive) {
        isrCallCount = 0;
        scancodeCount = 0;
        matrixUpdateCount = 0;
        
        Serial.printf("PS/2 Keyboard: DATA=%d, CLK=%d (primo init)\n", dataPin, clkPin);
    } else {
        Serial.printf("PS/2 Keyboard: RE-INIT (preservo ISR count=%u)\n", isrCallCount);
    }

    PS2_init(dataPin, clkPin);
    setLayout(layout);
    PS2_setISRHook(&isrCallCount);
}

void PS2Keyboard::setLayout(PS2KeyboardLayout layout) {
    currentLayout = layout;
    
    switch (layout) {
        case PS2_LAYOUT_US:
            PS2_selectKeyMap((PS2Keymap_t*)&PS2Keymap_US);
            Serial.println("Keyboard layout: US");
            break;
            
        case PS2_LAYOUT_IT:
            PS2_selectKeyMap((PS2Keymap_t*)&PS2Keymap_IT);
            Serial.println("Keyboard layout: IT");
            break;
    }
}

void PS2Keyboard::setMode(PS2KeyboardMode mode) {
    currentMode = mode;
    
    switch (mode) {
        case PS2_MODE_DISABLED:
            processingEnabled = false;
            Serial.println("PS2Keyboard: DISABLED");
            break;
            
        case PS2_MODE_CORE0:
            processingEnabled = true;
            Serial.println("PS2Keyboard: CORE0 mode (timer)");
            break;
            
        case PS2_MODE_CORE1:
            processingEnabled = true;
            Serial.println("PS2Keyboard: CORE1 mode (loop)");
            break;
    }
}

void PS2Keyboard::processKeys(uint8_t maxKeys) {
    if (!processingEnabled) {
        return;
    }
    
    uint8_t processed = 0;
    
    while (processed < maxKeys) {
        uint8_t scancode = get_scan_code();
        
        if (scancode == 0) {
            break;
        }
        
        scancodeCount++;
        handleScancode(scancode);
        processed++;
    }
}

void PS2Keyboard::handleScancode(uint8_t scancode) {
    static bool breakNext = false;
    
    if (scancode == 0xF0) {
        breakNext = true;
        return;
    }
    
    if (breakNext) {
        breakNext = false;
        releaseScancode(scancode);
        return;
    }
    
    pressScancode(scancode);
}

// ============================================================================
// MAPPATURE SCANCODE → MATRIX (SOLO VIC-20)
// ============================================================================

struct ScancodeMapping {
    uint8_t scancode;
    uint8_t col;  // Colonna (0-7)
    uint8_t row;  // Riga (0-7)
};

// ============================================================================
// MAPPATURA VIC-20 CORRETTA
// ============================================================================
// Matrice VIC-20 (Port B seleziona Row, Port A legge Col):
//        Col:  0    1    2    3    4    5    6    7
// Row 0:       1    3    5    7    9    +    £    DEL
// Row 1:       ←    W    R    Y    I    P    *    RET
// Row 2:    CTRL   A    D    G    J    L    ;    →
// Row 3:    STOP   S    F    H    K    :    =    F1
// Row 4:    CMDR   Z    C    B    M    .   RSHIFT F3
// Row 5:   SPACE   Q    E    T    U    O    @    F5
// Row 6:     RUN LSHIFT X   V    N    ,    /    F7
// Row 7:       2    4    6    8    0    -   HOME  ↑
// ============================================================================
static const ScancodeMapping scancodeMapVIC20[] = {
    // Numeri
    {0x16, 0, 0},  // 1
    {0x1E, 0, 7},  // 2
    {0x26, 1, 0},  // 3
    {0x25, 1, 7},  // 4
    {0x2E, 2, 0},  // 5
    {0x36, 2, 7},  // 6
    {0x3D, 3, 0},  // 7
    {0x3E, 3, 7},  // 8
    {0x46, 4, 0},  // 9
    {0x45, 4, 7},  // 0
    
    // Simboli numerici
    {0x55, 6, 5},  // +
    {0x4E, 6, 6},  // -
    
    // Lettere
    {0x1C, 1, 2},  // A
    {0x32, 3, 4},  // B
    {0x21, 2, 4},  // C
    {0x23, 2, 2},  // D
    {0x24, 1, 6},  // E
    {0x2B, 2, 5},  // F
    {0x34, 3, 2},  // G
    {0x33, 3, 5},  // H
    {0x43, 4, 1},  // I
    {0x3B, 4, 2},  // J
    {0x42, 4, 5},  // K
    {0x4B, 5, 2},  // L
    {0x3A, 4, 4},  // M
    {0x31, 4, 3},  // N
    {0x44, 4, 6},  // O
    {0x4D, 5, 1},  // P
    {0x15, 0, 6},  // Q
    {0x2D, 2, 1},  // R
    {0x1B, 1, 5},  // S
    {0x2C, 2, 6},  // T
    {0x3C, 3, 6},  // U
    {0x2A, 3, 3},  // V
    {0x1D, 1, 1},  // W
    {0x22, 2, 3},  // X
    {0x35, 3, 1},  // Y
    {0x1A, 1, 4},  // Z
    
    // Simboli e punteggiatura
    {0x29, 0, 4},  // SPACE
    {0x41, 5, 6},  // ,
    {0x49, 5, 4},  // .
    {0x4A, 6, 6},  // /
    {0x4C, 6, 2},  // ;
    {0x52, 5, 5},  // :  (due punti)
    {0x54, 6, 3},  // =  (uguale)
    {0x5B, 6, 2},  // @
    {0x0E, 6, 1},  // *  (asterisco)
    
    // Tasti speciali
    {0x5A, 7, 1},  // RETURN
    {0x66, 7, 0},  // DEL/BACKSPACE
    {0x76, 0, 3},  // ESC (STOP)
    
    // SHIFT
    {0x12, 6, 4},  // SHIFT Left
    {0x59, 6, 4},  // SHIFT Right
    
    // CTRL e CMDR
    {0x14, 0, 2},  // CTRL
    {0x11, 0, 4},  // ALT (CMDR)
    
    // Function keys
    //{0x05, 7, 3},  // F1
    //{0x06, 7, 4},  // F3
    //{0x04, 7, 5},  // F5
    //{0x0C, 7, 6},  // F7
    //{0x01, 0, 6},  // RUN (F9)
    
    // Cursori
    //{0x6B, 0, 1},  // LEFT (←)
    {0x74, 7, 2},  // RIGHT (→)
    //{0x75, 7, 3},  // UP (↑)
    {0x72, 7, 3},  // DOWN (condiviso con UP, gestito da SHIFT)
    {0x6C, 6, 7},  // HOME
};

// ============================================================================
// HELPER: Trova col/row da scancode (sempre VIC-20)
// ============================================================================
static bool findMapping(uint8_t scancode, uint8_t* col, uint8_t* row) {
    for (size_t i = 0; i < sizeof(scancodeMapVIC20) / sizeof(ScancodeMapping); i++) {
        if (scancodeMapVIC20[i].scancode == scancode) {
            *col = scancodeMapVIC20[i].col;
            *row = scancodeMapVIC20[i].row;
            return true;
        }
    }
    return false;
}

// In pressScancode - quando un tasto viene premuto
void PS2Keyboard::pressScancode(uint8_t scancode) {
    uint8_t col, row;
    
    if (!findMapping(scancode, &col, &row)) {
        #ifdef DEBUG_KEYBOARD
        Serial.printf("Scancode not mapped: 0x%02X\n", scancode);
        #endif
        return;
    }
    
    // Verifica se già premuto
    for (uint8_t i = 0; i < pressedCount; i++) {
        if (pressedKeys[i] == scancode) {
            return;
        }
    }
    
    // Aggiungi alla lista
    if (pressedCount < 16) {
        pressedKeys[pressedCount++] = scancode;
    }
    
    // Aggiorna matrice - ora keyMatrix[row] contiene le colonne
    uint32_t irq_state = save_and_disable_interrupts();
    
    keyMatrix[row] &= ~(1 << col);  // <-- CAMBIATO: ora row è l'indice, col il bit
    
    __dmb();
    __dsb();
    __isb();
    
    restore_interrupts(irq_state);
    
    matrixUpdateCount++;
    
    #ifdef DEBUG_KEYBOARD
    Serial.printf("Press: 0x%02X → Matrix[%d][%d] (pressed: %d)\n", 
                 scancode, row, col, pressedCount);  // <-- ordine invertito nel log
    #endif
}

void PS2Keyboard::releaseScancode(uint8_t scancode) {
    bool found = false;
    for (uint8_t i = 0; i < pressedCount; i++) {
        if (pressedKeys[i] == scancode) {
            for (uint8_t j = i; j < pressedCount - 1; j++) {
                pressedKeys[j] = pressedKeys[j + 1];
            }
            pressedCount--;
            found = true;
            break;
        }
    }
    
    if (!found) {
        #ifdef DEBUG_KEYBOARD
        Serial.printf("Release of unpressed key: 0x%02X\n", scancode);
        #endif
        return;
    }
    
    // Ricostruisci matrice da zero
    uint32_t irq_state = save_and_disable_interrupts();
    
    for (int i = 0; i < 8; i++) {
        keyMatrix[i] = 0xFF;  // tutti i bit a 1 = nessun tasto premuto
    }
    
    for (uint8_t i = 0; i < pressedCount; i++) {
        uint8_t col, row;
        if (findMapping(pressedKeys[i], &col, &row)) {
            keyMatrix[row] &= ~(1 << col);  // <-- CAMBIATO: ora row è l'indice
        }
    }
    
    __dmb();
    __dsb();
    
    restore_interrupts(irq_state);
    
    #ifdef DEBUG_KEYBOARD
    Serial.printf("Release: 0x%02X (pressed: %d)\n", scancode, pressedCount);
    #endif
}

uint8_t PS2Keyboard::scanKeyboard(uint8_t rowMask) {
    // rowMask: byte con bit bassi per le righe da leggere (dal VIA Port B)
    // Restituisce: byte con bit bassi per le colonne attive sulle righe selezionate
    
    uint8_t result = 0xFF;  // partiamo con tutti i bit alti (nessuna colonna attiva)
    
    uint32_t irq_state = save_and_disable_interrupts();
    __dmb();
    __dsb();
    
    // Itera su tutte le righe
    for (int row = 0; row < 8; row++) {
        // Se questa riga è selezionata (bit basso in rowMask)
        if (!(rowMask & (1 << row))) {
            // AND bit a bit: se una colonna è attiva in UNA riga, rimane attiva
            // (logica wired-AND della matrice fisica)
            result &= keyMatrix[row];
        }
    }
    
    __dmb();
    restore_interrupts(irq_state);
    
    return result;
}

void PS2Keyboard::core1_entry() {
    if (instance) {
        instance->core1_loop();
    }
}

void PS2Keyboard::core1_loop() {
    Serial.println("PS2Keyboard Core1 loop started");
    
    const uint32_t POLL_INTERVAL_US = 1000;
    uint32_t next_poll = time_us_32();
    
    while (true) {
        while ((int32_t)(time_us_32() - next_poll) < 0) {
            tight_loop_contents();
        }
        
        if (processingEnabled) {
            processKeys(16);
        }
        
        next_poll += POLL_INTERVAL_US;
        
        uint32_t now = time_us_32();
        if ((int32_t)(now - next_poll) > (int32_t)(POLL_INTERVAL_US * 2)) {
            next_poll = now;
        }
    }
}