#ifndef SILENTSHUTTER_SILENTCTL_H
#define SILENTSHUTTER_SILENTCTL_H

#include <stddef.h>
#include <stdint.h>

/* Sony ILCE-7M2 firmware 4.01 volatile RAM Silent Shutter, 14-Bit RAW,
 * Shutter Sound patcher + Sony native Audio signals (System Sound) controller.
 *
 * 1. av-cam.bin pure volatile RAM (.text / .rodata) 7-site write-set (16 B):
 *   1. PA 0x83856152 (VA 0x43856152, .text   u16): 0xd025 <-> 0xbf00 (14-bit gate)
 *   2. PA 0x838561d8 (VA 0x438561d8, .text   u16): 0x204e <-> 0x200b (Full-Frame)
 *   3. PA 0x83856202 (VA 0x43856202, .text   u16): 0x204f <-> 0x2035 (APS-C)
 *   4. PA 0x838529cc (VA 0x438529cc, .text   u16): 0x6ddb <-> 0x2300 (SendMsgSysSndPre)
 *   5. PA 0x83852a4a (VA 0x43852a4a, .text   u16): 0x6ddb <-> 0x2300 / 0x2302 (SendMsgSysSndPost)
 *   6. PA 0x83852a76 (VA 0x43852a76, .text   u16): 0x2003 <-> 0x2004 (PIN BeepID 4 @ vol 6)
 *   7. PA 0x83c1c264 (VA 0x43c1c264, .rodata u32): 0x00000000 <-> 0x00000002 (ShutterType)
 *
 *   Leaves Backup.bin IDs 0x00030072 (H @ 0x43f23a8c) and 0x002b0022..0x002b0038
 *   (system-sound volumes) 100% untouched in NVRAM, and never patches libObj.so.
 *
 * 2. System Sound (MENU -> Setup -> Audio signals):
 *   Reads/writes Sony's native Backup.bin ID 0x01070026 (1 = On, 2 = Off) via
 *   /usr/bin/bk.elf and dispatches live ModelBeep ActionSetBeepType (0x12005004,
 *   param 0x103 = 1|2) via /usr/bin/testcmd.elf --sync 0x83014b, with automatic
 *   post-exit re-apply + `bk.elf s` sync across ScalarDaemon's SwitchA2D
 *   CameraSettingInheritance::restoreSettingValue (+0x12ab64) reversion. */

enum silent_rc {
    SC_OK                 = 0,
    SC_BAD_ARGS           = 2,
    SC_REJECTED           = 13,
    SC_CLEANUP_UNVERIFIED = 30
};

enum silent_op {
    SILENT_OP_STATUS      = 0,
    SILENT_OP_OFF         = 1,
    SILENT_OP_ON12        = 2,
    SILENT_OP_ON14        = 3,
    SILENT_OP_ON12_SND    = 4,
    SILENT_OP_ON14_SND    = 5,
    SILENT_OP_SYS_ON      = 6,
    SILENT_OP_SYS_OFF     = 7,
    SILENT_OP_SHUTTER_OFF = 8,
    SILENT_OP_APP_EXIT    = 9
};

enum silent_state {
    SILENT_STATE_UNKNOWN      = 0,
    SILENT_STATE_STOCK        = 1,
    SILENT_STATE_SILENT12     = 2,
    SILENT_STATE_SILENT14     = 3,
    SILENT_STATE_SILENT12_SND = 4,
    SILENT_STATE_SILENT14_SND = 5
};

enum silent_syssnd {
    SILENT_SYSSND_UNKNOWN = 0,
    SILENT_SYSSND_OFF     = 1,
    SILENT_SYSSND_ON      = 2
};

enum silent_stage {
    SC_STAGE_NEW = 0,
    SC_STAGE_OPEN,
    SC_STAGE_VERIFY_PRE,
    SC_STAGE_WRITE_TEXT,
    SC_STAGE_WRITE_RODATA,
    SC_STAGE_CACHEFLUSH,
    SC_STAGE_WRITE_SYSSND,
    SC_STAGE_APPLY_SYSSND,
    SC_STAGE_VERIFY_POST,
    SC_STAGE_CLOSE,
    SC_STAGE_DONE
};

struct silent_run {
    enum silent_stage stage;
    unsigned op;
    enum silent_state state;
    enum silent_syssnd syssnd;
    unsigned flushed_cpus;
    uint32_t t0;
    uint32_t adf_path;
    uint16_t b14;
    uint16_t ff;
    uint16_t apsc;
    uint16_t spre;
    uint16_t spost;
    uint16_t sbeep;
    uint8_t bkup_beep;
    uint8_t h7a;
    uint8_t h86;
    int code;
    int sys_errno;
};

void silent_sha256(const unsigned char *msg, size_t len, unsigned char out[32]);
int silent_execute(struct silent_run *r, unsigned op);
int silentctl_main(int argc, char **argv);

#endif
