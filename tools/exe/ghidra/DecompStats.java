// Dekompiliert alle Funktionen eines Blocks und gibt nur Kennzahlen aus (kein Code):
// Anzahl dekompilierbarer Funktionen, Funktionen mit "unaff_"-Registern, Verteilung der
// Parameteranzahl, Funktionen mit Stackparametern.
//
// Aufruf headless: -postScript DecompStats.java <Label> [Blockname=.text] [tsv-Ausgabe]
// Die optionale TSV (Adresse, Parameter, unaff-Anzahl, Konvention) gehört nach ~/dumps/BazookaSue_re/.
//@category BazookaSue

import java.io.PrintWriter;
import java.util.TreeMap;

import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.AddressSet;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.Parameter;
import ghidra.program.model.mem.MemoryBlock;

public class DecompStats extends GhidraScript {

	@Override
	protected void run() throws Exception {
		String[] args = getScriptArgs();
		String label = args.length > 0 ? args[0] : "?";
		String blockName = args.length > 1 ? args[1] : ".text";
		PrintWriter tsv = args.length > 2 ? new PrintWriter(args[2], "UTF-8") : null;
		if (tsv != null) tsv.println("addr\tparams\tstackparams\tunaff\tconvention");

		MemoryBlock b = currentProgram.getMemory().getBlock(blockName);
		DecompInterface di = new DecompInterface();
		di.openProgram(currentProgram);
		int total = 0, ok = 0, withUnaff = 0, unaffTotal = 0, withStack = 0;
		TreeMap<Integer, Integer> paramHist = new TreeMap<>();
		for (Function f : currentProgram.getFunctionManager().getFunctions(
				new AddressSet(b.getStart(), b.getEnd()), true)) {
			if (monitor.isCancelled()) break;
			total++;
			DecompileResults r = di.decompileFunction(f, 60, monitor);
			if (r == null || !r.decompileCompleted()) {
				println("DECOMP[" + label + "] FEHLER " + f.getEntryPoint() + ": " +
					(r == null ? "null" : r.getErrorMessage().trim().replace('\n', ' ')));
				continue;
			}
			ok++;
			String c = r.getDecompiledFunction().getC();
			int u = 0, idx = 0;
			while ((idx = c.indexOf("unaff_", idx)) >= 0) { u++; idx += 6; }
			if (u > 0) withUnaff++;
			unaffTotal += u;
			int np = f.getParameterCount(), ns = 0;
			for (Parameter p : f.getParameters()) if (p.isStackVariable()) ns++;
			if (ns > 0) withStack++;
			paramHist.merge(np, 1, Integer::sum);
			if (tsv != null) tsv.println(f.getEntryPoint() + "\t" + np + "\t" + ns + "\t" + u + "\t" + f.getCallingConventionName());
		}
		di.dispose();
		if (tsv != null) tsv.close();
		println(String.format("DECOMP[%s] Funktionen %d, dekompiliert %d, mit unaff_ %d (Vorkommen %d), mit Stackparametern %d",
			label, total, ok, withUnaff, unaffTotal, withStack));
		println("DECOMP[" + label + "] Parameteranzahl -> Funktionen: " + paramHist);
	}
}
