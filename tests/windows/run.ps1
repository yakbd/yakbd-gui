# Windows test run of a bundle from tools/win-test-bundle.sh, in an interactive desktop session (Windows
# PowerShell 5.1). The bundle is in C:\yk (this script's folder); everything goes to C:\yk\results\:
#   summary.txt          one line per test function and check: PASS <case>, FAIL <case>  <reason>,
#                        SKIP <case>  <reason>, INFO <what>  <facts>; the last line counts them
#   tst_*.txt, tst_*.xml each test exe's own output (txt and JUnit XML)
#   shots\               the editor's own window grabs (--grab) per page, appearance and display scale
#   screen-*.png         full-screen grabs (DWM-composed: title bar, Mica, open menus) and menu-open frames
#   uia.txt              the UI Automation smoke (uia-smoke.ps1)
# Real key input and screen frames need the test runner's helper C:\yk\.runner\host.ps1 (Invoke-Host, Save-Screen);
# without it those checks are SKIP lines. ASCII only: Windows PowerShell reads a file without BOM as ANSI.
param([int]$Timeout = 120)
$ErrorActionPreference = 'Stop'
$yk = Split-Path -Parent $MyInvocation.MyCommand.Path
$res = Join-Path $yk 'results'
$shots = Join-Path $res 'shots'
New-Item -ItemType Directory -Force $res, $shots | Out-Null
$lines = New-Object System.Collections.Generic.List[string]
$script:counts = @{ PASS = 0; FAIL = 0; SKIP = 0 }
function Say([string]$kind, [string]$case, [string]$detail = '') {
  $l = if ($detail) { "$kind $case  $detail" } else { "$kind $case" }
  $lines.Add($l)
  if ($script:counts.ContainsKey($kind)) { $script:counts[$kind]++ }
  Write-Output $l
}
function Check([bool]$ok, [string]$case, [string]$detail) { Say $(if ($ok) { 'PASS' } else { 'FAIL' }) $case $detail }

Add-Type -AssemblyName System.Drawing
Add-Type -Namespace YkRun -Name W -MemberDefinition @'
[DllImport("user32.dll")] public static extern bool SetForegroundWindow(System.IntPtr h);
[DllImport("user32.dll")] public static extern System.IntPtr GetForegroundWindow();
[DllImport("user32.dll")] public static extern uint GetDpiForSystem();
[DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, System.UIntPtr extra);
[DllImport("user32.dll")] public static extern bool SystemParametersInfo(uint action, uint param, ref int value, uint ini);
'@
$hostHelper = Join-Path $yk '.runner\host.ps1'
$haveHost = Test-Path $hostHelper
if ($haveHost) { . $hostHelper }

function Theme([int]$light) {
  $k = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize'
  if (-not (Test-Path $k)) { New-Item -Force $k | Out-Null }
  Set-ItemProperty $k AppsUseLightTheme $light -Type DWord
  Set-ItemProperty $k SystemUsesLightTheme $light -Type DWord
  Start-Sleep 2
}
# Runs a program, waits up to $seconds; returns exit code (-1 on timeout, after killing it) and stdout.
function Run([string]$exe, [string[]]$argv, [string]$log, [int]$seconds) {
  $p = Start-Process -FilePath $exe -ArgumentList $argv -PassThru -WorkingDirectory (Split-Path $exe) `
    -RedirectStandardOutput "$log.out" -RedirectStandardError "$log.err"
  $null = $p.Handle # keeps the exit code readable
  $code = if ($p.WaitForExit($seconds * 1000)) { $p.ExitCode } else { try { $p.Kill() } catch {}; -1 }
  Start-Sleep -Milliseconds 200
  $out = @(Get-Content "$log.out" -ErrorAction SilentlyContinue)
  Get-Content "$log.out", "$log.err" -ErrorAction SilentlyContinue | Set-Content $log
  Remove-Item "$log.out", "$log.err" -ErrorAction SilentlyContinue
  return @{ Exit = $code; Out = $out }
}
function Start-Editor([string[]]$argv) {
  $p = Start-Process -FilePath $exe -ArgumentList $argv -PassThru -WorkingDirectory $app
  for ($i = 0; $i -lt 75 -and $p.MainWindowHandle -eq 0; $i++) { Start-Sleep -Milliseconds 200; $p.Refresh() }
  Start-Sleep 2
  [void][YkRun.W]::SetForegroundWindow($p.MainWindowHandle)
  Start-Sleep 1
  if ([YkRun.W]::GetForegroundWindow() -ne $p.MainWindowHandle) {
    # Windows lets only the process with the last input take the foreground: a lone Alt press gives this script it.
    [YkRun.W]::keybd_event(0x12, 0, 0, [UIntPtr]::Zero); [YkRun.W]::keybd_event(0x12, 0, 2, [UIntPtr]::Zero)
    [void][YkRun.W]::SetForegroundWindow($p.MainWindowHandle)
    Start-Sleep 1
  }
  return $p
}
function Changed([string]$a, [string]$b) {
  $x = [System.Drawing.Bitmap]::FromFile($a); $y = [System.Drawing.Bitmap]::FromFile($b)
  try {
    $diff = 0; $tot = 0
    for ($j = 0; $j -lt $x.Height; $j += 4) { for ($i = 0; $i -lt $x.Width; $i += 4) { $tot++; if ($x.GetPixel($i, $j).ToArgb() -ne $y.GetPixel($i, $j).ToArgb()) { $diff++ } } }
    return [math]::Round(100.0 * $diff / $tot, 2)
  } finally { $x.Dispose(); $y.Dispose() }
}

try {
  $unpacked = Join-Path $yk 'unpacked'
  if (-not (Test-Path $unpacked)) { Expand-Archive (Join-Path $yk 'app.zip') $unpacked }
  $app = Join-Path $unpacked 'yakbd-gui-win-x64'
  $data = Join-Path $unpacked 'data'
  $exe = Join-Path $app 'yakbd-gui.exe'
  $cli = Join-Path $app 'yakbd.exe'
  $env:YAKBD_TESTDATA = $data
  $env:QT_FORCE_STDERR_LOGGING = '1'
  if (Test-Path $cli) { $env:YAKBD_CLI = $cli } else { Say 'FAIL' 'bundle-cli' "no yakbd.exe in $app (tst_cli would skip)" }

  # Facts about this desktop (never pass or fail).
  $dpi = [YkRun.W]::GetDpiForSystem()
  $scale = [int][math]::Round($dpi * 100.0 / 96)
  $anim = 0; [void][YkRun.W]::SystemParametersInfo(0x1042, 0, [ref]$anim, 0) # SPI_GETCLIENTAREAANIMATION
  $pers = Get-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize' -ErrorAction SilentlyContinue
  $os = Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion'
  Say 'INFO' 'desktop' ("Windows {0} build {1}.{2}, system dpi {3} ({4}%), animation effects {5}, transparency effects {6}" -f `
      $os.DisplayVersion, $os.CurrentBuildNumber, $os.UBR, $dpi, $scale, $(if ($anim) { 'on' } else { 'off' }), $pers.EnableTransparency)

  # 1. The widget tests: one line per test function.
  foreach ($t in Get-ChildItem $app -Filter 'tst_*.exe' | Sort-Object Name) {
    $n = $t.BaseName
    $txt = Join-Path $res "$n.txt"; $xml = Join-Path $res "$n.xml"
    Remove-Item $txt, $xml -ErrorAction SilentlyContinue
    # GUI tests on the real desktop; tst_appsettings checks the fallback for platforms that cannot switch the colour
    # scheme, so it runs offscreen (as on Linux); tests without a GUI do not take -platform.
    $platform = if ($n -eq 'tst_appsettings') { 'offscreen' } else { 'windows' }
    $r = Run $t.FullName @('-platform', $platform, '-o', "$txt,txt", '-o', "$xml,junitxml") (Join-Path $res "$n.log") $Timeout
    if ($r.Exit -ne -1 -and -not (Test-Path $xml) -and ((Get-Content (Join-Path $res "$n.log") -ErrorAction SilentlyContinue) -match "Unknown option: '-platform'")) {
      $r = Run $t.FullName @('-o', "$txt,txt", '-o', "$xml,junitxml") (Join-Path $res "$n.log") $Timeout
    }
    if ($r.Exit -eq -1) { Say 'FAIL' $n "timeout after $Timeout s"; continue }
    if (-not (Test-Path $xml)) { Say 'FAIL' $n "no results (exit $($r.Exit))"; continue }
    $failed = 0
    foreach ($c in ([xml](Get-Content -Raw $xml)).SelectNodes('//testcase')) {
      $case = "${n}::$($c.name)"
      $f = $c.SelectSingleNode('failure|error'); $s = $c.SelectSingleNode('skipped')
      if ($f) { $failed++; Say 'FAIL' $case (($f.message, $f.InnerText | Where-Object { $_ } | Select-Object -First 1) -replace '\s+', ' ') }
      elseif ($s) { Say 'SKIP' $case (($s.message, $s.InnerText | Where-Object { $_ } | Select-Object -First 1) -replace '\s+', ' ') }
      elseif ($c.name -notin 'initTestCase', 'cleanupTestCase') { Say 'PASS' $case }
    }
    if ($r.Exit -ne 0 -and $failed -eq 0) { Say 'FAIL' $n "exit $($r.Exit) without a failed test function (crash?)" }
    if ($n -eq 'tst_winshell') {
      $m = Select-String -Path $txt -Pattern 'mica (accepted|refused)|styles available|appearance (system|dark|light)|menu effects' | ForEach-Object { ($_.Line -replace '^QDEBUG|^QINFO|\s+:\s+\S+\(\)\s*', ' ').Trim() }
      if ($m) { Say 'INFO' 'shell' ($m -join '; ') }
    }
  }

  # 2. The editor itself: self-test without a window, then the Windows build steps through the window's functions.
  $layout = Join-Path $data 'latin-altgr-deadkeys.kbl.json'
  $r = Run $exe @('--self-test', $layout) (Join-Path $res 'selftest.txt') 120
  Check ($r.Exit -eq 0 -and ($r.Out -contains 'PASS')) 'editor-self-test' (($r.Out | Where-Object { $_ -match '^(ok|FAIL)' }) -join ' | ')
  $r = Run $exe @('--no-settings', '--build', (Join-Path $res 'build'), '--target', 'windows', (Join-Path $data 'windows-features.kbl.json')) (Join-Path $res 'build.log') 300
  $steps = @($r.Out | Where-Object { $_ -match '^check ' })
  foreach ($s in $steps) { $w = $s -split ' ', 5; Check ($w[3] -eq 'PASS') "editor-build-$($w[1])" ($w[4]) }
  if ($r.Exit -ne 0 -and -not ($steps | Where-Object { $_ -match ' FAIL ' })) { Say 'FAIL' 'editor-build' "exit $($r.Exit), $($steps.Count) steps" }

  # The window size of the grabs below: the screen less the taskbar, at most 1280x800.
  $w = [math]::Min(1280, [int](1600 * 96 / $dpi) - 40); $h = [math]::Min(800, [int](900 * 96 / $dpi) - 80)

  # 2b. The package layout (package\Editor: Qt in qt\ as a private assembly, the style plugin in
  #     qt\plugins\styles\; package\CLI\yakbd.exe) with a PATH of Windows only: Qt, the plugin and the CLI come
  #     from the package, the editor runs the winui3 style.
  $pkg = Join-Path $unpacked 'package\Editor'
  if (Test-Path (Join-Path $pkg 'yakbd-gui.exe')) {
    $pexe = Join-Path $pkg 'yakbd-gui.exe'
    $savedPath = $env:PATH; $savedCli = $env:YAKBD_CLI
    $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"; Remove-Item Env:YAKBD_CLI -ErrorAction SilentlyContinue
    try {
      $loose = @(Get-ChildItem (Join-Path $pkg '*.dll') | ForEach-Object { $_.Name })
      Check ($loose.Count -eq 0) 'package-no-dlls-beside-exe' "$($loose -join ', ')"
      $r = Run $pexe @('--self-test', $layout) (Join-Path $res 'package-selftest.txt') 120
      $want = '(' + (Join-Path $unpacked 'package\CLI\yakbd.exe') + ') validates'
      Check ($r.Exit -eq 0 -and ($r.Out -contains 'PASS') -and (($r.Out -join "`n").Contains($want))) 'package-self-test' (($r.Out | Where-Object { $_ -match '^(ok|FAIL)' }) -join ' | ')
      $png = Join-Path $shots "package-metadata-light-$scale.png"
      $r = Run $pexe @('--no-settings', '--size', "${w}x$h", '--grab', $png, '--grab-delay', '2500', '--page', 'metadata', (Join-Path $data 'windows-features.kbl.json')) "$png.log" 60
      $g = ($r.Out | Where-Object { $_ -like 'grab *' } | Select-Object -First 1)
      Check ($r.Exit -eq 0 -and "$g" -match ' saved$' -and "$g" -match ' style=winui3 ') 'package-style-winui3' "$g"
      $p = Start-Process -FilePath $pexe -ArgumentList @('--no-settings', '--size', '800x600', (Join-Path $data 'windows-features.kbl.json')) -PassThru
      Start-Sleep 6
      $mods = @((Get-Process -Id $p.Id).Modules | ForEach-Object { $_.FileName })
      Stop-Process -Id $p.Id -ErrorAction SilentlyContinue
      $qtdir = Join-Path $pkg 'qt\'
      $qtmods = @($mods | Where-Object { (Split-Path -Leaf $_) -like 'Qt6*.dll' })
      $outside = @($qtmods | Where-Object { -not $_.StartsWith($qtdir, 'OrdinalIgnoreCase') })
      Check ($qtmods.Count -gt 0 -and $outside.Count -eq 0) 'package-qt-from-qt-folder' "$($qtmods.Count) Qt modules; outside qt\: $($outside -join ', ')"
      $style = @($mods | Where-Object { (Split-Path -Leaf $_) -eq 'qwinui3style.dll' })
      Check ($style.Count -eq 1 -and $style[0].StartsWith((Join-Path $qtdir 'plugins\styles\'), 'OrdinalIgnoreCase')) 'package-style-plugin' "$($style -join ', ')"
    } finally { $env:PATH = $savedPath; if ($savedCli) { $env:YAKBD_CLI = $savedCli } }
  } else { Say 'SKIP' 'package' 'no package\Editor in the bundle' }

  # 3. Window grabs (the editor's own QWidget::grab) of three pages in light and dark (the Windows app setting).
  $pages = @(@{ Page = 'metadata'; File = 'windows-features.kbl.json' }, @{ Page = 'deadkeys'; File = 'latin-altgr-deadkeys.kbl.json' },
             @{ Page = 'windows'; File = 'windows-features.kbl.json' }, @{ Page = 'keyboard'; File = 'windows-features.kbl.json' })
  foreach ($mode in 'light', 'dark') {
    Theme $(if ($mode -eq 'light') { 1 } else { 0 })
    foreach ($pg in $pages) {
      $png = Join-Path $shots "$($pg.Page)-$mode-$scale.png"
      $r = Run $exe @('--no-settings', '--size', "${w}x$h", '--grab', $png, '--grab-delay', '2500', '--page', $pg.Page, (Join-Path $data $pg.File)) "$png.log" 60
      $g = ($r.Out | Where-Object { $_ -like 'grab *' } | Select-Object -First 1)
      $dark = if ($mode -eq 'dark') { 'dark=1' } else { 'dark=0' }
      Check ($r.Exit -eq 0 -and "$g" -match ' saved$' -and "$g" -match 'style=winui3' -and "$g" -match $dark) "grab-$($pg.Page)-$mode" "$g"
    }
    # The live window as Windows composes it (title bar, Mica or its fallback colour), and the File menu by real keys.
    if (-not $haveHost) { Say 'SKIP' "screen-$mode" 'no test runner helper (real key input, screen grabs)'; continue }
    $p = Start-Editor @('--no-settings', '--size', "${w}x$h", '--page', 'metadata', (Join-Path $data 'windows-features.kbl.json'))
    $active = [YkRun.W]::GetForegroundWindow() -eq $p.MainWindowHandle
    Check $active "screen-$mode-active" "editor window $($p.MainWindowHandle) in the foreground: $active"
    $before = Join-Path $res "screen-$mode-$scale.png"
    Save-Screen $before
    Invoke-Host 'keys 18+70' -NoWait # Alt+F through the keyboard device
    $sw = [Diagnostics.Stopwatch]::StartNew(); $k = 0
    while ($sw.ElapsedMilliseconds -lt 1500) {
      if ($mode -eq 'light') { Save-Screen (Join-Path $res ("menu-frame-$scale-{0:d2}-{1}ms.png" -f $k, $sw.ElapsedMilliseconds)); $k++ }
      else { Start-Sleep -Milliseconds 100 }
    }
    Wait-Host
    Start-Sleep 1
    $open = Join-Path $res "screen-$mode-$scale-file-menu.png"
    Save-Screen $open
    $pct = Changed $before $open
    Check ($pct -gt 0.3) "menu-opens-by-keys-$mode" "Alt+F: screen changed $pct% ($k frames)"
    Invoke-Host 'keys 27 27'
    Stop-Process -Id $p.Id -ErrorAction SilentlyContinue
    Start-Sleep 1
  }
  Theme 1

  # 4. Without the WinUI3Style plugin the editor falls back to Qt's windows11 style.
  $plugin = Join-Path $app 'styles\qwinui3style.dll'
  Rename-Item $plugin 'qwinui3style.dll.off'
  try {
    $png = Join-Path $shots "metadata-light-$scale-fallback.png"
    $r = Run $exe @('--no-settings', '--size', "${w}x$h", '--grab', $png, '--grab-delay', '2000', '--page', 'metadata', (Join-Path $data 'windows-features.kbl.json')) "$png.log" 60
    $g = ($r.Out | Where-Object { $_ -like 'grab *' } | Select-Object -First 1)
    Check ($r.Exit -eq 0 -and "$g" -match 'style=windows11') 'style-fallback-windows11' "$g"
  } finally { Rename-Item (Join-Path $app 'styles\qwinui3style.dll.off') 'qwinui3style.dll' }

  # 5. UI Automation smoke.
  $uia = Join-Path $res 'uia.txt'
  & powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $yk 'uia-smoke.ps1') -Exe $exe -Layout (Join-Path $data 'windows-features.kbl.json') -Out $uia
  if (Test-Path $uia) {
    foreach ($l in Get-Content $uia) { $kind, $rest = $l -split ' ', 2; $case, $detail = "$rest" -split '  ', 2; Say $kind "uia-$case" "$detail" }
  } else { Say 'FAIL' 'uia' 'uia-smoke.ps1 wrote no results' }

  # 6. High contrast: a contrast theme on, the editor takes Fusion with the system's contrast colours (no Mica).
  Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
namespace YkRun {
  [StructLayout(LayoutKind.Sequential)]
  public struct HighContrast { public uint cbSize; public uint dwFlags; public IntPtr lpszDefaultScheme; }
  public static class Hc {
    [DllImport("user32.dll", SetLastError = true)]
    static extern bool SystemParametersInfo(uint action, uint param, ref HighContrast value, uint ini);
    public static bool Set(bool on) {
      IntPtr scheme = Marshal.StringToHGlobalUni("High Contrast Black");
      try {
        var hc = new HighContrast { cbSize = (uint)Marshal.SizeOf(typeof(HighContrast)), dwFlags = on ? 1u : 0u,
                                    lpszDefaultScheme = scheme };
        return SystemParametersInfo(0x0043, hc.cbSize, ref hc, 3); // SPI_SETHIGHCONTRAST, update ini + broadcast
      } finally { Marshal.FreeHGlobal(scheme); }
    }
    public static bool On() {
      var hc = new HighContrast { cbSize = (uint)Marshal.SizeOf(typeof(HighContrast)) };
      return SystemParametersInfo(0x0042, hc.cbSize, ref hc, 0) && (hc.dwFlags & 1) != 0; // SPI_GETHIGHCONTRAST
    }
  }
}
'@
  $set = [YkRun.Hc]::Set($true)
  Start-Sleep 8
  $on = [YkRun.Hc]::On()
  Say 'INFO' 'contrast' "SPI_SETHIGHCONTRAST returned $set; high contrast on: $on"
  try {
    foreach ($pg in @(@{ Page = 'keyboard'; File = 'windows-features.kbl.json' }, @{ Page = 'metadata'; File = 'windows-features.kbl.json' })) {
      $png = Join-Path $shots "$($pg.Page)-contrast-$scale.png"
      $r = Run $exe @('--no-settings', '--size', "${w}x$h", '--grab', $png, '--grab-delay', '2500', '--page', $pg.Page, (Join-Path $data $pg.File)) "$png.log" 60
      $g = ($r.Out | Where-Object { $_ -like 'grab *' } | Select-Object -First 1)
      Check ($r.Exit -eq 0 -and "$g" -match ' saved$' -and "$g" -match 'style=fusion' -and "$g" -match 'contrast=1') "grab-$($pg.Page)-contrast" "$g"
    }
    if ($haveHost) {
      $p = Start-Editor @('--no-settings', '--size', "${w}x$h", '--page', 'keyboard', (Join-Path $data 'windows-features.kbl.json'))
      Save-Screen (Join-Path $res "screen-contrast-$scale.png")
      Stop-Process -Id $p.Id -ErrorAction SilentlyContinue
    }
  } finally {
    [void][YkRun.Hc]::Set($false)
    Start-Sleep 4
  }
} catch {
  Say 'FAIL' 'run.ps1' "$($_.Exception.Message) (line $($_.InvocationInfo.ScriptLineNumber))"
}
$lines.Add(("{0} passed, {1} failed, {2} skipped" -f $script:counts.PASS, $script:counts.FAIL, $script:counts.SKIP))
$lines | Set-Content (Join-Path $res 'summary.txt')
exit $(if ($script:counts.FAIL -gt 0) { 1 } else { 0 })
