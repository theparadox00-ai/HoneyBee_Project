# Changes from the Arduino firmware

This is a native ESP-IDF port of the original Arduino sketch. The behaviour and SD card layout are the same, so existing cards keep their boot count and tare offset. The changes:

**Build and security**
- Standard ESP-IDF project layout that builds with `idf.py build`. No Arduino libraries: the SHT45, DS3231, MAX17043, HX711 and SMTP code is small and self-contained.
- No credentials in source. WiFi, SMTP and Drive secrets come from `menuconfig` or a gitignored `secrets.defaults`. **The old repository's committed WiFi and Gmail app passwords should be revoked.**

**New**
- Google Drive upload through an Apps Script web app, with per-file confirmation. Email delivery of data is now optional, and the status emails stay.
- The DS3231 oscillator-stop flag is checked, so a clock that lost power is resynced even if its date looks plausible.
- If the DS3231 is missing, the ESP32's own clock (kept through deep sleep) or NTP is used instead of zero timestamps.
- The peripheral power MOSFET is held off during deep sleep.
- WAV headers are written with the real recorded length, and the I²S buffer is larger (~0.5 s) to ride out slow SD writes.

**Fixes**
- An invalid clock or a failed SD mount now sleeps for `SN_RETRY_SLEEP_SEC` and retries, instead of sleeping forever with no wake timer.
- A microphone that fails to start, or stops delivering data, no longer hangs the recording loop.
- Upload sends at most N WAVs and now deletes only the ones it delivered. The old code deleted every queued WAV, including unsent ones.
- Night sleep now also unmounts the SD card and cuts peripheral power before sleeping.
- A failed HX711 read is no longer logged as 0 g.
- Task intervals are no longer all 1. The defaults (2 / 30 / 360 boots) match the field deployment, and you can change them in `menuconfig`.
- The tare now waits *before* sampling the empty platform.
- The battery is checked before any WiFi time sync, so a flat cell is not loaded further.
