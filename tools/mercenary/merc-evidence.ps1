#requires -Version 5.1
<#
task-79 mercenary first slice -- reproducible evidence capture.
Read-only against the isolated env/DB; writes only under -EvidenceDir.

  # while GM client (test01/Rei) is showing the mercenary in the world
  .\merc-evidence.ps1 -Action snapshot -Name hire
  .\merc-evidence.ps1 -Action snapshot -Name combat -GmPid 12345
  .\merc-evidence.ps1 -Action collect -Name run1

Snapshots save:
  <EvidenceDir>\shots\merc-<name>-gm.png (+ observer if running)
  <EvidenceDir>\snap-<name>-<ts>.txt : process/exe/ports + DB rows + audit tail + map log merc lines
  copies of merc-audit, map log tail, DB dump into <EvidenceDir>\snap-<name>-<ts>\
#>
param(
    [ValidateSet('snapshot','collect','db')]
    [string]$Action = 'snapshot',
    [string]$Name = 'snap',
    [int]$GmPid = 0,
    [string]$EnvRoot = 'D:\BuildTools\quick8-test-env',
    [string]$DbName = 'merc_tmp_20261225',
    [string]$EvidenceDir = 'D:\BuildTools\merc-evidence'
)
$ErrorActionPreference = 'Continue'
$mysql = 'D:\MySQL\mysql\bin\mysql.exe'
$mapDir = Join-Path $EnvRoot 'server\runtime\maps\scholium2'
$auditDir = Join-Path $EnvRoot 'audit-m22'
$auditFile = Join-Path $auditDir 'merc-audit-scholium2.jsonl'
$gmAuditFile = Join-Path $auditDir 'gm-server-audit-scholium2.jsonl'
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$shotsDir = Join-Path $EvidenceDir 'shots'
New-Item -ItemType Directory -Force -Path $EvidenceDir, $shotsDir | Out-Null

Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices;
public class MercShotWin {
 [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
 [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32.dll")] public static extern bool GetWindowTextW(IntPtr h, System.Text.StringBuilder s, int n);
 public struct RECT { public int L,T,R,B; } public struct POINT { public int X,Y; }
 public static int[] Origin(IntPtr h) { var p = new POINT(); ClientToScreen(h, ref p); return new int[] { p.X, p.Y }; }
}
'@

function Say([string]$s) { Write-Host "[merc-evidence] $s" }
function Invoke-Mysql([string[]]$a, [string]$sql = '') {
    if ($sql) { $sql | & $mysql --no-defaults --host=127.0.0.1 --port=13306 --user=root --default-character-set=utf8mb4 @a 2>&1 }
    else { & $mysql --no-defaults --host=127.0.0.1 --port=13306 --user=root --default-character-set=utf8mb4 @a 2>&1 }
}
function Get-LatestMapLog { Get-ChildItem $mapDir -Filter '*.log' -ErrorAction SilentlyContinue | Sort-Object LastWriteTime | Select-Object -Last 1 }

if ($Action -eq 'db') {
    Invoke-Mysql @('-t', $DbName, '-e', 'SELECT owner_name,merc_class,name,level,exp,state,mode,hp,updated_at FROM mercenary ORDER BY owner_name;') | ForEach-Object { Write-Host $_ }
    exit 0
}
if ($Action -eq 'collect') {
    $dst = Join-Path $EvidenceDir ("collect-" + $Name + "-" + $stamp)
    New-Item -ItemType Directory -Force -Path $dst | Out-Null
    if (Test-Path $auditFile) { Copy-Item $auditFile (Join-Path $dst 'merc-audit-scholium2.jsonl') -Force }
    if (Test-Path $gmAuditFile) { Copy-Item $gmAuditFile (Join-Path $dst 'gm-server-audit-scholium2.jsonl') -Force }
    $ll = Get-LatestMapLog
    if ($ll) { Copy-Item $ll.FullName (Join-Path $dst ("map-" + $ll.Name)) -Force }
    $mapIni = Join-Path $mapDir 'MapServer.ini'
    if (Test-Path $mapIni) { Copy-Item $mapIni (Join-Path $dst 'MapServer.ini') -Force }
    $mercIni = Join-Path $EnvRoot 'server\resources\mercenary.ini'
    if (Test-Path $mercIni) { Copy-Item $mercIni (Join-Path $dst 'mercenary.ini') -Force }
    if (Test-Path (Join-Path $EvidenceDir 'admin-calls.log')) { Copy-Item (Join-Path $EvidenceDir 'admin-calls.log') (Join-Path $dst 'admin-calls.log') -Force }
    if (Test-Path (Join-Path $EvidenceDir 'shots')) { Get-ChildItem (Join-Path $EvidenceDir 'shots') -Filter '*.png' | Copy-Item -Destination (Join-Path $dst 'shots') -Force -ErrorAction SilentlyContinue }
    $dbRows = Invoke-Mysql @('-t', $DbName, '-e', 'SELECT * FROM mercenary ORDER BY owner_name;')
    $dbRows | Set-Content (Join-Path $dst 'db-mercenary.txt') -Encoding UTF8
    $mapLines = if ($ll) { Get-Content $ll.FullName -Tail 400 -ErrorAction SilentlyContinue | Where-Object { $_ -match 'Mercenary:|GmDev: GM namespace|AdminControl: listening|DB load failed|SQL failed' } } else { @() }
    $mapLines | Set-Content (Join-Path $dst 'map-merc-lines.txt') -Encoding UTF8
    Say "evidence collected -> $dst"
    exit 0
}

# snapshot
$summary = New-Object System.Collections.Generic.List[string]
function Add-Line([string]$s) { $summary.Add($s); Write-Host "[merc-evidence] $s" }
Add-Line "time=$(Get-Date -Format o) name=$Name"
$mp = Get-Process MapServer -ErrorAction SilentlyContinue | Where-Object { $_.Path -and $_.Path.StartsWith((Resolve-Path $EnvRoot).Path, [System.StringComparison]::OrdinalIgnoreCase) }
Add-Line "map_pids=$(($mp | ForEach-Object { $_.Id }) -join ',') exe_sha256=$(if ($mp) { (Get-FileHash $mp[0].Path -Algorithm SHA256).Hash } else { '-' })"
$ports = 3300,4200,7200,7201,5400,13306 | ForEach-Object {
    $c = New-Object Net.Sockets.TcpClient; $open = $false; try { $c.Connect('127.0.0.1', $_); $open = $true; $c.Close() } catch {}; "$_=$open"
}
Add-Line "ports=$($ports -join ' ')"

# DB rows
$dbRows = Invoke-Mysql @('-t', $DbName, '-e', 'SELECT owner_name,merc_class,name,level,exp,state,mode,hp,updated_at FROM mercenary ORDER BY owner_name;')
Add-Line '--- DB rows ---'
$dbRows | ForEach-Object { Add-Line $_ }

# audit
if (Test-Path $auditFile) {
    $al = Get-Content $auditFile -Tail 60 -Encoding UTF8
    Add-Line "merc_audit_lines=$((Get-Content $auditFile -Encoding UTF8 | Measure-Object -Line).Lines) path=$auditFile"
    Add-Line '--- merc audit tail ---'
    $al | ForEach-Object { Add-Line $_ }
    Copy-Item $auditFile (Join-Path $EvidenceDir ("merc-audit-$stamp.jsonl")) -Force
} else { Add-Line "merc_audit=MISSING $auditFile" }
if (Test-Path $gmAuditFile) {
    $gl = Get-Content $gmAuditFile -Tail 30 -Encoding UTF8 | Where-Object { $_ -match '"op":"MERC"|MERC_' }
    Add-Line '--- gm audit MERC tail ---'
    $gl | ForEach-Object { Add-Line $_ }
}
$ll = Get-LatestMapLog
if ($ll) {
    $ml = Get-Content $ll.FullName -Tail 500 -ErrorAction SilentlyContinue | Where-Object { $_ -match 'Mercenary:|GmDev: GM namespace|AdminControl: listening|DB load failed|SQL failed' }
    Add-Line "map_log=$($ll.FullName)"
    Add-Line '--- map merc lines tail ---'
    $ml | ForEach-Object { Add-Line $_ }
    Copy-Item $ll.FullName (Join-Path $EvidenceDir ("map-$stamp.log")) -Force
}

# screenshots (GM client + observer if running)
$gmCandidates = Get-Process dragonraja-gm -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowHandle -ne 0 -and $_.Path -notlike 'D:\DragonRajaGM\gm-client\*' }
if ($GmPid -gt 0) { $gm = Get-Process -Id $GmPid -ErrorAction SilentlyContinue } else { $gm = $gmCandidates | Sort-Object StartTime -Descending | Select-Object -First 1 }
if ($gm) {
    $h = [IntPtr]$gm.MainWindowHandle
    try {
        $o = [MercShotWin]::Origin($h)
        $b = [System.Drawing.Bitmap]::new(1280, 720)
        $g = [System.Drawing.Graphics]::FromImage($b)
        $g.CopyFromScreen($o[0], $o[1], 0, 0, [System.Drawing.Size]::new(1280, 720))
        $g.Dispose()
        $p = Join-Path $shotsDir ("merc-$Name-gm.png")
        $b.Save($p, [System.Drawing.Imaging.ImageFormat]::Png); $b.Dispose()
        Add-Line "gm_screenshot=$p pid=$($gm.Id) origin=$($o[0]),$($o[1])"
    } catch { Add-Line "gm_screenshot_error=$_" }
} else { Add-Line 'gm_process=not found (pass -GmPid or log in the QA GM client first)' }
$obs = Get-Process dragonraja-observer -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowHandle -ne 0 } | Sort-Object StartTime -Descending | Select-Object -First 1
if ($obs) {
    $h = [IntPtr]$obs.MainWindowHandle
    try {
        $o = [MercShotWin]::Origin($h)
        $b = [System.Drawing.Bitmap]::new(1280, 720); $g = [System.Drawing.Graphics]::FromImage($b)
        $g.CopyFromScreen($o[0], $o[1], 0, 0, [System.Drawing.Size]::new(1280, 720)); $g.Dispose()
        $p = Join-Path $shotsDir ("merc-$Name-observer.png")
        $b.Save($p, [System.Drawing.Imaging.ImageFormat]::Png); $b.Dispose()
        Add-Line "observer_screenshot=$p pid=$($obs.Id)"
    } catch { Add-Line "observer_screenshot_error=$_" }
}

$out = Join-Path $EvidenceDir ("snap-$Name-$stamp.txt")
$summary | Set-Content -LiteralPath $out -Encoding UTF8
$summary | Set-Content -LiteralPath (Join-Path $EvidenceDir ("snap-$Name-latest.txt")) -Encoding UTF8
Say "snapshot -> $out"
