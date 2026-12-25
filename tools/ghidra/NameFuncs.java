// Pre-analysis: create and name every function of image 0 in re/symbols.tsv, set $gp. args: <symbols.tsv>
import ghidra.app.script.GhidraScript;
import ghidra.program.model.lang.*;
import ghidra.program.model.address.*;
import ghidra.program.model.symbol.*;
import java.io.*;
import java.math.BigInteger;
public class NameFuncs extends GhidraScript {
    public void run() throws Exception {
        BufferedReader r = new BufferedReader(new FileReader(getScriptArgs()[0]));
        String l;
        while ((l = r.readLine()) != null) {
            String[] f = l.split("\t", -1);
            if (!f[0].equals("0")) continue;
            Address a = toAddr(Long.parseLong(f[1], 16));
            if (f[2].equals("func")) { disassemble(a); createFunction(a, f[3].isEmpty() ? null : f[3]); }
            else if (!f[3].isEmpty()) createLabel(a, f[3], true, SourceType.USER_DEFINED);
        }
        r.close();
    }
}
