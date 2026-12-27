# Builds Squadala.exe, the kit's launcher window (design-launcher-exe-0144), from Squadala.cs beside this file with the
# in-box .NET Framework 4.x C# compiler (csc.exe in every Windows 10/11's Framework64\v4.0.30319: no SDK, no download).
#   powershell -NoProfile -ExecutionPolicy Bypass -File tools\release\launcher\build-launcher.ps1 -Out <dir>\Squadala.exe [-Release v0.15.0]
# The kit's icon (kit\assets\squadala.ico) is the exe's icon; art\art-*.png are in it as resources (the window's pictures: the
# owner's own drawing cut into its fairies and its sprout, nothing else). Squadala.manifest: asInvoker, DPI aware.
# Repeatable: the same source, -Release and csc.exe give the same bytes, so anyone can build the published Squadala.exe again
# and compare (docs/setup.md#check-our-programs). The in-box csc.exe has no /deterministic: it writes the time and a random module
# id into each build, the only bytes that differ. Set-LauncherBuildId puts a hash of the program in their place, as newer
# C# compilers do with /deterministic.
# -Release: the kit's tag; its numbers are the exe's version (0.0.0.0 for a test kit). Throws (exit 1) when csc.exe
# is missing or the build fails: make_kit_hookshot.ps1 never makes a kit without its launcher.
param(
    [Parameter(Mandatory)][string]$Out,
    [string]$Release = ''
)
$ErrorActionPreference = 'Stop'

# The PE header's time stamp and the module id (16 bytes; the compiler also names one class "...{<id as text>}") -> a
# SHA-256 of the program with those places zeroed. Read as data: the program is never loaded to run.
function Set-LauncherBuildId([string]$Path) {
    $data = [System.IO.File]::ReadAllBytes($Path)
    $latin = [System.Text.Encoding]::GetEncoding(28591)   # (one char per byte, offsets kept)
    $mvid = [System.Reflection.Assembly]::ReflectionOnlyLoad($data).ManifestModule.ModuleVersionId
    $text = $latin.GetString($data)
    function Find-All([string]$What) {
        $at = $text.IndexOf($What, [System.StringComparison]::Ordinal)
        while ($at -ge 0) { $at; $at = $text.IndexOf($What, $at + 1, [System.StringComparison]::Ordinal) }
    }
    $idAt = @(Find-All $latin.GetString($mvid.ToByteArray()))
    if ($idAt.Count -ne 1) { throw "$($Path): the module id is there $($idAt.Count) times, not once" }
    $nameAt = @(Find-All $mvid.ToString('D').ToUpperInvariant())
    $stampAt = [BitConverter]::ToInt32($data, 0x3C) + 8
    [Array]::Clear($data, $stampAt, 4)
    [Array]::Clear($data, $idAt[0], 16)
    foreach ($at in $nameAt) { [Array]::Clear($data, $at, 36) }
    $sha = [System.Security.Cryptography.SHA256]::Create()
    try { $hash = $sha.ComputeHash($data) } finally { $sha.Dispose() }
    $id = [byte[]]$hash[0..15]
    $id[7] = ($id[7] -band 0x0F) -bor 0x40   # (the form of a random GUID, version 4)
    $id[8] = ($id[8] -band 0x3F) -bor 0x80
    [Array]::Copy($id, 0, $data, $idAt[0], 16)
    $name = [System.Text.Encoding]::ASCII.GetBytes((New-Object Guid (, $id)).ToString('D').ToUpperInvariant())
    foreach ($at in $nameAt) { [Array]::Copy($name, 0, $data, $at, 36) }
    [Array]::Copy($hash, 16, $data, $stampAt, 4)
    [System.IO.File]::WriteAllBytes($Path, $data)
}

$here = $PSScriptRoot
$assets = Join-Path (Split-Path -Parent $here) 'kit\assets'
$csc = Join-Path ([Runtime.InteropServices.RuntimeEnvironment]::GetRuntimeDirectory()) 'csc.exe'
if (-not (Test-Path -LiteralPath $csc)) { $csc = Join-Path $env:SystemRoot 'Microsoft.NET\Framework64\v4.0.30319\csc.exe' }
if (-not (Test-Path -LiteralPath $csc)) { throw 'No csc.exe (the .NET Framework 4.x C# compiler) on this PC: Squadala.exe cannot be built.' }
$ver = '0.0.0.0'
if ($Release -match '^v?(\d+)\.(\d+)\.(\d+)') { $ver = "$($Matches[1]).$($Matches[2]).$($Matches[3]).0" }
$inf = if ($Release) { $Release } else { 'test build' }
$Out = [System.IO.Path]::GetFullPath($Out)
New-Item -ItemType Directory -Force -Path (Split-Path -Parent $Out) | Out-Null
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ('squadala-launcher-' + [Guid]::NewGuid().ToString('N').Substring(0, 8))
New-Item -ItemType Directory -Force -Path $tmp | Out-Null
try {
    $info = Join-Path $tmp 'Version.cs'
    [System.IO.File]::WriteAllLines($info, [string[]]@(
        "[assembly: System.Reflection.AssemblyVersion(""$ver"")]",
        "[assembly: System.Reflection.AssemblyFileVersion(""$ver"")]",
        "[assembly: System.Reflection.AssemblyInformationalVersion(""$inf"")]"))
    $a = @('/nologo', '/target:winexe', '/platform:anycpu', '/optimize+', '/langversion:5', "/out:$Out",
        "/win32icon:$(Join-Path $assets 'squadala.ico')", "/win32manifest:$(Join-Path $here 'Squadala.manifest')",
        '/r:System.dll', '/r:System.Drawing.dll', '/r:System.Windows.Forms.dll', '/r:System.Web.Extensions.dll', (Join-Path $here 'Squadala.cs'), $info)
    # the window's pictures: the owner's drawing cut into its parts (art\art-<name>.png), each a resource by its file name
    foreach ($png in @(Get-ChildItem -LiteralPath (Join-Path $here 'art') -Filter 'art-*.png' | Sort-Object Name)) { $a += "/resource:$($png.FullName),$($png.Name)" }
    $o = & $csc @a 2>&1
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $Out)) { throw "Squadala.exe did not build (csc exit $LASTEXITCODE): $($o -join ' ')" }
    Set-LauncherBuildId $Out
} finally { Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue }
Write-Host "Squadala.exe: $Out ($ver)"
