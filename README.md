# Acorn Recon Hardware Test v1.0 Beta 1

**Find out if every part of your watch works.** For the Waveshare ESP32-S3 2.06" AMOLED watch. Free.

Created by **[Squirrel Hunter XP](https://www.youtube.com/@SquirrelHunterXP)** · Built with **Claude**, by Anthropic

![Four pages of the Acorn Recon Hardware Test](images/cover.png)

**[Read the full user guide (PDF)](docs/Acorn-Recon-Hardware-Test-User-Guide.pdf)**: every page with a picture, Wi-Fi setup, and how to read the results.

This is only a test. It doesn't put any watch software on for good. When you're done, load whatever you like over it.

> **Loading this replaces what's on the watch now.** To go back to the factory software, use Waveshare's own file from their site.

## Which watch
| Model | Works? |
|---|---|
| ESP32-S3-Touch-AMOLED-2.06 | Yes |
| ESP32-S3-Touch-AMOLED-2.06-EN (no battery) | Should work. Not tested. The battery page will say there isn't one. |
| ESP32-**C6**-Touch-AMOLED-2.06 | No. It looks almost the same but has a different chip. |

## Install with the Arduino IDE
1. Click the green **Code** button, then **Download ZIP**. Unzip it.
2. Open the folder **AcornReconTest** and double-click **AcornReconTest.ino**.
3. In the Arduino IDE, install **esp32 by Espressif Systems** (Boards Manager, 3.3 or newer) and **GFX Library for Arduino** (Library Manager).
4. Plug in the watch with a USB-C cable that carries data.
5. Pick the board **Waveshare ESP32-S3-Touch-AMOLED-2.06** and the watch's port. Leave the other settings as they come.
6. Press **Upload**. The first time takes several minutes.

**It worked if** the watch plays three notes and shows **ACORN RECON TEST 1/14 Setup**.

**The computer doesn't see the watch?** Hold BOOT, plug in the cable, then let go of BOOT and upload again.

## The 14 pages
Swipe left for the next page, or press BOOT.

| # | Page | What you do | It passes when |
|---|---|---|---|
| 1 | Setup | Just look | Memory, flash and chips answer |
| 2 | Screen | Look at the colors, the gray fade and the white line on the 4 straight sides. Tap **Looks right** or **Looks wrong** | You say it looks right |
| 3 | Touch | Draw, then swipe left, right, up and down. Leave with **Next** | All 4 boxes are green |
| 4 | Buttons | Press BOOT, then tap PWR quickly. Leave with **Next** | Both were counted |
| 5 | Motion | Unplug. Walk 20 steps, shake it, let your arm hang, then look at it | 10 steps, 1 shake and 1 wrist raise |
| 6 | Clock | Wait 5 seconds | It ticks. Yellow on a new watch is normal until Wi-Fi sets the time |
| 7 | Power | Just look | It sees a battery |
| 8 | Sound | Tap **Play chime**, then **Heard it** or **Silent**. Clap near it. **Record 3 sec** plays your voice back | You heard it, and the mics heard you |
| 9 | SD card | Put in a microSD card if you have one | It can write and read a file |
| 10 | Wi-Fi | Tap **Set up with phone** and follow the screen. On the phone, tap your Wi-Fi name | It connects and gets the time |
| 11 | Bluetooth | Put a phone nearby. Tap **Listen for 5 sec** | It hears at least 1 device |
| 12 | Sleep | Unplug. Tap **Start sleep test**, drop your arm for 2 seconds, then raise it | It wakes by itself |
| 13 | Battery | Optional. Tap **Start**, unplug, leave it 20 minutes or more | It shows how fast the battery went down |
| 14 | Results | Take a photo | 0 fail |

**Don't hold PWR for 6 seconds during the test.** That switches the watch off. Results start over when the watch restarts.

## Pictures
These come from the same drawing code that runs on the watch, with sample numbers filled in.

| 1 Setup | 2 Screen | 3 Touch | 4 Buttons |
|:---:|:---:|:---:|:---:|
| <img src="images/01-setup.png" width="190" alt="1 Setup page"> | <img src="images/02-screen.png" width="190" alt="2 Screen page"> | <img src="images/03-touch.png" width="190" alt="3 Touch page"> | <img src="images/04-buttons.png" width="190" alt="4 Buttons page"> |

| 5 Motion | 6 Clock | 7 Power | 8 Sound |
|:---:|:---:|:---:|:---:|
| <img src="images/05-motion.png" width="190" alt="5 Motion page"> | <img src="images/06-clock.png" width="190" alt="6 Clock page"> | <img src="images/07-power.png" width="190" alt="7 Power page"> | <img src="images/08-sound.png" width="190" alt="8 Sound page"> |

| 9 SD card | 10 Wi-Fi | 11 Bluetooth | 12 Sleep |
|:---:|:---:|:---:|:---:|
| <img src="images/09-sd-card.png" width="190" alt="9 SD card page"> | <img src="images/10-wifi.png" width="190" alt="10 Wi-Fi page"> | <img src="images/11-bluetooth.png" width="190" alt="11 Bluetooth page"> | <img src="images/12-sleep.png" width="190" alt="12 Sleep page"> |

| 13 Battery | 14 Results | Wi-Fi setup | Your phone |
|:---:|:---:|:---:|:---:|
| <img src="images/13-battery.png" width="190" alt="13 Battery page"> | <img src="images/14-results.png" width="190" alt="14 Results page"> | <img src="images/10-wifi-phone.png" width="190" alt="Wi-Fi setup page"> | <img src="images/phone-page.png" width="190" alt="Your phone page"> |

## What the colors mean
- **PASS** (green): it works.
- **WARN** (yellow): it partly works, or needs something from you. The small words say what.
- **FAIL** (red): it didn't work. Try that page once more before you blame the watch.
- **SKIP** (gray): nothing to test, like no SD card.
- **--**: you haven't done that page yet.

## Formatting the SD card
The watch needs **FAT32**. If it can't read your card, the page offers **Format card**.

> **Format card erases everything on the card for good.** It asks twice before it does it.

A 32 GB card took 6 seconds on our test watch. If the page says **No card found** with a card in, push it in until it clicks. Then turn the watch off and on.

## Reading the results on a computer
Open **Tools > Serial Monitor** in the Arduino IDE and set it to **115200**. Stay on the Results page: the whole list prints again every 5 seconds.

| Line starts with | It's about |
|---|---|
| `[I2C]` | Which chips answered (see below) |
| `[RESULT]` | A page's result changed |
| `[SD]` | The card: its size, what's on it, formatting |
| `[WIFI]` | Networks found. Passwords are never printed |
| `[BT]` | How many Bluetooth devices it heard |
| `[BATTERY]` | The battery test: start, stop and how long |
| `E (1234)` | An error from the watch's own system. Include it if you report a problem |

| Chip number | Part |
|---|---|
| 18 | Speaker chip (ES8311) |
| 34 | Power chip (AXP2101) |
| 38 | Touch (FT3168) |
| 40 | Mic chip (ES7210) |
| 51 | Clock (PCF85063) |
| 6B | Motion (QMI8658) |
| 7E | Shows up on both of our watches. We don't know what it is yet |

If the SD card page passed, the list is also saved on the card as `acorn_test_results.txt`.

## Privacy
- There's no Wi-Fi name, password or location in the code.
- Your Wi-Fi is saved on the watch only. **Forget Wi-Fi** deletes it.
- The setup network **AcornRecon-Test** has no password and is only on while that page is open. Set it up somewhere you trust.
- The watch goes online for one thing: to ask for the time.
- The serial output lists the first names on your SD card. Look it over before you post it.

## What it doesn't test
USB drive mode, being a USB host, and waking from deep sleep with the clock chip.

## Found a problem?
Open an [Issue](../../issues) with a photo of the Results page and the Serial Monitor text.

## License
MIT. See [LICENSE](LICENSE). The speaker chip driver (the `es8311` files) is by Espressif, Apache License 2.0. See [THIRD-PARTY.md](THIRD-PARTY.md).

Not affiliated with or endorsed by Waveshare.
