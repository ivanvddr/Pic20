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

#include "configs.h"
#include "VIC.h"
#include "cpu.h"
#include "hardware/pwm.h"
#include "hardware/irq.h"
#include <string.h>
#include "char_rom.h"
#include <Arduino.h>

// ============================================================================
// TABELLE AUDIO IN FLASH
// ============================================================================

const int16_t VIC::squareTable[64] = {
    32767, 32767, 32767, 32767, 32767, 32767, 32767, 32767,
    32767, 32767, 32767, 32767, 32767, 32767, 32767, 32767,
    32767, 32767, 32767, 32767, 32767, 32767, 32767, 32767,
    32767, 32767, 32767, 32767, 32767, 32767, 32767, 32767,
   -32767,-32767,-32767,-32767,-32767,-32767,-32767,-32767,
   -32767,-32767,-32767,-32767,-32767,-32767,-32767,-32767,
   -32767,-32767,-32767,-32767,-32767,-32767,-32767,-32767,
   -32767,-32767,-32767,-32767,-32767,-32767,-32767,-32767,
};

// ============================================================================
// STATIC MEMBERS
// ============================================================================

uint16_t* VIC::rgbFrameBuffer        = nullptr;
uint32_t  VIC::pixelPairLookup[256];
bool      VIC::lookupInitialized      = false;

volatile uint16_t VIC::audioBuffer[AUDIO_BUFFER_SAMPLES];
volatile int  VIC::audioWriteIdx  = 0;
volatile int  VIC::audioReadIdx   = 0;

// Puntatore globale all'istanza VIC per l'ISR statica
static VIC* _vicInstance = nullptr;

// ============================================================================
// COSTRUTTORE / DISTRUTTORE
// ============================================================================

VIC::VIC() : _cpu(nullptr), tft(nullptr) {

    videoBuffers[0] = new uint8_t[VIC_BUFFER_SIZE];
    videoBuffers[1] = new uint8_t[VIC_BUFFER_SIZE];
    renderIdx    = 0;
    displayIdx   = 0;
    frameReady   = false;
    dmaInProgress = false;

    rasterLine         = 0;

    currentScreenWidth  = 176;
    currentScreenHeight = 184;
    displayOffsetX      = 0;
    displayOffsetY      = 0;

    cachedScreenMemory = 0x1E00;
    cachedCharsetBase  = 0x8000;
    charsetInRAM       = false;

    colorRAM = nullptr;

    // Audio
    audioSampleRate  = AUDIO_SAMPLE_RATE;
    audioPinNumber   = 0;
    audioSliceNum    = 0;
    cyclesPerSampleQ16 = (uint32_t)(((uint64_t)VIC20_CPU_HZ << 16) / audioSampleRate);
    cycleAccumQ16      = 0;

    for (int i = 0; i < 4; i++) {
        voices[i].frequency = 0;
        voices[i].enabled   = false;
        voices[i].spos      = 0;
        voices[i].sinc      = 0;
    }

    border.leftBorder   = 0;
    border.rightBorder  = 0;
    border.topBorder    = 0;
    border.bottomBorder = 0;
    border.color        = 0;

    // Valore sentinella (fuori range 0-7) per forzare il primo disegno
    // del bordo in convertAndDisplay(), qualunque sia il colore iniziale.
    lastPaintedBorderColor = 0xFF;

    memset(registers,      0, VIC_REGISTERS_COUNT);
    memset(videoBuffers[0], 0, VIC_BUFFER_SIZE);
    memset(videoBuffers[1], 0, VIC_BUFFER_SIZE);
}

VIC::~VIC() {
    delete[] videoBuffers[0];
    delete[] videoBuffers[1];
    if (rgbFrameBuffer) {
        delete[] rgbFrameBuffer;
        rgbFrameBuffer = nullptr;
    }
}

// ============================================================================
// INIZIALIZZAZIONE
// ============================================================================

void VIC::init(TFT_eSPI* display) {
    tft = display;

    if (!lookupInitialized) {
        Serial.println("VIC: Generating pixel lookup table...");
        for (int i = 0; i < 256; i++) {
            uint8_t hi = (i >> 4) & 0x0F;
            uint8_t lo =  i       & 0x0F;
            pixelPairLookup[i] = ((uint32_t)vic20_palette[hi] << 16) | vic20_palette[lo];
        }
        lookupInitialized = true;
        Serial.println("VIC: Lookup table ready!");
    }

    if (!rgbFrameBuffer) {
        size_t sz = VIC_MAX_BUFFER_WIDTH * VIC_MAX_BUFFER_HEIGHT * sizeof(uint16_t);
        rgbFrameBuffer = new uint16_t[VIC_MAX_BUFFER_WIDTH * VIC_MAX_BUFFER_HEIGHT];
        Serial.printf("VIC: Allocated RGB buffer: %d bytes\n", (int)sz);
    }

    dmaInProgress = false;
    frameReady    = false;
    renderIdx     = 0;
    displayIdx    = 0;

    tft->fillScreen(TFT_CYAN);
    tft->startWrite();

    reset();
}

void VIC::setCPU(cpu* cpuRef) {
    _cpu = cpuRef;
}

void VIC::initMemoryPointers(cpu* cpuRef) {
    colorRAM = cpuRef->colorram;
    updateMemoryCache();
}

void VIC::reset() {
    memset(registers, 0, VIC_REGISTERS_COUNT);

    registers[0x00] = 0x0C;
    registers[0x01] = 0x26;
    registers[0x02] = 0x16;
    registers[0x03] = 0x2E;
    registers[0x04] = 0x00;
    registers[0x05] = 0xF0;
    registers[0x0E] = 0x00;
    registers[0x0F] = 0x13;

    rasterLine         = 0;
    frameReady         = false;
    dmaInProgress      = false;
    renderIdx          = 0;
    displayIdx          = 0;
    lastPaintedBorderColor = 0xFF;  // forza ridisegno bordo al prossimo frame

    // Reset voci audio
    for (int i = 0; i < 4; i++) {
        voices[i].frequency = 0;
        voices[i].enabled   = false;
        voices[i].spos      = 0;
        voices[i].sinc      = 0;
    }
    cycleAccumQ16 = 0;

    updateMemoryCache();
    updateScreenDimensions();
    clearBuffer(getBackgroundColor());

    Serial.printf("VIC: Reset - Screen %dx%d (%d cols x %d rows)\n",
                  currentScreenWidth, currentScreenHeight,
                  getColumns(), getRows());
    Serial.printf("VIC: Screen=$%04X, Charset=$%04X (%s)\n",
                  cachedScreenMemory, cachedCharsetBase,
                  charsetInRAM ? "RAM" : "ROM");
    Serial.printf("VIC: Background=%d, Border=%d\n",
                  getBackgroundColor(), getBorderColor());
}

// ============================================================================
// CACHE MEMORIA E DIMENSIONI SCHERMO
// ============================================================================
void VIC::updateMemoryCache() {
    // --- Character memory: 0-7 -> ROM $8000, 8-F -> RAM 
    uint16_t charRaw = ((uint16_t)(registers[0x05] & 0x0F)) << 10;
    if (charRaw & 0x2000) {
        charsetInRAM      = true;
        cachedCharsetBase = charRaw & 0x1FFF;
    } else {
        charsetInRAM      = false;
        cachedCharsetBase = 0x8000 + charRaw;
    }

    // --- Screen (video matrix) memory: SEMPRE RAM, il bit alto del nibble
    // (equivalente al bit13/VA13) e' semplicemente ignorato/aliasato.
    uint16_t screenRaw = (((uint16_t)(registers[0x05] >> 4) & 0x07) << 10) | ((registers[0x02] & 0x80) ? 0x0200 : 0x0000);
    cachedScreenMemory = screenRaw; 

    //Serial.printf("VIC Memory: Reg $02=$%02X $05=$%02X -> Screen=$%04X, Charset=$%04X (%s)\n",
    //              registers[0x02], registers[0x05], cachedScreenMemory,
    //              cachedCharsetBase, charsetInRAM ? "RAM" : "ROM");
}

inline void VIC::updateScreenDimensions() {
    uint8_t cols  = getColumns();
    uint8_t rows  = getEffectiveRows(); 
    uint8_t charH = getCharHeight();

    if (cols > VIC_MAX_COLUMNS) cols = VIC_MAX_COLUMNS;
    if (rows > VIC_MAX_ROWS)    rows = VIC_MAX_ROWS;

    currentScreenWidth  = cols * VIC_CHAR_WIDTH;
    currentScreenHeight = rows * charH;

    // Sicurezza: non superare il buffer massimo allocato
    if (currentScreenHeight > VIC_MAX_BUFFER_HEIGHT)
        currentScreenHeight = VIC_MAX_BUFFER_HEIGHT;

    displayOffsetX = (DISPLAY_WIDTH  - currentScreenWidth)  / 2;
    displayOffsetY = (DISPLAY_HEIGHT - currentScreenHeight) / 2;

    border.leftBorder   = displayOffsetX;
    border.rightBorder  = displayOffsetX;
    border.topBorder    = displayOffsetY;
    border.bottomBorder = displayOffsetY;
}

// ============================================================================
// LETTURA / SCRITTURA REGISTRI VIC
// ============================================================================

uint8_t VIC::readRegister(uint8_t address) {
    address &= 0x0F;
    switch (address) {
        case 0x03: return (registers[0x03] & 0x7F) | ((rasterLine >> 1) & 0x80);
        case 0x04: return rasterLine & 0xFF;
        case 0x06: return 0xFF;
        case 0x07: return 0xFF;
        case 0x08: return 0xFF;
        case 0x09: return 0xFF;
        default:   return registers[address];
    }
}

void VIC::writeRegister(uint8_t address, uint8_t value) {
    address &= 0x0F;
    uint8_t oldValue = registers[address];
    registers[address] = value;

    switch (address) {
        case 0x02:
            if ((oldValue & 0x7F) != (value & 0x7F)) {
              updateScreenDimensions();
              //Serial.printf("[t=%lu] Cols change: %d -> %d (width %d->%d)\n", millis(), (oldValue&0x7F), (value&0x7F), currentScreenWidth, getColumns()*VIC_CHAR_WIDTH);
            }
            if ((oldValue & 0x80) != (value & 0x80)) updateMemoryCache();
            break;

        case 0x03:
            if ((oldValue & 0x7F) != (value & 0x7F)) updateScreenDimensions();
            break;

        // $9004 (raster line, bit alto in $9003 bit7): su hardware reale
        // e' un contatore di sola lettura pilotato dal beam TV, non un
        // registro con un effetto di scrittura definito. Il byte grezzo
        // resta comunque salvato in registers[] dall'assegnazione a inizio
        // funzione; nessuna azione aggiuntiva necessaria qui.

        case 0x05:
            updateMemoryCache();
            break;

        case 0x0A:
        case 0x0B:
        case 0x0C:
        case 0x0D:
            updateAudioRegisters();
            break;

        case 0x0E:
            // Volume globale — nessuna azione extra, letto direttamente in audioTick()
            break;

        case 0x0F:
            border.color = value & 0x07;
            break;

        default:
            break;
    }
}

// ============================================================================
// RASTER
// ============================================================================

inline void VIC::updateRaster() {
    rasterLine++;
    if (rasterLine >= VIC_TOTAL_RASTER_LINES) {
        rasterLine = 0;
    }
}

// ============================================================================
// ACCESSO CHARSET E COLOR RAM
// ============================================================================

inline uint8_t VIC::getCharsetByte(uint16_t charsetBase, uint8_t charCode, uint8_t row, uint8_t charHeight) {
    uint16_t charSize = (charHeight == 16) ? 16 : 8;
    uint16_t addr = charsetBase + ((uint16_t)charCode * charSize) + row;

    // se l'indirizzo lineare sconfina in $2000-$2FFF, va rediretto di +$6000 (stesso principio
    // del bit13 invertito usato per il redirect ROM in updateMemoryCache()).
    if (addr > 0x2000 && addr < 0x3000)
        addr += 0x6000;

    return _cpu ? _cpu->mem_read(addr) : 0;
}

inline uint8_t VIC::readColorRAM(uint16_t offset) {
    return colorRAM ? (colorRAM[offset & 0x1FF] & 0x0F) : 0x0E;
}

// ============================================================================
// BUFFER 4-BIT
// ============================================================================

inline void VIC::clearBuffer(uint8_t colorIndex) {
    uint8_t packed = (colorIndex << 4) | colorIndex;
    memset(videoBuffers[renderIdx], packed, VIC_BUFFER_SIZE);
}

// ============================================================================
// RENDERING TEXT MODE
// ============================================================================

void VIC::renderTextLine(int y) {
    uint8_t* videoBuffer = videoBuffers[renderIdx];

    // Tutto letto dal latch congelato a inizio frame, mai dai registri
    // "live" — vedi doRasterLine().
    uint8_t  bgColor     = frameLatch.bg;
    uint8_t  borderColor = frameLatch.border;
    uint8_t  auxColor    = frameLatch.aux;
    uint8_t  numCols     = frameLatch.cols;
    uint8_t  numRows     = frameLatch.rows;
    uint8_t  charH       = frameLatch.charHeight;
    uint16_t screenBase  = frameLatch.screenBase;
    uint16_t charsetBase = frameLatch.charsetBase;
    uint16_t stride      = frameLatch.width >> 1;

    int charRow  = y / charH;
    int charLine = y % charH;

    // Se siamo oltre il numero di righe visibili, riempiamo con il colore di sfondo
    if (charRow >= numRows) {
        uint8_t packed = (bgColor << 4) | bgColor;
        memset(videoBuffer + (y * stride), packed, stride);
        return;
    }

    uint8_t* dstBase = videoBuffer + (y * stride);

    for (int col = 0; col < numCols; col++) {
        uint16_t screenOffset = (uint16_t)(charRow * numCols) + col;

        uint8_t charCode = _cpu ? _cpu->mem_read(screenBase + screenOffset) : 0x20;

        // La Color RAM sul VIC-20 è larga 4 bit.
        uint8_t colorRaw = readColorRAM(screenOffset);

        // Il bit 3 (0x08) seleziona la modalità MULTICOLOR per questo carattere.
        bool isMulticolorChar = (colorRaw & 0x08) != 0;

        // FIX COLORI:
        // - In modalità Multicolor, il bit 3 è un flag, quindi il colore è limitato a 3 bit (0x07).
        uint8_t fgColor = colorRaw & 0x07;

        uint8_t charByte = getCharsetByte(charsetBase, charCode, charLine, charH);

        uint8_t* dst = dstBase + (col << 2);

        if (isMulticolorChar) {
            // Modalità multicolor: 4 colori per carattere, risoluzione
            // orizzontale dimezzata (ogni coppia di bit = un "fat pixel"):
            //   00 = colore di sfondo   ($900F bit 7-4)
            //   01 = colore di bordo    ($900F bit 2-0)
            //   10 = colore carattere   (Color RAM bit 2-0)
            //   11 = colore ausiliario  ($900E bit 7-4)
            uint8_t colors[4] = { bgColor, borderColor, fgColor, auxColor };

            uint8_t p0 = (charByte >> 6) & 0x03;
            uint8_t p1 = (charByte >> 4) & 0x03;
            uint8_t p2 = (charByte >> 2) & 0x03;
            uint8_t p3 =  charByte       & 0x03;

            *dst++ = (colors[p0] << 4) | colors[p0];
            *dst++ = (colors[p1] << 4) | colors[p1];
            *dst++ = (colors[p2] << 4) | colors[p2];
            *dst   = (colors[p3] << 4) | colors[p3];
        } else {
            // Modalità Hires standard (8 colori per lo sfondo, 16 colori per il carattere)
            uint8_t colorCode = fgColor;

            *dst++ = ((charByte & 0x80) ? colorCode : bgColor) << 4 |
                     ((charByte & 0x40) ? colorCode : bgColor);
            *dst++ = ((charByte & 0x20) ? colorCode : bgColor) << 4 |
                     ((charByte & 0x10) ? colorCode : bgColor);
            *dst++ = ((charByte & 0x08) ? colorCode : bgColor) << 4 |
                     ((charByte & 0x04) ? colorCode : bgColor);
            *dst   = ((charByte & 0x02) ? colorCode : bgColor) << 4 |
                     ((charByte & 0x01) ? colorCode : bgColor);
        }
    }
}

// ============================================================================
// MAIN RASTER LINE (Core0)
// ============================================================================

void VIC::doRasterLine() {
    updateRaster();

    if (rasterLine == 0) {
        // Snapshot completo: sia CONTENUTO che LIMITI del frame vengono
        // congelati qui. Un cambio di $9001/$9002/$9003/$9005 a meta'
        // frame non altera ne' cosa viene disegnato ne' quante righe
        // vengono processate, fino al frame successivo.
        frameLatch.screenBase  = cachedScreenMemory;
        frameLatch.charsetBase = cachedCharsetBase;
        frameLatch.width       = currentScreenWidth;
        frameLatch.height      = currentScreenHeight;
        frameLatch.vertOrigin  = getVerticalOrigin();
        frameLatch.cols        = getColumns();
        frameLatch.rows        = getEffectiveRows();
        frameLatch.charHeight  = getCharHeight();
        frameLatch.bg          = getBackgroundColor();
        frameLatch.border      = getBorderColor();
        frameLatch.aux         = getAuxiliaryColor();

        clearBuffer(frameLatch.bg);
    }

    int firstLine = (int)frameLatch.vertOrigin;
    int lastLine  = firstLine + (int)frameLatch.height;

    if ((int)rasterLine < firstLine || (int)rasterLine >= lastLine) {
        return;
    }

    int displayLine = (int)rasterLine - firstLine;
    renderTextLine(displayLine);

    if ((int)rasterLine == lastLine - 1) {
        displayScreenWidth  = frameLatch.width;
        displayScreenHeight = frameLatch.height;
        displayOffX         = displayOffsetX;
        displayOffY         = displayOffsetY;
        __dmb();
        displayIdx = renderIdx;
        renderIdx ^= 1;
        frameReady  = true;
    }
}

// ============================================================================
// CONVERSIONE E DISPLAY (Core1)
// ============================================================================

void VIC::convertAndDisplay() {
    // Ridisegna le fasce di bordo quando il colore e' cambiato. Va fatto
    // PRIMA del controllo su frameReady, altrimenti un cambio di colore
    // del bordo senza un nuovo frame pronto (es. durante il boot) non
    // verrebbe mai applicato. Va fatto DOPO aver verificato che non ci
    // sia una DMA in corso, per non toccare l'SPI mentre e' occupato.
    if (dmaInProgress) {
        if (tft->dmaBusy()) return;
        dmaInProgress = false;
    }

    uint8_t curBorderColor = border.color;
    if (curBorderColor != lastPaintedBorderColor) {
        uint16_t rgbBorder = vic20_palette[curBorderColor & 0x0F];

        if (displayOffsetY > 0) {
            tft->fillRect(0, 0, DISPLAY_WIDTH, displayOffsetY, rgbBorder);
            tft->fillRect(0, displayOffsetY + currentScreenHeight,
                          DISPLAY_WIDTH,
                          DISPLAY_HEIGHT - displayOffsetY - currentScreenHeight,
                          rgbBorder);
        }
        if (displayOffsetX > 0) {
            tft->fillRect(0, displayOffsetY,
                          displayOffsetX, currentScreenHeight, rgbBorder);
            tft->fillRect(displayOffsetX + currentScreenWidth, displayOffsetY,
                          DISPLAY_WIDTH - displayOffsetX - currentScreenWidth,
                          currentScreenHeight, rgbBorder);
        }
        lastPaintedBorderColor = curBorderColor;
    }

    if (!frameReady) return;

    uint8_t idx = displayIdx;

    uint16_t w    = displayScreenWidth;
    uint16_t h    = displayScreenHeight;
    uint16_t offX = displayOffX;
    uint16_t offY = displayOffY;

    frameReady  = false;
    __dmb();

    uint8_t*  src   = videoBuffers[idx];
    uint16_t* dst   = rgbFrameBuffer;
    int       bytes = (w * h) >> 1;

    for (int i = 0; i < bytes; i++) {
        uint32_t packed = pixelPairLookup[src[i]];
        *dst++ = (uint16_t)(packed >> 16);
        *dst++ = (uint16_t)(packed & 0xFFFF);
    }

    dmaInProgress = true;
    tft->pushImageDMA(offX, offY, w, h, rgbFrameBuffer);
}

// ============================================================================
// AUDIO — Core0
//
// Architettura:
//   addCycles() → chiamata da Vic20loop() dopo ogni execCPU()
//                 genera campioni in modo sincrono con i cicli CPU emulati
//   audioTick() → genera un campione, lo scrive nel ring buffer
//   pwmIRQHandler() → ISR hardware, preleva dal ring buffer e aggiorna PWM
//
// La tabella squareTable é in flash (.rodata).
// Il volume è globale 
// Il sinc è calcolato con aritmetica intera pura
// ============================================================================

void VIC::initAudio(uint8_t audioPin, uint32_t sampleRate) {
    audioSampleRate = sampleRate;
    audioPinNumber  = audioPin;
    _vicInstance    = this;

    cyclesPerSampleQ16 = (uint32_t)(((uint64_t)VIC20_CPU_HZ << 16) / sampleRate);
    cycleAccumQ16      = 0;

    // Pre-riempie il ring buffer con silenzio (metà scala PWM)
    for (int i = 0; i < AUDIO_BUFFER_SAMPLES; i++) audioBuffer[i] = 1024;
    audioWriteIdx = AUDIO_BUFFER_SAMPLES / 2;   // mezzo buffer di vantaggio
    audioReadIdx  = 0;

    // Configura PWM: wrap = clock / sampleRate → genera interrupt a freq. fissa
    gpio_set_function(audioPin, GPIO_FUNC_PWM);
    audioSliceNum = pwm_gpio_to_slice_num(audioPin);

    uint32_t wrap = (PICO_CLOCK_KHZ * 1000u) / sampleRate - 1;
    pwm_set_wrap(audioSliceNum, wrap);
    pwm_set_clkdiv(audioSliceNum, 1.0f);
    pwm_set_gpio_level(audioPin, wrap / 2);

    // ISR PWM — alta priorità per timing stabile
    pwm_clear_irq(audioSliceNum);
    pwm_set_irq_enabled(audioSliceNum, true);
    irq_set_exclusive_handler(PWM_IRQ_WRAP, pwmIRQHandler);
    irq_set_priority(PWM_IRQ_WRAP, 16);
    irq_set_enabled(PWM_IRQ_WRAP, true);

    pwm_set_enabled(audioSliceNum, true);

    recalcPhaseIncrements();

    Serial.printf("VIC Audio: PWM GPIO%d @ %lu Hz, wrap=%lu, cyclesPerSample=%lu.%02lu\n",
                  audioPin, sampleRate, wrap,
                  cyclesPerSampleQ16 >> 16,
                  ((uint64_t)(cyclesPerSampleQ16 & 0xFFFF) * 100) >> 16);
}

// ============================================================================
// ISR PWM — preleva il prossimo campione dal ring buffer
// Mantiene l'ultimo valore se il buffer è vuoto (nessun click)
// ============================================================================

void __isr VIC::pwmIRQHandler() {
    pwm_clear_irq(_vicInstance->audioSliceNum);

    uint8_t rd = audioReadIdx;
    uint8_t wr = audioWriteIdx;

    if (rd != wr) {
        uint32_t wrap   = pwm_hw->slice[_vicInstance->audioSliceNum].top;
        uint16_t sample = audioBuffer[rd];
        // Scala da [0, 2047] a [0, wrap]
        pwm_set_gpio_level(_vicInstance->audioPinNumber,
                           (uint32_t)sample * wrap / 2047);
        audioReadIdx = (rd + 1) & (AUDIO_BUFFER_SAMPLES - 1);
    }
    // Buffer vuoto → mantiene l'ultimo livello PWM senza modifiche
}

// ============================================================================
// addCycles — produce campioni audio in proporzione ai cicli CPU eseguiti
// Chiamare da Vic20loop() dopo ogni execCPU()
// ============================================================================

void VIC::addCycles(uint32_t cycles) {
    cycleAccumQ16 += (cycles << 16);
    while (cycleAccumQ16 >= cyclesPerSampleQ16) {
        cycleAccumQ16 -= cyclesPerSampleQ16;
        audioTick();
    }
}

// ============================================================================
// updateAudioRegisters — sincronizza struct voices dai registri VIC
// ============================================================================

void VIC::updateAudioRegisters() {
    voices[0].frequency = registers[0x0A] & 0x7F;
    voices[0].enabled   = (registers[0x0A] & 0x80) == 0;   // active low

    voices[1].frequency = registers[0x0B] & 0x7F;
    voices[1].enabled   = (registers[0x0B] & 0x80) == 0;

    voices[2].frequency = registers[0x0C] & 0x7F;
    voices[2].enabled   = (registers[0x0C] & 0x80) == 0;

    voices[3].frequency = registers[0x0D] & 0x7F;
    voices[3].enabled   = (registers[0x0D] & 0x80) == 0;

    recalcPhaseIncrements();
}

// ============================================================================
// recalcPhaseIncrements — calcolo intero puro
//
// MOS 6561 PAL — divisori hardware per voce:
//   Bass    (voce 0): F = VIC20_CPU_HZ / (256 × (128 - n))
//   Alto    (voce 1): F = VIC20_CPU_HZ / (128 × (128 - n))
//   Soprano (voce 2): F = VIC20_CPU_HZ / ( 64 × (128 - n))
//   Noise   (voce 3): F = VIC20_CPU_HZ / ( 32 × (128 - n))
//
// sinc = F × 64 × 256 / sampleRate
//      = VIC20_CPU_HZ × 16384 / (divisore × period × sampleRate)
// ============================================================================

inline void VIC::recalcPhaseIncrements() {
    static const uint32_t divisors[4] = { 256, 128, 64, 32 };

    for (int i = 0; i < 4; i++) {
        uint32_t period = 128 - (voices[i].frequency & 0x7F);
        if (period == 0) period = 1;

        uint64_t num = ((uint64_t)VIC20_CPU_HZ) << 32;   // <-- 32, non 16
        uint64_t den = (uint64_t)divisors[i] * period * audioSampleRate;
        voices[i].sinc = (uint32_t)(num / den);
    }
}

inline int32_t VIC::generateNoiseSample() {
    // Clock dell'LFSR sincronizzato con l'overflow dell'accumulatore di
    // fase della voce 3 (stesso "ritmo" con cui la tabella statica
    // veniva scandita), cosi' la frequenza percepita del rumore resta
    // controllata dallo stesso registro $900D di prima.
    uint32_t oldSpos = voices[3].spos;
    // NB: l'incremento di voices[3].spos avviene gia' subito dopo la
    // chiamata a questa funzione in audioTick(); qui leggiamo solo lo
    // stato per rilevare il wrap del giro precedente.
    if ((oldSpos + voices[3].sinc) < oldSpos) {
        // Overflow a 32 bit: clock dell'LFSR (polinomio a 17 bit,
        // maximal-length, tap a bit 0 e bit 3 — approssimazione software
        // di un generatore di rumore bianco, non bit-exact al 6561 reale
        // di cui i tap interni non sono documentati pubblicamente).
        uint32_t bit = ((noiseLFSR >> 0) ^ (noiseLFSR >> 3)) & 1;
        noiseLFSR = ((noiseLFSR << 1) | bit) & 0x1FFFF;
    }
    return (noiseLFSR & 1) ? 32767 : -32767;
}

// ============================================================================
// audioTick — genera un campione e lo scrive nel ring buffer
//
//   - volume globale da registro $900E (0-15)
//   - lookup table 64 campioni per onda quadra
//   - lookup table 256 campioni per noise
//   - shift >>11 per normalizzare
// ============================================================================

int16_t VIC::audioTick() {
    uint8_t vol = registers[0x0E] & 0x0F;

    int32_t raw = 0;

    if (voices[0].enabled)
        raw += squareTable[(voices[0].spos >> 26) & 0x3F];   // >>26, non >>16
    if (voices[1].enabled)
        raw += squareTable[(voices[1].spos >> 26) & 0x3F];
    if (voices[2].enabled)
        raw += squareTable[(voices[2].spos >> 26) & 0x3F];
    if (voices[3].enabled)
        raw += generateNoiseSample();   // vedi punto 2

    // Avanza gli accumulatori di posizione
    voices[0].spos += voices[0].sinc;
    voices[1].spos += voices[1].sinc;
    voices[2].spos += voices[2].sinc;
    voices[3].spos += voices[3].sinc;

    // Volume come guadagno lineare sulla SOMMA delle voci, non per
    // singola voce: a vol=15 la somma raw passa quasi inalterata (poi
    // clippata), a vol basso viene attenuata proporzionalmente.
    int32_t s = (raw * vol) / 15;

    if (s >  32767) s =  32767 - ((s - 32767) >> 2);
    if (s < -32768) s = -32768 - ((s + 32768) >> 2);
    if (s >  32767) s =  32767;
    if (s < -32768) s = -32768;

    // Master volume: attenuazione fissa, indipendente dal registro $900E.
    // 100 = piena scala, valori piu' bassi abbassano il livello globale.
    // Applicata QUI, dopo il limiter, cosi' non altera il comportamento
    // del soft-knee (che deve vedere il segnale a piena scala per
    // decidere quando intervenire).
    s = (s * masterVolume) / 100;

    int32_t pwm_val = 1024 + (s >> 5);
    if (pwm_val <    0) pwm_val = 0;
    if (pwm_val > 2047) pwm_val = 2047;

    int wr   = audioWriteIdx;
    int next = (wr + 1) & (AUDIO_BUFFER_SAMPLES - 1);
    if (next != audioReadIdx) {
        audioBuffer[wr] = (uint16_t)pwm_val;
        audioWriteIdx   = next;
    }

    return (int16_t)s;
}

// ============================================================================
// DEBUG
// ============================================================================

void VIC::dumpRegisters() {
    Serial.println("=== VIC REGISTERS (MOS 6561) ===");
    Serial.printf("$00: HorizOrigin=%d Interlace=%d\n",
                  getHorizontalOrigin(), getInterlaceMode());
    Serial.printf("$01: VertOrigin=%d\n",  getVerticalOrigin());
    Serial.printf("$02: Columns=%d\n",     getColumns());
    Serial.printf("$03: Rows=%d\n",        getRows());
    Serial.printf("$04: Raster=%d\n",      getRasterValue());
    Serial.printf("$05: Screen=$%04X Charset=$%04X (%s)\n",
                  cachedScreenMemory, cachedCharsetBase,
                  charsetInRAM ? "RAM" : "ROM");
    Serial.printf("$0E: Volume=%d\n",      getVolume());
    Serial.printf("$0F: BG=%d Border=%d\n",
                  getBackgroundColor(), getBorderColor());
    for (int i = 0; i < 4; i++) {
        Serial.printf("Voice%d: freq=%d en=%d sinc=%lu spos=%lu\n",
                      i, voices[i].frequency, voices[i].enabled,
                      voices[i].sinc, voices[i].spos);
    }
    Serial.println("================================");
}

void VIC::getScreenInfo(uint16_t& width, uint16_t& height,
                        uint16_t& cols,  uint16_t& rows) {
    width  = currentScreenWidth;
    height = currentScreenHeight;
    cols   = getColumns();
    rows   = getRows();
}