package org.gianthard.a7iisilentshutter;

import java.io.File;
import java.io.FileOutputStream;
import java.security.MessageDigest;

public final class TestController {
    private static void check(boolean cond, String msg) {
        if (!cond) throw new AssertionError(msg);
    }

    public static void main(String[] args) throws Exception {
        Controller c = new Controller();
        check(c.ramState() == Controller.STATE_UNKNOWN, "initial state");
        check(c.toggleSelectedRow() == Controller.OP_STATUS, "unknown triggers status");

        /* 1. Apply live STOCK status */
        String n1 = Controller.formatNonce(0x1234abcd5678ef01L);
        check("1234abcd5678ef01".equals(n1), "hex16 nonce");
        check(Controller.parseIfMatchingNonce(
            "NONCE=ffffffffffffffff OK=1 RC=0 STATE=STOCK T0=0x00000000 FF=0x204e APSC=0x204f B14=0xd025 H7A=0x00 H86=0x00 CPUS=0x0\n",
            Controller.OP_STATUS, n1) == null, "stale nonce must return null");

        Controller.ParsedReply rStock = Controller.parseIfMatchingNonce(
            "NONCE=1234abcd5678ef01 OK=1 RC=0 STATE=STOCK T0=0x00000000 FF=0x204e APSC=0x204f B14=0xd025 H7A=0x00 H86=0x00 CPUS=0x0\n",
            Controller.OP_STATUS, n1);
        check(rStock != null && rStock.ok && rStock.state == Controller.STATE_STOCK, "valid stock status");
        c.applyReply(Controller.OP_STATUS, rStock);
        check(!c.isSilentActive() && !c.is14BitActiveInRam(), "stock flags");
        check("OFF".equals(c.silentValueText()) && "OFF (12-bit)".equals(c.bit14ValueText()), "stock labels");

        /* 2. Pre-select 14-Bit while Silent Shutter is OFF (zero RAM write until Silent turned ON) */
        c.moveRow(1);
        check(c.row() == Controller.ROW_BIT14, "moved to row 1");
        check(c.toggleSelectedRow() == -1, "standby 14-bit toggle leaves RAM stock");
        check(c.want14Bit() && "ON  (ready)".equals(c.bit14ValueText()), "14-bit armed");

        /* 3. Now toggle Silent Shutter ON -> must immediately request OP_ON14! */
        c.moveRow(-1);
        check(c.row() == Controller.ROW_SILENT, "back to row 0");
        check(c.toggleSelectedRow() == Controller.OP_ON14, "armed 14-bit -> OP_ON14");

        String n2 = "0000000000000002";
        Controller.ParsedReply r14 = Controller.parseIfMatchingNonce(
            "NONCE=0000000000000002 OK=1 RC=0 STATE=SILENT14 T0=0x00000002 FF=0x200b APSC=0x2035 B14=0xbf00 H7A=0x00 H86=0x00 CPUS=0x3\n",
            Controller.OP_ON14, n2);
        check(r14 != null && r14.ok && r14.state == Controller.STATE_SILENT14, "valid silent14 reply");
        c.applyReply(Controller.OP_ON14, r14);
        check(c.isSilentActive() && c.is14BitActiveInRam(), "silent14 active");
        check("ON".equals(c.silentValueText()) && "ON  (14-bit)".equals(c.bit14ValueText()), "silent14 labels");

        /* 4. Toggle Row 1 while Silent is ON -> immediately switches live RAM to OP_ON12 */
        c.moveRow(1);
        check(c.toggleSelectedRow() == Controller.OP_ON12, "live 14->12");
        Controller.ParsedReply r12 = Controller.parseIfMatchingNonce(
            "NONCE=0000000000000003 OK=1 RC=0 STATE=SILENT12 T0=0x00000002 FF=0x200b APSC=0x2035 B14=0xd025 H7A=0x00 H86=0x00 CPUS=0x3\n",
            Controller.OP_ON12, "0000000000000003");
        check(r12 != null && r12.ok, "valid silent12 reply");
        c.applyReply(Controller.OP_ON12, r12);
        check(c.isSilentActive() && !c.is14BitActiveInRam(), "silent12 active");

        /* 5. Toggle Row 0 OFF -> restores 100% STOCK */
        c.moveRow(-1);
        check(c.toggleSelectedRow() == Controller.OP_OFF, "silent -> OP_OFF");
        Controller.ParsedReply rOff = Controller.parseIfMatchingNonce(
            "NONCE=0000000000000004 OK=1 RC=0 STATE=STOCK T0=0x00000000 FF=0x204e APSC=0x204f B14=0xd025 H7A=0x00 H86=0x00 CPUS=0x3\n",
            Controller.OP_OFF, "0000000000000004");
        check(rOff != null && rOff.ok, "valid off reply");
        c.applyReply(Controller.OP_OFF, rOff);
        check(!c.isSilentActive(), "back to stock");

        /* 6. Negative protocol checks */
        Controller.ParsedReply badTuple = Controller.parseIfMatchingNonce(
            "NONCE=0000000000000005 OK=1 RC=0 STATE=SILENT14 T0=0x00000002 FF=0x200b APSC=0x2035 B14=0xd025 H7A=0x00 H86=0x00 CPUS=0x3\n",
            Controller.OP_ON14, "0000000000000005");
        check(badTuple != null && !badTuple.ok, "mismatched B14 must fail");

        Controller.ParsedReply badH = Controller.parseIfMatchingNonce(
            "NONCE=0000000000000006 OK=1 RC=0 STATE=SILENT12 T0=0x00000002 FF=0x200b APSC=0x2035 B14=0xd025 H7A=0x00 H86=0x01 CPUS=0x3\n",
            Controller.OP_ON12, "0000000000000006");
        check(badH != null && !badH.ok, "non-zero H86 must fail");

        Controller.ParsedReply badCpus = Controller.parseIfMatchingNonce(
            "NONCE=0000000000000007 OK=1 RC=0 STATE=SILENT12 T0=0x00000002 FF=0x200b APSC=0x2035 B14=0xd025 H7A=0x00 H86=0x00 CPUS=0x0\n",
            Controller.OP_ON12, "0000000000000007");
        check(badCpus != null && !badCpus.ok, "zero CPUS on mutating op must fail");

        Controller.ParsedReply helperErr = Controller.parseIfMatchingNonce(
            "NONCE=0000000000000008 OK=0 RC=13 STAGE=2 ERRNO=0 T0=0x00000000 FF=0x0000 APSC=0x0000 B14=0x0000 H7A=0x00 H86=0x00 CPUS=0x0\n",
            Controller.OP_STATUS, "0000000000000008");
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

        System.out.println("PASS: TestController (UI state machine, nonce protocol, negative guards, Preflight)");
    }
}
