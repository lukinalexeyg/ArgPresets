param(
    [Parameter(Mandatory = $true)][string]$InFile,
    [Parameter(Mandatory = $true)][string]$OutFile,
    [Parameter(Mandatory = $true)][string]$Version,
    [Parameter(Mandatory = $true)][string]$Compat
)

$in = [IO.File]::ReadAllText((Resolve-Path -LiteralPath $InFile))
$in = $in.Replace('!!IDE_VERSION_COMPAT!!', $Compat).Replace('!!IDE_VERSION!!', $Version)
$outDir = Split-Path -Parent $OutFile
if ($outDir -and -not (Test-Path -LiteralPath $outDir)) {
    New-Item -ItemType Directory -Path $outDir | Out-Null
}
if (-not [IO.Path]::IsPathRooted($OutFile)) {
    $OutFile = [IO.Path]::GetFullPath((Join-Path (Get-Location) $OutFile))
}
$utf8 = New-Object System.Text.UTF8Encoding $false
[IO.File]::WriteAllText($OutFile, $in, $utf8)
