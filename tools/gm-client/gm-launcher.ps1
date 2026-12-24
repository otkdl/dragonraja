# gm-launcher.ps1 -- launcher skeleton for the isolated GM client directory.
#
# What it does (M0 skeleton; M1 extends the GM handshake):
#   * picks dragonraja-gm.exe (preferred) or dragonraja-baseline.exe (M0),
#   * refuses to run from D:\DragonRajaClient or any non-127.0.0.1 config,
#   * ensures gm-token.txt (32 random bytes, hex) and regenerates gm-dev.txt,
#   * discovers loopback AdminControl ports from the local MapServer.ini files
#     and keeps only the ports that are actually listening on 127.0.0.1,
#   * checks the Agent/Proxy ports, writes launcher.log / last-launch.json,
#   * starts the client with cwd = this directory (never touches the normal
#     client directory or its resources).
#
# Normal Release builds never read gm-dev.txt; the GM_DEV_BUILD client will.
param(
    [switch]$Fullscreen,
    [switch]$DryRun,
    [switch]$NoServerCheck,
    [switch]$NoGmMode,
    [ValidateSet('0','1','')][string]$GmModeDefault = '' ,
    [switch]$StrictServer,
    [switch]$Wait,
    [string]$Executable = '',
    [string]$ServerRoot = 'D:\DragonRajaServer'
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$root = (Resolve-Path -LiteralPath $root).Path
$logPath = Join-Path $root 'launcher.log'

function Say([string]$msg) {
    $line = '[{0}] {1}' -f (Get-Date).ToString('HH:mm:ss'), $msg
    Write-Host $line
    try { Add-Content -LiteralPath $logPath -Value $line -Encoding UTF8 } catch { }
}
function Fail([string]$msg) {
    Say ('ERROR: ' + $msg)
    exit 1
}
function Get-ListeningPorts {
    # Query the TCP listener table once instead of probing 98 map ports (each
    # failed connect on loopback can wait for the timeout).
    $set = @{}
    try {
        $props = [System.Net.NetworkInformation.IPGlobalProperties]::GetIPGlobalProperties()
        foreach ($ep in $props.GetActiveTcpListeners()) {
            $set[[int]$ep.Port] = $true
        }
    } catch { }
    return $set
}
function Read-Ini([string]$path) {
    $map = @{}
    $section = ''
    foreach ($line in (Get-Content -LiteralPath $path -ErrorAction SilentlyContinue)) {
        $t = $line.Trim()
        if ($t -match '^\[(.+)\]$') { $section = $Matches[1].Trim(); continue }
        if ($t -match '^([^;#=]+)=(.*)$') {
            $k = $Matches[1].Trim()
            $map[$k] = $Matches[2].Trim()
        }
    }
    return $map
}

try {
    Say '---- GM client launcher ----'
    if ($root -ieq 'D:\DragonRajaClient') { Fail '拒绝从共享普通客户端目录 D:\DragonRajaClient 启动 GM 客户端。' }
    if (-not (Test-Path -LiteralPath $root)) { Fail ('客户端目录不存在: ' + $root) }

    # 1. Pick the executable: M1 GM build first, M0 baseline fallback.
    $exeName = ''
    if ($Executable) {
        if (-not (Test-Path -LiteralPath (Join-Path $root $Executable))) { Fail ('指定的可执行文件不存在: ' + $Executable) }
        $exeName = $Executable
    } elseif (Test-Path -LiteralPath (Join-Path $root 'dragonraja-gm.exe')) {
        $exeName = 'dragonraja-gm.exe'
    } elseif (Test-Path -LiteralPath (Join-Path $root 'dragonraja-baseline.exe')) {
        $exeName = 'dragonraja-baseline.exe'
    } else {
        Fail '未找到 dragonraja-gm.exe 或 dragonraja-baseline.exe；请先运行 build-gm.ps1 并部署产物。'
    }
    $exePath = Join-Path $root $exeName
    $isBaseline = $false
    if ($exeName -like '*baseline*') { $isBaseline = $true }
    if ($isBaseline) {
        Say '可执行文件: dragonraja-baseline.exe [M0 基线；未启用 GM 菜单/通道，仅用于基线验证]'
    } else {
        Say ('可执行文件: ' + $exeName + ' [GM 开发构建]')
    }
    $exeHash = (Get-FileHash -LiteralPath $exePath -Algorithm SHA256).Hash
    Say ('SHA256: ' + $exeHash)

    # 2. Config / local-only guard.
    $iniPath = Join-Path $root 'dragon.ini'
    if (-not (Test-Path -LiteralPath $iniPath)) { Fail '缺少 dragon.ini（应只连接 127.0.0.1 的本机服务）。' }
    $net = Read-Ini $iniPath
    foreach ($k in @('host1', 'host2', 'name1_host1', 'name1_host2')) {
        if ($net[$k] -ne '127.0.0.1') { Fail ('dragon.ini 的 ' + $k + ' 不是 127.0.0.1；GM 客户端只允许连接本机。') }
    }
    $agentPort = 7100
    if ($net['agent_port'] -match '^\d+$') { $agentPort = [int]$net['agent_port'] }
    $proxyPort = 3000
    if ($net['proxy_port'] -match '^\d+$') { $proxyPort = [int]$net['proxy_port'] }
    Say ('dragon.ini: 仅 127.0.0.1（agent_port=' + $agentPort + ', proxy_port=' + $proxyPort + '）')

    # 3. Shared loopback GM token (never printed in full).  The M1 server reads
    #    this same file via [GmDev] TokenFile; it is only useful on this machine.
    $tokenFile = Join-Path $root 'gm-token.txt'
    $token = ''
    if (Test-Path -LiteralPath $tokenFile) {
        $token = ((Get-Content -LiteralPath $tokenFile -Raw) -replace '\s', '')
        if ($token -notmatch '^[0-9a-fA-F]{64}$') { Fail 'gm-token.txt 内容无效（需要 64 位十六进制）；请删除后重试或让服务端重新配置。' }
        Say 'gm-token.txt: 复用现有本机令牌'
    } else {
        $rng = New-Object System.Security.Cryptography.RNGCryptoServiceProvider
        $bytes = New-Object byte[] 32
        $rng.GetBytes($bytes)
        $rng.Dispose()
        $token = (($bytes | ForEach-Object { $_.ToString('x2') }) -join '')
        Set-Content -LiteralPath $tokenFile -Value $token -Encoding ASCII
        Say 'gm-token.txt: 已生成新的 32 字节本机令牌（不入库、不打印）'
    }

    # 4. Discover AdminControl ports of running local MapServers.
    $adminHost = '127.0.0.1'
    $mapsDir = Join-Path $ServerRoot 'runtime\maps'
    $candidates = @()
    if (Test-Path -LiteralPath $mapsDir) {
        foreach ($dir in (Get-ChildItem -LiteralPath $mapsDir -Directory)) {
            $mi = Join-Path $dir.FullName 'MapServer.ini'
            if (-not (Test-Path -LiteralPath $mi)) { continue }
            $m = Read-Ini $mi
            $port = 0
            if ($m['ControlPort'] -match '^\d+$') { $port = [int]$m['ControlPort'] }
            elseif ($m['own_server_port_for_user'] -match '^\d+$') {
                $u = [int]$m['own_server_port_for_user']
                if ($u -gt 0 -and $u -le 55535) { $port = $u + 10000 }
            }
            if ($port -gt 0) { $candidates += [pscustomobject]@{ map = $dir.Name; port = $port } }
        }
    }
    $listenPorts = Get-ListeningPorts
    $listening = @()
    foreach ($c in $candidates) {
        if ($listenPorts.ContainsKey([int]$c.port)) { $listening += $c }
    }
    $adminPorts = @($listening | ForEach-Object { $_.port })
    if ($adminPorts.Count -eq 0) {
        # Keep the previous list (e.g. server temporarily down) but say so.
        if (Test-Path -LiteralPath (Join-Path $root 'gm-dev.txt')) {
            $old = Read-Ini (Join-Path $root 'gm-dev.txt')
            if ($old['gm_admin_ports']) {
                foreach ($p in ($old['gm_admin_ports'] -split ',')) { if ($p -match '^\d+$') { $adminPorts += [int]$p } }
                Say 'AdminControl: 未探测到正在监听的端口，保留上次 gm-dev.txt 中的列表'
            }
        }
    }
    if ($adminPorts.Count -gt 0) {
        Say ('AdminControl: 127.0.0.1 可达 ' + $adminPorts.Count + ' 个地图管理口: ' + (($listening | ForEach-Object { $_.map + ':' + $_.port }) -join ', '))
    } else {
        Say 'AdminControl: 未发现本机 MapServer 管理口（GM 菜单仍可启动；GM 写指令在 M1 会被拒绝）'
    }

    # 5. (Re)generate gm-dev.txt -- read only by GM_DEV_BUILD builds.
    $devPath = Join-Path $root 'gm-dev.txt'
    $auditDir = 'D:\DragonRajaGM\audit'
    # M2.1: GM 模式默认开启（gm_mode_default=1）；-NoGmMode / -GmModeDefault 0|1 可覆盖，
    # 未指定时保留已有 gm-dev.txt 中的合法值，避免重启后悄悄改回。
    $oldDev = @{}
    if (Test-Path -LiteralPath $devPath) { $oldDev = Read-Ini $devPath }
    $effectiveGmDefault = '1'
    if ($NoGmMode) { $effectiveGmDefault = '0' }
    elseif ($GmModeDefault -ne '') { $effectiveGmDefault = $GmModeDefault }
    elseif ($oldDev['gm_mode_default'] -in @('0','1')) { $effectiveGmDefault = [string]$oldDev['gm_mode_default'] }
    New-Item -ItemType Directory -Force -Path $auditDir | Out-Null
    $devLines = @(
        '# gm-dev.txt -- generated by gm-launcher.ps1. Read ONLY by GM_DEV_BUILD client.',
        '# Normal Release client ignores this file completely (no dev config reading).',
        'config_version=1',
        'enable_menu=1',
        'notdead=1',
        'gamemakemode=0',
        'viewcharacterframe=0',
        'gm_enabled=1',
        ('gm_mode_default=' + $effectiveGmDefault),
        'gm_operator=local-gm',
        ('gm_admin_host=' + $adminHost),
        ('gm_admin_ports=' + ($adminPorts -join ',')),
        ('gm_admin_map_ports=' + (($listening | ForEach-Object { $_.map + ':' + $_.port }) -join ',')),
        ('gm_audit_dir=' + $auditDir),
        'gm_token_file=gm-token.txt',
        'gm_legacy_debug=0'
    )
    $tmpDev = $devPath + '.tmp'
    Set-Content -LiteralPath $tmpDev -Value $devLines -Encoding ASCII
    Move-Item -LiteralPath $tmpDev -Destination $devPath -Force
    $portInfo = [ordered]@{
        generatedAt = (Get-Date).ToString('yyyy-MM-dd HH:mm:ss')
        adminHost = $adminHost
        serverRoot = $ServerRoot
        candidates = $candidates.Count
        listening = @($listening | ForEach-Object { [ordered]@{ map = $_.map; port = $_.port } })
        usedPorts = $adminPorts
        auditDir = $auditDir
        gmModeDefault = $effectiveGmDefault
    }
    $portInfo | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $root 'gm-admin-ports.json') -Encoding UTF8
    Say ('gm-dev.txt: 已更新（enable_menu=1, gamemakemode=0, gm_mode_default=' + $effectiveGmDefault + ', admin_ports=' + $adminPorts.Count + '）')

    # 6. Local server readiness (warning only unless -StrictServer).
    if (-not $NoServerCheck) {
        $listenPorts = Get-ListeningPorts
        $agentOk = $listenPorts.ContainsKey($agentPort)
        $proxyOk = $listenPorts.ContainsKey($proxyPort)
        if ($agentOk) { Say ('AgentServer 127.0.0.1:' + $agentPort + ' 可达') } else { Say ('警告: AgentServer 127.0.0.1:' + $agentPort + ' 不可达（请先启动 D:\DragonRajaServer\start-all.ps1）') }
        if ($proxyOk) { Say ('Proxy/MockProxy 127.0.0.1:' + $proxyPort + ' 可达') } else { Say ('警告: Proxy 127.0.0.1:' + $proxyPort + ' 不可达') }
        if ($StrictServer -and (-not $agentOk -or -not $proxyOk)) { Fail '本机服务未就绪（-StrictServer）。' }
    } else {
        Say '跳过本机服务端口检查（-NoServerCheck）'
    }

    # 7. Launch with cwd = this directory.
    $argsList = @('-w')
    if ($Fullscreen) { $argsList = @('-f') }
    if ($DryRun) {
        Say ('[DryRun] 将启动: ' + $exePath + ' ' + ($argsList -join ' ') + ' (cwd=' + $root + ')')
        exit 0
    }
    $proc = Start-Process -FilePath $exePath -ArgumentList $argsList -WorkingDirectory $root -PassThru
    $launch = [ordered]@{
        startedAt = (Get-Date).ToString('yyyy-MM-dd HH:mm:ss')
        pid = $proc.Id
        exe = $exePath
        sha256 = $exeHash
        args = $argsList
        cwd = $root
        baseline = $isBaseline
        adminPorts = $adminPorts
    }
    $launch | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $root 'last-launch.json') -Encoding UTF8
    Say ('已启动 PID=' + $proc.Id + ' 参数=' + ($argsList -join ' '))
    if ($Wait) { $proc.WaitForExit(); Say ('客户端已退出 exit=' + $proc.ExitCode) }
    exit 0
} catch {
    Say ('ERROR: ' + $_.Exception.Message)
    exit 1
}
