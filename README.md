# Sentinel Node

**A low-power multi-sensor environmental logger for long unattended deployments**

## Abstract

Sentinel Node is a battery-powered field logger built on the ESP32-S3 and written in native ESP-IDF. It wakes on a timer, samples a set of complementary sensors (air temperature and relative humidity, load or mass, ambient acoustics and its own battery state), stamps every record against a battery-backed real-time clock, and writes it to a local SD card. On a configurable schedule it joins WiFi and pushes the queued data to Google Drive, with optional email delivery and status alerts. Between cycles the microcontroller is in deep sleep and the sensor power rail is physically switched off. The node also sleeps from sunset to sunrise. The design favours data integrity over availability. Every record is written locally before any transmission is attempted, nothing is deleted until its delivery is confirmed, and faults that would produce misleading data (a lost clock, a missing card) lead to a timed retry instead of silent bad logging. In a field trial of the original firmware, one 2000 mAh cell powered a full day of operation at an aggressive duty cycle: a weight sample every minute, climate every fifteen minutes, a ten-second audio clip every thirty seconds and an upload every three hours.

## Applications

Sentinel Node suits any place where you need a small, cheap logger to run alone for a long time with no mains power and only occasional WiFi. Some examples:

- **Agriculture and greenhouses:** crop microclimate (temperature and humidity), the weight of growing media or harvest bins, and the sound of pumps and fans.
- **Stored goods and silos:** grain or feed weight over time, plus storage temperature and humidity to catch spoilage early.
- **Wildlife and ecology:** acoustic surveys of birds, insects and frogs, with weather data stamped on each clip.
- **Structural and industrial monitoring:** a load or strain trend on a beam, tank or shelf, alongside machine noise and ambient conditions.
- **Water and fuel tanks:** fill level from weight, with temperature.
- **Cold chain and warehouses:** temperature and humidity logs with a battery-health report.
- **Education and research:** a complete, readable reference for low-power ESP-IDF design (deep sleep, power gating, SD logging, cloud upload) that students can extend with new sensors.

Each sensor is optional: a node runs with whatever subset is fitted, and adding a new one means adding a task in `app_main.c`.

## Sensing

| Quantity | Device | Interface |
|---|---|---|
| Temperature, relative humidity | Sensirion SHT45 | I²C (0x44) |
| Load / mass | Strain-gauge load cell + HX711 24-bit ADC | 2-wire GPIO |
| Ambient sound | TDK ICS43434 MEMS microphone, 16 kHz / 24-bit | I²S |
| Battery state of charge and voltage | Maxim MAX17043 fuel gauge | I²C (0x36) |
| Timekeeping | Maxim DS3231 TCXO real-time clock | I²C (0x68) |
| Storage | microSD (FAT32) | SPI |

Reference board: DFRobot FireBeetle 2 ESP32-S3. You can change every pin in `menuconfig`.

## Operating cycle

Each wake-up is a complete, stateless run that ends in deep sleep:

1. **Power up.** Switch on the peripheral rail through a MOSFET.
2. **Battery.** Read the fuel gauge first. At or below the threshold (3.60 V by default) the node sends one alert and shuts down until reset, so the cell is not drained into damage.
3. **Time.** Load a trusted time from the DS3231, checking both date sanity and the oscillator-stop flag. If the RTC is absent, fall back to the ESP32's own clock, which keeps running through deep sleep. If neither is valid, sync over NTP. If that also fails, sleep and retry later instead of writing undated records.
4. **Storage.** Mount the SD card. If it fails, sleep and retry later.
5. **Day/night window.** Interpolate sunrise and sunset from a monthly table. At night the node sends a notice and sleeps straight through to sunrise, and it sends a good-morning notice when it wakes.
6. **Scheduled tasks.** A persistent boot counter acts as a modular clock: each task runs every *N* boots.
   - *Audio:* record a WAV clip into the archive, and also queue a copy for upload on upload boots.
   - *Load:* read the HX711 against a stored tare offset. The first boot only tares.
   - *Climate:* read the SHT45 at high precision, CRC-checked.
   - *Upload:* join WiFi, resync the RTC over NTP, push the queued files, then turn the radio off.
7. **Sleep.** Advance the counter, unmount the card, cut the rail and hold it off through deep sleep.

The boot counter and tare offset live in RTC memory, which survives deep sleep, and are mirrored to the SD card, which survives power loss.

## Data path

```
sensors ──► SD card (permanent archive) ──► SD transmit queue ──► Google Drive  (default)
                                                              └─► email          (optional)
```

- **Permanent archive:** every reading stays on the card, in `/LoadCell/data.csv`, `/SHT45/data.csv` and `/Audio/*.wav`.
- **Transmit queue:** rows and clips waiting to go out, in `/Transmit/`.
- **Google Drive:** each file is POSTed over HTTPS to a small Google Apps Script web app (`drive_upload.gs`). The script stores it under `Sentinel Node/csv/` and `Sentinel Node/audio/` in your Drive. Files are delivered one at a time, and each one leaves the queue only after the script confirms it.
- **Email (optional):** queued files are sent as attachments over SMTP with implicit TLS (for example Gmail on port 465 with an app password). Status alerts (night, wake-up, low battery) are emails too, and you can turn them off.

At most *N* clips go per cycle (10 by default). The rest wait for the next cycle.

## Getting started

Requires **ESP-IDF v5.5** (tested with v5.5.6).

```bash
git clone <this repo> && cd sentinel-node
cp secrets.defaults.example secrets.defaults   # gitignored: fill in WiFi, Drive, SMTP
idf.py set-target esp32s3
idf.py menuconfig        # optional: "Sentinel Node" menu for schedule, pins, upload method
idf.py build flash monitor
```

Secrets never belong in source files. They live in `secrets.defaults` or in your local `sdkconfig`, and both are gitignored. If you change `secrets.defaults` after the first build, delete `sdkconfig` and rebuild, or edit the values in `menuconfig`.

### Google Drive setup (about 5 minutes)

1. Open <https://script.google.com>, create a new project and paste in `drive_upload.gs`.
2. Set `TOKEN` in the script to a long random string, then put the same string in `CONFIG_SN_DRIVE_TOKEN`.
3. Choose **Deploy → New deployment → Web app**, with *Execute as: Me* and *Who has access: Anyone*. Authorize it when asked.
4. Copy the web app URL (it ends in `/exec`) into `CONFIG_SN_DRIVE_URL`.
5. Open the URL in a browser. It should answer `{"ok":true,...}`.

*Anyone* only means the node can call the URL without a Google sign-in. Files are written to your own Drive, and the script rejects any request without the right token. After you edit the script, redeploy it as a **new version** of the same deployment so the URL stays the same.

### Key settings (`menuconfig → Sentinel Node`)

| Setting | Default |
|---|---|
| Sleep between cycles | 30 s |
| Audio / load / climate / upload interval | every 1 / 2 / 30 / 360 boots |
| Audio clip length, gain | 10 s, ×5 |
| Retry delay after a clock or SD fault | 600 s |
| Low-battery cut-off | 3600 mV |
| Upload to Drive / email data / status emails | on / off / on |
| Night sleep | on |
| Time zone, NTP server | `IST-5:30`, `in.pool.ntp.org` |

The sunrise and sunset table in `src/scheduler.c` is set for the original deployment site. Replace it with values for your location.

## SD card layout

```
/LoadCell/data.csv        /LoadCell/offset.txt     /SHT45/data.csv
/Audio/YYYYMMDD_HHMMSS.wav
/Transmit/lc_tx.csv       /Transmit/sht_tx.csv     /Transmit/Audio/*.wav
/BootCount/count.txt      /BootCount/night_flag.txt
```

## Source layout

```
main/    CMakeLists.txt, Kconfig.projbuild   (ESP-IDF component glue only)
src/     all .c files
inc/     all .h files
legacy/  old Arduino headers, kept for reference, not built
```

To add a module, put `foo.c` in `src/` and `foo.h` in `inc/`, then `#include "foo.h"` where you need it. No CMake edits are needed.


| File | Role |
|---|---|
| `src/app_main.c` | Entry point: the wake → measure → sleep cycle |
| `main/Kconfig.projbuild` | All `menuconfig` options |
| `src/power.c` | Peripheral rail and deep sleep |
| `src/clock.c`, `ds3231.c` | Time source selection, RTC driver, NTP |
| `src/sht4x.c`, `max17043.c`, `i2c_bus.c` | I²C sensors |
| `src/hx711.c`, `loadcell.c` | Load cell ADC, tare and calibration |
| `src/audio.c` | I²S microphone and WAV writer |
| `src/storage.c` | SD card, CSV logs, persistent counters |
| `src/scheduler.c` | Day/night window |
| `src/net.c` | WiFi |
| `src/drive.c`, `drive_upload.gs` | Google Drive upload |
| `src/mailer.c` | Minimal SMTP client with attachments |
| `src/report.c` | Upload policy and status alerts |

## License

MIT, see [LICENSE](LICENSE).
