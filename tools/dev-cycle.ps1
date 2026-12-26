# Development only (run elevated): copy the build to Program Files; -Cycle also tests remove and install again
param([string]$Src, [string]$Log, [switch]$Cycle)
$dir = Join-Path $env:ProgramFiles 'Surface Camera Patcher'; $exe = Join-Path $dir 'SurfaceCameraPatcher.exe'; $k = 'HKLM:\SOFTWARE\Classes\CLSID\{4C2331F0-66BE-4177-9841-2FCBA8CCF5CA}\InprocServer32'
function Out-Line($t) { $t | Out-File -Append -Encoding utf8 $Log }
function Invoke-App($a) { $f = "$Log.$a.txt"; Remove-Item $f -ErrorAction SilentlyContinue; $t = [Diagnostics.Stopwatch]::StartNew(); $p = Start-Process $exe -ArgumentList "/$a", "`"$f`"" -Wait -PassThru; Out-Line "$a exit $($p.ExitCode) $((Get-Content $f -ErrorAction SilentlyContinue) -join ' ') $([int]$t.ElapsedMilliseconds) ms" }
function Out-State { $i = Get-Item $k; Out-Line ("   plug-in: " + $i.GetValue('', '', 'DoNotExpandEnvironmentNames') + ' [' + $i.GetValueKind('') + ']'); Out-Line ("   service: " + (Get-Service SurfaceCameraPatcher -ErrorAction SilentlyContinue).Status) }
try {
    New-Item -ItemType Directory -Force $dir | Out-Null; Stop-Service SurfaceCameraPatcher -ErrorAction SilentlyContinue; Stop-Service FrameServer -Force -ErrorAction SilentlyContinue
    foreach ($n in 'SurfaceCameraPatcher.exe', 'vcam.dll') { Copy-Item -LiteralPath (Join-Path $Src $n) -Destination $dir -Force -ErrorAction Stop }
    Invoke-App check; Invoke-App setup; Out-State
    if ($Cycle) { Invoke-App remove; Out-State; Invoke-App setup; Out-State }
} catch { Out-Line "failed: $_" }
Out-Line 'END'
