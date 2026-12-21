# Prints a byte pattern for addresses.txt from the dump: Length bytes at each RVA, with
# the parts that move between builds (call/jump targets, RIP-relative addresses) as ??.
# Check the result with addrcheck: a pattern has to match exactly once.
#   tools\mkpattern.ps1 -Rva 0x6148250,0x5FBB690 [-Length 48]
param([Parameter(Mandatory)][string[]]$Rva, [int]$Length = 48,
	[string]$Dump = "$env:USERPROFILE\tools\oblivion-gdk\OblivionRemastered-WinGDK-dump.exe")

Add-Type -TypeDefinition @'
using System;
using System.Text;
public static class MkPattern {
	static bool RipModRm(byte m) { return (m & 0xC7) == 0x05; }
	public static string Make(byte[] b, int at, int len) {
		var mask = new bool[len];  // true = wildcard
		int i = 0;
		while (i < len) {
			int p = at + i;
			int op = p;
			if (b[op] >= 0x40 && b[op] <= 0x4F) op++;          // REX
			int disp = -1;
			if (b[p] == 0xE8 || b[p] == 0xE9) disp = p + 1;     // call/jmp rel32
			else if (b[op] == 0x0F && (b[op + 1] & 0xF0) == 0x80) disp = op + 2;  // jcc rel32
			else if (b[op] == 0x0F && RipModRm(b[op + 2])) disp = op + 3;        // 0F xx [rip+d]
			else if ((b[p] == 0xF3 || b[p] == 0xF2 || b[p] == 0x66) && b[p + 1] == 0x0F && RipModRm(b[p + 3])) disp = p + 4;
			else if (op + 1 < b.Length && RipModRm(b[op + 1]) &&
				(b[op] == 0x8B || b[op] == 0x8D || b[op] == 0x89 || b[op] == 0x3B || b[op] == 0x39 ||
				 b[op] == 0x33 || b[op] == 0x03 || b[op] == 0x2B || b[op] == 0x85 || b[op] == 0xFF ||
				 b[op] == 0x83 || b[op] == 0x81 || b[op] == 0x80 || b[op] == 0xC7 || b[op] == 0xC6 ||
				 b[op] == 0x88 || b[op] == 0x8A || b[op] == 0x38 || b[op] == 0x3A)) disp = op + 2;
			if (disp >= 0) {
				for (int k = disp - at; k < disp - at + 4 && k < len; k++) mask[k] = true;
				i = disp - at + 4;
			} else {
				i++;
			}
		}
		var s = new StringBuilder();
		for (int k = 0; k < len; k++) s.Append(mask[k] ? "??" : b[at + k].ToString("X2")).Append(k + 1 < len ? " " : "");
		return s.ToString();
	}
}
'@
$bytes = [IO.File]::ReadAllBytes($Dump)
foreach ($r in $Rva) {
	$at = [Convert]::ToInt32($r.Replace('0x', ''), 16)
	"{0}  {1}" -f $r, [MkPattern]::Make($bytes, $at, $Length)
}
