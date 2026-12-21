// DecompileAll.java -- disassemble from entry, decompile every function to one C file
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.address.*;
import ghidra.program.model.symbol.*;
import ghidra.app.cmd.disassemble.DisassembleCommand;
import ghidra.app.cmd.function.CreateFunctionCmd;
import java.io.*;

public class DecompileAll extends GhidraScript {
  public void run() throws Exception {
    String[] args = getScriptArgs();
    Address entry = toAddr(Long.decode(args[1]));
    new DisassembleCommand(entry, null, true).applyTo(currentProgram, monitor);
    createFunction(entry, "entry");
    for (String line : java.nio.file.Files.readAllLines(java.nio.file.Paths.get(args[2]))) {
      Address a = toAddr(Long.decode(line.trim()));
      new DisassembleCommand(a, null, true).applyTo(currentProgram, monitor);
      if (getFunctionAt(a) == null) createFunction(a, null);
    }
    analyzeAll(currentProgram);
    DecompInterface d = new DecompInterface();
    d.openProgram(currentProgram);
    PrintWriter out = new PrintWriter(new FileWriter(args[0]));
    int n = 0;
    for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
      DecompileResults r = d.decompileFunction(f, 60, monitor);
      out.println("/* ----- " + f.getName() + " @ " + f.getEntryPoint() + " ----- */");
      if (r.decompileCompleted()) out.println(r.getDecompiledFunction().getC());
      else out.println("/* decompile failed: " + r.getErrorMessage() + " */\n");
      n++;
    }
    out.close();
    println("functions: " + n);
  }
}
