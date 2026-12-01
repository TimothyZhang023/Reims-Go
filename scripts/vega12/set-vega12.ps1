# Change one v12 profile without reinstalling the runtime.
[CmdletBinding()]
param(
    [ValidateSet('v7','v11','all-noopt','native')][string]$Preset,
    [string[]]$Disable = @(),
    [string[]]$Enable = @(),
    [switch]$Show
)
$ErrorActionPreference = 'Stop'
$keys = @('d3d11_fallback','ordinary_shapes','storage_first','staged_present','shadow_reads','graphics_noopt','compute_noopt','own_noopt','qmp_probe')
$path = Join-Path $PSScriptRoot 'vega12.conf'
$values = [ordered]@{}
foreach ($key in $keys) { $values[$key] = 1 }
if (Test-Path -LiteralPath $path) {
    $seen = @{}
    foreach ($raw in Get-Content -LiteralPath $path) {
        $line = ($raw -split '#',2)[0].Trim()
        if (-not $line) { continue }
        if ($line -cnotmatch '^([a-z0-9_]+)\s*=\s*([01])$') { throw "Invalid line: $raw" }
        $key = $Matches[1]
        $value = [int]$Matches[2]
        if ($key -cnotin $keys -or $seen.ContainsKey($key)) { throw "Unknown or duplicate key: $key" }
        $seen[$key] = $true
        $values[$key] = $value
    }
}
if ($Preset) {
    foreach ($key in $keys) { $values[$key] = [int]($Preset -eq 'v7') }
    switch ($Preset) {
        'v11' { $values['d3d11_fallback']=1; $values['graphics_noopt']=1 }
        'all-noopt' {
            $values['d3d11_fallback']=1; $values['graphics_noopt']=1
            $values['compute_noopt']=1; $values['own_noopt']=1
        }
    }
}
foreach ($key in @($Disable) + @($Enable)) {
    if ($key -cnotin $keys) { throw "Unknown feature: $key; choose $($keys -join ', ')" }
}
foreach ($key in $Disable) { if ($key -in $Enable) { throw "Both enabled and disabled: $key" }; $values[$key]=0 }
foreach ($key in $Enable) { $values[$key]=1 }
if ($Preset -or $Disable.Count -or $Enable.Count) {
    $exe = Join-Path $PSScriptRoot 'qemu-system-x86_64.exe'
    if (Get-Process -Name 'qemu-system-x86_64' -ErrorAction SilentlyContinue |
        Where-Object { $_.Path -eq $exe }) { throw 'Stop the VM using this runtime before changing its profile.' }
    $lines = @('# Vega v12. Restart the VM to apply changes.') + @($keys | ForEach-Object { "$_=$($values[$_])" })
    [IO.File]::WriteAllLines($path, [string[]]$lines, [Text.UTF8Encoding]::new($false))
}
$mask=0
for ($i=0; $i -lt $keys.Count; $i++) { if ($values[$keys[$i]]) { $mask = $mask -bor (1 -shl $i) } }
Write-Host ('Vega v12 mask=0x{0:x3}; configuration: {1}' -f $mask,$path)
foreach ($key in $keys) { Write-Host "$key=$($values[$key])" }
