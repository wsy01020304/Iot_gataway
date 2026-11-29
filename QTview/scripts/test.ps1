param([string]$QtRoot='C:/Qt/Qt5.14.2/5.14.2/mingw73_64',[string]$CompilerRoot='C:/Qt/Qt5.14.2/Tools/mingw730_64/bin')
$ErrorActionPreference='Stop'
Set-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)
$env:PATH="$CompilerRoot;$QtRoot/bin;"+$env:PATH
foreach($entry in @(@('tests.pro','Makefile','protocol_tests','protocol-tests'),@('storage.pro','Makefile.storage','storage_tests','storage-tests'),@('ui.pro','Makefile.ui','ui_tests','ui-tests'),@('auth.pro','Makefile.auth','auth_tests','auth-tests'),@('auth_ui.pro','Makefile.auth_ui','auth_ui_tests','auth-ui-tests'))){
 & "$QtRoot/bin/qmake.exe" "tests/$($entry[0])" -o "tests/$($entry[1])"
 if($LASTEXITCODE -ne 0){throw 'test configure failed'}
 & "$CompilerRoot/mingw32-make.exe" -C tests -f $entry[1] -j4
 if($LASTEXITCODE -ne 0){throw 'test build failed'}
 if($entry[2] -in @('ui_tests','auth_ui_tests')){& "./tests/release/$($entry[2]).exe" -platform offscreen -o "docs/$($entry[3]).txt,txt"}else{& "./tests/release/$($entry[2]).exe" -o "docs/$($entry[3]).txt,txt"}
 if($LASTEXITCODE -ne 0){throw "$($entry[2]) failed"}
}


