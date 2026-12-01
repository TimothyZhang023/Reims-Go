$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    $cases = @('descriptor-u32','bda-u32','bda-u16-typed','bda-u16-u64','bda-u16-word','bda-u8-typed','bda-u8-word')
    $report = Join-Path $PSScriptRoot 'driver-probe.log'
    "Reims Vega Vulkan driver probe $(Get-Date -Format o)" | Set-Content -Encoding UTF8 $report
    foreach ($name in $cases) {
        Write-Host "=== $name ==="
        # Run each pipeline in a fresh process. An ordinary mismatch continues;
        # device loss, timeout or abnormal driver exit stops the remaining cases.
        & .\reims-vgpu-driver-probe.exe $name 2>&1 | ForEach-Object {
            "$_" | Tee-Object -FilePath $report -Append
        }
        $code = $LASTEXITCODE
        "EXIT $name $code" | Tee-Object -FilePath $report -Append
        if ($code -notin @(0,1,77)) {
            Write-Warning "Stopped on abnormal exit $code; do not retry before checking driver stability."
            break
        }
    }
    Write-Host "Report: $report"
} finally {
    Pop-Location
}
