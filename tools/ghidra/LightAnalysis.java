// Runs only the analyzers that address mapping needs: function bounds (from .pdata),
// disassembly, operand references, strings, RTTI and demangled names. Every other analyzer is
// turned off. On this ~150 MB executable the defaults ran a 16 GB Java heap out of memory twice
// (first in the decompiler analyzers, then in "Create Address Tables").
// Single functions can still be decompiled on demand from a script.
// Used as a -preScript by tools/ghidra-analyze.cmd.
//@category Oblivion

import java.util.Map;
import java.util.Set;

import ghidra.app.script.GhidraScript;

public class LightAnalysis extends GhidraScript {
	private static final Set<String> KEEP = Set.of(
		"Disassemble Entry Points",
		"Windows x86 PE Exception Handling",
		"Windows x86 PE RTTI Analyzer",
		"Demangler Microsoft",
		"ASCII Strings",
		"Reference",
		"Subroutine References",
		"Non-Returning Functions - Known");

	@Override
	protected void run() throws Exception {
		Map<String, String> options = getCurrentAnalysisOptionsAndValues(currentProgram);
		for (Map.Entry<String, String> e : options.entrySet()) {
			String name = e.getKey();
			String value = e.getValue();
			// Analyzer on/off switches are top-level boolean options; sub-options contain a '.'.
			if (name.contains(".") || !("true".equals(value) || "false".equals(value))) {
				continue;
			}
			boolean on = KEEP.contains(name);
			if (on != Boolean.parseBoolean(value)) {
				setAnalysisOption(currentProgram, name, Boolean.toString(on));
			}
			println((on ? "on:  " : "off: ") + name);
		}
	}
}
