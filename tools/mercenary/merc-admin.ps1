#requires -Version 5.1
<#
task-79 mercenary first slice -- AdminControl GM MERC driver (no desktop input).
Sends: GM<TAB><64hex token><TAB>MERC<TAB><base64(args)>  to 127.0.0.1:15400
(the isolated quick8 MapServer's AdminControl).  Owner must be ONLINE in the
isolated world; use /merc hire etc. from the game client for the player path.

EXAMPLES
  .\merc-admin.ps1 -Action STATUS
  .\merc-admin.ps1 -Action HIRE -Owner Rei -Class warrior -Force
  .\merc-admin.ps1 -Action EXP -Owner Rei -Amount 500
  .\merc-admin.ps1 -Action MODE -Owner Rei -Mode attack     # task-168: 跟随+攻击 (default; alias followattack)
  .\merc-admin.ps1 -Action MODE -Owner Rei -Mode follow
  .\merc-admin.ps1 -Action KILL -Owner Rei
  .\merc-admin.ps1 -Action REVIVE -Owner Rei -Force
  .\merc-admin.ps1 -Action DISMISS -Owner Rei
  .\merc-admin.ps1 -Action RAW -Args "STATUS Rei"
#>
param(
    [ValidateSet('STATUS','DETAIL','SAVED','HIRE','DISMISS','REVIVE','MODE','AGGRO','KILL','TESTHP','EXP','SAVE','HELP','RAW')]
    [string]$Action = 'STATUS',
    [string]$Owner = 'Rei',
    [string]$Class = 'warrior',
    [ValidateSet('follow','hold','stop','attack','followattack')]
    [string]$Mode = 'attack',  # task-168: default mode = 跟随+攻击 (wire token attack)
    [int]$Amount = 500,
    [switch]$Force,
    # task-113: PowerShell reserves the automatic $Args variable, so the old
    # '-Args "STATUS"' RAW path always saw an empty value.  Bind via alias to a
    # normal-named variable; existing '-Args' callers keep working.
    [Alias('Args')]
    [string]$RawArgs = '',
    [string]$AdminHost = '127.0.0.1',
    [int]$AdminPort = 15400,
    [string]$TokenFile = 'D:\DragonRajaGM\gm-client\gm-token.txt',
    [string]$EvidenceDir = 'D:\BuildTools\merc-evidence'
)
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force -Path $EvidenceDir | Out-Null
if (-not (Test-Path $TokenFile)) { throw "token file missing: $TokenFile" }
$token = (Get-Content $TokenFile -Raw).Trim()
if ($token -notmatch '^[0-9a-fA-F]{64}$') { throw "token file does not contain a 64-hex token: $TokenFile" }

$argText = switch ($Action) {
    'STATUS'  { if ($Owner) { "STATUS $Owner" } else { 'STATUS' } }
    'HIRE'    { "HIRE $Owner $Class" + $(if ($Force) { ' force' } else { '' }) }
    'DISMISS' { "DISMISS $Owner" }
    'SAVED'   { "SAVED $Owner" }  # task-129: archived class records (class,lv,exp,eqCount,hp;...)
    'REVIVE'  { "REVIVE $Owner" + $(if ($Force) { ' force' } else { '' }) }
    'MODE'    { "MODE $Owner $Mode" }
    'AGGRO'   { "AGGRO $Owner" }
    'KILL'    { "KILL $Owner" }
    'TESTHP'  { "TESTHP $Owner $Amount" }  # task-118: admin-only deterministic HP set (e.g. -Amount 503)
    'EXP'     { "EXP $Owner $Amount" }
    'SAVE'    { "SAVE $Owner" }
    'HELP'    { 'HELP' }
    'DETAIL'  { "DETAIL $Owner" }
    'RAW'     { $RawArgs }
}
if (-not $argText) { throw 'empty MERC args' }
$b64 = [Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($argText))
$line = "GM`t$token`tMERC`t$b64"

function Send-AdminLine([string]$text) {
    $client = New-Object Net.Sockets.TcpClient
    try {
        $iar = $client.BeginConnect($AdminHost, $AdminPort, $null, $null)
        if (-not $iar.AsyncWaitHandle.WaitOne(4000)) { throw "AdminControl connect timeout ${AdminHost}:${AdminPort}" }
        $client.EndConnect($iar)
        $stream = $client.GetStream()
        $stream.ReadTimeout = 8000
        $bytes = [Text.Encoding]::ASCII.GetBytes($text + "`n")
        $stream.Write($bytes, 0, $bytes.Length)
        $stream.Flush()
        $reader = New-Object IO.StreamReader($stream, [Text.Encoding]::UTF8)
        return $reader.ReadLine()
    } finally { $client.Close() }
}
$sw = [Diagnostics.Stopwatch]::StartNew()
try {
    $reply = Send-AdminLine $line
    $status = if ($reply -match '^OK') { 'OK' } elseif ($reply -match '^ERR') { 'ERR' } else { 'OTHER' }
    $stamp = Get-Date -Format o
    Write-Host "[merc-admin] $stamp action=$Action args='$argText' reply=$reply"
    Add-Content -LiteralPath (Join-Path $EvidenceDir 'admin-calls.log') -Encoding UTF8 -Value ("$stamp action=$Action args='$argText' reply=$reply")
    if ($status -ne 'OK') { exit 2 } else { exit 0 }
} catch {
    Write-Host "[merc-admin] ERROR: $_"
    Add-Content -LiteralPath (Join-Path $EvidenceDir 'admin-calls.log') -Encoding UTF8 -Value ("$(Get-Date -Format o) action=$Action args='$argText' ERROR=$_")
    exit 1
}
