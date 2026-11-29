$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$build = Join-Path $PSScriptRoot 'build'
New-Item -ItemType Directory -Force -Path $build | Out-Null
& gcc -std=c99 -Wall -Wextra -Werror -I "$root/Core/Inc" "$PSScriptRoot/test_protocol.c" "$root/Core/Src/telemetry_protocol.c" "$root/Core/Src/ack_session.c" -o "$build/test_protocol.exe"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& "$build/test_protocol.exe"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
foreach ($name in @('dht11','oled','radio_hal','radio','app')) {
    [string[]]$sources = @(switch ($name) {
        'dht11' { @("$root/Core/Src/dht11.c") }
        'oled' { @("$root/Core/Src/oled.c") }
        'radio_hal' { @("$root/Core/Src/sx126x_hal_stm32.c") }
        'radio' { @("$root/Core/Src/lora_radio.c", "$root/Drivers/SX126x/sx126x.c") }
        'app' { @("$root/Core/Src/app.c", "$root/Core/Src/ack_session.c", "$root/Core/Src/telemetry_protocol.c") }
    })
    & gcc -std=c99 -Wall -Wextra -Werror -I "$PSScriptRoot/mocks" -I "$root/Core/Inc" -I "$root/Drivers/SX126x" "$PSScriptRoot/test_$name.c" @sources -o "$build/test_$name.exe"
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & "$build/test_$name.exe"
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}
exit 0
