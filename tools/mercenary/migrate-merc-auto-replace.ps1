#requires -Version 5.1
<#
task-129 AUTO-REPLACE -- backup + apply + verify the multi-class mercenary migration.

SAFETY
  * Refuses to write any DB on a port other than the isolated 13306 unless
    -AllowNonIsolatedDb is passed explicitly.  NEVER run against the shared DB
    from this task; shared deployment is a separate lead/ops step.
  * Always takes a full mysqldump of `mercenary` BEFORE any DDL/DML:
      <EvidenceDir>\migrate-<timestamp>\mercenary-pre-<action>.sql
  * Actions:
      backup   : dump only + verify row count/sums
      migrate  : dump -> sql/mercenary-schema.sql -> verify PK/unique/rows
      rollback : dump -> sql/mercenary-rollback-auto-replace.sql -> verify legacy PK
  * Migration/rollback SQL is idempotent; the dump is the full-fidelity restore.
  * After migration the legacy rows are preserved byte-for-byte (level/exp/eq/
    hp/owner/state); verify compares COUNT + SUM(level/exp/eq*/state).

USAGE (isolated temp DB first; adapt -Port/-User/-Password for the real target):
  powershell -NoProfile -ExecutionPolicy Bypass -File tools\mercenary\migrate-merc-auto-replace.ps1 `
      -Action migrate -DbName merc_tmp_auto_replace_20261226
  # rollback:
  powershell ... -Action rollback -DbName merc_tmp_auto_replace_20261226
#>
param(
    [Parameter(Mandatory = $true)][string]$DbName,
    [ValidateSet('backup', 'migrate', 'rollback')][string]$Action = 'migrate',
    [string]$Server = '127.0.0.1',
    [int]$Port = 13306,
    [string]$User = 'root',
    [string]$Password = '',
    [string]$EvidenceDir = 'D:\BuildTools\merc-auto-replace-evidence',
    [switch]$AllowNonIsolatedDb
)
$ErrorActionPreference = 'Continue'
$mysql = 'D:\MySQL\mysql\bin\mysql.exe'
$mysqldump = 'D:\MySQL\mysql\bin\mysqldump.exe'
if (-not (Test-Path $mysql)) { throw "mysql client missing: $mysql" }
if (-not (Test-Path $mysqldump)) { throw "mysqldump missing: $mysqldump" }
if ($DbName -notmatch '^[A-Za-z0-9_]+$') { throw "DbName must be [A-Za-z0-9_]+" }
if ($Port -ne 13306 -and -not $AllowNonIsolatedDb) {
    throw "refusing non-isolated port $Port without -AllowNonIsolatedDb (shared DB is NOT for this task)"
}
$sqlDir = Join-Path $PSScriptRoot '..\..\服务端\Mapserver\sql'
$schema = Join-Path $sqlDir 'mercenary-schema.sql'
$rollbackSql = Join-Path $sqlDir 'mercenary-rollback-auto-replace.sql'
foreach ($f in @($schema, $rollbackSql)) { if (-not (Test-Path $f)) { throw "SQL missing: $f" } }
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$runDir = Join-Path $EvidenceDir ("migrate-$stamp")
New-Item -ItemType Directory -Force -Path $runDir | Out-Null
$log = Join-Path $runDir 'run.log'
function Say([string]$s) { Write-Host "[merc-migrate] $s"; Add-Content -LiteralPath $log -Encoding UTF8 -Value ("$(Get-Date -Format o) $s") }
$pwArgs = @(); if ($Password) { $pwArgs = @("--password=$Password") }
$conn = @('--no-defaults', "--host=$Server", "--port=$Port", "--user=$User", '--default-character-set=utf8mb4') + $pwArgs

function Invoke-MySql {
    param([string]$Sql = '', [string]$SqlFile = '', [switch]$AllowErr)
    if ($SqlFile) { $out = [IO.File]::ReadAllText($SqlFile, [Text.Encoding]::UTF8) | & $mysql @conn -N $DbName 2>&1 }
    else { $out = $Sql | & $mysql @conn -N $DbName 2>&1 }
    $code = $LASTEXITCODE
    if (-not $AllowErr -and $code -ne 0) { throw "mysql failed exit=$code : $($out -join ' | ')" }
    return [pscustomobject]@{ Code = $code; Lines = @($out | ForEach-Object { "$_" }) }
}
function Scalar([string]$sql) { return ((Invoke-MySql -Sql $sql).Lines -join "`n").Trim() }
function Get-TableStats {
    $v = Scalar "SELECT CONCAT(COUNT(*),'|',IFNULL(SUM(level),0),'|',IFNULL(SUM(exp),0),'|',IFNULL(SUM(eq1+eq2+eq3+eq4+eq5+eq6+eq7+eq8),0),'|',IFNULL(SUM(state),0)) FROM mercenary;"
    return $v
}

Say "action=$Action db=$DbName server=${Server}:${Port} user=$User runDir=$runDir"
$before = Get-TableStats
Say "before stats(count|sum_level|sum_exp|sum_eq|sum_state)=$before"
$backup = Join-Path $runDir ("mercenary-pre-$Action.sql")
& $mysqldump @conn --single-transaction --databases $DbName --tables mercenary --result-file=$backup 2>&1 | ForEach-Object { Say "mysqldump: $_" }
if ($LASTEXITCODE -ne 0 -or -not (Test-Path $backup)) { throw "mysqldump failed exit=$LASTEXITCODE (no DDL/DML was executed)" }
$bkHash = (Get-FileHash -LiteralPath $backup -Algorithm SHA256).Hash
$bkSize = (Get-Item -LiteralPath $backup).Length
Say "backup=$backup bytes=$bkSize sha256=$bkHash"
if ($Action -eq 'backup') {
    Say "BACKUP_ONLY_OK stats=$before backup=$backup"
    exit 0
}
$sqlFile = if ($Action -eq 'migrate') { $schema } else { $rollbackSql }
Say "applying $sqlFile"
$r = Invoke-MySql -SqlFile $sqlFile
$r.Lines | ForEach-Object { if ($_ -match '\S') { Say "  sql: $_" } }
if ($r.Code -ne 0) { throw "SQL apply failed exit=$($r.Code); backup kept at $backup" }
$after = Get-TableStats
Say "after stats=$after"
if ($Action -eq 'migrate') {
    $pkc = Scalar "SELECT COUNT(*) FROM information_schema.STATISTICS WHERE TABLE_SCHEMA=DATABASE() AND TABLE_NAME='mercenary' AND INDEX_NAME='PRIMARY' AND COLUMN_NAME='merc_class';"
    $ukc = Scalar "SELECT COUNT(*) FROM information_schema.STATISTICS WHERE TABLE_SCHEMA=DATABASE() AND TABLE_NAME='mercenary' AND INDEX_NAME='uniq_merc_active_owner' AND NON_UNIQUE=0;"
    if ($pkc -ne '1') { throw "verify failed: PK is not (owner_name, merc_class)" }
    if ([int]$ukc -lt 1) { throw "verify failed: unique active_owner key missing" }
    if ($after -ne $before) { throw "verify failed: row stats changed by migration ($before -> $after); restore $backup" }
    Say "MIGRATE_OK stats_unchanged=1 pk=composite unique_active=1 backup=$backup"
}
else {
    $pkc = Scalar "SELECT COUNT(*) FROM information_schema.STATISTICS WHERE TABLE_SCHEMA=DATABASE() AND TABLE_NAME='mercenary' AND INDEX_NAME='PRIMARY' AND COLUMN_NAME='merc_class';"
    $colc = Scalar "SELECT COUNT(*) FROM information_schema.COLUMNS WHERE TABLE_SCHEMA=DATABASE() AND TABLE_NAME='mercenary' AND COLUMN_NAME='active_owner';"
    if ($pkc -ne '0' -or $colc -ne '0') { throw "verify failed: legacy schema was not restored (pkHasClass=$pkc activeOwnerCol=$colc)" }
    $bkrows = Scalar "SELECT COUNT(*) FROM mercenary_pre_rollback;"
    Say "ROLLBACK_OK legacy_pk=1 active_owner_removed=1 snapshot_rows=$bkrows backup=$backup"
}
$meta = [ordered]@{
    time = (Get-Date).ToUniversalTime().ToString('yyyy-MM-ddTHH:mm:ssZ')
    action = $Action
    db = $DbName
    server = $Server; port = $Port; user = $User
    beforeStats = $before; afterStats = $after
    backup = $backup; backupBytes = $bkSize; backupSha256 = $bkHash
}
$meta | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $runDir 'result.json') -Encoding UTF8
