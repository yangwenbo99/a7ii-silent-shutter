#ifndef SILENTSHUTTER_SILENTCTL_H
#define SILENTSHUTTER_SILENTCTL_H

#include <stddef.h>
#include <stdint.h>

/* Sony ILCE-7M2 firmware 4.01 volatile RAM Silent Shutter & 14-Bit RAW patcher.
 *
 * Pure volatile RAM (.text / .rodata) 4-site write-set (10 bytes total):
 *   1. PA 0x83856152 (VA 0x43856152, .text   u16): 0xd025 <-> 0xbf00 (14-bit gate)
 *   2. PA 0x838561d8 (VA 0x438561d8, .text   u16): 0x204e <-> 0x200b (Full-Frame)
 *   3. PA 0x83856202 (VA 0x43856202, .text   u16): 0x204f <-> 0x2035 (APS-C)
 *   4. PA 0x83c1c264 (VA 0x43c1c264, .rodata u32): 0x00000000 <-> 0x00000002 (ShutterType)
 *
 * Leaves Backup.bin ID 0x00030072 RAM shadow H (0x43f23a8c, including H[0x7a]
 * and H[0x86]) 100% untouched (verified read-only == 0 before and after), so
 * zero bytes are ever synced to NVRAM and power-off / battery removal always
 * restores unmodified stock firmware from NAND. */

enum silent_rc {
    SC_OK                 = 0,
    SC_BAD_ARGS           = 2,
    SC_REJECTED           = 13,
    SC_CLEANUP_UNVERIFIED = 30
};

enum silent_op {
    SILENT_OP_STATUS = 0,
    SILENT_OP_OFF    = 1,
    SILENT_OP_ON12   = 2,
    SILENT_OP_ON14   = 3
};

enum silent_state {
    SILENT_STATE_UNKNOWN  = 0,
    SILENT_STATE_STOCK    = 1,
    SILENT_STATE_SILENT12 = 2,
    SILENT_STATE_SILENT14 = 3
};

enum silent_stage {
    SC_STAGE_NEW = 0,
    SC_STAGE_OPEN,
    SC_STAGE_VERIFY_PRE,
    SC_STAGE_WRITE_TEXT,
    SC_STAGE_WRITE_RODATA,
    SC_STAGE_CACHEFLUSH,
    SC_STAGE_VERIFY_POST,
    SC_STAGE_CLOSE,
    SC_STAGE_DONE
};

struct silent_run {
    enum silent_stage stage;
    unsigned op;
    enum silent_state state;
    unsigned flushed_cpus;
    uint32_t t0;
    uint16_t b14;
    uint16_t ff;
    uint16_t apsc;
    uint8_t h7a;
    uint8_t h86;
    int code;
    int sys_errno;
};

void silent_sha256(const unsigned char *msg, size_t len, unsigned char out[32]);
int silent_execute(struct silent_run *r, unsigned op);
int silentctl_main(int argc, char **argv);

#endif
