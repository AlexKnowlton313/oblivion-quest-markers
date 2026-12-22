param(
	# Also copy the files into the game. Give the folder with OblivionRemastered-WinGDK-Shipping.exe.
	[string]$InstallTo
)
# Builds the loader and the plugin, and lays them out as they go in the game:
#   dist\WinGDK\dsound.dll                      the OBSE64 mini loader
#   dist\WinGDK\OBSE\Plugins\*.dll              the plugin
#   dist\WinGDK\OBSE\Plugins\addresses.txt      byte patterns the loader turns into the address table
#   dist\WinGDK\OBSE\Plugins\ShowAllActiveQuestMarkersOnMap\   license, exceptions and README (GPL-3.0 needs the license included)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
# Pick up tools installed since this shell started, keeping what's already on PATH (CI adds xmake there).
$env:Path = $env:Path + ';' + [Environment]::GetEnvironmentVariable('Path', 'Machine') + ';' + [Environment]::GetEnvironmentVariable('Path', 'User')

cmake -S "$root\loader" -B "$root\loader\build" | Out-Null
cmake --build "$root\loader\build" --config Release | Out-Null
if ($LASTEXITCODE) { throw 'loader build failed' }
Push-Location $root
try {
	xmake f -y -p windows -a x64 -m releasedbg | Out-Null
	if ($LASTEXITCODE) { throw 'plugin configure failed' }
	xmake build -y | Out-Null
	if ($LASTEXITCODE) { throw 'plugin build failed' }
} finally { Pop-Location }

$dist = "$root\dist\WinGDK"
$plugins = "$dist\OBSE\Plugins"
Remove-Item "$root\dist" -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $plugins | Out-Null
Copy-Item "$root\loader\build\Release\dsound.dll" $dist
Copy-Item "$root\build\windows\x64\releasedbg\ShowAllActiveQuestMarkersOnMap.dll" $plugins
Copy-Item "$root\addresses\addresses.txt" $plugins
$about = "$plugins\ShowAllActiveQuestMarkersOnMap"
New-Item -ItemType Directory -Force $about | Out-Null
Copy-Item "$root\LICENSE", "$root\EXCEPTIONS", "$root\README.md" $about
Get-ChildItem "$root\dist" -Recurse -File | ForEach-Object { $_.FullName.Substring($root.Length + 1) }

if ($InstallTo) {
	if (-not (Test-Path "$InstallTo\OblivionRemastered-WinGDK-Shipping.exe")) { throw "$InstallTo isn't the Game Pass game's WinGDK folder" }
	Copy-Item "$dist\*" $InstallTo -Recurse -Force
	"installed into $InstallTo"
}
