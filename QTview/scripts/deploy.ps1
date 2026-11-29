param([string]$QtRoot='C:/Qt/Qt5.14.2/5.14.2/mingw73_64',[string]$CompilerRoot='C:/Qt/Qt5.14.2/Tools/mingw730_64/bin')
$ErrorActionPreference='Stop'
Set-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)
$env:PATH="$CompilerRoot;$QtRoot/bin;"+$env:PATH
New-Item -ItemType Directory -Force deploy,deploy/platforms,deploy/sqldrivers,deploy/styles,deploy/licenses | Out-Null
Copy-Item build/release/QTGateway.exe deploy/QTGateway.exe -Force
# Deterministic fallback for this installation: windeployqt reported 'Unable to find the platform plugin'.
foreach($module in 'Core','Gui','Widgets','Network','SerialBus','SerialPort','Sql'){Copy-Item "$QtRoot/bin/Qt5$module.dll" deploy -Force}
foreach($dll in 'libgcc_s_seh-1.dll','libstdc++-6.dll','libwinpthread-1.dll'){Copy-Item "$CompilerRoot/$dll" deploy -Force}
foreach($dll in 'libEGL.dll','libGLESv2.dll','D3Dcompiler_47.dll','opengl32sw.dll'){if(Test-Path "$QtRoot/bin/$dll"){Copy-Item "$QtRoot/bin/$dll" deploy -Force}}
Copy-Item "$QtRoot/plugins/platforms/qwindows.dll","$QtRoot/plugins/platforms/qoffscreen.dll" deploy/platforms -Force
Copy-Item "$QtRoot/plugins/sqldrivers/*.dll" deploy/sqldrivers -Force
if(Test-Path "$QtRoot/plugins/styles/qwindowsvistastyle.dll"){Copy-Item "$QtRoot/plugins/styles/qwindowsvistastyle.dll" deploy/styles -Force}
"[Paths]`nPlugins=.`n" | Set-Content deploy/qt.conf
Copy-Item sql deploy -Recurse -Force
Copy-Item README.md deploy -Force
Get-ChildItem 'C:/Qt/Qt5.14.2/Licenses' -File -ErrorAction SilentlyContinue | Copy-Item -Destination deploy/licenses -Force
if(Test-Path network.ini){Copy-Item network.ini deploy/network.ini -Force}
