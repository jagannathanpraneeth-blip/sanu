# Cat Buddy 🐱

A cat face on a round screen: 17 animated expressions, a timer, a stopwatch and a
clock with weather. One button.

Adapted for the **ESP32-C3 SuperMini** (main board), **ESP32-S3 SuperMini** and **ESP32 DevKit V1** from
[Bunny Buddy](https://github.com/EDISON-SCIENCE-CORNER/bunnybuddy) by Edison Science
Corner. This is a personal, non-commercial build. Don't publish or sell it without
asking them, because their repo has no license.

![All faces](cat_faces_preview.png)

## Parts

| Part | Notes |
|---|---|
| ESP32-C3 SuperMini | The main board: small enough for the cat body (chip: ESP32-C3, 4 MB) |
| ESP32 DevKit V1 | Spare / test board (ESP32-WROOM-32) |
| Round TFT, 1.28", 240×240, GC9A01, 7 pins | Usually VCC GND SCL SDA RES DC CS (no BLK) |
| Push button (4-leg tactile) | |
| 3.7 V LiPo, 550 mAh, plus a charging module | See **Power** below before connecting it |
| Slide switch (3-position, 6 pins) | On/off |
| XL6009 5 V boost converter | For battery power; set to 5.0 V before connecting |

## Wiring

Go by the **labels printed on the parts**, not by pin positions.

### ESP32-C3 SuperMini (main board)

| From | To (C3 SuperMini) |
|---|---|
| Display VCC | 3V3 (or 3.3) |
| Display GND | GND (or G) |
| Display SCL | 4 |
| Display SDA | 6 |
| Display CS | 7 |
| Display DC | 5 |
| Display RES (or RST) | 3 |
| Button, one leg | 1 |
| Button, diagonally opposite leg | GND |
| XL6009 OUT+ (5.0 V) | 5V |
| XL6009 OUT− | GND |

- **Pins to avoid on the C3:** 2, 8 and 9 (they affect booting; 8 is the blue LED, 9 is BOOT).
- **The BOOT button** on the board also works as the cat's button.
- **Never plug USB in while the battery switch is ON.**

### ESP32-S3 SuperMini (alternative)

| From | To (S3 SuperMini) |
|---|---|
| Display VCC | 3V3 |
| Display GND | GND |
| Display SCL | 12 |
| Display SDA | 11 |
| Display CS | 10 |
| Display DC | 9 |
| Display RES (or RST) | 8 |
| Button, one leg | 4 |
| Button, diagonally opposite leg | GND |
| XL6009 OUT+ (5.0 V) | 5V |
| XL6009 OUT− | GND |

- **All display wires are on one side** of the S3 SuperMini (3V3, GND, 13…8), which keeps them short.
- **Pins to avoid on the S3:** 0 and 3 (they affect booting), 43/44 (TX/RX) and 48 (the on-board LED).
- **The BOOT button** on the board also works as the cat's button.

### ESP32 DevKit V1 (spare)

| From | To (DevKit V1) |
|---|---|
| Display VCC | 3V3 |
| Display GND | GND |
| Display SCL | D18 |
| Display SDA | D23 |
| Display CS | D5 |
| Display DC | D16 |
| Display RES (or RST) | D4 |
| Display BLK (only if it has one) | D17, and set `TFT_BL` to `17` in the code |
| Button, one leg | D32 |
| Button, diagonally opposite leg | GND |

- **The display's 7 pins:** if it has **BLK but no CS**, set `TFT_CS` to `-1` and `TFT_BL` to `17` at the top of `CatBuddy.ino`.
- **Second button:** the board's own **BOOT** button also works as the cat's button.
- **Pins to avoid:** don't use D2, D12 or D15. They affect how the ESP32 boots.

### Battery wiring (with the 5 V boost converter)

Only for running on the battery. Over USB you don't need any of this.

| From | To |
|---|---|
| Battery + (red) | Charging module **B+** |
| Battery − (black) | Charging module **B−** |
| Charging module **OUT+** | Slide switch **middle pin** |
| Slide switch **outer pin** (the "on" side) | Boost converter **IN+** (VIN+) |
| Charging module **OUT−** | Boost converter **IN−** (VIN−) |
| Boost converter **OUT+** (VOUT+), **set to 5.0 V first** | DevKit **VIN** |
| Boost converter **OUT−** (VOUT−) | DevKit **GND** |

- **Set the boost converter to 5.0 V before connecting it.** Adjustable converters
  (MT3608) can output 12–28 V out of the box. Measure with a multimeter and turn the
  little screw until it reads 5.0 V, **then** connect it to VIN.
- **Never connect the battery to the DevKit's 3V3 pin,** or straight to VIN. See **Power** below for why.
- **The boost converter isn't in the parts you have yet.** Any small 5 V boost
  module works, such as an MT3608 (about ₹40–80).

## Power

### Option 1: USB (works today, nothing to buy)
Plug the DevKit's micro-USB into a phone charger or power bank. This is the most
reliable option, and it runs forever.

### Option 2: battery (needs one extra part)
**Do not connect the battery straight to the DevKit.**
- **3V3 pin:** a full LiPo is 4.2 V, which **destroys** the ESP32 and the display (maximum 3.6 V).
- **VIN pin:** the board's AMS1117 regulator loses about 1 V, so 3.7 V in gives only about 2.7 V out. The ESP32 then keeps resetting, especially when WiFi switches on.

Add a **5 V boost module** like this:

```
LiPo ─ charging module (B+/B−) ─ OUT+ ─ switch ─ boost IN+ ─[boost 5 V]─ OUT+ → DevKit VIN
                                  OUT− ──────────── boost IN− ─────────── OUT− → DevKit GND
```

1. **Adjustable boost modules (MT3608) can put out 12–28 V straight out of the box.**
   Before connecting one to the DevKit, power it from the battery, measure its output
   with a multimeter, and turn the little screw until it reads **5.0 V**. Too high a
   voltage will kill the board. A fixed 5 V module avoids this risk.
2. **Check the charging module:** if it has **OUT+ / OUT−** pads, it has battery
   protection, so use those. If it only has **B+ / B−**, check that the battery
   itself has a small protection board under its tape. Most pouch cells do.
3. **Switch the cat off before plugging USB into the DevKit** for programming, so
   the computer's 5 V and the boost module's 5 V never fight.
4. **Charge through the charging module's own USB port.**

**Slide switch (3-position, 6 pins):** you only need one row of 3 pins. The middle pin
is common. With a multimeter on continuity (beep) mode, find which outer pin connects
to the middle pin in your chosen "on" position. Wire the charging module's OUT+ to the
middle pin, and that outer pin to the boost module's IN+.

**Battery life (estimate, not measured):** about 3 hours on 550 mAh. The firmware
already turns WiFi off between syncs and limits the screen to 30 frames per second
to save power. A 1000+ mAh cell would roughly double it.

## Software

1. Arduino IDE → **Tools → Board → esp32**:
   - **C3 SuperMini:** **ESP32C3 Dev Module**, then set **USB CDC On Boot: Enabled**
     and **Partition Scheme: Huge APP**.
   - **S3 SuperMini:** **ESP32S3 Dev Module**, then set **USB CDC On Boot: Enabled**,
     **Flash Size: 4MB** and **Partition Scheme: Huge APP**.
   - **DevKit V1:** **DOIT ESP32 DEVKIT V1**.
   The pins switch automatically to match the board you pick.
2. **Library Manager:** install **GFX Library for Arduino** by moononournation (tested with 1.7.0).
3. Copy `secrets_example.h` to `secrets.h` and put in your free OpenWeatherMap key
   (optional; only the weather needs it). WiFi is **not** set here, see **WiFi setup** below.
4. Upload. If the upload says *"Failed to connect"*, hold the **BOOT** button until
   "Connecting…" finishes.
5. Open the Serial Monitor at 115200 baud. You should see `Screen buffer: 240 x 240`
   (or 230–236 on the DevKit V1, which is also fine) and the list of faces.

## WiFi setup (no password in the code)

The first time it's switched on with no WiFi saved, the screen shows **WIFI SETUP**:

1. On a phone, open WiFi settings and join **Cat Buddy Setup** (no password).
2. A page opens by itself (like café WiFi). If it doesn't, open `http://192.168.4.1` in the browser.
3. Tap the home WiFi in the list, type its password and the city, and press **Save**.
4. The cat joins that WiFi, shows the clock for a few seconds, then goes back to its faces.

- **Wrong password:** the hotspot opens again and the screen says "try again".
- **Change WiFi later:** on the clock screen, hold the button 3 s.
- **Wipe the saved WiFi** (e.g. before giving it away): in the Serial Monitor type `w`.
- **Unused hotspot** closes after 15 minutes to save battery.
- **Time zone:** India (IST) is built in.

## Using it

Hold the button about 1 s and release to go to the next mode:
**Faces → Timer → Stopwatch → Clock → Colour → Faces**

| Mode | Tap | Hold |
|---|---|---|
| Faces | next face | 3 s: auto mode on/off |
| Timer | 1 / 3 / 5 / 10 min, starts after 3 s | while running: cancel |
| Stopwatch | start / stop | 3 s while stopped: reset |
| Clock | analog ↔ digital | 3 s: WiFi setup |
| Colour | next theme (8 themes) | |

**Auto mode** (on by default) shows a new cheerful face every 20 s. Sad, Cry, Angry,
Dizzy, Nervous and Suspicious only appear when you tap through the faces.

## Build in this order

1. **USB only, display only:** upload and check the faces appear.
2. **Add the button:** tap to change faces, hold to change modes.
3. **Battery:** set the boost module to 5.0 V, measure it, then connect it to VIN and GND.
4. **Fit it in the cat body:** leave the micro-USB port reachable for re-programming.

## Troubleshooting

| Problem | Fix |
|---|---|
| Screen stays black or white | Recheck SCL→D18, SDA→D23, DC, CS and RES. Wrong DC or RES is the usual cause |
| Serial shows "Display init FAILED - not enough RAM" | Tell me the "largest block" number it prints |
| Resets when WiFi starts ("BROWNOUT") | Power problem: use USB, or check the boost output is 5.0 V |
| Clock says "hold 3 s: WiFi setup" | No WiFi saved yet: hold the button 3 s on the clock screen |
| Clock says "no WiFi: hold 3 s" | Saved WiFi not reachable right now; it retries every 10 min. Hold 3 s to change it |
| No weather icon | Check the key in `secrets.h` (new keys take up to 2 hours to activate) and the city name |
| Button does nothing | Use the **diagonally opposite** legs of the button |
