param([switch]$Test,[switch]$TestShareStatus)
$ErrorActionPreference='Stop'
if($Test -and $TestShareStatus){throw "Use -TestShareStatus by itself"}
Push-Location -LiteralPath $PSScriptRoot
try {
    $fw=Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319'
    $compiler=Join-Path $fw 'csc.exe'
    $shareSources=@('Mode.cs','ShareStatus.cs')
    if($TestShareStatus) {
        & $compiler /nologo /codepage:65001 /platform:x64 /target:exe /out:ShareStatusTests.exe @shareSources ShareStatusTests.cs
        if($LASTEXITCODE -ne 0){throw "Share status test build failed"}
        & .\ShareStatusTests.exe
        if($LASTEXITCODE -ne 0){throw "Share status tests failed"}
        return
    }
    $refs=@('PresentationCore','PresentationFramework','WindowsBase') | ForEach-Object { "/reference:$fw\WPF\$_.dll" }
    $argsList=@('/nologo','/codepage:65001','/platform:x64','/optimize+','/resource:Window.xaml,Window.xaml','/win32manifest:app.manifest','/reference:System.Xaml.dll','/reference:System.Core.dll') + $refs + @('Devices.cs','Settings.cs','App.cs') + $shareSources
    if(Test-Path -LiteralPath 'KeyPair.ico'){$argsList+='/win32icon:KeyPair.ico'}
    & $compiler /target:winexe /out:KeyPair.exe @argsList
    if($LASTEXITCODE -ne 0){throw "Build failed"}
    if($Test) {
        & $compiler /target:exe /main:KeyPair.Tests /out:Tests.exe @argsList Tests.cs
        if($LASTEXITCODE -ne 0){throw "Test build failed"}
        & .\Tests.exe
        if($LASTEXITCODE -ne 0){throw "Tests failed"}
    }
} finally {Pop-Location}
