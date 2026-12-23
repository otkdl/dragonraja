# Builds the FungCoder/dragonraja server components (Release x64) with the portable
# MSVC 14.44 toolchain (no admin install) and the Windows SDK downloaded by xwin.
# Usage: powershell -NoProfile -ExecutionPolicy Bypass -File D:\DragonRajaBuild\build-server.ps1
$ErrorActionPreference = 'Stop'

$root     = 'D:\Dragonraja-worktrees\gm-dev-client'
$toolsDir = 'D:\BuildTools\msvc\VC\Tools\MSVC\14.44.35207'
$sdkDir   = 'D:\BuildTools\sdk'
$boostDir = 'D:\Dependencies\boost_1_83_0'
$buildDir = 'D:\DragonRajaBuild'
$outDir   = Join-Path $buildDir 'server-gm'
$logDir   = Join-Path $buildDir 'logs-gm'

$env:INCLUDE = "$toolsDir\include;$sdkDir\include\ucrt;$sdkDir\include\shared;$sdkDir\include\um;$sdkDir\include\winrt;$sdkDir\include\cppwinrt"
$env:LIB     = "$toolsDir\lib\x64;$sdkDir\lib\ucrt\x86_64;$sdkDir\lib\um\x86_64"
$env:PATH    = "$toolsDir\bin\Hostx64\x64;" + $env:PATH

$cl   = Join-Path $toolsDir 'bin\Hostx64\x64\cl.exe'
$link = Join-Path $toolsDir 'bin\Hostx64\x64\link.exe'
if (-not (Test-Path $cl))   { throw "cl.exe not found: $cl" }
if (-not (Test-Path $link)) { throw "link.exe not found: $link" }
if (-not (Test-Path "$sdkDir\include\um\windows.h")) { throw "Windows SDK not found: $sdkDir" }
if (-not (Test-Path "$boostDir\boost\asio.hpp")) { throw "Boost not found: $boostDir" }

New-Item -ItemType Directory -Force -Path $outDir, $logDir | Out-Null

$serverBase = Join-Path $root '服务端'
$projects = @(
    @{
        Name = '4DyuchiNETAsio'; Sub = '4DyuchiNETAsio'; Project = '4DyuchiNETAsio.vcxproj'
        Defines = @('NDEBUG','_WINDOWS','_USRDLL','_MBCS','_CRT_SECURE_NO_WARNINGS','BOOST_ERROR_CODE_HEADER_ONLY','_WIN32_WINNT=0x0601')
        Includes = @('.','include','src',$boostDir)
        Options = @('/std:c++17','/utf-8')
        Libs = @('kernel32.lib','user32.lib','ws2_32.lib','ole32.lib','oleaut32.lib','advapi32.lib')
        LinkOptions = @('/DLL','/SUBSYSTEM:WINDOWS','/DEF:4DyuchiNETAsio.def')
        Output = '4DyuchiNETAsio.dll'
    },
    @{
        Name = 'MockProxy'; Sub = '4DyuchiNETAsio\MockProxy'; Project = 'MockProxy.vcxproj'
        Defines = @('NDEBUG','_WINDOWS','_CONSOLE','_MBCS','_CRT_SECURE_NO_WARNINGS','BOOST_ERROR_CODE_HEADER_ONLY','_WIN32_WINNT=0x0601')
        Includes = @('.',$boostDir)
        Options = @('/std:c++17','/utf-8')
        Libs = @('kernel32.lib','user32.lib','ws2_32.lib')
        LinkOptions = @('/SUBSYSTEM:CONSOLE')
        Output = 'MockProxy.exe'
    },
    @{
        Name = 'RajaDB'; Sub = 'DBDemon'; Project = 'RajaDB.vcxproj'
        Defines = @('NDEBUG','_CONSOLE','_MBCS','_CRT_SECURE_NO_WARNINGS')
        Includes = @('.')
        Options = @('/FS')
        Libs = @('kernel32.lib','user32.lib','gdi32.lib','winspool.lib','comdlg32.lib','advapi32.lib','shell32.lib','ole32.lib','oleaut32.lib','uuid.lib','odbc32.lib','odbccp32.lib','ws2_32.lib','winmm.lib')
        LinkOptions = @('/SUBSYSTEM:CONSOLE')
        Output = 'RajaDB.exe'
    },
    @{
        Name = 'AgentServer'; Sub = 'AgentServer'; Project = 'AgentServer.vcxproj'
        Defines = @('NDEBUG','_CONSOLE','_MBCS','_CRT_SECURE_NO_WARNINGS','__IS_AGENT_SERVER')
        Includes = @('.')
        Options = @('/FS')
        Libs = @('kernel32.lib','user32.lib','gdi32.lib','winspool.lib','comdlg32.lib','advapi32.lib','shell32.lib','ole32.lib','oleaut32.lib','uuid.lib','ws2_32.lib','winmm.lib')
        LinkOptions = @('/SUBSYSTEM:CONSOLE')
        Output = 'AgentServer.exe'
    },
    @{
        Name = 'MapServer'; Sub = 'Mapserver'; Project = 'MapServer.vcxproj'
        Defines = @('NDEBUG','_CONSOLE','_MBCS','_CRT_SECURE_NO_WARNINGS')
        Includes = @('.','LowerLayers','HigherLayers')
        Options = @('/FS','/wd4819','/wd4828','/wd4267','/wd4244')
        Libs = @('kernel32.lib','user32.lib','gdi32.lib','winspool.lib','comdlg32.lib','advapi32.lib','shell32.lib','ole32.lib','oleaut32.lib','uuid.lib','odbc32.lib','odbccp32.lib','ws2_32.lib','winmm.lib')
        LinkOptions = @('/SUBSYSTEM:CONSOLE')
        Output = 'MapServer.exe'
    }
)

$built = @()
$projects = @($projects | Where-Object { $_.Name -eq 'MapServer' })
foreach ($spec in $projects) {
    $projDir = Join-Path $serverBase $spec.Sub
    $objDir  = Join-Path $buildDir ('obj-gm\' + $spec.Name)
    New-Item -ItemType Directory -Force -Path $objDir | Out-Null
    Get-ChildItem -Path $objDir -Filter '*.obj' -ErrorAction SilentlyContinue | Remove-Item -Force

    [xml]$xml = Get-Content -Raw -Encoding UTF8 (Join-Path $projDir $spec.Project)
    $srcs = @($xml.Project.ItemGroup.ClCompile | Where-Object { $_.Include } | ForEach-Object { $_.Include })
    if ($srcs.Count -eq 0) { throw "no ClCompile entries in $($spec.Project)" }

    # /MP2 keeps peak memory lower; /MP (one cl per logical CPU) ran MapServer out of heap on this 32 GB host.
    $clArgs = @('/nologo','/c','/W3','/O2','/Gy','/MT','/EHsc','/MP2')
    foreach ($d in $spec.Defines) { $clArgs += "/D$d" }
    foreach ($i in $spec.Includes) { $clArgs += "/I$i" }
    $clArgs += $spec.Options
    $clArgs += "/Fo$objDir\"
    $clArgs += $srcs

    $clLog   = Join-Path $logDir ($spec.Name + '-cl.log')
    $linkLog = Join-Path $logDir ($spec.Name + '-link.log')

    Push-Location $projDir
    try {
        Write-Host "=== [$($spec.Name)] compiling $($srcs.Count) sources ==="
        & $cl @clArgs *> $clLog
        $code = $LASTEXITCODE
        if ($code -ne 0) {
            Write-Host "COMPILE FAILED [$($spec.Name)] exit=$code; last log lines:" -ForegroundColor Red
            Get-Content $clLog -Tail 60 | ForEach-Object { Write-Host $_ }
            throw "compile failed: $($spec.Name)"
        }
        $objs = @(Get-ChildItem -Path $objDir -Filter '*.obj' | ForEach-Object { $_.FullName })
        Write-Host "compile OK ($($objs.Count) objects)"

        $rsp = Join-Path $logDir ($spec.Name + '-link.rsp')
        $rspLines = @('/NOLOGO','/MACHINE:X64','/OPT:REF','/OPT:ICF','/DYNAMICBASE','/NXCOMPAT')
        $rspLines += $spec.LinkOptions
        $rspLines += "/OUT:$(Join-Path $outDir $spec.Output)"
        $rspLines += $objs
        $rspLines += $spec.Libs
        Set-Content -Path $rsp -Value $rspLines -Encoding ASCII

        & $link "@$rsp" *> $linkLog
        $code = $LASTEXITCODE
        if ($code -ne 0) {
            Write-Host "LINK FAILED [$($spec.Name)] exit=$code; last log lines:" -ForegroundColor Red
            Get-Content $linkLog -Tail 60 | ForEach-Object { Write-Host $_ }
            throw "link failed: $($spec.Name)"
        }
        $outPath = Join-Path $outDir $spec.Output
        if (-not (Test-Path $outPath)) { throw "missing output: $outPath" }
        $size = (Get-Item $outPath).Length
        Write-Host ("link OK -> {0} ({1:N0} bytes)" -f $outPath, $size)
        $built += $outPath
    }
    finally {
        Pop-Location
    }
}

Write-Host ''
Write-Host '=== BUILD COMPLETE ==='
Get-ChildItem -Path $outDir -File | Select-Object Name, Length, LastWriteTime | Format-Table -AutoSize
