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

#include <Arduino.h>
#include <TFT_eSPI.h>
#include "configs.h"
#include "cpu.h"
#include "kernal.h"
#include "VIC.h"
#include "VIA.h"
#include "PS2Keyboard.h"
#include "FunduinoJoystick.h"
#include "joystick_config.h"
#include "Pic20Logo.h"
#include "LittleFS.h"
#include "Vic20Menu.h"
#include "Vic20Loader.h"
#include "Vic20GameBrowser.h"
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "hardware/timer.h"
#include "hardware/clocks.h"
#include "hardware/pwm.h"
#include "hardware/watchdog.h"
#include "hardware/gpio.h"
#include "hardware/vreg.h"    // Per vreg_set_voltage
#include "hardware/clocks.h"  // Per clock_configure e clk_peri

// ============================================================================
// GLOBAL OBJECTS
// ============================================================================

TFT_eSPI tft = TFT_eSPI();

cpu vicCPU;
VIC vicChip;

VIA via1(VIA::VIA_1);
VIA via2(VIA::VIA_2);

PS2Keyboard keyboard;
FunduinoJoystick* joystick1 = nullptr;
FunduinoJoystick* joystick2 = nullptr;

Vic20Loader loader(&vicCPU);
Vic20Menu* menu = nullptr;
Vic20GameBrowser* gameBrowser = nullptr;

// Performance counters
uint32_t frameCount = 0;
uint32_t lastFPSTime = 0;
uint32_t lastCycleTime = 0;

enum AppState {
    STATE_MENU,
    STATE_BASIC,
    STATE_GAME_0,
    STATE_GAME_8,
    STATE_GAME_16,
    STATE_GAME_24,
    STATE_GAME_32
};

AppState currentState = STATE_MENU;
uint8_t currentRAMblock = 0;

struct repeating_timer keyboard_timer;

void rebootPicoISR() {
    rp2040.restart();
}

// ============================================================================
// CORE1 - VIDEO RENDERING
// ============================================================================

void core1_entry() {
    while (true) {
        vicChip.convertAndDisplay();
        tight_loop_contents();
    }
}

// ============================================================================
// UTILITY FUNCTIONS
// ============================================================================

void cleanupTFT() {
    tft.endWrite();
    
    uint32_t timeout = millis();
    while (tft.dmaBusy() && (millis() - timeout < 200)) {
        delay(1);
    }
    
    if (tft.dmaBusy()) {
        dma_channel_abort(0);
        dma_channel_abort(1);
    }
    
    tft.fillScreen(TFT_BLACK);
    delay(50);
    
    tft.setViewport(0, 0, 320, 240);
    tft.setTextDatum(TL_DATUM);
    tft.setSwapBytes(true);
}

void resetAllDMA() {
    for (int ch = 0; ch < 12; ch++) {
        dma_channel_abort(ch);
        dma_channel_wait_for_finish_blocking(ch);
        
        if (dma_channel_is_claimed(ch)) {
            dma_channel_unclaim(ch);
        }
    }
    
    hw_clear_bits(&dma_hw->ch[0].al1_ctrl, DMA_CH0_CTRL_TRIG_EN_BITS);
    delay(10);
}

bool keyboard_callback(struct repeating_timer *t) {
    keyboard.processKeys(4);
    return true;
}

// ============================================================================
// STATE HANDLERS
// ============================================================================

void handleMenu() {
    MenuAction action = menu->update(); 
    
    switch (action) {
        case ACTION_START_BASIC:
            currentState = STATE_BASIC;
            currentRAMblock = 0;
            break;
            
        case ACTION_GAME_UNEXP:
            currentState = STATE_GAME_0;
            currentRAMblock = 0;
            break;
        case ACTION_GAME_8K:
            currentState = STATE_GAME_8;
            currentRAMblock = 1;
            break;
        case ACTION_GAME_16K:
            currentState = STATE_GAME_16;
            currentRAMblock = 2;
            break;
        case ACTION_GAME_24K:
            currentState = STATE_GAME_24;
            currentRAMblock = 3;
            break;
        case ACTION_GAME_32K:
            currentState = STATE_GAME_32;
            currentRAMblock = 4;
            break;
            
        case ACTION_NONE:
        default:
            currentRAMblock = 0;
            break;
    }
}

void Vic20setup(bool initAll = true) {

    cleanupTFT();
    
    vicChip.init(&tft);
    vicChip.setCPU(&vicCPU);
    vicChip.initMemoryPointers(&vicCPU);
    
    vicCPU.setVIC(&vicChip);
    vicCPU.setVIA1(&via1);
    vicCPU.setVIA2(&via2);
    
    vicCPU.setRAMExpansion(currentRAMblock);
    vicCPU.resetCPU();
    memset(vicCPU.colorram, 0x0E, 512);
    
    via1.reset();
    via2.reset();
    
    // CRITICO: Tastiera va sul VIA2!
    keyboard.begin(PS2_DATA_PIN, PS2_CLK_PIN, PS2_LAYOUT_IT);
    via2.setKeyboard(&keyboard);  // ← VIA2
    
    // Joystick su VIA1
    via1.setJoystick(joystick2);
    // Joystick su VIA2 right direction
    via2.setJoystick(joystick2); 

    // setup reset button
    pinMode(REBOOT_BUTTON_PIN, INPUT_PULLUP);
    attachInterrupt(digitalPinToInterrupt(REBOOT_BUTTON_PIN), 
                    rebootPicoISR, 
                    FALLING);  // trigger su pressione (LOW)

    uint32_t maxCycles = 0;
    while (maxCycles < 20000000) {
        vicCPU.execCPU(100);
        maxCycles += 100;
        
        // Il BASIC è pronto quando è in attesa di input
        // PC si trova nel loop di input del KERNAL intorno a $E5xx
        if (maxCycles > 5000000 && 
            vicCPU.getpc() >= 0xE500 && 
            vicCPU.getpc() <= 0xE600) {
            Serial.printf("BASIC ready after %u cycles, PC=$%04X\n", 
                          maxCycles, vicCPU.getpc());
            break;
        }
    }

    // Verifica config POST-BOOT
    Serial.println("\n=== POST-BOOT VIA STATE ===");
    Serial.printf("VIA2 DDRB: $%02X\n", via2.read(0x02));
    Serial.printf("VIA2 DDRA: $%02X\n", via2.read(0x03));
    Serial.printf("VIA2 ORB:  $%02X\n", via2.read(0x00));
    Serial.printf("VIA2 ORA:  $%02X\n", via2.read(0x01));
    Serial.println("===========================\n");

    lastFPSTime = millis();
    lastCycleTime = micros();

    if (initAll) {
        multicore_launch_core1(core1_entry);
        delay(600);
        vicChip.initAudio(AUDIO_PIN, AUDIO_SAMPLE_RATE);

        if (!LittleFS.begin()) {
            Serial.println("Error initializing LittleFS");
            return;
        }
    }
}

void Vic20loop() {
    static uint32_t cyclesThisFrame = 0;
    static uint32_t targetCycleTime = micros();

    while (true) {
        uint32_t newCycles = vicCPU.execCPU(CYCLES_PER_LINE);
        cyclesThisFrame  += newCycles;

        vicChip.addCycles(newCycles);
        vicChip.doRasterLine();

        if (cyclesThisFrame >= CYCLES_PER_FRAME) {
            cyclesThisFrame = 0;
            targetCycleTime += 20000;
            //uint32_t now = micros();
            while ((int32_t)(targetCycleTime - micros()) > 200) {
                vicChip.addCycles(1);   // tiene vivo il ring buffer, 1 ciclo per iterazione
                delayMicroseconds(20);  // piccoli passi, non un blocco lungo
            }
            /*
            if ((int32_t)(targetCycleTime - now) > 500) {
                delayMicroseconds((int32_t)(targetCycleTime - now));
            } else if (now > targetCycleTime + 20000) {
                targetCycleTime = now;
            }*/
        }
        yield();
    }
}

void handleBasic() {
    SPI1.end();
    delay(100);
    resetAllDMA();
    cleanupTFT();
    delay(100);

    Vic20setup();

    // Re-init PS/2
    keyboard.begin(PS2_DATA_PIN, PS2_CLK_PIN, PS2_LAYOUT_IT);
    via2.setKeyboard(&keyboard);  // ← VIA2!

    irq_set_priority(IO_IRQ_BANK0, 32);
    irq_set_enabled(IO_IRQ_BANK0, true);

    add_repeating_timer_ms(10, keyboard_callback, NULL, &keyboard_timer);
    irq_set_priority(TIMER_IRQ_1, 128);

    Vic20loop();
}

void handleGameBrowser(uint8_t expansion) {
    // Crea browser solo una volta
    if (!gameBrowser) {
        // USA LOADER per init filesystem
        // Prova SD poi fallback su LittleFS
        if (!loader.initFilesystem(FS_SD)) {
            Serial.println("No filesystem available!");
            tft.fillScreen(TFT_RED);
            tft.setTextColor(TFT_WHITE);
            tft.setTextSize(2);
            tft.setTextDatum(MC_DATUM);
            tft.drawString("NO FILESYSTEM!", 160, 120);
            delay(3000);
            currentState = STATE_MENU;
            menu->draw();
            return;
        }
        
        // Crea browser (passa il filesystem dal Loader)
        gameBrowser = new Vic20GameBrowser(&tft, &loader, SD_CS);
        gameBrowser->setLogo(logoPic20_small, 61, 30);
        char path[20];
        Serial.printf("Expansion %nk\n", expansion);
        sprintf(path, "/games/%uk/", expansion);
        gameBrowser->setPath(path);
        gameBrowser->setFileExt(".prg");
        
        if (!gameBrowser->begin(loader.getCurrentFilesystem())) {
            Serial.println("Browser init failed!");
            delete gameBrowser;
            gameBrowser = nullptr;
            currentState = STATE_MENU;
            menu->draw();
            return;
        }
        
        // Browser OK, libera menu
        delete menu;
        menu = nullptr;
        Serial.printf("Browser active (%s)\n", loader.getCurrentFilesystem() == FS_SD ? "SD" : "LittleFS");

    }
    
    // Usa joystick per navigare
    FunduinoJoystick* activeJoy = (joystick2 != nullptr) ? joystick2 : joystick1;
    uint8_t joyState = activeJoy->read();
    
    // Aggiorna browser
    bool gameSelected = gameBrowser->update(joyState);
    
    if (gameSelected) {
        Serial.println("Game selected!");
        
        // Browser salva il path nel Loader
        gameBrowser->getPrgSelected();
        
        // ========================================
        // STEP 1: Libera browser
        // ========================================
        delete gameBrowser;
        gameBrowser = nullptr;
        Serial.println("Browser destroyed");
              
        // ========================================
        // STEP 3: Reset hardware
        // ========================================
        resetAllDMA();
        cleanupTFT();
        delay(100);
        
        // ========================================
        // STEP 4: Setup VIC20
        // ========================================
        Vic20setup(true);

        vicCPU.invalidateVICCache(); 
        
        // ========================================
        // STEP 5: Carica gioco con Loader!
        // ========================================
        if (!loader.caricaGiocoSelezionato()) {
            Serial.println("Loading error!");
            tft.fillScreen(TFT_WHITE);
            tft.setTextColor(TFT_RED);
            tft.setTextSize(2);
            tft.setTextDatum(MC_DATUM);
            tft.drawString("LOAD ERROR!", 160, 120);
            delay(3000);
            return;
        }

        if (loader.getCurrentFilesystem() == FS_SD) {
            loader.closeFilesystem();
            delay(100);
            SPI1.end();
            delay(100);
            Serial.println("Closed filesystem and spi1");
        }

        Serial.printf("mem[$0801]=$%02X mem[$0802]=$%02X mem[$0803]=$%02X\n",
        vicCPU.mem_read(0x0801),
        vicCPU.mem_read(0x0802),
        vicCPU.mem_read(0x0803));
        
        // ========================================
        // STEP 6: Esegui gioco
        // ========================================
        loader.inizializzaPerPRG();

        Serial.printf("$2B/$2C (BASIC start) = $%04X\n", 
        vicCPU.memory[0x2B] | ( vicCPU.memory[0x2C] << 8));
        Serial.printf("$2D/$2E (BASIC end)   = $%04X\n", 
        vicCPU.memory[0x2D] | ( vicCPU.memory[0x2E] << 8));
        Serial.printf("mem[$1001]=$%02X mem[$1002]=$%02X mem[$1003]=$%02X mem[$1004]=$%02X\n",
        vicCPU.mem_read(0x1001),
        vicCPU.mem_read(0x1002),
        vicCPU.mem_read(0x1003),
        vicCPU.mem_read(0x1004));

        Serial.printf("kernal[$1FCE]=$%02X kernal[$1FCF]=$%02X\n", kernal[0x1FCE], kernal[0x1FCF]);

        loader.eseguiRUN();
        
        Serial.println("Game started!");

        Serial.println("\n=== DIAGNOSTICA PRE-LAUNCH ===");
        Serial.printf("PC          = $%04X\n", vicCPU.getpc());
        Serial.printf("SP          = $%02X\n", vicCPU.sp);
        Serial.printf("CPUSTATUS   = $%02X\n", vicCPU.cpustatus);
        Serial.printf("TXTTAB      = $%04X  (dovrebbe = load address PRG)\n",
        vicCPU.memory[0x2B] | (vicCPU.memory[0x2C] << 8));
        Serial.printf("VARTAB      = $%04X\n",
        vicCPU.memory[0x2D] | (vicCPU.memory[0x2E] << 8));
        Serial.printf("MEMSIZ      = $%04X\n",
        vicCPU.memory[0x37] | (vicCPU.memory[0x38] << 8));
        Serial.printf("NDX ($C6)   = %d    (dovrebbe = 4)\n", vicCPU.memory[0x00C6]);
        Serial.printf("KEYD $277   = $%02X '%c'\n", vicCPU.memory[0x0277],
        (vicCPU.memory[0x0277] >= 32) ? vicCPU.memory[0x0277] : '?');
        Serial.printf("KEYD $278   = $%02X '%c'\n", vicCPU.memory[0x0278],
        (vicCPU.memory[0x0278] >= 32) ? vicCPU.memory[0x0278] : '?');
        Serial.printf("KEYD $279   = $%02X '%c'\n", vicCPU.memory[0x0279],
        (vicCPU.memory[0x0279] >= 32) ? vicCPU.memory[0x0279] : '?');
        Serial.printf("KEYD $27A   = $%02X\n", vicCPU.memory[0x027A]);
        // Primi 8 byte del programma al load address
        uint16_t la = vicCPU.memory[0x2B] | (vicCPU.memory[0x2C] << 8);
        Serial.printf("PRG @ $%04X : ", la);
        for (int i = 0; i < 8; i++) Serial.printf("%02X ", vicCPU.mem_read(la + i));
        Serial.println();
        // Byte PRIMA del programma
        if (la >= 2) {
        Serial.printf("Byte prima PRG ($%04X/$%04X) = $%02X $%02X  (dovrebbe $01 $01)\n",
            la-2, la-1, vicCPU.mem_read(la-2), vicCPU.mem_read(la-1));
        }
        Serial.println("==============================\n");

        //setta IRQ e timer per lettura tastiera
        irq_set_priority(IO_IRQ_BANK0, 32);
        irq_set_enabled(IO_IRQ_BANK0, true);
        add_repeating_timer_ms(20, keyboard_callback, NULL, &keyboard_timer);
        irq_set_priority(TIMER_IRQ_1, 128);
        
        Vic20loop();
    }
    
    delay(10);
    yield();
}

// ============================================================================
// CORE0 - MAIN SETUP AND LOOP
// ============================================================================

void setup() {

    vreg_set_voltage(VREG_VOLTAGE_1_20);
    set_sys_clock_khz(PICO_CLOCK_KHZ, true);   
  
    Serial.begin(115200);
    unsigned long t = millis();
    while (!Serial && millis() - t < 2000) delay(10);

    tft.init();
    tft.initDMA();
    tft.setRotation(1);
    tft.setSwapBytes(true);
    tft.fillScreen(TFT_BLACK);

    initJoysticks(&joystick1, &joystick2);
    
    FunduinoJoystick* activeJoy = (joystick2 != nullptr) ? joystick2 : joystick1;
    
    if (activeJoy == nullptr) {
        Serial.println("Error: No joystick active!");
        tft.setTextColor(TFT_RED);
        tft.drawString("JOYSTICK ERROR!", 160, 120);
        while(1);
    }
    
    menu = new Vic20Menu(&tft, activeJoy);
    menu->setLogo(logoPic20, 143, 70);
    menu->begin();
    
    Serial.println("Setup completed!");
} 

void loop() {
    switch (currentState) {
        case STATE_MENU:
            handleMenu();
            break;
            
        case STATE_BASIC:
            handleBasic();
            break;
            
        case STATE_GAME_0:
            handleGameBrowser(0);
            break;

        case STATE_GAME_8:
            handleGameBrowser(8);
            break;

        case STATE_GAME_16:
            handleGameBrowser(16);
            break;
        
        case STATE_GAME_24:
            handleGameBrowser(24);
            break;

        case STATE_GAME_32:
            handleGameBrowser(32);
            break;
    } 
}