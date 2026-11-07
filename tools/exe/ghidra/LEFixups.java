// Wendet die Fixup-Begleitdatei von tools/exe/le2elf.py auf ein importiertes ELF an.
//
// Aufruf headless (s. docs/toolchain.md, Abschnitt "Installationsstand"):
//   -preScript  LEFixups.java <DEMO.elf.fixups.json> pre
//   -postScript LEFixups.java <DEMO.elf.fixups.json> post
// In der GUI fragt das Script nach JSON-Datei und Modus.
//
// pre  (vor der Auto-Analyse):
//   - Objekt 2 (16-Bit, .text16) bekommt den Kontext addrsize=0/opsize=0 und wird an allen
//     Fixup-Zielen in 16-Bit-Modus disassembliert.
//   - An jeder off32-Stelle in Datenobjekten und in Sprungtabellen des Codeobjekts
//     (Feld "table" aus le2elf.py, Heuristik [V]) wird ein Zeiger angelegt -> Referenz.
//   - Codeziele, auf die Zeiger aus Datenobjekten zeigen, werden Funktionen
//     (Funktionszeiger, Callback-Tabellen); Ziele aus Sprungtabellen werden nur disassembliert.
//   - sel16-Stellen bekommen einen EOL-Kommentar.
// post (nach der Auto-Analyse):
//   - Für off32-Stellen in Befehlen wird geprüft, ob der Befehl eine Referenz aufs Ziel hat;
//     fehlende werden als DATA-Referenz ergänzt.
//   - Codeziele aus Immediate-Operanden (z. B. "mov edx, offset callback"), die noch nicht in
//     einer Funktion liegen, werden disassembliert und als Funktion angelegt. Das wird in
//     bis zu 8 Runden (jeweils mit analyzeChanges) wiederholt, bis keine neuen dazukommen.
//   - Ausgabe einer Zählung je Runde.
//@category BazookaSue

import java.io.File;
import java.io.FileReader;
import java.io.Reader;
import java.math.BigInteger;
import java.util.*;

import com.google.gson.JsonArray;
import com.google.gson.JsonElement;
import com.google.gson.JsonObject;
import com.google.gson.JsonParser;

import ghidra.app.cmd.disassemble.DisassembleCommand;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.address.AddressSet;
import ghidra.program.model.data.PointerDataType;
import ghidra.program.model.lang.OperandType;
import ghidra.program.model.lang.Register;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.MemoryBlock;
import ghidra.program.model.scalar.Scalar;
import ghidra.program.model.symbol.*;

public class LEFixups extends GhidraScript {

	private static class Fx {
		long site, target;
		int obj, tobj;
		String type;
		boolean table;
	}

	private final List<Fx> fixups = new ArrayList<>();
	private final Map<String, Integer> stats = new TreeMap<>();

	private void count(String k) {
		stats.merge(k, 1, Integer::sum);
	}

	@Override
	protected void run() throws Exception {
		String[] args = getScriptArgs();
		File json;
		String mode;
		if (args.length >= 2) {
			json = new File(args[0]);
			mode = args[1];
		}
		else {
			json = askFile("Fixup-JSON von le2elf.py", "Laden");
			mode = askChoice("Modus", "pre = vor, post = nach der Auto-Analyse",
				Arrays.asList("pre", "post"), "pre");
		}
		load(json);
		if (mode.equals("pre")) {
			pre();
		}
		else if (mode.equals("post")) {
			post();
		}
		else {
			throw new IllegalArgumentException("Modus pre|post erwartet, nicht " + mode);
		}
		for (Map.Entry<String, Integer> e : stats.entrySet()) {
			println(String.format("LEFixups[%s] %-46s %6d", mode, e.getKey(), e.getValue()));
		}
	}

	private void load(File f) throws Exception {
		JsonObject root;
		try (Reader r = new FileReader(f)) {
			root = JsonParser.parseReader(r).getAsJsonObject();
		}
		JsonArray arr = root.getAsJsonArray("fixups");
		for (JsonElement el : arr) {
			JsonObject o = el.getAsJsonObject();
			Fx x = new Fx();
			x.site = o.get("site").getAsLong();
			x.obj = o.get("obj").getAsInt();
			x.tobj = o.get("tobj").getAsInt();
			x.type = o.get("type").getAsString();
			x.target = o.get("target").isJsonNull() ? -1 : o.get("target").getAsLong();
			x.table = o.get("table").getAsBoolean();
			fixups.add(x);
		}
		println("LEFixups: " + fixups.size() + " Fixup-Stellen aus " + f);
	}

	private boolean isExec(Address a) {
		MemoryBlock b = currentProgram.getMemory().getBlock(a);
		return b != null && b.isExecute();
	}

	private boolean is16(Address a) {
		MemoryBlock b = currentProgram.getMemory().getBlock(a);
		return b != null && b.getName().startsWith(".text16");
	}

	private void makePointer(Address a) {
		Data d = getDataAt(a);
		if (d != null && d.isPointer()) {
			count("Zeiger schon vorhanden");
			return;
		}
		if (getInstructionContaining(a) != null) {
			count("Zeigerstelle liegt in Befehl (übersprungen)");
			return;
		}
		Data c = getDataContaining(a);
		if (c != null && c.isDefined() && !c.getAddress().equals(a)) {
			count("Zeigerstelle in anderem Datum (übersprungen)");
			return;
		}
		try {
			clearListing(a, a.add(3));
			createData(a, PointerDataType.dataType);
			count("Zeiger angelegt");
		}
		catch (Exception e) {
			count("Zeiger fehlgeschlagen");
		}
	}

	private boolean disasm(Address a) {
		if (getInstructionAt(a) != null) {
			return true;
		}
		if (getInstructionContaining(a) != null) {
			count("Ziel mitten in Befehl (nicht disassembliert)");
			return false;
		}
		Data d = getDataContaining(a);
		if (d != null && d.isDefined()) {
			count("Ziel liegt in Daten (nicht disassembliert)");
			return false;
		}
		DisassembleCommand cmd = new DisassembleCommand(a, null, true);
		cmd.applyTo(currentProgram, monitor);
		return getInstructionAt(a) != null;
	}

	private void makeFunction(Address a, String why) {
		if (!disasm(a)) {
			count(why + ": nicht disassemblierbar");
			return;
		}
		Function f = getFunctionAt(a);
		if (f != null) {
			count(why + ": Funktion existierte");
			return;
		}
		if (getFunctionContaining(a) != null) {
			// liegt in einer bereits erkannten Funktion; nicht zerschneiden
			count(why + ": liegt in Funktion");
			return;
		}
		if (createFunction(a, null) != null) {
			count(why + ": Funktion angelegt");
		}
		else {
			count(why + ": Funktion fehlgeschlagen");
		}
	}

	private void pre() throws Exception {
		// 16-Bit-Kontext für Objekt 2
		for (MemoryBlock b : currentProgram.getMemory().getBlocks()) {
			if (b.getName().startsWith(".text16")) {
				ProgramContext ctx = currentProgram.getProgramContext();
				Register as = ctx.getRegister("addrsize");
				Register os = ctx.getRegister("opsize");
				ctx.setValue(as, b.getStart(), b.getEnd(), BigInteger.ZERO);
				ctx.setValue(os, b.getStart(), b.getEnd(), BigInteger.ZERO);
				println("LEFixups: 16-Bit-Kontext für " + b.getName() + " " + b.getStart() + "-" +
					b.getEnd());
			}
		}
		Set<Long> tableSites = new HashSet<>();
		for (Fx x : fixups) {
			if (x.table) {
				tableSites.add(x.site);
			}
		}
		// 1. Zeiger anlegen
		for (Fx x : fixups) {
			Address s = toAddr(x.site);
			if (x.type.equals("sel16")) {
				setEOLComment(s, "LE-Fixup: 16-Bit-Selektor von Objekt " + x.tobj +
					" (im ELF nicht angewandt)");
				count("sel16 markiert");
				continue;
			}
			if (!x.type.equals("off32")) {
				count("anderer Fixup-Typ " + x.type);
				continue;
			}
			if (!isExec(s) || x.table) {
				makePointer(s);
			}
		}
		// 2. Code an Zielen
		TreeSet<Long> funcTargets = new TreeSet<>();
		TreeSet<Long> labelTargets = new TreeSet<>();
		TreeSet<Long> t16 = new TreeSet<>();
		for (Fx x : fixups) {
			if (x.target < 0) {
				continue;
			}
			Address t = toAddr(x.target);
			if (!isExec(t)) {
				continue;
			}
			if (is16(t)) {
				t16.add(x.target);
			}
			else if (tableSites.contains(x.target)) {
				continue; // Ziel ist eine Sprungtabelle (jmp [reg*4+tab])
			}
			else if (!isExec(toAddr(x.site))) {
				funcTargets.add(x.target);
			}
			else if (x.table) {
				labelTargets.add(x.target);
			}
		}
		for (long t : t16) {
			// Objekt 2 enthält neben Stubs ("int 1Fh; iret") auch Datenfelder, auf die Fixups
			// zeigen. Ziele, die mit 00 00 beginnen, sind dort Daten, kein Code [V].
			if (getShort(toAddr(t)) == 0) {
				count("16-Bit-Ziel beginnt mit 00 00 (als Daten belassen)");
				continue;
			}
			if (disasm(toAddr(t))) {
				count("16-Bit-Ziel disassembliert");
			}
		}
		for (long t : funcTargets) {
			makeFunction(toAddr(t), "Codeziel aus Daten");
		}
		for (long t : labelTargets) {
			if (disasm(toAddr(t))) {
				count("Sprungtabellenziel disassembliert");
			}
		}
		Address entry = toAddr(0);
		for (Address a : currentProgram.getSymbolTable().getExternalEntryPointIterator()) {
			entry = a;
		}
		if (entry.getOffset() != 0) {
			makeFunction(entry, "Einsprungpunkt");
		}
	}

	private void post() throws Exception {
		// Mehrere Runden: neu angelegte Callback-Funktionen machen weitere Fixup-Stellen zu
		// Befehlen, die wiederum auf Callbacks zeigen können.
		for (int round = 1; round <= 8; round++) {
			stats.clear();
			int created = postRound();
			println("LEFixups[post] Runde " + round + ": " + created + " Funktionen aus Immediates");
			if (created == 0) {
				break;
			}
			analyzeChanges(currentProgram);
		}
	}

	private int postRound() throws Exception {
		ReferenceManager rm = currentProgram.getReferenceManager();
		Set<Long> tableSites = new HashSet<>();
		for (Fx x : fixups) {
			if (x.table) {
				tableSites.add(x.site);
			}
		}
		TreeSet<Long> callbacks = new TreeSet<>();
		for (Fx x : fixups) {
			if (!x.type.equals("off32")) {
				continue;
			}
			Address s = toAddr(x.site);
			Address t = toAddr(x.target);
			Instruction ins = getInstructionContaining(s);
			if (ins == null) {
				Data d = getDataContaining(s);
				if (d != null && d.isPointer()) {
					count("Stelle: Zeigerdatum");
				}
				else {
					count(isExec(s) ? "Stelle im Code, weder Befehl noch Zeiger"
							: "Stelle in Daten, kein Zeiger");
				}
				continue;
			}
			count("Stelle: in Befehl");
			int op = -1;
			boolean immediate = false;
			for (int i = 0; i < ins.getNumOperands() && op < 0; i++) {
				for (Object o : ins.getOpObjects(i)) {
					long v = o instanceof Scalar ? ((Scalar) o).getUnsignedValue()
							: o instanceof Address ? ((Address) o).getOffset() : -1;
					if (v == x.target) {
						op = i;
						// Immediate (z. B. "mov edx, offset f" / "push offset f"), keine
						// Speicheradresse in eckigen Klammern
						immediate = o instanceof Scalar &&
							!OperandType.isDynamic(ins.getOperandType(i));
					}
				}
			}
			boolean has = false;
			for (Reference r : rm.getReferencesFrom(ins.getAddress())) {
				if (r.getToAddress().equals(t)) {
					has = true;
				}
			}
			if (has) {
				count("Befehl: Referenz schon vorhanden");
			}
			else {
				rm.addMemoryReference(ins.getAddress(), t, RefType.DATA, SourceType.IMPORTED,
					op >= 0 ? op : Reference.MNEMONIC);
				count("Befehl: Referenz ergänzt");
			}
			if (isExec(t) && !is16(t) && !tableSites.contains(x.target)) {
				if (!immediate) {
					count("Codeziel aus Befehl, kein Immediate");
				}
				else if (getFunctionContaining(t) == null) {
					callbacks.add(x.target);
				}
			}
		}
		int before = currentProgram.getFunctionManager().getFunctionCount();
		for (long t : callbacks) {
			makeFunction(toAddr(t), "Codeziel aus Immediate");
		}
		for (Map.Entry<String, Integer> e : stats.entrySet()) {
			println(String.format("LEFixups[post] %-46s %6d", e.getKey(), e.getValue()));
		}
		stats.clear();
		return currentProgram.getFunctionManager().getFunctionCount() - before;
	}
}
