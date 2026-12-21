// Turns off the analyzers that run the decompiler over every function. On this ~107 MB
// executable they ran a 16 GB Java heap out of memory. Mapping addresses only needs function
// bounds, strings, references and RTTI; single functions can still be decompiled on demand.
// Used as a -preScript by tools/ghidra-analyze.cmd.
//@category Oblivion

import ghidra.app.script.GhidraScript;

public class LightAnalysis extends GhidraScript {
	private static final String[] OFF = {
		"Decompiler Parameter ID",
		"Decompiler Switch Analysis",
		"Call Convention ID",
		"Stack",
		"Function ID",
		"Embedded Media",
		"Variadic Function Signature Override",
	};

	@Override
	protected void run() throws Exception {
		for (String name : OFF) {
			try {
				setAnalysisOption(currentProgram, name, "false");
				println("off: " + name);
			}
			catch (Exception e) {
				println("no analyzer named: " + name);
			}
		}
	}
}
