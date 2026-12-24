package org.gianthard.a7iisilentshutter;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;

/**
 * Verifies exact Sony ILCE-7M2 firmware 4.01 identity, OSAL UIPC library ABI,
 * and packaged root helper integrity before loading JNI or dispatching IPC.
 */
final class Preflight {
    static final String BUILD_PROP_SHA256 =
        "bb3f9c42fddd39502b31ff9a7e3fdc2cce9ca6c8e5c2e63b17aec49f360f4631";
    static final int BUILD_PROP_SIZE = 1408;

    static final String OSAL_UIPC_SHA256 =
        "9e2089483dfc0f0df1ee71c62a24f080d9f9feca573e9e729cf6770e0346d6ec";
    static final int OSAL_UIPC_SIZE = 29872;

    private Preflight() {}

    static boolean matchesFile(File file, int expectedSize, String expectedSha256) {
        if (file == null || expectedSize <= 0 || expectedSha256 == null
                || expectedSha256.length() != 64) {
            return false;
        }
        try {
            if (!file.isFile() || file.length() != expectedSize) {
                return false;
            }
            MessageDigest md = MessageDigest.getInstance("SHA-256");
            FileInputStream in = new FileInputStream(file);
            try {
                byte[] buf = new byte[4096];
                int total = 0;
                while (total < expectedSize) {
                    int n = in.read(buf, 0, Math.min(buf.length, expectedSize - total));
                    if (n <= 0) return false;
                    md.update(buf, 0, n);
                    total += n;
                }
                if (in.read() != -1) return false;
            } finally {
                in.close();
            }
            byte[] digest = md.digest();
            for (int i = 0; i < 32; i++) {
                int hi = Character.digit(expectedSha256.charAt(2 * i), 16);
                int lo = Character.digit(expectedSha256.charAt(2 * i + 1), 16);
                if (hi < 0 || lo < 0 || (digest[i] & 0xff) != ((hi << 4) | lo)) {
                    return false;
                }
            }
            return true;
        } catch (IOException | SecurityException | NoSuchAlgorithmException e) {
            return false;
        }
    }

    static String verifyCameraAndHelper(File nativeLibDir) {
        if (!matchesFile(new File("/system/build.prop"), BUILD_PROP_SIZE, BUILD_PROP_SHA256)) {
            return "Unsupported firmware: requires Sony A7 II (ILCE-7M2) v4.01";
        }
        if (!matchesFile(new File("/system/lib/libosal_uipc.so"), OSAL_UIPC_SIZE, OSAL_UIPC_SHA256)) {
            return "OSAL UIPC ABI mismatch (/system/lib/libosal_uipc.so)";
        }
        File helper = new File(nativeLibDir, "libsilentctl.so");
        if (!matchesFile(helper, BuildPins.CTL_SIZE, BuildPins.CTL_SHA256) || !helper.canExecute()) {
            return "Helper integrity or permission failure (libsilentctl.so)";
        }
        return null;
    }
}
