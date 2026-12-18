# Cat Buddy: project notes

A cat face on a GC9A01 round display. Main board: ESP32-C3 SuperMini (it arrived
as a C3 although an S3 was ordered); ESP32-S3 SuperMini and DevKit V1 also supported. Ported from Bunny Buddy (ESP32-C3) by Edison Science Corner.
Personal, non-commercial; the upstream repo has no license.

- **Firmware:** a single sketch, `CatBuddy.ino`. The OpenWeatherMap key goes in `secrets.h` (gitignored; template `secrets_example.h`). WiFi name, password and city are entered through the "Cat Buddy Setup" hotspot (WebServer + DNSServer captive page) and stored in Preferences (`ssid`, `pass`, `city`).
- **Board FQBN:** C3 `esp32:esp32:esp32c3:CDCOnBoot=cdc,FlashSize=4M,PartitionScheme=huge_app` (COM13, native USB; needs a data USB-C cable); S3 `esp32:esp32:esp32s3:USBMode=hwcdc,CDCOnBoot=cdc,FlashSize=4M,PartitionScheme=huge_app`; DevKit `esp32:esp32:esp32doit-devkit-v1` (COM10). Built with ESP32 core 3.3.12 and GFX Library for Arduino 1.7.0.
- **Compile:** the IDE's bundled CLI is `D:\Users\Home\AppData\Local\Programs\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe`, and its data lives in `D:\ArduinoData\Arduino15`. A first build takes about 8 minutes.
- **Pins** (chosen by `CONFIG_IDF_TARGET_*`): C3 SCK 4, MOSI 6, CS 7, DC 5, RST 3, button 1, BOOT 9. S3 SCK 12, MOSI 11, CS 10, DC 9, RST 8, button 4, BOOT 0. DevKit SCK 18, MOSI 23, CS 5, DC 16, RST 4, button 32, BOOT 0. No BLK pin.
- **Screen buffer:** allocated at runtime. It tries 240 rows, then progressively fewer rows down to 216, because the classic ESP32's largest RAM block is about 113–115 KB.
- **Power:** the battery must go through a 5 V boost module into VIN. Never connect the LiPo to 3V3 or straight to VIN. WiFi stays off except to sync, to save battery.
- **Status (2026-12-18):** runs on the C3 SuperMini (buffer 240x236, SPI 20 MHz, WiFi TX 8.5 dBm to limit heat). WiFi setup hotspot tested by the user with their own WiFi: works. Weather not yet confirmed. Before gifting: wipe the test WiFi (serial `w`). Battery + XL6009 not yet tested.
