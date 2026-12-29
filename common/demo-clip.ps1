# For scripts that play Tsuki's demo clips in the test copy: settings, playing
# and pictures of the window. Dot-source it with $Tsuki and $Out set.
$ErrorActionPreference = 'Stop'
$Tsuki = (Resolve-Path $Tsuki).Path
if (!(Test-Path "$Tsuki\portable.dat")) { throw 'This changes plugin settings, so it only runs in the test copy' }
$exe = "$Tsuki\tsuki.exe"
if (!$env:STREAMING_CORE_SANDBOX) { $env:STREAMING_CORE_SANDBOX = 'on' } # as in Tsuki. Set it to off to compare
New-Item -ItemType Directory $Out -Force | Out-Null
$Out = (Resolve-Path $Out).Path
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System; using System.Runtime.InteropServices;
public static class Win {
  public struct RECT { public int L, T, R, B; }
  public delegate bool Each(IntPtr w, IntPtr p);
  [DllImport("user32")] public static extern bool PrintWindow(IntPtr w, IntPtr dc, uint flags);
  [DllImport("user32")] public static extern bool GetClientRect(IntPtr w, out RECT r);
  [DllImport("user32")] public static extern bool IsWindowVisible(IntPtr w);
  [DllImport("user32")] public static extern uint GetWindowThreadProcessId(IntPtr w, out uint p);
  [DllImport("user32")] public static extern bool EnumWindows(Each f, IntPtr p);
  [DllImport("user32")] public static extern bool SetProcessDpiAwarenessContext(IntPtr v);
  public static IntPtr Find(uint process) {
    IntPtr found = IntPtr.Zero; long most = 0;
    EnumWindows((w, p) => { uint id; RECT r; GetWindowThreadProcessId(w, out id);
      if (id == process && IsWindowVisible(w) && GetClientRect(w, out r) && (long)r.R * r.B > most) { most = (long)r.R * r.B; found = w; } return true; }, IntPtr.Zero);
    return found;
  }
}
'@
[void][Win]::SetProcessDpiAwarenessContext([IntPtr](-4))
function Set-Plugin([string]$id, [string]$json) {
    $state = (& $exe plugins manage state 2>$null | Select-Object -Last 1 | ConvertFrom-Json).state
    $page = $state.settings.pages | Where-Object id -eq $id
    if (!$page) { throw "$id is not installed in the test copy" }
    $reply = & $exe plugins manage save-settings $id $page.revision $json 2>$null | Select-Object -Last 1 | ConvertFrom-Json
    if (!$reply.ok) { throw "Could not save the settings of ${id}: $($reply.message)" }
}
# Plays a clip for some seconds, saves the window as $Out\<name>.png and returns the log.
function Start-Clip([string]$name, [string[]]$options, [int]$seconds = 7, [scriptblock]$during) {
    $log = "$Out\$name.log"
    $p = Start-Process $exe (@('demo-video') + $options) -PassThru -WorkingDirectory $Tsuki -RedirectStandardError $log -RedirectStandardOutput "$log.out" -NoNewWindow
    try {
        Start-Sleep -Milliseconds ($seconds * 1000 - 1500)
        $w = [Win]::Find($p.Id)
        if ($during) { & $during $w $p }
        $r = New-Object Win+RECT
        if ($w -ne [IntPtr]::Zero -and [Win]::GetClientRect($w, [ref]$r) -and $r.R) {
            $bitmap = New-Object Drawing.Bitmap $r.R, $r.B
            $g = [Drawing.Graphics]::FromImage($bitmap)
            $dc = $g.GetHdc()
            [void][Win]::PrintWindow($w, $dc, 3) # the client area, as composed
            $g.ReleaseHdc($dc); $g.Dispose()
            $bitmap.Save("$Out\$name.png"); $bitmap.Dispose()
        } else { Write-Host "$name showed no window" }
    } finally { if (!$p.WaitForExit(1500)) { Stop-Process $p; $p.WaitForExit() } }
    Get-Content $log
}
