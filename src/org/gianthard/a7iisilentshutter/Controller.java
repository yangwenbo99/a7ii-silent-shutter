package org.gianthard.a7iisilentshutter;

import java.util.HashMap;
import java.util.Map;

/**
 * Pure Java state machine and verified root-helper reply parser for the four
 * Silent Shutter toggles (1. Silent Shutter, 2. 14-Bit RAW, 3. Shutter Sound,
 * 4. System Sound / Audio signals).
 * Zero Android UI dependencies so all transitions and negative protocol checks
 * run directly under host JVM unit tests.
 */
public final class Controller {
    public static final int OP_STATUS      = 0;
    public static final int OP_OFF         = 1;
    public static final int OP_ON12        = 2;
    public static final int OP_ON14        = 3;
    public static final int OP_ON12_SND    = 4;
    public static final int OP_ON14_SND    = 5;
    public static final int OP_SYS_ON      = 6;
    public static final int OP_SYS_OFF     = 7;
    public static final int OP_SHUTTER_OFF = 8;
    public static final int OP_APP_EXIT    = 9;

    public static final int STATE_UNKNOWN      = 0;
    public static final int STATE_STOCK        = 1;
    public static final int STATE_SILENT12     = 2;
    public static final int STATE_SILENT14     = 3;
    public static final int STATE_SILENT12_SND = 4;
    public static final int STATE_SILENT14_SND = 5;

    public static final int SYSSND_UNKNOWN = 0;
    public static final int SYSSND_OFF     = 1;
    public static final int SYSSND_ON      = 2;

    public static final int ROW_SILENT = 0;
    public static final int ROW_BIT14  = 1;
    public static final int ROW_SOUND  = 2;
    public static final int ROW_SYSSND = 3;
    public static final int ROW_COUNT  = 4;

    private int row = ROW_SILENT;
    private int ramState = STATE_UNKNOWN;
    private int sysSoundState = SYSSND_UNKNOWN;
    private boolean want14Bit = false;
    private boolean wantSound = false;
    private String message = "Reading live camera RAM state...";
    private String telemetry = "RAM: unverified";
    private boolean error = false;

    public int row() { return row; }
    public int ramState() { return ramState; }
    public int sysSoundState() { return sysSoundState; }
    public boolean want14Bit() { return want14Bit; }
    public boolean wantSound() { return wantSound; }
    public String message() { return message; }
    public String telemetry() { return telemetry; }
    public boolean hasError() { return error; }

    public boolean isSilentActive() {
        return ramState == STATE_SILENT12
            || ramState == STATE_SILENT14
            || ramState == STATE_SILENT12_SND
            || ramState == STATE_SILENT14_SND;
    }

    public boolean is14BitActiveInRam() {
        return ramState == STATE_SILENT14 || ramState == STATE_SILENT14_SND;
    }

    public boolean isSoundActiveInRam() {
        return ramState == STATE_SILENT12_SND || ramState == STATE_SILENT14_SND;
    }

    public boolean isSysSoundOn() {
        return sysSoundState == SYSSND_ON;
    }

    public void moveRow(int delta) {
        int next = (row + delta) % ROW_COUNT;
        if (next < 0) next += ROW_COUNT;
        row = next;
    }

    public String ramBadge() {
        switch (ramState) {
            case STATE_STOCK:        return "RAM: STOCK (Mech / EFCS)";
            case STATE_SILENT12:     return "RAM: SILENT 12-BIT";
            case STATE_SILENT14:     return "RAM: SILENT 14-BIT";
            case STATE_SILENT12_SND: return "RAM: SILENT 12-BIT + SND";
            case STATE_SILENT14_SND: return "RAM: SILENT 14-BIT + SND";
            default:                 return error ? "RAM: CHECK FAILED" : "RAM: CHECKING...";
        }
    }

    public String silentValueText() {
        if (ramState == STATE_UNKNOWN) return "---";
        return isSilentActive() ? "ON" : "OFF";
    }

    public String bit14ValueText() {
        if (is14BitActiveInRam()) return "ON  (14-bit)";
        if (isSilentActive()) return "OFF (12-bit)";
        return want14Bit ? "ON  (ready)" : "OFF (12-bit)";
    }

    public String soundValueText() {
        if (isSoundActiveInRam()) return "ON  (sound)";
        if (isSilentActive()) return "OFF (muted)";
        return wantSound ? "ON  (ready)" : "OFF (muted)";
    }

    public String sysSoundValueText() {
        switch (sysSoundState) {
            case SYSSND_ON:  return "ON";
            case SYSSND_OFF: return "OFF";
            default:         return "---";
        }
    }

    private int targetOnOp(boolean bit14, boolean sound) {
        if (bit14) {
            return sound ? OP_ON14_SND : OP_ON14;
        }
        return sound ? OP_ON12_SND : OP_ON12;
    }

    /**
     * Computes which native operation to run when the user toggles the
     * currently highlighted row. Returns -1 when only a standby preference
     * (14-bit or Shutter Sound) changed while Silent Shutter is OFF, keeping
     * av-cam.bin RAM 100% STOCK until Silent Shutter is turned ON.
     */
    public int toggleSelectedRow() {
        if (ramState == STATE_UNKNOWN || sysSoundState == SYSSND_UNKNOWN) {
            return OP_STATUS;
        }
        if (row == ROW_SILENT) {
            if (isSilentActive()) {
                return OP_SHUTTER_OFF;
            }
            return targetOnOp(want14Bit, wantSound);
        }
        if (row == ROW_BIT14) {
            if (isSilentActive()) {
                boolean next14 = !is14BitActiveInRam();
                want14Bit = next14;
                return targetOnOp(next14, isSoundActiveInRam());
            }
            want14Bit = !want14Bit;
            error = false;
            message = want14Bit
                ? "14-Bit pre-selected: turn Silent Shutter ON to apply"
                : "12-Bit pre-selected: shutter RAM stays stock while Silent is OFF";
            return -1;
        }
        if (row == ROW_SOUND) {
            if (isSilentActive()) {
                boolean nextSnd = !isSoundActiveInRam();
                wantSound = nextSnd;
                return targetOnOp(is14BitActiveInRam(), nextSnd);
            }
            wantSound = !wantSound;
            error = false;
            message = wantSound
                ? (isSysSoundOn()
                    ? "Shutter Sound pre-selected: turn Silent Shutter ON to apply"
                    : "Shutter Sound pre-selected (turn 4. System Sound ON to hear beep)")
                : "Shutter Sound OFF pre-selected: shutter RAM stays stock";
            return -1;
        }
        /* ROW_SYSSND */
        return isSysSoundOn() ? OP_SYS_OFF : OP_SYS_ON;
    }

    public void setFatalError(String msg) {
        ramState = STATE_UNKNOWN;
        sysSoundState = SYSSND_UNKNOWN;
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
        public final int sysSound;
        public final String asnd;
        public final String adf;
        public final String t0;
        public final String ff;
        public final String apsc;
        public final String b14;
        public final String spre;
        public final String spost;
        public final String sbeep;
        public final int cpus;
        public final String errorReason;

        ParsedReply(boolean ok, int rc, int state, int sysSound, String asnd, String adf,
                    String t0, String ff, String apsc, String b14, String spre,
                    String spost, String sbeep, int cpus, String errorReason) {
            this.ok = ok;
            this.rc = rc;
            this.state = state;
            this.sysSound = sysSound;
            this.asnd = asnd;
            this.adf = adf;
            this.t0 = t0;
            this.ff = ff;
            this.apsc = apsc;
            this.b14 = b14;
            this.spre = spre;
            this.spost = spost;
            this.sbeep = sbeep;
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
        String spre = kv.get("SPRE");
        String spost = kv.get("SPOST");
        String sbeep = kv.get("SBEEP");
        String bkup = kv.get("BKUP");
        String adf = kv.get("ADF");
        String h7a = kv.get("H7A");
        String h86 = kv.get("H86");
        String cpusStr = kv.get("CPUS");
        if (okStr == null || rcStr == null || t0 == null || ff == null
                || apsc == null || b14 == null || spre == null || spost == null
                || sbeep == null || bkup == null || adf == null
                || h7a == null || h86 == null || cpusStr == null) {
            return new ParsedReply(false, -1, STATE_UNKNOWN, SYSSND_UNKNOWN, "", "",
                "", "", "", "", "", "", "", 0, "Malformed helper status record");
        }

        int rc;
        int cpus;
        try {
            rc = Integer.parseInt(rcStr);
            if (!cpusStr.startsWith("0x") || !adf.startsWith("0x")) {
                throw new NumberFormatException();
            }
            cpus = Integer.parseInt(cpusStr.substring(2), 16);
            Long.parseLong(adf.substring(2), 16);
        } catch (NumberFormatException e) {
            return new ParsedReply(false, -1, STATE_UNKNOWN, SYSSND_UNKNOWN, "", "",
                "", "", "", "", "", "", "", 0, "Invalid numeric field in helper status");
        }

        if (!"1".equals(okStr) || rc != 0) {
            String stage = kv.get("STAGE");
            return new ParsedReply(false, rc, STATE_UNKNOWN, SYSSND_UNKNOWN, "", adf,
                t0, ff, apsc, b14, spre, spost, sbeep, cpus,
                "Helper rejected op (RC=" + rc + ", STAGE=" + (stage != null ? stage : "?") + " • Trash restores stock)");
        }

        if (!"0x00".equals(h7a) || !"0x00".equals(h86)) {
            return new ParsedReply(false, rc, STATE_UNKNOWN, SYSSND_UNKNOWN, "", adf,
                t0, ff, apsc, b14, spre, spost, sbeep, cpus,
                "Unexpected non-zero Backup 0x00030072 H flags (" + h7a + "/" + h86 + ")");
        }

        String stateStr = kv.get("STATE");
        int parsedState;
        boolean tupleMatches;
        if ("STOCK".equals(stateStr)) {
            parsedState = STATE_STOCK;
            tupleMatches = "0x00000000".equals(t0) && "0x204e".equals(ff)
                && "0x204f".equals(apsc) && "0xd025".equals(b14)
                && "0x6ddb".equals(spre) && "0x6ddb".equals(spost)
                && "0x2003".equals(sbeep);
        } else if ("SILENT12".equals(stateStr)) {
            parsedState = STATE_SILENT12;
            tupleMatches = "0x00000002".equals(t0) && "0x200b".equals(ff)
                && "0x2035".equals(apsc) && "0xd025".equals(b14)
                && "0x2300".equals(spre) && "0x2300".equals(spost)
                && "0x2003".equals(sbeep);
        } else if ("SILENT14".equals(stateStr)) {
            parsedState = STATE_SILENT14;
            tupleMatches = "0x00000002".equals(t0) && "0x200b".equals(ff)
                && "0x2035".equals(apsc) && "0xbf00".equals(b14)
                && "0x2300".equals(spre) && "0x2300".equals(spost)
                && "0x2003".equals(sbeep);
        } else if ("SILENT12_SND".equals(stateStr)) {
            parsedState = STATE_SILENT12_SND;
            tupleMatches = "0x00000002".equals(t0) && "0x200b".equals(ff)
                && "0x2035".equals(apsc) && "0xd025".equals(b14)
                && "0x2300".equals(spre) && "0x2302".equals(spost)
                && "0x2004".equals(sbeep);
        } else if ("SILENT14_SND".equals(stateStr)) {
            parsedState = STATE_SILENT14_SND;
            tupleMatches = "0x00000002".equals(t0) && "0x200b".equals(ff)
                && "0x2035".equals(apsc) && "0xbf00".equals(b14)
                && "0x2300".equals(spre) && "0x2302".equals(spost)
                && "0x2004".equals(sbeep);
        } else {
            return new ParsedReply(false, rc, STATE_UNKNOWN, SYSSND_UNKNOWN, "", adf,
                t0, ff, apsc, b14, spre, spost, sbeep, cpus,
                "Unknown helper STATE=" + stateStr);
        }

        if (!tupleMatches) {
            return new ParsedReply(false, rc, STATE_UNKNOWN, SYSSND_UNKNOWN, "", adf,
                t0, ff, apsc, b14, spre, spost, sbeep, cpus,
                "Site readback inconsistent with STATE=" + stateStr);
        }

        String asndStr = kv.get("ASND");
        int parsedSysSnd;
        boolean bkupMatches;
        if ("OFF".equals(asndStr)) {
            parsedSysSnd = SYSSND_OFF;
            bkupMatches = "0x02".equals(bkup);
        } else if ("ON".equals(asndStr)) {
            parsedSysSnd = SYSSND_ON;
            bkupMatches = "0x01".equals(bkup);
        } else {
            return new ParsedReply(false, rc, STATE_UNKNOWN, SYSSND_UNKNOWN, "", adf,
                t0, ff, apsc, b14, spre, spost, sbeep, cpus,
                "Unknown helper ASND=" + asndStr);
        }

        if (!bkupMatches) {
            return new ParsedReply(false, rc, STATE_UNKNOWN, SYSSND_UNKNOWN, "", adf,
                t0, ff, apsc, b14, spre, spost, sbeep, cpus,
                "Backup 0x01070026 readback inconsistent with ASND=" + asndStr);
        }

        if (op == OP_STATUS) {
            if (cpus != 0) {
                return new ParsedReply(false, rc, STATE_UNKNOWN, SYSSND_UNKNOWN, "", adf,
                    t0, ff, apsc, b14, spre, spost, sbeep, cpus,
                    "Read-only status unexpectedly flushed caches");
            }
        } else if (op == OP_SYS_ON || op == OP_SYS_OFF) {
            int expectedSys = (op == OP_SYS_ON) ? SYSSND_ON : SYSSND_OFF;
            if (parsedSysSnd != expectedSys || cpus != 0) {
                return new ParsedReply(false, rc, STATE_UNKNOWN, SYSSND_UNKNOWN, "", adf,
                    t0, ff, apsc, b14, spre, spost, sbeep, cpus,
                    "Post-write Audio signals setting not confirmed");
            }
        } else if (op == OP_OFF || op == OP_SHUTTER_OFF) {
            if (parsedState != STATE_STOCK || cpus == 0) {
                return new ParsedReply(false, rc, STATE_UNKNOWN, SYSSND_UNKNOWN, "", adf,
                    t0, ff, apsc, b14, spre, spost, sbeep, cpus,
                    "Shutter stock restoration or SMP flush not confirmed");
            }
        } else {
            int expectedState;
            switch (op) {
                case OP_ON12:     expectedState = STATE_SILENT12; break;
                case OP_ON14:     expectedState = STATE_SILENT14; break;
                case OP_ON12_SND: expectedState = STATE_SILENT12_SND; break;
                case OP_ON14_SND: expectedState = STATE_SILENT14_SND; break;
                default:
                    return new ParsedReply(false, rc, STATE_UNKNOWN, SYSSND_UNKNOWN, "", adf,
                        t0, ff, apsc, b14, spre, spost, sbeep, cpus,
                        "Unexpected client op=" + op);
            }
            if (parsedState != expectedState || cpus == 0) {
                return new ParsedReply(false, rc, STATE_UNKNOWN, SYSSND_UNKNOWN, "", adf,
                    t0, ff, apsc, b14, spre, spost, sbeep, cpus,
                    "Post-write state or SMP I-cache flush not confirmed");
            }
        }

        return new ParsedReply(true, 0, parsedState, parsedSysSnd, asndStr, adf,
            t0, ff, apsc, b14, spre, spost, sbeep, cpus, null);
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
        sysSoundState = reply.sysSound;
        if (isSilentActive()) {
            want14Bit = is14BitActiveInRam();
            wantSound = isSoundActiveInRam();
        }
        telemetry = "T0=" + reply.t0 + " B14=" + reply.b14
            + " SND=" + reply.spost + "/" + reply.sbeep
            + " ASND=" + reply.asnd + " H=0x00";

        if (op == OP_SYS_ON) {
            message = "0x00000000".equals(reply.adf)
                ? "Audio signals ON (saved to Setup • activates on exit)"
                : "Audio signals ON (AF & shutter active • saved on exit)";
            return;
        }
        if (op == OP_SYS_OFF) {
            message = isSoundActiveInRam()
                ? "Audio signals OFF (mutes AF & shutter • saved on exit)"
                : "Audio signals OFF (AF & system muted • saved on exit)";
            return;
        }
        if (op == OP_OFF) {
            message = "Restored 100% stock shutter firmware in RAM";
            return;
        }
        if (op == OP_SHUTTER_OFF) {
            message = "Silent Shutter OFF (shutter RAM restored to stock)";
            return;
        }

        switch (ramState) {
            case STATE_STOCK:
                message = "Stock shutter active (toggle Silent Shutter ON to shoot silently)";
                break;
            case STATE_SILENT12:
                message = "Silent ON (12-bit, sound OFF) • Half-press shutter or MENU to shoot";
                break;
            case STATE_SILENT14:
                message = "Silent ON (14-bit Single RAW, sound OFF) • Half-press/MENU to shoot";
                break;
            case STATE_SILENT12_SND:
                message = isSysSoundOn()
                    ? "Silent ON (12-bit, sound ON) • Half-press shutter or MENU to shoot"
                    : "Silent ON (12-bit, sound ON — turn 4. System Sound ON to hear beep)";
                break;
            case STATE_SILENT14_SND:
                message = isSysSoundOn()
                    ? "Silent ON (14-bit Single, sound ON) • Half-press/MENU to shoot"
                    : "Silent ON (14-bit, sound ON — turn 4. System Sound ON to hear beep)";
                break;
            default:
                break;
        }
    }
}
