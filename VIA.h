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
#ifndef VIA_H
#define VIA_H

#include <Arduino.h>
#include <stdint.h>

// Forward declarations
class PS2Keyboard;
class FunduinoJoystick;

// ============================================================================
// VIA 6522 - Versatile Interface Adapter
// ============================================================================
// VIC-20 ha 2 chip VIA:
//   VIA #1 ($9110-$911F)
//   VIA #2 ($9120-$912F)
// ============================================================================

#define VIA_REGISTERS 16

class VIA {
public:
    enum VIAType {
        VIA_1,  // Keyboard & Joystick
        VIA_2   // User port & NMI
    };
    
    VIA(VIAType type);
    
    // Inizializzazione
    void reset();
    void setKeyboard(PS2Keyboard* kb);
    void setJoystick(FunduinoJoystick* joy);  // VIC-20: una sola porta
    
    // Accesso registri
    uint8_t read(uint8_t address);
    void write(uint8_t address, uint8_t value);
    
    // Timer tick (chiamato ogni ciclo CPU)
    void tick(uint32_t cycles);
    
    // IRQ/NMI management
    bool hasIRQ() const { return (ifr & ier & 0x7F) != 0; }
    bool hasNMI() const { return nmiPending; }
    void clearNMI() { nmiPending = false; }
    
    // Keyboard scan (solo VIA #1)
    uint8_t scanKeyboard(uint8_t columnMask);
    
    // Debug
    void dumpRegisters();
    
private:
    VIAType viaType;
    
    // ========== VIA REGISTERS ==========
    // Port A & B
    uint8_t orb;   // $00: Output Register B
    uint8_t ora;   // $01: Output Register A
    uint8_t ddrb;  // $02: Data Direction Register B (0=input, 1=output)
    uint8_t ddra;  // $03: Data Direction Register A
    
    // Timer 1 (16-bit)
    uint16_t t1c;     // $04-$05: Timer 1 Counter
    uint16_t t1l;     // $06-$07: Timer 1 Latch
    bool t1Running;
    bool t1FreeRun;   // Continuous mode
    bool t1PB7Mode;   // Output on PB7
    
    // Timer 2 (16-bit)
    uint16_t t2c;     // $08-$09: Timer 2 Counter
    uint16_t t2l;     // $08: Timer 2 Latch (low byte only)
    bool t2Running;
    bool t2CountPB6;  // Count PB6 pulses instead of clock
    
    // Shift Register
    uint8_t sr;       // $0A: Shift Register
    uint8_t srMode;   // Shift mode (from ACR)
    
    // Auxiliary Control Register
    uint8_t acr;      // $0B: Auxiliary Control Register
    
    // Peripheral Control Register
    uint8_t pcr;      // $0C: Peripheral Control Register
    
    // Interrupt Flag & Enable Registers
    uint8_t ifr;      // $0D: Interrupt Flag Register
    uint8_t ier;      // $0E: Interrupt Enable Register
    
    // Port A without handshake
    uint8_t ora_nh;   // $0F: ORA without handshake
    
    // ========== PERIPHERALS (VIA #1 only) ==========
    PS2Keyboard* keyboard;
    FunduinoJoystick* joystick;  // VIC-20: una sola porta joystick
    
    // ========== NMI (VIA #2 only) ==========
    bool nmiPending;
    
    // ========== HELPER METHODS ==========
    inline void updateIRQ();
    inline void setIRQFlag(uint8_t flag);
    inline void clearIRQFlag(uint8_t flag);
    
    // Port I/O
    uint8_t readPortA();
    uint8_t readPortB();
    void writePortA(uint8_t value);
    void writePortB(uint8_t value);
    
    // Timer helpers
    inline void startTimer1();
    inline void startTimer2();
    inline void stopTimer1();
    inline void stopTimer2();
};

// ============================================================================
// VIA IRQ FLAGS (bits in IFR/IER)
// ============================================================================
#define VIA_IRQ_CA2     0x01
#define VIA_IRQ_CA1     0x02
#define VIA_IRQ_SR      0x04
#define VIA_IRQ_CB2     0x08
#define VIA_IRQ_CB1     0x10
#define VIA_IRQ_T2      0x20
#define VIA_IRQ_T1      0x40
#define VIA_IRQ_ANY     0x80  // Set if any IRQ active

#endif // VIA_H