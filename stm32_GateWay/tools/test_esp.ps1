$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force build | Out-Null
gcc -std=c99 -Wall -Wextra -Werror -pedantic -I tests/esp_fakes -I App/Inc tests/test_esp_task.c App/Src/esp_task.c App/Src/gw_core.c App/Src/esp_rx.c -lm -o build/test_esp.exe
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& ./build/test_esp.exe
exit $LASTEXITCODE
