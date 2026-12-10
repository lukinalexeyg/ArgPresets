param(
    [Parameter(Mandatory = $true)][string]$Dll,
    [Parameter(Mandatory = $true)][string]$OutLib,
    [ValidateSet('x64', 'arm64')]
    [string]$Machine = 'x64'
)

$ErrorActionPreference = 'Stop'

if (-not (Test-Path -LiteralPath $Dll)) {
    throw "Qt6TaskTree DLL not found: $Dll"
}

$dumpbin = Get-Command dumpbin -ErrorAction SilentlyContinue
$libTool = Get-Command lib -ErrorAction SilentlyContinue
if (-not $dumpbin -or -not $libTool) {
    throw "dumpbin.exe and lib.exe must be on PATH (run vcvars64.bat or vcvarsarm64.bat first)."
}

$dllPath = (Resolve-Path -LiteralPath $Dll).Path
if (-not [IO.Path]::IsPathRooted($OutLib)) {
    $OutLib = [IO.Path]::GetFullPath((Join-Path (Get-Location) $OutLib))
}
$outDir = Split-Path -Parent $OutLib
if ($outDir -and -not (Test-Path -LiteralPath $outDir)) {
    New-Item -ItemType Directory -Path $outDir | Out-Null
}

$def = [IO.Path]::ChangeExtension($OutLib, '.def')
$exports = & $dumpbin.Source /exports $dllPath
$names = foreach ($line in $exports) {
    if ($line -match '^\s+\d+\s+[0-9A-Fa-f]+\s+[0-9A-Fa-f]+\s+(\S+)\s*$') {
        $Matches[1]
    }
}
if ($names.Count -lt 1) {
    throw "No exports found in $dllPath"
}

$dllName = [IO.Path]::GetFileName($dllPath)
$defLines = @("LIBRARY $dllName", "EXPORTS") + ($names | ForEach-Object { "    $_" })
$ascii = [Text.Encoding]::ASCII
[IO.File]::WriteAllLines($def, $defLines, $ascii)

& $libTool.Source /nologo "/machine:$Machine" "/def:$def" "/out:$OutLib"
if ($LASTEXITCODE -ne 0) {
    throw "lib.exe failed with exit code $LASTEXITCODE"
}
