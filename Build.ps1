# From Windows PowerShell or pwsh: .\Build.ps1 [-Test]
param([switch]$Test, [string]$OutDir='build',[ValidateSet('x64','x86')] [string]$Arch='x86',[switch]$Preview)
$ErrorActionPreference='Stop'
Push-Location -LiteralPath $PSScriptRoot
try {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $vs = & $vswhere -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -latest -property installationPath
    if (!$vs) { throw 'Install Visual Studio C++ Build Tools for x64 and the Windows SDK.' }
    $msvc = Get-ChildItem -LiteralPath "$vs\VC\Tools\MSVC" -Directory |
        Where-Object { Test-Path -LiteralPath "$($_.FullName)\lib\x64\libvcruntime.lib" } |
        Sort-Object { [Version]$_.Name } -Descending | Select-Object -First 1
    $vc = $msvc.FullName
    $sdk = (Get-ItemProperty -LiteralPath 'HKLM:\SOFTWARE\Microsoft\Windows Kits\Installed Roots').KitsRoot10
    $ver = (Get-ChildItem -LiteralPath "$sdk\Include" -Directory |
        Where-Object { (Test-Path -LiteralPath "$sdk\bin\$($_.Name)\x64\rc.exe") -and (Test-Path -LiteralPath "$sdk\Lib\$($_.Name)\um\x64\user32.lib") } |
        Sort-Object { [Version]$_.Name } -Descending | Select-Object -First 1).Name
    if (!$vc -or !$ver) {throw 'C++ tools or SDK not found.'}
    $bin = "$vc\bin\Hostx64\$Arch"
    $inc = "$sdk\Include\$ver"
    if (!(Test-Path -LiteralPath $OutDir)) { $null=New-Item -ItemType Directory -Path $OutDir }
    $out=(Resolve-Path -LiteralPath $OutDir).Path
    $old=@($env:INCLUDE,$env:LIB,$env:PATH)
    try {
        $env:INCLUDE="$vc\include;$inc\um;$inc\shared;$inc\ucrt;$inc\winrt"
        $env:LIB="$vc\lib\$Arch;$sdk\Lib\$ver\um\$Arch;$sdk\Lib\$ver\ucrt\$Arch"
        $env:PATH="$bin;$sdk\bin\$ver\x64;$env:PATH"
        & "$sdk\bin\$ver\x64\rc.exe" /nologo /c65001 /fo "$out\ui.res" ui.rc
        if($LASTEXITCODE){throw 'Resource build failed'}
        $cflags=@('/nologo','/W4','/WX','/utf-8','/GS','/guard:cf','/DUNICODE','/D_UNICODE','/D_WIN32_WINNT=0x0a00','/DWINVER=0x0a00','/DWIN32_LEAN_AND_MEAN')
        $libs=@('kernel32.lib','advapi32.lib','user32.lib','gdi32.lib','cfgmgr32.lib','bcrypt.lib','shell32.lib','ktmw32.lib','dwmapi.lib','runtimeobject.lib')
        $ldflags=@('/nologo',"/machine:$Arch",'/manifest:no','/dynamicbase','/nxcompat','/guard:cf','/cetcompat','/opt:ref,icf','/incremental:no')
        if($Arch -eq 'x64'){$ldflags+='/highentropyva'}else{$ldflags+='/safeseh'}
        & "$bin\cl.exe" @cflags /O1 /Os /GF /Gy /Gw /GL /Zl /c "/Fo$out\KeyPair.obj" KeyPair.c
        if ($LASTEXITCODE) {throw 'Compile failed'}
        & "$bin\link.exe" @ldflags /ltcg /subsystem:windows,10.0 /entry:Start /nodefaultlib /Brepro "/out:$out\KeyPair-Mini.exe" "/map:$out\KeyPair.map" "$out\KeyPair.obj" "$out\ui.res" @libs libvcruntime.lib libcmt.lib
        if ($LASTEXITCODE) {throw 'Link failed'}
        $exe=Get-Item -LiteralPath "$out\KeyPair-Mini.exe"
        Write-Output ("{0}  |  {1} bytes  |  {2}" -f $exe.Name,$exe.Length,(Get-FileHash -LiteralPath $exe.FullName).Hash)
        if ($Test) {
            & "$bin\cl.exe" @cflags /O1 /MT /DTEST_BUILD "/Fe$out\Tests.exe" "/Fo$out\Tests.obj" Tests.c "$out\ui.res" @libs /link @ldflags /subsystem:console
            if ($LASTEXITCODE) {throw 'Test compile failed'}
            & "$out\Tests.exe"
            if ($LASTEXITCODE) {throw 'Tests failed'}
        }
        if ($Preview) {
            & "$bin\cl.exe" @cflags /O1 /MT /DTEST_BUILD /DPREVIEW_BUILD "/Fe$out\PreviewTests.exe" "/Fo$out\PreviewTests.obj" Tests.c "$out\ui.res" @libs /link @ldflags /subsystem:windows
            if ($LASTEXITCODE) {throw 'Preview build failed'}
        }
    } finally {
        $env:INCLUDE,$env:LIB,$env:PATH=$old
    }
} finally { Pop-Location }
