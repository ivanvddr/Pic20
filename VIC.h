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
#ifndef VIC_H
#define VIC_H
 
#include <Arduino.h>
#include <TFT_eSPI.h>
#include "hardware/sync.h"
 
// Forward declaration
class cpu;
 
// ============================================================================
// VIC-20 VIDEO SPECIFICATIONS
// ============================================================================
 
#define VIC_MAX_COLUMNS     27
#define VIC_MAX_ROWS        32
#define VIC_CHAR_WIDTH       8
#define VIC_CHAR_HEIGHT      8
 
// Timing PAL
#define VIC_TOTAL_RASTER_LINES  312
#define VIC_FIRST_VISIBLE_LINE   28
#define VIC_LAST_VISIBLE_LINE   311
 
// Buffer 4-bit: 2 pixel per byte
#define VIC_MAX_BUFFER_WIDTH  (VIC_MAX_COLUMNS * VIC_CHAR_WIDTH)    // 216
#define VIC_MAX_BUFFER_HEIGHT (VIC_MAX_ROWS    * VIC_CHAR_HEIGHT)   // 256
#define VIC_BUFFER_SIZE       ((VIC_MAX_BUFFER_WIDTH * VIC_MAX_BUFFER_HEIGHT) / 2)
 
#define VIC_REGISTERS_COUNT  16

// ============================================================================
// PALETTE VIC-20 (16 colori RGB565)
// ============================================================================
extern const uint16_t vic20_palette[16];
 
// ============================================================================
// VIC CHIP CLASS
// ============================================================================
class VIC {
private:
 
    // -------------------------------------------------------------------------
    // Riferimenti
    // -------------------------------------------------------------------------
    cpu*      _cpu;
    TFT_eSPI* tft;
 
    // -------------------------------------------------------------------------
    // Registri VIC MOS 6561
    // -------------------------------------------------------------------------
    uint8_t registers[VIC_REGISTERS_COUNT];

    uint8_t masterVolume = 20; 
 
    inline uint8_t getInterlaceMode()    { return (registers[0x00] >> 7) & 0x01; }
    inline uint8_t getHorizontalOrigin() { return  registers[0x00] & 0x7F; }
    inline uint8_t getVerticalOrigin()   { return  registers[0x01]; }
    inline uint8_t getColumns()          { return  registers[0x02] & 0x7F; }
    inline uint8_t getRows()             { return (registers[0x03] & 0x7E) >> 1; }
    inline uint8_t getRasterValue()      { return ((registers[0x03] & 0x80) << 1) | registers[0x04]; }
    inline uint8_t getVolume()           { return  registers[0x0E] & 0x0F; }
    inline uint8_t getBackgroundColor()  { return (registers[0x0F] >> 4) & 0x0F; }
    inline uint8_t getBorderColor()      { return  registers[0x0F] & 0x07; }
    // Colore ausiliario multicolor ($900E bit 7-4). Il multicolor sul
    // VIC-20 NON e' un modo globale ma e' selezionato per-carattere da
    // Color RAM bit 3 (vedi renderTextLine()), quindi qui serve solo
    // l'accessor al registro, non un flag di modalita'.
    inline uint8_t getAuxiliaryColor()   { return (registers[0x0E] >> 4) & 0x0F; }
    inline uint8_t getCharHeight() { return (registers[0x03] & 0x01) ? 16 : 8; }
    inline uint8_t getEffectiveRows() {
      uint8_t rows = getRows();
      //if (getCharHeight() == 16 && rows >= 23) rows /= 2;
      return rows;
    }
 
    // -------------------------------------------------------------------------
    // Doppio buffer video 4-bit
    // -------------------------------------------------------------------------
    uint8_t*         videoBuffers[2];
    uint8_t          renderIdx;
    volatile uint8_t displayIdx;
    volatile bool    frameReady;
 
    uint16_t currentScreenWidth;
    uint16_t currentScreenHeight;
    uint16_t displayOffsetX;
    uint16_t displayOffsetY;

    volatile uint16_t displayScreenWidth;
    volatile uint16_t displayScreenHeight;
    volatile uint16_t displayOffX;
    volatile uint16_t displayOffY;
 
    static uint16_t* rgbFrameBuffer;
 
    // Lookup table per conversione 4-bit→RGB565
    static uint32_t pixelPairLookup[256];
    static bool     lookupInitialized;
 
    volatile bool dmaInProgress;
 
    // -------------------------------------------------------------------------
    // Stato raster
    // -------------------------------------------------------------------------
    // NOTA: il MOS 6560/6561 (VIC-20) non ha alcuna linea di interrupt.
    // Il polling della posizione raster su hardware reale si fa leggendo
    // $9003/$9004 in busy-loop (vedi readRegister()); l'IRQ periodico
    // (~60Hz, "jiffy clock") viene generato da VIA1 Timer1, non dal VIC.
    // Qui restava un meccanismo di "raster compare + IRQ" in stile
    // VIC-II (C64), mai armato da nessun punto del codice: rimosso per
    // fedelta' hardware piena.
    uint16_t rasterLine;
 
    // -------------------------------------------------------------------------
    // Memoria
    // -------------------------------------------------------------------------
    uint8_t* colorRAM;
    uint16_t cachedScreenMemory;
    uint16_t cachedCharsetBase;
 
    // -------------------------------------------------------------------------
    // Audio — tabelle in flash (definite in VIC.cpp)
    // -------------------------------------------------------------------------
    static const int16_t squareTable[64];
    static const int16_t noiseTable[256];
 
    // Ring buffer audio — ISR scrive, Core0 legge
    //static const int     AUDIO_BUFFER_SAMPLES = 256;
    static const int AUDIO_BUFFER_SAMPLES = 512; 
    static volatile uint16_t audioBuffer[AUDIO_BUFFER_SAMPLES];
    static volatile int  audioWriteIdx;
    static volatile int  audioReadIdx;

    uint32_t noiseLFSR = 0x1FFFF;  // seed non-zero, 17 bit
 
    // Sincronizzazione cicli CPU → campioni audio.
    // Fixed-point Q16 (16 bit di frazione) per evitare la deriva di
    // pitch (~0.7%) del precedente troncamento intero di
    // VIC20_CPU_HZ / sampleRate.
    uint32_t cyclesPerSampleQ16;
    uint32_t cycleAccumQ16;
 
    // Stato voci audio
    struct VoiceState {
        uint32_t spos;      // accumulatore posizione 
        uint32_t sinc;      // passo per sample
        uint8_t  frequency; // valore registro (0-127)
        bool     enabled;   // active low: bit7==0 → abilitato
    } voices[4];
 
    uint8_t  audioSliceNum;
    uint32_t audioSampleRate;
    uint8_t  audioPinNumber;
 
    // ISR statica (puntatore C puro per irq_set_exclusive_handler)
    static void __isr pwmIRQHandler();
 
    // -------------------------------------------------------------------------
    // Border
    // -------------------------------------------------------------------------
    struct BorderConfig {
        uint8_t leftBorder, rightBorder, topBorder, bottomBorder;
        uint8_t color;
    } border;

struct VICLatch {
    uint16_t screenBase;
    uint16_t charsetBase;
    uint8_t  cols;
    uint8_t  rows;
    uint8_t  charHeight;
    uint8_t  bg;
    uint8_t  border;
    uint8_t  aux;
    uint16_t width;
    uint8_t  vertOrigin;   
    uint16_t height;       
} frameLatch;

    // Ultimo colore di bordo effettivamente disegnato sul TFT (Core1).
    // Usato per ridisegnare le fasce di bordo solo quando border.color
    // cambia davvero, evitando fillRect inutili ad ogni frame.
    uint8_t lastPaintedBorderColor;
 
    // -------------------------------------------------------------------------
    // Helper interni
    // -------------------------------------------------------------------------
    void updateMemoryCache();
    inline void updateScreenDimensions();
    inline void updateRaster();
    inline uint8_t getCharsetByte(uint16_t charsetBase, uint8_t charCode, uint8_t row, uint8_t charHeight);
    inline uint8_t readColorRAM(uint16_t offset);
    inline void clearBuffer(uint8_t colorIndex);
 
    void renderTextLine(int y);
    void renderBorder(int y);
 
    // Audio helpers
    void   updateAudioRegisters();
    inline void recalcPhaseIncrements();
    inline int32_t generateNoiseSample();
 
public:
    VIC();
    ~VIC();
 
    bool charsetInRAM;

    inline uint16_t getLatchedScreenBase()  { return frameLatch.screenBase; }
    inline uint16_t getLatchedCharsetBase() { return frameLatch.charsetBase; }
    inline uint8_t  getLatchedCharHeight()  { return frameLatch.charHeight; }

    inline uint8_t getRawRegister(uint8_t addr) { return registers[addr & 0x0F]; }
 
    // -------------------------------------------------------------------------
    // Inizializzazione
    // -------------------------------------------------------------------------
    void init(TFT_eSPI* display);
    void setCPU(cpu* cpuRef);
    void reset();
    void initMemoryPointers(cpu* cpuRef);
    void invalidateCache() {
      updateMemoryCache();  // Ricarica screen e charset dalla nuova configurazione
    }
 
    inline uint16_t getScreenMemoryAddress() {
        return cachedScreenMemory;
    }
 
    inline uint16_t getCharMemoryAddress() {
        // Riusa il valore gia' calcolato e validato (contro il limite di
        // RAM installata) da updateMemoryCache(), invece di duplicare la
        // stessa logica qui senza quel controllo.
        return cachedCharsetBase;
    }
 
    // -------------------------------------------------------------------------
    // Registri VIC
    // -------------------------------------------------------------------------
    uint8_t readRegister(uint8_t address);
    void    writeRegister(uint8_t address, uint8_t value);
 
    // -------------------------------------------------------------------------
    // Raster — Core0
    // -------------------------------------------------------------------------
    void     doRasterLine();
    uint16_t getCurrentRasterLine() { return rasterLine; }
 
    // -------------------------------------------------------------------------
    // Display — Core1
    // -------------------------------------------------------------------------
    void convertAndDisplay();
    void updateDisplay() {}
 
    // -------------------------------------------------------------------------
    // Audio — Core0
    // initAudio(): chiama una volta in setup.
    // addCycles(): chiama da Vic20loop() dopo ogni execCPU(), genera i campioni
    //              in modo sincrono con i cicli CPU emulati.
    // audioTick(): genera un singolo campione e lo scrive nel ring buffer.
    // -------------------------------------------------------------------------
    void    initAudio(uint8_t audioPin, uint32_t sampleRate = 22000);
    void    addCycles(uint32_t cycles);
    int16_t audioTick();
 
    // -------------------------------------------------------------------------
    // Debug
    // -------------------------------------------------------------------------
    void dumpRegisters();
    void getScreenInfo(uint16_t& width, uint16_t& height,
                       uint16_t& cols,  uint16_t& rows);
};
 
#endif // VIC_H