# Sony A7 II (`ILCE-7M2` `4.01`) Silent Shutter

Enabling true 14-bit electronic shutter on Sony A7 II (`ILCE-7M2`) firmware `4.01`.

Standalone on-camera Sony PlayMemories Camera Apps (PMCA) Android toggle app (`org.gianthard.a7iisilentshutter`) for **Sony Alpha A7 II (`ILCE-7M2`) firmware `4.01`**, enabling true shutterless electronic still capture (`6000 × 4000` Full-Frame / `3936 × 2624` APS-C) directly from the camera's `Application List` — with no computer, Wi-Fi, or Telnet required while shooting.

> **Compatibility & Safety Notice:**
> - **Supported hardware:** Sony Alpha A7 II (**`ILCE-7M2`**) running **firmware `4.01` ONLY**. Both the Android preflight check and the native patcher verify cryptographic SHA-256 firmware signatures before touching memory and refuse to run on any other camera or firmware version.
> - **Volatile RAM shutter patching:** Toggles `1. Silent Shutter`, `2. 14-Bit RAW`, and `3. Shutter Sound` patch at most `16` bytes (`7` sites) strictly in volatile `av-cam.bin` DRAM (`.text` / `.rodata`). Hidden shutter `Backup.bin` flags (`0x00030072`), system-sound volume IDs (`0x002b0022..0x002b0038`), calibration data, and flash partitions are never written — powering the camera off or removing the battery for `10 seconds` unconditionally restores 100% stock shutter firmware. (`4. System Sound` is a convenience shortcut for Sony's standard **`MENU -> Setup -> Audio signals`** preference `0x01070026`, keeping Sony's menu in sync.)
> - **Zero copyrighted Sony code:** This repository contains no Sony firmware or library binaries. Unofficial software; use at your own risk.

For full firmware disassembly addresses, IPC architecture, and why this implementation avoids the community a6000 overexposure bug, see [`ARCHITECTURE.md`](ARCHITECTURE.md).

---

## Features & Toggles

1. **`1. Silent Shutter` (`OFF` / `ON`)**
   - **`OFF` (`RAM: STOCK`):** Restores all 7 firmware DRAM sites to 100% stock bytes (normal Mechanical / EFCS shutter).
   - **`ON` (`RAM: SILENT 12-BIT` / `SILENT 14-BIT`):** Routes `SelectShutterType` (`0x4385bed8`) to Sony's native `ShutterType = 2` (Silent Electronic Shutter) with zero mechanical curtain actuation (`mech_curtain_mode = 0`) and linear electronic rolling-shutter exposure (`0x43896b14`).
2. **`2. 14-Bit RAW` (`OFF (12-bit)` / `ON (14-bit)`)**
   - **`OFF (12-bit)`:** Uses Sony's default `Liro` Silent Shooting 12-bit sensor readout (`ID 0x0b` Full-Frame / `0x35` APS-C, `BitsPerSample = 12`).
   - **`ON (14-bit)`:** Patches the 2-byte Silent Shooting 12-bit policy branch at `VA 0x43856152` (`0xd025 -> 0xbf00` `nop`), unlocking **14-bit `IMX157E` ADC readout (`ID 0x37` Full-Frame / `0x38` APS-C, `BitsPerSample = 14`)** when shooting **Single-Shot Uncompressed `.ARW`** while preserving Sony's automatic 12-bit fallback for Continuous Shooting and Compressed RAW.
   - Can be toggled live while `Silent Shutter` is `ON`, or pre-selected (`ON (ready)`) before turning `Silent Shutter` `ON`.
3. **`3. Shutter Sound` (`OFF (muted)` / `ON (sound)`)**
   - **`OFF (muted)`:** Patches `Stage_Raw::SendMsgSysSndPre` (`VA 0x438529cc`) and `Stage_Raw::SendMsgSysSndPost` (`VA 0x43852a4a`) to `movs r3, #0` (`0x2300`, keeping `VA 0x43852a76` at stock `0x2003`), suppressing electronic shutter beeps completely across **both** Single Shooting and Continuous Shooting.
   - **`ON (sound)`:** Sets `SendMsgSysSndPost` (`VA 0x43852a4a`) to `movs r3, #2` (`0x2302`) and patches its `Pin4` sound ID (`VA 0x43852a76`) from `0x2003` (`BEEP_ID_KASHA = 3`, which has default volume `0` in A7 II `Backup.bin`) to `0x2004` (`BEEP_ID_FORCUSLOCK = 4`, `/usr/share/avsystemsound/Dslr_Emnt_FocusLock.bin`, pre-pinned in `ObjSystemSound` RAM at stock volume `6`), playing an audible capture confirmation beep through the camera speaker on every captured frame while keeping zero mechanical curtain wear and zero `Backup.bin` writes.
   - **Camera menu note:** Sony's system **`Audio signals`** must be **`On`** for the speaker to play the capture confirmation sound — you can toggle it directly in Row 4 (`4. System Sound`) without leaving the app. Can be toggled live or pre-selected (`ON (ready)`); turning `Silent Shutter` `OFF` or pressing `Trash` restores all 7 `av-cam.bin` shutter sites to 100% stock RAM while preserving your `Audio signals` menu setting.
4. **`4. System Sound` (`OFF` / `ON`)**
   - Direct shortcut for Sony's built-in **`MENU -> Setup (⚙️) -> Audio signals`** setting (`AF` confirmation beep & `3. Shutter Sound` speaker output).
   - Calls Sony's native setting utilities (`/usr/bin/bk.elf` on `Backup.bin` ID `0x01070026`, `1 = On` / `2 = Off`, plus `/usr/bin/testcmd.elf --sync 0x83014b 0x12005004 1 0x103 <1|2>` on `ModelBeep`) with zero RAM patching of `libObj.so`. Because Sony's `ScalarDaemon` (`CameraSettingInheritance::restoreSettingValue`) restores its launch-time `Audio signals` snapshot when exiting any PMCA Android app (`SwitchA2D`), `Silent Shutter` automatically re-applies your chosen `On` or `Off` setting and flushes `Backup.bin` (`bk.elf s`) as soon as you exit into shooting mode — keeping Sony's `Setup -> Audio signals` menu in sync with immediate effect in both directions (no reboot needed).

### Does 14-Bit Improve Image Quality Over 12-Bit?

- **At base ISO (`ISO 100–250`) with heavy shadow recovery (`+3` to `+5 EV`):** **Yes (`~0.5–0.8 EV` cleaner deep shadows).** At `ISO 100`, 12-bit ADC step size (`~12.8 e-/ADU`) adds quantization noise comparable to the `IMX157E` sensor's analog read noise (`~3.5–4.5 e-`), whereas 14-bit (`~3.2 e-/ADU`) samples finer than the read-noise floor and reduces deep-shadow posterization. Because Sony Uncompressed `.ARW` files are `~48 MB` either way and 14-bit `ID 0x37` runs at the exact same `~140.2 ms` scan speed as 12-bit `ID 0x0b` on the A7 II, 14-bit has virtually zero downside when shooting Single-Shot Uncompressed RAW at low ISO.
- **At `ISO 400+` or normal exposures without extreme shadow pushing:** **No visible difference.** By `ISO 400`, analog PGA gain amplifies sensor read noise across multiple 12-bit ADUs, naturally dithering the 2 lowest bits. If you prefer smaller `~24 MB` **Compressed `.ARW`** files or shoot at `ISO 400+`, 12-bit loses nothing.

---

## Camera Controls (Non-Touchscreen EVF / Rear LCD)

| Physical Button / Dial | Action |
|---|---|
| **D-pad Up / Down** or **Control Wheel** | Move highlight between `1. Silent Shutter` and `2. 14-Bit RAW` |
| **Center (`OK`)**, **D-pad Left / Right**, or **Front / Rear Dial** | Toggle the highlighted setting |
| **Trash / Delete (`🗑`)** | Instant **Restore 100% Stock (`OFF`)** across all 4 RAM sites |
| **Shutter Half-Press (`S1`)** or **`MENU`** | Exit immediately into live camera shooting mode |

Every time the app opens (`onResume()`), it reads actual live `/dev/mem` bytes rather than trusting saved UI state, so the top-right `RAM:` badge and register telemetry line always show the true hardware state.

*(Tip: You can assign `Application List` to a Custom Button on the A7 II for fast access after powering on.)*

---

## Installation

### Option A — Wi-Fi ADB (via `OpenMemories:Tweak`)

1. Open **OpenMemories:Tweak** on your A7 II (`4.01`), enable Wi-Fi + **Enable ADB**, and note the camera IP address (e.g., `192.168.1.50` or `10.42.0.143`).
2. Install `SilentShutter.apk` using the verified installer script (checks `/system/build.prop` == ILCE-7M2 `4.01`, `/data` free space, and post-install APK SHA-256):
   ```bash
   A7II_HOST=<camera-ip> bash scripts/install_app.sh --apk SilentShutter.apk --install
   ```
   *(Or directly with Android platform-tools: `adb connect <camera-ip>:5555 && adb install -r SilentShutter.apk && adb disconnect <camera-ip>:5555`.)*
3. On the camera, launch **`MENU -> Application -> Application List -> Silent Shutter`**.

To uninstall cleanly over Wi-Fi ADB:
```bash
A7II_HOST=<camera-ip> bash scripts/install_app.sh --uninstall
```

### Option B — USB via `sony-pmca-re` (`pmca-console` / `pmca-gui`)

With the camera connected over USB in Mass Storage / MTP mode:
```bash
pmca-console install -f SilentShutter.apk
```

---

## Limitations

1. **Volatile across power-off / battery pull (intentional safety design):**
   Because zero bytes are written to `Backup.bin` (`0x00030072`), powering the camera completely `OFF` or removing the battery clears the RAM patch back to stock Mechanical / EFCS shutter. Re-open `Silent Shutter` from `Application List` to re-enable.
2. **Sony A7 II (`ILCE-7M2`) firmware `4.01` only:**
   Fails closed with zero memory writes on firmware `1.x`–`4.00` or any other Sony camera model.
3. **Electronic rolling-shutter scan speed (`~140.2 ms` active / `~146.4 ms` total):**
   The A7 II's front-illuminated `IMX157E` sensor scans `4000` active rows (`4177` total lines) at `35.0556 µs/row` (`~1/7 s`) in both 12-bit (`0x0b`) and 14-bit (`0x37`) modes:
   - **Motion skew:** Fast-moving subjects or rapid camera panning will show diagonal rolling-shutter distortion ("jello"). Best suited for static or moderately moving subjects, quiet events, portraits, macro, museums/theaters, and tripod work.
   - **Flickering artificial lights (`50/60 Hz` AC & PWM LEDs):** Shutter speeds faster than `1/100 s`–`1/120 s` under mains-flickering or PWM LED lighting can show horizontal brightness bands. Prefer `1/60 s` or `1/120 s` (`60 Hz` mains) / `1/50 s` or `1/100 s` (`50 Hz` mains) under flickering indoor lamps.
4. **No flash synchronization while Silent Shutter is `ON`:**
   A `~140 ms` rolling electronic scan has no simultaneous full-frame open window for a strobe pulse. Toggle `Silent Shutter` `OFF` (or press `Trash`) before using flash.
5. **14-Bit mode scope (matches stock Sony rules):**
   To capture 14-bit `.ARW` files (`BitsPerSample = 14`), set **`Quality = RAW` (or `RAW & JPEG`)**, **`RAW File Type = Uncompressed`**, **`Drive Mode = Single Shooting`** (or Self-Timer, non-Bulb), and **`Long Exposure NR = Off`**. Continuous Shooting (Lo/Mid/Hi), Compressed RAW, Bulb, and Long Exposure NR automatically use 12-bit (`ID 0x0b` / `0x35`).
6. **No stock shooting-screen "Silent" OSD icon:**
   Because persistent `Backup.bin` flag `H[0x86]` stays `0x00`, Sony's live-view HUD does not show a Silent icon. Open `Silent Shutter` at any time to check the live `RAM:` badge.

---

## Verifying 12-Bit vs 14-Bit `.ARW` Captures

Use the included zero-dependency Python script to inspect any Uncompressed `.ARW` file and verify whether its raw Bayer strip contains genuine 14-bit ADC samples (`BitsPerSample = 14`, uniform 2-LSB `mod 4` activity) or shifted 12-bit samples (`adc12 << 2`):

```bash
python3 scripts/verify_arw.py _DSC0001.ARW
```

---

## Reproducible Offline Build from Source

Building from source requires Linux with `clang`, `ld.lld`, `llvm-mc`, `llvm-readelf`, `qemu-arm-static`, `debugfs` (`e2fsprogs`), `python3`, Java 21 (`javac`/`java`/`keytool`), and the following external inputs (verified by SHA-256 at build start; never committed to Git):

| Environment Variable | Description | Expected SHA-256 |
|---|---|---|
| `ANDROID_SDK_ROOT` | Android SDK with `platforms/android-36` & `build-tools/36.0.0` | Verified against [`sdk.sha256`](sdk.sha256) |
| `A7II_WHEEZY_DEB` | Debian Wheezy `libc6-dev` (`armel`) `.deb` headers/CRT | `52b2b47e331577f1751e21413f4021224458747ba667500196ba35445066e090` |
| `A7II_ROOTFS_IMG` | Unpacked ILCE-7M2 `4.01` Linux rootfs `image.bin` (`fwtool.py`) | `d928577f6c286946efc8f12c7c0cc07fabdfa2d7f9a82f476c9c93d08b7bff60` |
| `A7II_ANDROID_IMG` | Unpacked ILCE-7M2 `4.01` Android `/system` `image.bin` (`fwtool.py`) | `f562b3b5589edd110d553ff2db7dee6377115f672aae6b42bf85547f1c7f81f9` |
| `A7II_AV_CAM_BIN` | Unpacked ILCE-7M2 `4.01` `av-cam.bin` (`fwtool.py`) | `412658c5c3affe7bb6fe0e0002dee0724fb47237917c729f9051eccac26153a4` |
| `SILENTSHUTTER_SIGN_DIR` | Directory containing `local.p12` & `pass` (or pass `--ephemeral-key`) | User/release PKCS#12 key |

Run the full offline build and verification suite (Cortex-A9 QEMU firmware proof, host ASan/UBSan tests, double-built ARMv7 Linux & Android Bionic QEMU tests, JVM controller tests, and signed `build/SilentShutter.apk`):

```bash
# Official release build with your persistent signing key:
./build.sh

# Or standalone contributor verification build with a temporary generated signing key:
./build.sh --ephemeral-key
```
