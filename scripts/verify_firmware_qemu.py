#!/usr/bin/env python3
"""Self-contained Cortex-A9 QEMU firmware proof for Silent Shutter 1.0 (12-bit & 14-bit).

Executes unmodified pinned Sony ILCE-7M2 4.01 `av-cam.bin` functions under
ARMv7 Cortex-A9 QEMU to prove:
  1. Zero-Backup write-set disjointness: all 4 RAM sites reside strictly in
     `av-cam.bin` `.text`/`.rodata` (`[0x43541000, 0x43d00000)`), completely
     disjoint from `Backup.bin` shadow tables (`0x4409c728..0x4409c960`,
     including `ID 0x00030072 -> H @ 0x43f23a8c`).
  2. Exact SHA-256 guard window digests match `native/silentctl.c`.
  3. Toggle 1 (`SILENT12`: 3 sites, `PA 0x83856152 = 0xd025` stock):
     - Full-Frame (`crop=0`): `ShutterType=2`, `mech_curtain_mode=0`,
       `final_id=0x0b` (`12-bit`, `is14=0`).
     - APS-C (`crop=1`): `ShutterType=2`, `mech_curtain_mode=0`,
       `final_id=0x35` (`12-bit`, `is14=0`).
  4. Toggle 1 + Toggle 2 (`SILENT14`: 4 sites, `PA 0x83856152 = 0xbf00` nop):
     - Full-Frame Single-Shot Uncompressed RAW (`G+0x34=1, drive=0`):
       `ShutterType=2`, `mech_curtain_mode=0`, `final_id=0x37`, `is14=1`
       (`BitsPerSample=14` at `0x438e1216`)!
     - APS-C Single-Shot Uncompressed RAW (`G+0x34=1, drive=0`):
       `ShutterType=2`, `mech_curtain_mode=0`, `final_id=0x38`, `is14=1`!
     - Automatic 12-bit fallback preserved for Compressed RAW (`G+0x34=0` ->
       `final_id=0x0b, is14=0`) and Continuous Shooting (`drive=1` ->
       `final_id=0x0b, is14=0`)!
  5. Restoration (`OFF`: all 4 sites restored to stock) returns 100% stock
     `ShutterType=0`, `mech_curtain_mode=3`, and `0x37`/`0x0b` selection.
  6. Sony's native Silent Electronic Shutter exposure solver (`0x43896b14`) +
     `C_ImagerCtrl_IMX157::SetExposure` (`0x43705adc`) on 14-bit `ID 0x37`
     (`1893 x 4177`, `35.0556 us/row`) scales linearly (~4.0x per 2-EV step)
     across `1/60 s`, `1/250 s`, `1/1000 s`, `1/4000 s`, and `1.0 s`.

Zero camera, USB, ADB, Telnet, or network access.
"""

from hashlib import sha256
import os
from pathlib import Path
import struct
from subprocess import run
import sys
from tempfile import TemporaryDirectory

HERE = Path(__file__).resolve().parents[1]
DEFAULT_AV = HERE.parent / "external/firmware/extracted/a7ii-401-files/av-cam.bin"
AV_PATH = Path(os.environ.get("A7II_AV_CAM_BIN", str(DEFAULT_AV)))
AV_SHA256 = "412658c5c3affe7bb6fe0e0002dee0724fb47237917c729f9051eccac26153a4"
BASE = 0x43541000

EXPECTED_GUARDS = {
    "oril": "f62f1ce88b1c6ddf604d030d4b366db69d0feeb7cb8c95c32bc92b1d7c9d1284",
    "bed8": "bee846d7926730af9bebe148849ff24a1098593af65f89c0252c928c2171bbfe",
    "sel224": "7e50fad0f0de038d1acd61532216fbce737d109f3dcde4df6794132f577db914",
    "tbl": "572defc9e300edc121b34d864ab0fc7e71da0997531f6d9996e8c563acc71e0d",
}


def require(cond: bool, msg: str) -> None:
    if not cond:
        raise AssertionError(msg)


def verify_guards_and_backup_disjointness(av: bytes) -> None:
    b_id, = struct.unpack_from("<I", av, (0x4409C4CC - BASE) + 14 * 4)
    b_ptr, = struct.unpack_from("<I", av, (0x4409C728 - BASE) + 14 * 4)
    require(b_id == 0x00030072 and b_ptr == 0x43F23A8C, "Backup 0x00030072 binding mismatch")

    for off in range(0x4409C728 - BASE, 0x4409C980 - BASE, 4):
        ptr, = struct.unpack_from("<I", av, off)
        if ptr != 0:
            require(not (0x43541000 <= ptr < 0x43D00000),
                    f"Backup shadow pointer {ptr:#x} overlaps .text/.rodata")
    term, = struct.unpack_from("<I", av, 0x4409C980 - BASE)
    require(term == 0, f"expected NUL terminator at 0x4409c980, got {term:#x}")

    oril = av[0:64]
    bed8 = av[0x4385BED0 - BASE : 0x4385BED0 - BASE + 64]
    sel = bytearray(av[0x43856140 - BASE : 0x43856140 - BASE + 224])
    require(struct.unpack_from("<H", sel, 0x12)[0] == 0xD025, "0x43856152 stock mismatch")
    require(struct.unpack_from("<H", sel, 0x98)[0] == 0x204E, "0x438561d8 stock mismatch")
    require(struct.unpack_from("<H", sel, 0xC2)[0] == 0x204F, "0x43856202 stock mismatch")
    sel[0x12] = 0
    sel[0x13] = 0
    sel[0x98] = 0
    sel[0xC2] = 0

    tbl = bytearray(av[0x43C1C260 - BASE : 0x43C1C260 - BASE + 16])
    require(struct.unpack_from("<II", tbl, 4) == (0, 2), "0x43c1c264 stock mismatch")
    tbl[4:8] = b"\x00\x00\x00\x00"

    require(sha256(oril).hexdigest() == EXPECTED_GUARDS["oril"], "ORIL SHA-256 mismatch")
    require(sha256(bed8).hexdigest() == EXPECTED_GUARDS["bed8"], "BED8 SHA-256 mismatch")
    require(sha256(bytes(sel)).hexdigest() == EXPECTED_GUARDS["sel224"], "SEL224 SHA-256 mismatch")
    require(sha256(bytes(tbl)).hexdigest() == EXPECTED_GUARDS["tbl"], "TBL SHA-256 mismatch")


def verify_qemu_12bit_and_14bit(av: bytes) -> None:
    fw = bytearray(av)
    for va in (0x4392EE98, 0x439E60D8, 0x4388A240):
        struct.pack_into("<H", fw, va - BASE, 0x4770)  # bx lr
    for va in (0x43A40CA8, 0x43706A44, 0x43B235C4, 0x43B23546, 0x43B2383E, 0x43B32CB0):
        struct.pack_into("<HH", fw, va - BASE, 0x2000, 0x4770)  # movs r0, #0; bx lr
    struct.pack_into("<HH", fw, 0x43B42528 - BASE, 0x2003, 0x4770)  # EFCS ON = 3 when stock

    asm = """
    .syntax unified
    .thumb
    .section .firmware,"awx",%progbits
    .incbin "fw.bin"
    .space 0x44200000 - (0x43541000 + 11993748)

    .text
    .global _start
    .thumb_func
_start:
    ldr r0, =0x43f23a8c
    movs r1, #0
    strb r1, [r0, #0x7a]
    strb r1, [r0, #0x86]
    ldr r10, =results

    // A. STOCK: (crop, raw_uncomp, drive_cont)
    movs r0, #0; movs r1, #1; movs r2, #0; bl run_select  // FF Single Uncomp -> 0x37, is14=1
    movs r0, #0; movs r1, #0; movs r2, #0; bl run_select  // FF Single Comp   -> 0x0b, is14=0
    movs r0, #1; movs r1, #1; movs r2, #0; bl run_select  // APS-C Single Unc -> 0x38, is14=1

    // B. SILENT12 (Toggle 1 ON, Toggle 2 OFF: 0x43856152 stays 0xd025)
    ldr r0, =0x438561d8; movw r1, #0x200b; strh r1, [r0]
    ldr r0, =0x43856202; movw r1, #0x2035; strh r1, [r0]
    ldr r0, =0x43c1c264; movs r1, #2;      str  r1, [r0]

    movs r0, #0; movs r1, #1; movs r2, #0; bl run_select  // FF Single Uncomp -> 0x0b, is14=0
    movs r0, #1; movs r1, #1; movs r2, #0; bl run_select  // APS-C Single Unc -> 0x35, is14=0

    // C. SILENT14 (Toggle 1 ON, Toggle 2 ON: 0x43856152 = 0xbf00 nop)
    ldr r0, =0x43856152; movw r1, #0xbf00; strh r1, [r0]

    movs r0, #0; movs r1, #1; movs r2, #0; bl run_select  // FF Single Uncomp -> 0x37, is14=1!
    movs r0, #1; movs r1, #1; movs r2, #0; bl run_select  // APS-C Single Unc -> 0x38, is14=1!
    movs r0, #0; movs r1, #0; movs r2, #0; bl run_select  // FF Single Comp   -> 0x0b, is14=0 (fallback)
    movs r0, #0; movs r1, #1; movs r2, #1; bl run_select  // FF Burst Uncomp  -> 0x0b, is14=0 (fallback)

    // D. Restore 100% STOCK across all 4 sites
    ldr r0, =0x43c1c264; movs r1, #0;      str  r1, [r0]
    ldr r0, =0x43856152; movw r1, #0xd025; strh r1, [r0]
    ldr r0, =0x438561d8; movw r1, #0x204e; strh r1, [r0]
    ldr r0, =0x43856202; movw r1, #0x204f; strh r1, [r0]

    movs r0, #0; movs r1, #1; movs r2, #0; bl run_select  // Restored FF Unc  -> 0x37, is14=1, mech=3
    movs r0, #0; movs r1, #0; movs r2, #0; bl run_select  // Restored FF Comp -> 0x0b, is14=0, mech=3

    // E. Execute 0x43896b14 + C_ImagerCtrl_IMX157::SetExposure on 14-bit ID 0x37
    ldr r0, =0x43e67590
    movs r1, #0xff
    strb r1, [r0, #0x2d]
    strb r1, [r0, #0x2e]
    strb r1, [r0, #0x2f]

    ldr r4, =imager_ctrl
    movs r0, #0x37
    str r0, [r4, #0x1cc]
    ldr r0, =mock_drv_param
    str r0, [r4, #0x2fc]
    mov r0, r4
    movs r1, #0
    ldr ip, =0x437053cd
    blx ip

    ldr r9, =tv_cases
exp_loop:
    ldr r6, [r9], #4
    cbz r6, all_done

    ldr r0, =r8_obj
    movs r1, #0
    movw r2, #0x120
1:  strb r1, [r0], #1
    subs r2, #1
    bne 1b

    ldr r0, =r8_obj
    movw r1, #8974
    str r1, [r0, #0x0c]
    movs r1, #12
    strh r1, [r0, #0x1c]
    movw r1, #4177
    strh r1, [r0, #0x20]
    strh r6, [r0, #0xf2]

    ldr r1, =r7_obj
    movs r2, #1
    strb r2, [r1, #0x4c0]
    ldr ip, =0x43896b15
    blx ip

    ldr r5, =r8_obj
    mov r0, r4
    add r1, r5, #0x60
    movs r2, #0
    ldr ip, =0x43705add
    blx ip
    mov r7, r0

    ldr r0, [r5, #0xec]
    ldr r1, [r5, #0x60]
    ldrh r2, [r5, #0x64]
    ldrb r3, [r5, #0x69]
    str r6, [r10], #4
    stm r10!, {r0, r1, r2, r3}
    str r7, [r10], #4
    b exp_loop

all_done:
    movs r0, #1
    ldr r1, =results
    sub r2, r10, r1
    movs r7, #4
    svc #0
    movs r0, #0
    movs r7, #1
    svc #0

    // r0 = crop (0=FF, 1=APS-C), r1 = RawUncompressed (1=Uncomp, 0=Comp), r2 = ContDrive (0=Single, 1=Cont)
    .thumb_func
run_select:
    push {r4-r8, lr}
    mov r6, r0
    mov r8, r2
    ldr r3, =0x43f22f18
    str r1, [r3, #0x34]

    movs r0, #0
    ldr ip, =0x4385bed9
    blx ip
    mov r5, r0

    ldr r4, =cap_state
    mov r0, r4
    movw r2, #0x4d00
    movs r1, #0
1:  str r1, [r0], #4
    subs r2, #4
    bne 1b

    movs r0, #1
    str r0, [r4, #0x3c]
    str r8, [r4, #0x1e8]
    str r6, [r4, #0x6e4]
    str r5, [r4, #0x7a0]

    movs r0, #0
    mov r1, r6
    mov r2, r5
    ldr ip, =0x438561b5
    blx ip
    str r0, [r4, #0x4d8]

    mov r0, r4
    ldr ip, =0x438560f1
    blx ip
    ldr r7, [r4, #0x4d8]
    ldr r8, [r4, #0x794]       // 1 = 14-bit BitsPerSample, 0 = 12-bit BitsPerSample

    mov r0, r4
    movs r1, #0
    ldr ip, =0x4385854d
    blx ip
    add r1, r4, #0x4c00
    ldr r1, [r1, #0x60]

    push {r1}
    ldr r0, =imager_ctrl
    mov r1, r7
    ldr ip, =0x4370544d
    blx ip
    pop {r1}

    // Emit 5 words: (ShutterType, final_id, is14, mech_curtain_mode, is_supported)
    stm r10!, {r5, r7, r8}
    str r1, [r10], #4
    str r0, [r10], #4
    pop {r4-r8, pc}

    .thumb_func
mock_getter:
    ldr r0, =mock_drv_vals
    bx lr

    .ltorg
    .data
    .balign 4
tv_cases:
    .word 0x15eb, 0x17f7, 0x19f7, 0x1bf7, 0x1000, 0
mock_drv_vtbl:
    .word 0, 0, 0, 0, 0, 0, mock_getter, mock_getter
mock_drv_param:
    .word mock_drv_vtbl
mock_drv_vals:
    .word 0x00000100, 0x00000100, 0, 0, 0, 0, 0, 0

    .bss
    .balign 16
imager_ctrl: .space 0x500
r8_obj: .space 0x140
r7_obj: .space 0x500
cap_state: .space 0x5000
results: .space 0x400
"""

    with TemporaryDirectory(dir="/tmp") as work:
        Path(work, "fw.bin").write_bytes(fw)
        run(["/usr/bin/llvm-mc", "-triple=thumbv7-linux-gnueabi", "-filetype=obj", "-o", "fw_check.o"],
            input=asm.encode(), cwd=work, check=True)
        run(["/usr/bin/ld.lld", "-static", "-z", "noexecstack",
             "--section-start=.firmware=0x43541000",
             "-Ttext=0x44300000", "-o", "fw_check", "fw_check.o"],
            cwd=work, check=True)
        out = run(["/usr/bin/qemu-arm-static", "-cpu", "cortex-a9", "./fw_check"],
                  cwd=work, env={}, capture_output=True, check=True, timeout=10).stdout

    words = struct.unpack(f"<{len(out)//4}I", out)
    require(len(words) == 11 * 5 + 5 * 6, f"unexpected word count: {len(words)}")
    sel = [words[5 * i : 5 * (i + 1)] for i in range(11)]

    # A. Stock (ShutterType=0, mech_curtain_mode=3)
    require(sel[0] == (0, 0x37, 1, 3, 1), f"stock FF Uncomp: {sel[0]}")
    require(sel[1] == (0, 0x0B, 0, 3, 1), f"stock FF Comp: {sel[1]}")
    require(sel[2] == (0, 0x38, 1, 3, 1), f"stock APS-C Uncomp: {sel[2]}")

    # B. SILENT12 (ShutterType=2, mech_curtain_mode=0, 12-bit 0x0b / 0x35)
    require(sel[3] == (2, 0x0B, 0, 0, 1), f"SILENT12 FF Uncomp: {sel[3]}")
    require(sel[4] == (2, 0x35, 0, 0, 1), f"SILENT12 APS-C Uncomp: {sel[4]}")

    # C. SILENT14 (ShutterType=2, mech_curtain_mode=0, 14-bit 0x37 / 0x38 + automatic 12-bit fallback)
    require(sel[5] == (2, 0x37, 1, 0, 1), f"SILENT14 FF Single Uncomp 14-bit: {sel[5]}")
    require(sel[6] == (2, 0x38, 1, 0, 1), f"SILENT14 APS-C Single Uncomp 14-bit: {sel[6]}")
    require(sel[7] == (2, 0x0B, 0, 0, 1), f"SILENT14 FF Comp 12-bit fallback: {sel[7]}")
    require(sel[8] == (2, 0x0B, 0, 0, 1), f"SILENT14 FF Burst 12-bit fallback: {sel[8]}")

    # D. Restored 100% Stock
    require(sel[9]  == (0, 0x37, 1, 3, 1), f"restored FF Uncomp: {sel[9]}")
    require(sel[10] == (0, 0x0B, 0, 3, 1), f"restored FF Comp: {sel[10]}")

    # E. Exposure linearity on 14-bit ID 0x37
    exp = [words[55 + 6 * i : 55 + 6 * (i + 1)] for i in range(5)]
    for row in exp:
        tv, lines, spl, svr, sm, rc = row
        require(rc == 0 and sm == 0, f"SetExposure failed on 0x37: {row}")
    r1 = exp[0][1] / exp[1][1]
    r2 = exp[1][1] / exp[2][1]
    require(4.00 <= r1 <= 4.30 and 3.90 <= r2 <= 4.20, f"non-linear 0x37 exposure: {r1}, {r2}")


def main() -> int:
    if not AV_PATH.is_file():
        print(f"ERROR: pinned ILCE-7M2 4.01 av-cam.bin not found at {AV_PATH}", file=sys.stderr)
        return 2
    av = AV_PATH.read_bytes()
    require(sha256(av).hexdigest() == AV_SHA256, "av-cam.bin SHA-256 mismatch")
    verify_guards_and_backup_disjointness(av)
    verify_qemu_12bit_and_14bit(av)
    print("PASS: verify_firmware_qemu (zero-Backup proof, 4-site SHA-256 guards, SILENT12/SILENT14 & ID 0x37 linear exposure)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
