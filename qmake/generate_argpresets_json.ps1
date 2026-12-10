param(
    [Parameter(Mandatory = $true)][string]$InFile,
    [Parameter(Mandatory = $true)][string]$OutFile,
    [Parameter(Mandatory = $true)][string]$IdeVersion,
    [Parameter(Mandatory = $true)][string]$Compat,
    [Parameter(Mandatory = $true)][string]$PluginVersion
)

$in = [IO.File]::ReadAllText((Resolve-Path -LiteralPath $InFile))

# Same shape add_qtc_plugin writes into ${IDE_PLUGIN_DEPENDENCIES}.
# Dependency versions stay on the Qt Creator version, not the plugin version.
$nl = "`n"
$deps = '"Dependencies" : [' + $nl `
    + "        { `"Id`" : `"core`", `"Version`" : `"$IdeVersion`" }," + $nl `
    + "        { `"Id`" : `"projectexplorer`", `"Version`" : `"$IdeVersion`" }" + $nl `
    + '    ]'

$in = $in.Replace('${IDE_PLUGIN_DEPENDENCIES}', $deps)
$in = $in.Replace('${IDE_VERSION_COMPAT}', $Compat)
$in = $in.Replace('${ARGPRESETS_VERSION}', $PluginVersion)
$in = $in.Replace('${IDE_VERSION}', $IdeVersion)

$outDir = Split-Path -Parent $OutFile
if ($outDir -and -not (Test-Path -LiteralPath $outDir)) {
    New-Item -ItemType Directory -Path $outDir | Out-Null
}
if (-not [IO.Path]::IsPathRooted($OutFile)) {
    $OutFile = [IO.Path]::GetFullPath((Join-Path (Get-Location) $OutFile))
}
$utf8 = New-Object System.Text.UTF8Encoding $false
[IO.File]::WriteAllText($OutFile, $in, $utf8)
