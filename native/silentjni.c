#include <stdint.h>

/* Minimal freestanding Android API 16 ARMv7 JNI bridge to Sony bootin.elf
 * (OSAL queue 0x0094020A, command tag 0x00940005).
 *
 * Security & buffer properties (verified against ILCE-7M2 4.01 /usr/bin/bootin.elf
 * disassembly at 0x9b78..0x9c56):
 *   - Never accepts arbitrary command strings from Java.
 *   - Whitelists op in {0="status", 1="off", 2="on12", 3="on14", 4="on12s",
 *     5="on14s", 6="syson", 7="sysoff", 8="shoff", 9="exit"} and formats a
 *     64-bit non-zero nonce strictly as 16 lowercase hex digits [0-9a-f].
 *   - Emits a fixed 132..135-byte command (< 255-byte bootin.elf stack limit):
 *       /android/data/lib/org.gianthard.a7iisilentshutter/lib/libsilentctl.so <op> /android/mnt/obb/a7iisilentshutter.status <16-hex-nonce>
 */

typedef void *JNIEnv;
typedef void *jclass;
typedef int32_t jint;
typedef int64_t jlong;

#define OSAL_MSG_BOOTIN    0x0094020Au
#define OSAL_TAG_SHELL_CMD 0x00940005u
#define BOOTIN_MAX_CMD_LEN 240u

extern int osal_valloc_msg_wait(uint32_t queue_id, void **msg, uint32_t size, uint32_t wait);
extern int osal_snd_msg(uint32_t queue_id, void *msg);
extern int osal_free_msg(uint32_t queue_id, void *msg);

static unsigned append_str(char *dst, unsigned pos, unsigned cap, const char *src)
{
    while (*src && pos + 1u < cap) {
        dst[pos++] = *src++;
    }
    dst[pos] = '\0';
    return pos;
}

static void format_hex16(char out[17], uint64_t v)
{
    static const char HEX[16] = {
        '0','1','2','3','4','5','6','7','8','9','a','b','c','d','e','f'
    };
    for (int i = 15; i >= 0; --i) {
        out[i] = HEX[v & 0xfu];
        v >>= 4u;
    }
    out[16] = '\0';
}

__attribute__((visibility("default")))
jint silentjni_dispatch_raw(jint op, jlong nonce)
{
    const char *op_str = 0;
    switch (op) {
        case 0: op_str = "status"; break;
        case 1: op_str = "off";    break;
        case 2: op_str = "on12";   break;
        case 3: op_str = "on14";   break;
        case 4: op_str = "on12s";  break;
        case 5: op_str = "on14s";  break;
        case 6: op_str = "syson";  break;
        case 7: op_str = "sysoff"; break;
        case 8: op_str = "shoff";  break;
        case 9: op_str = "exit";   break;
        default: return -22; /* -EINVAL */
    }
    if (nonce == 0)
        return -22;

    char hex[17];
    format_hex16(hex, (uint64_t)nonce);

    char cmd[256];
    unsigned pos = 0;
    cmd[0] = '\0';
    pos = append_str(cmd, pos, sizeof cmd,
        "/android/data/lib/org.gianthard.a7iisilentshutter/lib/libsilentctl.so ");
    pos = append_str(cmd, pos, sizeof cmd, op_str);
    pos = append_str(cmd, pos, sizeof cmd,
        " /android/mnt/obb/a7iisilentshutter.status ");
    pos = append_str(cmd, pos, sizeof cmd, hex);

    if (pos == 0u || pos > BOOTIN_MAX_CMD_LEN)
        return -7; /* -E2BIG */

    void *msg = 0;
    uint32_t total = 4u + pos + 1u;
    int rc = osal_valloc_msg_wait(OSAL_MSG_BOOTIN, &msg, total, 1u);
    if (rc != 0 || !msg)
        return rc != 0 ? rc : -12;

    ((uint32_t *)msg)[0] = OSAL_TAG_SHELL_CMD;
    char *payload = (char *)msg + 4;
    for (unsigned i = 0; i <= pos; ++i)
        payload[i] = cmd[i];

    rc = osal_snd_msg(OSAL_MSG_BOOTIN, msg);
    if (rc != 0) {
        (void)osal_free_msg(OSAL_MSG_BOOTIN, msg);
        return rc;
    }
    return 0;
}

__attribute__((visibility("default")))
jint Java_org_gianthard_a7iisilentshutter_NativeBridge_dispatch(
    JNIEnv *env, jclass cls, jint op, jlong nonce)
{
    (void)env;
    (void)cls;
    return silentjni_dispatch_raw(op, nonce);
}
