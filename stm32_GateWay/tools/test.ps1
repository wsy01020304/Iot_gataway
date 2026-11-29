$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force build | Out-Null
gcc -std=c99 -Wall -Wextra -Werror -pedantic -I App/Inc tests/test_core.c App/Src/gw_core.c App/Src/flash_ring.c App/Src/esp_rx.c -lm -o build/test_core.exe
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& ./build/test_core.exe
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& ./tools/test_route.ps1
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& ./tools/test_wear.ps1
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& ./tools/test_esp.ps1
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& ./tools/test_esp_dma.ps1
exit $LASTEXITCODE
