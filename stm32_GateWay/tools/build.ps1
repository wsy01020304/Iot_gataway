$ErrorActionPreference = 'Stop'
$uv = 'C:/Keil_v5/UV4/UV4.exe'
New-Item -ItemType Directory -Force build | Out-Null
$project = (Resolve-Path MDK-ARM/gateway.uvprojx).Path
$log = Join-Path (Get-Location).Path 'build/keil.log'
$process = Start-Process -FilePath $uv -ArgumentList @('-b',$project,'-j0','-o',$log) -WindowStyle Hidden -Wait -PassThru
Get-Content -LiteralPath $log
if ($process.ExitCode -eq 0) {
    New-Item -ItemType Directory -Force output/firmware | Out-Null
    Copy-Item -LiteralPath MDK-ARM/gateway/gateway.hex -Destination output/firmware/gateway.hex -Force
    Copy-Item -LiteralPath MDK-ARM/gateway/gateway.axf -Destination output/firmware/gateway.axf -Force
    Copy-Item -LiteralPath $log -Destination output/firmware/build.log -Force
}
exit $process.ExitCode
