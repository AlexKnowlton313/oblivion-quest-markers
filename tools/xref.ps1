# Finds RIP-relative references (call, jmp, lea, mov...) to an RVA in the dump, which
# Ghidra's light analysis sometimes misses. Prints the RVA of each referencing displacement
# with the bytes before it, so the instruction can be read.
#   tools\xref.ps1 0x7DCC3D0 [0x1234 ...]
param([Parameter(Mandatory, ValueFromRemainingArguments)][string[]]$Rva,
	[string]$Dump = "$env:USERPROFILE\tools\oblivion-gdk\OblivionRemastered-WinGDK-dump.exe")

Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
public static class XrefScan {
	public static List<long> Find(byte[] b, long target, int extra) {
		var found = new List<long>();
		for (int p = 0; p + 4 <= b.Length; p++) {
			long d = BitConverter.ToInt32(b, p);
			if (p + 4 + extra + d == target) found.Add(p);
		}
		return found;
	}
}
'@
$bytes = [IO.File]::ReadAllBytes($Dump)
foreach ($r in $Rva) {
	$target = [Convert]::ToInt64($r.Replace('0x', ''), 16)
	"== references to +{0:X}" -f $target
	# extra = bytes of the instruction after the displacement (0, or 1/4 for an immediate)
	foreach ($extra in 0, 1, 4) {
		foreach ($p in [XrefScan]::Find($bytes, $target, $extra)) {
			$from = [Math]::Max(0, $p - 4)
			$ctx = ($bytes[$from..($p + 3)] | % { $_.ToString('X2') }) -join ' '
			"  +{0:X}  (imm {1})  {2}" -f $p, $extra, $ctx
		}
	}
}
