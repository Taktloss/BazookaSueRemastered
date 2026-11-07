// Kurzbericht nach Import/Analyse eines le2elf-ELFs (nur Zahlen und Adressen, kein Code).
//
// Aufruf headless: -postScript LEReport.java <DEMO.elf.fixups.json> [<funktionen.tsv>]
// Die optionale TSV (Adresse, Größe, Block, Anzahl Aufrufer) ist für Auswertungen außerhalb
// des Repos gedacht (~/dumps/BazookaSue_re/).
//@category BazookaSue

import java.io.File;
import java.io.FileReader;
import java.io.PrintWriter;
import java.io.Reader;
import java.util.*;

import com.google.gson.JsonElement;
import com.google.gson.JsonObject;
import com.google.gson.JsonParser;

import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.MemoryBlock;
import ghidra.program.model.symbol.Reference;
import ghidra.program.model.symbol.ReferenceManager;

public class LEReport extends GhidraScript {

	@Override
	protected void run() throws Exception {
		String[] args = getScriptArgs();
		Listing lst = currentProgram.getListing();
		ReferenceManager rm = currentProgram.getReferenceManager();
		println("REPORT Sprache: " + currentProgram.getLanguageID() + " / " +
			currentProgram.getCompilerSpec().getCompilerSpecID());
		// Blöcke: Befehls-, Daten- und undefinierte Bytes
		for (MemoryBlock b : currentProgram.getMemory().getBlocks()) {
			long ins = 0, dat = 0;
			for (Instruction i : lst.getInstructions(new ghidra.program.model.address.AddressSet(
				b.getStart(), b.getEnd()), true)) {
				ins += i.getLength();
			}
			for (Data d : lst.getDefinedData(new ghidra.program.model.address.AddressSet(
				b.getStart(), b.getEnd()), true)) {
				dat += d.getLength();
			}
			int nf = 0;
			for (Function f : currentProgram.getFunctionManager().getFunctions(
				new ghidra.program.model.address.AddressSet(b.getStart(), b.getEnd()), true)) {
				nf++;
			}
			println(String.format(
				"REPORT Block %-10s %s-%s Größe %7d  Befehle %7d B  Daten %7d B  undefiniert %7d B  Funktionen %5d",
				b.getName(), b.getStart(), b.getEnd(), b.getSize(), ins, dat,
				b.getSize() - ins - dat, nf));
		}
		println("REPORT Funktionen gesamt: " + currentProgram.getFunctionManager().getFunctionCount());
		// Einsprungpunkt
		for (Address e : currentProgram.getSymbolTable().getExternalEntryPointIterator()) {
			Instruction i = getInstructionAt(e);
			println("REPORT Einsprung " + e + ": " + (i == null ? "KEIN BEFEHL" : i.toString()));
			if (i != null && i.getFlows().length > 0) {
				Address t = i.getFlows()[0];
				Instruction j = getInstructionAt(t);
				println("REPORT   Sprungziel " + t + " (Abstand " + (t.subtract(e)) + "): " +
					(j == null ? "KEIN BEFEHL" : j.toString()) + "; Funktion: " +
					(getFunctionContaining(e) == null ? "-" : getFunctionContaining(e).getName()));
			}
		}
		// Referenzen auf den Engine-String obj3+0x54
		Address eng = toAddr(0x80054);
		Data ed = getDataAt(eng);
		println("REPORT 0x80054: " + (ed == null ? "kein Datum" : ed.getDataType().getName() + " " +
			ed.getDefaultValueRepresentation()));
		for (Reference r : rm.getReferencesTo(eng)) {
			Function f = getFunctionContaining(r.getFromAddress());
			println("REPORT   Ref von " + r.getFromAddress() + " " + r.getReferenceType() + " " +
				r.getSource() + " in " + (f == null ? "-" : f.getName()));
		}
		// Abdeckung der Fixups durch Referenzen
		if (args.length >= 1) {
			JsonObject root;
			try (Reader r = new FileReader(new File(args[0]))) {
				root = JsonParser.parseReader(r).getAsJsonObject();
			}
			int total = 0, covered = 0, inIns = 0, inData = 0, none = 0;
			for (JsonElement el : root.getAsJsonArray("fixups")) {
				JsonObject o = el.getAsJsonObject();
				if (!o.get("type").getAsString().equals("off32")) {
					continue;
				}
				total++;
				Address s = toAddr(o.get("site").getAsLong());
				Address t = toAddr(o.get("target").getAsLong());
				Instruction i = getInstructionContaining(s);
				Address from = s;
				if (i != null) {
					from = i.getAddress();
					inIns++;
				}
				else if (getDataContaining(s) != null && getDataContaining(s).isDefined()) {
					from = getDataContaining(s).getAddress();
					inData++;
				}
				else {
					none++;
				}
				boolean ok = false;
				for (Reference r : rm.getReferencesFrom(from)) {
					if (r.getToAddress().equals(t)) {
						ok = true;
					}
				}
				if (ok) {
					covered++;
				}
			}
			println(String.format(
				"REPORT off32-Fixups: %d, Stelle in Befehl %d, in Datum %d, undefiniert %d, mit Referenz aufs Ziel %d",
				total, inIns, inData, none, covered));
		}
		if (args.length >= 2) {
			try (PrintWriter w = new PrintWriter(new File(args[1]))) {
				w.println("addr\tsize\tblock\tcallers\tname");
				for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
					int callers = f.getSymbol().getReferenceCount();
					w.println(String.format("%08x\t%d\t%s\t%d\t%s", f.getEntryPoint().getOffset(),
						f.getBody().getNumAddresses(),
						currentProgram.getMemory().getBlock(f.getEntryPoint()).getName(), callers,
						f.getName()));
				}
			}
			println("REPORT Funktionsliste: " + args[1]);
		}
	}
}
