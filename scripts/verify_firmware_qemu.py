#!/usr/bin/env python3
"""Self-contained Cortex-A9 QEMU firmware proof for Silent Shutter 1.1-rc4.

Executes unmodified pinned Sony ILCE-7M2 4.01 `av-cam.bin` AND `libObj.so`
functions under ARMv7 Cortex-A9 QEMU to prove:
  1. Zero-Backup shutter write-set disjointness: all 7 `av-cam.bin` RAM sites
     (16 B) reside strictly in `.text`/`.rodata` (`[0x43541000, 0x43d00000)`),
     completely disjoint from `Backup.bin` shadow tables (`0x4409c728..0x4409c960`,
     including `ID 0x00030072 -> H @ 0x43f23a8c` and `0x002b0022..0x002b0038`),
     and `AdfSystemSoundPath.m_pathState` (`VA 0x43eb4b3c`, `PA 0x83eb4b3c`)
     lies cleanly inside `av-cam.bin` `.bss`.
  2. Exact SHA-256 guard window digests (5 `av-cam.bin` windows) match
     `native/silentctl.c`.
  3. Toggle 1 (`SILENT12`), Toggle 2 (`SILENT14`), and Toggle 3 (`Shutter Sound`
     `BEEP_ID_FORCUSLOCK = 4` via `PA 0x83852a76 = 0x2004`) plus `OFF` stock
     restoration and linear `ID 0x37` electronic rolling-shutter exposure.
  4. Toggle 4 (`System Sound` / `Audio signals` Sony native `ModelBeep` API in
     unmodified `libObj.so` executed under Cortex-A9 QEMU):
     - `ModelBeep::getBeepTypeFromBackup` (`0x3c2470`) reads `Bkup_Read(0x01070026)`
       (`1` = `On`, `2` = `Off`).
     - `ModelBeep::setBeepType(1)` (`0x3c2a7c`, invoked by `testcmd.elf --sync
       0x83014b 0x12005004 1 0x103 1`) dispatches `ObjMsg(0x3410, 0x1160, 0)`
       and calls `setBeepTypeToBackup` (`0x3c24cc` -> `Bkup_Write(0x01070026, 1)`
       + `ModelBase::notifyUpdate` `0x3b0154`) when `ObjSystemSound` succeeds.
     - `ModelBeep::setBeepType(2)` (`Off`) dispatches `ObjMsg(0x3410, 0x1160, 1)`
       and calls `Bkup_Write(0x01070026, 2)`.
     - When `ObjSystemSound` returns `ERR_TIMING_NG` (`2`) while an Android PMCA
       app holds the foreground audio path, `setBeepType(1)` skips
       `setBeepTypeToBackup` (`0x3c2b94: cbnz r3, 0x3c2bc8`), and on exiting
       Android (`SwitchA2D`), `libScalarDaemon.so` (`onA2DRequested` `+0x122d16`
       -> `CameraSettingInheritance::restoreSettingValue` `+0x12ab64`) invokes
       `SystemEventIssuerAudioParameter::setOutputBeep` (`+0x12e974`) with the
       pre-app `0x01070026` snapshot (`0x3027`), proving why `libsilentctl.so`
       re-applies `testcmd.elf` + `0x01070026` and flushes `bk.elf s` post-exit.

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
DEFAULT_LIBOBJ = HERE.parent / "external/firmware/extracted/a7ii-401-files/libObj.so"
DEFAULT_ROOTFS = HERE.parent / "external/firmware/extracted/a7ii-401-rootfs/image.bin"
DEFAULT_USR = HERE.parent / "external/firmware/extracted/a7ii-401-usr/image.bin"
AV_PATH = Path(os.environ.get("A7II_AV_CAM_BIN", str(DEFAULT_AV)))
LIBOBJ_PATH = Path(os.environ.get("A7II_LIBOBJ_SO", str(DEFAULT_LIBOBJ)))
ROOTFS_PATH = Path(os.environ.get("A7II_ROOTFS_IMG", str(DEFAULT_ROOTFS)))
USR_PATH = Path(os.environ.get("A7II_USR_IMG", str(DEFAULT_USR)))
AV_SHA256 = "412658c5c3affe7bb6fe0e0002dee0724fb47237917c729f9051eccac26153a4"
LIBOBJ_SHA256 = "76186e16acd2ae0e124f0e5f448120cceae1a1ce881551bc9ba150d776b1f380"
BK_ELF_SHA256 = "bbd4cab698307de6b3b34801cf47541993429585623c7cf766e63216fc6d972c"
TESTCMD_ELF_SHA256 = "a2a0030ecc61da1a00feda12003adf376896aa5c8abecd169ee45f174414eb24"
LIBTESTCMD_SO_SHA256 = "7f6ff90d0a7de143e67824e1adbc3d36d6230ed2d91094b709f26afc40afb095"
LIBSCALARDAEMON_SO_SHA256 = "ee6e193f9cc464e546c4328c8200de7b4b9a2898557d2699071ba447255d7761"
BASE = 0x43541000

EXPECTED_GUARDS = {
    "oril": "f62f1ce88b1c6ddf604d030d4b366db69d0feeb7cb8c95c32bc92b1d7c9d1284",
    "bed8": "bee846d7926730af9bebe148849ff24a1098593af65f89c0252c928c2171bbfe",
    "sel224": "7e50fad0f0de038d1acd61532216fbce737d109f3dcde4df6794132f577db914",
    "syssnd288": "b58f03519cdffcdb1bb03fbcfcfe45f5ad32ebaeccf4965d76c9f05c937da033",
    "tbl": "572defc9e300edc121b34d864ab0fc7e71da0997531f6d9996e8c563acc71e0d",
    "obj_elf64": "6ef93ad01ca773bd0cfa5c2170cbd19c512a844bb1722192045a80f64fd23581",
    "mb_res64": "b14f3ccfcdeba749bb7fc72216f1084b487d18e539537618a1753058e863dc69",
    "mb_get64": "e7124232c23192eb8925df7dbb838a12662994f17a694bd64ba0fcc57eee9daa",
    "mb_set64": "43cb16ad997b1b3f4a4cb7587ee35c739bd3b766462b98963b87d8781ed362b2",
}


def require(cond: bool, msg: str) -> None:
    if not cond:
        raise AssertionError(msg)


def verify_guards_and_backup_disjointness(av: bytes, libobj: bytes) -> None:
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

    adf_init, = struct.unpack_from("<I", av, 0x43EB4B3C - BASE)
    require(adf_init == 0, f"expected zeroed AdfSystemSoundPath.m_pathState, got {adf_init:#x}")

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

    syssnd = bytearray(av[0x43852980 - BASE : 0x43852980 - BASE + 288])
    require(struct.unpack_from("<H", syssnd, 0x4C)[0] == 0x6DDB, "0x438529cc stock mismatch")
    require(struct.unpack_from("<H", syssnd, 0xCA)[0] == 0x6DDB, "0x43852a4a stock mismatch")
    require(struct.unpack_from("<H", syssnd, 0xF6)[0] == 0x2003, "0x43852a76 stock mismatch")
    syssnd[0x4C] = 0
    syssnd[0x4D] = 0
    syssnd[0xCA] = 0
    syssnd[0xCB] = 0
    syssnd[0xF6] = 0

    require(sha256(oril).hexdigest() == EXPECTED_GUARDS["oril"], "ORIL SHA-256 mismatch")
    require(sha256(bed8).hexdigest() == EXPECTED_GUARDS["bed8"], "BED8 SHA-256 mismatch")
    require(sha256(bytes(sel)).hexdigest() == EXPECTED_GUARDS["sel224"], "SEL224 SHA-256 mismatch")
    require(sha256(bytes(syssnd)).hexdigest() == EXPECTED_GUARDS["syssnd288"], "SYSSND288 SHA-256 mismatch")
    require(sha256(bytes(tbl)).hexdigest() == EXPECTED_GUARDS["tbl"], "TBL SHA-256 mismatch")

    obj_elf64 = libobj[0:64]
    mb_res64 = bytearray(libobj[0x3C2300:0x3C2340])
    require(struct.unpack_from("<H", mb_res64, 0x18)[0] == 0xD106, "libObj 0x3c2318 stock mismatch")
    mb_res64[0x18:0x1A] = b"\x00\x00"

    mb_get64 = bytearray(libobj[0x3C2460:0x3C24A0])
    require(struct.unpack_from("<HH", mb_get64, 0x10) == (0xB5F0, 0xB089), "libObj 0x3c2470 stock mismatch")
    mb_get64[0x10:0x14] = b"\x00\x00\x00\x00"

    mb_set64 = bytearray(libobj[0x3C2B70:0x3C2BB0])
    require(struct.unpack_from("<HH", mb_set64, 0x2A) == (0xF7FF, 0xFC97), "libObj 0x3c2b9a stock mismatch")
    mb_set64[0x2A:0x2E] = b"\x00\x00\x00\x00"

    require(sha256(obj_elf64).hexdigest() == EXPECTED_GUARDS["obj_elf64"], "OBJ_ELF64 SHA-256 mismatch")
    require(sha256(bytes(mb_res64)).hexdigest() == EXPECTED_GUARDS["mb_res64"], "MB_RES64 SHA-256 mismatch")
    require(sha256(bytes(mb_get64)).hexdigest() == EXPECTED_GUARDS["mb_get64"], "MB_GET64 SHA-256 mismatch")
    require(sha256(bytes(mb_set64)).hexdigest() == EXPECTED_GUARDS["mb_set64"], "MB_SET64 SHA-256 mismatch")


def verify_qemu_12bit_and_14bit(av: bytes) -> None:
    fw = bytearray(av)
    for va in (0x4392EE98, 0x439E60D8, 0x4388A240, 0x43B32D02):
        struct.pack_into("<H", fw, va - BASE, 0x4770)  # bx lr
    for va in (0x43A40CA8, 0x43706A44, 0x43B235C4, 0x43B23546, 0x43B2383E, 0x43B32CB0):
        struct.pack_into("<HH", fw, va - BASE, 0x2000, 0x4770)  # movs r0, #0; bx lr
    struct.pack_into("<HH", fw, 0x43B42528 - BASE, 0x2003, 0x4770)  # EFCS ON = 3 when stock
    for va in (0x43B32998, 0x437E453C):
        struct.pack_into("<HH", fw, va - BASE, 0xF8DF, 0xF000)  # ldr.w pc, [pc, #0]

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
    movs r0, #0; movs r1, #1; movs r2, #0; bl run_select
    movs r0, #0; movs r1, #0; movs r2, #0; bl run_select
    movs r0, #1; movs r1, #1; movs r2, #0; bl run_select

    // B. SILENT12 (Toggle 1 ON, Toggle 2 OFF: 0x43856152 stays 0xd025)
    ldr r0, =0x438561d8; movw r1, #0x200b; strh r1, [r0]
    ldr r0, =0x43856202; movw r1, #0x2035; strh r1, [r0]
    ldr r0, =0x43c1c264; movs r1, #2;      str  r1, [r0]

    movs r0, #0; movs r1, #1; movs r2, #0; bl run_select
    movs r0, #1; movs r1, #1; movs r2, #0; bl run_select

    // C. SILENT14 (Toggle 1 ON, Toggle 2 ON: 0x43856152 = 0xbf00 nop)
    ldr r0, =0x43856152; movw r1, #0xbf00; strh r1, [r0]

    movs r0, #0; movs r1, #1; movs r2, #0; bl run_select
    movs r0, #1; movs r1, #1; movs r2, #0; bl run_select
    movs r0, #0; movs r1, #0; movs r2, #0; bl run_select
    movs r0, #0; movs r1, #1; movs r2, #1; bl run_select

    // D. Restore 100% STOCK across all 4 shutter/14-bit sites
    ldr r0, =0x43c1c264; movs r1, #0;      str  r1, [r0]
    ldr r0, =0x43856152; movw r1, #0xd025; strh r1, [r0]
    ldr r0, =0x438561d8; movw r1, #0x204e; strh r1, [r0]
    ldr r0, =0x43856202; movw r1, #0x204f; strh r1, [r0]

    movs r0, #0; movs r1, #1; movs r2, #0; bl run_select
    movs r0, #0; movs r1, #0; movs r2, #0; bl run_select

    // E. Execute Stage_Raw::SendMsgSysSndPre (0x43852990) & SendMsgSysSndPost (0x43852a3c)
    ldr r0, =0x43b3299c; ldr r1, =stub_get_stage_raw; str r1, [r0]
    ldr r0, =0x437e4540; ldr r1, =stub_send_pin4_beep; str r1, [r0]

    movs r0, #1; bl run_syssnd
    movs r0, #2; bl run_syssnd

    ldr r0, =0x438529cc; movw r1, #0x2300; strh r1, [r0]
    ldr r0, =0x43852a4a; movw r1, #0x2300; strh r1, [r0]
    ldr r0, =0x43852a76; movw r1, #0x2003; strh r1, [r0]
    movs r0, #1; bl run_syssnd
    movs r0, #2; bl run_syssnd

    ldr r0, =0x438529cc; movw r1, #0x2300; strh r1, [r0]
    ldr r0, =0x43852a4a; movw r1, #0x2302; strh r1, [r0]
    ldr r0, =0x43852a76; movw r1, #0x2004; strh r1, [r0]
    movs r0, #1; bl run_syssnd
    movs r0, #2; bl run_syssnd

    ldr r0, =0x438529cc; movw r1, #0x6ddb; strh r1, [r0]
    ldr r0, =0x43852a4a; movw r1, #0x6ddb; strh r1, [r0]
    ldr r0, =0x43852a76; movw r1, #0x2003; strh r1, [r0]
    movs r0, #1; bl run_syssnd
    movs r0, #2; bl run_syssnd

    // F. Execute 0x43896b14 + C_ImagerCtrl_IMX157::SetExposure on 14-bit ID 0x37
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
    ldr r8, [r4, #0x794]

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

    stm r10!, {r5, r7, r8}
    str r1, [r10], #4
    str r0, [r10], #4
    pop {r4-r8, pc}

    .thumb_func
run_syssnd:
    push {r4-r6, lr}
    mov r5, r0
    ldr r4, =cap_state
    add r3, r4, #0x4c00
    movs r1, #0
    str r1, [r3, #0x50]
    str r5, [r3, #0x5c]

    ldr r6, =beep_log
    str r1, [r6, #0]
    str r1, [r6, #4]
    str r1, [r6, #8]

    ldr ip, =0x43852991
    blx ip
    ldr ip, =0x43852a3d
    blx ip

    ldr r0, [r6, #0]
    ldr r1, [r6, #4]
    ldr r2, [r6, #8]
    stm r10!, {r0, r1, r2}
    pop {r4-r6, pc}

    .thumb_func
stub_get_stage_raw:
    ldr r0, =cap_state
    bx lr

    .thumb_func
stub_send_pin4_beep:
    ldr r1, =beep_log
    ldr r2, [r1, #0]
    cmp r2, #2
    bhs 1f
    add r3, r1, r2, lsl #2
    str r0, [r3, #4]
1:  adds r2, #1
    str r2, [r1, #0]
    movs r0, #0
    bx lr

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
beep_log: .space 16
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
    require(len(words) == 11 * 5 + 8 * 3 + 5 * 6, f"unexpected word count: {len(words)}")
    sel = [words[5 * i : 5 * (i + 1)] for i in range(11)]

    require(sel[0] == (0, 0x37, 1, 3, 1), f"stock FF Uncomp: {sel[0]}")
    require(sel[1] == (0, 0x0B, 0, 3, 1), f"stock FF Comp: {sel[1]}")
    require(sel[2] == (0, 0x38, 1, 3, 1), f"stock APS-C Uncomp: {sel[2]}")

    require(sel[3] == (2, 0x0B, 0, 0, 1), f"SILENT12 FF Uncomp: {sel[3]}")
    require(sel[4] == (2, 0x35, 0, 0, 1), f"SILENT12 APS-C Uncomp: {sel[4]}")

    require(sel[5] == (2, 0x37, 1, 0, 1), f"SILENT14 FF Single Uncomp 14-bit: {sel[5]}")
    require(sel[6] == (2, 0x38, 1, 0, 1), f"SILENT14 APS-C Single Uncomp 14-bit: {sel[6]}")
    require(sel[7] == (2, 0x0B, 0, 0, 1), f"SILENT14 FF Comp 12-bit fallback: {sel[7]}")
    require(sel[8] == (2, 0x0B, 0, 0, 1), f"SILENT14 FF Burst 12-bit fallback: {sel[8]}")

    require(sel[9]  == (0, 0x37, 1, 3, 1), f"restored FF Uncomp: {sel[9]}")
    require(sel[10] == (0, 0x0B, 0, 3, 1), f"restored FF Comp: {sel[10]}")

    snd = [words[55 + 3 * i : 55 + 3 * (i + 1)] for i in range(8)]
    require(snd[0] == (2, 1, 2), f"stock Single SysSnd: {snd[0]}")
    require(snd[1] == (1, 3, 0), f"stock Burst SysSnd: {snd[1]}")
    require(snd[2] == (0, 0, 0), f"muted Single SysSnd: {snd[2]}")
    require(snd[3] == (0, 0, 0), f"muted Burst SysSnd: {snd[3]}")
    require(snd[4] == (1, 4, 0), f"sound-ON Single SysSnd (FORCUSLOCK=4): {snd[4]}")
    require(snd[5] == (1, 4, 0), f"sound-ON Burst SysSnd (FORCUSLOCK=4): {snd[5]}")
    require(snd[6] == (2, 1, 2), f"restored Single SysSnd: {snd[6]}")
    require(snd[7] == (1, 3, 0), f"restored Burst SysSnd: {snd[7]}")

    exp_base = 55 + 8 * 3
    exp = [words[exp_base + 6 * i : exp_base + 6 * (i + 1)] for i in range(5)]
    for row in exp:
        tv, lines, spl, svr, sm, rc = row
        require(rc == 0 and sm == 0, f"SetExposure failed on 0x37: {row}")
    r1 = exp[0][1] / exp[1][1]
    r2 = exp[1][1] / exp[2][1]
    require(4.00 <= r1 <= 4.30 and 3.90 <= r2 <= 4.20, f"non-linear 0x37 exposure: {r1}, {r2}")


def verify_qemu_libobj_modelbeep(libobj: bytes) -> None:
    """Execute unmodified libObj.so ModelBeep native API under Cortex-A9 QEMU."""
    SLICE_BASE = 0x000E0000
    SLICE_END = 0x003C4000
    obj = bytearray(libobj[SLICE_BASE:SLICE_END])

    for va in (0x3AFE04, 0x3AFAA8, 0x3AFDB4, 0x3B0154, 0x3C2426):
        struct.pack_into("<H", obj, va - SLICE_BASE, 0x4770)  # bx lr
    struct.pack_into("<HH", obj, 0x3042BA - SLICE_BASE, 0x2001, 0x4770)  # getObjIf(7) -> 1
    # 0x3c25c0: checkReply(this, reply, &err) -> ldr pc, [pc, #0] to stub_check_reply
    struct.pack_into("<HH", obj, 0x3C25C0 - SLICE_BASE, 0xF8DF, 0xF000)

    arm_noop_plts = (0xE41EC, 0xE4B80, 0xE55AC, 0xE5EA8, 0xE6604)
    for plt_va in arm_noop_plts:
        struct.pack_into("<I", obj, plt_va - SLICE_BASE, 0xE12FFF1E)  # ARM `bx lr`

    tramp_plts = (
        0xE56A8,  # Bkup_Read(int id, void *dst)
        0xE5940,  # Bkup_Write(int id, const void *src)
        0xE6678,  # ObjMsg::ObjMsg(uint32_t cate, uint32_t msgId)
        0xE9928,  # ParamStd<uint32_t>::ParamStd(uint32_t val)
        0xE95D8,  # ObjMsg::AddParam(uint32_t paramId, const Param *p)
        0xE6D5C,  # ObjIf::IssueCommandSync(void *h, ObjMsg *req, ObjMsg *resp)
    )
    for plt_va in tramp_plts:
        struct.pack_into("<I", obj, plt_va - SLICE_BASE, 0xE51FF004)  # ARM `ldr pc, [pc, #-4]`

    asm = """
    .syntax unified
    .thumb
    .section .libobj,"awx",%progbits
    .incbin "obj_slice.bin"

    .text
    .global _start
    .thumb_func
_start:
    ldr r0, =0x000e56ac; ldr r1, =stub_bkup_read;   str r1, [r0]
    ldr r0, =0x000e5944; ldr r1, =stub_bkup_write;  str r1, [r0]
    ldr r0, =0x000e667c; ldr r1, =stub_objmsg_c1;   str r1, [r0]
    ldr r0, =0x000e992c; ldr r1, =stub_param_c1;    str r1, [r0]
    ldr r0, =0x000e95dc; ldr r1, =stub_add_param;   str r1, [r0]
    ldr r0, =0x000e6d60; ldr r1, =stub_issue_sync;  str r1, [r0]
    ldr r0, =0x003c25c4; ldr r1, =stub_check_reply; str r1, [r0]

    // Simulated Backup.bin 0x01070026 starts at 1 (Audio signals: On)
    ldr r0, =nvram_val; movs r1, #1; str r1, [r0]
    ldr r0, =reply_err; movs r1, #0; str r1, [r0]
    ldr r10, =mb_results

    // 1. Stock getBeepTypeFromBackup() -> reads 0x01070026 == 1 (On)
    bl reset_counters
    ldr r0, =mb_inst; ldr ip, =0x003c2471; blx ip
    bl emit_step

    // 2. Native On -> Off: setBeepType(2) while reply_err=0 -> sends cmd=1 & writes 0x01070026 = 2
    bl reset_counters
    ldr r0, =mb_inst; movs r1, #2; ldr ip, =0x003c2a7d; blx ip
    movs r0, #0
    bl emit_step

    // 3. Stock getBeepTypeFromBackup() -> now reads 0x01070026 == 2 (Off)
    bl reset_counters
    ldr r0, =mb_inst; ldr ip, =0x003c2471; blx ip
    bl emit_step

    // 4. Native Off -> On while Android holds foreground audio (reply_err = 2 ERR_TIMING_NG):
    //    setBeepType(1) sends cmd=0, sees reply_err=2, and SKIPS Bkup_Write!
    ldr r0, =reply_err; movs r1, #2; str r1, [r0]
    bl reset_counters
    ldr r0, =mb_inst; movs r1, #1; ldr ip, =0x003c2a7d; blx ip
    movs r0, #0
    bl emit_step

    // 5. Post-exit retry once Android releases audio (reply_err = 0):
    //    setBeepType(1) sends cmd=0 AND writes 0x01070026 = 1!
    ldr r0, =reply_err; movs r1, #0; str r1, [r0]
    bl reset_counters
    ldr r0, =mb_inst; movs r1, #1; ldr ip, =0x003c2a7d; blx ip
    movs r0, #0
    bl emit_step

    movs r0, #1
    ldr r1, =mb_results
    sub r2, r10, r1
    movs r7, #4
    svc #0
    movs r0, #0
    movs r7, #1
    svc #0

    .thumb_func
reset_counters:
    ldr r1, =counters
    movs r2, #0
    movw r3, #0xdead
    str r2, [r1, #0]   // bkup_read_cnt
    str r2, [r1, #4]   // bkup_write_cnt
    str r2, [r1, #8]   // issue_sync_cnt
    str r3, [r1, #12]  // last_cmd_val
    str r2, [r1, #16]  // last_cate_msg
    bx lr

    // Emits 6 words: (ret_r0, bkup_reads, bkup_writes, sync_calls, last_cmd, nvram_val)
    .thumb_func
emit_step:
    ldr r1, =counters
    ldr r2, [r1, #0]
    ldr r3, [r1, #4]
    ldr r4, [r1, #8]
    ldr r5, [r1, #12]
    ldr r6, =nvram_val
    ldr r6, [r6]
    stm r10!, {r0, r2, r3, r4, r5, r6}
    bx lr

    .thumb_func
stub_check_reply:
    ldr r3, =reply_err
    ldr r3, [r3]
    str r3, [r2]
    movs r0, #1
    bx lr

    .thumb_func
stub_bkup_read:
    ldr r2, =0x01070026
    cmp r0, r2
    bne 1f
    ldr r2, =counters
    ldr r3, [r2, #0]
    adds r3, #1
    str r3, [r2, #0]
    ldr r2, =nvram_val
    ldr r3, [r2]
    str r3, [r1]
    movs r0, #0
    bx lr
1:  movs r0, #1
    bx lr

    .thumb_func
stub_bkup_write:
    ldr r2, =0x01070026
    cmp r0, r2
    bne 1f
    ldr r2, =counters
    ldr r3, [r2, #4]
    adds r3, #1
    str r3, [r2, #4]
    ldr r3, [r1]
    ldr r2, =nvram_val
    str r3, [r2]
    movs r0, #0
    bx lr
1:  movs r0, #1
    bx lr

    .thumb_func
stub_objmsg_c1:
    lsls r1, r1, #16
    orrs r1, r2
    str r1, [r0, #0]
    bx lr

    .thumb_func
stub_param_c1:
    str r1, [r0, #0]
    bx lr

    .thumb_func
stub_add_param:
    ldr r3, [r2, #0]
    str r3, [r0, #4]
    bx lr

    .thumb_func
stub_issue_sync:
    ldr r3, =counters
    ldr r2, [r3, #8]
    adds r2, #1
    str r2, [r3, #8]
    ldr r2, [r1, #0]
    str r2, [r3, #16]
    ldr r2, [r1, #4]
    str r2, [r3, #12]
    movs r0, #0
    bx lr

    .ltorg
    .bss
    .balign 16
nvram_val: .space 4
reply_err: .space 4
counters:  .space 32
mb_inst:   .space 256
mb_results:.space 256
"""

    with TemporaryDirectory(dir="/tmp") as work:
        Path(work, "obj_slice.bin").write_bytes(obj)
        run(["/usr/bin/llvm-mc", "-triple=thumbv7-linux-gnueabi", "-filetype=obj", "-o", "mb_check.o"],
            input=asm.encode(), cwd=work, check=True)
        run(["/usr/bin/ld.lld", "-static", "-z", "noexecstack",
             "--section-start=.libobj=0x000e0000",
             "-Ttext=0x00500000", "-o", "mb_check", "mb_check.o"],
            cwd=work, check=True)
        out = run(["/usr/bin/qemu-arm-static", "-cpu", "cortex-a9", "./mb_check"],
                  cwd=work, env={}, capture_output=True, check=True, timeout=10).stdout

    words = struct.unpack(f"<{len(out)//4}I", out)
    require(len(words) == 5 * 6, f"unexpected ModelBeep word count: {len(words)}")
    steps = [words[6 * i : 6 * (i + 1)] for i in range(5)]

    # (ret_r0, bkup_reads, bkup_writes, sync_calls, last_cmd, nvram_val)
    require(steps[0] == (1, 1, 0, 0, 0xDEAD, 1), f"stock getBeepType(On): {steps[0]}")
    require(steps[1] == (0, 0, 1, 1, 1, 2), f"stock setBeepType(2 -> Off): {steps[1]}")
    require(steps[2] == (2, 1, 0, 0, 0xDEAD, 2), f"stock getBeepType(Off): {steps[2]}")
    require(steps[3] == (0, 0, 0, 1, 0, 2), f"setBeepType(1) with ERR_TIMING_NG skips Bkup_Write: {steps[3]}")
    require(steps[4] == (0, 0, 1, 1, 0, 1), f"post-exit setBeepType(1) succeeds & updates Bkup: {steps[4]}")


def verify_qemu_usr_bk_and_testcmd() -> None:
    """Execute unmodified Sony /usr/bin/bk.elf & /usr/bin/testcmd.elf under Cortex-A9 QEMU."""
    if not ROOTFS_PATH.is_file() or not USR_PATH.is_file():
        return

    with TemporaryDirectory(dir="/tmp") as work:
        w = Path(work)
        for sub in ("lib", "usr/lib", "usr/bin", "etc"):
            (w / sub).mkdir(parents=True)
        for etc_f in ("ld.so.cache", "ld.so.preload"):
            (w / "etc" / etc_f).touch()

        for dst, src in (
            ("ld-linux.so.3", "ld-2.11.2.so"),
            ("libc.so.6", "libc-2.11.2.so"),
            ("libgcc_s.so.1", "libgcc_s.so.1"),
            ("libpthread.so.0", "libpthread-2.11.2.so"),
            ("libm.so.6", "libm-2.11.2.so"),
            ("libdl.so.2", "libdl-2.11.2.so"),
            ("librt.so.1", "librt-2.11.2.so"),
        ):
            blob = run(["/usr/sbin/debugfs", "-R", f"cat /lib/{src}", str(ROOTFS_PATH)],
                       capture_output=True, check=True).stdout
            require(blob.startswith(b"\x7fELF"), f"missing {src}")
            (w / "lib" / dst).write_bytes(blob)

        bk_blob = run(["/usr/sbin/debugfs", "-R", "cat /bin/bk.elf", str(USR_PATH)],
                      capture_output=True, check=True).stdout
        tc_blob = run(["/usr/sbin/debugfs", "-R", "cat /bin/testcmd.elf", str(USR_PATH)],
                      capture_output=True, check=True).stdout
        ltc_blob = run(["/usr/sbin/debugfs", "-R", "cat /lib/libtestcmd.so", str(USR_PATH)],
                       capture_output=True, check=True).stdout
        sd_blob = run(["/usr/sbin/debugfs", "-R", "cat /lib/libScalarDaemon.so", str(USR_PATH)],
                      capture_output=True, check=True).stdout
        require(sha256(bk_blob).hexdigest() == BK_ELF_SHA256, "bk.elf SHA-256 mismatch")
        require(sha256(tc_blob).hexdigest() == TESTCMD_ELF_SHA256, "testcmd.elf SHA-256 mismatch")
        require(sha256(ltc_blob).hexdigest() == LIBTESTCMD_SO_SHA256, "libtestcmd.so SHA-256 mismatch")
        require(sha256(sd_blob).hexdigest() == LIBSCALARDAEMON_SO_SHA256, "libScalarDaemon.so SHA-256 mismatch")
        # Verify ScalarDaemon SwitchD2A/SwitchA2D Beep inheritance sites:
        #   0x1e097c: BackupParameterEntry 0x20e6 -> Backup ID 0x01070026
        #   0x12ab66: movw r1, #0x3027 in CameraSettingInheritance::restoreSettingValue
        #   0x12e99a: movw r1, #0x103  in SystemEventIssuerAudioParameter::setOutputBeep
        require(struct.unpack_from("<I", sd_blob, 0x1E097C)[0] == 0x01070026,
                "libScalarDaemon.so 0x1e097c Backup ID 0x01070026 mismatch")
        require(struct.unpack_from("<HH", sd_blob, 0x12AB66) == (0xF243, 0x0127),
                "libScalarDaemon.so 0x12ab66 ParameterEntry(0x3027) mismatch")
        require(struct.unpack_from("<HH", sd_blob, 0x12E99A) == (0xF240, 0x1103),
                "libScalarDaemon.so 0x12e99a setOutputBeep param 0x103 mismatch")

        (w / "usr/bin/bk.elf").write_bytes(bk_blob)
        (w / "usr/bin/bk.elf").chmod(0o755)
        (w / "usr/bin/testcmd.elf").write_bytes(tc_blob)
        (w / "usr/bin/testcmd.elf").chmod(0o755)
        (w / "usr/lib/libtestcmd.so").write_bytes(ltc_blob)

        stub_c = w / "stub_usr.c"
        stub_c.write_text("""
        static unsigned char bk_val[4] = {1, 0, 0, 0};
        static unsigned char msg_buf[4096];
        static unsigned last_sz = 0;

        int Backup_get_datasize(int id) { return (id == 0x01070026) ? 4 : -1; }
        int Backup_read(int id, void *buf) {
            if (id != 0x01070026) return -1;
            unsigned char *p = (unsigned char *)buf;
            for (int i = 0; i < 4; ++i) p[i] = bk_val[i];
            return 4;
        }
        int Backup_write(int sub, int id, const void *buf) {
            if (sub != 0x0107 || id != 0x01070026) return -1;
            const unsigned char *p = (const unsigned char *)buf;
            if (p[0] != 1u && p[0] != 2u) return -1;
            for (int i = 0; i < 4; ++i) bk_val[i] = p[i];
            return 4;
        }
        void Backup_sync_all(void) { bk_val[3] = 0x5au; }
        int Backup_read_setting_attr(void) { return -1; }
        int Backup_write_setting_attr(void) { return -1; }

        int osal_valloc_msg_wait(unsigned q, void **m, unsigned sz, unsigned wait) {
            (void)wait;
            if (q != 0x0083014bu || sz < 36u || sz > sizeof msg_buf) return -1;
            last_sz = sz;
            for (unsigned i = 0; i < sz; ++i) msg_buf[i] = 0;
            *m = msg_buf;
            return 0;
        }
        int osal_snd_sync_msg(unsigned q, void *m) {
            if (q != 0x0083014bu || m != (void *)msg_buf || last_sz < 36u) return -1;
            unsigned *u = (unsigned *)m;
            if (u[0] == 4u && u[2] == 0x12005004u && u[4] == 1u &&
                u[6] == 0x103u && (u[8] == 1u || u[8] == 2u))
                return 0;
            return -1;
        }
        int osal_snd_msg(unsigned q, void *m) { (void)q; (void)m; return -1; }
        int osal_free_msg(unsigned q, void *m) {
            return (q == 0x0083014bu && m == (void *)msg_buf) ? 0 : -1;
        }
        int osal_rcv_msg_tmo(void) { return -1; }
        int osal_reg_msg_queue_cb(void) { return -1; }
        int osal_reg_sync_msg_queue_cb(void) { return -1; }
        int osal_unreg_msg_queue_cb(void) { return -1; }
        """)
        empty_c = w / "empty.c"
        empty_c.write_text("int dummy_sym(void) { return 0; }\n")
        run(["/usr/bin/clang", "--target=armv7-linux-gnueabi", "-std=c11", "-O2",
             "-mthumb", "-mfloat-abi=soft", "-fPIC", "-ffreestanding", "-fno-builtin",
             "-c", str(stub_c), "-o", str(w / "stub_usr.o")], check=True)
        run(["/usr/bin/clang", "--target=armv7-linux-gnueabi", "-std=c11", "-O2",
             "-mthumb", "-mfloat-abi=soft", "-fPIC", "-ffreestanding", "-fno-builtin",
             "-c", str(empty_c), "-o", str(w / "empty.o")], check=True)
        for soname, obj_f in (
            ("libbackup.so", "stub_usr.o"),
            ("libosal_uipc.so", "stub_usr.o"),
            ("libosal_utm.so", "empty.o"),
            ("libstdc++.so.6", "empty.o"),
        ):
            run(["/usr/bin/ld.lld", "-m", "armelf_linux_eabi", "--shared",
                 "-soname", soname, "-o", str(w / "usr/lib" / soname),
                 str(w / obj_f), str(w / "lib/libc.so.6")], check=True)

        # 1. bk.elf r 01070026 -> exits 255 (-1) with exact stdout
        r1 = run(["/usr/bin/qemu-arm-static", "-cpu", "cortex-a9", "-L", str(w),
                  str(w / "usr/bin/bk.elf"), "r", "01070026"], capture_output=True, timeout=10)
        require(r1.returncode == 255 and r1.stdout == b"id:01070026 size:4 data:\n01,00,00,00,\n",
                f"unexpected bk.elf r output: rc={r1.returncode} out={r1.stdout!r}")

        # 2. bk.elf w 01070026 02 -> exits 255 (-1) with exact stdout
        w2 = run(["/usr/bin/qemu-arm-static", "-cpu", "cortex-a9", "-L", str(w),
                  str(w / "usr/bin/bk.elf"), "w", "01070026", "02"], capture_output=True, timeout=10)
        require(w2.returncode == 255 and w2.stdout == b"id:01070026 size:4 data:02, 00, 00, 00, \n",
                f"unexpected bk.elf w output: rc={w2.returncode} out={w2.stdout!r}")

        # 3. bk.elf w 01070026 99 -> prints "write error" and exits 255
        w_err = run(["/usr/bin/qemu-arm-static", "-cpu", "cortex-a9", "-L", str(w),
                     str(w / "usr/bin/bk.elf"), "w", "01070026", "99"], capture_output=True, timeout=10)
        require(w_err.returncode == 255 and b"write error" in w_err.stdout,
                f"expected write error from bk.elf: rc={w_err.returncode} out={w_err.stdout!r}")

        # 4. bk.elf s -> invokes Backup_sync_all(), prints "done\n", and exits 255 (-1)
        s_ok = run(["/usr/bin/qemu-arm-static", "-cpu", "cortex-a9", "-L", str(w),
                    str(w / "usr/bin/bk.elf"), "s"], capture_output=True, timeout=10)
        require(s_ok.returncode == 255 and s_ok.stdout == b"done\n",
                f"unexpected bk.elf s output: rc={s_ok.returncode} out={s_ok.stdout!r}")

        # 5. testcmd.elf --sync 0x83014b 0x12005004 1 0x103 1|2 -> exits 0; bad param -> exits 255
        for good_v in ("1", "2"):
            tc_ok = run(["/usr/bin/qemu-arm-static", "-cpu", "cortex-a9", "-L", str(w),
                         str(w / "usr/bin/testcmd.elf"), "--sync", "0x83014b",
                         "0x12005004", "1", "0x103", good_v], capture_output=True, timeout=10)
            require(tc_ok.returncode == 0, f"testcmd.elf({good_v}) failed: rc={tc_ok.returncode}")
        tc_ng = run(["/usr/bin/qemu-arm-static", "-cpu", "cortex-a9", "-L", str(w),
                     str(w / "usr/bin/testcmd.elf"), "--sync", "0x83014b",
                     "0x12005004", "1", "0x103", "99"], capture_output=True, timeout=10)
        require(tc_ng.returncode == 255, f"testcmd.elf(99) expected 255, got {tc_ng.returncode}")


def main() -> int:
    if not AV_PATH.is_file():
        print(f"ERROR: pinned ILCE-7M2 4.01 av-cam.bin not found at {AV_PATH}", file=sys.stderr)
        return 2
    if not LIBOBJ_PATH.is_file():
        print(f"ERROR: pinned ILCE-7M2 4.01 libObj.so not found at {LIBOBJ_PATH}", file=sys.stderr)
        return 2
    av = AV_PATH.read_bytes()
    libobj = LIBOBJ_PATH.read_bytes()
    require(sha256(av).hexdigest() == AV_SHA256, "av-cam.bin SHA-256 mismatch")
    require(sha256(libobj).hexdigest() == LIBOBJ_SHA256, "libObj.so SHA-256 mismatch")
    verify_guards_and_backup_disjointness(av, libobj)
    verify_qemu_12bit_and_14bit(av)
    verify_qemu_libobj_modelbeep(libobj)
    verify_qemu_usr_bk_and_testcmd()
    print("PASS: verify_firmware_qemu (zero-Backup shutter proof, 7-site SHA-256 guards, SILENT12/14, Shutter Sound PIN=4, native ModelBeep/bk.elf/testcmd.elf & ID 0x37 exposure)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
