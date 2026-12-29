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

extern int kill(pid_t pid, int sig);
extern pid_t waitpid(pid_t pid, int *status, int options);

enum {
    SC_WNOHANG = 1,
    SC_SIGKILL = 9
};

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

#ifndef SILENT_SYSSND_SYNC_PATH
#define SILENT_SYSSND_SYNC_PATH "/android/mnt/obb/a7iisilentshutter.sync"
#endif

#ifndef SILENT_APP_ACTIVE_PATH
#define SILENT_APP_ACTIVE_PATH "/android/mnt/obb/a7iisilentshutter.active"
#endif

#ifndef SILENT_BK_ELF_PATH
#define SILENT_BK_ELF_PATH "/usr/bin/bk.elf"
#endif

#ifndef SILENT_TESTCMD_ELF_PATH
#define SILENT_TESTCMD_ELF_PATH "/usr/bin/testcmd.elf"
#endif

#ifndef SILENT_WAIT_US
#define SILENT_WAIT_US(us) ((void)usleep((us)))
#endif

enum {
    SC_T0_STOCK     = 0x00000000u,
    SC_T0_ACTIVE    = 0x00000002u,
    SC_B14_STOCK    = 0xd025u,
    SC_B14_ACTIVE   = 0xbf00u,
    SC_FF_STOCK     = 0x204eu,
    SC_FF_ACTIVE    = 0x200bu,
    SC_AP_STOCK     = 0x204fu,
    SC_AP_ACTIVE    = 0x2035u,
    SC_SND_STOCK    = 0x6ddbu,
    SC_SND_MUTE     = 0x2300u,
    SC_SND_POST_ON  = 0x2302u,
    SC_SBEEP_STOCK  = 0x2003u,
    SC_SBEEP_ACTIVE = 0x2004u
};

#define SC_PA_ORIL       UINT64_C(0x83541000)
#define SC_PA_BED8       UINT64_C(0x8385bed0)
#define SC_PA_SEL224     UINT64_C(0x83856140)
#define SC_PA_SEL_PG     UINT64_C(0x83856000)
#define SC_PA_B14        UINT64_C(0x83856152)
#define SC_PA_FF         UINT64_C(0x838561d8)
#define SC_PA_APSC       UINT64_C(0x83856202)
#define SC_PA_SYSSND288  UINT64_C(0x83852980)
#define SC_PA_SYSSND_PG  UINT64_C(0x83852000)
#define SC_PA_SPRE       UINT64_C(0x838529cc)
#define SC_PA_SPOST      UINT64_C(0x83852a4a)
#define SC_PA_SBEEP      UINT64_C(0x83852a76)
#define SC_PA_TBL        UINT64_C(0x83c1c260)
#define SC_PA_T0         UINT64_C(0x83c1c264)
#define SC_PA_ADF_PATH   UINT64_C(0x83eb4b3c)
#define SC_PA_H7A        UINT64_C(0x83f23b06)
#define SC_PA_H86        UINT64_C(0x83f23b12)
#define SC_VIPT_COLOR    0x2000u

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
static const unsigned char SC_SHA_SYSSND288_MASKED[32] = {
    0xb5,0x8f,0x03,0x51,0x9c,0xdf,0xfc,0xdb,0x1b,0xb0,0x3f,0xbc,0xfc,0xfe,0x45,0xf5,
    0xad,0x32,0xeb,0xae,0xcc,0xf4,0x96,0x5d,0x76,0xc9,0xf0,0x5c,0x93,0x7d,0xa0,0x33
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
                       size_t n, uint64_t addr)
{
    size_t done = 0;
    while (done < n) {
        ssize_t got = pread(fd, buf + done, n - done, (off_t)(addr + done));
        if (got <= 0) {
            r->sys_errno = got < 0 ? SC_ERRNO : SC_EIO;
            return 0;
        }
        done += (size_t)got;
    }
    return 1;
}

static int pwrite_exact(struct silent_run *r, int fd, const unsigned char *buf,
                        size_t n, uint64_t addr)
{
    size_t done = 0;
    while (done < n) {
        ssize_t w = pwrite(fd, buf + done, n - done, (off_t)(addr + done));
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
        r->ff == SC_FF_STOCK && r->apsc == SC_AP_STOCK &&
        r->spre == SC_SND_STOCK && r->spost == SC_SND_STOCK &&
        r->sbeep == SC_SBEEP_STOCK)
        return SILENT_STATE_STOCK;
    if (r->t0 == SC_T0_ACTIVE && r->b14 == SC_B14_STOCK &&
        r->ff == SC_FF_ACTIVE && r->apsc == SC_AP_ACTIVE &&
        r->spre == SC_SND_MUTE && r->spost == SC_SND_MUTE &&
        r->sbeep == SC_SBEEP_STOCK)
        return SILENT_STATE_SILENT12;
    if (r->t0 == SC_T0_ACTIVE && r->b14 == SC_B14_ACTIVE &&
        r->ff == SC_FF_ACTIVE && r->apsc == SC_AP_ACTIVE &&
        r->spre == SC_SND_MUTE && r->spost == SC_SND_MUTE &&
        r->sbeep == SC_SBEEP_STOCK)
        return SILENT_STATE_SILENT14;
    if (r->t0 == SC_T0_ACTIVE && r->b14 == SC_B14_STOCK &&
        r->ff == SC_FF_ACTIVE && r->apsc == SC_AP_ACTIVE &&
        r->spre == SC_SND_MUTE && r->spost == SC_SND_POST_ON &&
        r->sbeep == SC_SBEEP_ACTIVE)
        return SILENT_STATE_SILENT12_SND;
    if (r->t0 == SC_T0_ACTIVE && r->b14 == SC_B14_ACTIVE &&
        r->ff == SC_FF_ACTIVE && r->apsc == SC_AP_ACTIVE &&
        r->spre == SC_SND_MUTE && r->spost == SC_SND_POST_ON &&
        r->sbeep == SC_SBEEP_ACTIVE)
        return SILENT_STATE_SILENT14_SND;
    return SILENT_STATE_UNKNOWN;
}

static enum silent_syssnd classify_syssnd_val(unsigned bkup_val)
{
    if (bkup_val == 1u) return SILENT_SYSSND_ON;
    if (bkup_val == 2u) return SILENT_SYSSND_OFF;
    return SILENT_SYSSND_UNKNOWN;
}

static int verify_windows(struct silent_run *r, int fd)
{
    unsigned char oril[64], bed8[64], sel[224], syssnd[288], tbl[16], path4[4], digest[32];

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

    if (!pread_exact(r, fd, syssnd, sizeof syssnd, SC_PA_SYSSND288)) return 0;
    r->spre  = get16_le(syssnd + 0x4cu);
    r->spost = get16_le(syssnd + 0xcau);
    r->sbeep = get16_le(syssnd + 0xf6u);
    syssnd[0x4cu] = 0;
    syssnd[0x4du] = 0;
    syssnd[0xcau] = 0;
    syssnd[0xcbu] = 0;
    syssnd[0xf6u] = 0;
    silent_sha256(syssnd, sizeof syssnd, digest);
    if (memcmp(digest, SC_SHA_SYSSND288_MASKED, 32) != 0) return 0;

    if (!pread_exact(r, fd, tbl, sizeof tbl, SC_PA_TBL)) return 0;
    r->t0 = get32_le(tbl + 4u);
    memset(tbl + 4u, 0, 4u);
    silent_sha256(tbl, sizeof tbl, digest);
    if (memcmp(digest, SC_SHA_TBL_MASKED, 32) != 0) return 0;

    if (!pread_exact(r, fd, path4, sizeof path4, SC_PA_ADF_PATH)) return 0;
    r->adf_path = get32_le(path4);

    if (!pread_exact(r, fd, &r->h7a, 1u, SC_PA_H7A)) return 0;
    if (!pread_exact(r, fd, &r->h86, 1u, SC_PA_H86)) return 0;
    if (r->h7a != 0u || r->h86 != 0u) return 0;

    if (r->t0 != SC_T0_STOCK && r->t0 != SC_T0_ACTIVE) return 0;
    if (r->b14 != SC_B14_STOCK && r->b14 != SC_B14_ACTIVE) return 0;
    if (r->ff != SC_FF_STOCK && r->ff != SC_FF_ACTIVE) return 0;
    if (r->apsc != SC_AP_STOCK && r->apsc != SC_AP_ACTIVE) return 0;
    if (r->spre != SC_SND_STOCK && r->spre != SC_SND_MUTE) return 0;
    if (r->spost != SC_SND_STOCK && r->spost != SC_SND_MUTE && r->spost != SC_SND_POST_ON) return 0;
    if (r->sbeep != SC_SBEEP_STOCK && r->sbeep != SC_SBEEP_ACTIVE) return 0;

    r->state = classify_sites(r);
    return 1;
}

static int hex_nibble(char c, unsigned *out)
{
    if (c >= '0' && c <= '9') {
        *out = (unsigned)(c - '0');
        return 1;
    }
    if (c >= 'a' && c <= 'f') {
        *out = 10u + (unsigned)(c - 'a');
        return 1;
    }
    if (c >= 'A' && c <= 'F') {
        *out = 10u + (unsigned)(c - 'A');
        return 1;
    }
    return 0;
}

/* Parses `/usr/bin/bk.elf r|w 01070026` stdout:
 *   r -> "id:01070026 size:4 data:\n01,00,00,00,\n"
 *   w -> "id:01070026 size:4 data:01, 00, 00, 00, \n"
 * Note: ILCE-7M2 4.01 bk.elf's epilogue (0x8d48: mov.w r0, #0xffffffff)
 * unconditionally exits with 255 even on success, and prints "write error" /
 * "ID error" to stdout on failure. Rejects any error/ignore/usage output and
 * verifies all 4 little-endian bytes of 0x01070026 ({0x01|0x02, 0, 0, 0}). */
static int parse_bk_beep_output(const char *s, unsigned *val_out)
{
    if (!s || !val_out) return 0;
    if (strstr(s, "error") != NULL ||
        strstr(s, "ignore") != NULL ||
        strstr(s, "usage") != NULL)
        return 0;

    static const char hdr[] = "id:01070026 size:4 data:";
    const char *p = strstr(s, hdr);
    if (!p) return 0;
    p += sizeof(hdr) - 1u;

    unsigned b[4] = {0, 0, 0, 0};
    for (unsigned i = 0; i < 4u; ++i) {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
            ++p;
        unsigned hi = 0, lo = 0;
        if (!hex_nibble(p[0], &hi) || !hex_nibble(p[1], &lo) || p[2] != ',')
            return 0;
        b[i] = (hi << 4u) | lo;
        p += 3;
    }

    if ((b[0] != 1u && b[0] != 2u) || b[1] != 0u || b[2] != 0u || b[3] != 0u)
        return 0;
    *val_out = b[0];
    return 1;
}

#if !defined(SILENT_READ_BEEP_BACKUP) || !defined(SILENT_WRITE_BEEP_BACKUP) || !defined(SILENT_SYNC_BEEP_BACKUP) || !defined(SILENT_RUN_BEEP_TESTCMD)
static void drain_pipe_fd(int rfd, char *buf, size_t cap, size_t *pos_io)
{
    char scratch[128];
    for (;;) {
        ssize_t got = read(rfd, scratch, sizeof scratch);
        if (got <= 0)
            break;
        size_t pos = *pos_io;
        if (pos + 1u < cap) {
            size_t room = cap - 1u - pos;
            size_t copy_n = ((size_t)got < room) ? (size_t)got : room;
            memcpy(buf + pos, scratch, copy_n);
            *pos_io = pos + copy_n;
        }
    }
}

static int run_cmd_capture(struct silent_run *r, const char *prog,
                           char *const argv[], char *out_buf,
                           size_t out_cap, int *exit_code_out)
{
    if (out_buf && out_cap > 0u)
        out_buf[0] = '\0';
    if (!exit_code_out)
        return 0;
    *exit_code_out = -1;

    int pfd[2];
    if (pipe(pfd) != 0) {
        r->sys_errno = SC_ERRNO;
        return 0;
    }
    int fl = fcntl(pfd[0], F_GETFL, 0);
    if (fl >= 0)
        (void)fcntl(pfd[0], F_SETFL, fl | O_NONBLOCK);

    pid_t pid = fork();
    if (pid < 0) {
        r->sys_errno = SC_ERRNO;
        (void)close(pfd[0]);
        (void)close(pfd[1]);
        return 0;
    }
    if (pid == 0) {
        (void)close(pfd[0]);
        int devnull = open("/dev/null", O_RDONLY);
        if (devnull >= 0) {
            (void)dup2(devnull, 0);
            if (devnull > 2) (void)close(devnull);
        }
        (void)dup2(pfd[1], 1);
        (void)dup2(pfd[1], 2);
        if (pfd[1] > 2) (void)close(pfd[1]);
        for (int extra = 3; extra < 16; ++extra)
            (void)close(extra);
        char *const envp[] = { "PATH=/usr/bin:/bin", NULL };
        execve(prog, argv, envp);
        _exit(127);
    }

    (void)close(pfd[1]);
    size_t pos = 0;
    int status = -1;
    for (unsigned step = 0; step < 300u; ++step) {
        if (out_buf && out_cap > 0u)
            drain_pipe_fd(pfd[0], out_buf, out_cap, &pos);
        pid_t w = waitpid(pid, &status, SC_WNOHANG);
        if (w == pid) {
            if (out_buf && out_cap > 0u) {
                drain_pipe_fd(pfd[0], out_buf, out_cap, &pos);
                out_buf[pos] = '\0';
            }
            (void)close(pfd[0]);
            /* Reject signal/abort deaths (e.g. SIGABRT from __assert_fail)
             * and child execve failure (_exit(127)). */
            if ((status & 0x7f) != 0)
                return 0;
            int code = (status >> 8) & 0xff;
            if (code == 127)
                return 0;
            *exit_code_out = code;
            return 1;
        }
        if (w < 0) {
            r->sys_errno = SC_ERRNO;
            (void)kill(pid, SC_SIGKILL);
            (void)waitpid(pid, &status, 0);
            (void)close(pfd[0]);
            return 0;
        }
        (void)usleep(5000u);
    }

    (void)kill(pid, SC_SIGKILL);
    (void)waitpid(pid, &status, 0);
    (void)close(pfd[0]);
    return 0;
}
#endif

#ifndef SILENT_READ_BEEP_BACKUP
static int read_beep_backup(struct silent_run *r, unsigned *val_out)
{
    char out[256];
    int code = -1;
    char *const argv[] = { (char *)SILENT_BK_ELF_PATH, "r", "01070026", NULL };
    if (!run_cmd_capture(r, SILENT_BK_ELF_PATH, argv, out, sizeof out, &code))
        return 0;
    if (code != 0 && code != 255)
        return 0;
    return parse_bk_beep_output(out, val_out);
}
#else
#define read_beep_backup SILENT_READ_BEEP_BACKUP
#endif

#ifndef SILENT_WRITE_BEEP_BACKUP
static int write_beep_backup(struct silent_run *r, unsigned beep_val)
{
    if (beep_val != 1u && beep_val != 2u)
        return 0;
    const char *hex_byte = (beep_val == 1u) ? "01" : "02";
    char out[256];
    int code = -1;
    char *const argv[] = { (char *)SILENT_BK_ELF_PATH, "w", "01070026", (char *)hex_byte, NULL };
    if (!run_cmd_capture(r, SILENT_BK_ELF_PATH, argv, out, sizeof out, &code))
        return 0;
    if (code != 0 && code != 255)
        return 0;
    unsigned echoed = 0;
    return parse_bk_beep_output(out, &echoed) && echoed == beep_val;
}
#else
#define write_beep_backup SILENT_WRITE_BEEP_BACKUP
#endif

#ifndef SILENT_SYNC_BEEP_BACKUP
static int sync_beep_backup(struct silent_run *r)
{
    char out[128];
    int code = -1;
    char *const argv[] = { (char *)SILENT_BK_ELF_PATH, "s", NULL };
    if (!run_cmd_capture(r, SILENT_BK_ELF_PATH, argv, out, sizeof out, &code))
        return 0;
    if (code != 0 && code != 255)
        return 0;
    if (strstr(out, "error") != NULL || strstr(out, "usage") != NULL)
        return 0;
    return strstr(out, "done") != NULL;
}
#else
#define sync_beep_backup SILENT_SYNC_BEEP_BACKUP
#endif

#ifndef SILENT_RUN_BEEP_TESTCMD
static int run_beep_testcmd(struct silent_run *r, unsigned beep_val)
{
    const char *val_str = (beep_val == 1u) ? "1" : "2";
    char out[128];
    int code = -1;
    char *const argv[] = {
        (char *)SILENT_TESTCMD_ELF_PATH, "--sync", "0x83014b",
        "0x12005004", "1", "0x103", (char *)val_str, NULL
    };
    return run_cmd_capture(r, SILENT_TESTCMD_ELF_PATH, argv, out, sizeof out, &code) &&
           code == 0;
}
#else
#define run_beep_testcmd SILENT_RUN_BEEP_TESTCMD
#endif

static void wait_adf_path_sync(struct silent_run *r, int mem_fd,
                               int want_on, unsigned max_steps)
{
    unsigned char path4[4];
    for (unsigned i = 0; i < max_steps; ++i) {
        if (!pread_exact(r, mem_fd, path4, 4u, SC_PA_ADF_PATH))
            break;
        r->adf_path = get32_le(path4);
        if (((r->adf_path != 0u) ? 1 : 0) == want_on)
            return;
        SILENT_WAIT_US(5000u);
    }
}

static int write_atomic_file(const char *path, const char *data, size_t len)
{
    char tmp[240];
    int tn = snprintf(tmp, sizeof tmp, "%s.%d.tmp", path, (int)getpid());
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
        ssize_t w = write(fd, data + done, len - done);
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

/* Parses `"<pid> <target>\n"` from SILENT_SYSSND_SYNC_PATH where pid > 1 and
 * target is 1 (Audio signals: On) or 2 (Audio signals: Off). */
static int parse_sync_record(const char *s, int *pid_out, unsigned *target_out)
{
    if (!s || !pid_out || !target_out) return 0;
    unsigned v = 0;
    unsigned digits = 0;
    unsigned i = 0;
    while (s[i] >= '0' && s[i] <= '9') {
        if (v > 1000000u) return 0;
        v = v * 10u + (unsigned)(s[i] - '0');
        ++digits;
        ++i;
    }
    if (digits == 0u || v <= 1u || s[i] != ' ')
        return 0;
    ++i;
    if (s[i] != '1' && s[i] != '2')
        return 0;
    unsigned target = (unsigned)(s[i] - '0');
    ++i;
    if (s[i] != '\0' && s[i] != '\n' && s[i] != '\r')
        return 0;
    *pid_out = (int)v;
    *target_out = target;
    return 1;
}

static int read_sync_worker_record(int *pid_out, unsigned *target_out)
{
    int fd = open(SILENT_SYSSND_SYNC_PATH, O_RDONLY | O_NOFOLLOW);
    if (fd < 0) return 0;
    char buf[48] = {0};
    ssize_t got = read(fd, buf, sizeof buf - 1u);
    (void)close(fd);
    if (got <= 0) return 0;
    buf[got] = '\0';
    return parse_sync_record(buf, pid_out, target_out);
}

static int read_app_active_initial_bk(unsigned *initial_bk_out)
{
    int fd = open(SILENT_APP_ACTIVE_PATH, O_RDONLY | O_NOFOLLOW);
    if (fd < 0) return 0;
    char buf[16] = {0};
    ssize_t got = read(fd, buf, sizeof buf - 1u);
    (void)close(fd);
    if (got <= 0) return 0;
    unsigned init_bk = 0u;
    if (buf[0] == '1') init_bk = 1u;
    else if (buf[0] == '2') init_bk = 2u;
    if (initial_bk_out) *initial_bk_out = init_bk;
    return 1;
}

static int write_app_active_initial_bk(unsigned initial_bk)
{
    if (initial_bk > 2u) initial_bk = 0u;
    char buf[8];
    buf[0] = (char)('0' + initial_bk);
    buf[1] = '\n';
    return write_atomic_file(SILENT_APP_ACTIVE_PATH, buf, 2u);
}

#ifndef SILENT_IS_OUR_WORKER_PID
static int is_our_worker_pid(int pid)
{
    if (pid <= 1 || pid == (int)getpid())
        return 0;
    char cpath[64];
    int cn = snprintf(cpath, sizeof cpath, "/proc/%d/cmdline", pid);
    if (cn <= 0 || (size_t)cn >= sizeof cpath)
        return 0;
    int cfd = open(cpath, O_RDONLY);
    if (cfd < 0)
        return 0;
    char cbuf[192] = {0};
    ssize_t got = read(cfd, cbuf, sizeof cbuf - 1u);
    (void)close(cfd);
    if (got <= 0)
        return 0;
    cbuf[got] = '\0';
    return strstr(cbuf, "libsilentctl.so") != NULL;
}
#else
#define is_our_worker_pid SILENT_IS_OUR_WORKER_PID
#endif

#ifndef SILENT_KILL_WORKER_PID
static void kill_worker_pid(int pid)
{
    (void)kill((pid_t)pid, SC_SIGKILL);
    SILENT_WAIT_US(10000u);
}
#else
#define kill_worker_pid SILENT_KILL_WORKER_PID
#endif

static void cancel_deferred_beep_sync(void)
{
    int old_pid = 0;
    unsigned old_target = 0;
    int have_rec = read_sync_worker_record(&old_pid, &old_target);
    (void)unlink(SILENT_SYSSND_SYNC_PATH);
    if (have_rec && is_our_worker_pid(old_pid))
        kill_worker_pid(old_pid);
}

static int read_adf_path_once(uint32_t *adf_out)
{
    int fd = open("/dev/mem", O_RDONLY);
    if (fd < 0) return 0;
    struct silent_run tmp;
    memset(&tmp, 0, sizeof tmp);
    unsigned char path4[4];
    int ok = pread_exact(&tmp, fd, path4, 4u, SC_PA_ADF_PATH);
    (void)close(fd);
    if (!ok) return 0;
    *adf_out = get32_le(path4);
    return 1;
}

/* Post-exit Audio signals worker for BOTH On -> Off (target=2) and Off -> On
 * (target=1).
 *
 * On ILCE-7M2 4.01, entering Android (SwitchD2A, libScalarDaemon.so +0x16e158)
 * snapshots Backup.bin 0x01070026 into ScalarDaemon ParameterEntry(0x3027)
 * (+0x12b3b8), and exiting the app to Digital Camera (SwitchA2D,
 * ScalarDaemon::onA2DRequested +0x122d16 -> restoreSettingValue +0x12ab64)
 * unconditionally invokes SystemEventIssuerAudioParameter::setOutputBeep
 * (+0x12e974) with that pre-app value before invalidating 0x3027 (+0x12ab9a).
 * In addition, while Android is in the foreground, ObjSystemSound rejects live
 * Off -> On path acquisition with ERR_TIMING_NG.
 *
 * Phase 1 waits quietly while Silent Shutter is active (.active exists);
 * Phase 2 watches across SwitchA2D after .active is unlinked, re-applies
 * ModelBeep ActionSetBeepType(target) + 0x01070026 once ScalarDaemon's
 * SwitchA2D reversion fires and Android releases audio, verifies continuous
 * stability, and flushes Backup.bin via `/usr/bin/bk.elf s`. */
static void deferred_beep_worker_body(int my_pid, unsigned target, unsigned initial_bk)
{
    int saw_revert = 0;
    int expect_revert = (initial_bk != target);
    unsigned existing_init = 0;

    for (unsigned step = 0; step < 1800u; ++step) {
        if (!read_app_active_initial_bk(&existing_init))
            break;
        SILENT_WAIT_US(200000u);
#ifdef SILENT_WORKER_TICK_HOOK
        SILENT_WORKER_TICK_HOOK(1u, step);
#endif
        int cur_pid = 0;
        unsigned cur_target = 0;
        if (!read_sync_worker_record(&cur_pid, &cur_target) ||
            cur_pid != my_pid || cur_target != target)
            return;

        if (!read_app_active_initial_bk(&existing_init))
            break;

        if ((step % 5u) == 4u) {
            struct silent_run tmp;
            memset(&tmp, 0, sizeof tmp);
            unsigned bk = 0;
            if (read_beep_backup(&tmp, &bk) && bk != target) {
                saw_revert = 1;
                (void)unlink(SILENT_APP_ACTIVE_PATH);
                break;
            }
        }
    }

    if (read_app_active_initial_bk(&existing_init)) {
        int cur_pid = 0;
        unsigned cur_target = 0;
        if (read_sync_worker_record(&cur_pid, &cur_target) &&
            cur_pid == my_pid && cur_target == target)
            (void)unlink(SILENT_SYSSND_SYNC_PATH);
        return;
    }

    unsigned stable_ok = 0;
    for (unsigned step = 0; step < 50u; ++step) {
        SILENT_WAIT_US(200000u);
#ifdef SILENT_WORKER_TICK_HOOK
        SILENT_WORKER_TICK_HOOK(2u, step);
#endif
        int cur_pid = 0;
        unsigned cur_target = 0;
        if (!read_sync_worker_record(&cur_pid, &cur_target) ||
            cur_pid != my_pid || cur_target != target)
            return;

        if (read_app_active_initial_bk(&existing_init))
            return;

        struct silent_run tmp;
        memset(&tmp, 0, sizeof tmp);
        unsigned bk = 0;
        uint32_t adf = 0;
        int have_bk = read_beep_backup(&tmp, &bk);
        int have_adf = read_adf_path_once(&adf);
        int want_on = (target == 1u) ? 1 : 0;

        if ((have_bk && bk != target) ||
            (!want_on && have_adf && adf != 0u))
            saw_revert = 1;

        int bk_ok = have_bk && (bk == target);
        int adf_ok = have_adf && (((adf != 0u) ? 1 : 0) == want_on);

        if (!bk_ok || !adf_ok) {
            stable_ok = 0;
            (void)run_beep_testcmd(&tmp, target);
            have_bk = read_beep_backup(&tmp, &bk);
            if (!have_bk || bk != target) {
                (void)write_beep_backup(&tmp, target);
                have_bk = read_beep_backup(&tmp, &bk);
            }
            have_adf = read_adf_path_once(&adf);
            bk_ok = have_bk && (bk == target);
            adf_ok = have_adf && (((adf != 0u) ? 1 : 0) == want_on);
            if (bk_ok && adf_ok)
                stable_ok = 1u;
        } else {
            ++stable_ok;
        }

        if (want_on) {
            if (stable_ok >= 8u)
                break;
        } else {
            if ((!expect_revert || saw_revert) && stable_ok >= 6u)
                break;
        }
    }

    int cur_pid = 0;
    unsigned cur_target = 0;
    if (read_sync_worker_record(&cur_pid, &cur_target) &&
        cur_pid == my_pid && cur_target == target) {
        struct silent_run tmp;
        memset(&tmp, 0, sizeof tmp);
        unsigned bk = 0;
        if (!read_beep_backup(&tmp, &bk) || bk != target)
            (void)write_beep_backup(&tmp, target);
        (void)sync_beep_backup(&tmp);
        if (read_sync_worker_record(&cur_pid, &cur_target) &&
            cur_pid == my_pid && cur_target == target)
            (void)unlink(SILENT_SYSSND_SYNC_PATH);
    }
}

#ifndef SILENT_SPAWN_DEFERRED_BEEP_SYNC
static int spawn_deferred_beep_sync(struct silent_run *r, unsigned target,
                                    unsigned initial_bk)
{
    if (target != 1u && target != 2u)
        return 0;
    cancel_deferred_beep_sync();

    pid_t pid1 = fork();
    if (pid1 < 0) {
        r->sys_errno = SC_ERRNO;
        return 0;
    }
    if (pid1 == 0) {
        (void)setsid();
        int devnull = open("/dev/null", O_RDWR);
        if (devnull >= 0) {
            (void)dup2(devnull, 0);
            (void)dup2(devnull, 1);
            (void)dup2(devnull, 2);
            if (devnull > 2) (void)close(devnull);
        }
        for (int extra = 3; extra < 16; ++extra)
            (void)close(extra);

        pid_t pid2 = fork();
        if (pid2 < 0)
            _exit(1);
        if (pid2 > 0) {
            char pbuf[48];
            int pn = snprintf(pbuf, sizeof pbuf, "%d %u\n", (int)pid2, target);
            if (pn <= 0 || (size_t)pn >= sizeof pbuf ||
                !write_atomic_file(SILENT_SYSSND_SYNC_PATH, pbuf, (size_t)pn)) {
                (void)kill(pid2, SC_SIGKILL);
                _exit(1);
            }
            _exit(0);
        }

        deferred_beep_worker_body((int)getpid(), target, initial_bk);
        _exit(0);
    }

    int st = -1;
    if (waitpid(pid1, &st, 0) != pid1 || (st & 0xffff) != 0)
        return 0;
    return 1;
}
#else
#define spawn_deferred_beep_sync SILENT_SPAWN_DEFERRED_BEEP_SYNC
#endif

static int flush_text_icache(struct silent_run *r, int fd)
{
    /* Reserve 48 KiB anonymous arena to select two non-overlapping 4 KiB slots
     * (uaddr0 and uaddr1 = uaddr0 + 16 KiB) BOTH matching av-cam.bin VA
     * 0x43856000 and VA 0x43852000's 16 KiB VIPT cache color (0x2000). Map
     * PA 0x83856000 and PA 0x83852000 cached (fd opened O_RDWR without O_SYNC)
     * with PROT_READ (avoiding MNT_NOEXEC restrictions on /dev), and flush
     * D/I-cache for both pages across all online CPU cores (0..3). */
    enum { ARENA_LEN = 49152u };
    void *arena = mmap(NULL, ARENA_LEN, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (arena == MAP_FAILED || !arena || ((uintptr_t)arena & 4095u)) {
        r->sys_errno = SC_ERRNO;
        if (arena != MAP_FAILED && arena) (void)munmap(arena, ARENA_LEN);
        return 0;
    }
    uintptr_t base = (uintptr_t)arena;
    uintptr_t aligned0 = (base & ~(uintptr_t)0x3fffu) | SC_VIPT_COLOR;
    if (aligned0 < base) aligned0 += 0x4000u;
    uintptr_t aligned1 = aligned0 + 0x4000u;
    if (aligned1 + 4096u > base + ARENA_LEN) {
        (void)munmap(arena, ARENA_LEN);
        return 0;
    }
    void *uaddr0 = mmap((void *)aligned0, 4096u, PROT_READ, MAP_SHARED | MAP_FIXED,
                        fd, (off_t)SC_PA_SEL_PG);
    if (uaddr0 == MAP_FAILED || (uintptr_t)uaddr0 != aligned0) {
        r->sys_errno = SC_ERRNO;
        (void)munmap(arena, ARENA_LEN);
        return 0;
    }
    void *uaddr1 = mmap((void *)aligned1, 4096u, PROT_READ, MAP_SHARED | MAP_FIXED,
                        fd, (off_t)SC_PA_SYSSND_PG);
    if (uaddr1 == MAP_FAILED || (uintptr_t)uaddr1 != aligned1) {
        r->sys_errno = SC_ERRNO;
        (void)munmap(arena, ARENA_LEN);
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
            (void)*(volatile const uint32_t *)uaddr0;
            (void)*(volatile const uint32_t *)uaddr1;
            SILENT_ORDER();
            if (SILENT_CACHEFLUSH((uintptr_t)uaddr0, (uintptr_t)uaddr0 + 4096u) != 0 ||
                SILENT_CACHEFLUSH((uintptr_t)uaddr1, (uintptr_t)uaddr1 + 4096u) != 0) {
                r->sys_errno = SC_ERRNO;
                if (have_aff) (void)sched_setaffinity(0, sizeof orig_set, &orig_set);
                (void)munmap(arena, ARENA_LEN);
                return 0;
            }
            flushed |= (1u << cpu);
        }
    }
    if (have_aff)
        (void)sched_setaffinity(0, sizeof orig_set, &orig_set);
    if (!flushed) {
        (void)*(volatile const uint32_t *)uaddr0;
        (void)*(volatile const uint32_t *)uaddr1;
        SILENT_ORDER();
        if (SILENT_CACHEFLUSH((uintptr_t)uaddr0, (uintptr_t)uaddr0 + 4096u) != 0 ||
            SILENT_CACHEFLUSH((uintptr_t)uaddr1, (uintptr_t)uaddr1 + 4096u) != 0) {
            r->sys_errno = SC_ERRNO;
            (void)munmap(arena, ARENA_LEN);
            return 0;
        }
        flushed = 1u;
    }
    r->flushed_cpus |= flushed;
    if (munmap(arena, ARENA_LEN) != 0) {
        r->sys_errno = SC_ERRNO;
        return 0;
    }
    return 1;
}

static void best_effort_rollback(struct silent_run *r, int fd)
{
    unsigned char b4[4], b2_b14[2], b2_ff[2], b2_ap[2], b2_snd[2], b2_sbeep[2];
    put32_le(b4, SC_T0_STOCK);
    put16_le(b2_b14, SC_B14_STOCK);
    put16_le(b2_ff, SC_FF_STOCK);
    put16_le(b2_ap, SC_AP_STOCK);
    put16_le(b2_snd, SC_SND_STOCK);
    put16_le(b2_sbeep, SC_SBEEP_STOCK);
    (void)pwrite_exact(r, fd, b4, 4u, SC_PA_T0);
    SILENT_ORDER();
    (void)pwrite_exact(r, fd, b2_b14, 2u, SC_PA_B14);
    (void)pwrite_exact(r, fd, b2_ff, 2u, SC_PA_FF);
    (void)pwrite_exact(r, fd, b2_ap, 2u, SC_PA_APSC);
    (void)pwrite_exact(r, fd, b2_snd, 2u, SC_PA_SPRE);
    (void)pwrite_exact(r, fd, b2_snd, 2u, SC_PA_SPOST);
    (void)pwrite_exact(r, fd, b2_sbeep, 2u, SC_PA_SBEEP);
    (void)flush_text_icache(r, fd);
}

static int restore_shutter_stock(struct silent_run *r, int fd)
{
    unsigned char b4[4], b2_b14[2], b2_ff[2], b2_ap[2], b2_snd[2], b2_sbeep[2];
    put32_le(b4, SC_T0_STOCK);
    put16_le(b2_b14, SC_B14_STOCK);
    put16_le(b2_ff, SC_FF_STOCK);
    put16_le(b2_ap, SC_AP_STOCK);
    put16_le(b2_snd, SC_SND_STOCK);
    put16_le(b2_sbeep, SC_SBEEP_STOCK);

    r->stage = SC_STAGE_WRITE_RODATA;
    if (!pwrite_exact(r, fd, b4, 4u, SC_PA_T0))
        return 0;
    SILENT_ORDER();
    r->stage = SC_STAGE_WRITE_TEXT;
    if (!pwrite_exact(r, fd, b2_b14, 2u, SC_PA_B14) ||
        !pwrite_exact(r, fd, b2_ff, 2u, SC_PA_FF) ||
        !pwrite_exact(r, fd, b2_ap, 2u, SC_PA_APSC) ||
        !pwrite_exact(r, fd, b2_snd, 2u, SC_PA_SPRE) ||
        !pwrite_exact(r, fd, b2_snd, 2u, SC_PA_SPOST) ||
        !pwrite_exact(r, fd, b2_sbeep, 2u, SC_PA_SBEEP))
        return 0;
    SILENT_ORDER();
    r->stage = SC_STAGE_CACHEFLUSH;
    if (!flush_text_icache(r, fd))
        return 0;
    SILENT_ORDER();
    return 1;
}

static int close_mem_fd(struct silent_run *r, int fd)
{
    if (close(fd) != 0) {
        r->sys_errno = SC_ERRNO;
        return 0;
    }
    return 1;
}

static int refresh_syssnd_from_backup(struct silent_run *r)
{
    unsigned bk = 0;
    if (!read_beep_backup(r, &bk)) {
        r->bkup_beep = 0u;
        r->syssnd = SILENT_SYSSND_UNKNOWN;
        return 0;
    }
    r->bkup_beep = (uint8_t)bk;
    r->syssnd = classify_syssnd_val(bk);
    return r->syssnd != SILENT_SYSSND_UNKNOWN;
}

static int run_op(struct silent_run *r)
{
    if (geteuid() != 0 || sysconf(_SC_PAGESIZE) != 4096)
        return SC_REJECTED;

    if (r->op > SILENT_OP_APP_EXIT)
        return SC_BAD_ARGS;

    if (r->op == SILENT_OP_APP_EXIT) {
        (void)unlink(SILENT_APP_ACTIVE_PATH);
        r->stage = SC_STAGE_DONE;
        return SC_OK;
    }

    r->stage = SC_STAGE_OPEN;
    int need_mem_rw = (r->op == SILENT_OP_OFF || r->op == SILENT_OP_SHUTTER_OFF ||
                       r->op == SILENT_OP_ON12 || r->op == SILENT_OP_ON14 ||
                       r->op == SILENT_OP_ON12_SND || r->op == SILENT_OP_ON14_SND);

    int fd = open("/dev/mem", need_mem_rw ? O_RDWR : O_RDONLY);
    if (fd < 0) {
        r->sys_errno = SC_ERRNO;
        return SC_REJECTED;
    }

    r->stage = SC_STAGE_VERIFY_PRE;
    if (!verify_windows(r, fd) || !refresh_syssnd_from_backup(r)) {
        (void)close(fd);
        return SC_REJECTED;
    }

    if (r->op == SILENT_OP_STATUS) {
        if (r->state == SILENT_STATE_UNKNOWN) {
            (void)close(fd);
            return SC_REJECTED;
        }
        int sync_pid = 0;
        unsigned sync_target = 0;
        int resume_rearm = 0;
        if (read_sync_worker_record(&sync_pid, &sync_target)) {
            if (is_our_worker_pid(sync_pid)) {
                cancel_deferred_beep_sync();
                if (!write_app_active_initial_bk(0u)) {
                    (void)close(fd);
                    return SC_CLEANUP_UNVERIFIED;
                }
                if (r->bkup_beep != sync_target) {
                    if (!write_beep_backup(r, sync_target) ||
                        !refresh_syssnd_from_backup(r) ||
                        r->bkup_beep != sync_target) {
                        (void)close(fd);
                        return SC_REJECTED;
                    }
                }
                if (sync_target == 2u && r->adf_path != 0u) {
                    (void)run_beep_testcmd(r, 2u);
                    wait_adf_path_sync(r, fd, 0, 20u);
                }
                resume_rearm = 1;
            } else {
                (void)unlink(SILENT_SYSSND_SYNC_PATH);
            }
        }
        if (!resume_rearm) {
            unsigned existing_init = 0;
            if (!read_app_active_initial_bk(&existing_init)) {
                if (!write_app_active_initial_bk(r->bkup_beep)) {
                    (void)close(fd);
                    return SC_CLEANUP_UNVERIFIED;
                }
            }
        }
        r->stage = SC_STAGE_CLOSE;
        if (!close_mem_fd(r, fd))
            return SC_CLEANUP_UNVERIFIED;
        if (resume_rearm) {
            if (!spawn_deferred_beep_sync(r, sync_target, 0u))
                return SC_CLEANUP_UNVERIFIED;
        }
        r->stage = SC_STAGE_DONE;
        return SC_OK;
    }

    if (r->op == SILENT_OP_ON12 || r->op == SILENT_OP_ON14 ||
        r->op == SILENT_OP_ON12_SND || r->op == SILENT_OP_ON14_SND) {
        if (r->state == SILENT_STATE_UNKNOWN) {
            (void)close(fd);
            return SC_REJECTED;
        }
        int is14 = (r->op == SILENT_OP_ON14 || r->op == SILENT_OP_ON14_SND);
        int is_snd = (r->op == SILENT_OP_ON12_SND || r->op == SILENT_OP_ON14_SND);
        uint16_t target_b14 = is14 ? SC_B14_ACTIVE : SC_B14_STOCK;
        uint16_t target_spost = is_snd ? SC_SND_POST_ON : SC_SND_MUTE;
        uint16_t target_sbeep = is_snd ? SC_SBEEP_ACTIVE : SC_SBEEP_STOCK;
        enum silent_state target_state = is14
            ? (is_snd ? SILENT_STATE_SILENT14_SND : SILENT_STATE_SILENT14)
            : (is_snd ? SILENT_STATE_SILENT12_SND : SILENT_STATE_SILENT12);

        unsigned char b2_b14[2], b2_ff[2], b2_ap[2], b2_spre[2], b2_spost[2], b2_sbeep[2], b4[4];
        put16_le(b2_b14, target_b14);
        put16_le(b2_ff, SC_FF_ACTIVE);
        put16_le(b2_ap, SC_AP_ACTIVE);
        put16_le(b2_spre, SC_SND_MUTE);
        put16_le(b2_spost, target_spost);
        put16_le(b2_sbeep, target_sbeep);
        put32_le(b4, SC_T0_ACTIVE);

        /* Patch .text on both pages and flush I/D-cache across online CPUs
         * BEFORE setting SelectShutterType table[0] = 2 in .rodata. */
        r->stage = SC_STAGE_WRITE_TEXT;
        if (!pwrite_exact(r, fd, b2_b14, 2u, SC_PA_B14) ||
            !pwrite_exact(r, fd, b2_ff, 2u, SC_PA_FF) ||
            !pwrite_exact(r, fd, b2_ap, 2u, SC_PA_APSC) ||
            !pwrite_exact(r, fd, b2_spre, 2u, SC_PA_SPRE) ||
            !pwrite_exact(r, fd, b2_spost, 2u, SC_PA_SPOST) ||
            !pwrite_exact(r, fd, b2_sbeep, 2u, SC_PA_SBEEP)) {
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
        if (!verify_windows(r, fd) || !refresh_syssnd_from_backup(r) ||
            r->state != target_state) {
            best_effort_rollback(r, fd);
            (void)close(fd);
            return SC_CLEANUP_UNVERIFIED;
        }
        r->stage = SC_STAGE_CLOSE;
        if (!close_mem_fd(r, fd))
            return SC_CLEANUP_UNVERIFIED;
        r->stage = SC_STAGE_DONE;
        return SC_OK;
    }

    if (r->op == SILENT_OP_SHUTTER_OFF || r->op == SILENT_OP_OFF) {
        /* Restores all 7 volatile av-cam.bin shutter sites to 100% stock RAM
         * (including healing partial states on OP_OFF) without modifying the
         * user's persistent Sony Audio signals menu setting (0x01070026). */
        if (!restore_shutter_stock(r, fd)) {
            (void)close(fd);
            return SC_CLEANUP_UNVERIFIED;
        }
        r->stage = SC_STAGE_VERIFY_POST;
        if (!verify_windows(r, fd) || !refresh_syssnd_from_backup(r) ||
            r->state != SILENT_STATE_STOCK) {
            (void)close(fd);
            return SC_CLEANUP_UNVERIFIED;
        }
        r->stage = SC_STAGE_CLOSE;
        if (!close_mem_fd(r, fd))
            return SC_CLEANUP_UNVERIFIED;
        r->stage = SC_STAGE_DONE;
        return SC_OK;
    }

    if (r->op == SILENT_OP_SYS_ON || r->op == SILENT_OP_SYS_OFF) {
        if (r->state == SILENT_STATE_UNKNOWN) {
            (void)close(fd);
            return SC_REJECTED;
        }
        int want_on = (r->op == SILENT_OP_SYS_ON);
        unsigned beep_val = want_on ? 1u : 2u;
        unsigned prev_bkup = r->bkup_beep;
        enum silent_syssnd target_syssnd = want_on ? SILENT_SYSSND_ON : SILENT_SYSSND_OFF;
        unsigned initial_bk = 0u;
        int app_active = read_app_active_initial_bk(&initial_bk);
        if (!app_active)
            initial_bk = prev_bkup;

        cancel_deferred_beep_sync();

        r->stage = SC_STAGE_WRITE_SYSSND;
        if (!write_beep_backup(r, beep_val) ||
            !refresh_syssnd_from_backup(r) ||
            r->syssnd != target_syssnd) {
            if (prev_bkup == 1u || prev_bkup == 2u)
                (void)write_beep_backup(r, prev_bkup);
            (void)close(fd);
            return SC_REJECTED;
        }

        r->stage = SC_STAGE_APPLY_SYSSND;
        if (!run_beep_testcmd(r, beep_val)) {
            if (prev_bkup == 1u || prev_bkup == 2u)
                (void)write_beep_backup(r, prev_bkup);
            (void)close(fd);
            return SC_REJECTED;
        }
        wait_adf_path_sync(r, fd, want_on, want_on ? 10u : 40u);

        r->stage = SC_STAGE_VERIFY_POST;
        if (!verify_windows(r, fd) || !refresh_syssnd_from_backup(r) ||
            r->syssnd != target_syssnd) {
            (void)close(fd);
            return SC_CLEANUP_UNVERIFIED;
        }
        r->stage = SC_STAGE_CLOSE;
        if (!close_mem_fd(r, fd))
            return SC_CLEANUP_UNVERIFIED;

        int adf_settled = (((r->adf_path != 0u) ? 1 : 0) == want_on);
        if (app_active || !adf_settled) {
            if (!spawn_deferred_beep_sync(r, beep_val, initial_bk))
                return SC_CLEANUP_UNVERIFIED;
        } else {
            (void)sync_beep_backup(r);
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
        case SILENT_STATE_STOCK:        return "STOCK";
        case SILENT_STATE_SILENT12:     return "SILENT12";
        case SILENT_STATE_SILENT14:     return "SILENT14";
        case SILENT_STATE_SILENT12_SND: return "SILENT12_SND";
        case SILENT_STATE_SILENT14_SND: return "SILENT14_SND";
        default:                        return "UNKNOWN";
    }
}

static const char *syssnd_name(enum silent_syssnd s)
{
    switch (s) {
        case SILENT_SYSSND_OFF: return "OFF";
        case SILENT_SYSSND_ON:  return "ON";
        default:                return "UNKNOWN";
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
                "NONCE=%s OK=1 RC=0 STATE=%s ASND=%s T0=0x%08x FF=0x%04x APSC=0x%04x "
                "B14=0x%04x SPRE=0x%04x SPOST=0x%04x SBEEP=0x%04x "
                "BKUP=0x%02x ADF=0x%08x H7A=0x%02x H86=0x%02x CPUS=0x%x\n",
                nonce, state_name(r->state), syssnd_name(r->syssnd),
                r->t0, r->ff, r->apsc, r->b14, r->spre, r->spost, r->sbeep,
                r->bkup_beep, r->adf_path, r->h7a, r->h86, r->flushed_cpus);
        } else {
            n = snprintf(buf, cap,
                "NONCE=%s OK=0 RC=%d STAGE=%u ERRNO=%d T0=0x%08x FF=0x%04x "
                "APSC=0x%04x B14=0x%04x SPRE=0x%04x SPOST=0x%04x SBEEP=0x%04x "
                "BKUP=0x%02x ADF=0x%08x H7A=0x%02x H86=0x%02x CPUS=0x%x\n",
                nonce, r->code, (unsigned)r->stage, r->sys_errno,
                r->t0, r->ff, r->apsc, r->b14, r->spre, r->spost, r->sbeep,
                r->bkup_beep, r->adf_path, r->h7a, r->h86, r->flushed_cpus);
        }
    } else {
        if (r->code == SC_OK) {
            n = snprintf(buf, cap,
                "SILENTCTL STATE=%s ASND=%s T0=0x%08x FF=0x%04x APSC=0x%04x "
                "B14=0x%04x SPRE=0x%04x SPOST=0x%04x SBEEP=0x%04x "
                "BKUP=0x%02x ADF=0x%08x H7A=0x%02x H86=0x%02x CPUS=0x%x\n",
                state_name(r->state), syssnd_name(r->syssnd),
                r->t0, r->ff, r->apsc, r->b14, r->spre, r->spost, r->sbeep,
                r->bkup_beep, r->adf_path, r->h7a, r->h86, r->flushed_cpus);
        } else {
            n = snprintf(buf, cap,
                "STOP=%d stage=%u errno=%d t0=0x%08x ff=0x%04x apsc=0x%04x "
                "b14=0x%04x spre=0x%04x spost=0x%04x sbeep=0x%04x "
                "bkup=0x%02x adf=0x%08x h7a=0x%02x h86=0x%02x cpus=0x%x\n",
                r->code, (unsigned)r->stage, r->sys_errno,
                r->t0, r->ff, r->apsc, r->b14, r->spre, r->spost, r->sbeep,
                r->bkup_beep, r->adf_path, r->h7a, r->h86, r->flushed_cpus);
        }
    }
    return (n > 0 && (size_t)n < cap) ? n : -1;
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
    else if (strcmp(argv[1], "on12s") == 0)
        op = SILENT_OP_ON12_SND;
    else if (strcmp(argv[1], "on14s") == 0)
        op = SILENT_OP_ON14_SND;
    else if (strcmp(argv[1], "syson") == 0)
        op = SILENT_OP_SYS_ON;
    else if (strcmp(argv[1], "sysoff") == 0)
        op = SILENT_OP_SYS_OFF;
    else if (strcmp(argv[1], "shoff") == 0)
        op = SILENT_OP_SHUTTER_OFF;
    else if (strcmp(argv[1], "exit") == 0)
        op = SILENT_OP_APP_EXIT;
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
    if (op == SILENT_OP_APP_EXIT)
        return rc;
    char line[320];
    int n = format_line(line, sizeof line, &r, nonce);
    if (n < 0)
        return SC_CLEANUP_UNVERIFIED;

    if (out_path) {
        if (!write_atomic_file(out_path, line, (size_t)n))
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
