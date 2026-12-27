#requires -Version 5.1
<#
task-129 AUTO-REPLACE -- offline SQL verification on the ISOLATED MySQL (127.0.0.1:13306).
NEVER touches the shared DB / shared server / quick8's live temp DB:
it only creates a fresh database named merc_tmp_auto_replace_<timestamp> (or the
explicit -DbName, which must start with merc_tmp_auto_replace_) and drops it at
the end unless -KeepDb is passed.

Covers:
  1. legacy one-row-per-owner table + existing archived/active rows -> schema.sql
     upgrades in place, rows byte-for-byte preserved (level/exp/eq/hp/owner).
  2. schema.sql is idempotent (second run OK, rows unchanged).
  3. active_owner generated column + unique key rejects a second active row.
  4. archive-old + activate-target transaction: forced failure on target write
     rolls back the archive UPDATE too (old mercenary stays active & complete).
  5. rollback SQL restores legacy PK, keeps one row per owner, snapshots all rows
     into mercenary_pre_rollback; repeated rollback is safe.
  6. schema.sql can re-upgrade the rolled-back DB (idempotent both ways).
#>
param(
    [string]$DbName = '',
    [switch]$KeepDb,
    [string]$EvidenceDir = 'D:\BuildTools\merc-auto-replace-evidence'
)
# Continue (not Stop): Windows PowerShell 5.1 turns native stderr into a
# terminating NativeCommandError when redirected, even for intentional
# negative tests (duplicate active row / forced trigger failure) where we
# inspect $LASTEXITCODE ourselves.  Failures still throw explicitly below.
$ErrorActionPreference = 'Continue'
$mysql = 'D:\MySQL\mysql\bin\mysql.exe'
$here = $PSScriptRoot
$sqlDir = Join-Path $here '..\..\服务端\Mapserver\sql'
$schema = Join-Path $sqlDir 'mercenary-schema.sql'
$rollback = Join-Path $sqlDir 'mercenary-rollback-auto-replace.sql'
if (-not (Test-Path $schema)) { throw "schema missing: $schema" }
if (-not (Test-Path $rollback)) { throw "rollback missing: $rollback" }
New-Item -ItemType Directory -Force -Path $EvidenceDir | Out-Null
$log = Join-Path $EvidenceDir 'sql-test.log'
if (Test-Path $log) { Remove-Item $log -Force }
function Say([string]$s) { Write-Host "[sql-test] $s"; Add-Content -LiteralPath $log -Encoding UTF8 -Value $s }
$script:pass = 0; $script:fail = 0
function Check([string]$name, [bool]$cond, [string]$detail = '') {
    if ($cond) { $script:pass++; Say "PASS $name $detail" }
    else { $script:fail++; Say "FAIL $name $detail" }
}
function Invoke-Mysql {
    param([string]$Sql = '', [string]$SqlFile = '', [switch]$AllowErr)
    # Pipe SQL through stdin (no `source`): the mysql client's -e/source path
    # handling mangles non-ASCII worktree paths on this Windows setup.
    if ($SqlFile) { $out = [IO.File]::ReadAllText($SqlFile, [Text.Encoding]::UTF8) | & $mysql --no-defaults --host=127.0.0.1 --port=13306 --user=root --default-character-set=utf8mb4 -N $DbName 2>&1 }
    else { $out = $Sql | & $mysql --no-defaults --host=127.0.0.1 --port=13306 --user=root --default-character-set=utf8mb4 -N $DbName 2>&1 }
    $code = $LASTEXITCODE
    if (-not $AllowErr -and $code -ne 0) { throw "mysql failed exit=$code sql=$Sql file=$SqlFile output=$($out -join ' | ')" }
    return [pscustomobject]@{ Code = $code; Lines = @($out | ForEach-Object { "$_" }) }
}
function Scalar([string]$sql) { return ((Invoke-Mysql -Sql $sql).Lines -join "`n").Trim() }

if (-not $DbName) { $DbName = 'merc_tmp_auto_replace_' + (Get-Date -Format 'yyyyMMdd_HHmmss') }
if ($DbName -notmatch '^merc_tmp_auto_replace_[A-Za-z0-9_]+$') { throw "refusing non-test DB name '$DbName' (must match ^merc_tmp_auto_replace_[A-Za-z0-9_]+$)" }
Say "db=$DbName mysql=127.0.0.1:13306 (isolated) schema=$schema"
& $mysql --no-defaults --host=127.0.0.1 --port=13306 --user=root -e "DROP DATABASE IF EXISTS ``$DbName``; CREATE DATABASE ``$DbName`` CHARACTER SET utf8mb4 COLLATE utf8mb4_general_ci;" 2>&1 | Out-Null
if ($LASTEXITCODE -ne 0) { throw 'create temp DB failed' }

try {
    # ---------- 1. legacy schema + legacy data ----------
    Invoke-Mysql -Sql @"
CREATE TABLE mercenary (
  owner_name VARCHAR(32) NOT NULL PRIMARY KEY,
  owner_char_id INT NOT NULL DEFAULT 0,
  merc_class TINYINT UNSIGNED NOT NULL DEFAULT 1,
  name VARCHAR(32) NOT NULL DEFAULT '',
  level INT NOT NULL DEFAULT 1,
  exp BIGINT NOT NULL DEFAULT 0,
  state TINYINT NOT NULL DEFAULT 0,
  mode TINYINT NOT NULL DEFAULT 3, -- task-168: mirrors sql/mercenary-schema.sql fresh-table default
  hp INT NOT NULL DEFAULT 0,
  eq1 INT NOT NULL DEFAULT 0, eq2 INT NOT NULL DEFAULT 0, eq3 INT NOT NULL DEFAULT 0, eq4 INT NOT NULL DEFAULT 0,
  eq5 INT NOT NULL DEFAULT 0, eq6 INT NOT NULL DEFAULT 0, eq7 INT NOT NULL DEFAULT 0, eq8 INT NOT NULL DEFAULT 0,
  created_at DATETIME NULL, updated_at DATETIME NULL, dismissed_at DATETIME NULL
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
INSERT INTO mercenary (owner_name, owner_char_id, merc_class, name, level, exp, state, mode, hp, eq1,eq2,eq3,eq4,eq5,eq6,eq7,eq8, created_at, updated_at, dismissed_at) VALUES
 ('LegacyArchived', 1001, 1, 'Merc-Warrior', 20, 350, 0, 0, 520, 0,0,6144,0,0,0,0,0, '2026-12-26 10:00:00','2026-12-26 10:05:00','2026-12-26 10:05:00'),
 ('LegacyActive', 1002, 2, 'Merc-Mage', 35, 120, 1, 0, 900, 0,0,0,8052,0,0,0,0, NOW(), NOW(), NULL);
"@
    $oldPk = Scalar "SELECT COUNT(*) FROM information_schema.STATISTICS WHERE TABLE_SCHEMA=DATABASE() AND TABLE_NAME='mercenary' AND INDEX_NAME='PRIMARY' AND COLUMN_NAME='merc_class';"
    Check 'legacy fixture has single-column PK' ($oldPk -eq '0') "pk_has_merc_class=$oldPk"

    # ---------- 2. migration ----------
    $m1 = Invoke-Mysql -SqlFile $schema
    $pk = Scalar "SELECT COUNT(*) FROM information_schema.STATISTICS WHERE TABLE_SCHEMA=DATABASE() AND TABLE_NAME='mercenary' AND INDEX_NAME='PRIMARY' AND COLUMN_NAME='merc_class';"
    Check 'migration adds composite PK(owner_name,merc_class)' ($pk -eq '1') "pk_has_merc_class=$pk"
    $uk = Scalar "SELECT COUNT(*) FROM information_schema.STATISTICS WHERE TABLE_SCHEMA=DATABASE() AND TABLE_NAME='mercenary' AND INDEX_NAME='uniq_merc_active_owner' AND NON_UNIQUE=0;"
    Check 'migration adds unique active_owner constraint' ($uk -ge '1') "uniq_rows=$uk"
    $row = Scalar "SELECT CONCAT(owner_char_id,'|',merc_class,'|',name,'|',level,'|',exp,'|',state,'|',hp,'|',eq3,'|',IFNULL(dismissed_at,'NULL')) FROM mercenary WHERE owner_name='LegacyArchived';"
    Check 'legacy archived row preserved (lv20 exp350 hp520 eq3=6144)' ($row -eq '1001|1|Merc-Warrior|20|350|0|520|6144|2026-12-26 10:05:00') $row
    $row2 = Scalar "SELECT CONCAT(owner_char_id,'|',merc_class,'|',level,'|',exp,'|',state,'|',hp,'|',eq4,'|',IFNULL(dismissed_at,'NULL')) FROM mercenary WHERE owner_name='LegacyActive';"
    Check 'legacy active row preserved (lv35 exp120 hp900 eq4=8052)' ($row2 -eq '1002|2|35|120|1|900|8052|NULL') $row2
    Check 'legacy rows count unchanged' ((Scalar 'SELECT COUNT(*) FROM mercenary;') -eq '2')

    # ---------- 3. idempotent re-run ----------
    Invoke-Mysql -SqlFile $schema | Out-Null
    Invoke-Mysql -SqlFile $schema | Out-Null
    Check 'schema.sql idempotent (2 extra runs)' ((Scalar 'SELECT COUNT(*) FROM mercenary;') -eq '2')

    # ---------- 4. unique active constraint ----------
    $dup = Invoke-Mysql -AllowErr -Sql "INSERT INTO mercenary (owner_name, owner_char_id, merc_class, name, state) VALUES ('LegacyActive', 1002, 3, 'Merc-Priest', 1);"
    Check 'DB rejects second active row for same owner' ($dup.Code -ne 0 -and (($dup.Lines -join ' ') -match 'Duplicate entry|uniq_merc_active_owner')) "exit=$($dup.Code)"
    Invoke-Mysql -Sql "UPDATE mercenary SET state=0, dismissed_at=NOW() WHERE owner_name='LegacyActive' AND merc_class=2; INSERT INTO mercenary (owner_name, owner_char_id, merc_class, name, level, exp, state, mode, hp, eq1,eq2,eq3,eq4,eq5,eq6,eq7,eq8, created_at, updated_at) VALUES ('LegacyActive', 1002, 3, 'Merc-Priest', 1, 0, 1, 0, 150, 0,0,0,0,0,0,0,0, NOW(), NOW());" | Out-Null
    Check 'archive old + activate new class allowed, exactly one active' ((Scalar "SELECT COUNT(*) FROM mercenary WHERE owner_name='LegacyActive' AND state IN (1,2);") -eq '1' -and (Scalar "SELECT merc_class FROM mercenary WHERE owner_name='LegacyActive' AND state=1;") -eq '3')
    Check 'archived old class row still present' ((Scalar "SELECT CONCAT(level,'|',exp,'|',eq4) FROM mercenary WHERE owner_name='LegacyActive' AND merc_class=2;") -eq '35|120|8052')

    # ---------- 5. transaction rollback on forced target-write failure ----------
    Invoke-Mysql -Sql "INSERT INTO mercenary (owner_name, owner_char_id, merc_class, name, level, exp, state, mode, hp, eq1,eq2,eq3,eq4,eq5,eq6,eq7,eq8, created_at, updated_at) VALUES ('TxnOwner', 2001, 1, 'Merc-Warrior', 20, 350, 1, 0, 520, 0,0,6144,0,0,0,0,0, NOW(), NOW()), ('TxnOwner', 2001, 2, 'Merc-Mage', 12, 50, 0, 0, 600, 0,0,0,8052,0,0,0,0, NOW(), NOW());" | Out-Null
    $trigSql = @"
USE ``$DbName``;
DROP TRIGGER IF EXISTS merc_test_fail_target;
DELIMITER //
CREATE TRIGGER merc_test_fail_target BEFORE UPDATE ON mercenary FOR EACH ROW
BEGIN
  IF NEW.owner_name='TxnOwner' AND NEW.merc_class=2 AND NEW.state=1 THEN
    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT='forced target write failure';
  END IF;
END//
DELIMITER ;
"@
    $trigFile = Join-Path $EvidenceDir 'tmp-trigger.sql'
    Set-Content -LiteralPath $trigFile -Value $trigSql -Encoding UTF8
    Invoke-Mysql -SqlFile $trigFile | Out-Null
    # mirrors ComputeHire: archive old (UPDATE state=0) then restore target (UPDATE state=1);
    # the target write fails, mysql exits with the error -> connection close -> InnoDB rollback.
    $txn = Invoke-Mysql -AllowErr -Sql "START TRANSACTION; UPDATE mercenary SET state=0, dismissed_at=NOW(), updated_at=NOW() WHERE owner_name='TxnOwner' AND merc_class=1; UPDATE mercenary SET state=1, dismissed_at=NULL, updated_at=NOW() WHERE owner_name='TxnOwner' AND merc_class=2;"
    Check 'forced target write fails as designed' ($txn.Code -ne 0 -and (($txn.Lines -join ' ') -match 'forced target write failure')) "exit=$($txn.Code)"
    $afterOld = Scalar "SELECT CONCAT(state,'|',IFNULL(dismissed_at,'NULL'),'|',level,'|',exp,'|',eq3) FROM mercenary WHERE owner_name='TxnOwner' AND merc_class=1;"
    Check 'rollback keeps old mercenary active & intact (lv20 exp350 eq3=6144)' ($afterOld -eq '1|NULL|20|350|6144') $afterOld
    $afterNew = Scalar "SELECT CONCAT(state,'|',level,'|',exp,'|',eq4) FROM mercenary WHERE owner_name='TxnOwner' AND merc_class=2;"
    Check 'rollback leaves target still archived (lv12 exp50 eq4=8052)' ($afterNew -eq '0|12|50|8052') $afterNew
    Invoke-Mysql -Sql "DROP TRIGGER IF EXISTS merc_test_fail_target;" | Out-Null
    # now the same statements succeed and atomically swap
    Invoke-Mysql -Sql "START TRANSACTION; UPDATE mercenary SET state=0, dismissed_at=NOW(), updated_at=NOW() WHERE owner_name='TxnOwner' AND merc_class=1; UPDATE mercenary SET state=1, dismissed_at=NULL, updated_at=NOW() WHERE owner_name='TxnOwner' AND merc_class=2; COMMIT;" | Out-Null
    Check 'successful txn swaps to one active (class2) and keeps class1 archive' ((Scalar "SELECT COUNT(*) FROM mercenary WHERE owner_name='TxnOwner' AND state IN (1,2);") -eq '1' -and (Scalar "SELECT merc_class FROM mercenary WHERE owner_name='TxnOwner' AND state=1;") -eq '2' -and (Scalar "SELECT CONCAT(state,'|',level,'|',exp,'|',eq3) FROM mercenary WHERE owner_name='TxnOwner' AND merc_class=1;") -eq '0|20|350|6144')

    # ---------- 6. rollback SQL ----------
    Invoke-Mysql -Sql "INSERT INTO mercenary (owner_name, owner_char_id, merc_class, name, level, exp, state, mode, hp, created_at, updated_at) VALUES ('TxnOwner', 2001, 4, 'Merc-Rogue', 8, 30, 0, 0, 300, NOW(), NOW());" | Out-Null
    $beforeCount = [int](Scalar 'SELECT COUNT(*) FROM mercenary;')
    Invoke-Mysql -SqlFile $rollback | Out-Null
    $pkBack = Scalar "SELECT COUNT(*) FROM information_schema.STATISTICS WHERE TABLE_SCHEMA=DATABASE() AND TABLE_NAME='mercenary' AND INDEX_NAME='PRIMARY' AND COLUMN_NAME='merc_class';"
    $colBack = Scalar "SELECT COUNT(*) FROM information_schema.COLUMNS WHERE TABLE_SCHEMA=DATABASE() AND TABLE_NAME='mercenary' AND COLUMN_NAME='active_owner';"
    Check 'rollback restores legacy PK(owner_name) and drops active_owner' ($pkBack -eq '0' -and $colBack -eq '0') "pkHasClass=$pkBack activeOwnerCol=$colBack"
    Check 'rollback keeps exactly one row per owner' ((Scalar 'SELECT COUNT(*) FROM mercenary;') -eq '3' -and (Scalar "SELECT COUNT(*) FROM (SELECT owner_name FROM mercenary GROUP BY owner_name HAVING COUNT(*)>1) x;") -eq '0')
    Check 'rollback keeps each owner current row (TxnOwner class2, LegacyActive class3)' ((Scalar "SELECT merc_class FROM mercenary WHERE owner_name='TxnOwner';") -eq '2' -and (Scalar "SELECT merc_class FROM mercenary WHERE owner_name='LegacyActive';") -eq '3')
    Check 'rollback snapshot holds every pre-rollback row' ((Scalar 'SELECT COUNT(*) FROM mercenary_pre_rollback;') -eq "$beforeCount") "snapshot=$beforeCount"
    $keep = Scalar "SELECT CONCAT(level,'|',exp,'|',eq3) FROM mercenary_pre_rollback WHERE owner_name='TxnOwner' AND merc_class=1;"
    Check 'snapshot preserves archived class1 growth/equipment' ($keep -eq '20|350|6144') $keep
    $rb2 = Invoke-Mysql -AllowErr -SqlFile $rollback
    Check 'rollback is repeatable (no error)' ($rb2.Code -eq 0) "exit=$($rb2.Code)"
    Check 'rows unchanged after second rollback' ((Scalar 'SELECT COUNT(*) FROM mercenary;') -eq '3')

    # ---------- 7. re-upgrade after rollback ----------
    Invoke-Mysql -SqlFile $schema | Out-Null
    $pkAgain = Scalar "SELECT COUNT(*) FROM information_schema.STATISTICS WHERE TABLE_SCHEMA=DATABASE() AND TABLE_NAME='mercenary' AND INDEX_NAME='PRIMARY' AND COLUMN_NAME='merc_class';"
    Check 'schema.sql re-upgrades rolled-back table' ($pkAgain -eq '1' -and (Scalar 'SELECT COUNT(*) FROM mercenary;') -eq '3')
    Check 'legacy archived row still intact after round-trip' ((Scalar "SELECT CONCAT(level,'|',exp,'|',eq3,'|',IFNULL(dismissed_at,'NULL')) FROM mercenary WHERE owner_name='LegacyArchived';") -eq '20|350|6144|2026-12-26 10:05:00')
}
finally {
    if (-not $KeepDb) {
        & $mysql --no-defaults --host=127.0.0.1 --port=13306 --user=root -e "DROP DATABASE IF EXISTS ``$DbName``;" 2>&1 | Out-Null
        Say "dropped temp DB $DbName"
    } else { Say "kept temp DB $DbName" }
}
Say "RESULT pass=$($script:pass) fail=$($script:fail)"
if ($script:fail -gt 0) { exit 2 }
