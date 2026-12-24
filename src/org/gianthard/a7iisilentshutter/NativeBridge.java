package org.gianthard.a7iisilentshutter;

/**
 * Lazy Android JNI loader for libsilentjni.so. Loaded only after Preflight
 * confirms ILCE-7M2 firmware 4.01 and libosal_uipc.so SHA-256 identity.
 */
final class NativeBridge {
    private static boolean loaded;

    private NativeBridge() {}

    static synchronized void ensureLoaded() {
        if (!loaded) {
            System.loadLibrary("silentjni");
            loaded = true;
        }
    }

    static native int dispatch(int op, long nonce);
}
