/*
 * Questo file fa parte del progetto Pic20.
 *
 * Copyright (C) 2026 Ivan Vettori
 *
 * Questo file si ispira e trae spunti dal progetto Fake6502 CPU emulator
 * degli autori Mike Chambers e David MHS Webster
 *
 * Puoi ridistribuirlo e/o modificarlo secondo i termini della GPLv3.
 *
 * Questo programma è distribuito nella speranza che sia utile,
 * ma SENZA ALCUNA GARANZIA; senza neppure la garanzia implicita
 * di COMMERCIABILITÀ o IDONEITÀ PER UN PARTICOLARE SCOPO.
 * Vedi la licenza GPLv3 per maggiori dettagli.
 */


#ifndef CPU_H
#define CPU_H

#include <stdint.h>
#include "VIC.h"
#include "VIA.h"
#include "Vic20Loader.h"
#include "kernal.h"
#include "basic.h"
#include "char_rom.h"

// Forward declarations
class VIC;
class VIA;

// CPU Flags
#define FLAG_CARRY 0x01
#define FLAG_ZERO 0x02
#define FLAG_INTERRUPT 0x04
#define FLAG_DECIMAL 0x08
#define FLAG_BREAK 0x10
#define FLAG_CONSTANT 0x20
#define FLAG_OVERFLOW 0x40
#define FLAG_SIGN 0x80
#define BASE_STACK 0x100

// VIC-20 Memory Configuration
// Base: 5KB + Espansioni: max 32KB = 37KB totali
#define RAMSIZE 65536            
#define VIC20_RAM_SIZE 5120      // 5KB base RAM (0x0000-0x13FF)
#define COLOR_RAM_SIZE 512       // 512 bytes color RAM
#define CHAR_ROM_SIZE 4096       // 4KB character ROM
#define KERNAL_ROM_SIZE 8192     // 8KB KERNAL ROM
#define BASIC_ROM_SIZE 8192      // 8KB BASIC ROM

class cpu {
  friend class VIC;
  friend class Vic20Loader;
 
public:
  cpu();

  uint16_t debugWriteCount = 0;
  uint16_t debugWriteMin = 0xFFFF;
  uint16_t debugWriteMax = 0;
  
  int execCPU(int tickcount=1);
  void resetCPU();
  uint16_t getpc();
  uint8_t getop();
  
  inline uint8_t mem_read(uint16_t addr) __attribute__((always_inline)) {
      return mem_read_fast(addr);    
  }

  inline void mem_write(uint16_t addr, uint8_t val) __attribute__((always_inline)) {
      mem_write_fast(addr, val);
  }
  
  // VIC-20 Memory arrays
  uint8_t memory[RAMSIZE];
  uint8_t colorram[COLOR_RAM_SIZE];
  
  void setVIC(VIC* vic);
  void setVIA1(VIA* via1);
  void setVIA2(VIA* via2);
  void nmi();
  void irq();
  
  // RAM Expansion control
  void setRAMExpansion(uint8_t blocks);  // 0-4 blocchi da 8KB
  uint8_t getRAMExpansion() const { return ramExpansion; }
  void invalidateVICCache() { if (_vic) _vic->invalidateCache(); }
  uint16_t getTotalRAM() const { return 5120 + (ramExpansion * 8192); }

  inline uint16_t getRamTopLimit() { return ramTopLimit; }

  // CPU registers
  uint16_t pc;
  uint8_t sp, a, x, y, cpustatus;

private:
  VIC* _vic;
  VIA* _via1;
  VIA* _via2;
  
  // RAM Expansion tracking
  uint8_t ramExpansion;  // 0-4 blocchi da 8KB (0=unexpanded, 4=+32KB)
  bool blk0Installed;
  uint16_t ramTopLimit;    // limite superiore del blocco RAM contiguo
  
  // ========================================================================
  // Dispatch table con function pointer
  // ========================================================================
  typedef void (cpu::*OpcodeHandler)();
  static OpcodeHandler opcodeTable[256];
  static bool opcodeTableInitialized;
  static void initOpcodeTable();
  
  // Stack operations
  inline void push16(uint16_t pushval) __attribute__((always_inline));
  inline void push8(uint8_t pushval) __attribute__((always_inline));
  inline uint16_t pull16() __attribute__((always_inline));
  inline uint8_t pull8() __attribute__((always_inline));


  // ========================================================================
  // ISTRUZIONI FUSE: Tutte le istruzioni con addressing mode incorporato
  // ========================================================================
  
  // LDA - Load Accumulator
  void op_lda_imm();
  void op_lda_zp();
  void op_lda_zpx();
  void op_lda_abs();
  void op_lda_absx();
  void op_lda_absy();
  void op_lda_indx();
  void op_lda_indy();
  
  // LDX - Load X
  void op_ldx_imm();
  void op_ldx_zp();
  void op_ldx_zpy();
  void op_ldx_abs();
  void op_ldx_absy();
  
  // LDY - Load Y
  void op_ldy_imm();
  void op_ldy_zp();
  void op_ldy_zpx();
  void op_ldy_abs();
  void op_ldy_absx();
  
  // STA - Store Accumulator
  void op_sta_zp();
  void op_sta_zpx();
  void op_sta_abs();
  void op_sta_absx();
  void op_sta_absy();
  void op_sta_indx();
  void op_sta_indy();
  
  // STX - Store X
  void op_stx_zp();
  void op_stx_zpy();
  void op_stx_abs();
  
  // STY - Store Y
  void op_sty_zp();
  void op_sty_zpx();
  void op_sty_abs();
  
  // ADC - Add with Carry
  void op_adc_imm();
  void op_adc_zp();
  void op_adc_zpx();
  void op_adc_abs();
  void op_adc_absx();
  void op_adc_absy();
  void op_adc_indx();
  void op_adc_indy();
  
  // SBC - Subtract with Carry
  void op_sbc_imm();
  void op_sbc_zp();
  void op_sbc_zpx();
  void op_sbc_abs();
  void op_sbc_absx();
  void op_sbc_absy();
  void op_sbc_indx();
  void op_sbc_indy();
  
  // AND - Logical AND
  void op_and_imm();
  void op_and_zp();
  void op_and_zpx();
  void op_and_abs();
  void op_and_absx();
  void op_and_absy();
  void op_and_indx();
  void op_and_indy();
  
  // ORA - Logical OR
  void op_ora_imm();
  void op_ora_zp();
  void op_ora_zpx();
  void op_ora_abs();
  void op_ora_absx();
  void op_ora_absy();
  void op_ora_indx();
  void op_ora_indy();
  
  // EOR - Logical XOR
  void op_eor_imm();
  void op_eor_zp();
  void op_eor_zpx();
  void op_eor_abs();
  void op_eor_absx();
  void op_eor_absy();
  void op_eor_indx();
  void op_eor_indy();
  
  // CMP - Compare Accumulator
  void op_cmp_imm();
  void op_cmp_zp();
  void op_cmp_zpx();
  void op_cmp_abs();
  void op_cmp_absx();
  void op_cmp_absy();
  void op_cmp_indx();
  void op_cmp_indy();
  
  // CPX/CPY - Compare X/Y
  void op_cpx_imm();
  void op_cpx_zp();
  void op_cpx_abs();
  void op_cpy_imm();
  void op_cpy_zp();
  void op_cpy_abs();
  
  // BIT - Bit Test
  void op_bit_zp();
  void op_bit_abs();
  
  // ASL - Arithmetic Shift Left
  void op_asl_acc();
  void op_asl_zp();
  void op_asl_zpx();
  void op_asl_abs();
  void op_asl_absx();
  
  // LSR - Logical Shift Right
  void op_lsr_acc();
  void op_lsr_zp();
  void op_lsr_zpx();
  void op_lsr_abs();
  void op_lsr_absx();
  
  // ROL - Rotate Left
  void op_rol_acc();
  void op_rol_zp();
  void op_rol_zpx();
  void op_rol_abs();
  void op_rol_absx();
  
  // ROR - Rotate Right
  void op_ror_acc();
  void op_ror_zp();
  void op_ror_zpx();
  void op_ror_abs();
  void op_ror_absx();
  
  // INC/DEC - Increment/Decrement
  void op_inc_zp();
  void op_inc_zpx();
  void op_inc_abs();
  void op_inc_absx();
  void op_dec_zp();
  void op_dec_zpx();
  void op_dec_abs();
  void op_dec_absx();
  void op_inx();
  void op_iny();
  void op_dex();
  void op_dey();
  
  // Branches
  void op_bpl();
  void op_bmi();
  void op_bvc();
  void op_bvs();
  void op_bcc();
  void op_bcs();
  void op_bne();
  void op_beq();
  
  // Jumps/Calls
  void op_jmp_abs();
  void op_jmp_ind();
  void op_jsr();
  void op_rts();
  void op_rti();
  void op_brk();
  
  // Stack
  void op_pha();
  void op_pla();
  void op_php();
  void op_plp();
  
  // Transfers
  void op_tax();
  void op_txa();
  void op_tay();
  void op_tya();
  void op_tsx();
  void op_txs();
  
  // Flags
  void op_clc();
  void op_sec();
  void op_cli();
  void op_sei();
  void op_clv();
  void op_cld();
  void op_sed();
  void op_nop();
  
  // NOP variants
  void op_nop_imm();
  void op_nop_zp();
  void op_nop_zpx();
  void op_nop_abs();
  void op_nop_absx();
  
  // ========================================================================
  // ILLEGAL OPCODES FUSED
  // ========================================================================
  
  // SLO (ASL + ORA)
  void op_slo_zp();
  void op_slo_zpx();
  void op_slo_abs();
  void op_slo_absx();
  void op_slo_absy();
  void op_slo_indx();
  void op_slo_indy();
  
  // RLA (ROL + AND)
  void op_rla_zp();
  void op_rla_zpx();
  void op_rla_abs();
  void op_rla_absx();
  void op_rla_absy();
  void op_rla_indx();
  void op_rla_indy();
  
  // SRE (LSR + EOR)
  void op_sre_zp();
  void op_sre_zpx();
  void op_sre_abs();
  void op_sre_absx();
  void op_sre_absy();
  void op_sre_indx();
  void op_sre_indy();
  
  // RRA (ROR + ADC)
  void op_rra_zp();
  void op_rra_zpx();
  void op_rra_abs();
  void op_rra_absx();
  void op_rra_absy();
  void op_rra_indx();
  void op_rra_indy();
  
  // LAX (LDA + LDX)
  void op_lax_zp();
  void op_lax_zpy();
  void op_lax_abs();
  void op_lax_absy();
  void op_lax_indx();
  void op_lax_indy();
  
  // SAX (Store A AND X)
  void op_sax_zp();
  void op_sax_zpy();
  void op_sax_abs();
  void op_sax_indx();
  
  // DCP (DEC + CMP)
  void op_dcp_zp();
  void op_dcp_zpx();
  void op_dcp_abs();
  void op_dcp_absx();
  void op_dcp_absy();
  void op_dcp_indx();
  void op_dcp_indy();
  
  // ISC (INC + SBC)
  void op_isc_zp();
  void op_isc_zpx();
  void op_isc_abs();
  void op_isc_absx();
  void op_isc_absy();
  void op_isc_indx();
  void op_isc_indy();
  
  // Altri illegal opcodes
  void op_anc_imm();
  void op_arr_imm();
  void op_alr_imm();
  void op_axs_imm();
  void op_shx_absy();
  void op_shy_absx();
  void op_las_absy();
  void op_tas_absy();
  void op_ahx_absy();
  void op_ahx_indy();
  void op_xaa_imm();
  void op_lxa_imm();

  // ========================================================================
  // VIC-20 Memory Management
  // ========================================================================
  
//
// LAYOUT MEMORIA VIC-20:
//
// $0000-$03FF  RAM (1KB) — zero page, stack, variabili sistema
// $0400-$0FFF  BUCO (non espanso) / RAM +3KB espansione / RAM (espanso)
// $1000-$1DFF  RAM (3.5KB) — programmi BASIC non espansi
// $1E00-$1FFF  RAM (0.5KB) — screen memory default (non espanso)
// $2000-$3FFF  RAM +8KB espansione (blocco 1)
// $4000-$5FFF  RAM +16KB espansione (blocco 2)
// $6000-$7FFF  RAM +24KB espansione (blocco 3)
// $8000-$8FFF  Character ROM (4KB)
// $9000-$900F  Registri VIC (MOS 6561)
// $9010-$910F  Specchio VIC (ripetuto ogni 16 byte, non emulato)
// $9110-$911F  VIA 1 (MOS 6522) — joystick, lightpen, cassette
// $9120-$912F  VIA 2 (MOS 6522) — tastiera, user port, IEC
// $9400-$97FF  Color RAM (512 nibble × 4 bit)
// $A000-$BFFF  RAM +32KB espansione (blocco 5) / Cartridge ROM
// $C000-$DFFF  BASIC ROM (8KB)
// $E000-$FFFF  KERNAL ROM (8KB)
//
// Note importanti:
// - Sul VIC-20 non espanso il BASIC usa $1001-$1DFF (load address $1001!)
// - Con +3KB (blocco 0): $0400-$0FFF diventa RAM, BASIC può usare $0401
// - Con +8KB (blocco 1): RAM da $2000, screen a $1E00, BASIC da $1001
// - Con +8KB spostato (praticamente tutti i giochi): load address $0801
//   → richiede +3KB OPPURE espansione che copre $0800
//
// ATTENZIONE: la Color RAM fisica è a $9400-$97FF (1KB di indirizzo)
// ma contiene solo 512 celle × 4 bit. Gli indirizzi $9600-$97FF
// sono alias di $9400-$95FF sul chip reale (mirroring).
// ============================================================================
 
inline uint8_t mem_read_fast(uint16_t addr) {

    // $0000-$1FFF: RAM base (5KB) + eventuale +3KB ($0400-$0FFF)
    if (addr < ramTopLimit) {
        if (addr >= 0x0400 && addr < 0x1000 && !blk0Installed) return 0xFF;  // buco non espanso
        return memory[addr];
    }

    // $2000-$7FFF: RAM espansione blocchi 1-3 (8KB ciascuno)
    if (addr >= 0x2000 && addr < 0x8000) {
        uint8_t block = (addr - 0x2000) / 0x2000 + 1;  // 1, 2 o 3
        if (block <= ramExpansion)
            return memory[addr];
        return 0xFF;  // blocco non installato: floating bus
    }

    // $8000-$8FFF: Character ROM (4KB)
    if (addr >= 0x8000 && addr < 0x9000)
        return charROM[addr & 0x0FFF];

    // $9000-$9FFF: I/O (VIC, VIA1, VIA2, Color RAM)
    if (addr >= 0x9000 && addr < 0xA000) {
        if (addr < 0x9100)
            return _vic ? _vic->readRegister(addr & 0x0F) : 0xFF;
        if (addr >= 0x9110 && addr < 0x9120)
            return _via1 ? _via1->read(addr & 0x0F) : 0xFF;
        if (addr >= 0x9120 && addr < 0x9130)
            return _via2 ? _via2->read(addr & 0x0F) : 0xFF;
        if (addr >= 0x9400 && addr < 0x9800)
            return colorram[addr & 0x01FF] | 0xF0;
        return 0xFF;
    }

    // $A000-$BFFF: RAM espansione blocco 4 (+32KB) oppure Cartridge ROM
    if (addr >= 0xA000 && addr < 0xC000) {
        if (ramExpansion >= 4)
            return memory[addr];
        return 0xFF;  // non espanso e nessuna cartridge
    }

    // $C000-$DFFF: BASIC ROM (8KB)
    if (addr >= 0xC000 && addr < 0xE000)
        return basic[addr & 0x1FFF];

    // $E000-$FFFF: KERNAL ROM (8KB)
    if (addr >= 0xE000)
        return kernal[addr & 0x1FFF];

    return 0xFF;
}

inline void mem_write_fast(uint16_t addr, uint8_t value) {

    if (addr >= 0x0200 && addr < 0x0300) {
      debugWriteCount++;
      if (addr < debugWriteMin) debugWriteMin = addr;
      if (addr > debugWriteMax) debugWriteMax = addr;
    }

    // $0000-$1FFF: RAM base (5KB) + eventuale +3KB ($0400-$0FFF)
    if (addr < ramTopLimit) {
        if (addr >= 0x0400 && addr < 0x1000 && !blk0Installed) return;  // buco non espanso: scrittura ignorata
        memory[addr] = value;
        return;
    }

    // $2000-$7FFF: RAM espansione blocchi 1-3 (8KB ciascuno)
    if (addr >= 0x2000 && addr < 0x8000) {
        uint8_t block = (addr - 0x2000) / 0x2000 + 1;  // 1, 2 o 3
        if (block <= ramExpansion)
            memory[addr] = value;
        return;  // se blocco non installato: scrittura ignorata
    }

    // $8000-$8FFF: Character ROM — scrittura ignorata
    if (addr >= 0x8000 && addr < 0x9000)
        return;

    // $9000-$9FFF: I/O (VIC, VIA1, VIA2, Color RAM)
    if (addr >= 0x9000 && addr < 0xA000) {
        if (addr < 0x9100) {
            if (_vic) _vic->writeRegister(addr & 0x0F, value);
            return;
        }
        if (addr >= 0x9110 && addr < 0x9120) {
            if (_via1) _via1->write(addr & 0x0F, value);
            return;
        }
        if (addr >= 0x9120 && addr < 0x9130) {
            if (_via2) _via2->write(addr & 0x0F, value);
            return;
        }
        if (addr >= 0x9400 && addr < 0x9800) {
            colorram[addr & 0x01FF] = value & 0x0F;
            return;
        }
        return;  // altri indirizzi I/O: scrittura ignorata
    }

    // $A000-$BFFF: RAM espansione blocco 4 (+32KB)
    if (addr >= 0xA000 && addr < 0xC000) {
        if (ramExpansion >= 4)
            memory[addr] = value;
        return;  // ROM cartridge o non espanso: scrittura ignorata
    }

    // $C000-$FFFF: ROM (BASIC + KERNAL) — scrittura ignorata
}

};

#endif