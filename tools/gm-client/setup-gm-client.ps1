# setup-gm-client.ps1 -- create the isolated GM client directory.
#
#   D:\DragonRajaGM\gm-client\        <- isolated runtime directory (this script)
#     *.dll, font.ini, dragonraja.bin, ...  copied (small, no game resources)
#     dragon.ini                            copied once; local-only 127.0.0.1 config
#     Char, data, map, object, ...          NTFS junctions -> D:\DragonRajaClient\* (large, read-only)
#     character, CustomerService, skill,    LOCAL copies (small runtime-writable dirs);
#     event, magic, script, Item,           login writes *.qm2, skill.bin, CustomerService.log
#     itemdata, itemtable                   here instead of into the shared client
#     start-gm-client.cmd, gm-launcher.ps1  launcher (copied from tools/gm-client)
#     dragonraja-baseline.exe / dragonraja-gm.exe  deployed by build-gm.ps1
#
# The normal client D:\DragonRajaClient is only READ: its directories are
# junction targets and its root files are copied out.  Nothing is written there.
param(
    [string]$ClientRoot = 'D:\DragonRajaGM\gm-client',
    [string]$SourceClient = 'D:\DragonRajaClient',
    [string]$ToolsDir = $PSScriptRoot
)
$ErrorActionPreference = 'Stop'
$source = (Resolve-Path -LiteralPath $SourceClient).Path
if ($ClientRoot.TrimEnd('\') -ieq $source.TrimEnd('\')) { throw 'ClientRoot must differ from SourceClient' }
New-Item -ItemType Directory -Force -Path $ClientRoot | Out-Null

# 1. Game resource directories.  Large read-only resource trees are NTFS
#    junctions to the real client.  A few small directories are writable at
#    runtime (M0 login test proved: character\<name>.qm2, skill\skill.bin,
#    CustomerService\<date> CustomerService.log), so they get LOCAL copies --
#    otherwise a junction would write into D:\DragonRajaClient.  Local copies
#    also give M1/M4 a safe place for caches / map overlays later.
$localDirs = @('character', 'CustomerService', 'skill', 'event', 'magic', 'script', 'Item', 'itemdata', 'itemtable')
$resourceDirs = @(Get-ChildItem -LiteralPath $source -Directory)
foreach ($d in $resourceDirs) {
    $target = Join-Path $ClientRoot $d.Name
    $existing = Get-Item -LiteralPath $target -Force -ErrorAction SilentlyContinue
    if ($localDirs -contains $d.Name) {
        if ($existing -and $existing.LinkType -eq 'Junction') {
            # Replace the earlier read-only junction with a local writable copy.
            cmd /c rmdir "$target" | Out-Null
            $existing = $null
            Write-Output ("LOCAL dir: replacing junction with local copy: {0}" -f $d.Name)
        }
        if (-not $existing) {
            New-Item -ItemType Directory -Force -Path $target | Out-Null
            & robocopy $d.FullName $target /E /NFL /NDL /NJH /NJS /NP | Out-Null
            Write-Output ("LOCAL copy created: {0}" -f $d.Name)
        } else {
            # keep local modifications / caches; only fill missing files
            & robocopy $d.FullName $target /E /NFL /NDL /NJH /NJS /NP | Out-Null
            Write-Output ("LOCAL dir kept: {0}" -f $d.Name)
        }
        continue
    }
    if ($existing) {
        if ($existing.LinkType -eq 'Junction') {
            Write-Output ("JUNCTION exists: {0} -> {1}" -f $d.Name, ($existing.Target -join ','))
            continue
        }
        Write-Output ("SKIP existing non-junction dir: {0}" -f $d.Name)
        continue
    }
    New-Item -ItemType Junction -Path $target -Target $d.FullName | Out-Null
    Write-Output ("JUNCTION created: {0} -> {1}" -f $d.Name, $d.FullName)
}

# 2. Root files: copy DLLs, data blobs, help texts; do NOT copy the normal exe.
$copied = 0
foreach ($f in @(Get-ChildItem -LiteralPath $source -File)) {
    if ($f.Extension -ieq '.exe') { continue } # dragonraja.exe / dragonraja.exe.orig stay only in the normal client
    $dest = Join-Path $ClientRoot $f.Name
    if ($f.Name -ieq 'dragon.ini') {
        if (-not (Test-Path -LiteralPath $dest)) { Copy-Item -LiteralPath $f.FullName -Destination $dest -Force; $copied++ }
        continue
    }
    Copy-Item -LiteralPath $f.FullName -Destination $dest -Force
    $copied++
}
Write-Output ("root files copied: {0}" -f $copied)

# 3. Launcher scripts.
foreach ($name in @('start-gm-client.cmd', 'gm-launcher.ps1')) {
    $src = Join-Path $ToolsDir $name
    if (Test-Path -LiteralPath $src) { Copy-Item -LiteralPath $src -Destination (Join-Path $ClientRoot $name) -Force }
}
Write-Output ("launcher installed in {0}" -f $ClientRoot)

# 4. Summary / sanity: only junctions point into the shared client.
$links = @(Get-ChildItem -LiteralPath $ClientRoot -Force | Where-Object { $_.LinkType -eq 'Junction' })
$locals = @(Get-ChildItem -LiteralPath $ClientRoot -Force | Where-Object { $_.PSIsContainer -and -not $_.LinkType })
$exes = @(Get-ChildItem -LiteralPath $ClientRoot -File -Filter '*.exe')
Write-Output ("junctions={0} localDirs={1} exes=[{2}]" -f $links.Count, (($locals | ForEach-Object { $_.Name }) -join ','), (($exes | ForEach-Object { $_.Name }) -join ', '))
