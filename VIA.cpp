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

#include "VIA.h"
#include "PS2Keyboard.h"
#include "FunduinoJoystick.h"
#include <string.h>

VIA::VIA(VIAType type) : viaType(type) {
    keyboard = nullptr;
    joystick = nullptr;
    nmiPending = false;
    reset();
}

void VIA::reset() {
    orb = 0xFF;
    ora = 0xFF;
    ddrb = 0x00;
    ddra = 0x00;
    
    t1c = 0xFFFF;
    t1l = 0xFFFF;
    t1Running = false;
    t1FreeRun = false;
    t1PB7Mode = false;
    
    t2c = 0xFFFF;
    t2l = 0xFF;
    t2Running = false;
    t2CountPB6 = false;
    
    sr = 0x00;
    srMode = 0x00;
    acr = 0x00;
    pcr = 0x00;
    ifr = 0x00;
    ier = 0x00;
    ora_nh = 0xFF;
    nmiPending = false;
}

void VIA::setKeyboard(PS2Keyboard* kb) {
    keyboard = kb;
}

void VIA::setJoystick(FunduinoJoystick* joy) {
    joystick = joy;
}

uint8_t VIA::read(uint8_t address) {
    address &= 0x0F;
    uint8_t val = 0xFF;

    switch (address) {
        case 0x00: val = readPortB(); break;
        case 0x01: 
            val = readPortA(); 
            clearIRQFlag(VIA_IRQ_CA1); 
            break;
        case 0x02: val = ddrb; break;
        case 0x03: val = ddra; break;
        case 0x04: val = t1c & 0xFF; clearIRQFlag(VIA_IRQ_T1); break;
        case 0x05: val = (t1c >> 8) & 0xFF; break;
        case 0x06: val = t1l & 0xFF; break;
        case 0x07: val = (t1l >> 8) & 0xFF; break;
        case 0x08: val = t2c & 0xFF; clearIRQFlag(VIA_IRQ_T2); break;
        case 0x09: val = (t2c >> 8) & 0xFF; break;
        case 0x0A: val = sr; break;
        case 0x0B: val = acr; break;
        case 0x0C: val = pcr; break;
        case 0x0D: val = ifr; break;
        case 0x0E: val = ier | 0x80; break;
        case 0x0F: val = readPortA(); break; // Port A senza handshake
    }
    return val;
}

void VIA::write(uint8_t address, uint8_t value) {
    address &= 0x0F;
    
    switch (address) {
        case 0x00:
            orb = value;
            clearIRQFlag(VIA_IRQ_CB1 | VIA_IRQ_CB2);
            writePortB(value);
            break;
            
        case 0x01:
            ora = value;
            clearIRQFlag(VIA_IRQ_CA1 | VIA_IRQ_CA2);
            writePortA(value);
            break;
            
        case 0x02: ddrb = value; break;
        case 0x03: ddra = value; break;
        
        case 0x04: t1l = (t1l & 0xFF00) | value; break;
        case 0x05:
            t1l = (t1l & 0x00FF) | (value << 8);
            t1c = t1l;
            clearIRQFlag(VIA_IRQ_T1);
            startTimer1();
            break;
        case 0x06: t1l = (t1l & 0xFF00) | value; break;
        case 0x07:
            t1l = (t1l & 0x00FF) | (value << 8);
            clearIRQFlag(VIA_IRQ_T1);
            break;
        
        case 0x08: t2l = value; break;
        case 0x09:
            t2c = (value << 8) | t2l;
            clearIRQFlag(VIA_IRQ_T2);
            startTimer2();
            break;
        
        case 0x0A:
            sr = value;
            clearIRQFlag(VIA_IRQ_SR);
            break;
        
        case 0x0B:
            acr = value;
            t1FreeRun = (acr & 0x40) != 0;
            t1PB7Mode = (acr & 0x80) != 0;
            t2CountPB6 = (acr & 0x20) != 0;
            srMode = (acr >> 2) & 0x07;
            break;
        
        case 0x0C: pcr = value; break;
        case 0x0D: clearIRQFlag(value & 0x7F); break;
        case 0x0E:
            if (value & 0x80) {
                ier |= (value & 0x7F);
            } else {
                ier &= ~(value & 0x7F);
            }
            updateIRQ();
            break;
        case 0x0F:
            ora = value;
            writePortA(value);
            break;
    }
}

uint8_t VIA::readPortA() {
    uint8_t input = 0xFF;

    // VIA1: joystick UP/DOWN/LEFT/FIRE su Port A bit 2-5. Il quinto
    // segnale (RIGHT) e' invece su VIA2 Port B bit 7 - vedi readPortB().
    if (viaType == VIA_1 && joystick) {
        uint8_t joyState = joystick->readDebounced();
        if (!(joyState & 0x01)) input &= ~0x04; // Up    (PA2)
        if (!(joyState & 0x02)) input &= ~0x08; // Down  (PA3)
        if (!(joyState & 0x04)) input &= ~0x10; // Left  (PA4)
        if (!(joyState & 0x10)) input &= ~0x20; // Fire  (PA5)
    }

    // VIA2: Tastiera - legge colonne dalle righe selezionate da Port B
    if (viaType == VIA_2 && keyboard) {
        input = keyboard->scanKeyboard(orb);  // orb = righe selezionate
    }

    return (ora & ddra) | (input & ~ddra);
}

uint8_t VIA::readPortB() {
    uint8_t input = 0xFF;

    if (viaType == VIA_2 && joystick) {
        uint8_t joyState = joystick->readDebounced();
        if (!(joyState & 0x08)) input &= ~0x80; // Right (PB7)
    }

    uint8_t result = (orb & ddrb) | (input & ~ddrb);

    return result;
}

void VIA::writePortA(uint8_t value) {
    ora = value;
}

void VIA::writePortB(uint8_t value) {
    orb = value;
}

uint8_t VIA::scanKeyboard(uint8_t columnMask) {
    if (viaType == VIA_1 && keyboard) {
        return keyboard->scanKeyboard(columnMask);
    }
    return 0xFF;
}

void VIA::tick(uint32_t cycles) {
    if (t1Running) {
        if (t1c <= cycles) {
            setIRQFlag(VIA_IRQ_T1);
            if (t1FreeRun) {
                t1c = t1l;
            } else {
                t1Running = false;
                t1c = 0xFFFF;
            }
            if (t1PB7Mode) {
                orb ^= 0x80;
            }
        } else {
            t1c -= cycles;
        }
    }
    
    if (t2Running && !t2CountPB6) {
        if (t2c <= cycles) {
            setIRQFlag(VIA_IRQ_T2);
            t2Running = false;
            t2c = 0xFFFF;
        } else {
            t2c -= cycles;
        }
    }
}

inline void VIA::updateIRQ() {
    if (hasIRQ()) {
        ifr |= 0x80;
    } else {
        ifr &= 0x7F;
    }
}

void VIA::setIRQFlag(uint8_t flag) {
    ifr |= flag;
    updateIRQ();
    // Sul VIC-20 reale l'uscita IRQ di VIA1 e' collegata alla linea NMI
    // della CPU (e' per questo che il tasto RESTORE, cablato su VIA1/CA1,
    // funziona anche con gli interrupt mascherati da SEI), mentre VIA2
    // genera il regolare IRQ mascherabile. 
    if (viaType == VIA_1 && (ifr & 0x80)) {
        nmiPending = true;
    }
}

inline void VIA::clearIRQFlag(uint8_t flag) {
    ifr &= ~(flag & 0x7F);
    updateIRQ();
}

inline void VIA::startTimer1() { t1Running = true; }
inline void VIA::startTimer2() { t2Running = true; }
inline void VIA::stopTimer1() { t1Running = false; }
inline void VIA::stopTimer2() { t2Running = false; }

void VIA::dumpRegisters() {
    Serial.printf("=== VIA #%d ===\n", viaType == VIA_1 ? 1 : 2);
    Serial.printf("ORB: $%02X (DDR: $%02X)\n", orb, ddrb);
    Serial.printf("ORA: $%02X (DDR: $%02X)\n", ora, ddra);
    Serial.println("================");
}