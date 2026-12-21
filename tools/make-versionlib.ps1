param(
	# CSV with columns id,offset,name (offset in hex, from the start of the executable)
	[string]$Map = "$PSScriptRoot\..\addresses\gdk.csv",
	# The executable's file version as CommonLibOB64 reads it, e.g. 1.0.12.0 (the loader logs it)
	[Parameter(Mandatory)][string]$GameVersion,
	[string]$OutDir = "$PSScriptRoot\..\dist\OBSE\Plugins"
)
# Writes an Address Library file (format 5) for the Game Pass executable from our own map of
# Address Library IDs to offsets. Format 5 is a header and then one 32-bit offset per ID,
# indexed by ID; an ID we haven't mapped stays 0, which CommonLibOB64 reports as an error
# instead of guessing.
$ErrorActionPreference = 'Stop'
$rows = Import-Csv $Map | Where-Object { $_.id -and -not $_.id.StartsWith('#') -and $_.offset }
$version = $GameVersion.Split('.') | ForEach-Object { [uint32]$_ }
if ($version.Count -ne 4) { throw 'GameVersion needs four parts, e.g. 1.0.12.0' }

$maxId = ($rows | ForEach-Object { [uint64]$_.id } | Measure-Object -Maximum).Maximum
$count = [Math]::Max([uint64]2000000, $maxId + 1)   # beyond every ID CommonLibOB64 knows
$offsets = New-Object uint32[] $count
foreach ($r in $rows) {
	$offsets[[uint64]$r.id] = [Convert]::ToUInt32(($r.offset -replace '^0x', ''), 16)
}

New-Item -ItemType Directory -Force $OutDir | Out-Null
$path = Join-Path $OutDir ("versionlib-{0}.bin" -f ($version -join '-'))
$fs = [IO.File]::Create($path)
$w = New-Object IO.BinaryWriter($fs)
try {
	$w.Write([int32]5)
	foreach ($v in $version) { $w.Write([uint32]$v) }
	$name = New-Object byte[] 64
	[Text.Encoding]::ASCII.GetBytes('OblivionRemastered-WinGDK').CopyTo($name, 0)
	$w.Write($name)
	$w.Write([int32]8)            # pointer size
	$w.Write([int32]0)            # data format
	$w.Write([int32]$count)
	foreach ($o in $offsets) { $w.Write($o) }
} finally { $w.Dispose() }
"wrote $path ($($rows.Count) IDs mapped)"
