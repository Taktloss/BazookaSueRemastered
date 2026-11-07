// Richtet die Watcom-Registerkonvention "__watcall" als Ghidra-Spezifikationserweiterung ein,
// weist sie allen Funktionen im 32-Bit-Codeblock zu und lässt die Parameter neu bestimmen.
//
// Belege für die Konvention (Auswertung aller Funktionsrümpfe in DEMO.EXE, siehe
// docs/engine/calling_convention.md):
//   - Parameter in EAX, EDX, EBX, ECX (in dieser Reihenfolge), weitere über den Stack;
//   - der Aufgerufene räumt Stackparameter ab (ret n) -> extrapop="unknown", Ghidra bestimmt es je Funktion;
//   - Rückgabe in EAX (64 Bit: EDX:EAX), Gleitkomma in ST0;
//   - alle Register außer EAX bleiben aus Sicht des Aufrufers erhalten. Parameterregister darf der
//     Aufgerufene zerstören, darauf verlässt sich aber kein Aufrufer. Deshalb gelten sie hier als "unaffected".
//
// Aufruf headless: -postScript WatcallSetup.java [Blockname=.text]
//@category BazookaSue

import ghidra.app.cmd.function.DecompilerParameterIdCmd;
import ghidra.app.script.GhidraScript;
import ghidra.program.database.SpecExtension;
import ghidra.program.model.address.AddressSet;
import ghidra.program.model.data.Undefined4DataType;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.Instruction;
import ghidra.program.model.listing.Parameter;
import ghidra.program.model.listing.ParameterImpl;
import ghidra.program.model.listing.Variable;
import ghidra.program.model.scalar.Scalar;
import ghidra.program.model.mem.MemoryBlock;
import ghidra.program.model.symbol.SourceType;

public class WatcallSetup extends GhidraScript {

	static final String PROTO =
		"<prototype name=\"__watcall\" extrapop=\"unknown\" stackshift=\"4\">\n" +
		"  <input>\n" +
		"    <pentry minsize=\"1\" maxsize=\"4\"><register name=\"EAX\"/></pentry>\n" +
		"    <pentry minsize=\"1\" maxsize=\"4\"><register name=\"EDX\"/></pentry>\n" +
		"    <pentry minsize=\"1\" maxsize=\"4\"><register name=\"EBX\"/></pentry>\n" +
		"    <pentry minsize=\"1\" maxsize=\"4\"><register name=\"ECX\"/></pentry>\n" +
		"    <pentry minsize=\"1\" maxsize=\"500\" align=\"4\"><addr offset=\"4\" space=\"stack\"/></pentry>\n" +
		"  </input>\n" +
		"  <output killedbycall=\"true\">\n" +
		"    <pentry minsize=\"4\" maxsize=\"10\" metatype=\"float\" extension=\"float\"><register name=\"ST0\"/></pentry>\n" +
		"    <pentry minsize=\"1\" maxsize=\"4\"><register name=\"EAX\"/></pentry>\n" +
		"    <pentry minsize=\"8\" maxsize=\"8\"><addr space=\"join\" piece1=\"EDX\" piece2=\"EAX\"/></pentry>\n" +
		"  </output>\n" +
		"  <unaffected>\n" +
		"    <register name=\"ESP\"/><register name=\"EBP\"/><register name=\"ESI\"/><register name=\"EDI\"/>\n" +
		"    <register name=\"EBX\"/><register name=\"ECX\"/><register name=\"EDX\"/>\n" +
		"  </unaffected>\n" +
		"  <killedbycall><register name=\"ST0\"/><register name=\"ST1\"/></killedbycall>\n" +
		"</prototype>\n";

	@Override
	protected void run() throws Exception {
		String[] args = getScriptArgs();
		String blockName = args.length > 0 ? args[0] : ".text";
		SpecExtension ext = new SpecExtension(currentProgram);
		ext.addReplaceCompilerSpecExtension(PROTO, monitor);
		println("WATCALL Erweiterung installiert");

		MemoryBlock b = currentProgram.getMemory().getBlock(blockName);
		AddressSet set = new AddressSet(b.getStart(), b.getEnd());
		int n = 0;
		for (Function f : currentProgram.getFunctionManager().getFunctions(set, true)) {
			f.setCallingConvention("__watcall");
			n++;
		}
		println("WATCALL Konvention gesetzt bei " + n + " Funktionen in " + blockName);

		// Parameter und Rückgabe neu bestimmen (nur nicht vom Nutzer gesetzte Signaturen überschreiben)
		DecompilerParameterIdCmd cmd = new DecompilerParameterIdCmd("WatcallParamId", set,
			SourceType.ANALYSIS, false, false, 60);
		boolean ok = cmd.applyTo(currentProgram, monitor);
		println("WATCALL Parameter-ID " + (ok ? "fertig" : "FEHLER: " + cmd.getStatusMsg()));

		// Abgleich mit den RET-Befehlen der Funktion (gerechnet in belegten 4-Byte-Stackslots):
		//  - nur "ret" (Aufrufer räumt ab), aber Stackparameter erkannt -> __cdecl (Watcom: variadische
		//    Funktionen übergeben alles auf dem Stack);
		//  - einheitlich "ret n", aber weniger als n/4 Stackparameter -> fehlende (ungenutzte) Stackparameter
		//    als undefined4 ergänzen, damit Aufrufe den Stack richtig bilanzieren.
		AddressSet cdeclSet = new AddressSet();
		int padded = 0, over = 0;
		for (Function f : currentProgram.getFunctionManager().getFunctions(set, true)) {
			java.util.Set<Long> rets = new java.util.TreeSet<>();
			for (Instruction ins : currentProgram.getListing().getInstructions(f.getBody(), true)) {
				if (!ins.getMnemonicString().equalsIgnoreCase("RET")) continue;
				Scalar s = ins.getNumOperands() > 0 ? ins.getScalar(0) : null;
				rets.add(s == null ? 0L : s.getUnsignedValue());
			}
			if (rets.size() != 1) continue;
			long k = rets.iterator().next() / 4;
			java.util.List<Parameter> ps = new java.util.ArrayList<>(java.util.Arrays.asList(f.getParameters()));
			java.util.Set<Integer> stackOffs = new java.util.TreeSet<>();
			for (Parameter p : ps) {
				if (!p.isStackVariable()) continue;
				int len = Math.max(4, (p.getLength() + 3) & ~3);
				for (int o = p.getStackOffset(); o < p.getStackOffset() + len; o += 4) stackOffs.add(o);
			}
			if (k == 0 && !stackOffs.isEmpty()) {
				f.setCallingConvention("__cdecl");
				cdeclSet.add(f.getEntryPoint());
			} else if (k > stackOffs.size()) {
				java.util.List<Variable> np = new java.util.ArrayList<>();
				for (Parameter p : ps) np.add(new ParameterImpl(p.getName(), p.getDataType(),
					p.getVariableStorage(), currentProgram));
				for (int i = 0; i < k; i++) {
					int off = 4 + 4 * i;
					if (!stackOffs.contains(off)) np.add(new ParameterImpl("stack_" + Integer.toHexString(off),
						Undefined4DataType.dataType, off, currentProgram));
				}
				f.setCustomVariableStorage(true);
				f.replaceParameters(np, Function.FunctionUpdateType.CUSTOM_STORAGE, true, SourceType.ANALYSIS);
				padded++;
			} else if (k < stackOffs.size()) {
				over++;
			}
		}
		println("WATCALL ret-Abgleich: __cdecl " + cdeclSet.getNumAddressRanges() + ", Stackparameter ergänzt " +
			padded + ", mehr Stackparameter als ret n/4 (unverändert) " + over);
		if (!cdeclSet.isEmpty()) {
			DecompilerParameterIdCmd c2 = new DecompilerParameterIdCmd("CdeclParamId", cdeclSet,
				SourceType.ANALYSIS, false, false, 60);
			println("WATCALL Parameter-ID __cdecl " + (c2.applyTo(currentProgram, monitor) ? "fertig" : "FEHLER"));
		}
	}
}
