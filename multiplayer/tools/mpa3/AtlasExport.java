// Read-only headless batch export. Changes to function boundaries are in-memory only.
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.pcode.*;
import com.google.gson.*;
import java.io.*;
import java.nio.file.*;
import java.util.*;

public class AtlasExport extends GhidraScript {
    String hex(long n) { return "0x" + Long.toHexString(n); }
    public void run() throws Exception {
        String[] a = getScriptArgs();
        TreeMap<Long,Long> bounds = new TreeMap<>();
        for (String line : Files.readAllLines(Path.of(a[0]))) {
            String[] t = line.split(" ");
            bounds.put(Long.parseUnsignedLong(t[0],16), Long.parseUnsignedLong(t[1],16));
        }
        TreeSet<Long> work = new TreeSet<>();
        HashSet<Long> known = new HashSet<>();
        for (String line : Files.readAllLines(Path.of(a[3]))) known.add(Long.parseUnsignedLong(line,16));
        JsonArray refs = new JsonArray();
        for (String line : Files.readAllLines(Path.of(a[1]))) {
            long seed = Long.parseUnsignedLong(line,16); work.add(seed);
            for (var r : getReferencesTo(toAddr(seed))) {
                JsonObject j = new JsonObject(); j.addProperty("target",hex(seed));
                j.addProperty("site",r.getFromAddress().toString());
                j.addProperty("type",r.getReferenceType().toString()); refs.add(j);
                // Only actual call references expand the bounded worklist.
                if (r.getReferenceType().isCall()) {
                    Long entry = bounds.floorKey(r.getFromAddress().getOffset());
                    if (entry != null && r.getFromAddress().getOffset() <= bounds.get(entry)) work.add(entry);
                }
            }
        }
        DecompInterface d = new DecompInterface(); d.openProgram(currentProgram);
        Gson gson = new GsonBuilder().disableHtmlEscaping().create();
        try (PrintWriter out = new PrintWriter(a[2])) {
            JsonObject header = new JsonObject(); header.addProperty("format","mhnet-ghidra-discovery-v1");
            header.addProperty("program",currentProgram.getName());
            header.addProperty("language",currentProgram.getLanguageID().toString());
            header.add("references",refs); out.println(gson.toJson(header));
            for (long entry : work) {
                monitor.checkCancelled(); JsonObject j = new JsonObject(); j.addProperty("entry",hex(entry));
                if (known.contains(entry)) { j.addProperty("reused_cached_export",true); out.println(gson.toJson(j)); continue; }
                var ad = toAddr(entry); Function f = getFunctionAt(ad);
                if (!bounds.containsKey(entry)) { j.addProperty("error","missing_verified_function_boundary"); out.println(gson.toJson(j)); continue; }
                var body = new AddressSet(ad,toAddr(bounds.get(entry)));
                // Retain reliable Mach-O boundaries rather than an old oversized function.
                ArrayList<Address> remove = new ArrayList<>();
                var others = currentProgram.getFunctionManager().getFunctions(body,true);
                while (others.hasNext()) { var other = others.next(); if (!other.getEntryPoint().equals(ad)) remove.add(other.getEntryPoint()); }
                for (var old : remove) currentProgram.getFunctionManager().removeFunction(old);
                disassemble(ad); if (f == null) f = createFunction(ad,null);
                if (f == null) { j.addProperty("error","function_creation_failed"); out.println(gson.toJson(j)); continue; }
                f.setBody(body); d.flushCache();
                var result = d.decompileFunction(f,20,monitor);
                if (!result.decompileCompleted()) j.addProperty("error",result.getErrorMessage());
                else {
                    j.addProperty("c",result.getDecompiledFunction().getC());
                    JsonArray calls = new JsonArray(); var ops = result.getHighFunction().getPcodeOps();
                    while (ops.hasNext()) {
                        var op = ops.next(); if (op.getOpcode() != PcodeOp.CALL) continue;
                        JsonObject c = new JsonObject(); c.addProperty("site",op.getSeqnum().getTarget().toString());
                        c.addProperty("target",hex(op.getInput(0).getOffset())); JsonArray args = new JsonArray();
                        for (int k=1;k<op.getNumInputs();k++) {
                            var v=op.getInput(k); if(v.isConstant()) args.add(v.getOffset()); else args.add(JsonNull.INSTANCE);
                        }
                        c.add("constant_arguments",args); calls.add(c);
                    }
                    j.add("calls",calls);
                }
                out.println(gson.toJson(j)); out.flush();
            }
            JsonObject complete = new JsonObject(); complete.addProperty("complete",true); out.println(gson.toJson(complete));
        } finally { d.dispose(); }
    }
}
