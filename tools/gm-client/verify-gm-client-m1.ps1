# verify-gm-client-m1.ps1 -- M1 client-shell smoke (GM build, isolated dir).
# Launches dragonraja-gm.exe via start-gm-client.cmd, verifies native Chinese
# menu + grayed placeholders, opens the GM status dialog (read-only self-test),
# then logs in / enters world / moves and closes.
param(
    [switch]$Launch,
    [switch]$CloseAtEnd,
    [switch]$SkipMenu,
    [string]$TestAccount = $env:GM_TEST_ACCOUNT,
    [string]$TestPassword = $env:GM_TEST_PASSWORD,
    [string]$EvidenceDir = 'D:\DragonRajaBuild\client-gm-x86\evidence\m1-client',
    [string]$ClientRoot = 'D:\DragonRajaGM\gm-client'
)
$ErrorActionPreference = 'Continue'
Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName System.Windows.Forms
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System; using System.Drawing;
public static class M1Probe {
 public static string Green(Bitmap b){
  int n=0,sx=0,sy=0;
  int x0=b.Width*3/10,x1=b.Width*7/10,y0=b.Height*2/10,y1=b.Height*8/10;
  for(int y=y0;y<y1;y++) for(int x=x0;x<x1;x++){
   var c=b.GetPixel(x,y);
   if(c.G>=160&&c.R<=100&&c.B<=100&&c.G>c.R+50&&c.G>c.B+50){n++;sx+=x;sy+=y;}
  }
  return n>0 ? string.Format("{0},{1:F1},{2:F1}",n,(double)sx/n,(double)sy/n) : "0,0,0";
 }
 public static int Diff(Bitmap a,Bitmap b){
  int n=0; int W=Math.Min(a.Width,b.Width),H=Math.Min(a.Height,b.Height);
  for(int y=20;y<H-160;y+=2) for(int x=10;x<W-10;x+=2){
   var ca=a.GetPixel(x,y); var cb=b.GetPixel(x,y);
   if(Math.Abs(ca.R-cb.R)+Math.Abs(ca.G-cb.G)+Math.Abs(ca.B-cb.B)>45)n++;
  }
  return n;
 }
 public static int Sum(Bitmap b,int x,int y){ var c=b.GetPixel(x,y); return c.R+c.G+c.B; }
}
'@
Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices; using System.Text; using System.Collections.Generic;
public class M1Win {
 [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
 [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
 [DllImport("user32.dll")] public static extern IntPtr GetMenu(IntPtr h);
 [DllImport("user32.dll")] public static extern IntPtr GetSubMenu(IntPtr h, int pos);
 [DllImport("user32.dll")] public static extern int GetMenuItemCount(IntPtr h);
 [DllImport("user32.dll", CharSet=CharSet.Unicode, SetLastError=true)] public static extern int GetMenuStringW(IntPtr h, uint item, StringBuilder sb, int max, uint flags);
 [DllImport("user32.dll")] public static extern uint GetMenuState(IntPtr h, uint item, uint flags);
 [DllImport("user32.dll")] public static extern bool GetMenuItemRect(IntPtr hwnd, IntPtr hmenu, uint item, out RECT r);
 [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindowW(string cls, string title);
 [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowTextW(IntPtr h, StringBuilder sb, int max);
 [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassNameW(IntPtr h, StringBuilder sb, int max);
 [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint msg, IntPtr w, IntPtr l);
 [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
 [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int cx, int cy, uint flags);
 [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
 [DllImport("user32.dll")] public static extern void mouse_event(uint f, uint dx, uint dy, uint d, UIntPtr e);
 [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
 public delegate bool EnumChildProc(IntPtr h, IntPtr l);
 [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr h, EnumChildProc cb, IntPtr l);
 public struct POINT{public int X,Y;} public struct RECT{public int L,T,R,B;}
 public static void Click(int x,int y){SetCursorPos(x,y);System.Threading.Thread.Sleep(180);mouse_event(2,0,0,0,UIntPtr.Zero);System.Threading.Thread.Sleep(70);mouse_event(4,0,0,0,UIntPtr.Zero);}
 public static void Focus(IntPtr h){SetWindowPos(h,(IntPtr)(-1),0,0,0,0,(0x1|0x2|0x40)); SetForegroundWindow(h);}
 public static void UnTopmost(IntPtr h){SetWindowPos(h,(IntPtr)(-2),0,0,0,0,(0x1|0x2|0x40));}
 public static void Esc(){keybd_event(0x1B,0,0,UIntPtr.Zero);System.Threading.Thread.Sleep(60);keybd_event(0x1B,0,2,UIntPtr.Zero);}
 public static int[] Origin(IntPtr h){var p=new POINT();p.X=0;p.Y=0;ClientToScreen(h,ref p);return new int[]{p.X,p.Y};}
 public static int[] Rect(IntPtr h){RECT r;GetWindowRect(h,out r);return new int[]{r.L,r.T,r.R,r.B};}
 public static int[] Client(IntPtr h){RECT r;GetClientRect(h,out r);return new int[]{r.R-r.L,r.B-r.T};}
 public static long Menu(IntPtr h){return GetMenu(h).ToInt64();}
 public static string MenuString(IntPtr h, uint pos){
   var sb=new StringBuilder(512); GetMenuStringW(h,pos,sb,512,0x400); return sb.ToString();
 }
 public static string MenuDump(IntPtr h){
   IntPtr m=GetMenu(h); if(m==IntPtr.Zero) return "(no menu)";
   var sb=new StringBuilder();
   int n=GetMenuItemCount(m);
   for(int i=0;i<n;i++){
     sb.Append("TOP["+i+"] "+MenuString(m,(uint)i)+"\n");
     IntPtr sub=GetSubMenu(m,i);
     if(sub!=IntPtr.Zero){
       int sn=GetMenuItemCount(sub);
       for(int j=0;j<sn;j++){
         uint st=GetMenuState(sub,(uint)j,0x400);
         string txt=MenuString(sub,(uint)j);
         if(txt=="") txt="(separator)";
         sb.Append("    ["+j+"] "+(st==0xFFFFFFFF?"?":( ((st&3)!=0)?"GRAYED":"ENABLED"))+"  "+txt+"\n");
         IntPtr sub2=GetSubMenu(sub,j);
         if(sub2!=IntPtr.Zero){
           int s2n=GetMenuItemCount(sub2);
           for(int k=0;k<s2n;k++){ uint st2=GetMenuState(sub2,(uint)k,0x400); string t2=MenuString(sub2,(uint)k); sb.Append("        ["+k+"] "+((st2&3)!=0?"GRAYED":"ENABLED")+"  "+t2+"\n"); }
         }
       }
     }
   }
   return sb.ToString();
 }
 public static IntPtr FindButton(IntPtr dlg,string text){ IntPtr found=IntPtr.Zero; EnumChildWindows(dlg,(h,l)=>{ var c=new StringBuilder(64); var t=new StringBuilder(128); GetClassNameW(h,c,64); GetWindowTextW(h,t,128); if(c.ToString()=="Button" && t.ToString()==text){ found=h; return false; } return true; },IntPtr.Zero); return found; }
 public static string ChildText(IntPtr dlg){
   var all=new StringBuilder();
   EnumChildWindows(dlg,(h,l)=>{ var sb=new StringBuilder(16384); GetWindowTextW(h,sb,16384); if(sb.Length>0) all.AppendLine(sb.ToString()); return true; },IntPtr.Zero);
   return all.ToString();
 }
 public static string WindowTitle(IntPtr h){var sb=new StringBuilder(1024); GetWindowTextW(h,sb,1024); return sb.ToString();}
 public static string WindowClass(IntPtr h){var sb=new StringBuilder(256); GetClassNameW(h,sb,256); return sb.ToString();}
}
'@

$ev=$EvidenceDir; New-Item -ItemType Directory -Force -Path $ev | Out-Null
$log=New-Object System.Collections.Generic.List[string]
function Say([string]$s){ $log.Add($s); [Console]::Out.WriteLine($s) }
function ShotClient([IntPtr]$h){
    $o=[M1Win]::Origin($h); $b=[System.Drawing.Bitmap]::new(1280,720)
    $g=[System.Drawing.Graphics]::FromImage($b); $g.CopyFromScreen($o[0],$o[1],0,0,[System.Drawing.Size]::new(1280,720)); $g.Dispose(); return $b
}
function SnapClient([IntPtr]$h,[string]$name){ $b=ShotClient $h; $b.Save((Join-Path $ev $name),[System.Drawing.Imaging.ImageFormat]::Png); return $b }
function SnapWindow([IntPtr]$h,[string]$name){
    $r=[M1Win]::Rect($h); $w=$r[2]-$r[0]; $hh=$r[3]-$r[1]
    $b=[System.Drawing.Bitmap]::new($w,$hh); $g=[System.Drawing.Graphics]::FromImage($b); $g.CopyFromScreen($r[0],$r[1],0,0,[System.Drawing.Size]::new($w,$hh)); $g.Dispose(); $b.Save((Join-Path $ev $name),[System.Drawing.Imaging.ImageFormat]::Png); $b.Dispose()
}
function WaitChange([IntPtr]$h,[System.Drawing.Bitmap]$base,[int]$maxMs,[string]$label){
    $sw=[Diagnostics.Stopwatch]::StartNew(); $next=0
    while($sw.ElapsedMilliseconds -lt $maxMs){ if(($sw.ElapsedMilliseconds % 3000) -lt 500){ [M1Win]::Focus($h) }; $b=ShotClient $h; $d=[M1Probe]::Diff($base,$b); if($sw.ElapsedMilliseconds -ge $next){ Say ("{0} wait ms={1} diff={2}" -f $label,$sw.ElapsedMilliseconds,$d); $next+=2000 }; if($d -gt 3000){ $b.Dispose(); return $true }; $b.Dispose(); Start-Sleep -Milliseconds 500 }
    return $false
}
function WaitWorld([IntPtr]$h,[System.Drawing.Bitmap]$base,[int]$maxMs){
    $sw=[Diagnostics.Stopwatch]::StartNew(); $next=0; $last='0,0,0'
    while($sw.ElapsedMilliseconds -lt $maxMs){ if(($sw.ElapsedMilliseconds % 3000) -lt 500){ [M1Win]::Focus($h) }; $b=ShotClient $h; $gr=[M1Probe]::Green($b); $last=$gr; $d=[M1Probe]::Diff($base,$b); if($sw.ElapsedMilliseconds -ge $next){ Say ("world wait ms={0} green={1} diff={2}" -f $sw.ElapsedMilliseconds,$gr,$d); $next+=2000 }; if([int]$gr.Split(',')[0] -ge 30 -and $d -gt 800){ $b.Save((Join-Path $ev '06-world.png'),[System.Drawing.Imaging.ImageFormat]::Png); $b.Dispose(); return @($sw.ElapsedMilliseconds,$gr) }; $b.Dispose(); Start-Sleep -Milliseconds 250 }
    Say ("world wait TIMEOUT lastGreen="+$last); $b=ShotClient $h; $b.Save((Join-Path $ev '06-world-timeout.png'),[System.Drawing.Imaging.ImageFormat]::Png); $b.Dispose(); return @(-1,$last)
}
function OpenStatusAndRead([IntPtr]$h,[string]$tag){
    [M1Win]::PostMessage($h,0x111,[IntPtr]33000,[IntPtr]::Zero) | Out-Null
    $dlg=[IntPtr]::Zero; $sw=[Diagnostics.Stopwatch]::StartNew()
    while($sw.ElapsedMilliseconds -lt 6000 -and $dlg -eq [IntPtr]::Zero){ Start-Sleep -Milliseconds 200; $dlg=[M1Win]::FindWindowW("#32770","GM 客户端状态") }
    if($dlg -eq [IntPtr]::Zero){ Say ("STATUS_DIALOG[$tag]=NOT_FOUND"); return }
    Start-Sleep -Milliseconds 300
    $txt=[M1Win]::ChildText($dlg)
    [IO.File]::WriteAllText((Join-Path $ev ("status-dialog-$tag.txt")),$txt,[Text.UTF8Encoding]::new($false))
    Say ("STATUS_DIALOG[$tag] title='"+[M1Win]::WindowTitle($dlg)+"' chars="+$txt.Length)
    Say ("---- status dialog $tag ----"); $txt -split "`r?`n" | ForEach-Object { if($_.Trim()){ Say ("  | "+$_) } }; Say '---- end status ----'
    # M1-fix: close the MessageBox like a real user (click "确定"); PostMessage WM_CLOSE
    # was unreliable and could leave the modal box open, blocking login input.
    $okBtn=[M1Win]::FindButton($dlg,"确定")
    if($okBtn -ne [IntPtr]::Zero){
        $br=New-Object M1Win+RECT
        [M1Win]::GetWindowRect($okBtn,[ref]$br) | Out-Null
        [M1Win]::Click([int](($br.L+$br.R)/2),[int](($br.T+$br.B)/2))
        Start-Sleep -Milliseconds 700
        if([M1Win]::FindWindowW("#32770","GM 客户端状态") -ne [IntPtr]::Zero){ Say "WARN: status dialog still open after OK click" }
    } else {
        [M1Win]::PostMessage($dlg,0x0111,[IntPtr]1,[IntPtr]::Zero) | Out-Null
        Start-Sleep -Milliseconds 700
    }
}

try {
    if($Launch){
        $env:GM_NO_PAUSE='1'
        $sw=[Diagnostics.Stopwatch]::StartNew()
        & (Join-Path $ClientRoot 'start-gm-client.cmd') -NoServerCheck | ForEach-Object { Say ("launcher> "+$_) }
        Say ("launcher exit="+$LASTEXITCODE+" ms="+$sw.ElapsedMilliseconds)
        Start-Sleep -Milliseconds 500
    }
    $ll=Get-Content -LiteralPath (Join-Path $ClientRoot 'last-launch.json') -Raw | ConvertFrom-Json
    $ClientPid=[int]$ll.pid
    $proc=Get-Process -Id $ClientPid -ErrorAction SilentlyContinue
    if(-not $proc){ Say "NO_PROCESS pid=$ClientPid"; $log | Set-Content (Join-Path $ev 'result.txt'); exit 1 }
    Say ("pid=$ClientPid exe=$($ll.exe) sha256=$((Get-FileHash -LiteralPath $ll.exe -Algorithm SHA256).Hash)")
    $deadline=(Get-Date).AddSeconds(90); $h=[IntPtr]::Zero
    do { Start-Sleep -Milliseconds 700; $pk=Get-Process -Id $ClientPid -ErrorAction SilentlyContinue; if(-not $pk){break}; $pk.Refresh(); if($pk.MainWindowHandle -ne 0){ $h=$pk.MainWindowHandle } } while($h -eq [IntPtr]::Zero -and (Get-Date) -lt $deadline)
    if($h -eq [IntPtr]::Zero){ Say 'NO_WINDOW'; $log | Set-Content (Join-Path $ev 'result.txt'); exit 1 }
    $wr=[M1Win]::Rect($h); $cr=[M1Win]::Client($h); $menu=[M1Win]::Menu($h)
    Say ("window title='"+[M1Win]::WindowTitle($h)+"' class="+[M1Win]::WindowClass($h)+" rect="+($wr -join ',')+" client="+$cr[0]+"x"+$cr[1]+" GETMENU="+$menu)
    $dump=[M1Win]::MenuDump($h)
    [IO.File]::WriteAllText((Join-Path $ev 'menu-dump.txt'),$dump,[Text.UTF8Encoding]::new($false))
    Say '---- MENU DUMP ----'; $dump -split "`r?`n" | ForEach-Object { if($_ -ne ''){ Say $_ } }; Say '---- END MENU ----'
    [M1Win]::Focus($h); Start-Sleep -Milliseconds 700

    # wait for login page
    $sw=[Diagnostics.Stopwatch]::StartNew(); $loginReady=$false; $next=0
    while($sw.ElapsedMilliseconds -lt 150000){
        $b=ShotClient $h; $c1=$b.GetPixel(10,10); $c2=[M1Probe]::Sum($b,640,200)
        if($sw.ElapsedMilliseconds -ge $next){ Say ("login wait ms={0} corner={1},{2},{3} centerSum={4}" -f $sw.ElapsedMilliseconds,$c1.R,$c1.G,$c1.B,$c2); $next+=3000 }
        if($c1.R -lt 120 -and $c1.G -lt 120 -and $c1.B -lt 120 -and $c2 -gt 240){ $loginReady=$true; $b.Dispose(); break }
        $b.Dispose(); Start-Sleep -Milliseconds 400
    }
    Say ("login_page_ready=$loginReady ms=$($sw.ElapsedMilliseconds)")
    SnapWindow $h '01-gm-window-login.png' | Out-Null
    SnapClient $h '02-gm-client-login.png' | Out-Null
    if(-not $loginReady){ $log | Set-Content (Join-Path $ev 'result.txt'); exit 2 }

    if(-not $SkipMenu){
    # open GM menu, screenshot, close with Esc
    $gmRect=New-Object M1Win+RECT
    $okRect=[M1Win]::GetMenuItemRect($h,[M1Win]::GetMenu($h),0,[ref]$gmRect)
    Say ("GM menu rect ok=$okRect rect=$($gmRect.L),$($gmRect.T),$($gmRect.R),$($gmRect.B)")
    if($okRect){
        [M1Win]::Focus($h); Start-Sleep -Milliseconds 250
        [M1Win]::Click([int](($gmRect.L+$gmRect.R)/2),[int](($gmRect.T+$gmRect.B)/2)); Start-Sleep -Milliseconds 700
        SnapWindow $h '03-gm-menu-open.png' | Out-Null
        # Dismiss the open menu with a mouse click outside it (keyboard Esc can be lost when another service steals foreground).
            $oMenu=[M1Win]::Origin($h); [M1Win]::Click($oMenu[0]+1100,$oMenu[1]+150); Start-Sleep -Milliseconds 500
    }
    # read-only status dialog (against currently running shared AdminControl; new GM code not deployed there yet)
    OpenStatusAndRead $h 'login'
    }

    # login flow (client-area coords; menu bar is outside client area)
    [M1Win]::Focus($h); Start-Sleep -Milliseconds 300; $o=[M1Win]::Origin($h)
    if(-not $TestAccount -or -not $TestPassword){ Say 'MISSING_TEST_ACCOUNT (-TestAccount/-TestPassword or GM_TEST_ACCOUNT/GM_TEST_PASSWORD)'; exit 9 }
    Set-Clipboard -Value $TestAccount
    [M1Win]::Click($o[0]+650,$o[1]+390); Start-Sleep -Milliseconds 300
    [System.Windows.Forms.SendKeys]::SendWait('^v'); Start-Sleep -Milliseconds 300
    Set-Clipboard -Value $TestPassword
    [M1Win]::Click($o[0]+650,$o[1]+436); Start-Sleep -Milliseconds 300
    [System.Windows.Forms.SendKeys]::SendWait('^v'); Start-Sleep -Milliseconds 500
    $baseLogin=SnapClient $h '04-login-filled.png'
    [M1Win]::Click($o[0]+640,$o[1]+473); Say 'clicked login Enter'
    $ok=WaitChange $h $baseLogin 45000 'char-select'
    if(-not $ok){ Say 'char-select timeout; retry'; [M1Win]::Focus($h); Start-Sleep -Milliseconds 300; $o=[M1Win]::Origin($h); [M1Win]::Click($o[0]+640,$o[1]+473); Start-Sleep -Seconds 2; $ok=WaitChange $h $baseLogin 45000 'char-select-retry' }
    $baseLogin.Dispose()
    if(-not $ok){ Say 'CHAR_SELECT_TIMEOUT'; $log | Set-Content (Join-Path $ev 'result.txt'); exit 3 }
    Start-Sleep -Seconds 2; $baseChar=SnapClient $h '05-char-select.png'; Say 'character-select visible'
    [M1Win]::Focus($h); Start-Sleep -Milliseconds 300; $o=[M1Win]::Origin($h)
    [M1Win]::Click($o[0]+438,$o[1]+598); Say 'clicked character confirm'
    $ok=WaitChange $h $baseChar 45000 'city-select'
    if(-not $ok){ Say 'city-select timeout; retry'; [M1Win]::Focus($h); Start-Sleep -Milliseconds 300; $o=[M1Win]::Origin($h); [M1Win]::Click($o[0]+438,$o[1]+598); Start-Sleep -Seconds 2; $ok=WaitChange $h $baseChar 45000 'city-select-retry' }
    $baseChar.Dispose()
    if(-not $ok){ Say 'CITY_TIMEOUT'; $log | Set-Content (Join-Path $ev 'result.txt'); exit 4 }
    Start-Sleep -Seconds 2; $baseCity=SnapClient $h '06-city.png'; Say 'city-select visible'
    [M1Win]::Focus($h); Start-Sleep -Milliseconds 300; $o=[M1Win]::Origin($h)
    $swW=[Diagnostics.Stopwatch]::StartNew(); [M1Win]::Click($o[0]+832,$o[1]+600); Say ('clicked recent-offline wall='+(Get-Date).ToString('HH:mm:ss.fff'))
    $wr2=WaitWorld $h $baseCity 90000; $tVis=[int]$wr2[0]; $gr=[string]$wr2[1]; $baseCity.Dispose()
    Say ("WORLD_VISIBLE={0} t_ms={1} green={2}" -f ($tVis -ge 0),$tVis,$gr)
    if($tVis -ge 0){
        # status dialog while in world: current map/port should show
        Start-Sleep -Milliseconds 800
        OpenStatusAndRead $h 'world'
        $tMove=-1
        for($try=1;$try -le 5;$try++){
            [M1Win]::Focus($h); Start-Sleep -Milliseconds 300; $o=[M1Win]::Origin($h)
            $before=ShotClient $h; [M1Win]::Click($o[0]+[int](1280/2)+150,$o[1]+[int](720/2)+70); Start-Sleep -Milliseconds 1800; $after=ShotClient $h
            $gb=[M1Probe]::Green($before); $ga=[M1Probe]::Green($after); $df=[M1Probe]::Diff($before,$after); $pb=$gb.Split(','); $pa=$ga.Split(','); $d=0.0
            if([int]$pb[0] -ge 30 -and [int]$pa[0] -ge 30){ $d=[math]::Sqrt(([double]$pb[1]-[double]$pa[1])*([double]$pb[1]-[double]$pa[1])+([double]$pb[2]-[double]$pa[2])*([double]$pb[2]-[double]$pa[2])) }
            Say ("move try={0} greenB={1} greenA={2} diff={3} centroidMove={4:F1}" -f $try,$gb,$ga,$df,$d)
            if($d -gt 8 -or $df -gt 1500){ $tMove=[int]$swW.ElapsedMilliseconds; $after.Save((Join-Path $ev '07-world-moved.png'),[System.Drawing.Imaging.ImageFormat]::Png); $before.Dispose(); $after.Dispose(); break }
            $before.Dispose(); $after.Dispose(); Start-Sleep -Milliseconds 600
        }
        Say ("WORLD_MOVABLE={0} t_ms={1}" -f ($tMove -ge 0),$tMove)
        $b=SnapClient $h '08-world-final.png'; $b.Dispose()
        $pk=Get-Process -Id $ClientPid -ErrorAction SilentlyContinue; if($pk){ $pk.Refresh(); Say ("in_world responding={0}" -f $pk.Responding) }
    }
    if($CloseAtEnd){
        [M1Win]::UnTopmost($h)
        $pk=Get-Process -Id $ClientPid -ErrorAction SilentlyContinue
        if($pk){ $closed=$pk.CloseMainWindow(); Say ("CloseMainWindow=$closed"); $exited=$pk.WaitForExit(15000); if(-not $exited){ Say 'graceful timeout; Stop-Process own test pid'; Stop-Process -Id $ClientPid -Force -ErrorAction SilentlyContinue; Start-Sleep -Milliseconds 500 }; $still=Get-Process -Id $ClientPid -ErrorAction SilentlyContinue; Say ("process_still_running="+($still -ne $null)) }
    }
    $log | Set-Content -LiteralPath (Join-Path $ev 'result.txt') -Encoding UTF8
    exit 0
} catch {
    Say ("EXCEPTION: "+$_.Exception.Message); $log | Set-Content -LiteralPath (Join-Path $ev 'result.txt') -Encoding UTF8; exit 99
}
