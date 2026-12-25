// Pre-analysis: give $gp its value from the start-up code across the whole program.
import ghidra.app.script.GhidraScript;
import ghidra.program.model.lang.*;
import java.math.BigInteger;
public class SetGp extends GhidraScript {
    @Override
    public void run() throws Exception {
        Register gp = currentProgram.getRegister("gp");
        currentProgram.getProgramContext().setValue(gp, toAddr(0x80010000L), toAddr(0x8005ffffL), BigInteger.valueOf(0x80045f28L));
    }
}
