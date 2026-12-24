# Technical Architecture & Firmware Root-Cause Analysis

Target: **Sony Alpha A7 II (`ILCE-7M2`), firmware `4.01`**
Package: `org.gianthard.a7iisilentshutter`
Main camera firmware binary: `av-cam.bin` (`LOAD VA = 0x43541000`, `PA = 0x83541000`, SHA-256 `412658c5c3affe7bb6fe0e0002dee0724fb47237917c729f9051eccac26153a4`).

---

## 1. Why Silent Shutter Works on the Sony A7 II (`4.01`)

### 1.1 Dormant Shared `Liro` Silent Shooting Pipeline in `av-cam.bin`

Sony built the A7 II's main camera process (`av-cam.bin`) from the shared **`Liro`** still-capture architecture used across the A7S, A7R II, and A7S II. Disassembly of `av-cam.bin` `4.01` shows that the complete `ShutterType == 2` (Silent Electronic Shutter) execution pipeline is compiled and linked into the A7 II firmware:

1. **`SelectShutterType` (`VA 0x4385bed8`):**
   Determines the active shutter mode for each still capture (`0` = Mechanical / EFCS, `2` = Silent Electronic Shutter) by indexing a 2-entry `uint32_t` `.rodata` table at **`VA 0x43c1c264`** (`{ 0x00000000, 0x00000002 }`). On stock A7 II firmware, the Silent Shooting menu item (`Backup.bin` ID `0x00030072`, RAM shadow `H @ 0x43f23a8c`, byte `H[0x86]`) is hidden and `0x00`, so `SelectShutterType` indexes `table[0] == 0`.
2. **Mechanical Curtain Suppression (`VA 0x4385854c`):**
   Checks `ShutterType` (`[r4, #0x7a0]`): when `ShutterType == 2`, sets `mech_curtain_mode = 0` (`[r4, #0x4c60] = 0`) instead of `3` (EFCS) or mechanical first/second curtain, so **zero mechanical shutter curtain coils are energized** during capture.
3. **Why Stock Firmware Rejected `ShutterType == 2` (`VA 0x438561b4`):**
   In the still-imager mode selector `0x438561b4`, Sony left placeholder mode IDs in the `ShutterType == 2` branch:
   - **`VA 0x438561d8`:** `0x204e` (`movs r0, #0x4e`) for Full-Frame (`crop == 0`)
   - **`VA 0x43856202`:** `0x204f` (`movs r0, #0x4f`) for APS-C (`crop == 1`)

   Checking `C_ImagerCtrl_IMX157::IsSupported` (`VA 0x4370544c`) confirms that `IMX157E` on the A7 II does **not** implement IDs `0x4e` or `0x4f` (which belonged to newer BSI/high-speed sensors), whereas it **does** natively support the standard full-resolution still modes:
   - Full-Frame `6048 × 4024` (`6000 × 4000` cropped): **`0x0b` (12-bit, `DFE mode 22`)** and **`0x37` (14-bit, `DFE mode 43`)**
   - APS-C `3936 × 2624`: **`0x35` (12-bit)** and **`0x38` (14-bit)**

   Replacing those two 16-bit immediates (`0x204e -> 0x200b` at `0x438561d8` and `0x204f -> 0x2035` at `0x43856202`) and flipping `SelectShutterType`'s `.rodata` entry `table[0]` (`0x43c1c264`: `0 -> 2`) activates the entire native `ShutterType = 2` still pipeline cleanly.

---

### 1.2 Why This Implementation Does NOT Have the a6000 Brightness / Overexposure Bug

[Earlier community experiments on the Sony a6000](https://github.com/nicolvus/a6000-fw-decomp) attempted to silence the shutter by blocking mechanical curtain actuation at a low level while leaving `ShutterType != 2`, resulting in severely overexposed images whose brightness failed to scale with faster shutter speeds (`1/1000 s` stayed as bright as `~1/8 s`).

Disassembling the A7 II exposure controller (`0x4389896c..0x43898990` and `0x438998dc..0x4389993c`) reveals the exact hardware reason:

- **When `ShutterType != 2` (`0x4389897e`):**
  Firmware sets `SVR = 0` and starts electronic row reset (EFCS), **relying on the physical mechanical second curtain to cover the sensor and terminate light integration**. If the mechanical curtain never closes, every pixel integrates light until its row is read out up to `~146 ms` later!
- **When `ShutterType == 2` (`0x43898974`):**
  Firmware branches into Sony's dedicated **electronic rolling-shutter exposure solver (`VA 0x43896b14`)** and `C_ImagerCtrl_IMX157::SetExposure` (`VA 0x43705adc`):
  - Sets `ShutMode = 0` (`IMX157E` electronic rolling reset + rolling readout: `page 0x00 reg 0x08 = 0x0c`, `page 0x01 reg 0x80 = 0x80`).
  - Disables EFCS mechanical-curtain shading compensation (`[0x43f8c968 + 0x60] = 0`).
  - Computes exact electronic integration row count from `1893 / 54 MHz = 35.0556 µs/line` (`8974` in `1/256 µs` units across `4177` vertical lines):

  | Shutter Speed | APEX `Tv` | Integration Lines | Integration Time | `SPL` (`4177 - lines`) | `SVR` |
  |---|---:|---:|---:|---:|---:|
  | `1/60 s` | `0x15eb` | `471` | `16.51 ms` | `3706` | `0` |
  | `1/250 s` | `0x17f7` | `114` | `4.00 ms` | `4063` | `0` |
  | `1/1000 s` | `0x19f7` | `28` | `0.98 ms` | `4149` | `0` |
  | `1/4000 s` | `0x1bf7` | `7` | `0.25 ms` | `4170` | `0` |
  | `1.0 s` | `0x1000` | `28,526` | `1000.00 ms` | `12` | `5` |

- **Verified on Physical ILCE-7M2 Hardware:**
  Live Uncompressed `.ARW` captures at `f/1.7`, `ISO 800` across `1/60 s`, `1/250 s`, and `1/1000 s` measured black-subtracted RGGB scaling of **`3.836×`** (`1/60 -> 1/250`, within `1.8%` of Sony's power-of-2 APEX `1/64 : 1/250 = 3.906×`) and **`3.778×`** (`1/250 -> 1/1000`), with `< 1.8%` top/middle/bottom row-band spread across all `4024` sensor rows.

---

### 1.3 Why Toggle 2 (`VA 0x43856152`) Unlocks True 14-Bit Silent RAW

In Sony's `Liro` mode-promotion function **`VA 0x438560f0`** (called at `0x438576f8` immediately after `0x438561b4`):

1. `0x438561b4` initially assigns **12-bit** `ID 0x0b` (`0x35` APS-C).
2. `0x438560f0` checks whether **Single-Shot Uncompressed RAW** is active (`[G + 0x34] == 1`, single-shot drive `[r4, #0x1e8] == 0`, non-Bulb, Long Exposure NR Off). When eligible, it upgrades:
   - Full-Frame `0x0b -> 0x37` (`DFE mode 43`, 14-bit)
   - APS-C `0x35 -> 0x38` (14-bit)
   - Sets `[r4, #0x794] = 1`, which causes `.ARW` TIFF tag builder `0x438e1216` to write `BitsPerSample = 14` (`0x0e`) instead of `12` (`0x0c`, `adc12 << 2`).
3. However, at **`VA 0x4385614c..0x43856152`**, Sony's shared `Liro` policy gate checks:
   ```asm
   0x4385614c: ldr.w r3, [r4, #0x7a0]  ; r3 = ShutterType (from SelectShutterType)
   0x43856150: cmp   r3, #2            ; ShutterType == 2 (Silent)?
   0x43856152: beq   0x438561a0        ; 0xd025: skip 14-bit upgrade in Silent mode!
   ```
   (On bodies like the A7R II, Silent Shooting had to drop to a faster 12-bit sensor column to lower rolling shutter; however, inspecting `C_ImagerCtrl_IMX157` at `0x437053cc`, `col_map @ 0x43cfe577`, and timing table `0x43c0f532..0x43c0f546` proves that on the A7 II's `IMX157E`, **12-bit `ID 0x0b` (`idx = 0`) and 14-bit `ID 0x37` (`idx = 1`) use the exact same sensor column `col = 0` and exact same `1893 × 4177` timing (`35.0556 µs/row`)**!)
4. Patching the single 2-byte Thumb instruction at **`VA 0x43856152` (`PA 0x83856152`)** from `0xd025` (`beq 0x438561a0`) to **`0xbf00` (`nop`)** allows Single-Shot Uncompressed Silent RAW to upgrade cleanly to **14-bit `ID 0x37` / `0x38`**, while all subsequent checks in `0x438560f0` still keep **12-bit `ID 0x0b` / `0x35`** automatically for Continuous Shooting, Compressed RAW, Bulb, and Long Exposure NR.

---

### 1.4 Proof of Zero NVRAM (`Backup.bin`) Persistence

Auditing `av-cam.bin`'s Backup ID/pointer tables (`0x4409c4cc` IDs / `0x4409c728` RAM pointers, entry `14`) proves that `0x43f23a8c` (`H`, containing `H[0x7a]` and `H[0x86]`) is the live RAM shadow for **`Backup.bin` ID `0x00030072`**, which `0x437da2c6` flushes to persistent NAND NVRAM via `Backup_write` (`0x435649b4`).

To eliminate any risk of persistent NVRAM modification, `Silent Shutter` **never writes to `H`** (and verifies `H[0x7a] == 0x00 && H[0x86] == 0x00` read-only before and after every operation). All 4 patched addresses lie strictly inside `av-cam.bin` `.text` and `.rodata` (`[0x43541000, 0x43d00000)`), verified completely disjoint from every `Backup.bin` shadow pointer (`>= 0x43e00000`):

| # | Physical Address (`PA`) | Virtual Address (`VA`) | Section & Width | Stock Value | `SILENT12` | `SILENT14` |
|---:|---|---|---|---|---|---|
| 1 | `0x83856152` | `0x43856152` | `.text` `u16` | `0xd025` (`beq`) | `0xd025` (`beq`) | `0xbf00` (`nop`) |
| 2 | `0x838561d8` | `0x438561d8` | `.text` `u16` | `0x204e` (`#0x4e`) | `0x200b` (`#0x0b`) | `0x200b` (`#0x0b`) |
| 3 | `0x83856202` | `0x43856202` | `.text` `u16` | `0x204f` (`#0x4f`) | `0x2035` (`#0x35`) | `0x2035` (`#0x35`) |
| 4 | `0x83c1c264` | `0x43c1c264` | `.rodata` `u32` | `0x00000000` | `0x00000002` | `0x00000002` |

---

## 2. On-Camera Standalone App Implementation

### 2.1 Escaping the Unprivileged `/android` Chroot via `bootin.elf` (`0x94020A`)

On the Sony A7 II, PMCA apps execute inside an `/android` chroot (`s_start_android.sh:68`) under an unprivileged Android app UID (`u0_a*`) with zero access to `/dev/mem`.

Disassembly of `/usr/bin/bootin.elf` (started as native Linux `UID 0` `root` by `/sbin/init` prior to `s_start_android.sh`) at `0x9b78..0x9d5c` shows:
- `bootin.elf` listens on Sony OSAL UIPC message queue **`0x0094020A`** (`osal_rcv_msg_tmo`).
- When a message arrives with 32-bit header tag **`0x00940005`** (`0x9c00`), `bootin.elf` copies `(char *)msg + 4` into a **`256`-byte stack buffer** (`memset(buf, 0, 0x100); strncpy(buf, msg + 4, 0x100)` at `0x9c18..0x9c2a`) and executes **`system(buf)`** synchronously as native Linux `root` outside the `/android` chroot, then calls `osal_free_msg(0x0094020A, msg)`.

To make this bridge injection-proof and buffer-safe:
1. **`Preflight.java`** first verifies `/system/build.prop` (`1,408` B, SHA-256 `bb3f9c42...`), `/system/lib/libosal_uipc.so` (`29,872` B, SHA-256 `9e208948...`), and `libsilentctl.so` size/SHA-256 before loading JNI.
2. **`native/silentjni.c` (`libsilentjni.so`)** never accepts string arguments from Java. It accepts only `(int op, long nonce)` where `op` is strictly whitelisted to `{0="status", 1="off", 2="on12", 3="on14"}` and `nonce != 0` is formatted in C as 16 hex digits `[0-9a-f]`, producing a `132..135`-byte command (`< 240`-byte guard, well inside `bootin.elf`'s `255`-byte NUL-terminated ceiling):
   ```text
   /android/data/lib/org.gianthard.a7iisilentshutter/lib/libsilentctl.so <op> /android/mnt/obb/a7iisilentshutter.status <16-hex-nonce>
   ```
   *(Note: `/android/data/lib/<pkg>/lib/...` is used rather than `/android/data/data/<pkg>/lib/...` because `installd` makes the latter an absolute chroot symlink `-> /data/lib/<pkg>/lib` that does not resolve from outer Linux `/`.)*
3. **Pure-RAM `tmpfs` Status Return (`/android/mnt/obb/a7iisilentshutter.status`):**
   In Android `init.rc:71`, `/mnt/obb` is mounted as a pure-RAM `tmpfs` with `mode=0755,uid=0,gid=1000` (and `/` is remounted `ro` at `init.rc:136`). Because `/mnt/obb` is `0755` owned by `root`, **only `UID 0` (`libsilentctl.so`) can create or rename files there** (preventing any unprivileged symlink or spoofing race), while our Android app (`MainActivity.java`) has `+rx` permission to read `/mnt/obb/a7iisilentshutter.status` (`0644`) with **zero Android permissions** and **zero NAND/VFAT flash writes**.

### 2.2 `/dev/mem` Caching, SHA-256 Guards & ARMv7 16 KiB VIPT SMP Cache Coherency

In `native/silentctl.c` (`libsilentctl.so`, compiled with `_FILE_OFFSET_BITS=64` against the camera's `GLIBC_2.4` ABI):
1. **Cached DRAM Mapping (`!O_SYNC`):** Opens `/dev/mem` `O_RDONLY` (`status`) or `O_RDWR` without `O_SYNC` (`off`, `on12`, `on14`) so the kernel's `phys_mem_access_prot` (`0x40048080` in `vmlinux.bin`) preserves Normal Write-Back Cached page attributes matching `av-cam`'s linear kernel mapping.
2. **4 Invariant SHA-256 Guard Windows:** Reads and verifies SHA-256 digests of `PA 0x83541000` (`64` B `ORIL` header), `PA 0x8385bed0` (`64` B `SelectShutterType`), `PA 0x83856140` (`224` B `.text` window covering all three `.text` patch offsets `+0x12`, `+0x98`, `+0xc2`), and `PA 0x83c1c260` (`16` B `.rodata` table) before any write and again after every write.
3. **16 KiB VIPT Cache Color Alignment & Per-CPU Flush:** All three `.text` patch sites reside on a single `4096`-byte physical page `PA 0x83856000` (`VA 0x43856000`, 16 KiB VIPT cache color `0x2000`). `flush_text_icache()` reserves a `32 KiB` anonymous arena, maps `PA 0x83856000` (`PROT_READ`, `MAP_SHARED | MAP_FIXED`) at an address `uaddr` satisfying `(uaddr & 0x3fff) == 0x2000`, binds sequentially to every online CPU core (`0..3`) via `sched_setaffinity` (breaking out of any caller `taskset` mask), executes `__ARM_NR_cacheflush` (`syscall 0x0f0002` -> `v7_coherent_user_range @ 0x40049b04`), and restores the caller's CPU affinity.
4. **Safe Transition Ordering & Rollback:**
   - `on12` / `on14`: writes `.text` (`0x83856152`, `0x838561d8`, `0x83856202`) $\rightarrow$ flushes SMP D/I-cache $\rightarrow$ writes `.rodata` (`0x83c1c264 = 2`) $\rightarrow$ post-verifies all 4 windows (rolling back all 4 sites to `STOCK` on any intermediate error).
   - `off`: writes `.rodata` (`0x83c1c264 = 0`) **first** $\rightarrow$ restores `.text` (`0xd025`, `0x204e`, `0x204f`) $\rightarrow$ flushes SMP D/I-cache $\rightarrow$ post-verifies `100% STOCK`.
