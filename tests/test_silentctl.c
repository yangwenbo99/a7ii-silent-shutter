#define _FILE_OFFSET_BITS 64
#define _GNU_SOURCE
#include <assert.h>
#include <fcntl.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define TEST_EIO    5
#define TEST_EFAULT 14
#define TEST_EINVAL 22

/* Auto-generated in temporary build workdir from pinned 4.01 av-cam.bin so
 * zero copyrighted firmware bytes are stored in the repository. */
#include "silentctl_test_slices.h"

static uid_t mock_geteuid(void);
static long mock_sysconf(int);
static int mock_open(const char *, int, ...);
static ssize_t mock_pread(int, void *, size_t, off_t);
static ssize_t mock_pwrite(int, const void *, size_t, off_t);
static int mock_close(int);
static void *mock_mmap(void *, size_t, int, int, int, off_t);
static int mock_munmap(void *, size_t);
static int mock_sched_getaffinity(pid_t, size_t, cpu_set_t *);
static int mock_sched_setaffinity(pid_t, size_t, const cpu_set_t *);
static long mock_cacheflush(uintptr_t, uintptr_t);

#define SILENTCTL_NO_MAIN 1
#define SILENT_ALLOW_ANY_TEST_STATUS_PATH 1
#define geteuid mock_geteuid
#define sysconf mock_sysconf
#define open mock_open
#define pread mock_pread
#define pwrite mock_pwrite
#define close mock_close
#define mmap mock_mmap
#define munmap mock_munmap
#define sched_getaffinity mock_sched_getaffinity
#define sched_setaffinity mock_sched_setaffinity
#define SILENT_CACHEFLUSH(s, e) mock_cacheflush((s), (e))
#include "../native/silentctl.c"
#undef geteuid
#undef sysconf
#undef open
#undef pread
#undef pwrite
#undef close
#undef mmap
#undef munmap
#undef sched_getaffinity
#undef sched_setaffinity
#undef SILENT_CACHEFLUSH

#include <stdarg.h>

enum { MOCK_MEM_FD = 77 };

static unsigned char ram_oril[64];
static unsigned char ram_bed8[64];
static unsigned char ram_sel_page[4096] __attribute__((aligned(4096)));
static unsigned char ram_tbl[16];
static unsigned char ram_h7a;
static unsigned char ram_h86;
static unsigned char arena_backing[65536] __attribute__((aligned(4096)));

static uid_t cur_euid;
static int fd_is_open, fd_writable, arena_mapped, page_mapped;
static uintptr_t arena_base, mapped_uaddr;
static unsigned online_cpu_mask, current_aff_mask, cacheflush_cpu_mask;
static unsigned pwrite_calls, fail_pwrite_at, fail_cacheflush;
static uint64_t write_history_pa[24];
static unsigned write_history_count;

static void reset_ram(void)
{
    memcpy(ram_oril, TEST_SC_ORIL_64, 64);
    memcpy(ram_bed8, TEST_SC_BED8_64, 64);
    memset(ram_sel_page, 0xaa, sizeof ram_sel_page);
    memcpy(ram_sel_page + 0x140u, TEST_SC_SEL_224, 224);
    memcpy(ram_tbl, TEST_SC_TBL_16, 16);
    ram_h7a = 0;
    ram_h86 = 0;
    cur_euid = 0;
    fd_is_open = fd_writable = arena_mapped = page_mapped = 0;
    /* Start arena at color 0x1000 (!= 0x2000) to verify VIPT color alignment */
    arena_base = (((uintptr_t)arena_backing + 0x3fffu) & ~(uintptr_t)0x3fffu) | 0x1000u;
    mapped_uaddr = 0;
    /* Simulate online CPUs {0, 2, 3} = 0xdu while caller starts restricted to 0x8u! */
    online_cpu_mask = 0xdu;
    current_aff_mask = 0x8u;
    cacheflush_cpu_mask = 0;
    pwrite_calls = fail_pwrite_at = fail_cacheflush = 0;
    write_history_count = 0;
}

static uid_t mock_geteuid(void) { return cur_euid; }
static long mock_sysconf(int name) { assert(name == _SC_PAGESIZE); return 4096; }

static int mock_open(const char *path, int flags, ...)
{
    if (strcmp(path, "/dev/mem") != 0) {
        mode_t mode = 0;
        if (flags & O_CREAT) {
            va_list ap;
            va_start(ap, flags);
            mode = (mode_t)va_arg(ap, unsigned);
            va_end(ap);
        }
        return openat(AT_FDCWD, path, flags, mode);
    }
    assert(!fd_is_open);
    /* Must NEVER pass O_SYNC on cached kernel DRAM */
    assert((flags & O_SYNC) == 0);
    assert(flags == O_RDONLY || flags == O_RDWR);
    fd_is_open = 1;
    fd_writable = (flags == O_RDWR);
    return MOCK_MEM_FD;
}

static int resolve_pa(uint64_t pa, size_t n, unsigned char **ptr_out, int is_write)
{
    assert((pa >> 32) == 0 && pa >= UINT64_C(0x83541000));
    if (pa >= SC_PA_ORIL && pa + n <= SC_PA_ORIL + 64u) {
        assert(!is_write);
        *ptr_out = ram_oril + (size_t)(pa - SC_PA_ORIL);
        return 1;
    }
    if (pa >= SC_PA_BED8 && pa + n <= SC_PA_BED8 + 64u) {
        assert(!is_write);
        *ptr_out = ram_bed8 + (size_t)(pa - SC_PA_BED8);
        return 1;
    }
    if (pa >= SC_PA_SEL_PG && pa + n <= SC_PA_SEL_PG + 4096u) {
        if (is_write) {
            assert((pa == SC_PA_B14 && n == 2u) ||
                   (pa == SC_PA_FF && n == 2u) ||
                   (pa == SC_PA_APSC && n == 2u));
        }
        *ptr_out = ram_sel_page + (size_t)(pa - SC_PA_SEL_PG);
        return 1;
    }
    if (pa >= SC_PA_TBL && pa + n <= SC_PA_TBL + 16u) {
        if (is_write) assert(pa == SC_PA_T0 && n == 4u);
        *ptr_out = ram_tbl + (size_t)(pa - SC_PA_TBL);
        return 1;
    }
    if (pa == SC_PA_H7A && n == 1u) {
        assert(!is_write);
        *ptr_out = &ram_h7a;
        return 1;
    }
    if (pa == SC_PA_H86 && n == 1u) {
        assert(!is_write);
        *ptr_out = &ram_h86;
        return 1;
    }
    assert(0);
    return 0;
}

static ssize_t mock_pread(int fd, void *buf, size_t n, off_t off)
{
    assert(fd == MOCK_MEM_FD && fd_is_open && off > 0);
    unsigned char *src = NULL;
    assert(resolve_pa((uint64_t)off, n, &src, 0));
    memcpy(buf, src, n);
    return (ssize_t)n;
}

static ssize_t mock_pwrite(int fd, const void *buf, size_t n, off_t off)
{
    assert(fd == MOCK_MEM_FD && fd_is_open && fd_writable && off > 0);
    ++pwrite_calls;
    if (fail_pwrite_at && pwrite_calls == fail_pwrite_at) {
        SC_ERRNO = TEST_EIO;
        return -1;
    }
    unsigned char *dst = NULL;
    assert(resolve_pa((uint64_t)off, n, &dst, 1));
    memcpy(dst, buf, n);
    if (write_history_count < 24u)
        write_history_pa[write_history_count++] = (uint64_t)off;
    return (ssize_t)n;
}

static int mock_close(int fd)
{
    if (fd != MOCK_MEM_FD) {
#ifdef __arm__
        return (int)syscall(6 /* __NR_close */, fd);
#else
        return (int)syscall(3 /* x86_64 __NR_close */, fd);
#endif
    }
    assert(fd_is_open && !arena_mapped && !page_mapped);
    fd_is_open = fd_writable = 0;
    return 0;
}

static void *mock_mmap(void *addr, size_t len, int prot, int flags, int fd, off_t off)
{
    if (flags == (MAP_PRIVATE | MAP_ANONYMOUS)) {
        assert(addr == NULL && len == 32768u && prot == PROT_NONE && fd == -1 && off == 0);
        assert(!arena_mapped);
        arena_mapped = 1;
        return (void *)arena_base;
    }
    assert(flags == (MAP_SHARED | MAP_FIXED) && len == 4096u);
    assert(prot == PROT_READ && fd == MOCK_MEM_FD && fd_is_open && fd_writable);
    assert((uint64_t)off == SC_PA_SEL_PG && arena_mapped && !page_mapped);
    uintptr_t u = (uintptr_t)addr;
    assert(u >= arena_base && u + 4096u <= arena_base + 32768u);
    assert((u & 0x3fffu) == SC_VIPT_COLOR);
    memcpy((void *)u, ram_sel_page, 4096u);
    page_mapped = 1;
    mapped_uaddr = u;
    return addr;
}

static int mock_munmap(void *addr, size_t len)
{
    assert(arena_mapped && (uintptr_t)addr == arena_base && len == 32768u);
    arena_mapped = 0;
    page_mapped = 0;
    mapped_uaddr = 0;
    return 0;
}

static int mock_sched_getaffinity(pid_t pid, size_t sz, cpu_set_t *set)
{
    assert(pid == 0 && sz == sizeof(*set));
    CPU_ZERO(set);
    for (unsigned c = 0; c < 4u; ++c)
        if (current_aff_mask & (1u << c)) CPU_SET(c, set);
    return 0;
}

static int mock_sched_setaffinity(pid_t pid, size_t sz, const cpu_set_t *set)
{
    assert(pid == 0 && sz == sizeof(*set));
    unsigned m = 0;
    for (unsigned c = 0; c < 4u; ++c)
        if (CPU_ISSET(c, set)) m |= (1u << c);
    if (m == 0 || (m & ~online_cpu_mask) != 0) {
        SC_ERRNO = TEST_EINVAL;
        return -1;
    }
    current_aff_mask = m;
    return 0;
}

static long mock_cacheflush(uintptr_t start, uintptr_t end)
{
    assert(page_mapped && start == mapped_uaddr && end == mapped_uaddr + 4096u);
    assert((start & 0x3fffu) == SC_VIPT_COLOR);
    if (fail_cacheflush) {
        SC_ERRNO = TEST_EFAULT;
        return -1;
    }
    cacheflush_cpu_mask |= current_aff_mask;
    return 0;
}

int main(void)
{
    /* 0. NIST SHA-256 + real firmware guard slice test */
    unsigned char d[32];
    static const unsigned char abc_sha[32] = {
        0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,
        0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad
    };
    silent_sha256((const unsigned char *)"abc", 3u, d);
    assert(memcmp(d, abc_sha, 32) == 0);
    silent_sha256(TEST_SC_ORIL_64, 64u, d);
    assert(memcmp(d, SC_SHA_ORIL, 32) == 0);

    /* 1. Read-only status on STOCK RAM */
    reset_ram();
    struct silent_run r;
    assert(silent_execute(&r, SILENT_OP_STATUS) == SC_OK);
    assert(r.state == SILENT_STATE_STOCK && r.t0 == 0u &&
           r.b14 == 0xd025u && r.ff == 0x204eu && r.apsc == 0x204fu);
    assert(!fd_is_open && pwrite_calls == 0);

    /* 2. Enable 12-bit Silent (SILENT_OP_ON12): patches .text FIRST, flushes ALL
     * online CPUs (0xd, breaking out of initial 0x8 taskset!), restores 0x8 affinity,
     * THEN writes T0 = 2 */
    assert(silent_execute(&r, SILENT_OP_ON12) == SC_OK);
    assert(r.state == SILENT_STATE_SILENT12 && r.t0 == 2u &&
           r.b14 == 0xd025u && r.ff == 0x200bu && r.apsc == 0x2035u);
    assert(r.flushed_cpus == 0xdu && cacheflush_cpu_mask == 0xdu);
    assert(current_aff_mask == 0x8u && !fd_is_open && !arena_mapped);
    assert(write_history_count == 4u);
    assert(write_history_pa[0] == SC_PA_B14 &&
           write_history_pa[1] == SC_PA_FF &&
           write_history_pa[2] == SC_PA_APSC &&
           write_history_pa[3] == SC_PA_T0);

    /* 3. Upgrade live 12-bit Silent -> 14-bit Silent (SILENT_OP_ON14) */
    cacheflush_cpu_mask = 0;
    assert(silent_execute(&r, SILENT_OP_ON14) == SC_OK);
    assert(r.state == SILENT_STATE_SILENT14 && r.t0 == 2u &&
           r.b14 == 0xbf00u && r.ff == 0x200bu && r.apsc == 0x2035u);
    assert(r.flushed_cpus == 0xdu && cacheflush_cpu_mask == 0xdu);
    assert(silent_execute(&r, SILENT_OP_STATUS) == SC_OK && r.state == SILENT_STATE_SILENT14);

    /* 4. Downgrade live 14-bit Silent -> 12-bit Silent (SILENT_OP_ON12) */
    assert(silent_execute(&r, SILENT_OP_ON12) == SC_OK);
    assert(r.state == SILENT_STATE_SILENT12 && r.b14 == 0xd025u);

    /* 5. Direct STOCK -> 14-bit Silent -> STOCK (verifying T0=0 restored FIRST) */
    assert(silent_execute(&r, SILENT_OP_OFF) == SC_OK && r.state == SILENT_STATE_STOCK);
    assert(silent_execute(&r, SILENT_OP_ON14) == SC_OK && r.state == SILENT_STATE_SILENT14);
    write_history_count = 0;
    assert(silent_execute(&r, SILENT_OP_OFF) == SC_OK);
    assert(r.state == SILENT_STATE_STOCK && r.t0 == 0u &&
           r.b14 == 0xd025u && r.ff == 0x204eu && r.apsc == 0x204fu);
    assert(write_history_count == 4u);
    assert(write_history_pa[0] == SC_PA_T0 &&
           write_history_pa[1] == SC_PA_B14 &&
           write_history_pa[2] == SC_PA_FF &&
           write_history_pa[3] == SC_PA_APSC);
    assert(memcmp(ram_sel_page + 0x140u, TEST_SC_SEL_224, 224) == 0);
    assert(memcmp(ram_tbl, TEST_SC_TBL_16, 16) == 0);

    /* 6. Partial state ({t0=0, b14=0xbf00, ff=0x204e, apsc=0x204f}) is rejected
     * by STATUS/ON12/ON14 without writing, and healed back to STOCK by OFF! */
    reset_ram();
    ram_sel_page[0x140u + 0x12u] = 0x00u;
    ram_sel_page[0x140u + 0x13u] = 0xbfu;
    assert(silent_execute(&r, SILENT_OP_STATUS) == SC_REJECTED && pwrite_calls == 0);
    assert(silent_execute(&r, SILENT_OP_ON14) == SC_REJECTED && pwrite_calls == 0);
    assert(silent_execute(&r, SILENT_OP_OFF) == SC_OK && r.state == SILENT_STATE_STOCK);
    assert(memcmp(ram_sel_page + 0x140u, TEST_SC_SEL_224, 224) == 0);

    /* 7. Mid-write / cacheflush failure triggers best-effort rollback to STOCK */
    reset_ram();
    fail_cacheflush = 1;
    assert(silent_execute(&r, SILENT_OP_ON14) == SC_REJECTED);
    assert(memcmp(ram_sel_page + 0x140u, TEST_SC_SEL_224, 224) == 0);
    assert(memcmp(ram_tbl, TEST_SC_TBL_16, 16) == 0);

    reset_ram();
    fail_pwrite_at = 4; /* Fail on .rodata T0 write after .text + cacheflush */
    assert(silent_execute(&r, SILENT_OP_ON14) == SC_REJECTED);
    assert(memcmp(ram_sel_page + 0x140u, TEST_SC_SEL_224, 224) == 0);
    assert(memcmp(ram_tbl, TEST_SC_TBL_16, 16) == 0);

    /* 8. Fail-closed checks: firmware mismatch, unknown site byte, H[0x86]!=0, non-root */
    reset_ram();
    ram_oril[4] ^= 0xffu;
    assert(silent_execute(&r, SILENT_OP_ON12) == SC_REJECTED && pwrite_calls == 0);

    reset_ram();
    ram_sel_page[0x140u + 0x12u] = 0x99u;
    assert(silent_execute(&r, SILENT_OP_OFF) == SC_REJECTED && pwrite_calls == 0);

    reset_ram();
    ram_h86 = 1u;
    assert(silent_execute(&r, SILENT_OP_ON12) == SC_REJECTED && pwrite_calls == 0);

    reset_ram();
    cur_euid = 1000u;
    assert(silent_execute(&r, SILENT_OP_STATUS) == SC_REJECTED && !fd_is_open);

    /* 9. Atomic status-file CLI mode with NONCE verification */
    reset_ram();
    char status_path[128];
    snprintf(status_path, sizeof status_path, "/tmp/silentctl_test_%d.status", (int)getpid());
    (void)unlink(status_path);
    char *argv_on14[] = { "libsilentctl.so", "on14", status_path, "0123456789abcdef", NULL };
    assert(silentctl_main(4, argv_on14) == SC_OK);

    FILE *fp = fopen(status_path, "rb");
    assert(fp != NULL);
    char line[256] = {0};
    assert(fgets(line, sizeof line, fp) != NULL);
    fclose(fp);
    (void)unlink(status_path);
    assert(strstr(line, "NONCE=0123456789abcdef OK=1 RC=0 STATE=SILENT14 ") == line);
    assert(strstr(line, "B14=0xbf00 H7A=0x00 H86=0x00 CPUS=0xd\n") != NULL);

    /* Invalid nonce rejected */
    char *argv_bad[] = { "libsilentctl.so", "status", status_path, "NOT_HEX16", NULL };
    assert(silentctl_main(4, argv_bad) == SC_BAD_ARGS);

    printf("PASS: test_silentctl (4-site SHA-256 guards, VIPT 0x2000 SMP cacheflush, 12/14-bit & atomic IPC)\n");
    return 0;
}
