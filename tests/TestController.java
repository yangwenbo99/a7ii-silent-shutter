package org.gianthard.a7iisilentshutter;

import java.io.File;
import java.io.FileOutputStream;
import java.security.MessageDigest;

public final class TestController {
    private static final String B_ON_DEFERRED = "BKUP=0x01 ADF=0x00000000";
    private static final String B_ON_ACTIVE   = "BKUP=0x01 ADF=0x00000001";
    private static final String B_OFF         = "BKUP=0x02 ADF=0x00000000";

    private static void check(boolean cond, String msg) {
        if (!cond) throw new AssertionError(msg);
    }

    public static void main(String[] args) throws Exception {
        Controller c = new Controller();
        check(c.ramState() == Controller.STATE_UNKNOWN, "initial state");
        check(c.sysSoundState() == Controller.SYSSND_UNKNOWN, "initial syssnd");
        check(c.toggleSelectedRow() == Controller.OP_STATUS, "unknown triggers status");

        /* 1. Apply live STOCK status (with Audio signals: Off -> ASND=OFF, BKUP=0x02) */
        String n1 = Controller.formatNonce(0x1234abcd5678ef01L);
        check("1234abcd5678ef01".equals(n1), "hex16 nonce");
        check(Controller.parseIfMatchingNonce(
            "NONCE=ffffffffffffffff OK=1 RC=0 STATE=STOCK ASND=OFF T0=0x00000000 FF=0x204e APSC=0x204f B14=0xd025 SPRE=0x6ddb SPOST=0x6ddb SBEEP=0x2003 " + B_OFF + " H7A=0x00 H86=0x00 CPUS=0x0\n",
            Controller.OP_STATUS, n1) == null, "stale nonce must return null");

        Controller.ParsedReply rStock = Controller.parseIfMatchingNonce(
            "NONCE=1234abcd5678ef01 OK=1 RC=0 STATE=STOCK ASND=OFF T0=0x00000000 FF=0x204e APSC=0x204f B14=0xd025 SPRE=0x6ddb SPOST=0x6ddb SBEEP=0x2003 " + B_OFF + " H7A=0x00 H86=0x00 CPUS=0x0\n",
            Controller.OP_STATUS, n1);
        check(rStock != null && rStock.ok && rStock.state == Controller.STATE_STOCK
            && rStock.sysSound == Controller.SYSSND_OFF, "valid stock status");
        c.applyReply(Controller.OP_STATUS, rStock);
        check(!c.isSilentActive() && !c.is14BitActiveInRam()
            && !c.isSoundActiveInRam() && !c.isSysSoundOn(), "stock flags");
        check("OFF".equals(c.silentValueText())
            && "OFF (12-bit)".equals(c.bit14ValueText())
            && "OFF (muted)".equals(c.soundValueText())
            && "OFF".equals(c.sysSoundValueText()), "stock labels");

        /* 2. Pre-select 14-Bit AND Shutter Sound while Silent Shutter is OFF,
         *    then toggle Row 3 (4. System Sound -> ON via Sony native API) */
        c.moveRow(1);
        check(c.row() == Controller.ROW_BIT14, "moved to row 1");
        check(c.toggleSelectedRow() == -1, "standby 14-bit toggle leaves RAM stock");
        check(c.want14Bit() && "ON  (ready)".equals(c.bit14ValueText()), "14-bit armed");

        c.moveRow(1);
        check(c.row() == Controller.ROW_SOUND, "moved to row 2");
        check(c.toggleSelectedRow() == -1, "standby sound toggle leaves RAM stock");
        check(c.wantSound() && "ON  (ready)".equals(c.soundValueText()), "sound armed");

        c.moveRow(1);
        check(c.row() == Controller.ROW_SYSSND, "moved to row 3");
        check(c.toggleSelectedRow() == Controller.OP_SYS_ON, "OFF -> OP_SYS_ON");
        Controller.ParsedReply rSysOn = Controller.parseIfMatchingNonce(
            "NONCE=0000000000000011 OK=1 RC=0 STATE=STOCK ASND=ON T0=0x00000000 FF=0x204e APSC=0x204f B14=0xd025 SPRE=0x6ddb SPOST=0x6ddb SBEEP=0x2003 " + B_ON_DEFERRED + " H7A=0x00 H86=0x00 CPUS=0x0\n",
            Controller.OP_SYS_ON, "0000000000000011");
        check(rSysOn != null && rSysOn.ok && rSysOn.sysSound == Controller.SYSSND_ON, "valid syson reply");
        c.applyReply(Controller.OP_SYS_ON, rSysOn);
        check(c.isSysSoundOn()
            && "ON".equals(c.sysSoundValueText())
            && "RAM: STOCK (Mech / EFCS)".equals(c.ramBadge())
            && c.message().contains("activates on exit"), "syson deferred status");

        /* Wrap-around navigation back to row 0 */
        c.moveRow(1);
        check(c.row() == Controller.ROW_SILENT, "wrapped to row 0");
        check(c.toggleSelectedRow() == Controller.OP_ON14_SND, "armed 14-bit + sound -> OP_ON14_SND");

        Controller.ParsedReply r14s = Controller.parseIfMatchingNonce(
            "NONCE=0000000000000002 OK=1 RC=0 STATE=SILENT14_SND ASND=ON T0=0x00000002 FF=0x200b APSC=0x2035 B14=0xbf00 SPRE=0x2300 SPOST=0x2302 SBEEP=0x2004 " + B_ON_ACTIVE + " H7A=0x00 H86=0x00 CPUS=0xd\n",
            Controller.OP_ON14_SND, "0000000000000002");
        check(r14s != null && r14s.ok && r14s.state == Controller.STATE_SILENT14_SND, "valid silent14_snd reply");
        c.applyReply(Controller.OP_ON14_SND, r14s);
        check(c.isSilentActive() && c.is14BitActiveInRam() && c.isSoundActiveInRam() && c.isSysSoundOn(), "silent14_snd active");

        /* 3. Up from row 0 wraps to row 3 (System Sound) -> toggle OFF (OP_SYS_OFF) */
        c.moveRow(-1);
        check(c.row() == Controller.ROW_SYSSND, "up from row 0 wraps to row 3");
        check(c.toggleSelectedRow() == Controller.OP_SYS_OFF, "ASND ON -> OP_SYS_OFF");
        Controller.ParsedReply rSysOff = Controller.parseIfMatchingNonce(
            "NONCE=0000000000000012 OK=1 RC=0 STATE=SILENT14_SND ASND=OFF T0=0x00000002 FF=0x200b APSC=0x2035 B14=0xbf00 SPRE=0x2300 SPOST=0x2302 SBEEP=0x2004 " + B_OFF + " H7A=0x00 H86=0x00 CPUS=0x0\n",
            Controller.OP_SYS_OFF, "0000000000000012");
        check(rSysOff != null && rSysOff.ok && rSysOff.sysSound == Controller.SYSSND_OFF, "valid sysoff reply");
        c.applyReply(Controller.OP_SYS_OFF, rSysOff);
        check(!c.isSysSoundOn() && "OFF".equals(c.sysSoundValueText())
            && c.message().contains("saved on exit"), "sysoff active");

        /* 4. Toggle Row 2 (Shutter Sound OFF) -> OP_ON14, Row 1 (14-Bit OFF) -> OP_ON12, Row 2 ON -> OP_ON12_SND */
        c.moveRow(-1);
        check(c.row() == Controller.ROW_SOUND, "row 2");
        check(c.toggleSelectedRow() == Controller.OP_ON14, "live 14+snd -> 14 muted");
        Controller.ParsedReply r14 = Controller.parseIfMatchingNonce(
            "NONCE=0000000000000003 OK=1 RC=0 STATE=SILENT14 ASND=OFF T0=0x00000002 FF=0x200b APSC=0x2035 B14=0xbf00 SPRE=0x2300 SPOST=0x2300 SBEEP=0x2003 " + B_OFF + " H7A=0x00 H86=0x00 CPUS=0xd\n",
            Controller.OP_ON14, "0000000000000003");
        check(r14 != null && r14.ok, "valid silent14 reply");
        c.applyReply(Controller.OP_ON14, r14);

        c.moveRow(-1);
        check(c.row() == Controller.ROW_BIT14, "row 1");
        check(c.toggleSelectedRow() == Controller.OP_ON12, "live 14 -> 12 muted");
        Controller.ParsedReply r12 = Controller.parseIfMatchingNonce(
            "NONCE=0000000000000004 OK=1 RC=0 STATE=SILENT12 ASND=OFF T0=0x00000002 FF=0x200b APSC=0x2035 B14=0xd025 SPRE=0x2300 SPOST=0x2300 SBEEP=0x2003 " + B_OFF + " H7A=0x00 H86=0x00 CPUS=0xd\n",
            Controller.OP_ON12, "0000000000000004");
        check(r12 != null && r12.ok, "valid silent12 reply");
        c.applyReply(Controller.OP_ON12, r12);

        c.moveRow(1);
        check(c.row() == Controller.ROW_SOUND, "row 2");
        check(c.toggleSelectedRow() == Controller.OP_ON12_SND, "live 12 -> 12+snd");
        Controller.ParsedReply r12s = Controller.parseIfMatchingNonce(
            "NONCE=0000000000000005 OK=1 RC=0 STATE=SILENT12_SND ASND=OFF T0=0x00000002 FF=0x200b APSC=0x2035 B14=0xd025 SPRE=0x2300 SPOST=0x2302 SBEEP=0x2004 " + B_OFF + " H7A=0x00 H86=0x00 CPUS=0xd\n",
            Controller.OP_ON12_SND, "0000000000000005");
        check(r12s != null && r12s.ok, "valid silent12_snd reply");
        c.applyReply(Controller.OP_ON12_SND, r12s);

        /* 5. Toggle Row 0 OFF -> OP_SHUTTER_OFF, and Trash -> OP_OFF (both restore
         *    shutter RAM to STOCK while preserving persistent Audio signals!) */
        c.moveRow(-2);
        check(c.row() == Controller.ROW_SILENT, "row 0");
        check(c.toggleSelectedRow() == Controller.OP_SHUTTER_OFF, "silent row -> OP_SHUTTER_OFF");
        Controller.ParsedReply rShOff = Controller.parseIfMatchingNonce(
            "NONCE=0000000000000016 OK=1 RC=0 STATE=STOCK ASND=OFF T0=0x00000000 FF=0x204e APSC=0x204f B14=0xd025 SPRE=0x6ddb SPOST=0x6ddb SBEEP=0x2003 " + B_OFF + " H7A=0x00 H86=0x00 CPUS=0xd\n",
            Controller.OP_SHUTTER_OFF, "0000000000000016");
        check(rShOff != null && rShOff.ok, "valid shoff reply");
        c.applyReply(Controller.OP_SHUTTER_OFF, rShOff);
        check(!c.isSilentActive() && !c.isSysSoundOn(), "shoff preserves ASND=OFF");

        Controller.ParsedReply rOff = Controller.parseIfMatchingNonce(
            "NONCE=0000000000000006 OK=1 RC=0 STATE=STOCK ASND=ON T0=0x00000000 FF=0x204e APSC=0x204f B14=0xd025 SPRE=0x6ddb SPOST=0x6ddb SBEEP=0x2003 " + B_ON_ACTIVE + " H7A=0x00 H86=0x00 CPUS=0xd\n",
            Controller.OP_OFF, "0000000000000006");
        check(rOff != null && rOff.ok, "valid Trash off reply with ASND=ON preserved");
        c.applyReply(Controller.OP_OFF, rOff);
        check(!c.isSilentActive() && c.isSysSoundOn(), "Trash restored shutter stock & preserved ASND=ON");

        /* 6. Negative protocol checks */
        Controller.ParsedReply badTuple = Controller.parseIfMatchingNonce(
            "NONCE=0000000000000007 OK=1 RC=0 STATE=SILENT14_SND ASND=ON T0=0x00000002 FF=0x200b APSC=0x2035 B14=0xbf00 SPRE=0x2300 SPOST=0x2300 SBEEP=0x2004 " + B_ON_ACTIVE + " H7A=0x00 H86=0x00 CPUS=0xd\n",
            Controller.OP_ON14_SND, "0000000000000007");
        check(badTuple != null && !badTuple.ok, "mismatched SPOST must fail");

        Controller.ParsedReply badBkup = Controller.parseIfMatchingNonce(
            "NONCE=0000000000000018 OK=1 RC=0 STATE=STOCK ASND=ON T0=0x00000000 FF=0x204e APSC=0x204f B14=0xd025 SPRE=0x6ddb SPOST=0x6ddb SBEEP=0x2003 BKUP=0x02 ADF=0x00000000 H7A=0x00 H86=0x00 CPUS=0x0\n",
            Controller.OP_SYS_ON, "0000000000000018");
        check(badBkup != null && !badBkup.ok, "ASND=ON with BKUP=0x02 must fail");

        Controller.ParsedReply badSysCpus = Controller.parseIfMatchingNonce(
            "NONCE=0000000000000019 OK=1 RC=0 STATE=STOCK ASND=ON T0=0x00000000 FF=0x204e APSC=0x204f B14=0xd025 SPRE=0x6ddb SPOST=0x6ddb SBEEP=0x2003 " + B_ON_ACTIVE + " H7A=0x00 H86=0x00 CPUS=0xd\n",
            Controller.OP_SYS_ON, "0000000000000019");
        check(badSysCpus != null && !badSysCpus.ok, "non-zero CPUS on OP_SYS_ON must fail");

        Controller.ParsedReply badH = Controller.parseIfMatchingNonce(
            "NONCE=0000000000000008 OK=1 RC=0 STATE=SILENT12 ASND=ON T0=0x00000002 FF=0x200b APSC=0x2035 B14=0xd025 SPRE=0x2300 SPOST=0x2300 SBEEP=0x2003 " + B_ON_ACTIVE + " H7A=0x00 H86=0x01 CPUS=0xd\n",
            Controller.OP_ON12, "0000000000000008");
        check(badH != null && !badH.ok, "non-zero H86 must fail");

        Controller.ParsedReply badCpus = Controller.parseIfMatchingNonce(
            "NONCE=0000000000000009 OK=1 RC=0 STATE=SILENT12 ASND=ON T0=0x00000002 FF=0x200b APSC=0x2035 B14=0xd025 SPRE=0x2300 SPOST=0x2300 SBEEP=0x2003 " + B_ON_ACTIVE + " H7A=0x00 H86=0x00 CPUS=0x0\n",
            Controller.OP_ON12, "0000000000000009");
        check(badCpus != null && !badCpus.ok, "zero CPUS on mutating shutter op must fail");

        Controller.ParsedReply badExitReply = Controller.parseIfMatchingNonce(
            "NONCE=0000000000000020 OK=1 RC=0 STATE=STOCK ASND=ON T0=0x00000000 FF=0x204e APSC=0x204f B14=0xd025 SPRE=0x6ddb SPOST=0x6ddb SBEEP=0x2003 " + B_ON_ACTIVE + " H7A=0x00 H86=0x00 CPUS=0x0\n",
            Controller.OP_APP_EXIT, "0000000000000020");
        check(badExitReply != null && !badExitReply.ok, "OP_APP_EXIT must not be parsed as status reply");

        Controller.ParsedReply helperErr = Controller.parseIfMatchingNonce(
            "NONCE=000000000000000a OK=0 RC=13 STAGE=2 ERRNO=0 T0=0x00000000 FF=0x0000 APSC=0x0000 B14=0x0000 SPRE=0x0000 SPOST=0x0000 SBEEP=0x0000 BKUP=0x00 ADF=0x00000000 H7A=0x00 H86=0x00 CPUS=0x0\n",
            Controller.OP_STATUS, "000000000000000a");
        check(helperErr != null && !helperErr.ok && helperErr.rc == 13, "helper RC=13 propagated");

        /* 7. Preflight SHA-256 & length verification */
        File tmp = new File(args[0], "preflight_sample.bin");
        byte[] sample = "ILCE-7M2-4.01-preflight".getBytes("US-ASCII");
        FileOutputStream out = new FileOutputStream(tmp);
        out.write(sample);
        out.close();
        byte[] dig = MessageDigest.getInstance("SHA-256").digest(sample);
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < dig.length; i++) {
            String h = Integer.toHexString(dig[i] & 0xff);
            if (h.length() == 1) sb.append('0');
            sb.append(h);
        }
        String hex = sb.toString();
        check(Preflight.matchesFile(tmp, sample.length, hex), "preflight exact match");
        check(!Preflight.matchesFile(tmp, sample.length + 1, hex), "preflight wrong size");
        check(!Preflight.matchesFile(tmp, sample.length, "00" + hex.substring(2)), "preflight wrong hash");

        System.out.println("PASS: TestController (4-row UI state machine, Shutter & Sony Audio signals ops, nonce protocol, negative guards, Preflight)");
    }
}
