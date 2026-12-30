# Pic20
Pic20 is a Commodore VIC20 emulator developed for the Raspberry Pi Pico (RP2040) using the Arduino IDE environment (arduino-pico core).
The project integrates the ILI9341 SPI display with dual-core video rendering, game and **D64 disk image** loading from SD card or LittleFS, PS/2 keyboard input, and a selectable **I2S (MAX98357)** or **PWM (PAM8403)** audio output.

# 🚀 Features

## Emulation core
- **CPU**: MOS 6502 with all documented opcodes, decimal mode (ADC/SBC), IRQ/NMI handling, page-cross cycle penalties and the JMP ($xxFF) indirect bug.
- **Memory**: full VIC-20 bank switching, real VIC 14-bit address bus (with A13 inversion), open-bus behaviour for unmapped areas, separate 1K × 4-bit color RAM.
- **VIA 6522 × 2** with T1/T2 timers and interrupts: VIA1 → NMI (RESTORE key), VIA2 → IRQ (keyboard scan, system timers).
- **VIC 6560/6561** (PAL & NTSC): text mode with normal, multicolor and 11-color (extra) characters, double-height characters, scroll registers, configurable screen size/borders and readable raster-line registers (raster IRQ ready).
- **PAL/NTSC selectable** in `config.h` (`VIC_PAL`): PAL 1.108 MHz / 312 lines / 50 Hz (default) or NTSC 1.022 MHz / 261 lines / 60 Hz, with correct timings.
- **Authentic peripherals**: the keyboard is emulated as the real VIC-20 matrix (scanned through VIA2), and the joystick is wired to the real VIC-20 joystick port lines (up/down/left/fire on VIA1 PA, right on VIA2 PB7).
- **RESTORE key** emulation via NMI (PgUp on the PS/2 keyboard), SHIFT-lock emulation for cursor keys.

## Memory expansions & cartridges
- **Seven configurations** selectable from the menu: No expansion, +3K, +8K, +16K, +24K, +32K, **+35K (3K+32K)**.
- **Cartridge support**: `.prg` files with load address `$A000` (first two bytes `00 A0`) are started as 8K cartridges at power-on.
- **BASIC relocation**: programs saved for a different memory configuration are automatically relocated on load (line links rebuilt).

## Display & video
- **Dual-core rendering**: core 0 runs the emulation, core 1 pushes the frame to the display through a double-buffered framebuffer.
- 208×232 framebuffer scaled **1.5× horizontally** → 312×232 centered on the 320×240 ILI9341 panel.
- Palette pre-converted to byte-swapped RGB565 for direct SPI/DMA push.

## Storage
- **Unified VFS layer**: SD card and LittleFS are both mounted at boot and scanned automatically — ROMs, games and disk folders can live on either (SD has priority).
- **Runtime ROM loading**: KERNAL, BASIC and CHAR ROMs are read from `/Pic20/roms/` at boot (not distributed with the project — see below).
- **D64 disk images**: games can be provided as `.d64`; the disk directory is browsable on screen and any PRG inside the image can be started (sector-chain reader).
- **BASIC save/load**: the current BASIC program can be saved to and loaded from `/Pic20/disk/` (folder auto-created on first save).

## Audio
- **Two selectable outputs** in `config.h` (`AUDIO_OUTPUT`):
  - `AUDIO_I2S` — **MAX98357 over I2S (default)**, clean digital output;
  - `AUDIO_PWM` — PWM on a GPIO + passive low-pass filter → PAM8403 amplifier, as in the original Pic20.
- 3 tone oscillators + noise generator (LFSR) like the real VIC, DC-blocker, 22050 Hz mono, configurable gain.
- The audio output **paces the emulation** (the sample push blocks when the buffer is full), keeping a stable real-time 50/60 Hz frame rate in both modes.

## Menus, browser & hotkeys
- New menu system in the original Pic20 style (logo, white background, blue selection bars, JPG covers):
  **START BASIC · PLAY GAMES · LOAD BASIC FILE · RESUME**.
- **RESUME** re-enters the last emulation session without resetting the machine (available after the first session).
- Cover browser: JPG covers **auto-scaled** to fit, position counter (`n/N`), last selected game remembered per expansion, auto-repeat scrolling.
- **In-emulation PS/2 hotkeys**:
  | Key | Action |
  |-----|--------|
  | F9 | Save the current BASIC program to `/Pic20/disk/BASIC###.prg` (auto-numbered) |
  | F10 | Load a `.prg` from `/Pic20/disk` into the running machine |
  | F11 | Hard reset of the machine (a cartridge is not re-mounted) |
  | F12 | Exit to the main menu |
  | PgUp | RESTORE key |
- **MENU button** (GPIO7, hold ≈0.1 s) as an alternative to F12.
- The PS/2 keyboard also navigates all menus (arrows, Enter/Space = OK, ESC/Backspace = back).

# 🛠️ Hardware Requirements
To build the project, you will need the following components:

 - Microcontroller: Raspberry Pi Pico (RP2040).
       <br/><img width="300" height="300" alt="pico" src="https://github.com/user-attachments/assets/57d94fe2-ba95-4041-8d19-b6f1106df1b2" />
     
 - Display: 2.8" ILI9341 SPI (320×240) with integrated SD reader.
       <br/><img width="640" height="200" alt="tft-display-2 8-spi" src="https://github.com/user-attachments/assets/6522d432-fa3d-4541-953e-193235030034" />

 - Audio (choose one):
    - **MAX98357 I2S DAC/amplifier (default)** + 3W/4–8Ω speaker;
    - or the classic PWM solution: low-pass filter (connected to a PWM GPIO) + PAM8403 amplifier (mono mode) + 3W/4–8Ω speaker.
          <br/><img width="300" height="225" alt="pam8403-1" src="https://github.com/user-attachments/assets/1a2d5370-dfe8-4518-98e7-7616ac8fd7c8" />

        <img width="300" height="300" alt="speaker" src="https://github.com/user-attachments/assets/8fcebdf6-4df0-4d92-b6e8-447f233d5c6f" />

 - Input:
    - PS/2 connector for a PC keyboard to use in Basic mode, in games and in all menus.
          <br/><img width="200" height="204" alt="0f380bbf3fce69dd9c6ff806902553cc" src="https://github.com/user-attachments/assets/071a68a5-559e-4113-a471-bac94645aa31" />

    - 1× directional joystick board with 5-way switch + fire button.
          <br/><br/><img width="300" height="161" alt="COM-5WS-01" src="https://github.com/user-attachments/assets/ae02c59a-e821-4228-8e59-e08bd2625be7" />

    - 1× push button for MENU (back to main menu).

# 🔌 Wiring
The Raspberry Pi Pico is the core of the system. Below are the detailed connections, divided by module.

## 1. ILI9341 Display & SD Card

The display and SD card use two separate SPI buses to ensure maximum loading speed and video refresh rate.

| Component | Module Pin | Pico Pin (GPIO) | Note |
|----------|-------------|------------------|------|
| Display  | VCC         | VSYS             | Powered directly from Pico |
|          | GND         | GND              | |
|          | SDO (MISO)  | GP16             | |
|          | LED         | 3V3              | |
|          | SCK         | GP18             | |
|          | SDI (MOSI)  | GP19             | |
|          | DC          | GP21             | |
|          | RESET       | GP20             | |
|          | CS          | GP17             | |
| SD Card  | SD_CS       | GP13             | |
|          | SD_SCK      | GP10             | |
|          | SD_MOSI     | GP11             | |
|          | SD_MISO     | GP12             | |

## 2. Audio

The output is selected with `AUDIO_OUTPUT` in `config.h` (`AUDIO_I2S` default / `AUDIO_PWM`).

### Option A — I2S (MAX98357, default)

| MAX98357 | Pico Pin (GPIO) | Note |
|----------|------------------|------|
| BCLK     | GP26             | |
| DIN      | GP28             | |
| LRC      | GP27             | = BCLK + 1 |
| VIN      | 5V (or 3V3)      | |
| GND      | GND              | |

The same sample is written to L and R (mono). Connect the speaker to the amplifier output.

### Option B — PWM (PAM8403)

Audio is generated via PWM on pin GP8.<br/>
The signal passes through a passive low-pass filter before entering the PAM8403 amplifier.<br/>
**Audio Filter Schematic**<br/>
1. PWM signal (GP8) → 1.5kΩ resistor
2. From the other end of the resistor:
    - 22nF capacitor to GND
    - 10µF capacitor to PAM8403 input
    - alternatively a two-stage filter as shown below:
  
                       R1 = 3.3 kΩ          R2 = 1 kΩ
          IN_PWM ----[ R1 ]----o----[ R2 ]----o----> IN PAM8403
                        V1     |      Vout    |
                             [ C1 ]         [ C2 ]
                             15 nF          47 nF
                               |              |
                              GND            GND
      Note: This cascade configuration is effective for converting a PWM signal into a clean analog (PAM) voltage for the input of the PAM8403 amplifier, while attenuating the high frequencies of the PWM carrier.
3. PAM8403 must be powered from an external 5V supply with a common GND shared with the Pico.

> Note: the PWM pin must differ from PS/2 DATA (GP15). The recommended pin is GP8, which is free in this wiring.

## 3. PS/2 Keyboard & System Button

The PS/2 keyboard is powered at 3.3V directly from the Pico (clock line read by interrupt).

| Device   | Function   | Pico Pin (GPIO) | Note |
|----------|------------|------------------|-----|
| Keyboard | PS2 CLOCK  | GP14 | |
|          | PS2 DATA   | GP15 | |
| Button   | MENU       | GP7  | Hold ≈0.1 s to exit to the main menu |

## 4. Joystick

The joystick uses internal pull‑up resistors.
Each direction/fire closes the contact to GND and is mapped on the real VIC-20 joystick port lines.

| Joystick GPIO | Function |
|-----------------|----------|
| GP2             | UP |
| GP3             | DOWN |
| GP4             | LEFT |
| GP5             | RIGHT |
| GP6             | FIRE |

# 📝 Technical Notes

- Power:<br/>
    Pico powered via USB.<br/>
    Display uses VSYS (5V required for SD reader).<br/>
    PS/2 keyboard must support 3.3V, otherwise use voltage dividers.<br/>
    The PAM8403 (PWM option) requires dedicated 5V to avoid noise.<br/>

- Audio:<br/>
    PWM option: filter cutoff ≈ 4.8kHz (low, but reduces ticks/noise).<br/>
    I2S option: no filter needed, digital connection.<br/>
    The audio buffer paces the emulation → stable frame rate.<br/>

- Debug:<br/>
    Set `PS2_DEBUG` to 1 in `config.h` to dump clock edges and scancodes on the serial monitor (115200 baud).<br/>

- TFT_eSPI Configuration:<br/> 
    Replace User_Setup.h with:<br/>
        - Driver: ILI9341<br/>
        - SPI Frequency: 80MHz<br/>
        - DMA: Enabled<br/>

If you notice graphical glitches, reduce SPI frequency to 40–50MHz.

# 📂 Software Setup

The project is developed for Arduino IDE using the arduino-pico (Earle Philhower) core.<br/>

## Board Settings

- Board: **Raspberry Pi Pico**
- Flash Size: a partition with filesystem (e.g. **2MB: Sketch 1MB / FS 1MB**) if you want to use LittleFS
- CPU Frequency: 300 MHz (set automatically by the sketch via `OVERCLOCK_KHZ`, with 1.30 V regulator voltage)

## Required Libraries

Make sure you have installed:<br/> 
    - TFT_eSPI (configured for ILI9341 on Pico)<br/> 
    - TJpg_Decoder (for game covers)<br/> 
    - SD and LittleFS (included in the arduino-pico core)<br/>
    - I2S (included in the arduino-pico core, used by the MAX98357 output)<br/>

## ROM Files (required)

The emulator does **not** include the VIC-20 ROMs. Place your own copies in `/Pic20/roms/` on SD (or LittleFS):

| File | Size | Content |
|------|------|---------|
| `basic.bin`  | 8192 B | BASIC interpreter ROM ($C000) |
| `kernal.bin` | 8192 B | KERNAL ROM ($E000) |
| `char.bin`   | 4096 B | Character generator ROM ($D000) |

If a ROM is missing, the emulator shows an error screen on boot. Dump the ROMs from a real VIC-20 or obtain them from a public ROM archive.

## SD Card Structure

The emulator looks for files inside the `/Pic20` directory. It works with games that require any memory expansion, both as `.prg` and as `.d64` disk images.<br/>
Organize your SD card like this:<br/>

        Pic20/
        ├─ roms/
        │   ├─ basic.bin
        │   ├─ kernal.bin
        │   └─ char.bin
        ├─ games/
        │   ├─ 0k/
        │       ├─ game1.prg
        │       ├─ game1.jpg
        │       ├─ game2.d64
        │       └─ noImage.jpg
        │   ├─ 03k/
        │   ├─ 08k/
        │   ├─ 16k/
        │   ├─ 24k/
        │   ├─ 32k/
        │   └─ 35k/
        └─ disk/
            ├─ BASIC001.prg      (saved with F9)
            └─ program.prg       (loaded with F10 / LOAD BASIC FILE)

Notes:<br/>
    - Each `games/<exp>` folder holds games for that expansion. Legacy folder names `3k` and `8k` are also recognized.<br/>
    - Covers: `<name>.jpg` next to the game, fallback `noImage.jpg` in the same folder. Recommended 200×150 px, baseline JPEG (no progressive), ≤ 40 KB — other sizes are auto-scaled.<br/>
    - Up to 96 entries per folder, `.prg` files up to 40000 bytes.<br/>
    - `/disk/` is created automatically on the first F9 save if missing.<br/>

## Using LittleFS Instead of a Physical SD Card

Instead of using a physical SD card, you can store the entire `/Pic20` folder directly inside the Pico's onboard flash memory.<br/>
To do this, use the LittleFS Upload Tool for Arduino IDE, which uploads the contents of your local `data/` folder (a ready-made `Pic20` skeleton is included in this repository) into the Pico's flash filesystem.<br/>
SD and LittleFS can coexist: the emulator scans both and uses whichever contains the requested file.<br/>
Official documentation:<br/>
Arduino-Pico LittleFS guide:<br/>
https://arduino-pico.readthedocs.io/en/latest/filesystems.html<br/>
LittleFS Upload Tool (arduino-littlefs-upload):<br/> 
https://github.com/earlephilhower/arduino-littlefs-upload

# 🎮 Usage

1. **Startup**: On boot, the main menu appears with the Pic20 logo and four entries:<br/>
    **START BASIC**: choose the memory expansion, then the standard BASIC interpreter starts.<br/>
    **PLAY GAMES**: choose the expansion, then the cover browser opens to load a `.prg` or `.d64` from SD/LittleFS.<br/>
    **LOAD BASIC FILE**: choose the expansion and a `.prg` from `/Pic20/disk`; the program is loaded **without RUN** (so you can LIST/edit it).<br/>
    **RESUME**: re-enters the last emulation session without resetting (enabled after the first session).<br/>
2. **Game Browser**: Scroll with the joystick/arrow keys (LEFT/RIGHT also jump by page in text lists); press FIRE/Enter to load the selection. A `.d64` opens a second list with the programs on the disk image. MENU/ESC goes back. The last selection is remembered per expansion.<br/>
3. **In emulation**:
    - BASIC programs start automatically (`RUN` is typed for you); machine-language programs are started with `SYSxxxxx`.
    - Use the hotkeys F9 (save BASIC), F10 (load from `/Pic20/disk`), F11 (reset), F12 (menu), PgUp (RESTORE).
    - Alternatively hold the **MENU button** (GP7) for ≈0.1 s to exit to the main menu.
4. **Back to menu**: the machine state is kept in RAM; choose **RESUME** to continue exactly where you left off.

# ⚡ Performance & Overclock

To achieve acceptable emulation speed, the Raspberry Pi Pico is pushed beyond its factory specifications.<br/>
In `config.h`:<br/>

            #define OVERCLOCK_KHZ 300000  // Overclock to 300MHz (0 = leave the stock clock)

The sketch raises the regulator voltage to 1.30 V and applies 300 MHz automatically at boot.<br/>
This frequency allows:<br/>
    - SPI bus at 80MHz for the display<br/>
    - Real‑time processing of 6502 CPU cycles with audio-paced frame timing<br/>
You may still notice slowdowns in some games, graphical glitches, or audio ticks due to timing desynchronization.

# ⚠️ Disclaimer

This project is provided “as is”, for hobby and experimental use.<br/>
Overclock: May reduce microcontroller lifespan or cause thermal instability.<br/>
Hardware: The author is not responsible for damage to components (Pico, display, speaker), overheating, or malfunctions caused by incorrect wiring or use of the provided software.<br/>
Risks: Any hardware or software modification is performed at the user’s own risk. 

# 📜 License & Credits

**Author**: Ivan Vettori *ivanvddr*<br/>
**License**: GNU GPL v3.0<br/>

