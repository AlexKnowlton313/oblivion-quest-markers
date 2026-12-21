// Answers questions about the analyzed executable, for mapping addresses by hand.
// Run by tools/ghidra-query.ps1, which writes the commands one per line to
// %USERPROFILE%\tools\oblivion-gdk\query-in.txt, for example
//   sym MapMenu
//   callers 0x7ff7c0001234
// Commands:
//   sym <regex>            symbols whose name matches
//   str <regex>            strings that match, and the functions that use them
//   funcs <start> <end>    functions starting in the range, with sizes
//   callers <addr>         calls to the function at addr: caller, offset in the caller
//   calls <addr>           calls the function at addr makes: offset, target
//   decomp <addr>          decompiled C of the function at addr
//   bytes <addr> <count>   raw bytes
//   vtable <addr> <count>  the functions a virtual table points to
//   big <start> <end> <hexsize>  functions in the range at least this big
// Output goes to the console and to %USERPROFILE%\tools\oblivion-gdk\query.txt.
//@category Oblivion

import java.io.FileWriter;
import java.io.PrintWriter;
import java.util.ArrayList;
import java.util.List;
import java.util.regex.Pattern;

import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.data.StringDataInstance;
import ghidra.program.model.listing.Data;
import ghidra.program.model.listing.DataIterator;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionIterator;
import ghidra.program.model.listing.Instruction;
import ghidra.program.model.listing.InstructionIterator;
import ghidra.program.model.symbol.Reference;
import ghidra.program.model.symbol.Symbol;
import ghidra.program.model.symbol.SymbolIterator;

public class Query extends GhidraScript {
	private PrintWriter out;
	private long base;

	private void say(String s) {
		println(s);
		out.println(s);
	}

	private Address addr(String s) {
		return toAddr(Long.parseUnsignedLong(s.replace("0x", ""), 16));
	}

	private String where(Address a) {
		Function f = getFunctionContaining(a);
		String rva = String.format("+%X", a.getOffset() - base);
		if (f == null) {
			return a + " (" + rva + ", no function)";
		}
		return String.format("%s (%s) in %s+0x%X", a, rva, f.getEntryPoint(), a.subtract(f.getEntryPoint()));
	}

	private long size(Function f) {
		return f.getBody().getMaxAddress().subtract(f.getEntryPoint()) + 1;
	}

	@Override
	protected void run() throws Exception {
		base = currentProgram.getImageBase().getOffset();
		String home = System.getenv("USERPROFILE");
		out = new PrintWriter(new FileWriter(home + "\\tools\\oblivion-gdk\\query.txt"));
		try {
			for (String command : java.nio.file.Files.readAllLines(java.nio.file.Path.of(home, "tools", "oblivion-gdk", "query-in.txt"))) {
				String[] w = command.trim().split("\\s+");
				if (w.length == 0 || w[0].isEmpty()) {
					continue;
				}
				say("== " + command.trim());
				switch (w[0]) {
					case "sym" -> sym(Pattern.compile(rest(command)));
					case "str" -> str(Pattern.compile(rest(command)));
					case "funcs" -> funcs(addr(w[1]), addr(w[2]));
					case "callers" -> callers(addr(w[1]));
					case "calls" -> calls(addr(w[1]));
					case "decomp" -> decomp(addr(w[1]));
					case "bytes" -> bytes(addr(w[1]), Integer.parseInt(w[2]));
					case "vtable" -> vtable(addr(w[1]), Integer.parseInt(w[2]));
					case "big" -> big(addr(w[1]), addr(w[2]), Long.parseLong(w[3].replace("0x", ""), 16));
					default -> say("unknown command " + w[0]);
				}
			}
		}
		finally {
			out.close();
		}
	}

	// Everything after the command word, so a regex can contain spaces.
	private static String rest(String command) {
		return command.trim().replaceFirst("^\\S+\\s+", "");
	}

	private void sym(Pattern p) {
		int n = 0;
		SymbolIterator it = currentProgram.getSymbolTable().getAllSymbols(true);
		while (it.hasNext() && n < 500) {
			Symbol s = it.next();
			String name = s.getName(true);
			if (p.matcher(name).find()) {
				say(name + "  " + where(s.getAddress()));
				n++;
			}
		}
	}

	private void str(Pattern p) {
		int n = 0;
		DataIterator it = currentProgram.getListing().getDefinedData(true);
		while (it.hasNext() && n < 200) {
			Data d = it.next();
			if (!d.hasStringValue()) {
				continue;
			}
			String v = StringDataInstance.getStringDataInstance(d).getStringValue();
			if (v == null || !p.matcher(v).find()) {
				continue;
			}
			n++;
			say(String.format("%s \"%s\"", where(d.getAddress()), v));
			for (Reference r : getReferencesTo(d.getAddress())) {
				say("    used at " + where(r.getFromAddress()));
			}
		}
	}

	private void funcs(Address start, Address end) {
		FunctionIterator it = currentProgram.getFunctionManager().getFunctions(start, true);
		while (it.hasNext()) {
			Function f = it.next();
			if (f.getEntryPoint().compareTo(end) > 0) {
				break;
			}
			say(String.format("%s (+%X) size 0x%X %s", f.getEntryPoint(), f.getEntryPoint().getOffset() - base, size(f), f.getName()));
		}
	}

	private void callers(Address a) {
		for (Reference r : getReferencesTo(a)) {
			say(r.getReferenceType() + " from " + where(r.getFromAddress()));
		}
	}

	private void calls(Address a) {
		Function f = getFunctionContaining(a);
		if (f == null) {
			say("no function at " + a);
			return;
		}
		say(String.format("function %s size 0x%X", f.getEntryPoint(), size(f)));
		InstructionIterator it = currentProgram.getListing().getInstructions(f.getBody(), true);
		while (it.hasNext()) {
			Instruction i = it.next();
			if (!i.getFlowType().isCall()) {
				continue;
			}
			List<String> targets = new ArrayList<>();
			for (Address t : i.getFlows()) {
				Function g = getFunctionAt(t);
				targets.add(t + (g != null ? String.format(" (+%X %s)", t.getOffset() - base, g.getName()) : ""));
			}
			say(String.format("  +0x%X  %s  -> %s", i.getAddress().subtract(f.getEntryPoint()), i, targets));
		}
	}

	private void decomp(Address a) {
		Function f = getFunctionContaining(a);
		if (f == null) {
			say("no function at " + a);
			return;
		}
		DecompInterface d = new DecompInterface();
		d.openProgram(currentProgram);
		DecompileResults r = d.decompileFunction(f, 120, monitor);
		say(r.decompileCompleted() ? r.getDecompiledFunction().getC() : "failed: " + r.getErrorMessage());
		d.dispose();
	}

	private void vtable(Address a, int count) throws Exception {
		for (int i = 0; i < count; i++) {
			Address slot = a.add(8L * i);
			Address t = toAddr(getLong(slot));
			Function f = getFunctionAt(t);
			say(String.format("  [%d] +0x%X -> %s", i, 8L * i, f == null ? t + " (not a function)"
				: String.format("%s (+%X) size 0x%X", t, t.getOffset() - base, size(f))));
		}
	}

	private void big(Address start, Address end, long min) {
		FunctionIterator it = currentProgram.getFunctionManager().getFunctions(start, true);
		while (it.hasNext()) {
			Function f = it.next();
			if (f.getEntryPoint().compareTo(end) > 0) {
				break;
			}
			if (size(f) >= min) {
				say(String.format("%s (+%X) size 0x%X", f.getEntryPoint(), f.getEntryPoint().getOffset() - base, size(f)));
			}
		}
	}

	private void bytes(Address a, int count) throws Exception {
		byte[] b = getBytes(a, count);
		StringBuilder s = new StringBuilder();
		for (byte x : b) {
			s.append(String.format("%02X ", x));
		}
		say(s.toString().trim());
	}
}
