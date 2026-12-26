#requires -Version 5.1
<#
task-79 mercenary first slice -- isolated quick8 env setup / rollback helper.

SAFETY
  * Only touches D:\BuildTools\quick8-test-env (the isolated stack on
    3300/4200/7200/7201/5400/13306) and a temporary MySQL database `merc_*`
    on 13306.  NEVER touches shared D:\DragonRajaServer / MySQL 3306/1521,
    D:\DragonRajaGM\gm-client, or any shared/real DB.
  * Default DB is a NEW temporary database on the isolated 13306 MySQL
    (DbName=merc_tmp_20261225).  The existing `dragonraja` database is NOT
    modified by this script.  MapServer still logs in with drgame; the script
    grants drgame access only to the new merc_* DB (using isolated root).
  * task-118: rollback baseline is now explicit and verified.  On setup the
    current V3-line quick8 MapServer.exe / MapServer.ini are captured under
    <EnvRoot>\baseline\ (expected MapServer A4AE967B..., MapServer.ini
    7F4CEDB8...); rollback restores ONLY that verified baseline and refuses
    to fall back to the stale C4D1 MapServer.pre-merc-20261225.exe backup.
  * Run ONLY after lead/qa-build confirms the isolated-env window.

USAGE (from any PowerShell)
  # read-only status
  powershell -NoProfile -ExecutionPolicy Bypass -File tools\mercenary\setup-merc-isolated.ps1 -Action status
  # install new Map exe + temp DB + ini + restart isolated map
  powershell -NoProfile -ExecutionPolicy Bypass -File tools\mercenary\setup-merc-isolated.ps1 -Action setup
  # restore old isolated Map exe/ini + drop temp DB + restart isolated map
  powershell -NoProfile -ExecutionPolicy Bypass -File tools\mercenary\setup-merc-isolated.ps1 -Action rollback
#>
param(
    [ValidateSet('status','setup','rollback')]
    [string]$Action = 'status',
    [string]$EnvRoot = 'D:\BuildTools\quick8-test-env',
    # task-118 FIX: ODBC-enabled MapServer candidate rebuilt from feature/merc-m1
    # with the D1/D2 fixes (+ admin TESTHP test helper).  map-odbc-dsn.patch is
    # applied ONLY for the build and reverted afterwards.  For the clean build use
    # D:\BuildTools\merc-m1-fix-server-clean\out\MapServer.exe + -AllowOtherHash.
    [string]$MercExe = 'D:\BuildTools\merc-m1-fix-server-odbc\out\MapServer.exe',
    [string]$MercDb = 'merc_tmp_20261226',
    [string]$ExpectedHash = 'FE6185FC832BE430DFACCCA7EEC723B1715118CDFC711529828D167460359D04',
    # task-118: V3-line quick8 baseline that rollback must restore.  Pass
    # -ExpectedBaselineHash '' together with -BaselineExe for a future baseline.
    [string]$ExpectedBaselineHash = 'A4AE967B6C87957C80C5F59F2D5392A54995A13D03AC0B98B1410AFBE98977C8',
    [string]$ExpectedBaselineIniHash = '7F4CEDB8CB311BD4CE13E302E5CFB364369A8A4C668716D41DD5D0B298400CF2',
    [string]$BaselineExe = '',
    [string]$EvidenceDir = 'D:\BuildTools\merc-evidence',
    [string]$SqlDir = '',
    [switch]$KeepDb,
    [switch]$AllowOtherHash
)
$ErrorActionPreference = 'Stop'
# Windows PowerShell 5.1 Start-Process can fail with
# "Item has already been added. Key: HTTP_PROXY" when the ambient environment
# has both HTTP_PROXY and http_proxy.  Start-EnvMap below also has a
# ShellExecute fallback; clearing these proxy vars in this helper process only
# (it talks to 127.0.0.1 exclusively) avoids the duplicate-key path entirely.
foreach ($pn in @('HTTP_PROXY','HTTPS_PROXY','ALL_PROXY','NO_PROXY','http_proxy','https_proxy','all_proxy','no_proxy')) {
    try { Remove-Item -LiteralPath ("Env:" + $pn) -ErrorAction SilentlyContinue } catch { }
}
$mysql = 'D:\MySQL\mysql\bin\mysql.exe'
$mapDir = Join-Path $EnvRoot 'server\runtime\maps\scholium2'
$mapExe = Join-Path $mapDir 'MapServer.exe'
$mapBackup = Join-Path $mapDir 'MapServer.pre-merc-20261225.exe'
$mapIni = Join-Path $mapDir 'MapServer.ini'
$iniDir = Join-Path $EnvRoot 'server\resources'
$mercIni = Join-Path $iniDir 'mercenary.ini'
$backupDir = Join-Path $EvidenceDir 'backup'
# task-118: canonical rollback baseline lives INSIDE the isolated env so any
# EvidenceDir / any later QA run resolves the same verified baseline.
$baselineDir = Join-Path $EnvRoot 'baseline'
$baselineExeBackup = Join-Path $baselineDir 'MapServer.exe'
$baselineIniBackup = Join-Path $baselineDir 'MapServer.ini'
$baselineMeta = Join-Path $baselineDir 'baseline-meta.txt'
$lastSetupMeta = Join-Path $baselineDir 'last-setup.txt'
$pidsFile = Join-Path $EnvRoot 'runtime-pids.json'
$auditDir = Join-Path $EnvRoot 'audit-m22'
$logsDir = Join-Path $EnvRoot 'logs'
if (-not $SqlDir) { $SqlDir = Join-Path $PSScriptRoot '..\..\服务端\Mapserver\sql' }

function Say([string]$s) { Write-Host "[merc-setup] $s" }
function Get-Sha256([string]$path) {
    if ($path -and (Test-Path -LiteralPath $path)) { return (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash }
    return ''
}
function Read-Meta([string]$path) {
    $h = @{}
    if (Test-Path -LiteralPath $path) {
        Get-Content -LiteralPath $path -Encoding UTF8 | ForEach-Object {
            $i = $_.IndexOf('=')
            if ($i -gt 0) { $h[$_.Substring(0, $i).Trim()] = $_.Substring($i + 1).Trim() }
        }
    }
    return $h
}
function Test-Port([int]$p) {
    $c = New-Object Net.Sockets.TcpClient
    try { $c.Connect('127.0.0.1', $p); $c.Close(); return $true } catch { return $false }
}
function Wait-Port([int]$p, [int]$sec) {
    for ($i = 0; $i -lt $sec; $i++) { if (Test-Port $p) { return $true }; Start-Sleep -Seconds 1 }
    return $false
}
function Invoke-Mysql([string[]]$Margs, [string]$sqlText = '') {
    if ($sqlText) { $sqlText | & $mysql --no-defaults --host=127.0.0.1 --port=13306 --user=root --default-character-set=utf8mb4 @Margs 2>&1 }
    else { & $mysql --no-defaults --host=127.0.0.1 --port=13306 --user=root --default-character-set=utf8mb4 @Margs 2>&1 }
}
function Get-EnvMapProcs {
    Get-Process MapServer -ErrorAction SilentlyContinue | Where-Object { $_.Path -and $_.Path.StartsWith((Resolve-Path $EnvRoot).Path, [System.StringComparison]::OrdinalIgnoreCase) }
}
function Get-LatestMapLog {
    Get-ChildItem $mapDir -Filter '*.log' -ErrorAction SilentlyContinue | Sort-Object LastWriteTime | Select-Object -Last 1
}
function Get-MapLogMercLines([int]$tail = 200) {
    $ll = Get-LatestMapLog
    if (-not $ll) { return @() }
    Get-Content $ll.FullName -Tail $tail -ErrorAction SilentlyContinue | Where-Object { $_ -match 'Mercenary:|GmDev: GM namespace|AdminControl: listening|DB load failed|SQL failed' }
}
function Get-IsolatedMysqlProc {
    $c = Get-NetTCPConnection -State Listen -LocalPort 13306 -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $c) { return $null }
    return Get-Process -Id $c.OwningProcess -ErrorAction SilentlyContinue
}
function Assert-Isolated {
    $root = (Resolve-Path $EnvRoot).Path
    if ($root -ne 'D:\BuildTools\quick8-test-env') { throw "EnvRoot is not the known isolated quick8 env: $root" }
    if (-not (Test-Path $mysql)) { throw "mysql.exe missing: $mysql" }
    if (-not (Test-Path $mapDir)) { throw "isolated map dir missing: $mapDir" }
    $mp = Get-IsolatedMysqlProc
    if ($mp -and $mp.Path -ne 'D:\MySQL\mysql\bin\mysqld.exe') { throw "port 13306 is not the isolated mysqld: $($mp.Path)" }
    foreach ($port in 3300,4200,7200,7201,5400) {
        $listener = Get-NetTCPConnection -State Listen -LocalPort $port -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($listener) {
            $proc = Get-Process -Id $listener.OwningProcess -ErrorAction SilentlyContinue
            if ($proc -and $proc.Path -and -not $proc.Path.StartsWith($root, [System.StringComparison]::OrdinalIgnoreCase)) {
                throw "port $port is owned by non-isolated process $($proc.Path); refusing"
            }
        }
    }
}
function Ensure-EnvRunning {
    if (Test-Port 5400) {
        $mp = Get-EnvMapProcs
        if (-not $mp) { throw "port 5400 is up but no env MapServer process was found; refusing" }
        return
    }
    # QA sometimes stops only the isolated map while proxy/db/agent stay up.  If
    # those are all isolated-env services (Assert-Isolated checked their paths),
    # proceed; Restart-EnvMap will start the map with the new exe.  If none are
    # up, start the whole isolated stack first.
    $coreDown = @(3300,4200,7200,7201 | Where-Object { -not (Test-Port $_) })
    if ($coreDown.Count -gt 0) {
        $coreUp = @(3300,4200,7200,7201 | Where-Object { Test-Port $_ })
        if ($coreUp.Count -gt 0) { throw "partial isolated env: down ports=$($coreDown -join ',') up=$($coreUp -join ','); let QA/lead resolve" }
        Say 'isolated env not running; starting via Start-Quick8TestEnv.ps1'
        & (Join-Path $EnvRoot 'Start-Quick8TestEnv.ps1')
        if (-not (Wait-Port 5400 45)) { throw 'isolated MapServer did not start on 5400' }
    } else {
        Say 'isolated proxy/db/agent are up, map is down; proceeding to install + start map'
    }
}
function Stop-EnvMap {
    $procs = Get-EnvMapProcs
    foreach ($p in $procs) { Say "stopping isolated MapServer pid=$($p.Id)"; Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue }
    for ($i = 0; $i -lt 20; $i++) { if (-not (Test-Port 5400)) { break }; Start-Sleep -Milliseconds 500 }
    Start-Sleep -Milliseconds 800
}
function Start-EnvMap {
    $logOut = Join-Path $logsDir 'MapServer-scholium2.out.log'
    $logErr = Join-Path $logsDir 'MapServer-scholium2.err.log'
    $p = $null
    try {
        $p = Start-Process -FilePath $mapExe -WorkingDirectory $mapDir -RedirectStandardOutput $logOut -RedirectStandardError $logErr -WindowStyle Hidden -PassThru
        Say "started isolated MapServer pid=$($p.Id)"
    } catch {
        # Windows PowerShell 5.1 can throw 'Item has already been added. Key: HTTP_PROXY'
        # when the ambient environment has both HTTP_PROXY/http_proxy.  Fall back
        # to ShellExecute (UseShellExecute=true does not pass an environment
        # dictionary and does not keep the parent's stdout/stderr pipes open, so
        # a redirected wrapper script will not hang waiting for MapServer).
        Say "Start-Process failed under this shell ($_); falling back to ShellExecute"
        $psi = New-Object System.Diagnostics.ProcessStartInfo
        $psi.FileName = $mapExe
        $psi.WorkingDirectory = $mapDir
        $psi.UseShellExecute = $true
        $psi.WindowStyle = [System.Diagnostics.ProcessWindowStyle]::Hidden
        $p = [System.Diagnostics.Process]::Start($psi)
        if ($p) { Say "started isolated MapServer pid=$($p.Id) (ShellExecute fallback)" }
    }
    if (-not (Wait-Port 5400 45)) { throw "isolated MapServer did not listen on 5400; see $mapDir\*.log" }
    if ($p) {
        try {
            $json = Get-Content $pidsFile -Raw | ConvertFrom-Json
            $json.MapServer = $p.Id
            $json | ConvertTo-Json | Set-Content -Path $pidsFile -Encoding UTF8
        } catch { Say "WARN could not update runtime-pids.json: $_" }
        return $p.Id
    }
    return 0
}
function Restart-EnvMap {
    Stop-EnvMap
    $id = Start-EnvMap
    $ok = $false
    for ($i = 0; $i -lt 30; $i++) {
        Start-Sleep -Milliseconds 500
        $lines = Get-MapLogMercLines 150
        if ($lines -match 'Mercenary: enabled=') { $ok = $true; break }
    }
    $lines = Get-MapLogMercLines 200
    Say "--- MapServer health (last relevant log lines) ---"
    $lines | Select-Object -Last 12 | ForEach-Object { Write-Host $_ }
    if (-not $ok) { Say 'WARN: Mercenary init line not seen yet; inspect map log' }
    return $id
}

function Get-VerifiedBaselineExe {
    # task-118: only a file whose SHA256 matches the expected V3 baseline (or the
    # baseline recorded with -BaselineExe when no hash is pinned) is accepted.
    $cands = @()
    if ($BaselineExe) { $cands += $BaselineExe }
    $cands += $baselineExeBackup
    $cands += (Join-Path $EvidenceDir 'baseline\MapServer.exe')
    $cands += 'D:\BuildTools\merc-m1-fix-evidence\baseline\MapServer.exe'
    $cands += 'D:\BuildTools\merc-m1-evidence\baseline\MapServer.exe'
    $cands += 'D:\BuildTools\merc-evidence\baseline\MapServer.exe'
    foreach ($c in ($cands | Where-Object { $_ } | Select-Object -Unique)) {
        if (-not (Test-Path -LiteralPath $c)) { continue }
        $h = Get-Sha256 $c
        if ($ExpectedBaselineHash) {
            if ($h -eq $ExpectedBaselineHash) { return $c }
        } elseif ($BaselineExe -and $c -eq $BaselineExe) {
            return $c
        }
    }
    return ''
}
function Get-VerifiedBaselineIni {
    $cands = @()
    $cands += $baselineIniBackup
    $cands += $mapIni
    $cands += (Join-Path $EvidenceDir 'baseline\MapServer.ini')
    $cands += 'D:\BuildTools\merc-m1-fix-evidence\baseline\MapServer.ini'
    $cands += 'D:\BuildTools\merc-m1-evidence\baseline\MapServer.ini'
    $cands += 'D:\BuildTools\merc-evidence\baseline\MapServer.ini'
    foreach ($c in ($cands | Where-Object { $_ } | Select-Object -Unique)) {
        if (-not (Test-Path -LiteralPath $c)) { continue }
        $h = Get-Sha256 $c
        if ($ExpectedBaselineIniHash) {
            if ($h -eq $ExpectedBaselineIniHash) { return $c }
        } else {
            return $c
        }
    }
    return ''
}

Write-Host "=== task-79 mercenary isolated helper: $Action ==="
Assert-Isolated
$envRootAbs = (Resolve-Path $EnvRoot).Path
$mapDirAbs = (Resolve-Path $mapDir).Path

if ($Action -eq 'status') {
    $hash = if (Test-Path $mapExe) { (Get-FileHash $mapExe -Algorithm SHA256).Hash } else { 'MISSING' }
    Say "MapServer.exe=$hash size=$((Get-Item $mapExe -ErrorAction SilentlyContinue).Length)"
    $bHash = Get-Sha256 $baselineExeBackup
    $bIniHash = Get-Sha256 $baselineIniBackup
    Say "rollback baseline exe=$bHash expected=$ExpectedBaselineHash match=$(if ($ExpectedBaselineHash) { $bHash -eq $ExpectedBaselineHash } else { 'n/a' })"
    Say "rollback baseline ini=$bIniHash expected=$ExpectedBaselineIniHash match=$(if ($ExpectedBaselineIniHash) { $bIniHash -eq $ExpectedBaselineIniHash } else { 'n/a' })"
    Say "legacy pre-merc backup (NOT used for rollback)=$(Test-Path $mapBackup) ($(if (Test-Path $mapBackup) { Get-Sha256 $mapBackup } else { '-' }))"
    if (Test-Path $mapIni) { Say "current MapServer.ini=$(Get-Sha256 $mapIni)" }
    if (Test-Path $lastSetupMeta) { Say "last setup: $((Get-Content -LiteralPath $lastSetupMeta -Encoding UTF8) -join '; ')" }
    Say "mercenary.ini=$((Test-Path $mercIni)) $(if (Test-Path $mercIni) { ($mercIni) } else { '' })"
    if (Test-Path $mercIni) { Get-Content $mercIni -Encoding UTF8 | Select-Object -First 30 | ForEach-Object { Write-Host "  $_" } }
    Say "MapServer pids: $((Get-EnvMapProcs | ForEach-Object { $_.Id }) -join ',')"
    Say "ports: $((3300,4200,7200,7201,5400,13306 | ForEach-Object { "$_=" + (Test-Port $_) }) -join ' ')"
    if (Test-Port 13306) {
        Say 'isolated DBs:'
        Invoke-Mysql @('-N', '-e', 'SHOW DATABASES;') | ForEach-Object { Write-Host "  $_" }
        foreach ($db in @($MercDb)) {
            $t = Invoke-Mysql @('-N', '-e', "SELECT COUNT(*) FROM information_schema.tables WHERE table_schema='$db' AND table_name='mercenary';")
            Say "temp DB $db mercenary_table=$($t -join '')"
        }
    }
    Say '--- last merc/GmDev log lines ---'
    Get-MapLogMercLines 200 | Select-Object -Last 15 | ForEach-Object { Write-Host "  $_" }
    exit 0
}

if (-not (Test-Path $mapExe)) { throw "isolated MapServer.exe missing: $mapExe" }
if (-not (Test-Path $MercExe)) { throw "new MapServer exe missing: $MercExe (run build)" }
if ($MercDb -notmatch '^merc_[A-Za-z0-9_]+$') { throw "MercDb must match ^merc_[A-Za-z0-9_]+$ (got '$MercDb')" }

if ($Action -eq 'setup') {
    $newHash = (Get-FileHash $MercExe -Algorithm SHA256).Hash
    Say "new Merc MapServer: $MercExe size=$((Get-Item $MercExe).Length) sha256=$newHash"
    if ($ExpectedHash -and $newHash -ne $ExpectedHash -and -not $AllowOtherHash) { throw "new MapServer hash differs from expected $ExpectedHash (use -AllowOtherHash if intentional)" }
    $schema = Join-Path $SqlDir 'mercenary-schema.sql'
    if (-not (Test-Path $schema)) { throw "schema missing: $schema" }
    Ensure-EnvRunning
    New-Item -ItemType Directory -Force -Path $EvidenceDir, $backupDir, $baselineDir | Out-Null
    # task-118: capture/verify the V3-line baseline.  NEVER use the stale C4D1
    # MapServer.pre-merc-20261225.exe (older than V3) as the rollback target.
    $baselineSrc = Get-VerifiedBaselineExe
    if (-not $baselineSrc -and $ExpectedBaselineHash -and ((Get-Sha256 $mapExe) -eq $ExpectedBaselineHash)) { $baselineSrc = $mapExe }
    if (-not $baselineSrc) {
        throw "no verified V3 baseline MapServer.exe found (expected $ExpectedBaselineHash); current quick8 exe=$(Get-Sha256 $mapExe). Pass -BaselineExe <known baseline> (or restore the baseline first). Refusing to back up a mercenary candidate as rollback baseline."
    }
    if ($baselineSrc -ne $baselineExeBackup) { Copy-Item -LiteralPath $baselineSrc -Destination $baselineExeBackup -Force }
    $oldHash = Get-Sha256 $baselineExeBackup
    if ($ExpectedBaselineHash -and $oldHash -ne $ExpectedBaselineHash) { throw "baseline exe copy hash mismatch: $oldHash" }
    Say "rollback baseline exe sha256=$oldHash (source=$baselineSrc)"
    $baselineIniSrc = Get-VerifiedBaselineIni
    if (-not $baselineIniSrc) {
        throw "no verified V3 baseline MapServer.ini found (expected $ExpectedBaselineIniHash); current=$(Get-Sha256 $mapIni). Restore the baseline INI first."
    }
    if ($baselineIniSrc -ne $baselineIniBackup) { Copy-Item -LiteralPath $baselineIniSrc -Destination $baselineIniBackup -Force }
    $oldIniHash = Get-Sha256 $baselineIniBackup
    Say "rollback baseline ini sha256=$oldIniHash (source=$baselineIniSrc)"
    $mercIniBefore = if (Test-Path -LiteralPath $mercIni) { 'present' } else { 'none' }
    # Keep an evidence copy of the verified baseline; later runs accept it too.
    $evBaseline = Join-Path $EvidenceDir 'baseline'
    New-Item -ItemType Directory -Force -Path $evBaseline | Out-Null
    Copy-Item -LiteralPath $baselineExeBackup -Destination (Join-Path $evBaseline 'MapServer.exe') -Force
    Copy-Item -LiteralPath $baselineIniBackup -Destination (Join-Path $evBaseline 'MapServer.ini') -Force
    @(
        "time=$(Get-Date -Format o)",
        "env=$envRootAbs",
        "baseline_exe_sha256=$oldHash",
        "baseline_ini_sha256=$oldIniHash",
        "baseline_exe_source=$baselineSrc",
        "baseline_ini_source=$baselineIniSrc",
        "expected_baseline_exe=$ExpectedBaselineHash",
        "expected_baseline_ini=$ExpectedBaselineIniHash",
        "mercenary_ini_before=$mercIniBefore"
    ) | Set-Content -LiteralPath $baselineMeta -Encoding UTF8
    Copy-Item -LiteralPath $baselineMeta -Destination (Join-Path $evBaseline 'baseline-meta.txt') -Force
    Copy-Item $pidsFile (Join-Path $backupDir 'runtime-pids.pre-merc.json') -Force -ErrorAction SilentlyContinue
    # temp DB on 13306 only
    Say "creating isolated temp DB $MercDb on 13306 (existing dragonraja is NOT modified)"
    Invoke-Mysql @('-e', "CREATE DATABASE IF NOT EXISTS ``$MercDb`` CHARACTER SET utf8mb4 COLLATE utf8mb4_general_ci;") | Out-Null
    $sqlText = Get-Content $schema -Raw -Encoding UTF8
    $out = Invoke-Mysql @($MercDb) $sqlText
    if ($out) { $out | ForEach-Object { Write-Host "  $_" } }
    foreach ($u in @("'drgame'@'127.0.0.1'", "'drgame'@'localhost'")) {
        Invoke-Mysql @('-e', "GRANT ALL PRIVILEGES ON ``$MercDb``.* TO $u;") | Out-Null
    }
    Invoke-Mysql @('-e', 'FLUSH PRIVILEGES;') | Out-Null
    $t = Invoke-Mysql @('-N', '-e', "SELECT COUNT(*) FROM information_schema.tables WHERE table_schema='$MercDb' AND table_name='mercenary';")
    if (($t -join '') -ne '1') { throw "schema create failed in $MercDb (table count=$t)" }
    Say "schema OK in $MercDb"
    # mercenary.ini -> GameServerDataPath = server\resources
    New-Item -ItemType Directory -Force -Path $iniDir | Out-Null
    $iniText = @(
        '[mercenary]',
        'Enabled=1',
        'AutoMigrate=0',
        "DbName=$MercDb",
        'ExpPercent=25',
        'MaxLevel=100',
        'FollowGapTiles=4',
        'AggroRangeTiles=10',
        'BarNpcNo=76',
        'HospitalNpcNo=79',
        'InteractRangeTiles=8',
        'ReviveCost=0',
        'MaxPerMap=64',
        'AttackIntervalMs=1800'
    ) -join "`r`n"
    Set-Content -LiteralPath $mercIni -Value ($iniText + "`r`n") -Encoding ASCII
    Say "wrote $mercIni (DbName=$MercDb)"
    Copy-Item $mercIni (Join-Path $backupDir 'mercenary.ini.applied') -Force
    # Stop the isolated map BEFORE replacing its exe (Windows locks running exe).
    Stop-EnvMap
    # install new exe (backup preserved) and restart ONLY isolated MapServer
    Copy-Item $MercExe $mapExe -Force
    $installedHash = (Get-FileHash $mapExe -Algorithm SHA256).Hash
    if ($installedHash -ne $newHash) { throw "installed exe hash mismatch: $installedHash" }
    Say "installed new isolated MapServer.exe sha256=$installedHash"
    $mapPid = Restart-EnvMap
    $meta = @(
        "time=$(Get-Date -Format o)",
        "action=setup",
        "env=$envRootAbs",
        "merc_exe=$MercExe",
        "installed_sha256=$installedHash",
        "baseline_exe=$baselineExeBackup sha256=$oldHash",
        "baseline_ini=$baselineIniBackup sha256=$oldIniHash",
        "mercenary_ini_before=$mercIniBefore",
        "temp_db=$MercDb",
        "schema=$schema",
        "ini=$mercIni",
        "map_pid=$mapPid",
        "admin_port=15400",
        "audit=$auditDir\merc-audit-scholium2.jsonl"
    )
    $meta | Set-Content (Join-Path $EvidenceDir 'setup-meta.txt') -Encoding UTF8
    @(
        "time=$(Get-Date -Format o)",
        "temp_db=$MercDb",
        "evidence_dir=$EvidenceDir",
        "installed_sha256=$installedHash",
        "baseline_exe_sha256=$oldHash",
        "baseline_ini_sha256=$oldIniHash",
        "mercenary_ini_before=$mercIniBefore"
    ) | Set-Content -LiteralPath $lastSetupMeta -Encoding UTF8
    Get-MapLogMercLines 200 | Select-Object -Last 20 | Set-Content (Join-Path $EvidenceDir 'setup-map-log-tail.txt') -Encoding UTF8
    Say 'SETUP_OK'
    exit 0
}

if ($Action -eq 'rollback') {
    New-Item -ItemType Directory -Force -Path $EvidenceDir, $backupDir | Out-Null
    Get-MapLogMercLines 200 | Select-Object -Last 40 | Set-Content (Join-Path $EvidenceDir 'rollback-map-log-before.txt') -Encoding UTF8
    # task-118: restore ONLY the verified V3 baseline.  The legacy
    # MapServer.pre-merc-20261225.exe is C4D1 (older than V3) and is ignored.
    $baselineSrc = Get-VerifiedBaselineExe
    if (-not $baselineSrc) {
        throw "verified V3 baseline MapServer.exe missing (expected $ExpectedBaselineHash); refusing to restore the stale C4D1 pre-merc backup. Pass -BaselineExe <known V3 baseline>."
    }
    if ($baselineSrc -ne $baselineExeBackup) { Copy-Item -LiteralPath $baselineSrc -Destination $baselineExeBackup -Force }
    $baselineHash = Get-Sha256 $baselineExeBackup
    if ($ExpectedBaselineHash -and $baselineHash -ne $ExpectedBaselineHash) { throw "baseline exe hash mismatch: $baselineHash" }
    $baselineIniSrc = Get-VerifiedBaselineIni
    if (-not $baselineIniSrc) { throw "verified V3 baseline MapServer.ini missing (expected $ExpectedBaselineIniHash); refusing to leave an unverified INI." }
    if ($baselineIniSrc -ne $baselineIniBackup) { Copy-Item -LiteralPath $baselineIniSrc -Destination $baselineIniBackup -Force }
    $baselineIniHash = Get-Sha256 $baselineIniBackup
    if ($ExpectedBaselineIniHash -and $baselineIniHash -ne $ExpectedBaselineIniHash) { throw "baseline ini hash mismatch: $baselineIniHash" }
    $setupMeta = Read-Meta $lastSetupMeta
    $dbList = @()
    if ($setupMeta['temp_db'] -and ($setupMeta['temp_db'] -match '^merc_[A-Za-z0-9_]+$')) { $dbList += $setupMeta['temp_db'] }
    if ($dbList -notcontains $MercDb) { $dbList += $MercDb }
    Stop-EnvMap
    Copy-Item -LiteralPath $baselineExeBackup -Destination $mapExe -Force
    $restoredHash = Get-Sha256 $mapExe
    if ($ExpectedBaselineHash -and $restoredHash -ne $ExpectedBaselineHash) { throw "restored exe hash mismatch: $restoredHash" }
    Say "restored V3 baseline MapServer.exe sha256=$restoredHash"
    Copy-Item -LiteralPath $baselineIniBackup -Destination $mapIni -Force
    $restoredIniHash = Get-Sha256 $mapIni
    if ($ExpectedBaselineIniHash -and $restoredIniHash -ne $ExpectedBaselineIniHash) { throw "restored MapServer.ini hash mismatch: $restoredIniHash" }
    Say "restored V3 baseline MapServer.ini sha256=$restoredIniHash"
    # V3 baseline has no mercenary.ini: always remove the mercenary config on
    # rollback (keep a copy for evidence), never restore a stale pre-merc one.
    if (Test-Path -LiteralPath $mercIni) {
        $kept = Join-Path $EvidenceDir ('mercenary.ini.removed-' + (Get-Date -Format 'yyyyMMdd-HHmmss') + '.txt')
        Copy-Item -LiteralPath $mercIni -Destination $kept -Force
        Remove-Item -LiteralPath $mercIni -Force
        Say "removed mercenary.ini (copy kept at $kept; V3 baseline has no mercenary.ini)"
    } else { Say 'mercenary.ini already absent (matches V3 baseline)' }
    if (-not $KeepDb) {
        if (Test-Port 13306) {
            foreach ($db in $dbList) {
                Invoke-Mysql @('-e', "DROP DATABASE IF EXISTS ``$db``;") | Out-Null
                Say "dropped temp DB $db (dragonraja untouched)"
            }
        } else { Say 'WARN 13306 not listening; temp DB not dropped' }
    }
    $mapPid = Start-EnvMap
    Start-Sleep -Seconds 3
    $mercLines = @(Get-MapLogMercLines 80 | Where-Object { $_ -match 'Mercenary: enabled=' })
    $meta = @(
        "time=$(Get-Date -Format o)",
        "action=rollback",
        "exe_sha256=$restoredHash",
        "ini_sha256=$restoredIniHash",
        "mercenary_ini_present=$((Test-Path $mercIni))",
        "temp_db_dropped=$(-not $KeepDb)",
        "temp_dbs=$($dbList -join ',')",
        "map_pid=$mapPid",
        "merc_init_lines_after_restore=$($mercLines.Count)"
    )
    $meta | Set-Content (Join-Path $EvidenceDir 'rollback-meta.txt') -Encoding UTF8
    Say "ROLLBACK_OK exe=$restoredHash ini=$restoredIniHash mercenary_ini=$((Test-Path $mercIni)) merc_lines=$($mercLines.Count) map_pid=$mapPid"
    exit 0
}
