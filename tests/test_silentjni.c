#include <stdint.h>

/* Freestanding Android API 16 test runner executed under Cortex-A9 QEMU with
 * ILCE-7M2 4.01 /system/bin/linker + /system/lib/libc.so + libsilentjni.so. */

extern void __libc_init(void *raw_args, void (*onexit)(void),
                        int (*slingshot)(int, char **, char **), void *structors);
extern void *dlopen(const char *filename, int flag);
extern void *dlsym(void *handle, const char *symbol);
extern int dlclose(void *handle);

typedef int (*jni_dispatch_fn)(void *env, void *cls, int32_t op, int64_t nonce);

extern uint32_t mock_last_alloc_q;
extern uint32_t mock_last_alloc_sz;
extern uint32_t mock_last_snd_q;
extern uint32_t mock_last_free_q;
extern uint32_t mock_last_tag;
extern char mock_last_cmd[300];
extern int mock_fail_alloc;
extern int mock_fail_snd;
extern int mock_free_called;

static int str_eq(const char *a, const char *b)
{
    unsigned i = 0;
    while (a[i] && b[i]) {
        if (a[i] != b[i]) return 0;
        ++i;
    }
    return a[i] == b[i];
}

static unsigned str_len(const char *s)
{
    unsigned n = 0;
    while (s[n]) ++n;
    return n;
}

__attribute__((used))
static int test_main(int argc, char **argv, char **envp)
{
    (void)argc;
    (void)argv;
    (void)envp;

    struct {
        int32_t op;
        int64_t nonce;
        const char *expected;
    } cases[10] = {
        {
            0, (int64_t)0x0123456789abcdefULL,
            "/android/data/lib/org.gianthard.a7iisilentshutter/lib/libsilentctl.so status "
            "/android/mnt/obb/a7iisilentshutter.status 0123456789abcdef"
        },
        {
            1, (int64_t)0xfedcba9876543210ULL,
            "/android/data/lib/org.gianthard.a7iisilentshutter/lib/libsilentctl.so off "
            "/android/mnt/obb/a7iisilentshutter.status fedcba9876543210"
        },
        {
            2, (int64_t)0x0000000000000001ULL,
            "/android/data/lib/org.gianthard.a7iisilentshutter/lib/libsilentctl.so on12 "
            "/android/mnt/obb/a7iisilentshutter.status 0000000000000001"
        },
        {
            3, (int64_t)0xa5a5a5a55a5a5a5aULL,
            "/android/data/lib/org.gianthard.a7iisilentshutter/lib/libsilentctl.so on14 "
            "/android/mnt/obb/a7iisilentshutter.status a5a5a5a55a5a5a5a"
        },
        {
            4, (int64_t)0x1122334455667788ULL,
            "/android/data/lib/org.gianthard.a7iisilentshutter/lib/libsilentctl.so on12s "
            "/android/mnt/obb/a7iisilentshutter.status 1122334455667788"
        },
        {
            5, (int64_t)0x8877665544332211ULL,
            "/android/data/lib/org.gianthard.a7iisilentshutter/lib/libsilentctl.so on14s "
            "/android/mnt/obb/a7iisilentshutter.status 8877665544332211"
        },
        {
            6, (int64_t)0x0f0e0d0c0b0a0908ULL,
            "/android/data/lib/org.gianthard.a7iisilentshutter/lib/libsilentctl.so syson "
            "/android/mnt/obb/a7iisilentshutter.status 0f0e0d0c0b0a0908"
        },
        {
            7, (int64_t)0x8090a0b0c0d0e0f0ULL,
            "/android/data/lib/org.gianthard.a7iisilentshutter/lib/libsilentctl.so sysoff "
            "/android/mnt/obb/a7iisilentshutter.status 8090a0b0c0d0e0f0"
        },
        {
            8, (int64_t)0xdeadbeefcafef00dULL,
            "/android/data/lib/org.gianthard.a7iisilentshutter/lib/libsilentctl.so shoff "
            "/android/mnt/obb/a7iisilentshutter.status deadbeefcafef00d"
        },
        {
            9, (int64_t)0x13579bdf2468ace0ULL,
            "/android/data/lib/org.gianthard.a7iisilentshutter/lib/libsilentctl.so exit "
            "/android/mnt/obb/a7iisilentshutter.status 13579bdf2468ace0"
        }
    };

    void *handle = dlopen("/system/lib/libsilentjni.so", 2 /* RTLD_NOW */);
    if (!handle) return 2;
    jni_dispatch_fn dispatch = (jni_dispatch_fn)dlsym(
        handle, "Java_org_gianthard_a7iisilentshutter_NativeBridge_dispatch");
    if (!dispatch) return 3;

    for (unsigned i = 0; i < 10u; ++i) {
        mock_last_tag = 0;
        mock_last_cmd[0] = '\0';
        int rc = dispatch(0, 0, cases[i].op, cases[i].nonce);
        if (rc != 0) return 10 + (int)i;
        if (mock_last_alloc_q != 0x0094020Au || mock_last_snd_q != 0x0094020Au)
            return 20 + (int)i;
        if (mock_last_tag != 0x00940005u)
            return 30 + (int)i;
        if (!str_eq(mock_last_cmd, cases[i].expected))
            return 40 + (int)i;
        unsigned len = str_len(mock_last_cmd);
        /* Must fit strictly inside bootin.elf's 255-byte strncpy limit */
        if (len >= 240u || mock_last_alloc_sz != 4u + len + 1u)
            return 50 + (int)i;
    }

    /* Negative tests: invalid op codes & zero nonce must reject without calling OSAL */
    mock_last_tag = 0;
    if (dispatch(0, 0, -1, 1) != -22) return 60;
    if (dispatch(0, 0, 10, 1) != -22) return 61;
    if (dispatch(0, 0, 0, 0) != -22) return 62;
    if (mock_last_tag != 0) return 63;

    /* OSAL alloc failure propagates cleanly */
    mock_fail_alloc = -12;
    if (dispatch(0, 0, 0, 7) != -12) return 70;
    mock_fail_alloc = 0;

    /* OSAL send failure frees allocated message buffer */
    mock_fail_snd = -5;
    mock_free_called = 0;
    if (dispatch(0, 0, 3, 9) != -5) return 71;
    if (mock_free_called != 1 || mock_last_free_q != 0x0094020Au) return 72;
    mock_fail_snd = 0;

    if (dlclose(handle) != 0) return 73;
    return 0;
}

__attribute__((used))
static void *structors[3] = { 0, 0, 0 };

__attribute__((naked))
void _start(void)
{
    __asm__ volatile(
        "mov r0, sp\n"
        "mov r1, #0\n"
        "ldr r2, 1f\n"
        "ldr r3, 2f\n"
        "b __libc_init\n"
        ".align 2\n"
        "1: .word test_main\n"
        "2: .word structors\n"
    );
}
