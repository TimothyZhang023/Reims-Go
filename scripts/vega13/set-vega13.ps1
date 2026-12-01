# Switch the v13 profile without reinstalling the runtime.
[CmdletBinding()]
param(
    [switch]$Reset,
    [ValidatePattern('^(all|off|bda|vertex_bda|fragment_bda|nonuniform|image|digest:[0-9a-fA-F]{64})$')]
    [string]$Graphics,
    [ValidateSet('all','off','large','color4','plain','storage','heap_clear')]
    [string]$Shapes,
    [ValidateSet('all','off','single','resize','shader')]
    [string]$Present,
    [ValidateSet('0','1')][string]$Trace,
    [switch]$Show
)
$ErrorActionPreference='Stop'
$path=Join-Path $PSScriptRoot 'vega13.conf'
$values=[ordered]@{ graphics_noopt='all'; ordinary_shapes='all'; staged_present='all'; trace='0' }
$allowed=@{
    graphics_noopt='^(all|off|bda|vertex_bda|fragment_bda|nonuniform|image|digest:[0-9a-fA-F]{64}|[01])$'
    ordinary_shapes='^(all|off|large|color4|plain|storage|heap_clear|[01])$'
    staged_present='^(all|off|single|resize|shader|[01])$'
    trace='^[01]$'
}
if ((Test-Path -LiteralPath $path) -and -not $Reset) {
    $seen=@{}
    foreach ($raw in Get-Content -LiteralPath $path) {
        $line=($raw -split '#',2)[0].Trim()
        if (-not $line) { continue }
        if ($line -cnotmatch '^([a-z0-9_]+)\s*=\s*(\S+)$') { throw "Invalid line: $raw; use -Reset to recover" }
        $key=$Matches[1]; $value=$Matches[2]
        if (-not $values.Contains($key) -or $seen.ContainsKey($key) -or $value -cnotmatch $allowed[$key]) {
            throw "Invalid or duplicate setting: $raw; use -Reset to recover"
        }
        $seen[$key]=$true
        $values[$key]=$value
    }
}
if ($Graphics) { $values.graphics_noopt=$Graphics.ToLowerInvariant() }
if ($Shapes) { $values.ordinary_shapes=$Shapes.ToLowerInvariant() }
if ($Present) { $values.staged_present=$Present.ToLowerInvariant() }
if ($PSBoundParameters.ContainsKey('Trace')) { $values.trace=$Trace }
if ($Reset -or $Graphics -or $Shapes -or $Present -or $PSBoundParameters.ContainsKey('Trace')) {
    $exe=Join-Path $PSScriptRoot 'qemu-system-x86_64.exe'
    if (Get-Process -Name 'qemu-system-x86_64' -ErrorAction SilentlyContinue |
        Where-Object { $_.Path -eq $exe }) { throw 'Stop the VM using this runtime before changing its profile.' }
    $lines=@('# Vega v13. Restart VM after editing.') + @($values.Keys | ForEach-Object { "$_=$($values[$_])" })
    [IO.File]::WriteAllLines($path,[string[]]$lines,[Text.UTF8Encoding]::new($false))
}
Write-Host "Vega v13: $path"
foreach ($key in $values.Keys) { Write-Host "$key=$($values[$key])" }
