param(
    [string]$Cxx = 'clang++',
    [string]$Work = (Join-Path $PSScriptRoot 'build'),
    [switch]$Test
)
$ErrorActionPreference = 'Stop'
$src = Join-Path $PSScriptRoot 'src'
$dist = Join-Path $PSScriptRoot 'dist'
$null = New-Item -ItemType Directory -Path $Work,$dist -Force
$dll = Join-Path $Work 'ImeTrayBand.dll'
$catalog=Join-Path $src 'locales.xml'
$rc=Join-Path $Work 'shell-names.rc'
$res=Join-Path $Work 'shell-names.res'
$windres=Join-Path (Split-Path -Parent (Get-Command $Cxx -ErrorAction Stop).Source) 'llvm-windres.exe'
& (Join-Path $PSScriptRoot 'tools\shell-strings.ps1') -Catalog $catalog -OutputPath $rc
& $windres --codepage=65001 --input-format=rc --output-format=res --input $rc --output $res
if ($LASTEXITCODE -ne 0) { throw 'Shell name resource build failed' }
$flags = @('--target=x86_64-w64-windows-gnu','-std=c++17','-Os','-Wall','-Wextra','-Werror',
    '-Wno-missing-field-initializers','-DUNICODE','-D_UNICODE','-D_WIN32_WINNT=0x0A00',
    '-fno-rtti','-fno-exceptions','-static')
$layout = Join-Path $src 'layout.cpp'
& $Cxx @flags -shared $layout (Join-Path $src 'deskband.cpp') (Join-Path $src 'band.def') $res -o $dll '-Wl,--no-insert-timestamp' '-Wl,-s' -lcomctl32 -lole32 -luuid -luser32
if ($LASTEXITCODE -ne 0) { throw 'Native component build failed' }
if ($Test) {
    $testExe = Join-Path $Work 'layout-tests.exe'
    & $Cxx @flags $layout (Join-Path $PSScriptRoot 'tests\layout-tests.cpp') -o $testExe -lcomctl32 -luser32
    if ($LASTEXITCODE -ne 0) { throw 'Native test build failed' }
    & $testExe
    if ($LASTEXITCODE -ne 0) { throw 'Layout tests failed' }
    $hostTest = Join-Path $Work 'band-host.exe'
    & $Cxx @flags -municode (Join-Path $PSScriptRoot 'tests\band-host.cpp') -o $hostTest -lole32 -luuid -luser32
    if ($LASTEXITCODE -ne 0) { throw 'COM host test build failed' }
    & $hostTest $dll
    if ($LASTEXITCODE -ne 0) { throw 'COM host test failed' }
}
$csc = Join-Path $env:SystemRoot 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
$program = Join-Path $Work 'ImeTrayPatch.exe'
$common=@('/nologo','/optimize+','/platform:x64','/codepage:65001','/r:System.Drawing.dll','/r:System.Windows.Forms.dll','/r:System.Xml.dll',"/resource:$catalog,locales.xml","/win32manifest:$(Join-Path $src 'Setup.manifest')")
$managed=@('Setup.cs','SetupPanel.cs','AppText.cs','BandNames.cs') | ForEach-Object {Join-Path $src $_}
& $csc @common /target:winexe "/resource:$dll,ImeTrayBand.dll" "/resource:$(Join-Path $PSScriptRoot 'NOTICE.md'),NOTICE.md" "/out:$program" @managed
if ($LASTEXITCODE -ne 0) { throw 'Patch controller build failed' }
if ($Test) {
    $langTest=Join-Path $Work 'locale-tests.exe'
    & $csc @common /target:exe "/out:$langTest" (Join-Path $src 'AppText.cs') (Join-Path $src 'BandNames.cs') (Join-Path $src 'SetupPanel.cs') (Join-Path $PSScriptRoot 'tests\locale-tests.cs')
    if ($LASTEXITCODE -ne 0) {throw 'Localization test build failed'}
    & $hostTest --locale-tests $langTest $program $dll
    if ($LASTEXITCODE -ne 0) {throw 'Localization tests failed'}
}
$release=Join-Path $dist 'ImeTrayPatch.exe'
Copy-Item -LiteralPath $program -Destination $release -Force
Get-Item -LiteralPath $release | Select-Object FullName,Length
