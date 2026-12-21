# Finds a byte pattern (hex, ?? = any byte) in the dump and prints each hit's RVA, the
# bytes around it, and where any E8 call in the matched bytes goes. For exploring; addresses.txt
# entries are checked with addrcheck.
#   tools\scan.ps1 '48 8B D9 E8 ?? ?? ?? ?? 48 8B 0B' [-Before 8] [-After 16] [-Max 50]
param([Parameter(Mandatory)][string]$Pattern, [int]$Before = 8, [int]$After = 16, [int]$Max = 50,
	[string]$Dump = "$env:USERPROFILE\tools\oblivion-gdk\OblivionRemastered-WinGDK-dump.exe")

Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
public static class ScanTool {
	public static List<int> Find(byte[] b, int[] p, int max) {
		var r = new List<int>();
		int first = Array.FindIndex(p, x => x >= 0);
		for (int i = 0; i + p.Length <= b.Length && r.Count < max; i++) {
			if (b[i + first] != p[first]) continue;
			bool ok = true;
			for (int k = 0; k < p.Length; k++) {
				if (p[k] >= 0 && b[i + k] != p[k]) { ok = false; break; }
			}
			if (ok) r.Add(i);
		}
		return r;
	}
}
'@
$p = [int[]]($Pattern.Trim() -split '\s+' | % { if ($_ -match '^\?\??$') { -1 } else { [Convert]::ToInt32($_, 16) } })
$b = [IO.File]::ReadAllBytes($Dump)
$hits = [ScanTool]::Find($b, $p, $Max)
"{0} hit(s){1}" -f $hits.Count, $(if ($hits.Count -eq $Max) { ' (stopped at -Max)' } else { '' })
foreach ($h in $hits) {
	$calls = @()
	for ($k = 0; $k -lt $p.Length - 4; $k++) {
		if ($p[$k] -eq 0xE8) { $calls += ('+{0:X}' -f ($h + $k + 5 + [BitConverter]::ToInt32($b, $h + $k + 1))) }
	}
	$ctx = ($b[[Math]::Max(0, $h - $Before)..($h + $p.Length + $After - 1)] | % { $_.ToString('X2') }) -join ' '
	"+{0:X}{1}`n    {2}" -f $h, $(if ($calls) { "  calls " + ($calls -join ', ') } else { '' }), $ctx
}
