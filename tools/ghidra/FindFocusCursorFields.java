
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.*;
import ghidra.program.model.scalar.Scalar;
import ghidra.program.model.lang.Register;

import java.util.*;

public class FindFocusCursorFields extends GhidraScript {

    private static final long[] TARGETS = {
        0x2C34,
        0x2C38,
        0x2D14,
        0x2D18
    };

    private static final String[] NAMES = {
        "Cursor position",
        "Cursor dimensions",
        "Neighbor position",
        "Neighbor dimensions"
    };

    private static class Hit {
        Address address;
        String instruction;
        String access;
        String field;
        long offset;

        Hit(Address address, String instruction,
            String access, String field, long offset) {

            this.address = address;
            this.instruction = instruction;
            this.access = access;
            this.field = field;
            this.offset = offset;
        }
    }

    @Override
    public void run() throws Exception {

        Listing listing = currentProgram.getListing();
        FunctionManager fm = currentProgram.getFunctionManager();

        Map<String, List<Hit>> groups = new LinkedHashMap<>();

        int reads = 0;
        int writes = 0;
        int other = 0;
        long scanned = 0;

        boolean foundKnownRead1 = false;
        boolean foundKnownRead2 = false;

        println("========================================");
        println("Focus Cursor Field Access Scanner");
        println("========================================");

        for (int i = 0; i < TARGETS.length; i++) {
            println(String.format(
                "0x%X : %s",
                TARGETS[i], NAMES[i]
            ));
        }

        println("");
        println("Scanning instructions...");

        InstructionIterator instructions =
            listing.getInstructions(true);

        while (instructions.hasNext()) {

            monitor.checkCancelled();

            Instruction ins = instructions.next();
            scanned++;

            if (scanned % 100000 == 0) {
                monitor.setMessage(
                    "Scanned " + scanned + " instructions"
                );
            }

            String mnemonic =
                ins.getMnemonicString().toUpperCase();

            boolean isRead =
                mnemonic.startsWith("LD");

            boolean isWrite =
                mnemonic.startsWith("ST");

            boolean isPair =
                mnemonic.equals("LDP") ||
                mnemonic.equals("STP") ||
                mnemonic.equals("LDNP") ||
                mnemonic.equals("STNP") ||
                mnemonic.equals("LDPSW");

            boolean isAddressCalc =
                mnemonic.equals("ADD") ||
                mnemonic.equals("SUB");

            if (!isRead && !isWrite && !isAddressCalc)
                continue;

            Set<Long> matched = new LinkedHashSet<>();

            for (int op = 0; op < ins.getNumOperands(); op++) {

                String operand =
                    ins.getDefaultOperandRepresentation(op);

                boolean memoryOperand =
                    operand.contains("[");

                if (!memoryOperand && !isAddressCalc)
                    continue;

                Object[] objects = ins.getOpObjects(op);

                for (Object obj : objects) {

                    if (!(obj instanceof Scalar))
                        continue;

                    Scalar scalar = (Scalar)obj;
                    long offset = scalar.getSignedValue();

                    long size = getAccessSize(ins, mnemonic);

                    for (long target : TARGETS) {

                        if (offset == target) {
                            matched.add(target);
                        }

                        // Detect wider and paired accesses
                        // that cover a target field.

                        if (memoryOperand && size > 0 &&
                            target >= offset &&
                            target < offset + size) {

                            matched.add(target);
                        }
                    }
                }
            }

            if (matched.isEmpty())
                continue;

            String access;

            if (isWrite)
                access = isPair ? "PAIR WRITE" : "WRITE";
            else if (isRead)
                access = isPair ? "PAIR READ" : "READ";
            else
                access = "ADDRESS CALC";

            Function function =
                fm.getFunctionContaining(ins.getAddress());

            String group;

            if (function != null) {
                group = function.getName() +
                        " @ " + function.getEntryPoint();
            }
            else {
                group = "(Outside defined function)";
            }

            if (!groups.containsKey(group)) {
                groups.put(group, new ArrayList<Hit>());
            }

            for (long target : matched) {

                String field = getFieldName(target);

                groups.get(group).add(
                    new Hit(
                        ins.getAddress(),
                        ins.toString(),
                        access,
                        field,
                        target
                    )
                );

                if (isWrite)
                    writes++;
                else if (isRead)
                    reads++;
                else
                    other++;

                long addr = ins.getAddress().getOffset();

                if (addr == 0x100389CA8L &&
                    target == 0x2C34) {

                    foundKnownRead1 = true;
                }

                if (addr == 0x100389CACL &&
                    target == 0x2C38) {

                    foundKnownRead2 = true;
                }
            }
        }

        // Prioritize functions containing writes.

        List<Map.Entry<String, List<Hit>>> ordered =
            new ArrayList<>(groups.entrySet());

        ordered.sort((a, b) ->
            Integer.compare(
                countWrites(b.getValue()),
                countWrites(a.getValue())
            )
        );

        for (Map.Entry<String, List<Hit>> entry : ordered) {

            println("");
            println("========================================");
            println("Function: " + entry.getKey());
            println("Matches: " + entry.getValue().size());
            println("Writes: " + countWrites(entry.getValue()));
            println("========================================");

            for (Hit hit : entry.getValue()) {

                println(String.format(
                    "%s | %-12s | +0x%X | %s",
                    hit.address,
                    hit.access,
                    hit.offset,
                    hit.field
                ));

                println("    " + hit.instruction);
            }
        }

        println("");
        println("========================================");
        println("SUMMARY");
        println("========================================");

        println("Instructions scanned: " + scanned);
        println("Function groups: " + groups.size());
        println("Read matches: " + reads);
        println("Write matches: " + writes);
        println("Other matches: " + other);

        println("");
        println("Calibration checks:");

        println(
            "0x100389CA8 / +0x2C34: " +
            (foundKnownRead1 ? "PASS" : "FAIL")
        );

        println(
            "0x100389CAC / +0x2C38: " +
            (foundKnownRead2 ? "PASS" : "FAIL")
        );

        if (!foundKnownRead1 || !foundKnownRead2) {
            println("");
            println("WARNING: Known reads were not recovered.");
            println("Scanner results may be incomplete.");
        }

        println("");
        println("Search complete.");
    }

    private int countWrites(List<Hit> hits) {

        int count = 0;

        for (Hit hit : hits) {
            if (hit.access.contains("WRITE"))
                count++;
        }

        return count;
    }

    private String getFieldName(long offset) {

        for (int i = 0; i < TARGETS.length; i++) {
            if (TARGETS[i] == offset)
                return NAMES[i];
        }

        return "Unknown";
    }

    private long getAccessSize(
        Instruction ins, String mnemonic) {

        if (mnemonic.equals("LDRB") ||
            mnemonic.equals("STRB") ||
            mnemonic.equals("LDURB") ||
            mnemonic.equals("STURB") ||
            mnemonic.equals("LDRSB")) {

            return 1;
        }

        if (mnemonic.equals("LDRH") ||
            mnemonic.equals("STRH") ||
            mnemonic.equals("LDURH") ||
            mnemonic.equals("STURH") ||
            mnemonic.equals("LDRSH")) {

            return 2;
        }

        if (mnemonic.equals("LDRSW"))
            return 4;

        if (mnemonic.equals("LDPSW"))
            return 8;

        boolean pair =
            mnemonic.equals("LDP") ||
            mnemonic.equals("STP") ||
            mnemonic.equals("LDNP") ||
            mnemonic.equals("STNP");

        if (ins.getNumOperands() == 0)
            return 0;

        for (Object obj : ins.getOpObjects(0)) {

            if (obj instanceof Register) {

                Register reg = (Register)obj;

                long bytes =
                    (reg.getBitLength() + 7) / 8;

                return pair ? bytes * 2 : bytes;
            }
        }

        return 0;
    }
}
