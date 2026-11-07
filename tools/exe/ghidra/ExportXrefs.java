// Exportiert je Funktion: Einsprung, Größe, aufgerufene Funktionen und referenzierte Datenadressen.
// Nur Adressen, kein Code. Ausgabe gehört nach ~/dumps/BazookaSue_re/ (nicht ins Repo).
//
// Aufruf headless: -postScript ExportXrefs.java <ausgabe.tsv> [Blockname=.text]
// Format je Zeile: entry \t size \t callees(kommagetrennt) \t datarefs(kommagetrennt)
//@category BazookaSue

import java.io.PrintWriter;
import java.util.TreeSet;

import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.address.AddressSet;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.Instruction;
import ghidra.program.model.mem.MemoryBlock;
import ghidra.program.model.symbol.Reference;

public class ExportXrefs extends GhidraScript {
	@Override
	protected void run() throws Exception {
		String[] args = getScriptArgs();
		String blockName = args.length > 1 ? args[1] : ".text";
		MemoryBlock code = currentProgram.getMemory().getBlock(blockName);
		PrintWriter w = new PrintWriter(args[0], "UTF-8");
		w.println("entry\tsize\tcallees\tdatarefs");
		int n = 0;
		for (Function f : currentProgram.getFunctionManager().getFunctions(
				new AddressSet(code.getStart(), code.getEnd()), true)) {
			TreeSet<String> callees = new TreeSet<>(), data = new TreeSet<>();
			for (Instruction ins : currentProgram.getListing().getInstructions(f.getBody(), true)) {
				for (Reference r : ins.getReferencesFrom()) {
					Address to = r.getToAddress();
					if (!to.isMemoryAddress()) continue;
					if (r.getReferenceType().isCall()) {
						Function g = getFunctionAt(to);
						callees.add((g != null ? g.getEntryPoint() : to).toString());
					} else if (r.getReferenceType().isData() && !code.contains(to)) {
						data.add(to.toString());
					}
				}
			}
			w.println(f.getEntryPoint() + "\t" + f.getBody().getNumAddresses() + "\t" +
				String.join(",", callees) + "\t" + String.join(",", data));
			n++;
		}
		w.close();
		println("XREFS " + n + " Funktionen exportiert nach " + args[0]);
	}
}
