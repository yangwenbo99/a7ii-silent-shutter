#define _FILE_OFFSET_BITS 64
#define _GNU_SOURCE
#include "silentctl.h"
#include <fcntl.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

extern int *__errno_location(void);
#define SC_ERRNO (*__errno_location())
#define SC_EIO 5

#ifndef SILENT_ORDER
#define SILENT_ORDER() __asm__ volatile("" ::: "memory")
#endif

#ifndef SILENT_CACHEFLUSH
#define SILENT_CACHEFLUSH(start, end) syscall(0x0f0002, (start), (end), 0)
#endif

#ifndef SILENT_STATUS_ALLOWED_PATH
#define SILENT_STATUS_ALLOWED_PATH "/android/mnt/obb/a7iisilentshutter.status"
#endif

enum {
    SC_T0_STOCK   = 0x00000000u,
    SC_T0_ACTIVE  = 0x00000002u,
    SC_B14_STOCK  = 0xd025u,
    SC_B14_ACTIVE = 0xbf00u,
    SC_FF_STOCK   = 0x204eu,
    SC_FF_ACTIVE  = 0x200bu,
    SC_AP_STOCK   = 0x204fu,
    SC_AP_ACTIVE  = 0x2035u
};

#define SC_PA_ORIL    UINT64_C(0x83541000)
#define SC_PA_BED8    UINT64_C(0x8385bed0)
#define SC_PA_SEL224  UINT64_C(0x83856140)
#define SC_PA_SEL_PG  UINT64_C(0x83856000)
#define SC_PA_B14     UINT64_C(0x83856152)
#define SC_PA_FF      UINT64_C(0x838561d8)
#define SC_PA_APSC    UINT64_C(0x83856202)
#define SC_PA_TBL     UINT64_C(0x83c1c260)
#define SC_PA_T0      UINT64_C(0x83c1c264)
#define SC_PA_H7A     UINT64_C(0x83f23b06)
#define SC_PA_H86     UINT64_C(0x83f23b12)
#define SC_VIPT_COLOR 0x2000u

/* Pinned SHA-256 digests of invariant ILCE-7M2 4.01 av-cam.bin guard windows.
 * Zero copyrighted firmware bytes are embedded in this repository. */
static const unsigned char SC_SHA_ORIL[32] = {
    0xf6,0x2f,0x1c,0xe8,0x8b,0x1c,0x6d,0xdf,0x60,0x4d,0x03,0x0d,0x4b,0x36,0x6d,0xb6,
    0x9d,0x0f,0xee,0xb7,0xcb,0x8c,0x95,0xc3,0x2b,0xc9,0x2b,0x1d,0x7c,0x9d,0x12,0x84
};
static const unsigned char SC_SHA_BED8[32] = {
    0xbe,0xe8,0x46,0xd7,0x92,0x67,0x30,0xaf,0x9b,0xeb,0xe1,0x48,0x84,0x9f,0xf2,0x4a,
    0x10,0x98,0x59,0x3a,0xf6,0x5f,0x89,0xc0,0x25,0x2c,0x92,0x8c,0x21,0x71,0xbb,0xfe
};
static const unsigned char SC_SHA_SEL224_MASKED[32] = {
    0x7e,0x50,0xfa,0xd0,0xf0,0xde,0x03,0x8d,0x1a,0xcd,0x61,0x53,0x22,0x16,0xfb,0xce,
    0x73,0x7d,0x10,0x9f,0x3d,0xcd,0xe4,0xdf,0x67,0x94,0x13,0x2f,0x57,0x7d,0xb9,0x14
};
static const unsigned char SC_SHA_TBL_MASKED[32] = {
    0x57,0x2d,0xef,0xc9,0xe3,0x00,0xed,0xc1,0x21,0xb3,0x4d,0x86,0x4a,0xb0,0xfc,0x7e,
    0x71,0xda,0x09,0x97,0x53,0x1f,0x6d,0x99,0x96,0xe8,0xc5,0x63,0xac,0xc7,0x1e,0x0d
};

static uint32_t rotr32(uint32_t x, unsigned n)
{
    return (x >> n) | (x << (32u - n));
}

static void sha256_block(uint32_t st[8], const unsigned char blk[64])
{
    static const uint32_t K[64] = {
        0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,
        0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
        0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,
        0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
        0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,
        0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
        0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,
        0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
        0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,
        0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
        0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,
        0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
        0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,
        0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
        0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,
        0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u
    };
    uint32_t w[64];
    for (unsigned i = 0; i < 16u; ++i)
        w[i] = ((uint32_t)blk[4u * i] << 24) | ((uint32_t)blk[4u * i + 1u] << 16) |
               ((uint32_t)blk[4u * i + 2u] << 8) | (uint32_t)blk[4u * i + 3u];
    for (unsigned i = 16u; i < 64u; ++i) {
        uint32_t s0 = rotr32(w[i - 15u], 7u) ^ rotr32(w[i - 15u], 18u) ^ (w[i - 15u] >> 3u);
        uint32_t s1 = rotr32(w[i - 2u], 17u) ^ rotr32(w[i - 2u], 19u) ^ (w[i - 2u] >> 10u);
        w[i] = w[i - 16u] + s0 + w[i - 7u] + s1;
    }
    uint32_t a = st[0], b = st[1], c = st[2], d = st[3];
    uint32_t e = st[4], f = st[5], g = st[6], h = st[7];
    for (unsigned i = 0; i < 64u; ++i) {
        uint32_t S1 = rotr32(e, 6u) ^ rotr32(e, 11u) ^ rotr32(e, 25u);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + S1 + ch + K[i] + w[i];
        uint32_t S0 = rotr32(a, 2u) ^ rotr32(a, 13u) ^ rotr32(a, 22u);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    st[0] += a; st[1] += b; st[2] += c; st[3] += d;
    st[4] += e; st[5] += f; st[6] += g; st[7] += h;
}

void silent_sha256(const unsigned char *msg, size_t len, unsigned char out[32])
{
    uint32_t st[8] = {
        0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
        0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u
    };
    size_t off = 0;
    while (len - off >= 64u) {
        sha256_block(st, msg + off);
        off += 64u;
    }
    unsigned char pad[128];
    memset(pad, 0, sizeof pad);
    size_t rem = len - off;
    if (rem) memcpy(pad, msg + off, rem);
    pad[rem] = 0x80u;
    size_t total_pad = (rem < 56u) ? 64u : 128u;
    uint64_t bits = (uint64_t)len * 8ULL;
    for (unsigned i = 0; i < 8u; ++i)
        pad[total_pad - 1u - i] = (unsigned char)(bits >> (8u * i));
    sha256_block(st, pad);
    if (total_pad == 128u) sha256_block(st, pad + 64u);
    for (unsigned i = 0; i < 8u; ++i) {
        out[4u * i]      = (unsigned char)(st[i] >> 24);
        out[4u * i + 1u] = (unsigned char)(st[i] >> 16);
        out[4u * i + 2u] = (unsigned char)(st[i] >> 8);
        out[4u * i + 3u] = (unsigned char)st[i];
    }
}

static uint32_t get32_le(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint16_t get16_le(const unsigned char *p)
{
    return (uint16_t)((unsigned)p[0] | ((unsigned)p[1] << 8));
}
static void put32_le(unsigned char *p, uint32_t v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}
static void put16_le(unsigned char *p, uint16_t v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
}

static int pread_exact(struct silent_run *r, int fd, unsigned char *buf,
                       size_t n, uint64_t pa)
{
    size_t done = 0;
    while (done < n) {
        ssize_t got = pread(fd, buf + done, n - done, (off_t)(pa + done));
        if (got <= 0) {
            r->sys_errno = got < 0 ? SC_ERRNO : SC_EIO;
            return 0;
        }
        done += (size_t)got;
    }
    return 1;
}

static int pwrite_exact(struct silent_run *r, int fd, const unsigned char *buf,
                        size_t n, uint64_t pa)
{
    size_t done = 0;
    while (done < n) {
        ssize_t w = pwrite(fd, buf + done, n - done, (off_t)(pa + done));
        if (w <= 0) {
            r->sys_errno = w < 0 ? SC_ERRNO : SC_EIO;
            return 0;
        }
        done += (size_t)w;
    }
    return 1;
}

static enum silent_state classify_sites(const struct silent_run *r)
{
    if (r->t0 == SC_T0_STOCK && r->b14 == SC_B14_STOCK &&
        r->ff == SC_FF_STOCK && r->apsc == SC_AP_STOCK)
        return SILENT_STATE_STOCK;
    if (r->t0 == SC_T0_ACTIVE && r->b14 == SC_B14_STOCK &&
        r->ff == SC_FF_ACTIVE && r->apsc == SC_AP_ACTIVE)
        return SILENT_STATE_SILENT12;
    if (r->t0 == SC_T0_ACTIVE && r->b14 == SC_B14_ACTIVE &&
        r->ff == SC_FF_ACTIVE && r->apsc == SC_AP_ACTIVE)
        return SILENT_STATE_SILENT14;
    return SILENT_STATE_UNKNOWN;
}

static int verify_windows(struct silent_run *r, int fd)
{
    unsigned char oril[64], bed8[64], sel[224], tbl[16], digest[32];

    if (!pread_exact(r, fd, oril, sizeof oril, SC_PA_ORIL)) return 0;
    silent_sha256(oril, sizeof oril, digest);
    if (memcmp(digest, SC_SHA_ORIL, 32) != 0) return 0;

    if (!pread_exact(r, fd, bed8, sizeof bed8, SC_PA_BED8)) return 0;
    silent_sha256(bed8, sizeof bed8, digest);
    if (memcmp(digest, SC_SHA_BED8, 32) != 0) return 0;

    if (!pread_exact(r, fd, sel, sizeof sel, SC_PA_SEL224)) return 0;
    r->b14  = get16_le(sel + 0x12u);
    r->ff   = get16_le(sel + 0x98u);
    r->apsc = get16_le(sel + 0xc2u);
    sel[0x12u] = 0;
    sel[0x13u] = 0;
    sel[0x98u] = 0;
    sel[0xc2u] = 0;
    silent_sha256(sel, sizeof sel, digest);
    if (memcmp(digest, SC_SHA_SEL224_MASKED, 32) != 0) return 0;

    if (!pread_exact(r, fd, tbl, sizeof tbl, SC_PA_TBL)) return 0;
    r->t0 = get32_le(tbl + 4u);
    memset(tbl + 4u, 0, 4u);
    silent_sha256(tbl, sizeof tbl, digest);
    if (memcmp(digest, SC_SHA_TBL_MASKED, 32) != 0) return 0;

    if (!pread_exact(r, fd, &r->h7a, 1u, SC_PA_H7A)) return 0;
    if (!pread_exact(r, fd, &r->h86, 1u, SC_PA_H86)) return 0;
    if (r->h7a != 0u || r->h86 != 0u) return 0;

    if (r->t0 != SC_T0_STOCK && r->t0 != SC_T0_ACTIVE) return 0;
    if (r->b14 != SC_B14_STOCK && r->b14 != SC_B14_ACTIVE) return 0;
    if (r->ff != SC_FF_STOCK && r->ff != SC_FF_ACTIVE) return 0;
    if (r->apsc != SC_AP_STOCK && r->apsc != SC_AP_ACTIVE) return 0;

    r->state = classify_sites(r);
    return 1;
}

static int flush_text_icache(struct silent_run *r, int fd)
{
    /* Reserve 32 KiB anonymous arena to select a 4 KiB slot matching
     * av-cam.bin VA 0x43856000's 16 KiB VIPT cache color (0x2000), map
     * PA 0x83856000 cached (fd opened O_RDWR without O_SYNC) with PROT_READ
     * (avoiding MNT_NOEXEC restrictions on /dev), and flush D/I-cache across
     * all online CPU cores (0..3), restoring caller CPU affinity afterward. */
    void *arena = mmap(NULL, 32768u, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (arena == MAP_FAILED || !arena || ((uintptr_t)arena & 4095u)) {
        r->sys_errno = SC_ERRNO;
        if (arena != MAP_FAILED && arena) (void)munmap(arena, 32768u);
        return 0;
    }
    uintptr_t base = (uintptr_t)arena;
    uintptr_t aligned = (base & ~(uintptr_t)0x3fffu) | SC_VIPT_COLOR;
    if (aligned < base) aligned += 0x4000u;
    if (aligned + 4096u > base + 32768u) {
        (void)munmap(arena, 32768u);
        return 0;
    }
    void *uaddr = mmap((void *)aligned, 4096u, PROT_READ, MAP_SHARED | MAP_FIXED,
                       fd, (off_t)SC_PA_SEL_PG);
    if (uaddr == MAP_FAILED || (uintptr_t)uaddr != aligned) {
        r->sys_errno = SC_ERRNO;
        (void)munmap(arena, 32768u);
        return 0;
    }

    cpu_set_t orig_set;
    CPU_ZERO(&orig_set);
    int have_aff = (sched_getaffinity(0, sizeof orig_set, &orig_set) == 0);
    unsigned flushed = 0;
    for (unsigned cpu = 0; cpu < 4u; ++cpu) {
        cpu_set_t one;
        CPU_ZERO(&one);
        CPU_SET(cpu, &one);
        if (sched_setaffinity(0, sizeof one, &one) == 0) {
            (void)*(volatile const uint32_t *)uaddr;
            SILENT_ORDER();
            if (SILENT_CACHEFLUSH((uintptr_t)uaddr, (uintptr_t)uaddr + 4096u) != 0) {
                r->sys_errno = SC_ERRNO;
                if (have_aff) (void)sched_setaffinity(0, sizeof orig_set, &orig_set);
                (void)munmap(arena, 32768u);
                return 0;
            }
            flushed |= (1u << cpu);
        }
    }
    if (have_aff)
        (void)sched_setaffinity(0, sizeof orig_set, &orig_set);
    if (!flushed) {
        (void)*(volatile const uint32_t *)uaddr;
        SILENT_ORDER();
        if (SILENT_CACHEFLUSH((uintptr_t)uaddr, (uintptr_t)uaddr + 4096u) != 0) {
            r->sys_errno = SC_ERRNO;
            (void)munmap(arena, 32768u);
            return 0;
        }
        flushed = 1u;
    }
    r->flushed_cpus = flushed;
    if (munmap(arena, 32768u) != 0) {
        r->sys_errno = SC_ERRNO;
        return 0;
    }
    return 1;
}

static void best_effort_rollback(struct silent_run *r, int fd)
{
    unsigned char b4[4], b2_b14[2], b2_ff[2], b2_ap[2];
    put32_le(b4, SC_T0_STOCK);
    put16_le(b2_b14, SC_B14_STOCK);
    put16_le(b2_ff, SC_FF_STOCK);
    put16_le(b2_ap, SC_AP_STOCK);
    (void)pwrite_exact(r, fd, b4, 4u, SC_PA_T0);
    SILENT_ORDER();
    (void)pwrite_exact(r, fd, b2_b14, 2u, SC_PA_B14);
    (void)pwrite_exact(r, fd, b2_ff, 2u, SC_PA_FF);
    (void)pwrite_exact(r, fd, b2_ap, 2u, SC_PA_APSC);
    (void)flush_text_icache(r, fd);
}

static int run_op(struct silent_run *r)
{
    if (geteuid() != 0 || sysconf(_SC_PAGESIZE) != 4096)
        return SC_REJECTED;

    r->stage = SC_STAGE_OPEN;
    int flags = (r->op == SILENT_OP_STATUS) ? O_RDONLY : O_RDWR;
    int fd = open("/dev/mem", flags);
    if (fd < 0) {
        r->sys_errno = SC_ERRNO;
        return SC_REJECTED;
    }

    r->stage = SC_STAGE_VERIFY_PRE;
    if (!verify_windows(r, fd)) {
        (void)close(fd);
        return SC_REJECTED;
    }

    if (r->op == SILENT_OP_STATUS) {
        if (r->state == SILENT_STATE_UNKNOWN) {
            (void)close(fd);
            return SC_REJECTED;
        }
        r->stage = SC_STAGE_CLOSE;
        if (close(fd) != 0) {
            r->sys_errno = SC_ERRNO;
            return SC_CLEANUP_UNVERIFIED;
        }
        r->stage = SC_STAGE_DONE;
        return SC_OK;
    }

    if (r->op == SILENT_OP_ON12 || r->op == SILENT_OP_ON14) {
        if (r->state == SILENT_STATE_UNKNOWN) {
            (void)close(fd);
            return SC_REJECTED;
        }
        uint16_t target_b14 = (r->op == SILENT_OP_ON14) ? SC_B14_ACTIVE : SC_B14_STOCK;
        enum silent_state target_state = (r->op == SILENT_OP_ON14)
            ? SILENT_STATE_SILENT14 : SILENT_STATE_SILENT12;

        unsigned char b2_b14[2], b2_ff[2], b2_ap[2], b4[4];
        put16_le(b2_b14, target_b14);
        put16_le(b2_ff, SC_FF_ACTIVE);
        put16_le(b2_ap, SC_AP_ACTIVE);
        put32_le(b4, SC_T0_ACTIVE);

        /* Patch .text and flush I/D-cache across online CPUs BEFORE setting
         * SelectShutterType table[0] = 2 in .rodata. */
        r->stage = SC_STAGE_WRITE_TEXT;
        if (!pwrite_exact(r, fd, b2_b14, 2u, SC_PA_B14) ||
            !pwrite_exact(r, fd, b2_ff, 2u, SC_PA_FF) ||
            !pwrite_exact(r, fd, b2_ap, 2u, SC_PA_APSC)) {
            best_effort_rollback(r, fd);
            (void)close(fd);
            return SC_REJECTED;
        }
        SILENT_ORDER();
        r->stage = SC_STAGE_CACHEFLUSH;
        if (!flush_text_icache(r, fd)) {
            best_effort_rollback(r, fd);
            (void)close(fd);
            return SC_REJECTED;
        }
        SILENT_ORDER();
        r->stage = SC_STAGE_WRITE_RODATA;
        if (!pwrite_exact(r, fd, b4, 4u, SC_PA_T0)) {
            best_effort_rollback(r, fd);
            (void)close(fd);
            return SC_REJECTED;
        }
        SILENT_ORDER();
        r->stage = SC_STAGE_VERIFY_POST;
        if (!verify_windows(r, fd) || r->state != target_state) {
            best_effort_rollback(r, fd);
            (void)close(fd);
            return SC_CLEANUP_UNVERIFIED;
        }
        r->stage = SC_STAGE_CLOSE;
        if (close(fd) != 0) {
            r->sys_errno = SC_ERRNO;
            return SC_CLEANUP_UNVERIFIED;
        }
        r->stage = SC_STAGE_DONE;
        return SC_OK;
    }

    if (r->op == SILENT_OP_OFF) {
        /* Restore SelectShutterType table[0] = 0 FIRST so ShutterType reverts
         * to stock 0 before restoring .text instructions and flushing I-cache.
         * Heals any partial combination of {stock, active} across the 4 sites. */
        unsigned char b4[4], b2_b14[2], b2_ff[2], b2_ap[2];
        put32_le(b4, SC_T0_STOCK);
        put16_le(b2_b14, SC_B14_STOCK);
        put16_le(b2_ff, SC_FF_STOCK);
        put16_le(b2_ap, SC_AP_STOCK);

        r->stage = SC_STAGE_WRITE_RODATA;
        if (!pwrite_exact(r, fd, b4, 4u, SC_PA_T0)) {
            (void)close(fd);
            return SC_CLEANUP_UNVERIFIED;
        }
        SILENT_ORDER();
        r->stage = SC_STAGE_WRITE_TEXT;
        if (!pwrite_exact(r, fd, b2_b14, 2u, SC_PA_B14) ||
            !pwrite_exact(r, fd, b2_ff, 2u, SC_PA_FF) ||
            !pwrite_exact(r, fd, b2_ap, 2u, SC_PA_APSC)) {
            (void)close(fd);
            return SC_CLEANUP_UNVERIFIED;
        }
        SILENT_ORDER();
        r->stage = SC_STAGE_CACHEFLUSH;
        if (!flush_text_icache(r, fd)) {
            (void)close(fd);
            return SC_CLEANUP_UNVERIFIED;
        }
        SILENT_ORDER();
        r->stage = SC_STAGE_VERIFY_POST;
        if (!verify_windows(r, fd) || r->state != SILENT_STATE_STOCK) {
            (void)close(fd);
            return SC_CLEANUP_UNVERIFIED;
        }
        r->stage = SC_STAGE_CLOSE;
        if (close(fd) != 0) {
            r->sys_errno = SC_ERRNO;
            return SC_CLEANUP_UNVERIFIED;
        }
        r->stage = SC_STAGE_DONE;
        return SC_OK;
    }

    (void)close(fd);
    return SC_BAD_ARGS;
}

int silent_execute(struct silent_run *r, unsigned op)
{
    memset(r, 0, sizeof *r);
    r->op = op;
    r->code = run_op(r);
    return r->code;
}

static const char *state_name(enum silent_state s)
{
    switch (s) {
        case SILENT_STATE_STOCK:    return "STOCK";
        case SILENT_STATE_SILENT12: return "SILENT12";
        case SILENT_STATE_SILENT14: return "SILENT14";
        default:                    return "UNKNOWN";
    }
}

static int valid_hex16(const char *s)
{
    if (!s) return 0;
    for (unsigned i = 0; i < 16u; ++i) {
        char c = s[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
            return 0;
    }
    return s[16] == '\0';
}

static int valid_status_path(const char *path)
{
    if (!path) return 0;
#ifdef SILENT_ALLOW_ANY_TEST_STATUS_PATH
    size_t n = strlen(path);
    return n > 0u && n < 200u;
#else
    return strcmp(path, SILENT_STATUS_ALLOWED_PATH) == 0;
#endif
}

static int format_line(char *buf, size_t cap, const struct silent_run *r,
                       const char *nonce)
{
    int n;
    if (nonce) {
        if (r->code == SC_OK) {
            n = snprintf(buf, cap,
                "NONCE=%s OK=1 RC=0 STATE=%s T0=0x%08x FF=0x%04x APSC=0x%04x "
                "B14=0x%04x H7A=0x%02x H86=0x%02x CPUS=0x%x\n",
                nonce, state_name(r->state), r->t0, r->ff, r->apsc,
                r->b14, r->h7a, r->h86, r->flushed_cpus);
        } else {
            n = snprintf(buf, cap,
                "NONCE=%s OK=0 RC=%d STAGE=%u ERRNO=%d T0=0x%08x FF=0x%04x "
                "APSC=0x%04x B14=0x%04x H7A=0x%02x H86=0x%02x CPUS=0x%x\n",
                nonce, r->code, (unsigned)r->stage, r->sys_errno,
                r->t0, r->ff, r->apsc, r->b14, r->h7a, r->h86, r->flushed_cpus);
        }
    } else {
        if (r->code == SC_OK) {
            n = snprintf(buf, cap,
                "SILENTCTL STATE=%s T0=0x%08x FF=0x%04x APSC=0x%04x "
                "B14=0x%04x H7A=0x%02x H86=0x%02x CPUS=0x%x\n",
                state_name(r->state), r->t0, r->ff, r->apsc,
                r->b14, r->h7a, r->h86, r->flushed_cpus);
        } else {
            n = snprintf(buf, cap,
                "STOP=%d stage=%u errno=%d t0=0x%08x ff=0x%04x apsc=0x%04x "
                "b14=0x%04x h7a=0x%02x h86=0x%02x cpus=0x%x\n",
                r->code, (unsigned)r->stage, r->sys_errno,
                r->t0, r->ff, r->apsc, r->b14, r->h7a, r->h86, r->flushed_cpus);
        }
    }
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

static int write_atomic_status(const char *path, const char *line, size_t len)
{
    char tmp[240];
    int tn = snprintf(tmp, sizeof tmp, "%s.tmp", path);
    if (tn <= 0 || (size_t)tn >= sizeof tmp)
        return 0;

    (void)unlink(tmp);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0644);
    if (fd < 0)
        return 0;
    if (fchmod(fd, 0644) != 0) {
        (void)close(fd);
        (void)unlink(tmp);
        return 0;
    }
    size_t done = 0;
    while (done < len) {
        ssize_t w = write(fd, line + done, len - done);
        if (w <= 0) {
            (void)close(fd);
            (void)unlink(tmp);
            return 0;
        }
        done += (size_t)w;
    }
    if (close(fd) != 0) {
        (void)unlink(tmp);
        return 0;
    }
    if (rename(tmp, path) != 0) {
        (void)unlink(tmp);
        return 0;
    }
    return 1;
}

int silentctl_main(int argc, char **argv)
{
    if (argc != 2 && argc != 4)
        return SC_BAD_ARGS;

    unsigned op;
    if (strcmp(argv[1], "status") == 0)
        op = SILENT_OP_STATUS;
    else if (strcmp(argv[1], "off") == 0)
        op = SILENT_OP_OFF;
    else if (strcmp(argv[1], "on12") == 0)
        op = SILENT_OP_ON12;
    else if (strcmp(argv[1], "on14") == 0)
        op = SILENT_OP_ON14;
    else
        return SC_BAD_ARGS;

    const char *out_path = NULL;
    const char *nonce = NULL;
    if (argc == 4) {
        out_path = argv[2];
        nonce = argv[3];
        if (!valid_status_path(out_path) || !valid_hex16(nonce))
            return SC_BAD_ARGS;
    }

    struct silent_run r;
    int rc = silent_execute(&r, op);
    char line[256];
    int n = format_line(line, sizeof line, &r, nonce);
    if (n < 0)
        return SC_CLEANUP_UNVERIFIED;

    if (out_path) {
        if (!write_atomic_status(out_path, line, (size_t)n))
            return SC_CLEANUP_UNVERIFIED;
        return rc;
    }

    if (fwrite(line, 1u, (size_t)n, stdout) != (size_t)n || fflush(stdout) != 0)
        return SC_CLEANUP_UNVERIFIED;
    return rc;
}

#ifndef SILENTCTL_NO_MAIN
int main(int argc, char **argv)
{
    return silentctl_main(argc, argv);
}
#endif
