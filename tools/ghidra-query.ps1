# Runs tools\ghidra\Query.java on the analyzed project (read-only) and prints the answers.
# Each argument is one command; see Query.java for the list. Example:
#   tools\ghidra-query.ps1 'sym MapMenu' 'str ^QuestTarget'
param([Parameter(Mandatory, ValueFromRemainingArguments)][string[]]$Commands)

$ErrorActionPreference = 'Stop'
if (-not $env:JAVA_HOME) { $env:JAVA_HOME = 'C:\Program Files\Eclipse Adoptium\jdk-25.0.5.10002-hotspot' }
$ghidra = if ($env:GHIDRA_HOME) { $env:GHIDRA_HOME } else { "$env:USERPROFILE\tools\ghidra_12.2_PUBLIC" }
$env:GHIDRA_HEADLESS_MAXMEM = '16G'
$work = "$env:USERPROFILE\tools\oblivion-gdk"

Set-Content -Path "$work\query-in.txt" -Value $Commands -Encoding ascii
Remove-Item "$work\query.txt" -ErrorAction SilentlyContinue
# Empty input so the batch file's closing "press any key" doesn't wait.
$ErrorActionPreference = 'Continue'
'' | & "$ghidra\support\analyzeHeadless.bat" $work OblivionGDK -process OblivionRemastered-WinGDK-dump.exe -noanalysis -readOnly -scriptPath "$PSScriptRoot\ghidra" -postScript Query.java *> "$work\query-console.txt"
if (Test-Path "$work\query.txt") {
	Get-Content "$work\query.txt"
} else {
	Get-Content "$work\query-console.txt" -Tail 30
}
