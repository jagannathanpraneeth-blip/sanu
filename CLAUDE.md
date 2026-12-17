# Cat Buddy: project notes

A cat face on a GC9A01 round display, run by an ESP32 DevKit V1
(ESP32-WROOM-32). Ported from Bunny Buddy (ESP32-C3) by Edison Science Corner.
Personal, non-commercial; the upstream repo has no license.

- **Firmware:** a single sketch, `CatBuddy.ino`. Secrets go in `secrets.h` (gitignored); its template is `secrets_example.h`.
- **Board FQBN:** `esp32:esp32:esp32doit-devkit-v1`. Built with ESP32 core 3.3.12 and GFX Library for Arduino 1.7.0.
- **Compile:** the IDE's bundled CLI is `D:\Users\Home\AppData\Local\Programs\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe`, and its data lives in `D:\ArduinoData\Arduino15`. A first build takes about 8 minutes.
- **Pins:** SCK 18, MOSI 23, CS 5, DC 16, RST 4, BLK -1 (the 7-pin display has no BLK pin), button 32, BOOT button 0.
- **Screen buffer:** allocated at runtime. It tries 240 rows, then progressively fewer rows down to 216, because the classic ESP32's largest RAM block is about 113–115 KB.
- **Power:** the battery must go through a 5 V boost module into VIN. Never connect the LiPo to 3V3 or straight to VIN. WiFi stays off except to sync, to save battery.
- **Status (2026-12-17):** flashed to the real DevKit V1 (COM10, CH9102 USB chip); boots, screen buffer 240x230 (largest heap block 110580). Screen output not yet confirmed by eye. Birthday features were removed on request (17 faces).
