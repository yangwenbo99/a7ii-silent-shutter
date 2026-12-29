package org.gianthard.a7iisilentshutter;

import android.app.Activity;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.os.Bundle;
import android.os.SystemClock;
import android.view.KeyEvent;
import android.view.View;
import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicLong;

/**
 * Non-touchscreen 640x480 EVF / rear-LCD UI for Sony ILCE-7M2 firmware 4.01.
 *
 * Physical camera controls (verified against ScalarInput.odex & Generic.kl):
 *   - D-pad Up / Down or Control Wheel (scanCode 522/523): move highlight
 *   - Center (OK), D-pad Left/Right, or Front/Rear Dial (525/526/528/529): toggle
 *   - Trash / Delete button (scanCode 595 / KEYCODE_DEL): restore 100% stock OFF
 *   - MENU (514), BACK, or Shutter Half-Press (S1, scanCode 516/517): exit to shoot
 */
public final class MainActivity extends Activity {
    private static final File STATUS_FILE = new File("/mnt/obb/a7iisilentshutter.status");
    private static final long POLL_TIMEOUT_MS = 3500L;
    private static final long POLL_STEP_MS = 25L;

    /* Sony ScalarInput scanCodes not mapped to standard Android keyCodes in Generic.kl */
    private static final int SCANCODE_S1_1      = 516;
    private static final int SCANCODE_S1_2      = 517;
    private static final int SCANCODE_WHEEL_CW  = 522;
    private static final int SCANCODE_WHEEL_CCW = 523;
    private static final int SCANCODE_DIAL1_CW  = 525;
    private static final int SCANCODE_DIAL1_CCW = 526;
    private static final int SCANCODE_DIAL2_CW  = 528;
    private static final int SCANCODE_DIAL2_CCW = 529;
    private static final int SCANCODE_DELETE    = 595;

    private final Controller controller = new Controller();
    private final Object ipcLock = new Object();
    private final AtomicBoolean busy = new AtomicBoolean(false);
    private final AtomicLong nonceSeq = new AtomicLong(1L);
    private Panel panel;
    private volatile boolean resumed;
    private volatile boolean jniReady;
    private volatile int generation;
    private boolean pendingStatusOnIdle;

    @Override
    public void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        panel = new Panel();
        setContentView(panel);
    }

    @Override
    protected void onResume() {
        super.onResume();
        synchronized (ipcLock) {
            resumed = true;
        }
        panel.invalidate();
        executeAsync(Controller.OP_STATUS);
    }

    @Override
    protected void onPause() {
        synchronized (ipcLock) {
            resumed = false;
            pendingStatusOnIdle = false;
            generation++;
            if (jniReady) {
                try {
                    NativeBridge.dispatch(Controller.OP_APP_EXIT, nextNonce());
                } catch (LinkageError | SecurityException ignored) {
                }
            }
        }
        super.onPause();
    }

    private long nextNonce() {
        long seq = nonceSeq.incrementAndGet();
        long v = (System.nanoTime() << 16) ^ (SystemClock.elapsedRealtime() << 4) ^ seq;
        return (v != 0L) ? v : seq;
    }

    private static String readSmallAscii(File file) {
        if (!file.isFile()) return null;
        FileInputStream in = null;
        try {
            long len = file.length();
            if (len <= 0L || len > 512L) return null;
            byte[] buf = new byte[(int) len];
            in = new FileInputStream(file);
            int pos = 0;
            while (pos < buf.length) {
                int n = in.read(buf, pos, buf.length - pos);
                if (n <= 0) break;
                pos += n;
            }
            return new String(buf, 0, pos, "US-ASCII");
        } catch (IOException | SecurityException e) {
            return null;
        } finally {
            if (in != null) {
                try { in.close(); } catch (IOException ignored) {}
            }
        }
    }

    private void executeAsync(final int op) {
        if (op < 0 || !resumed) {
            panel.invalidate();
            return;
        }
        if (!busy.compareAndSet(false, true)) {
            if (op == Controller.OP_STATUS) {
                pendingStatusOnIdle = true;
            }
            panel.invalidate();
            return;
        }
        pendingStatusOnIdle = false;
        final int token = generation;
        final File libDir = new File(getApplicationInfo().nativeLibraryDir);
        panel.invalidate();

        new Thread(new Runnable() {
            @Override
            public void run() {
                String preflightErr = Preflight.verifyCameraAndHelper(libDir);
                Controller.ParsedReply reply = null;
                if (preflightErr == null) {
                    try {
                        NativeBridge.ensureLoaded();
                        jniReady = true;
                        long nonce = nextNonce();
                        String expectedNonce = Controller.formatNonce(nonce);
                        int rc;
                        boolean cancelled;
                        synchronized (ipcLock) {
                            cancelled = (!resumed || generation != token);
                            rc = cancelled ? 0 : NativeBridge.dispatch(op, nonce);
                        }
                        if (!cancelled) {
                            if (rc != 0) {
                                preflightErr = "OSAL bootin dispatch failed (rc=" + rc + ")";
                            } else {
                                long deadline = SystemClock.elapsedRealtime() + POLL_TIMEOUT_MS;
                                while (SystemClock.elapsedRealtime() < deadline) {
                                    if (!resumed || generation != token) break;
                                    String content = readSmallAscii(STATUS_FILE);
                                    reply = Controller.parseIfMatchingNonce(content, op, expectedNonce);
                                    if (reply != null) break;
                                    try {
                                        Thread.sleep(POLL_STEP_MS);
                                    } catch (InterruptedException ie) {
                                        Thread.currentThread().interrupt();
                                        break;
                                    }
                                }
                            }
                        }
                    } catch (LinkageError | SecurityException e) {
                        preflightErr = "JNI bridge load error: " + e.getClass().getSimpleName();
                    }
                }

                final String errFinal = preflightErr;
                final Controller.ParsedReply replyFinal = reply;
                runOnUiThread(new Runnable() {
                    @Override
                    public void run() {
                        busy.set(false);
                        if (generation == token) {
                            if (errFinal != null) {
                                controller.setFatalError(errFinal);
                            } else {
                                controller.applyReply(op, replyFinal);
                            }
                        }
                        if (pendingStatusOnIdle && resumed) {
                            pendingStatusOnIdle = false;
                            executeAsync(Controller.OP_STATUS);
                        } else {
                            panel.invalidate();
                        }
                    }
                });
            }
        }, "SilentShutterIPC").start();
    }

    @Override
    public boolean onKeyDown(int keyCode, KeyEvent event) {
        if (event.getRepeatCount() != 0) return true;
        int scan = event.getScanCode();

        /* Allow MENU / BACK / Shutter Half-Press exit when idle */
        if (!busy.get()) {
            if (keyCode == KeyEvent.KEYCODE_MENU
                    || keyCode == KeyEvent.KEYCODE_BACK
                    || keyCode == KeyEvent.KEYCODE_FOCUS
                    || keyCode == KeyEvent.KEYCODE_CAMERA
                    || scan == SCANCODE_S1_1
                    || scan == SCANCODE_S1_2) {
                finish();
                return true;
            }
        } else {
            return true;
        }

        if (keyCode == KeyEvent.KEYCODE_DPAD_UP || scan == SCANCODE_WHEEL_CCW) {
            controller.moveRow(-1);
            panel.invalidate();
            return true;
        }
        if (keyCode == KeyEvent.KEYCODE_DPAD_DOWN || scan == SCANCODE_WHEEL_CW) {
            controller.moveRow(1);
            panel.invalidate();
            return true;
        }
        if (keyCode == KeyEvent.KEYCODE_ENTER
                || keyCode == KeyEvent.KEYCODE_DPAD_CENTER
                || keyCode == KeyEvent.KEYCODE_DPAD_LEFT
                || keyCode == KeyEvent.KEYCODE_DPAD_RIGHT
                || scan == SCANCODE_DIAL1_CW
                || scan == SCANCODE_DIAL1_CCW
                || scan == SCANCODE_DIAL2_CW
                || scan == SCANCODE_DIAL2_CCW) {
            int op = controller.toggleSelectedRow();
            if (op >= 0) {
                executeAsync(op);
            } else {
                panel.invalidate();
            }
            return true;
        }
        if (keyCode == KeyEvent.KEYCODE_DEL || scan == SCANCODE_DELETE) {
            executeAsync(Controller.OP_OFF);
            return true;
        }
        return super.onKeyDown(keyCode, event);
    }

    private final class Panel extends View {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final RectF rect = new RectF();

        private static final int BG         = 0xff0f1217;
        private static final int CARD_IDLE  = 0xff1c212b;
        private static final int CARD_FOCUS = 0xffffa338;
        private static final int WHITE      = 0xfff3f5f8;
        private static final int SUBTLE     = 0xff9aa5b4;
        private static final int INK        = 0xff101318;
        private static final int GREEN      = 0xff3ddc97;
        private static final int GOLD       = 0xffffc857;
        private static final int RED        = 0xffff5c5c;

        Panel() {
            super(MainActivity.this);
        }

        private void drawText(Canvas c, String s, float x, float y, float size,
                              int color, Paint.Align align, boolean bold) {
            paint.setColor(color);
            paint.setTextSize(size);
            paint.setTextAlign(align);
            paint.setFakeBoldText(bold);
            c.drawText(s, x, y, paint);
        }

        @Override
        protected void onDraw(Canvas c) {
            c.drawColor(BG);
            float scale = Math.min(getWidth() / 640f, getHeight() / 432f);
            c.translate((getWidth() - 640f * scale) * 0.5f,
                        (getHeight() - 432f * scale) * 0.5f);
            c.scale(scale, scale);

            /* Top Title & Live RAM Status Pill */
            drawText(c, "Silent Shutter  1.1-rc4", 18f, 32f, 24f, WHITE, Paint.Align.LEFT, true);

            int badgeColor = controller.hasError() ? RED
                : controller.is14BitActiveInRam() ? GOLD
                : controller.isSilentActive() ? GREEN
                : SUBTLE;
            drawText(c, controller.ramBadge(), 622f, 32f, 19f, badgeColor, Paint.Align.RIGHT, true);

            /* Divider */
            paint.setColor(0xff262c38);
            c.drawRect(16f, 43f, 624f, 45f, paint);

            /* Four Toggle Rows */
            drawToggleRow(
                c, 0, 52f,
                "1. Silent Shutter",
                "Electronic shutter • Zero curtain wear • RAM only",
                controller.silentValueText(),
                controller.isSilentActive()
            );
            drawToggleRow(
                c, 1, 119f,
                "2. 14-Bit RAW",
                "Single Uncompressed .ARW (Burst/Compressed: 12-bit)",
                controller.bit14ValueText(),
                controller.is14BitActiveInRam()
            );
            drawToggleRow(
                c, 2, 186f,
                "3. Shutter Sound",
                "Capture confirmation beep (needs System Sound: ON)",
                controller.soundValueText(),
                controller.isSoundActiveInRam()
            );
            drawToggleRow(
                c, 3, 253f,
                "4. System Sound",
                "Camera Audio signals (AF & shutter beeps • Setup menu)",
                controller.sysSoundValueText(),
                controller.isSysSoundOn()
            );

            /* Info / Telemetry Box */
            rect.set(16f, 322f, 624f, 356f);
            paint.setColor(0xff161a22);
            c.drawRoundRect(rect, 8f, 8f, paint);
            drawText(c, controller.telemetry(), 26f, 344f, 14.5f, SUBTLE, Paint.Align.LEFT, false);
            drawText(c, "ILCE-7M2 4.01", 614f, 344f, 14.5f, 0xff6e7887, Paint.Align.RIGHT, false);

            /* Live Action / Error Status Line */
            String statusLine = busy.get()
                ? "Applying via bootin root helper... stay idle"
                : controller.message();
            int statusColor = controller.hasError() ? RED
                : busy.get() ? CARD_FOCUS : WHITE;
            drawText(c, statusLine, 18f, 384f, 18.5f, statusColor, Paint.Align.LEFT, false);

            /* Physical Key Footer */
            String footer = busy.get()
                ? "Please wait..."
                : "Up/Down: select   OK/Left/Right: toggle   Trash: stock   Shutter/MENU: exit";
            drawText(c, footer, 18f, 416f, 16.5f, SUBTLE, Paint.Align.LEFT, false);
        }

        private void drawToggleRow(Canvas c, int idx, float top, String title,
                                   String subtitle, String valText, boolean activePill) {
            boolean focused = (controller.row() == idx) && !busy.get();
            rect.set(16f, top, 624f, top + 60f);
            paint.setColor(focused ? CARD_FOCUS : CARD_IDLE);
            c.drawRoundRect(rect, 9f, 9f, paint);

            int fgTitle = focused ? INK : WHITE;
            int fgSub   = focused ? 0xff2a2115 : SUBTLE;
            drawText(c, title, 30f, top + 25f, 20.5f, fgTitle, Paint.Align.LEFT, true);
            drawText(c, subtitle, 30f, top + 48f, 14f, fgSub, Paint.Align.LEFT, false);

            /* State Pill on Right */
            rect.set(448f, top + 11f, 610f, top + 49f);
            paint.setColor(focused ? INK : (activePill ? 0xff1e3a2f : 0xff282f3d));
            c.drawRoundRect(rect, 8f, 8f, paint);

            int pillText = focused
                ? (activePill ? GREEN : WHITE)
                : (activePill ? GREEN : 0xffcfd6e0);
            drawText(c, valText, 529f, top + 36.5f, 18.5f, pillText, Paint.Align.CENTER, true);
        }
    }
}
