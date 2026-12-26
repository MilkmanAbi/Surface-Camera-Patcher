# Development only: put the virtual camera in Program Files and register it (run elevated)
param([string]$Src, [string]$Log)
try {
    $dir = Join-Path $env:ProgramFiles 'Surface Camera Patcher'; New-Item -ItemType Directory -Force $dir | Out-Null
    $dll = Join-Path $dir 'vcam.dll'
    if (Test-Path $dll) { Stop-Service FrameServer -Force -ErrorAction SilentlyContinue }
    Copy-Item -LiteralPath $Src -Destination $dll -Force
    $k = 'HKLM:\SOFTWARE\Classes\CLSID\{7B0E5C52-3C1B-4C0E-9E0B-5A8C7D2F61A8}\InprocServer32'
    New-Item -Force $k | Out-Null; Set-ItemProperty $k '(default)' $dll; Set-ItemProperty $k ThreadingModel Both
    'ok' | Out-File -Encoding ascii $Log
} catch { "failed: $_" | Out-File -Encoding ascii $Log }
