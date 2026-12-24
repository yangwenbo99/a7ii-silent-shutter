package org.gianthard.a7iisilentshutter;

import java.util.HashMap;
import java.util.Map;

/**
 * Pure Java state machine and verified root-helper reply parser for the two
 * Silent Shutter toggles. Zero Android UI dependencies so all transitions and
 * negative protocol checks run directly under host JVM unit tests.
 */
public final class Controller {
    public static final int OP_STATUS = 0;
    public static final int OP_OFF    = 1;
    public static final int OP_ON12   = 2;
    public static final int OP_ON14   = 3;

    public static final int STATE_UNKNOWN  = 0;
    public static final int STATE_STOCK    = 1;
    public static final int STATE_SILENT12 = 2;
    public static final int STATE_SILENT14 = 3;

    public static final int ROW_SILENT = 0;
    public static final int ROW_BIT14  = 1;
    public static final int ROW_COUNT  = 2;

    private int row = ROW_SILENT;
    private int ramState = STATE_UNKNOWN;
    private boolean want14Bit = false;
    private String message = "Reading live camera RAM state...";
    private String telemetry = "RAM: unverified";
    private boolean error = false;

    public int row() { return row; }
    public int ramState() { return ramState; }
    public boolean want14Bit() { return want14Bit; }
    public String message() { return message; }
    public String telemetry() { return telemetry; }
    public boolean hasError() { return error; }

    public boolean isSilentActive() {
        return ramState == STATE_SILENT12 || ramState == STATE_SILENT14;
    }

    public boolean is14BitActiveInRam() {
        return ramState == STATE_SILENT14;
    }

    public void moveRow(int delta) {
        int next = (row + delta) % ROW_COUNT;
        if (next < 0) next += ROW_COUNT;
        row = next;
    }

    public String ramBadge() {
        switch (ramState) {
            case STATE_STOCK:    return "RAM: STOCK (Mech / EFCS)";
            case STATE_SILENT12: return "RAM: SILENT 12-BIT (0x0b)";
            case STATE_SILENT14: return "RAM: SILENT 14-BIT (0x37)";
            default:             return error ? "RAM: CHECK FAILED" : "RAM: CHECKING...";
        }
    }

    public String silentValueText() {
        if (ramState == STATE_UNKNOWN) return "---";
        return isSilentActive() ? "ON" : "OFF";
    }

    public String bit14ValueText() {
        if (ramState == STATE_SILENT14) return "ON  (14-bit)";
        if (ramState == STATE_SILENT12) return "OFF (12-bit)";
        return want14Bit ? "ON  (ready)" : "OFF (12-bit)";
    }

    /**
     * Computes which native operation to run when the user toggles the
     * currently highlighted row. Returns -1 when only the standby 14-bit
     * preference changed while Silent Shutter is OFF (keeping RAM 100% STOCK).
     */
    public int toggleSelectedRow() {
        if (ramState == STATE_UNKNOWN) {
            return OP_STATUS;
        }
        if (row == ROW_SILENT) {
            if (isSilentActive()) {
                return OP_OFF;
            }
            return want14Bit ? OP_ON14 : OP_ON12;
        }
        /* ROW_BIT14 */
        if (ramState == STATE_SILENT14) {
            want14Bit = false;
            return OP_ON12;
        }
        if (ramState == STATE_SILENT12) {
            want14Bit = true;
            return OP_ON14;
        }
        /* Silent Shutter is currently OFF (RAM == STOCK): toggle standby preference
         * without touching RAM until Silent Shutter is turned ON. */
        want14Bit = !want14Bit;
        error = false;
        message = want14Bit
            ? "14-Bit pre-selected: turn Silent Shutter ON to apply"
            : "12-Bit pre-selected: RAM remains 100% stock while Silent is OFF";
        return -1;
    }

    public void setFatalError(String msg) {
        ramState = STATE_UNKNOWN;
        error = true;
        message = msg;
    }

    public static String formatNonce(long nonce) {
        char[] hex = new char[16];
        long v = nonce;
        for (int i = 15; i >= 0; i--) {
            int d = (int) (v & 0xfL);
            hex[i] = (char) (d < 10 ? ('0' + d) : ('a' + (d - 10)));
            v >>>= 4;
        }
        return new String(hex);
    }

    public static final class ParsedReply {
        public final boolean ok;
        public final int rc;
        public final int state;
        public final String t0;
        public final String ff;
        public final String apsc;
        public final String b14;
        public final int cpus;
        public final String errorReason;

        ParsedReply(boolean ok, int rc, int state, String t0, String ff,
                    String apsc, String b14, int cpus, String errorReason) {
            this.ok = ok;
            this.rc = rc;
            this.state = state;
            this.t0 = t0;
            this.ff = ff;
            this.apsc = apsc;
            this.b14 = b14;
            this.cpus = cpus;
            this.errorReason = errorReason;
        }
    }

    /**
     * Parses one status line only if its NONCE matches expectedNonceHex.
     * Returns null if the file still holds an older nonce (or empty partial read).
     */
    public static ParsedReply parseIfMatchingNonce(String rawContent, int op, String expectedNonceHex) {
        if (rawContent == null || expectedNonceHex == null || expectedNonceHex.length() != 16) {
            return null;
        }
        String line = rawContent.trim();
        if (line.isEmpty() || line.indexOf('\n') >= 0 || line.indexOf('\r') >= 0) {
            return null;
        }
        String[] parts = line.split(" ");
        Map<String, String> kv = new HashMap<String, String>();
        for (int i = 0; i < parts.length; i++) {
            int eq = parts[i].indexOf('=');
            if (eq <= 0 || eq == parts[i].length() - 1) return null;
            String k = parts[i].substring(0, eq);
            if (kv.containsKey(k)) return null;
            kv.put(k, parts[i].substring(eq + 1));
        }
        String nonce = kv.get("NONCE");
        if (!expectedNonceHex.equals(nonce)) {
            return null;
        }

        String okStr = kv.get("OK");
        String rcStr = kv.get("RC");
        String t0 = kv.get("T0");
        String ff = kv.get("FF");
        String apsc = kv.get("APSC");
        String b14 = kv.get("B14");
        String h7a = kv.get("H7A");
        String h86 = kv.get("H86");
        String cpusStr = kv.get("CPUS");
        if (okStr == null || rcStr == null || t0 == null || ff == null
                || apsc == null || b14 == null || h7a == null || h86 == null
                || cpusStr == null) {
            return new ParsedReply(false, -1, STATE_UNKNOWN, "", "", "", "", 0,
                "Malformed helper status record");
        }

        int rc;
        int cpus;
        try {
            rc = Integer.parseInt(rcStr);
            if (!cpusStr.startsWith("0x")) throw new NumberFormatException();
            cpus = Integer.parseInt(cpusStr.substring(2), 16);
        } catch (NumberFormatException e) {
            return new ParsedReply(false, -1, STATE_UNKNOWN, "", "", "", "", 0,
                "Invalid numeric field in helper status");
        }

        if (!"1".equals(okStr) || rc != 0) {
            String stage = kv.get("STAGE");
            return new ParsedReply(false, rc, STATE_UNKNOWN, t0, ff, apsc, b14, cpus,
                "Helper rejected operation (RC=" + rc + ", STAGE=" + (stage != null ? stage : "?") + ")");
        }

        if (!"0x00".equals(h7a) || !"0x00".equals(h86)) {
            return new ParsedReply(false, rc, STATE_UNKNOWN, t0, ff, apsc, b14, cpus,
                "Unexpected non-zero Backup 0x00030072 H flags (" + h7a + "/" + h86 + ")");
        }

        String stateStr = kv.get("STATE");
        int parsedState;
        boolean tupleMatches;
        if ("STOCK".equals(stateStr)) {
            parsedState = STATE_STOCK;
            tupleMatches = "0x00000000".equals(t0) && "0x204e".equals(ff)
                && "0x204f".equals(apsc) && "0xd025".equals(b14);
        } else if ("SILENT12".equals(stateStr)) {
            parsedState = STATE_SILENT12;
            tupleMatches = "0x00000002".equals(t0) && "0x200b".equals(ff)
                && "0x2035".equals(apsc) && "0xd025".equals(b14);
        } else if ("SILENT14".equals(stateStr)) {
            parsedState = STATE_SILENT14;
            tupleMatches = "0x00000002".equals(t0) && "0x200b".equals(ff)
                && "0x2035".equals(apsc) && "0xbf00".equals(b14);
        } else {
            return new ParsedReply(false, rc, STATE_UNKNOWN, t0, ff, apsc, b14, cpus,
                "Unknown helper STATE=" + stateStr);
        }

        if (!tupleMatches) {
            return new ParsedReply(false, rc, STATE_UNKNOWN, t0, ff, apsc, b14, cpus,
                "Site readback inconsistent with STATE=" + stateStr);
        }

        if (op == OP_STATUS) {
            if (cpus != 0) {
                return new ParsedReply(false, rc, STATE_UNKNOWN, t0, ff, apsc, b14, cpus,
                    "Read-only status unexpectedly flushed caches");
            }
        } else {
            int expectedState = (op == OP_OFF) ? STATE_STOCK
                : (op == OP_ON12) ? STATE_SILENT12 : STATE_SILENT14;
            if (parsedState != expectedState || cpus == 0) {
                return new ParsedReply(false, rc, STATE_UNKNOWN, t0, ff, apsc, b14, cpus,
                    "Post-write state or SMP I-cache flush not confirmed");
            }
        }

        return new ParsedReply(true, 0, parsedState, t0, ff, apsc, b14, cpus, null);
    }

    public void applyReply(int op, ParsedReply reply) {
        if (reply == null) {
            setFatalError("Timed out waiting for root helper reply");
            return;
        }
        if (!reply.ok) {
            setFatalError(reply.errorReason);
            return;
        }
        error = false;
        ramState = reply.state;
        if (ramState == STATE_SILENT14) {
            want14Bit = true;
        } else if (ramState == STATE_SILENT12) {
            want14Bit = false;
        }
        telemetry = "T0=" + reply.t0 + "  FF=" + reply.ff + "  APSC=" + reply.apsc
            + "  B14=" + reply.b14 + "  NVRAM=0x00 (untouched)";

        if (ramState == STATE_STOCK) {
            message = (op == OP_OFF)
                ? "Restored 100% stock mechanical / EFCS firmware in RAM"
                : "Stock shutter active (toggle Silent Shutter ON to shoot silently)";
        } else if (ramState == STATE_SILENT12) {
            message = "Silent Shutter ON (12-bit RAW) • Half-press shutter or MENU to shoot";
        } else if (ramState == STATE_SILENT14) {
            message = "Silent Shutter ON (14-bit Single Uncompressed RAW) • Half-press/MENU";
        }
    }
}
