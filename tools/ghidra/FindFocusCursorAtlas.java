
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.symbol.Reference;
import ghidra.program.model.symbol.ReferenceIterator;

import java.util.ArrayList;
import java.util.List;

public class FindFocusCursorAtlas extends GhidraScript {

    private static final long BASE = 0x10072E0FCL;
    private static final long START = 0x10072F9B8L - 8;
    private static final long END = 0x10072FD9CL - 8;

    private static class Candidate {
        long address;
        long index;
        int score;
        String output;

        Candidate(long address, long index,
                  int score, String output) {
            this.address = address;
            this.index = index;
            this.score = score;
            this.output = output;
        }
    }

    @Override
    public void run() throws Exception {

        int[][] targets = {
            {1324, 585, 95, 95},
            {904, 740, 80, 80}
        };

        String[] names = {
            "Icon cursor",
            "Monster cursor"
        };

        println(String.format(
            "Search range: 0x%X - 0x%X",
            START, END
        ));

        println("Resource filter: 11");
        println("Flags filter: NONE");

        for (int i = 0; i < targets.length; i++) {

            int[] t = targets[i];
            List<Candidate> candidates = new ArrayList<>();

            for (long addr = START; addr <= END; addr += 12) {

                monitor.checkCancelled();

                Address a = toAddr(addr);

                int x = getShort(a) & 0xffff;
                int y = getShort(a.add(2)) & 0xffff;
                int w = getShort(a.add(4)) & 0xffff;
                int h = getShort(a.add(6)) & 0xffff;
                int flags = getShort(a.add(8)) & 0xffff;
                int resource = getShort(a.add(10)) & 0xffff;

                if (resource != 11 || w == 0 || h == 0)
                    continue;

                long index = (addr - BASE) / 12;

                int px = x * 4;
                int py = y * 4;
                int pw = w * 4;
                int ph = h * 4;

                boolean exact =
                    px == t[0] &&
                    py == t[1] &&
                    pw == t[2] &&
                    ph == t[3];

                boolean contains =
                    px <= t[0] &&
                    py <= t[1] &&
                    px + pw >= t[0] + t[2] &&
                    py + ph >= t[1] + t[3];

                boolean overlaps =
                    px < t[0] + t[2] &&
                    px + pw > t[0] &&
                    py < t[1] + t[3] &&
                    py + ph > t[1];

                int dx = px - t[0];
                int dy = py - t[1];
                int dw = pw - t[2];
                int dh = ph - t[3];

                int distance =
                    Math.abs(dx) +
                    Math.abs(dy) +
                    Math.abs(dw) +
                    Math.abs(dh);

                boolean near = distance <= 64;

                if (!(exact || contains || overlaps || near))
                    continue;

                int overlapWidth = Math.max(0,
                    Math.min(px + pw, t[0] + t[2]) -
                    Math.max(px, t[0])
                );

                int overlapHeight = Math.max(0,
                    Math.min(py + ph, t[1] + t[3]) -
                    Math.max(py, t[1])
                );

                int overlapArea =
                    overlapWidth * overlapHeight;

                int score = 0;

                if (exact) score += 1000;
                if (contains) score += 400;
                if (overlaps) score += 200;
                if (near) score += 50;

                score += Math.min(overlapArea / 10, 150);
                score -= Math.min(distance, 200);

                String matchType;

                if (exact)
                    matchType = "EXACT";
                else if (contains)
                    matchType = "CONTAINS";
                else if (overlaps)
                    matchType = "OVERLAPS";
                else
                    matchType = "NEAR";

                String output = String.format(
                    "Index: %d (0x%X)\n" +
                    "Address: 0x%X\n" +
                    "Match: %s | Score: %d\n" +
                    "Bytes: %s\n" +
                    "Atlas: (%d,%d,%d,%d)\n" +
                    "Pixels: (%d,%d,%d,%d)\n" +
                    "Flags: 0x%04X | Resource: %d\n" +
                    "Delta: (%d,%d,%d,%d)\n" +
                    "References: %s",
                    index, index,
                    addr,
                    matchType, score,
                    descriptorBytes(a),
                    x, y, w, h,
                    px, py, pw, ph,
                    flags, resource,
                    dx, dy, dw, dh,
                    getReferenceSummary(a)
                );

                candidates.add(
                    new Candidate(addr, index, score, output)
                );
            }

            candidates.sort((a, b) -> {
                int result = Integer.compare(b.score, a.score);

                if (result != 0)
                    return result;

                return Long.compare(a.address, b.address);
            });

            println("");
            println("========================================");
            println("Target: " + names[i]);

            println(String.format(
                "Artwork: (%d,%d,%d,%d)",
                t[0], t[1], t[2], t[3]
            ));

            println("Candidates: " + candidates.size());
            println("========================================");

            if (candidates.isEmpty()) {
                println("No candidates found.");
                continue;
            }

            for (int j = 0; j < candidates.size(); j++) {
                println("");
                println("Candidate #" + (j + 1));
                println(candidates.get(j).output);
            }
        }

        println("");
        println("Search complete.");
    }

    private String descriptorBytes(Address a) throws Exception {

        StringBuilder sb = new StringBuilder();

        for (int i = 0; i < 12; i++) {

            if (i > 0)
                sb.append(" ");

            sb.append(String.format(
                "%02X",
                getByte(a.add(i)) & 0xff
            ));
        }

        return sb.toString();
    }

    private String getReferenceSummary(Address a) {

        ReferenceIterator refs =
            currentProgram.getReferenceManager()
                          .getReferencesTo(a);

        StringBuilder sb = new StringBuilder();
        int count = 0;

        while (refs.hasNext()) {

            Reference ref = refs.next();

            if (count < 5) {

                if (count > 0)
                    sb.append(", ");

                sb.append(ref.getFromAddress());
            }

            count++;
        }

        if (count == 0)
            return "0 (no direct references)";

        if (count > 5)
            sb.append(" ...");

        return count + " [" + sb.toString() + "]";
    }
}
