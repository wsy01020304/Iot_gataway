$ErrorActionPreference = 'Stop'
gcc -std=c99 -Wall -Wextra -Werror -pedantic -I App/Inc tests/test_route.c App/Src/gw_route.c App/Src/gw_core.c App/Src/flash_ring.c -lm -o build/test_route.exe
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& ./build/test_route.exe
exit $LASTEXITCODE
