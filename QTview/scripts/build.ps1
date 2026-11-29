param([string]$QtRoot='C:/Qt/Qt5.14.2/5.14.2/mingw73_64',[string]$CompilerRoot='C:/Qt/Qt5.14.2/Tools/mingw730_64/bin')
$ErrorActionPreference='Stop'
$projectRoot=Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $projectRoot
$env:PATH="$CompilerRoot;$QtRoot/bin;"+$env:PATH
New-Item -ItemType Directory -Force build | Out-Null
& "$QtRoot/bin/qmake.exe" QTGateway.pro -o build/Makefile
if($LASTEXITCODE -ne 0){throw 'qmake failed'}
& "$CompilerRoot/mingw32-make.exe" -C build -j4
if($LASTEXITCODE -ne 0){throw 'build failed'}
