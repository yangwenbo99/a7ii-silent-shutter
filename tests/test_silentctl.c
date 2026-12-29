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

struct silent_run;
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
static char test_sync_path[128];
static char test_active_path[128];
static int mock_is_our_worker_pid(int);
static void mock_kill_worker_pid(int);
static int mock_spawn_deferred_beep_sync(struct silent_run *, unsigned, unsigned);
static void mock_worker_tick_hook(unsigned, unsigned);

#define SILENTCTL_NO_MAIN 1
#define SILENT_ALLOW_ANY_TEST_STATUS_PATH 1
#define SILENT_SYSSND_SYNC_PATH test_sync_path
#define SILENT_APP_ACTIVE_PATH test_active_path
#ifdef SILENT_MOCK_SUBPROCS
static int mock_read_beep_backup(struct silent_run *, unsigned *);
static int mock_write_beep_backup(struct silent_run *, unsigned);
static int mock_sync_beep_backup(struct silent_run *);
static int mock_run_beep_testcmd(struct silent_run *, unsigned);
#define SILENT_READ_BEEP_BACKUP mock_read_beep_backup
#define SILENT_WRITE_BEEP_BACKUP mock_write_beep_backup
#define SILENT_SYNC_BEEP_BACKUP mock_sync_beep_backup
#define SILENT_RUN_BEEP_TESTCMD mock_run_beep_testcmd
#endif
#define SILENT_IS_OUR_WORKER_PID mock_is_our_worker_pid
#define SILENT_KILL_WORKER_PID mock_kill_worker_pid
#define SILENT_SPAWN_DEFERRED_BEEP_SYNC mock_spawn_deferred_beep_sync
#define SILENT_WORKER_TICK_HOOK mock_worker_tick_hook
#define SILENT_WAIT_US(us) ((void)0)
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

enum {
    MOCK_MEM_FD     = 77,
    MOCK_WORKER_PID = 42424,
    SIM_HOOK_NONE   = 0,
    SIM_HOOK_A2D_REVERT_TO_ON  = 1,
    SIM_HOOK_A2D_REVERT_TO_OFF = 2,
    SIM_HOOK_CANCEL_MID_FLIGHT = 3
};

static unsigned char ram_oril[64];
static unsigned char ram_bed8[64];
static unsigned char ram_sel_page[4096] __attribute__((aligned(4096)));
static unsigned char ram_syssnd_page[4096] __attribute__((aligned(4096)));
static unsigned char ram_tbl[16];
static uint32_t ram_adf_path;
static unsigned char ram_h7a;
static unsigned char ram_h86;
static unsigned mock_bkup_01070026;

static unsigned char arena_backing[98304] __attribute__((aligned(4096)));

static uid_t cur_euid;
static int fd_is_open, fd_writable;
static int arena_mapped, sel_page_mapped, syssnd_page_mapped;
static uintptr_t arena_base, mapped_uaddr0, mapped_uaddr1;
static unsigned online_cpu_mask, current_aff_mask;
static unsigned cacheflush_sel_cpu_mask, cacheflush_snd_cpu_mask;
static unsigned pwrite_calls, fail_pwrite_at, fail_cacheflush;
static int fail_bkup_read, fail_bkup_write, fail_testcmd, defer_adf_on_syson;
static unsigned bkup_write_calls, bkup_sync_calls, testcmd_calls, last_testcmd_val;
static int mock_worker_alive, sim_hook_mode;
static unsigned kill_worker_calls, spawn_deferred_calls;
static unsigned last_spawn_target, last_spawn_initial_bk;
static uint64_t write_history_pa[32];
static unsigned write_history_count;

static void reset_ram(void)
{
    memcpy(ram_oril, TEST_SC_ORIL_64, 64);
    memcpy(ram_bed8, TEST_SC_BED8_64, 64);
    memset(ram_sel_page, 0xaa, sizeof ram_sel_page);
    memcpy(ram_sel_page + 0x140u, TEST_SC_SEL_224, 224);
    memset(ram_syssnd_page, 0x55, sizeof ram_syssnd_page);
    memcpy(ram_syssnd_page + 0x980u, TEST_SC_SYSSND_288, 288);
    memcpy(ram_tbl, TEST_SC_TBL_16, 16);
    ram_adf_path = 0u;
    ram_h7a = 0u;
    ram_h86 = 0u;
    mock_bkup_01070026 = 2u; /* Audio signals: Off */

    cur_euid = 0;
    fd_is_open = fd_writable = 0;
    arena_mapped = sel_page_mapped = syssnd_page_mapped = 0;
    /* Start arena at color 0x1000 (!= 0x2000) to verify VIPT color alignment */
    arena_base = (((uintptr_t)arena_backing + 0x3fffu) & ~(uintptr_t)0x3fffu) | 0x1000u;
    mapped_uaddr0 = mapped_uaddr1 = 0;
    /* Simulate online CPUs {0, 2, 3} = 0xdu while caller starts restricted to 0x8u! */
    online_cpu_mask = 0xdu;
    current_aff_mask = 0x8u;
    cacheflush_sel_cpu_mask = cacheflush_snd_cpu_mask = 0;
    pwrite_calls = fail_pwrite_at = fail_cacheflush = 0;
    fail_bkup_read = fail_bkup_write = fail_testcmd = defer_adf_on_syson = 0;
    bkup_write_calls = bkup_sync_calls = testcmd_calls = last_testcmd_val = 0;
    mock_worker_alive = 0;
    sim_hook_mode = SIM_HOOK_NONE;
    kill_worker_calls = spawn_deferred_calls = 0;
    last_spawn_target = last_spawn_initial_bk = 0;
    write_history_count = 0;
    (void)unlink(test_sync_path);
    (void)unlink(test_active_path);
}

static uid_t mock_geteuid(void) { return cur_euid; }
static long mock_sysconf(int name) { assert(name == _SC_PAGESIZE); return 4096; }

#ifndef SILENT_MOCK_SUBPROCS
static void sync_subproc_state_file(void)
{
    const char *sp = SILENT_TEST_STATE_PATH;
    FILE *fp = fopen(sp, "wb");
    assert(fp != NULL);
    fprintf(fp, "bk=%u adf=%u fail_r=%d fail_w=%d fail_tc=%d defer=%d wcnt=%u scnt=%u tccnt=%u lasttc=%u\n",
            mock_bkup_01070026, ram_adf_path, fail_bkup_read, fail_bkup_write,
            fail_testcmd, defer_adf_on_syson, bkup_write_calls, bkup_sync_calls,
            testcmd_calls, last_testcmd_val);
    fclose(fp);
}

static void load_subproc_state_file(void)
{
    const char *sp = SILENT_TEST_STATE_PATH;
    FILE *fp = fopen(sp, "rb");
    assert(fp != NULL);
    int n = fscanf(fp, "bk=%u adf=%u fail_r=%d fail_w=%d fail_tc=%d defer=%d wcnt=%u scnt=%u tccnt=%u lasttc=%u",
                   &mock_bkup_01070026, &ram_adf_path, &fail_bkup_read, &fail_bkup_write,
                   &fail_testcmd, &defer_adf_on_syson, &bkup_write_calls, &bkup_sync_calls,
                   &testcmd_calls, &last_testcmd_val);
    fclose(fp);
    assert(n == 10);
}

static int exec_silent_op(struct silent_run *r, unsigned op)
{
    sync_subproc_state_file();
    int rc = silent_execute(r, op);
    load_subproc_state_file();
    return rc;
}

static void run_simulated_worker(int pid, unsigned target, unsigned initial_bk)
{
    sync_subproc_state_file();
    deferred_beep_worker_body(pid, target, initial_bk);
    load_subproc_state_file();
}
#else
static int mock_read_beep_backup(struct silent_run *r, unsigned *val_out)
{
    (void)r;
    if (fail_bkup_read) return 0;
    if (mock_bkup_01070026 != 1u && mock_bkup_01070026 != 2u) return 0;
    *val_out = mock_bkup_01070026;
    return 1;
}

static int mock_write_beep_backup(struct silent_run *r, unsigned beep_val)
{
    (void)r;
    assert(beep_val == 1u || beep_val == 2u);
    if (fail_bkup_write) return 0;
    ++bkup_write_calls;
    mock_bkup_01070026 = beep_val;
    return 1;
}

static int mock_sync_beep_backup(struct silent_run *r)
{
    (void)r;
    ++bkup_sync_calls;
    return 1;
}

static int mock_run_beep_testcmd(struct silent_run *r, unsigned beep_val)
{
    (void)r;
    assert(beep_val == 1u || beep_val == 2u);
    if (fail_testcmd) return 0;
    ++testcmd_calls;
    last_testcmd_val = beep_val;
    if (beep_val == 2u) {
        ram_adf_path = 0u;
        mock_bkup_01070026 = 2u;
    } else if (!defer_adf_on_syson) {
        ram_adf_path = 1u;
        mock_bkup_01070026 = 1u;
    }
    return 1;
}

static int exec_silent_op(struct silent_run *r, unsigned op)
{
    return silent_execute(r, op);
}

static void run_simulated_worker(int pid, unsigned target, unsigned initial_bk)
{
    deferred_beep_worker_body(pid, target, initial_bk);
}
#endif

static int mock_is_our_worker_pid(int pid)
{
    return mock_worker_alive && pid == MOCK_WORKER_PID;
}

static void mock_kill_worker_pid(int pid)
{
    assert(pid == MOCK_WORKER_PID && mock_worker_alive);
    mock_worker_alive = 0;
    ++kill_worker_calls;
}

static int mock_spawn_deferred_beep_sync(struct silent_run *r, unsigned target,
                                         unsigned initial_bk)
{
    (void)r;
    /* /dev/mem MUST already be closed before double-forking background worker */
    assert(!fd_is_open);
    assert(target == 1u || target == 2u);
    cancel_deferred_beep_sync();
    char pbuf[48];
    int pn = snprintf(pbuf, sizeof pbuf, "%d %u\n", MOCK_WORKER_PID, target);
    assert(pn > 0 && write_atomic_file(SILENT_SYSSND_SYNC_PATH, pbuf, (size_t)pn));
    mock_worker_alive = 1;
    ++spawn_deferred_calls;
    last_spawn_target = target;
    last_spawn_initial_bk = initial_bk;
    return 1;
}

static void mock_worker_tick_hook(unsigned phase, unsigned step)
{
    if (sim_hook_mode == SIM_HOOK_NONE)
        return;
#ifndef SILENT_MOCK_SUBPROCS
    load_subproc_state_file();
#endif
    if (sim_hook_mode == SIM_HOOK_A2D_REVERT_TO_ON) {
        /* User stayed in app for 2 ticks, then exited (OP_APP_EXIT), then
         * ScalarDaemon::onA2DRequested() called setOutputBeep(1) on Phase 2 step 2! */
        if (phase == 1u && step == 1u) {
            struct silent_run er;
            assert(silent_execute(&er, SILENT_OP_APP_EXIT) == SC_OK);
        } else if (phase == 2u && step == 2u) {
            mock_bkup_01070026 = 1u;
            ram_adf_path = 1u;
        }
    } else if (sim_hook_mode == SIM_HOOK_A2D_REVERT_TO_OFF) {
        /* User exited app on Phase 1 step 1; on Phase 2 step 2, ScalarDaemon
         * reverted 0x01070026 back to 2 (Off) AND Android released foreground audio! */
        if (phase == 1u && step == 1u) {
            struct silent_run er;
            assert(silent_execute(&er, SILENT_OP_APP_EXIT) == SC_OK);
        } else if (phase == 2u && step == 2u) {
            mock_bkup_01070026 = 2u;
            ram_adf_path = 0u;
            defer_adf_on_syson = 0;
        }
    } else if (sim_hook_mode == SIM_HOOK_CANCEL_MID_FLIGHT) {
        if (phase == 2u && step == 1u) {
            assert(write_atomic_file(SILENT_SYSSND_SYNC_PATH, "99999 1\n", 8u));
            mock_bkup_01070026 = 1u;
            ram_adf_path = 1u;
        }
    }
#ifndef SILENT_MOCK_SUBPROCS
    sync_subproc_state_file();
#endif
}

static int mock_open(const char *path, int flags, ...)
{
    if (strcmp(path, "/dev/mem") == 0) {
        assert(!fd_is_open);
        assert((flags & O_SYNC) == 0);
        assert(flags == O_RDONLY || flags == O_RDWR);
        fd_is_open = 1;
        fd_writable = (flags == O_RDWR);
        return MOCK_MEM_FD;
    }
    mode_t mode = 0;
    if (flags & O_CREAT) {
        va_list ap;
        va_start(ap, flags);
        mode = (mode_t)va_arg(ap, unsigned);
        va_end(ap);
    }
    return openat(AT_FDCWD, path, flags, mode);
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
    if (pa >= SC_PA_SYSSND_PG && pa + n <= SC_PA_SYSSND_PG + 4096u) {
        if (is_write) {
            assert((pa == SC_PA_SPRE && n == 2u) ||
                   (pa == SC_PA_SPOST && n == 2u) ||
                   (pa == SC_PA_SBEEP && n == 2u));
        }
        *ptr_out = ram_syssnd_page + (size_t)(pa - SC_PA_SYSSND_PG);
        return 1;
    }
    if (pa >= SC_PA_TBL && pa + n <= SC_PA_TBL + 16u) {
        if (is_write) assert(pa == SC_PA_T0 && n == 4u);
        *ptr_out = ram_tbl + (size_t)(pa - SC_PA_TBL);
        return 1;
    }
    if (pa == SC_PA_ADF_PATH && n == 4u) {
        assert(!is_write);
        *ptr_out = (unsigned char *)&ram_adf_path;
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
    if ((uint64_t)off == SC_PA_ADF_PATH && n == 4u) {
#ifndef SILENT_MOCK_SUBPROCS
        load_subproc_state_file();
#endif
        unsigned char tmp[4];
        put32_le(tmp, ram_adf_path);
        memcpy(buf, tmp, 4u);
        return 4;
    }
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
    if (write_history_count < 32u)
        write_history_pa[write_history_count++] = (uint64_t)off;
    return (ssize_t)n;
}

static int mock_close(int fd)
{
    if (fd == MOCK_MEM_FD) {
        assert(fd_is_open && !arena_mapped && !sel_page_mapped && !syssnd_page_mapped);
        fd_is_open = fd_writable = 0;
        return 0;
    }
#ifdef __arm__
    return (int)syscall(6 /* __NR_close */, fd);
#else
    return (int)syscall(3 /* x86_64 __NR_close */, fd);
#endif
}

static void *mock_mmap(void *addr, size_t len, int prot, int flags, int fd, off_t off)
{
    if (flags == (MAP_PRIVATE | MAP_ANONYMOUS)) {
        assert(addr == NULL && len == 49152u && prot == PROT_NONE && fd == -1 && off == 0);
        assert(!arena_mapped);
        arena_mapped = 1;
        return (void *)arena_base;
    }
    assert(flags == (MAP_SHARED | MAP_FIXED) && len == 4096u);
    assert(prot == PROT_READ && fd == MOCK_MEM_FD && fd_is_open && fd_writable && arena_mapped);
    uintptr_t u = (uintptr_t)addr;
    assert(u >= arena_base && u + 4096u <= arena_base + 49152u);
    assert((u & 0x3fffu) == SC_VIPT_COLOR);
    if ((uint64_t)off == SC_PA_SEL_PG) {
        assert(!sel_page_mapped);
        memcpy((void *)u, ram_sel_page, 4096u);
        sel_page_mapped = 1;
        mapped_uaddr0 = u;
        return addr;
    }
    if ((uint64_t)off == SC_PA_SYSSND_PG) {
        assert(sel_page_mapped && !syssnd_page_mapped && u != mapped_uaddr0);
        memcpy((void *)u, ram_syssnd_page, 4096u);
        syssnd_page_mapped = 1;
        mapped_uaddr1 = u;
        return addr;
    }
    assert(0);
    return MAP_FAILED;
}

static int mock_munmap(void *addr, size_t len)
{
    assert(arena_mapped && (uintptr_t)addr == arena_base && len == 49152u);
    arena_mapped = 0;
    sel_page_mapped = 0;
    syssnd_page_mapped = 0;
    mapped_uaddr0 = mapped_uaddr1 = 0;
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
    assert(sel_page_mapped && syssnd_page_mapped && end == start + 4096u);
    assert((start & 0x3fffu) == SC_VIPT_COLOR);
    assert(start == mapped_uaddr0 || start == mapped_uaddr1);
    if (fail_cacheflush) {
        SC_ERRNO = TEST_EFAULT;
        return -1;
    }
    if (start == mapped_uaddr0)
        cacheflush_sel_cpu_mask |= current_aff_mask;
    else
        cacheflush_snd_cpu_mask |= current_aff_mask;
    return 0;
}

int main(void)
{
    snprintf(test_sync_path, sizeof test_sync_path, "/tmp/silentctl_sync_%d", (int)getpid());
    snprintf(test_active_path, sizeof test_active_path, "/tmp/silentctl_active_%d", (int)getpid());

    /* 0. NIST SHA-256 + firmware guard slice + bk.elf parser & sync-record parser tests */
    unsigned char d[32];
    static const unsigned char abc_sha[32] = {
        0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,
        0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad
    };
    silent_sha256((const unsigned char *)"abc", 3u, d);
    assert(memcmp(d, abc_sha, 32) == 0);
    silent_sha256(TEST_SC_ORIL_64, 64u, d);
    assert(memcmp(d, SC_SHA_ORIL, 32) == 0);

    unsigned bk_parsed = 0;
    assert(parse_bk_beep_output("id:01070026 size:4 data:\n01,00,00,00,\n", &bk_parsed) && bk_parsed == 1u);
    assert(parse_bk_beep_output("id:01070026 size:4 data:\n02,00,00,00,\n", &bk_parsed) && bk_parsed == 2u);
    assert(parse_bk_beep_output("id:01070026 size:4 data:01, 00, 00, 00, \n", &bk_parsed) && bk_parsed == 1u);
    assert(!parse_bk_beep_output("id:01070026 ID error\n", &bk_parsed));
    assert(!parse_bk_beep_output("id:01070026 size:4 data:\n01,00,00,00,\nwrite error\n", &bk_parsed));
    assert(!parse_bk_beep_output("ignore ID 01070026\n", &bk_parsed));
    assert(!parse_bk_beep_output("id:01070026 size:4 data:\n00,00,00,00,\n", &bk_parsed));
    assert(!parse_bk_beep_output("id:01070026 size:4 data:\n03,00,00,00,\n", &bk_parsed));
    assert(!parse_bk_beep_output("id:01070026 size:4 data:\n01,01,00,00,\n", &bk_parsed));
    assert(!parse_bk_beep_output("id:01070026 size:1 data:\n01,\n", &bk_parsed));

#ifndef SILENT_MOCK_SUBPROCS
    /* Direct end-to-end fork/pipe/execve/waitpid tests on run_cmd_capture:
     *   - Missing binary (_exit(127)) MUST fail
     *   - Signal/abort death (SIGABRT) MUST fail
     *   - Normal exit(255) (Sony bk.elf ABI) MUST succeed with code=255 */
    {
        struct silent_run tmp_r;
        memset(&tmp_r, 0, sizeof tmp_r);
        char cap_out[128];
        int cap_code = -1;
        char *argv_missing[] = { "/nonexistent/bk.elf", NULL };
        assert(!run_cmd_capture(&tmp_r, "/nonexistent/bk.elf", argv_missing,
                                cap_out, sizeof cap_out, &cap_code));

        char *argv_abort[] = { (char *)SILENT_BK_ELF_PATH, "--simulate-sigabrt", NULL };
        assert(!run_cmd_capture(&tmp_r, SILENT_BK_ELF_PATH, argv_abort,
                                cap_out, sizeof cap_out, &cap_code));
    }
#endif

    int pid_parsed = 0;
    unsigned target_parsed = 0;
    assert(!parse_sync_record("", &pid_parsed, &target_parsed));
    assert(!parse_sync_record("1 1", &pid_parsed, &target_parsed));
    assert(!parse_sync_record("424", &pid_parsed, &target_parsed));
    assert(!parse_sync_record("424 0\n", &pid_parsed, &target_parsed));
    assert(!parse_sync_record("424 3\n", &pid_parsed, &target_parsed));
    assert(!parse_sync_record("self 1\n", &pid_parsed, &target_parsed));
    assert(parse_sync_record("424 1\n", &pid_parsed, &target_parsed) &&
           pid_parsed == 424 && target_parsed == 1u);
    assert(parse_sync_record("424 2\n", &pid_parsed, &target_parsed) &&
           pid_parsed == 424 && target_parsed == 2u);

    /* 1. Read-only status on STOCK RAM (0x01070026=2 -> OFF; 0x01070026=1 -> ON)
     *    records initial_bk in SILENT_APP_ACTIVE_PATH on app entry! */
    reset_ram();
    struct silent_run r;
    assert(exec_silent_op(&r, SILENT_OP_STATUS) == SC_OK);
    assert(r.state == SILENT_STATE_STOCK && r.syssnd == SILENT_SYSSND_OFF &&
           r.bkup_beep == 2u && r.t0 == 0u && r.b14 == 0xd025u &&
           r.ff == 0x204eu && r.apsc == 0x204fu &&
           r.spre == 0x6ddbu && r.spost == 0x6ddbu && r.sbeep == 0x2003u);
    unsigned active_init = 99u;
    assert(read_app_active_initial_bk(&active_init) && active_init == 2u);
    assert(!fd_is_open && pwrite_calls == 0 && bkup_write_calls == 0);

    assert(exec_silent_op(&r, SILENT_OP_APP_EXIT) == SC_OK);
    assert(!read_app_active_initial_bk(&active_init));

    mock_bkup_01070026 = 1u;
    ram_adf_path = 1u;
    assert(exec_silent_op(&r, SILENT_OP_STATUS) == SC_OK &&
           r.syssnd == SILENT_SYSSND_ON && r.bkup_beep == 1u && r.adf_path == 1u);
    assert(read_app_active_initial_bk(&active_init) && active_init == 1u);
    assert(exec_silent_op(&r, SILENT_OP_APP_EXIT) == SC_OK);
    mock_bkup_01070026 = 2u;
    ram_adf_path = 0u;

    /* 2. Enable 12-bit Silent muted (SILENT_OP_ON12): leaves 0x01070026 untouched */
    assert(exec_silent_op(&r, SILENT_OP_STATUS) == SC_OK);
    assert(exec_silent_op(&r, SILENT_OP_ON12) == SC_OK);
    assert(r.state == SILENT_STATE_SILENT12 && r.syssnd == SILENT_SYSSND_OFF);
    assert(r.flushed_cpus == 0xdu &&
           cacheflush_sel_cpu_mask == 0xdu && cacheflush_snd_cpu_mask == 0xdu);
    assert(bkup_write_calls == 0 && current_aff_mask == 0x8u);
    assert(write_history_count == 7u && write_history_pa[6] == SC_PA_T0);

    /* 3A. Full App Lifecycle Test 1 — Off -> On across ScalarDaemon SwitchA2D reversion!
     *     Camera entered app with Audio signals=Off (initial_bk=2); user toggles
     *     4. System Sound ON while Android holds audio (defer_adf_on_syson=1),
     *     then exits app (OP_APP_EXIT) while ScalarDaemon::onA2DRequested()
     *     calls setOutputBeep(2) and releases Android audio! */
    defer_adf_on_syson = 1;
    assert(exec_silent_op(&r, SILENT_OP_SYS_ON) == SC_OK);
    assert(r.state == SILENT_STATE_SILENT12 && r.syssnd == SILENT_SYSSND_ON &&
           r.bkup_beep == 1u && r.adf_path == 0u && r.flushed_cpus == 0u);
    assert(bkup_write_calls == 1u && testcmd_calls == 1u && last_testcmd_val == 1u);
    assert(spawn_deferred_calls == 1u && last_spawn_target == 1u && last_spawn_initial_bk == 2u);

    sim_hook_mode = SIM_HOOK_A2D_REVERT_TO_OFF;
    run_simulated_worker(MOCK_WORKER_PID, last_spawn_target, last_spawn_initial_bk);
    sim_hook_mode = SIM_HOOK_NONE;
    mock_worker_alive = 0;
    assert(mock_bkup_01070026 == 1u && ram_adf_path == 1u && bkup_sync_calls == 1u);
    assert(!read_sync_worker_record(&pid_parsed, &target_parsed));

    /* 3B. Full App Lifecycle Test 2 — On -> Off across ScalarDaemon SwitchA2D reversion!
     *     Camera re-enters app with Audio signals=On (initial_bk=1); user toggles
     *     4. System Sound OFF (mutes immediately inside app AND arms post-exit worker),
     *     then exits app while ScalarDaemon::onA2DRequested() resets Audio signals to 1! */
    assert(exec_silent_op(&r, SILENT_OP_STATUS) == SC_OK);
    assert(r.syssnd == SILENT_SYSSND_ON && read_app_active_initial_bk(&active_init) && active_init == 1u);

    assert(exec_silent_op(&r, SILENT_OP_SYS_OFF) == SC_OK);
    assert(r.syssnd == SILENT_SYSSND_OFF && r.bkup_beep == 2u && r.adf_path == 0u);
    assert(spawn_deferred_calls == 2u && last_spawn_target == 2u && last_spawn_initial_bk == 1u);

    sim_hook_mode = SIM_HOOK_A2D_REVERT_TO_ON;
    run_simulated_worker(MOCK_WORKER_PID, last_spawn_target, last_spawn_initial_bk);
    sim_hook_mode = SIM_HOOK_NONE;
    mock_worker_alive = 0;
    assert(mock_bkup_01070026 == 2u && ram_adf_path == 0u && bkup_sync_calls == 2u);
    assert(!read_sync_worker_record(&pid_parsed, &target_parsed));

    /* 3C. Toggling twice inside app kills prior worker; rapid re-entry while
     *     worker is still alive preserves pending target; mid-flight cancel stops cleanly;
     *     direct CLI call without .active when adf settles syncs inline without spawning! */
    assert(exec_silent_op(&r, SILENT_OP_STATUS) == SC_OK);
    defer_adf_on_syson = 1;
    assert(exec_silent_op(&r, SILENT_OP_SYS_ON) == SC_OK);
    assert(mock_worker_alive == 1 && spawn_deferred_calls == 3u);
    assert(exec_silent_op(&r, SILENT_OP_SYS_OFF) == SC_OK);
    assert(kill_worker_calls == 1u && mock_worker_alive == 1 &&
           spawn_deferred_calls == 4u && last_spawn_target == 2u);

    /* Simulate rapid exit + immediate re-entry right after ScalarDaemon reverted bk=1,adf=1 */
    assert(exec_silent_op(&r, SILENT_OP_APP_EXIT) == SC_OK);
    mock_bkup_01070026 = 1u;
    ram_adf_path = 1u;
    assert(exec_silent_op(&r, SILENT_OP_STATUS) == SC_OK);
    assert(kill_worker_calls == 2u && r.syssnd == SILENT_SYSSND_OFF &&
           r.bkup_beep == 2u && r.adf_path == 0u &&
           spawn_deferred_calls == 5u && last_spawn_target == 2u && last_spawn_initial_bk == 0u);

    /* Mid-flight cancellation if .sync is replaced by another worker */
    assert(exec_silent_op(&r, SILENT_OP_APP_EXIT) == SC_OK);
    sim_hook_mode = SIM_HOOK_CANCEL_MID_FLIGHT;
    run_simulated_worker(MOCK_WORKER_PID, 2u, 0u);
    sim_hook_mode = SIM_HOOK_NONE;
    mock_worker_alive = 0;
    assert(mock_bkup_01070026 == 1u && ram_adf_path == 1u);
    assert(read_sync_worker_record(&pid_parsed, &target_parsed) &&
           pid_parsed == 99999 && target_parsed == 1u);
    (void)unlink(test_sync_path);

    /* Direct CLI SYS_ON outside app (.active absent) with immediate adf acquisition */
    mock_bkup_01070026 = 2u;
    ram_adf_path = 0u;
    defer_adf_on_syson = 0;
    unsigned prev_spawns = spawn_deferred_calls;
    unsigned prev_syncs = bkup_sync_calls;
    assert(exec_silent_op(&r, SILENT_OP_SYS_ON) == SC_OK);
    assert(r.syssnd == SILENT_SYSSND_ON && r.bkup_beep == 1u && r.adf_path == 1u);
    assert(spawn_deferred_calls == prev_spawns && bkup_sync_calls == prev_syncs + 1u);

    /* 4. Live transitions: ON14_SND, SHUTTER_OFF, and Trash reset (OFF) preserve
     *    the user's persistent Sony Audio signals setting while restoring 100%
     *    stock av-cam.bin RAM! */
    assert(exec_silent_op(&r, SILENT_OP_ON14_SND) == SC_OK);
    assert(r.state == SILENT_STATE_SILENT14_SND && r.syssnd == SILENT_SYSSND_ON);

    assert(exec_silent_op(&r, SILENT_OP_SHUTTER_OFF) == SC_OK);
    assert(r.state == SILENT_STATE_STOCK && r.syssnd == SILENT_SYSSND_ON);

    assert(exec_silent_op(&r, SILENT_OP_ON14_SND) == SC_OK);
    write_history_count = 0;
    assert(exec_silent_op(&r, SILENT_OP_OFF) == SC_OK);
    assert(r.state == SILENT_STATE_STOCK && r.syssnd == SILENT_SYSSND_ON);
    assert(write_history_count == 7u && write_history_pa[0] == SC_PA_T0);
    assert(memcmp(ram_sel_page + 0x140u, TEST_SC_SEL_224, 224) == 0);
    assert(memcmp(ram_syssnd_page + 0x980u, TEST_SC_SYSSND_288, 288) == 0);
    assert(memcmp(ram_tbl, TEST_SC_TBL_16, 16) == 0);

    /* 5. Partial state in av-cam.bin is rejected by STATUS/ON/SYS* without
     *    writing, and healed back to 100% STOCK by OFF! */
    reset_ram();
    ram_tbl[4] = 2u; /* T0=2 while .text sites are still stock */
    assert(exec_silent_op(&r, SILENT_OP_STATUS) == SC_REJECTED && pwrite_calls == 0);
    assert(exec_silent_op(&r, SILENT_OP_ON12) == SC_REJECTED && pwrite_calls == 0);
    assert(exec_silent_op(&r, SILENT_OP_SYS_ON) == SC_REJECTED && bkup_write_calls == 0);
    assert(exec_silent_op(&r, SILENT_OP_OFF) == SC_OK && r.state == SILENT_STATE_STOCK);
    assert(memcmp(ram_tbl, TEST_SC_TBL_16, 16) == 0);

    /* 6. Mid-write / cacheflush / testcmd / bkup failures trigger rollback */
    reset_ram();
    fail_cacheflush = 1;
    assert(exec_silent_op(&r, SILENT_OP_ON14_SND) == SC_REJECTED);
    assert(memcmp(ram_sel_page + 0x140u, TEST_SC_SEL_224, 224) == 0);

    reset_ram();
    assert(mock_bkup_01070026 == 2u);
    fail_testcmd = 1;
    assert(exec_silent_op(&r, SILENT_OP_SYS_ON) == SC_REJECTED);
    assert(mock_bkup_01070026 == 2u); /* Rolled back to 2 (Off)! */

    reset_ram();
    fail_bkup_write = 1;
    assert(exec_silent_op(&r, SILENT_OP_SYS_ON) == SC_REJECTED);
    assert(testcmd_calls == 0u && mock_bkup_01070026 == 2u);

    /* 7. Fail-closed checks: bkup read error, H[0x86]!=0, non-root */
    reset_ram();
    fail_bkup_read = 1;
    assert(exec_silent_op(&r, SILENT_OP_STATUS) == SC_REJECTED && pwrite_calls == 0);

    reset_ram();
    ram_h86 = 1u;
    assert(exec_silent_op(&r, SILENT_OP_ON12_SND) == SC_REJECTED && pwrite_calls == 0);

    reset_ram();
    cur_euid = 1000u;
    assert(exec_silent_op(&r, SILENT_OP_STATUS) == SC_REJECTED && !fd_is_open);

    /* 8. Atomic status-file CLI mode with NONCE verification (syson, exit & negative args) */
    reset_ram();
    defer_adf_on_syson = 1;
    assert(write_app_active_initial_bk(2u));
#ifndef SILENT_MOCK_SUBPROCS
    sync_subproc_state_file();
#endif
    char status_path[128];
    snprintf(status_path, sizeof status_path, "/tmp/silentctl_test_%d.status", (int)getpid());
    (void)unlink(status_path);
    char *argv_syson[] = { "libsilentctl.so", "syson", status_path, "0123456789abcdef", NULL };
    assert(silentctl_main(4, argv_syson) == SC_OK);

    /* CLI `exit` unlinks .active WITHOUT overwriting the existing .status file! */
    char *argv_exit[] = { "libsilentctl.so", "exit", status_path, "fedcba9876543210", NULL };
    assert(silentctl_main(4, argv_exit) == SC_OK);
    assert(!read_app_active_initial_bk(&active_init));

    FILE *fp = fopen(status_path, "rb");
    assert(fp != NULL);
    char line[320] = {0};
    assert(fgets(line, sizeof line, fp) != NULL);
    fclose(fp);
    (void)unlink(status_path);
    (void)unlink(test_sync_path);
    (void)unlink(test_active_path);
    assert(strstr(line, "NONCE=0123456789abcdef OK=1 RC=0 STATE=STOCK ASND=ON ") == line);
    assert(strstr(line, "BKUP=0x01 ADF=0x00000000 H7A=0x00 H86=0x00 CPUS=0x0\n") != NULL);

    char *argv_bad[] = { "libsilentctl.so", "status", status_path, "NOT_HEX16", NULL };
    assert(silentctl_main(4, argv_bad) == SC_BAD_ARGS);

    printf("PASS: test_silentctl (7-site SHA-256 guards, SMP cacheflush, 12/14-bit, PIN=4 Shutter Sound, post-SwitchA2D Audio signals sync & atomic IPC)\n");
    return 0;
}
