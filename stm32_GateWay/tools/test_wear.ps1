param([string]$Case = 'all')
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force build | Out-Null
gcc -std=c99 -O2 -Wall -Wextra -Werror -pedantic -I App/Inc tests/test_wear.c App/Src/gw_core.c App/Src/flash_ring.c -lm -o build/test_wear.exe
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& ./build/test_wear.exe $Case
exit $LASTEXITCODE
