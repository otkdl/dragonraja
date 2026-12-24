param(
    [string]$EvidenceDir = 'D:\DragonRajaBuild\client-gm-x86\evidence\m2.2-dual',
    [string]$GmRoot = 'D:\DragonRajaGM\gm-client-m22-isolated',
    [string]$ObserverRoot = 'D:\DragonRajaGM\gm-client-m22-observer',
    [string]$AuditDir = 'D:\BuildTools\quick8-test-env\audit-m22',
    [string]$GmAccount = $env:GM_TEST_ACCOUNT,
    [string]$GmPassword = $env:GM_TEST_PASSWORD,
    [string]$ObsAccount = $env:GM_OBS_ACCOUNT,
    [string]$ObsPassword = $env:GM_OBS_PASSWORD
)
$ErrorActionPreference='Continue'
Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName System.Windows.Forms
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System; using System.Drawing;
public static class M21Probe {
 public static int Diff(Bitmap a,Bitmap b){ int n=0; int W=Math.Min(a.Width,b.Width),H=Math.Min(a.Height,b.Height); for(int y=20;y<H-160;y+=2) for(int x=10;x<W-10;x+=2){ var ca=a.GetPixel(x,y); var cb=b.GetPixel(x,y); if(Math.Abs(ca.R-cb.R)+Math.Abs(ca.G-cb.G)+Math.Abs(ca.B-cb.B)>45)n++; } return n; }
 public static string Green(Bitmap b){ int n=0,sx=0,sy=0; int x0=b.Width*3/10,x1=b.Width*7/10,y0=b.Height*2/10,y1=b.Height*8/10; for(int y=y0;y<y1;y++) for(int x=x0;x<x1;x++){ var c=b.GetPixel(x,y); if(c.G>=160&&c.R<=100&&c.B<=100&&c.G>c.R+50&&c.G>c.B+50){n++;sx+=x;sy+=y;} } return n>0? string.Format("{0},{1:F1},{2:F1}",n,(double)sx/n,(double)sy/n):"0,0,0"; }
 public static int Sum(Bitmap b,int x,int y){ var c=b.GetPixel(x,y); return c.R+c.G+c.B; }
}
'@
Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices; using System.Text;
public class M21Win {
 [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
 [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
 [DllImport("user32.dll", EntryPoint="GetWindowThreadProcessId")] public static extern uint GetWindowThreadProcessIdPtr(IntPtr h, IntPtr p);
 [DllImport("kernel32.dll")] public static extern uint GetCurrentThreadId();
 [DllImport("user32.dll")] public static extern bool AttachThreadInput(uint a,uint b,bool f);
 [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
 [DllImport("user32.dll")] public static extern bool BringWindowToTop(IntPtr h);
 [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h,int n);
 [DllImport("user32.dll")] public static extern IntPtr SetFocus(IntPtr h);
 [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h,IntPtr after,int x,int y,int cx,int cy,uint flags);
 [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
 [DllImport("user32.dll")] public static extern IntPtr GetMenu(IntPtr h);
 [DllImport("user32.dll")] public static extern IntPtr GetSubMenu(IntPtr h,int p);
 [DllImport("user32.dll")] public static extern int GetMenuItemCount(IntPtr m);
 [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetMenuStringW(IntPtr m,uint id,StringBuilder sb,int n,uint flags);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowTextW(IntPtr h,StringBuilder s,int n);
 [DllImport("user32.dll")] public static extern bool SetCursorPos(int x,int y);
 [DllImport("user32.dll")] public static extern void mouse_event(uint f,uint dx,uint dy,uint d,UIntPtr e);
 [DllImport("user32.dll")] public static extern bool GetGUIThreadInfo(uint tid, ref GTI g);
 public struct RECT{public int L,T,R,B;} public struct POINT{public int X,Y;}
 [StructLayout(LayoutKind.Sequential)] public struct GTI{public int cbSize; public int flags; public IntPtr hwndActive,hwndFocus,hwndCapture,hwndMenuOwner,hwndMoveSize,hwndCaret; public RECT rcCaret;}
 public static void Click(int x,int y){SetCursorPos(x,y);System.Threading.Thread.Sleep(160);mouse_event(2,0,0,0,UIntPtr.Zero);System.Threading.Thread.Sleep(70);mouse_event(4,0,0,0,UIntPtr.Zero);}
 public static int[] Origin(IntPtr h){var p=new POINT();ClientToScreen(h,ref p);return new int[]{p.X,p.Y};}
 public static int[] Rect(IntPtr h){RECT r;GetWindowRect(h,out r);return new int[]{r.L,r.T,r.R,r.B};}
 public static string State(IntPtr h){ IntPtr fg=GetForegroundWindow(); uint t; GetWindowThreadProcessId(h,out t); var g=new GTI(); g.cbSize=Marshal.SizeOf(typeof(GTI)); bool ok=GetGUIThreadInfo(t,ref g); string ac="?"; string fc="?"; try{var c=new StringBuilder(64); var tt=new StringBuilder(64); GetClassNameW(g.hwndActive,c,64); ac=c.ToString(); GetClassNameW(g.hwndFocus,c,64); fc=c.ToString();}catch{} return "fgIsGame="+(fg==h)+" active="+g.hwndActive.ToString("X")+"("+ac+") focus="+g.hwndFocus.ToString("X")+"("+fc+") enabled="+IsEnabled(h); }
 [DllImport("user32.dll")] public static extern bool IsWindowEnabled(IntPtr h);
 public static bool IsEnabled(IntPtr h){return IsWindowEnabled(h);}
 public static void Focus(IntPtr h){SetWindowPos(h,(IntPtr)0,100,100,0,0,(0x1|0x4)); SetWindowPos(h,(IntPtr)(-1),0,0,0,0,(0x1|0x2|0x40)); uint fg=GetWindowThreadProcessIdPtr(GetForegroundWindow(),IntPtr.Zero); uint cur=GetCurrentThreadId(); uint tgt=GetWindowThreadProcessIdPtr(h,IntPtr.Zero); AttachThreadInput(cur,fg,true); AttachThreadInput(cur,tgt,true); ShowWindow(h,9); BringWindowToTop(h); SetForegroundWindow(h); AttachThreadInput(cur,fg,false); AttachThreadInput(cur,tgt,false);}
 public static void PostKey(IntPtr h,int vk){ PostMessage(h,0x100,(IntPtr)vk,(IntPtr)1); System.Threading.Thread.Sleep(60); PostMessage(h,0x101,(IntPtr)vk,(IntPtr)(unchecked((long)0xC0000001))); System.Threading.Thread.Sleep(160); }
 public static IntPtr LP(int x,int y){ return (IntPtr)(((y & 0xffff) << 16) | (x & 0xffff)); }
 public static void PostClick(IntPtr h,int x,int y){ PostMessage(h,0x200,IntPtr.Zero,LP(x,y)); System.Threading.Thread.Sleep(40); PostMessage(h,0x201,(IntPtr)1,LP(x,y)); System.Threading.Thread.Sleep(80); PostMessage(h,0x202,IntPtr.Zero,LP(x,y)); System.Threading.Thread.Sleep(120); }
 public static void PostDrag(IntPtr h,int x0,int y0,int x1,int y1){ PostMessage(h,0x200,IntPtr.Zero,LP(x0,y0)); System.Threading.Thread.Sleep(40); PostMessage(h,0x201,(IntPtr)1,LP(x0,y0)); System.Threading.Thread.Sleep(80); for(int i=1;i<=5;i++){ PostMessage(h,0x200,(IntPtr)1,LP(x0+(x1-x0)*i/5,y0+(y1-y0)*i/5)); System.Threading.Thread.Sleep(50); } PostMessage(h,0x202,IntPtr.Zero,LP(x1,y1)); System.Threading.Thread.Sleep(160); }
 public static string MenuInfo(IntPtr h){var sb=new StringBuilder(); IntPtr m=GetMenu(h); int top=GetMenuItemCount(m); sb.AppendLine("TOPCOUNT="+top); for(int i=0;i<top;i++){var b=new StringBuilder(200); GetMenuStringW(m,(uint)i,b,200,0x400); sb.AppendLine("TOP["+i+"] "+b.ToString()); IntPtr sub=GetSubMenu(m,i); int n=sub==IntPtr.Zero?0:GetMenuItemCount(sub); for(int j=0;j<n;j++){var s=new StringBuilder(300); GetMenuStringW(sub,(uint)j,s,300,0x400); sb.AppendLine("  ["+j+"] "+s.ToString()); }} return sb.ToString(); }
 [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassNameW(IntPtr h,StringBuilder s,int n);
}
'@
Add-Type -TypeDefinition @'
using System; using System.Collections.Generic; using System.Runtime.InteropServices; using System.Text;
public class M22Edit {
 delegate bool EnumProc(IntPtr h, IntPtr l);
 [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr h, EnumProc cb, IntPtr l);
 [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetClassNameW(IntPtr h, StringBuilder sb, int n);
 [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern IntPtr SendMessageW(IntPtr h, uint msg, IntPtr w, string l);
 public static string SetLoginFields(IntPtr main, string acct, string pwd) {
     var list = new List<IntPtr>();
     EnumChildWindows(main, (h,l) => { var sb=new StringBuilder(64); GetClassNameW(h,sb,64); if(sb.ToString().ToLower()=="edit") list.Add(h); return true; }, IntPtr.Zero);
     // Creation order (also EnumChildWindows Z-order here): 0=chat input, 1=chat target,
     // 2=HWND_1 account, 3=HWND_2 password. All are hidden/custom-drawn but WM_SETTEXT
     // works and EWndMgr.GetTxt reads them; no keyboard focus/SendKeys involved.
     if(list.Count < 4) return "too_few_edits:"+list.Count;
     SendMessageW(list[2], 0x000C, IntPtr.Zero, acct);
     SendMessageW(list[3], 0x000C, IntPtr.Zero, pwd);
     return "ok edits="+list.Count;
 }
}
'@

$ev=$EvidenceDir; New-Item -ItemType Directory -Force -Path $ev | Out-Null
$log=New-Object System.Collections.Generic.List[string]
function Say([string]$s){ $log.Add($s); [Console]::Out.WriteLine($s) }
function Shot([IntPtr]$h){ $o=[M21Win]::Origin($h); $b=[System.Drawing.Bitmap]::new(1280,720); $g=[System.Drawing.Graphics]::FromImage($b); $g.CopyFromScreen($o[0],$o[1],0,0,[System.Drawing.Size]::new(1280,720)); $g.Dispose(); return $b }
function SaveShot([IntPtr]$h,[string]$name){ $b=Shot $h; $b.Save((Join-Path $ev $name),[System.Drawing.Imaging.ImageFormat]::Png); $b.Dispose() }
function State([IntPtr]$h){ return [M21Win]::State($h) }
function CloseProc($p){
    if(-not $p){ return }
    try { $p.Refresh(); if($p.MainWindowHandle -ne 0){ $p.CloseMainWindow() | Out-Null } } catch {}
    Start-Sleep -Milliseconds 1200
    if(Get-Process -Id $p.Id -ErrorAction SilentlyContinue){ Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue }
}
function FocusWait([IntPtr]$h){ for($i=0;$i -lt 4;$i++){ [M21Win]::Focus($h); Start-Sleep -Milliseconds 350; if((State $h) -match 'fgIsGame=True'){ return $true } }; return $false }

function LaunchAndLogin([string]$root,[string]$exeName,[string]$account,[string]$password,[string]$tag){
    $exe=Join-Path $root $exeName
    if(-not (Test-Path $exe)){ Say "$tag EXE_MISSING $exe"; return $null }
    $p=Start-Process -FilePath $exe -ArgumentList '-w' -WorkingDirectory $root -PassThru
    $deadline=(Get-Date).AddSeconds(70); $h=[IntPtr]::Zero
    do { Start-Sleep -Milliseconds 500; $p.Refresh(); if($p.MainWindowHandle -ne 0){ $h=$p.MainWindowHandle } } while($h -eq [IntPtr]::Zero -and (Get-Date) -lt $deadline)
    if($h -eq [IntPtr]::Zero){ Say "$tag NO_WINDOW pid=$($p.Id)"; CloseProc $p; return $null }
    Say "$tag pid=$($p.Id) hwnd=$h exe_sha=$((Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash)"
    $ok=FocusWait $h; Say "$tag initial_focus ok=$ok $(State $h)"
    $sw=[Diagnostics.Stopwatch]::StartNew(); $ready=$false; $nudgeAt=6000
    while($sw.ElapsedMilliseconds -lt 75000){
        $b=Shot $h; $c=$b.GetPixel(10,10); $s=[M21Probe]::Sum($b,640,200); $b.Dispose()
        if($c.R -lt 120 -and $c.G -lt 120 -and $c.B -lt 120 -and $s -gt 240){ $ready=$true; break }
        if($nudgeAt -gt 0 -and $sw.ElapsedMilliseconds -gt $nudgeAt){
            $o0=[M21Win]::Origin($h); [M21Win]::Click($o0[0]+640,$o0[1]+360)
            Say "$tag splash nudge at $($sw.ElapsedMilliseconds)ms"
            if($nudgeAt -lt 30000){ $nudgeAt=30000 } else { $nudgeAt=0 }
        }
        Start-Sleep -Milliseconds 300
    }
    Say "$tag login_ready=$ready ms=$($sw.ElapsedMilliseconds) $(State $h)"
    if(-not $ready){ SaveShot $h "$tag-notready.png"; CloseProc $p; return $null }
    $o=[M21Win]::Origin($h)
    # Deterministic field fill: SendKeys on the shared desktop sometimes dropped
    # characters / put text on the main window. Set WM_SETTEXT on the two visible
    # login EDIT controls (top = account, bottom = password) instead.
    $fill=[M22Edit]::SetLoginFields($h,$account,$password); Say "$tag fill_fields=$fill"
    Start-Sleep -Milliseconds 500
    $base=Shot $h; $base.Save((Join-Path $ev "$tag-login-filled.png"),[System.Drawing.Imaging.ImageFormat]::Png)
    Say "$tag after_fill $(State $h)"
    [M21Win]::Click($o[0]+640,$o[1]+473); Say "$tag clicked login $(Get-Date -Format HH:mm:ss.fff)"
    $sw=[Diagnostics.Stopwatch]::StartNew(); $change=$false
    while($sw.ElapsedMilliseconds -lt 55000){
        Start-Sleep -Milliseconds 500; $b=Shot $h; $d=[M21Probe]::Diff($base,$b); $b.Dispose()
        if($d -gt 3000){ $change=$true; break }
    }
    Say "$tag login_change=$change ms=$($sw.ElapsedMilliseconds)"; $base.Dispose()
    if(-not $change){ SaveShot $h "$tag-login-timeout.png"; CloseProc $p; return $null }
    Start-Sleep -Milliseconds 1200
    $b=Shot $h; $g=[M21Probe]::Green($b); $b.Dispose(); Say "$tag after_login green=$g"
    if([int]$g.Split(',')[0] -lt 30){
        $o=[M21Win]::Origin($h); [M21Win]::Click($o[0]+438,$o[1]+598); Say "$tag clicked character confirm"; Start-Sleep -Milliseconds 1300
        SaveShot $h "$tag-city.png"
        [M21Win]::Click($o[0]+832,$o[1]+600); Say "$tag clicked recent-offline"
    }
    $sw=[Diagnostics.Stopwatch]::StartNew(); $world=$false; $lastGreen='0,0,0'
    while($sw.ElapsedMilliseconds -lt 50000){
        Start-Sleep -Milliseconds 500; $b=Shot $h; $g=[M21Probe]::Green($b); $b.Dispose(); $lastGreen=$g
        if([int]$g.Split(',')[0] -ge 30){ $world=$true; break }
    }
    Say "$tag WORLD_VISIBLE=$world t_ms=$($sw.ElapsedMilliseconds) green=$lastGreen"
    if(-not $world){ SaveShot $h "$tag-world-timeout.png"; CloseProc $p; return $null }
    Start-Sleep -Milliseconds 900; SaveShot $h "$tag-world.png"
    return @{ Pid=$p.Id; Hwnd=$h; Tag=$tag }
}

if(-not $GmAccount -or -not $GmPassword -or -not $ObsAccount -or -not $ObsPassword){ 'MISSING_ACCOUNTS'; exit 9 }
$gmLog=Join-Path $GmRoot 'wide_trace.log'; if(Test-Path $gmLog){ Remove-Item $gmLog -Force }
$gm=$null; $obs=$null
try {
    Say '=== launch GM client ==='
    $gm=LaunchAndLogin $GmRoot 'dragonraja-gm.exe' $GmAccount $GmPassword 'gm'
    if(-not $gm){ Say 'GM_LOGIN_FAILED'; throw 'GM_LOGIN_FAILED' }
    # Let M2.2 auto GM_MODE_ON ACK settle.
    Start-Sleep -Milliseconds 1800
    if(Test-Path $gmLog){ Copy-Item $gmLog (Join-Path $ev 'wide_trace-after-gm-login.log') -Force }

    Say '=== launch observer client ==='
    $obs=LaunchAndLogin $ObserverRoot 'dragonraja-observer.exe' $ObsAccount $ObsPassword 'obs'
    if(-not $obs){ Say 'OBSERVER_LOGIN_FAILED'; throw 'OBSERVER_LOGIN_FAILED' }
    Start-Sleep -Milliseconds 800

    # Move GM a little away from the observer so both actors are separately visible.
    FocusWait $gm.Hwnd | Out-Null
    $o=[M21Win]::Origin($gm.Hwnd); [M21Win]::Click($o[0]+920,$o[1]+300); Say 'GM moved (ground click 920,300)'
    Start-Sleep -Milliseconds 1700
    FocusWait $obs.Hwnd | Out-Null; Start-Sleep -Milliseconds 500
    SaveShot $obs.Hwnd 'A-observer-both-visible.png'
    FocusWait $gm.Hwnd | Out-Null; Start-Sleep -Milliseconds 400
    SaveShot $gm.Hwnd 'A0-gm-world-visible.png'

    # Open F9 panel.
    [M21Win]::PostKey($gm.Hwnd,0x78); Start-Sleep -Milliseconds 500
    $panelShot=$false
    for($pi=0;$pi -lt 12;$pi++){
        $bb=Shot $gm.Hwnd; $px=$bb.GetPixel(420,145)
        if($px.R -ge 45 -and $px.R -le 95 -and $px.G -ge 28 -and $px.G -le 75 -and $px.B -ge 8 -and $px.B -le 50 -and $px.R -gt $px.G -and $px.G -gt $px.B){ $bb.Dispose(); $panelShot=$true; break }
        $bb.Dispose(); Start-Sleep -Milliseconds 70
    }
    Say "F9 panelShot=$panelShot $(State $gm.Hwnd)"
    SaveShot $gm.Hwnd 'B-gm-panel-visible.png'

    # Row1 visibility click -> hide.
    [M21Win]::PostClick($gm.Hwnd,703,303); Start-Sleep -Milliseconds 1100
    SaveShot $gm.Hwnd 'C-gm-panel-hidden.png'
    FocusWait $obs.Hwnd | Out-Null; Start-Sleep -Milliseconds 500
    SaveShot $obs.Hwnd 'D-observer-after-hide.png'

    # WHO button -> footer list.
    FocusWait $gm.Hwnd | Out-Null; Start-Sleep -Milliseconds 300
    [M21Win]::PostClick($gm.Hwnd,615,399); Start-Sleep -Milliseconds 1100
    SaveShot $gm.Hwnd 'E-gm-who.png'

    # WHERE button -> self location.
    [M21Win]::PostClick($gm.Hwnd,791,399); Start-Sleep -Milliseconds 1100
    SaveShot $gm.Hwnd 'F-gm-where.png'

    # Row1 again -> show.
    [M21Win]::PostClick($gm.Hwnd,703,303); Start-Sleep -Milliseconds 1100
    SaveShot $gm.Hwnd 'G-gm-panel-shown-again.png'
    FocusWait $obs.Hwnd | Out-Null; Start-Sleep -Milliseconds 500
    SaveShot $obs.Hwnd 'H-observer-after-show.png'

    # Hide again, then turn GM mode OFF: server must auto-restore visibility.
    FocusWait $gm.Hwnd | Out-Null; Start-Sleep -Milliseconds 300
    [M21Win]::PostClick($gm.Hwnd,703,303); Start-Sleep -Milliseconds 900
    FocusWait $obs.Hwnd | Out-Null; Start-Sleep -Milliseconds 500
    SaveShot $obs.Hwnd 'I-observer-hidden-again.png'
    FocusWait $gm.Hwnd | Out-Null; Start-Sleep -Milliseconds 300
    [M21Win]::PostClick($gm.Hwnd,640,255); Start-Sleep -Milliseconds 1300
    SaveShot $gm.Hwnd 'J-gm-panel-after-mode-off.png'
    FocusWait $obs.Hwnd | Out-Null; Start-Sleep -Milliseconds 500
    SaveShot $obs.Hwnd 'K-observer-after-mode-off-restore.png'
    Say ("final gm state: "+(State $gm.Hwnd)+" obs state: "+(State $obs.Hwnd))

    if(Test-Path $gmLog){ Copy-Item $gmLog (Join-Path $ev 'wide_trace-m22-dual.log') -Force }
    if(Test-Path $AuditDir){ Get-ChildItem $AuditDir -Filter '*.jsonl' -ErrorAction SilentlyContinue | ForEach-Object { Copy-Item $_.FullName (Join-Path $ev ('audit-' + $_.Name)) -Force } }
    Say 'M22_DUAL_DONE'
}
finally {
    foreach($x in @($obs,$gm)){
        if($x -ne $null){
            $p=Get-Process -Id $x.Pid -ErrorAction SilentlyContinue
            if($p){ $p.CloseMainWindow() | Out-Null; Start-Sleep -Seconds 2; $p2=Get-Process -Id $x.Pid -ErrorAction SilentlyContinue; if($p2){ $p2 | Stop-Process -Force -ErrorAction SilentlyContinue } }
        }
    }
    if(Test-Path $gmLog){ Copy-Item $gmLog (Join-Path $ev 'wide_trace-m22-dual-final.log') -Force -ErrorAction SilentlyContinue }
    $log | Set-Content -LiteralPath (Join-Path $ev 'result-m22-dual.txt') -Encoding UTF8
}