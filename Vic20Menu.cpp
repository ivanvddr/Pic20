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

#include "Vic20Menu.h"

Vic20Menu::Vic20Menu(TFT_eSPI* display, FunduinoJoystick* joystick) {
    tft = display;
    joy = joystick;
    
    selectedItem = MENU_BASIC;
    lastSelectedItem = MENU_BASIC;
    lastJoyTime = 0;
    
    logo = nullptr;
    logoWidth = 0;
    logoHeight = 0;
    hasLogo = false;
}

void Vic20Menu::setLogo(const unsigned short* logoData, int width, int height) {
    logo = logoData;
    logoWidth = width;
    logoHeight = height;
    hasLogo = (logo != nullptr);
}

void Vic20Menu::begin() {
    Serial.println("Vic20Menu: Init...");
    draw();
}

void Vic20Menu::draw() {
    drawBackground();
    drawLogo();
    drawMenuItems();
    drawCredits();
}

void Vic20Menu::drawBackground() {
    tft->fillScreen(TFT_WHITE);
}

void Vic20Menu::drawLogo() {
    if (!hasLogo) {
        // Se non c'è logo, mostra testo "COMMODORE VIC20"
        tft->setTextColor(TFT_BLUE);
        tft->setTextSize(3);
        tft->setTextDatum(TC_DATUM);
        tft->drawString("COMMODORE VIC20", 160, 20);
        return;
    }
    
    // Centra logo orizzontalmente
    int logoX = (320 - logoWidth) / 2;
    int logoY = 10;
    
    tft->setSwapBytes(true);
    tft->pushImage(logoX, logoY, logoWidth, logoHeight, logo, 0x0000);
    tft->setSwapBytes(false);
}

void Vic20Menu::drawCredits() {
    tft->setTextSize(1);
    tft->setTextColor(TFT_BLUE);
    tft->setTextDatum(BR_DATUM);
    tft->drawString("@IV COMMODORE VIC20 emulator", 315, 235);
}

void Vic20Menu::drawMenuItems() {
    for (int i = 0; i < MENU_ITEMS_COUNT; i++) {
        drawMenuItem((MenuItem)i, i == selectedItem);
    }
}

void Vic20Menu::drawMenuItem(MenuItem item, bool selected) {
    int y = getMenuItemY(item);
    const char* text = getMenuItemText(item);
    
    tft->setTextSize(2);
    tft->setTextDatum(TC_DATUM);
    
    if (selected) {
        // Voce selezionata: sfondo blu, testo bianco
        tft->fillRect(0, y - 2, 320, 22, TFT_BLUE);
        tft->setTextColor(TFT_WHITE);
        
        // Calcola posizione del '>'
        int textWidth = strlen(text) * 12;
        int cursorX = (320 - textWidth) / 2 - 20;
        
        tft->drawString(">", cursorX, y);
        tft->drawString(text, 160, y);
    } else {
        // Voce non selezionata: sfondo bianco, testo blu
        tft->fillRect(0, y - 2, 320, 24, TFT_WHITE);
        tft->setTextColor(TFT_BLUE);
        tft->drawString(text, 160, y);
    }
}

int Vic20Menu::getMenuItemY(MenuItem item) {
    // Logo/titolo termina circa a Y=75
    // 6 voci da distribuire nel range Y=85-215 → spacing 26px
    int startY = 85;
    int spacing = 24;
    
    return startY + (item * spacing);
}

const char* Vic20Menu::getMenuItemText(MenuItem item) {
    switch (item) {
        case MENU_BASIC:        return "START BASIC";
        case MENU_GAME_UNEXP:   return "GAMES unexp";
        case MENU_GAME_8K:      return "GAMES 08k";
        case MENU_GAME_16K:     return "GAMES 16k";
        case MENU_GAME_24K:     return "GAMES 24k";
        case MENU_GAME_32K:     return "GAMES 32k";
        default:                return "???";
    }
}

MenuAction Vic20Menu::update() {
    uint8_t joyState = joy->read();
    
    uint32_t now = millis();
    if (now - lastJoyTime < JOY_DEBOUNCE_MS) {
        return ACTION_NONE;
    }
    
    // UP: selezione precedente
    if (!(joyState & 0x01)) {
        lastJoyTime = now;
        
        if (selectedItem > 0) {
            selectedItem = (MenuItem)(selectedItem - 1);
        } else {
            selectedItem = (MenuItem)(MENU_ITEMS_COUNT - 1);
        }
        
        if (selectedItem != lastSelectedItem) {
            drawMenuItem(lastSelectedItem, false);
            drawMenuItem(selectedItem, true);
            lastSelectedItem = selectedItem;
        }
        
        return ACTION_NONE;
    }
    
    // DOWN: selezione successiva
    if (!(joyState & 0x02)) {
        lastJoyTime = now;
        
        if (selectedItem < MENU_ITEMS_COUNT - 1) {
            selectedItem = (MenuItem)(selectedItem + 1);
        } else {
            selectedItem = (MenuItem)0;
        }
        
        if (selectedItem != lastSelectedItem) {
            drawMenuItem(lastSelectedItem, false);
            drawMenuItem(selectedItem, true);
            lastSelectedItem = selectedItem;
        }
        
        return ACTION_NONE;
    }
    
    // FIRE: conferma selezione
    if (!(joyState & 0x10)) {
        lastJoyTime = now;
        
        // Feedback visivo: lampeggio
        drawMenuItem(selectedItem, false);
        delay(100);
        drawMenuItem(selectedItem, true);
        delay(100);
        
        switch (selectedItem) {
            case MENU_BASIC:      return ACTION_START_BASIC;
            case MENU_GAME_UNEXP: return ACTION_GAME_UNEXP;
            case MENU_GAME_8K:    return ACTION_GAME_8K;
            case MENU_GAME_16K:   return ACTION_GAME_16K;
            case MENU_GAME_24K:   return ACTION_GAME_24K;
            case MENU_GAME_32K:   return ACTION_GAME_32K;
            default:              return ACTION_NONE;
        }
    }
    
    return ACTION_NONE;
}