# build-gm.ps1 -- isolated Win32 build for the GM / dev client.
#
# Derived from D:\BuildTools\client-x86\build.ps1 (the normal client build).
# The original script is NOT modified; this copy only parameterises the source
# tree, output root and adds a GM_DEV_BUILD switch.  Everything is written
# below -OutRoot: obj, logs, stage, out.  Inputs are read-only.
#
# M0 baseline (unmodified main client, resources compiled in):
#   powershell -NoProfile -ExecutionPolicy Bypass -File tools\gm-client\build-gm.ps1 `
#       -WithResources -OutputName dragonraja-baseline.exe
#
# M1 GM build (adds /DGM_DEV_BUILD, default output dragonraja-gm.exe):
#   powershell -NoProfile -ExecutionPolicy Bypass -File tools\gm-client\build-gm.ps1 -DevMode
#
param(
    [string]$ClientDir = 'D:\Dragonraja-worktrees\gm-dev-client\服务端\Client\Debug',
    [string]$OutRoot = 'D:\DragonRajaBuild\client-gm-x86',
    [int]$Jobs = 8,
    [switch]$SkipCompile,
    [switch]$SkipLink,
    [switch]$PchOnly,
    [switch]$WithResources,
    [switch]$NoResources,
    [switch]$DevMode,
    [string]$OutputName = '',
    [string]$DeployDir = ''
)
# Keep Continue like the original build.ps1: Windows PowerShell 5.1 turns native
# compiler stderr into a terminating NativeCommandError when this is 'Stop',
# even though the compiler exit code would have been 0.
$ErrorActionPreference = 'Continue'
$tool = 'D:\BuildTools\msvc-x86\VC\Tools\MSVC\14.44.35207'
$sdk  = 'D:\BuildTools\sdk-x86'
$mode = 'baseline'
if ($DevMode) { $mode = 'gm' }
if (-not $OutputName) {
    if ($DevMode) { $OutputName = 'dragonraja-gm.exe' } else { $OutputName = 'dragonraja.exe' }
}
$useResources = $true
if ($NoResources) { $useResources = $false }
if ($WithResources) { $useResources = $true }

$objDir   = Join-Path $OutRoot ('obj-' + $mode)
$outDir   = Join-Path $OutRoot 'out'
$logDir   = Join-Path $OutRoot 'logs'
$stageDir = Join-Path $OutRoot ('stage-' + $mode + '\Client')
New-Item -ItemType Directory -Force -Path $objDir, $outDir, $logDir, (Join-Path $stageDir 'Debug'), (Join-Path $stageDir 'Library') | Out-Null
$clientFull = (Resolve-Path -LiteralPath $ClientDir).Path
$repoRoot = (Get-Item -LiteralPath $clientFull).Parent.Parent.Parent.FullName

# Take a private snapshot of the client sources inside the build root.  Two
# reasons: (1) CReadArgument.h does #import ".\thidchk.dll" / ".\ClientLogon.dll"
# relative to the header directory, and the worktree must stay clean (the two
# type libraries are not in git); (2) a build never writes next to the sources.
$clientRoot = Split-Path -Parent $clientFull
$serverRoot = Split-Path -Parent $clientRoot
$snapshotRoot = Join-Path $OutRoot 'source'
$snapshotClient = Join-Path $snapshotRoot 'Client'
$snapshotDir = Join-Path $snapshotClient 'Debug'
New-Item -ItemType Directory -Force -Path $snapshotRoot | Out-Null
# Debug/*.cpp includes ../../Library/Shared/*.h (= <server>/Library), so mirror
# both Client and Library next to each other, like the previous QA snapshot.
& robocopy $clientRoot $snapshotClient /MIR /NFL /NDL /NJH /NJS /NP /XD .vs /XF '*.obj' '*.pch' '*.pdb' '*.ilk' '*.res' | Out-Null
if ($LASTEXITCODE -ge 8) { throw "robocopy Client snapshot failed: $LASTEXITCODE" }
& robocopy (Join-Path $serverRoot 'Library') (Join-Path $snapshotRoot 'Library') /MIR /NFL /NDL /NJH /NJS /NP /XD .vs /XF '*.obj' '*.pch' '*.pdb' '*.ilk' '*.res' | Out-Null
if ($LASTEXITCODE -ge 8) { throw "robocopy Library snapshot failed: $LASTEXITCODE" }
Copy-Item -LiteralPath 'D:\DragonRajaClient\thidchk.dll' -Destination (Join-Path $snapshotDir 'thidchk.dll') -Force
Copy-Item -LiteralPath 'D:\DragonRajaClient\ClientLogon.dll' -Destination (Join-Path $snapshotDir 'ClientLogon.dll') -Force
# dragon.rc embeds ETC_DATA "SafeMem_040317.exe" (IDR_ETC_DATA1).  That helper
# exe is not shipped in the repo or the client directory and is only referenced
# by SecuritySystem.cpp, which this build excludes.  rc.exe still needs the file
# to exist to compile the rest of the resources (including the menus), so put an
# empty placeholder into the private snapshot only; the worktree is untouched.
if (-not (Test-Path -LiteralPath (Join-Path $snapshotDir 'SafeMem_040317.exe'))) {
    New-Item -ItemType File -Path (Join-Path $snapshotDir 'SafeMem_040317.exe') -Force | Out-Null
}
$clientBuildDir = $snapshotDir
$compileCwd = Join-Path $stageDir 'Debug'

# Local, process-scoped environment only (identical toolchain to build.ps1).
$env:INCLUDE = "$tool\include;$sdk\include\ucrt;$sdk\include\shared;$sdk\include\um;$sdk\include\winrt;$sdk\include\cppwinrt"
$env:LIB = "$tool\lib\x86;$tool\atlmfc\lib\x86;$sdk\lib\um\x86;$sdk\lib\ucrt\x86"
$env:PATH = "$tool\bin\Hostx64\x86;" + $env:PATH
$cl = "$tool\bin\Hostx64\x86\cl.exe"
$link = "$tool\bin\Hostx64\x86\link.exe"
if (-not (Test-Path -LiteralPath $cl)) { throw "cl.exe missing: $cl" }

$pch = Join-Path $objDir 'stdafx.pch'
$defines = @('/DWIN32', '/DNDEBUG', '/D_WINDOWS', '/D_MBCS', '/D_CRT_SECURE_NO_WARNINGS')
if ($DevMode) { $defines += '/DGM_DEV_BUILD' }
$common = @(
    '/nologo', '/c', '/W3', '/Od', '/MT', '/EHsc', '/std:c++14', '/permissive', '/Zc:forScope-',
    '/wd4819', '/wd4244', '/wd4267', '/FS'
) + $defines + @('/FIlegacycompat.h', ('/I' + $clientBuildDir), ('/Fp' + $pch))

$swTotal = [Diagnostics.Stopwatch]::StartNew()
Push-Location -LiteralPath $compileCwd
try {
    if (-not $SkipCompile) {
        # #import searches the compiler working directory for these deployed type-library DLLs.
        Copy-Item -LiteralPath 'D:\DragonRajaClient\thidchk.dll' -Destination (Join-Path $compileCwd 'thidchk.dll') -Force
        Copy-Item -LiteralPath 'D:\DragonRajaClient\ClientLogon.dll' -Destination (Join-Path $compileCwd 'ClientLogon.dll') -Force
        # 1. Precompiled header exactly as the project requests: StdAfx.cpp creates stdafx.h.
        $pchArgs = @('/nologo', '/c', '/W3', '/Od', '/MT', '/EHsc', '/std:c++14', '/permissive', '/Zc:forScope-',
            '/wd4819', '/wd4244', '/wd4267', '/FS') + $defines + @(
            '/FIlegacycompat.h', ('/I' + $clientBuildDir), ('/Fp' + $pch), '/Ycstdafx.h', ('/Fo' + (Join-Path $objDir 'StdAfx.obj')))
        $pchLog = Join-Path $logDir ('pch-' + $mode + '.log')
        $sw = [Diagnostics.Stopwatch]::StartNew()
        & $cl @pchArgs (Join-Path $clientBuildDir 'StdAfx.cpp') *> $pchLog
        $code = $LASTEXITCODE
        Write-Output ("PCH_EXIT={0} elapsed={1:N1}s log={2}" -f $code, $sw.Elapsed.TotalSeconds, $pchLog)
        if ($code -ne 0) { Get-Content -LiteralPath $pchLog -Tail 40; throw "PCH compile failed: $code" }
        if ($PchOnly) { exit 0 }

        # 2. Compile every top-level *.cpp except StdAfx.cpp and SecuritySystem.cpp (vcxproj glob).
        $sources = @(Get-ChildItem -LiteralPath $clientBuildDir -File -Filter '*.cpp' |
            Where-Object { $_.Name -notin @('StdAfx.cpp', 'SecuritySystem.cpp') } |
            Sort-Object Name | ForEach-Object { $_.FullName })
        Write-Output ("SOURCES={0}" -f $sources.Count)
        if ($sources.Count -lt 50) { throw 'Unexpectedly few client sources' }
        $compileArgs = $common + '/Yustdafx.h' + ('/Fo' + $objDir + '\')
        $clLog = Join-Path $logDir ('cl-' + $mode + '.log')
        $sw.Restart()
        if ($Jobs -gt 1) {
            # /MP cannot be combined with #import (C2813).  CReadArgument.h pulls in two
            # type libraries, so files including it are compiled in a second, serial cl
            # invocation; everything else uses /MP.
            $importSources = @()
            $plainSources = @()
            foreach ($s in $sources) {
                $text = [IO.File]::ReadAllText($s, [Text.Encoding]::GetEncoding(28591))
                if ($text -match '(?m)^\s*#\s*import|CReadArgument\.h') { $importSources += $s } else { $plainSources += $s }
            }
            Write-Output ("MP_BATCH={0} IMPORT_BATCH={1}" -f $plainSources.Count, $importSources.Count)
            & $cl @compileArgs ('/MP' + $Jobs) @plainSources *> $clLog
            $code = $LASTEXITCODE
            if ($code -eq 0 -and $importSources.Count -gt 0) {
                & $cl @compileArgs @importSources *>> $clLog
                $code = $LASTEXITCODE
            }
        } else {
            & $cl @compileArgs @sources *> $clLog
            $code = $LASTEXITCODE
        }
        Write-Output ("CL_EXIT={0} elapsed={1:N1}s log={2}" -f $code, $sw.Elapsed.TotalSeconds, $clLog)
        if ($code -ne 0) {
            $errs = @(Select-String -LiteralPath $clLog -Pattern 'error C|fatal error|error LNK' | Select-Object -First 25)
            $errs | ForEach-Object { $_.Line.Trim() }
            throw "Client compile failed: $code"
        }
    }

    if ($PchOnly -or $SkipLink) { exit 0 }

    # 3. Stage the legacy x86 libraries outside the repository (read-only inputs).
    Copy-Item -LiteralPath 'D:\DragonRajaSrc_v1-4\Org Source Files\Library\HSEL.lib' -Destination (Join-Path $stageDir 'Library\HSEL.lib') -Force
    Copy-Item -LiteralPath 'D:\DragonRajaSrc_v1-4\Org Source Files\Library\Shared.lib' -Destination (Join-Path $stageDir 'Library\Shared.lib') -Force
    Copy-Item -LiteralPath 'D:\DragonRajaSrc_v1-4\Org Source Files\Destiny\ijl11.lib' -Destination (Join-Path $stageDir 'Library\ijl11.lib') -Force
    Copy-Item -LiteralPath 'D:\DragonRajaSrc_v1-4\Org Source Files\Destiny\DesDll.lib' -Destination (Join-Path $stageDir 'Library\DesDll.lib') -Force

    $objs = @(Get-ChildItem -LiteralPath $objDir -File -Filter '*.obj' | Sort-Object Name | ForEach-Object { $_.FullName })
    Write-Output ("OBJECTS={0}" -f $objs.Count)
    $res = $null
    $rcCode = $null
    if ($useResources) {
        $rc = 'D:\BuildTools\sdk-tools-dl\extracted\Windows Kits\10\bin\10.0.26100.0\x86\rc.exe'
        if (-not (Test-Path -LiteralPath $rc)) { throw "rc.exe missing: $rc" }
        $res = Join-Path $outDir ('dragon-' + $mode + '.res')
        $rcLog = Join-Path $logDir ('rc-' + $mode + '.log')
        $rcArgs = @('/nologo')
        if ($DevMode) {
            $rcArgs += '/dGM_DEV_BUILD'
            # GM menu strings are GBK (gm_dev_menu.rc, #pragma code_page(936));
            # pass the default code page explicitly so included files are decoded
            # as CP936 as well (verified with GetMenuStringW).
            $rcArgs += @('/c', '936')
        }
        $rcArgs += @('/i', $clientBuildDir, '/i', "$sdk\include\um", '/i', "$sdk\include\shared", '/i', "$sdk\include\winrt", '/fo', $res, (Join-Path $clientBuildDir 'dragon.rc'))
        & $rc @rcArgs *> $rcLog
        $rcCode = $LASTEXITCODE
        Write-Output ("RC_EXIT={0} log={1}" -f $rcCode, $rcLog)
        if ($rcCode -ne 0) { Get-Content -LiteralPath $rcLog -Tail 20; throw "Resource compile failed: $rcCode" }
    }
    $exe = Join-Path $outDir $OutputName
    $rsp = Join-Path $logDir ('link-' + $mode + '.rsp')
    $lines = @(
        '/NOLOGO', '/MACHINE:X86', '/SUBSYSTEM:WINDOWS', '/SAFESEH:NO', '/NODEFAULTLIB:libc.lib',
        ('/OUT:' + $exe), ('/PDB:' + (Join-Path $outDir ('dragonraja-' + $mode + '.pdb'))),
        ('/LIBPATH:' + (Join-Path $stageDir 'Library')),
        '/ALTERNATENAME:?Initial@CHSEL_STREAM@@QAEHUHSEL_INITIAL@@@Z=?Initial@CHSEL_STREAM@@QAE_HUHSEL_INITIAL@@@Z',
        '/ALTERNATENAME:?Encrypt@CHSEL_STREAM@@QAE_NPADH@Z=?Encrypt@CHSEL_STREAM@@QAE_NPAD_H@Z',
        '/ALTERNATENAME:?Decrypt@CHSEL_STREAM@@QAE_NPADH@Z=?Decrypt@CHSEL_STREAM@@QAE_NPAD_H@Z',
        '/ALTERNATENAME:?GetCRCConvertInt@CHSEL_STREAM@@QBEHXZ=?GetCRCConvertInt@CHSEL_STREAM@@QBE_HXZ'
    )
    $lines += @('kernel32.lib','user32.lib','gdi32.lib','advapi32.lib','shell32.lib','ole32.lib','oleaut32.lib','uuid.lib',
        'uxtheme.lib','windowscodecs.lib','wsock32.lib','ws2_32.lib','dxguid.lib','ddraw.lib','dinput8.lib','winmm.lib',
        'dsound.lib','ijl11.lib','amstrmid.lib','strmiids.lib','quartz.lib','oldnames.lib','DesDll.lib')
    if ($res) { $lines += $res }
    $lines += $objs
    Set-Content -LiteralPath $rsp -Value $lines -Encoding ASCII

    Push-Location -LiteralPath (Join-Path $stageDir 'Debug')
    try {
        $linkLog = Join-Path $logDir ('link-' + $mode + '.log')
        $sw = [Diagnostics.Stopwatch]::StartNew()
        & $link "@$rsp" *> $linkLog
        $code = $LASTEXITCODE
        Write-Output ("LINK_EXIT={0} elapsed={1:N1}s log={2}" -f $code, $sw.Elapsed.TotalSeconds, $linkLog)
        if ($code -ne 0) {
            Select-String -LiteralPath $linkLog -Pattern 'error LNK|LNK[0-9]{4}|fatal error' | Select-Object -First 30 | ForEach-Object { $_.Line.Trim() }
            Get-Content -LiteralPath $linkLog -Tail 15
            throw "Client link failed: $code"
        }
        if (-not (Test-Path -LiteralPath $exe)) { throw "Missing output: $exe" }
    } finally { Pop-Location }

    # 4. Record immutable build facts next to the output (git head, defines, hash).
    $gitHead = ''
    $gitStatus = @()
    try {
        $gitHead = (& git -C $repoRoot rev-parse HEAD 2>$null | Select-Object -First 1)
        $gitStatus = @(& git -C $repoRoot status --porcelain 2>$null)
    } catch { }
    $hash = (Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash
    $info = [ordered]@{
        builtAtUtc = (Get-Date).ToUniversalTime().ToString('yyyy-MM-ddTHH:mm:ssZ')
        mode = $mode
        devMode = [bool]$DevMode
        defines = $defines
        resources = $useResources
        rcExit = $rcCode
        clientDir = $clientFull
        sourceSnapshot = $clientBuildDir
        repoRoot = $repoRoot
        gitHead = $gitHead
        gitDirty = ($gitStatus.Count -gt 0)
        gitStatus = $gitStatus
        outRoot = $OutRoot
        exe = $exe
        outputName = $OutputName
        bytes = (Get-Item -LiteralPath $exe).Length
        sha256 = $hash
        toolchain = $tool
        jobs = $Jobs
        elapsedSeconds = [math]::Round($swTotal.Elapsed.TotalSeconds, 1)
    }
    $infoPath = Join-Path $outDir ('build-info-' + $mode + '.json')
    $info | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $infoPath -Encoding UTF8
    Write-Output ("EXE={0}" -f $exe)
    Write-Output ("SHA256={0}" -f $hash)
    Write-Output ("BYTES={0}" -f (Get-Item -LiteralPath $exe).Length)
    Write-Output ("BUILD_INFO={0}" -f $infoPath)

    if ($DeployDir) {
        New-Item -ItemType Directory -Force -Path $DeployDir | Out-Null
        $dest = Join-Path $DeployDir $OutputName
        Copy-Item -LiteralPath $exe -Destination $dest -Force
        Write-Output ("DEPLOYED={0}" -f $dest)
    }
} finally { Pop-Location }
