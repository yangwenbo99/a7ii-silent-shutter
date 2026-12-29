#!/bin/bash
# Self-contained offline reproducible build & verification suite for Silent Shutter 1.1-rc4.
# Zero Gradle, zero NDK download, zero network, zero ADB or camera access.
#
# Usage:
#   ./build.sh                  # Signs with $SILENTSHUTTER_SIGN_DIR (official release build)
#   ./build.sh --ephemeral-key  # Generates a one-off local signing key in temp dir for dev verification
set -euo pipefail
umask 077
cd "$(dirname "$0")"
export PATH=/usr/bin LC_ALL=C TZ=UTC
unset JAVA_TOOL_OPTIONS JDK_JAVA_OPTIONS _JAVA_OPTIONS CLASSPATH CPATH \
      C_INCLUDE_PATH CPLUS_INCLUDE_PATH LIBRARY_PATH COMPILER_PATH GCC_EXEC_PREFIX

EPHEMERAL_KEY=0
if [[ "${1:-}" == "--ephemeral-key" && $# -eq 1 ]]; then
    EPHEMERAL_KEY=1
elif [[ $# -ne 0 ]]; then
    echo "Usage: ./build.sh [--ephemeral-key]" >&2
    exit 2
fi

PARENT="$PWD/.."
SDK="${ANDROID_SDK_ROOT:-$PARENT/external/toolchains/android-sdk}"
JDK="${JAVA_HOME:-/usr/lib/jvm/java-21-openjdk}"
WHEEZY_DEB="${A7II_WHEEZY_DEB:-$PARENT/external/toolchains/downloads/pincheck-wheezy.deb}"
ROOTFS_IMG="${A7II_ROOTFS_IMG:-$PARENT/external/firmware/extracted/a7ii-401-rootfs/image.bin}"
ANDROID_IMG="${A7II_ANDROID_IMG:-$PARENT/external/firmware/extracted/a7ii-401-android-system/image.bin}"
AV_CAM_BIN="${A7II_AV_CAM_BIN:-$PARENT/external/firmware/extracted/a7ii-401-files/av-cam.bin}"
LIBOBJ_SO="${A7II_LIBOBJ_SO:-$PARENT/external/firmware/extracted/a7ii-401-files/libObj.so}"
SIGN_DIR="${SILENTSHUTTER_SIGN_DIR:-$PARENT/external/silentshutter-signing}"

TOOLS="$SDK/build-tools/36.0.0"
ANDROID_JAR="$SDK/platforms/android-36/android.jar"

# 1. Verify pinned external SDK & firmware image boundaries
(cd "$SDK" && sha256sum -c --quiet -) < sdk.sha256
python3 -ISB - "$WHEEZY_DEB" "$ROOTFS_IMG" "$ANDROID_IMG" "$AV_CAM_BIN" "$LIBOBJ_SO" <<'PY'
import hashlib, pathlib, sys
expected = [
    ("A7II_WHEEZY_DEB",  sys.argv[1], "52b2b47e331577f1751e21413f4021224458747ba667500196ba35445066e090"),
    ("A7II_ROOTFS_IMG",  sys.argv[2], "d928577f6c286946efc8f12c7c0cc07fabdfa2d7f9a82f476c9c93d08b7bff60"),
    ("A7II_ANDROID_IMG", sys.argv[3], "f562b3b5589edd110d553ff2db7dee6377115f672aae6b42bf85547f1c7f81f9"),
    ("A7II_AV_CAM_BIN",  sys.argv[4], "412658c5c3affe7bb6fe0e0002dee0724fb47237917c729f9051eccac26153a4"),
    ("A7II_LIBOBJ_SO",   sys.argv[5], "76186e16acd2ae0e124f0e5f448120cceae1a1ce881551bc9ba150d776b1f380"),
]
for env_name, p_str, digest in expected:
    p = pathlib.Path(p_str)
    if not p.is_file() or hashlib.sha256(p.read_bytes()).hexdigest() != digest:
        raise SystemExit(f"External input {env_name} missing or SHA-256 mismatch: {p}")
PY

mkdir -p build
WORK=$(mktemp -d "${TMPDIR:-/tmp}/silentshutter-build.XXXXXXXX")
trap 'rm -rf "$WORK"' EXIT
export TMPDIR="$WORK"

if [[ "$EPHEMERAL_KEY" -eq 1 ]]; then
    SIGN_DIR="$WORK/ephemeral-signing"
    mkdir -p "$SIGN_DIR"
    printf 'ephemeral-dev-key-password\n' > "$SIGN_DIR/pass"
    "$JDK/bin/keytool" -genkeypair -keystore "$SIGN_DIR/local.p12" -storetype PKCS12 \
        -storepass "ephemeral-dev-key-password" -keypass "ephemeral-dev-key-password" \
        -alias silentshutter -keyalg RSA -keysize 2048 -sigalg SHA256withRSA \
        -validity 10000 -dname "CN=SilentShutter Dev, OU=A7II, O=Dev, C=CA" >/dev/null 2>&1
fi
if [[ ! -f "$SIGN_DIR/local.p12" || ! -f "$SIGN_DIR/pass" ]]; then
    echo "ERROR: Signing key missing at $SIGN_DIR (set SILENTSHUTTER_SIGN_DIR or pass --ephemeral-key)." >&2
    exit 1
fi

# 2. Generate deterministic 96x96 PNG icon, test .ARW verifier, & run Cortex-A9 QEMU firmware proof
python3 -ISB scripts/gen_icon.py
python3 -ISB scripts/verify_arw.py --self-test
A7II_AV_CAM_BIN="$AV_CAM_BIN" A7II_LIBOBJ_SO="$LIBOBJ_SO" A7II_ROOTFS_IMG="$ROOTFS_IMG" \
    python3 -ISB scripts/verify_firmware_qemu.py

# 3. Extract temporary sysroots & generate firmware guard test slices in $WORK (never in Git)
python3 -ISB - "$WORK" "$WHEEZY_DEB" "$ROOTFS_IMG" "$ANDROID_IMG" "$AV_CAM_BIN" "$LIBOBJ_SO" <<'PY'
import io, pathlib, subprocess, sys, tarfile

work = pathlib.Path(sys.argv[1])
deb, rootfs_img, android_img, av_path, obj_path = map(pathlib.Path, sys.argv[2:7])

crt_dir = "usr/lib/arm-linux-gnueabi"
ar_data = subprocess.check_output(["ar", "p", str(deb), "data.tar.gz"])
with tarfile.open(fileobj=io.BytesIO(ar_data)) as tf:
    for item in tf:
        name = item.name.removeprefix("./")
        if item.isfile() and (
            name.startswith("usr/include/")
            or (str(pathlib.Path(name).parent) == crt_dir
                and pathlib.Path(name).name in ("crt1.o", "crti.o", "crtn.o", "libc_nonshared.a"))
        ):
            tf.extract(item, work / "linux_sysroot", filter="data")

av = av_path.read_bytes()
BASE = 0x43541000
slices = (
    ("TEST_SC_ORIL_64",    av[0:64]),
    ("TEST_SC_BED8_64",    av[0x4385BED0 - BASE : 0x4385BED0 - BASE + 64]),
    ("TEST_SC_SEL_224",    av[0x43856140 - BASE : 0x43856140 - BASE + 224]),
    ("TEST_SC_SYSSND_288", av[0x43852980 - BASE : 0x43852980 - BASE + 288]),
    ("TEST_SC_TBL_16",     av[0x43C1C260 - BASE : 0x43C1C260 - BASE + 16]),
)
hdr_lines = ["/* Auto-generated in temporary build dir for test_silentctl.c */"]
for cname, raw in slices:
    hex_bytes = ",".join(f"0x{b:02x}u" for b in raw)
    hdr_lines.append(f"static const unsigned char {cname}[{len(raw)}] = {{{hex_bytes}}};")
inc_dir = work / "test_include"
inc_dir.mkdir()
(inc_dir / "silentctl_test_slices.h").write_text("\n".join(hdr_lines) + "\n")

linux_lib = work / "linux_lib"
linux_guest = work / "linux_guest/lib"
linux_lib.mkdir()
linux_guest.mkdir(parents=True)
(work / "linux_guest/etc").mkdir()
for etc_f in ("ld.so.cache", "ld.so.preload"):
    (work / "linux_guest/etc" / etc_f).touch()

for name in ("ld-2.11.2.so", "libc-2.11.2.so", "libgcc_s.so.1"):
    blob = subprocess.check_output(["debugfs", "-R", f"cat /lib/{name}", str(rootfs_img)])
    assert blob.startswith(b"\x7fELF"), name
    (linux_lib / name).write_bytes(blob)

(linux_guest / "ld-linux.so.3").write_bytes((linux_lib / "ld-2.11.2.so").read_bytes())
(linux_guest / "libc.so.6").write_bytes((linux_lib / "libc-2.11.2.so").read_bytes())
(linux_guest / "libgcc_s.so.1").write_bytes((linux_lib / "libgcc_s.so.1").read_bytes())

and_sys = work / "android_real"
and_guest = work / "android_guest/system"
and_sys.mkdir()
(and_guest / "bin").mkdir(parents=True)
(and_guest / "lib").mkdir(parents=True)

linker_blob = subprocess.check_output(["debugfs", "-R", "cat /bin/linker", str(android_img)])
assert linker_blob.startswith(b"\x7fELF")
(and_guest / "bin/linker").write_bytes(linker_blob)
(and_guest / "bin/linker").chmod(0o755)

for name in ("libc.so", "libdl.so", "libosal_uipc.so"):
    blob = subprocess.check_output(["debugfs", "-R", f"cat /lib/{name}", str(android_img)])
    assert blob.startswith(b"\x7fELF"), name
    (and_sys / name).write_bytes(blob)
for name in ("libc.so", "libdl.so"):
    (and_guest / "lib" / name).write_bytes((and_sys / name).read_bytes())
PY

# 4. Run host ASan + UBSan test suite on test_silentctl.c (including real
#    fork/pipe/execve/waitpid tests against mock bk.elf exit(255) & testcmd.elf exit(0))
cat > "$WORK/mock_bk.c" <<'EOF'
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "--simulate-sigabrt") == 0)
        abort();

    const char *sp = SILENT_TEST_STATE_PATH;
    FILE *fp = fopen(sp, "rb");
    if (!fp) return 255;
    unsigned bk = 0, adf = 0, wcnt = 0, scnt = 0, tccnt = 0, lasttc = 0;
    int fail_r = 0, fail_w = 0, fail_tc = 0, defer = 0;
    if (fscanf(fp, "bk=%u adf=%u fail_r=%d fail_w=%d fail_tc=%d defer=%d wcnt=%u scnt=%u tccnt=%u lasttc=%u",
               &bk, &adf, &fail_r, &fail_w, &fail_tc, &defer, &wcnt, &scnt, &tccnt, &lasttc) != 10) {
        fclose(fp);
        return 255;
    }
    fclose(fp);

    if (argc == 2 && strcmp(argv[1], "s") == 0) {
        ++scnt;
        fp = fopen(sp, "wb");
        assert(fp != NULL);
        fprintf(fp, "bk=%u adf=%u fail_r=%d fail_w=%d fail_tc=%d defer=%d wcnt=%u scnt=%u tccnt=%u lasttc=%u\n",
                bk, adf, fail_r, fail_w, fail_tc, defer, wcnt, scnt, tccnt, lasttc);
        fclose(fp);
        puts("done");
        return 255; /* Exact Sony ILCE-7M2 4.01 bk.elf exit status! */
    }
    if (argc == 3 && strcmp(argv[1], "r") == 0 && strcmp(argv[2], "01070026") == 0) {
        if (fail_r || (bk != 1u && bk != 2u)) {
            printf("id:01070026 ID error\n");
            return 255;
        }
        printf("id:01070026 size:4 data:\n%02X,00,00,00,\n", bk);
        return 255; /* Exact Sony ILCE-7M2 4.01 bk.elf exit status! */
    }
    if (argc == 4 && strcmp(argv[1], "w") == 0 && strcmp(argv[2], "01070026") == 0) {
        unsigned v = (unsigned)strtoul(argv[3], NULL, 16);
        printf("id:01070026 size:4 data:%02X, 00, 00, 00, \n", v);
        if (fail_w || (v != 1u && v != 2u)) {
            puts("write error");
            return 255;
        }
        bk = v;
        ++wcnt;
        fp = fopen(sp, "wb");
        assert(fp != NULL);
        fprintf(fp, "bk=%u adf=%u fail_r=%d fail_w=%d fail_tc=%d defer=%d wcnt=%u scnt=%u tccnt=%u lasttc=%u\n",
                bk, adf, fail_r, fail_w, fail_tc, defer, wcnt, scnt, tccnt, lasttc);
        fclose(fp);
        return 255; /* Exact Sony ILCE-7M2 4.01 bk.elf exit status! */
    }
    puts("usage: bk command [command-option-and-arguments]");
    return 255;
}
EOF

cat > "$WORK/mock_testcmd.c" <<'EOF'
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv)
{
    if (argc != 7 || strcmp(argv[1], "--sync") != 0 ||
        strcmp(argv[2], "0x83014b") != 0 || strcmp(argv[3], "0x12005004") != 0 ||
        strcmp(argv[4], "1") != 0 || strcmp(argv[5], "0x103") != 0)
        return 255;
    unsigned v = (unsigned)strtoul(argv[6], NULL, 10);
    if (v != 1u && v != 2u)
        return 255;

    const char *sp = SILENT_TEST_STATE_PATH;
    FILE *fp = fopen(sp, "rb");
    if (!fp) return 255;
    unsigned bk = 0, adf = 0, wcnt = 0, scnt = 0, tccnt = 0, lasttc = 0;
    int fail_r = 0, fail_w = 0, fail_tc = 0, defer = 0;
    if (fscanf(fp, "bk=%u adf=%u fail_r=%d fail_w=%d fail_tc=%d defer=%d wcnt=%u scnt=%u tccnt=%u lasttc=%u",
               &bk, &adf, &fail_r, &fail_w, &fail_tc, &defer, &wcnt, &scnt, &tccnt, &lasttc) != 10) {
        fclose(fp);
        return 255;
    }
    fclose(fp);
    if (fail_tc)
        return 255;
    ++tccnt;
    lasttc = v;
    if (v == 2u) {
        adf = 0u;
        bk = 2u;
    } else if (!defer) {
        adf = 1u;
        bk = 1u;
    }

    fp = fopen(sp, "wb");
    assert(fp != NULL);
    fprintf(fp, "bk=%u adf=%u fail_r=%d fail_w=%d fail_tc=%d defer=%d wcnt=%u scnt=%u tccnt=%u lasttc=%u\n",
            bk, adf, fail_r, fail_w, fail_tc, defer, wcnt, scnt, tccnt, lasttc);
    fclose(fp);
    return 0; /* Exact Sony ILCE-7M2 4.01 testcmd.elf success exit status! */
}
EOF

clang -std=c11 -Wall -Wextra -Werror -O1 \
    -DSILENT_TEST_STATE_PATH="\"$WORK/subproc_state.txt\"" \
    "$WORK/mock_bk.c" -o "$WORK/mock_bk"
clang -std=c11 -Wall -Wextra -Werror -O1 \
    -DSILENT_TEST_STATE_PATH="\"$WORK/subproc_state.txt\"" \
    "$WORK/mock_testcmd.c" -o "$WORK/mock_testcmd"

clang -std=c11 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined \
    -DSILENT_TEST_STATE_PATH="\"$WORK/subproc_state.txt\"" \
    -DSILENT_BK_ELF_PATH="\"$WORK/mock_bk\"" \
    -DSILENT_TESTCMD_ELF_PATH="\"$WORK/mock_testcmd\"" \
    -I"$WORK/test_include" -Inative tests/test_silentctl.c -o "$WORK/host_test_silentctl"
ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
    "$WORK/host_test_silentctl"

# 5. Double-build ARMv7 Linux root helper (libsilentctl.so) & run ARMv7 Cortex-A9 QEMU test
build_linux_ctl() {
    local outdir="$1"
    mkdir -p "$outdir"
    local crt="$WORK/linux_sysroot/usr/lib/arm-linux-gnueabi"
    local cflags=(--target=armv7-linux-gnueabi --sysroot="$WORK/linux_sysroot"
        -std=c11 -Wall -Wextra -Werror -O2 -mthumb -mfloat-abi=soft
        -fPIC -ffunction-sections -fstack-protector-strong
        -ffile-prefix-map="$PWD"=.)

    clang "${cflags[@]}" -DSILENT_MOCK_SUBPROCS=1 -I"$WORK/test_include" -Inative \
        -c tests/test_silentctl.c -o "$outdir/test_silentctl.o"
    ld.lld -m armelf_linux_eabi --gc-sections --fatal-warnings -z defs \
        --no-allow-shlib-undefined -z noexecstack -z now -z relro \
        --hash-style=both -z max-page-size=4096 --dynamic-linker=//lib/ld-linux.so.3 \
        -o "$outdir/test_silentctl" "$crt/crt1.o" "$crt/crti.o" "$outdir/test_silentctl.o" \
        "$WORK/linux_lib/libc-2.11.2.so" "$WORK/linux_lib/libgcc_s.so.1" \
        "$crt/libc_nonshared.a" "$WORK/linux_lib/ld-2.11.2.so" "$crt/crtn.o"
    chmod 0700 "$outdir/test_silentctl"
    qemu-arm-static -cpu cortex-a9 -L "$WORK/linux_guest" "$outdir/test_silentctl"

    clang "${cflags[@]}" -Inative -c native/silentctl.c -o "$outdir/silentctl.o"
    ld.lld -m armelf_linux_eabi --gc-sections --fatal-warnings -z defs \
        --no-allow-shlib-undefined -z noexecstack -z now -z relro -s \
        --hash-style=both -z max-page-size=4096 --dynamic-linker=//lib/ld-linux.so.3 \
        -o "$outdir/libsilentctl.so" "$crt/crt1.o" "$crt/crti.o" "$outdir/silentctl.o" \
        "$WORK/linux_lib/libc-2.11.2.so" "$WORK/linux_lib/libgcc_s.so.1" \
        "$crt/libc_nonshared.a" "$WORK/linux_lib/ld-2.11.2.so" "$crt/crtn.o"

    python3 -ISB - "$outdir/libsilentctl.so" <<'PY'
import re, subprocess, sys
desc = subprocess.check_output(["llvm-readelf", "-l", "-d", "-r", sys.argv[1]])
needed = re.findall(rb"Shared library: \[([^]]+)\]", desc)
if (needed != [b"libc.so.6", b"libgcc_s.so.1", b"ld-linux.so.3"]
        or b"interpreter: //lib/ld-linux.so.3]" not in desc
        or re.search(rb"RPATH|RUNPATH|TEXTREL|R_ARM_COPY|RWE", desc)
        or set(re.findall(rb"@GLIBC_([0-9.]+)", desc)) != {b"2.4"}):
    raise SystemExit("Unexpected ABI in libsilentctl.so")
PY
}

build_linux_ctl "$WORK/ctl1"
build_linux_ctl "$WORK/ctl2"
cmp -s "$WORK/ctl1/libsilentctl.so" "$WORK/ctl2/libsilentctl.so" || {
    echo "ERROR: non-reproducible libsilentctl.so" >&2
    exit 1
}

# 6. Double-build ARMv7 Android API 16 JNI bridge (libsilentjni.so) & run Bionic QEMU test
build_android_jni() {
    local outdir="$1"
    mkdir -p "$outdir"
    local cflags=(--target=armv7a-linux-androideabi16 -std=c11 -Wall -Wextra -Werror
        -mthumb -mfloat-abi=soft -Os -fPIC -fvisibility=hidden -fno-builtin
        -ffreestanding -ffile-prefix-map="$PWD"=.)
    local lflags=(-m armelf_linux_eabi --fatal-warnings -z defs -z now -z relro
        -z noexecstack -z max-page-size=4096 --hash-style=sysv)

    clang "${cflags[@]}" -c native/silentjni.c -o "$outdir/silentjni.o"
    ld.lld "${lflags[@]}" -s --shared -soname libsilentjni.so -o "$outdir/libsilentjni.so" \
        "$outdir/silentjni.o" "$WORK/android_real/libosal_uipc.so" "$WORK/android_real/libc.so"

    python3 -ISB - "$outdir/libsilentjni.so" <<'PY'
import re, subprocess, sys
desc = subprocess.check_output(["llvm-readelf", "-l", "-d", "-r", sys.argv[1]])
needed = re.findall(rb"Shared library: \[([^]]+)\]", desc)
if (needed != [b"libosal_uipc.so", b"libc.so"]
        or b"(HASH)" not in desc
        or re.search(rb"RPATH|RUNPATH|TEXTREL|R_ARM_COPY|RWE", desc)):
    raise SystemExit("Unexpected Android ABI in libsilentjni.so")
PY
}

build_android_jni "$WORK/jni1"
build_android_jni "$WORK/jni2"
cmp -s "$WORK/jni1/libsilentjni.so" "$WORK/jni2/libsilentjni.so" || {
    echo "ERROR: non-reproducible libsilentjni.so" >&2
    exit 1
}

clang --target=armv7a-linux-androideabi16 -std=c11 -Wall -Wextra -Werror \
    -mthumb -mfloat-abi=soft -Os -fPIC -fno-builtin -ffreestanding \
    -c tests/mock_osal.c -o "$WORK/mock_osal.o"
clang --target=armv7a-linux-androideabi16 -std=c11 -Wall -Wextra -Werror \
    -mthumb -mfloat-abi=soft -Os -fPIC -fno-builtin -ffreestanding \
    -c tests/test_silentjni.c -o "$WORK/test_silentjni.o"
ld.lld -m armelf_linux_eabi --fatal-warnings -z defs -z now -z relro \
    -z noexecstack -z max-page-size=4096 --hash-style=sysv \
    --shared -soname libosal_uipc.so -o "$WORK/android_guest/system/lib/libosal_uipc.so" \
    "$WORK/mock_osal.o" "$WORK/android_guest/system/lib/libc.so"
cp "$WORK/jni1/libsilentjni.so" "$WORK/android_guest/system/lib/libsilentjni.so"
ld.lld -m armelf_linux_eabi --fatal-warnings -z defs -z now -z relro \
    -z noexecstack -z max-page-size=4096 --hash-style=sysv \
    --dynamic-linker=/system/bin/linker -e _start -o "$WORK/test_silentjni" \
    "$WORK/test_silentjni.o" "$WORK/android_guest/system/lib/libosal_uipc.so" \
    "$WORK/android_guest/system/lib/libdl.so" "$WORK/android_guest/system/lib/libc.so"
chmod 0700 "$WORK/test_silentjni"
qemu-arm-static -cpu cortex-a9 -L "$WORK/android_guest" "$WORK/test_silentjni"
echo "PASS: test_silentjni (Android API 16 Bionic linker + OSAL 0x94020A/0x940005 bridge)"

# 7. Generate BuildPins.java, compile Java UI + run host JVM unit tests + build DEX & signed APK
CTL_SIZE=$(wc -c < "$WORK/ctl1/libsilentctl.so" | tr -d ' ')
CTL_SHA256=$(sha256sum "$WORK/ctl1/libsilentctl.so" | awk '{print $1}')
JNI_SIZE=$(wc -c < "$WORK/jni1/libsilentjni.so" | tr -d ' ')
JNI_SHA256=$(sha256sum "$WORK/jni1/libsilentjni.so" | awk '{print $1}')

PKG_DIR="org/gianthard/a7iisilentshutter"
mkdir -p "$WORK/gen/$PKG_DIR" "$WORK/classes" "$WORK/test_classes"
cat > "$WORK/gen/$PKG_DIR/BuildPins.java" <<EOF
package org.gianthard.a7iisilentshutter;
final class BuildPins {
    static final int CTL_SIZE = ${CTL_SIZE};
    static final String CTL_SHA256 = "${CTL_SHA256}";
    private BuildPins() {}
}
EOF

"$JDK/bin/javac" -encoding UTF-8 -g:none -source 8 -target 8 -Xlint:-options \
    -bootclasspath "$ANDROID_JAR" -d "$WORK/classes" \
    "src/$PKG_DIR"/*.java "$WORK/gen/$PKG_DIR/BuildPins.java"

"$JDK/bin/javac" --release 8 -Xlint:-options -cp "$WORK/classes" \
    -d "$WORK/test_classes" tests/TestController.java
"$JDK/bin/java" -ea -cp "$WORK/classes:$WORK/test_classes" \
    org.gianthard.a7iisilentshutter.TestController "$WORK"

mkdir -p "$WORK/dex1" "$WORK/dex2"
"$JDK/bin/java" -cp "$TOOLS/lib/d8.jar" com.android.tools.r8.D8 --release \
    --min-api 16 --lib "$ANDROID_JAR" --output "$WORK/dex1" \
    "$WORK/classes/$PKG_DIR"/*.class
"$JDK/bin/java" -cp "$TOOLS/lib/d8.jar" com.android.tools.r8.D8 --release \
    --min-api 16 --lib "$ANDROID_JAR" --output "$WORK/dex2" \
    "$WORK/classes/$PKG_DIR"/*.class
cmp -s "$WORK/dex1/classes.dex" "$WORK/dex2/classes.dex" || {
    echo "ERROR: non-reproducible classes.dex" >&2
    exit 1
}

"$TOOLS/aapt" package -M AndroidManifest.xml -S res -I "$ANDROID_JAR" -F "$WORK/base.apk"
python3 -ISB - "$WORK" <<'PY'
import pathlib, sys, zipfile
work = pathlib.Path(sys.argv[1])
fixed_dt = (1980, 1, 1, 0, 0, 0)
with zipfile.ZipFile(work / "base.apk") as base, zipfile.ZipFile(work / "unsigned.apk", "x") as apk:
    for name in sorted(base.namelist()):
        zi = zipfile.ZipInfo(name, fixed_dt)
        compress = zipfile.ZIP_STORED if name == "resources.arsc" or name.endswith(".png") else zipfile.ZIP_DEFLATED
        apk.writestr(zi, base.read(name), compress)
    for arcname, src in (
        ("classes.dex", work / "dex1/classes.dex"),
        ("lib/armeabi-v7a/libsilentjni.so", work / "jni1/libsilentjni.so"),
        ("lib/armeabi-v7a/libsilentctl.so", work / "ctl1/libsilentctl.so"),
    ):
        zi = zipfile.ZipInfo(arcname, fixed_dt)
        apk.writestr(zi, src.read_bytes(), zipfile.ZIP_DEFLATED)
PY

"$TOOLS/zipalign" 4 "$WORK/unsigned.apk" "$WORK/aligned.apk"
"$TOOLS/zipalign" -c 4 "$WORK/aligned.apk"

SIGN=("$JDK/bin/java" -jar "$TOOLS/lib/apksigner.jar")
"${SIGN[@]}" sign --ks "$SIGN_DIR/local.p12" --ks-pass "file:$SIGN_DIR/pass" \
    --min-sdk-version 16 \
    --v1-signing-enabled true --v2-signing-enabled false \
    --v3-signing-enabled false --v4-signing-enabled false \
    --out "$WORK/SilentShutter.apk" "$WORK/aligned.apk"

"${SIGN[@]}" verify --min-sdk-version 16 --max-sdk-version 16 --print-certs \
    "$WORK/SilentShutter.apk" > "$WORK/certs.txt"
"$TOOLS/zipalign" -c 4 "$WORK/SilentShutter.apk"
"$TOOLS/aapt" dump badging "$WORK/SilentShutter.apk" > "$WORK/badging.txt"
grep -Fq "package: name='org.gianthard.a7iisilentshutter' versionCode='5' versionName='1.1-rc4'" "$WORK/badging.txt"
grep -Fq "launchable-activity: name='org.gianthard.a7iisilentshutter.MainActivity'" "$WORK/badging.txt"
if grep -Eq '^uses-permission' "$WORK/badging.txt"; then
    echo "ERROR: APK unexpectedly declares Android permissions!" >&2
    exit 1
fi

python3 -ISB - "$WORK" <<'PY'
import pathlib, sys, zipfile
work = pathlib.Path(sys.argv[1])
with zipfile.ZipFile(work / "SilentShutter.apk") as signed, zipfile.ZipFile(work / "aligned.apk") as aligned:
    s_non_meta = sorted(n for n in signed.namelist() if not n.startswith("META-INF/"))
    a_non_meta = sorted(aligned.namelist())
    if s_non_meta != a_non_meta:
        raise SystemExit(f"Signed member mismatch: {s_non_meta} vs {a_non_meta}")
    for n in a_non_meta:
        if signed.read(n) != aligned.read(n):
            raise SystemExit(f"Signed payload differs for {n}")
PY

cp "$WORK/ctl1/libsilentctl.so" build/libsilentctl.so
cp "$WORK/jni1/libsilentjni.so" build/libsilentjni.so
mv "$WORK/SilentShutter.apk" build/SilentShutter.apk
chmod 0644 build/SilentShutter.apk build/libsilentjni.so build/libsilentctl.so

echo "=== Build & Offline Verification Complete ==="
echo "  libsilentctl.so : ${CTL_SIZE} B  SHA-256 ${CTL_SHA256}"
echo "  libsilentjni.so : ${JNI_SIZE} B  SHA-256 ${JNI_SHA256}"
APK_SIZE=$(wc -c < build/SilentShutter.apk | tr -d ' ')
APK_SHA256=$(sha256sum build/SilentShutter.apk | awk '{print $1}')
echo "  SilentShutter.apk: ${APK_SIZE} B  SHA-256 ${APK_SHA256}"
grep 'Signer #1 certificate SHA-256 digest:' "$WORK/certs.txt"
