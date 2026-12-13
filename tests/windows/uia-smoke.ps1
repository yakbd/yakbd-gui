# UI Automation smoke of the editor (Windows PowerShell 5.1, interactive desktop session): what a screen reader
# finds. Starts the editor with a layout and writes one line per check to -Out: PASS <check>, FAIL <check>  <why>.
# Checks: the window by name; the title bar buttons Minimize, Maximize, Close; the menus File, Edit, View, Layout,
# Help; the 13 navigation items (rows scrolled out of view are brought in with End, as a keyboard user would); the
# Problems panel's tabs; the Keyboard page's key list (KeyQ selected through the SelectionItem pattern, then the key
# panel's text field has a name and the key's text); Preferences opens from the status bar and closes; closing an
# unedited layout asks nothing. ASCII only (PowerShell 5.1 reads ANSI).
param([Parameter(Mandatory)][string]$Exe, [Parameter(Mandatory)][string]$Layout, [Parameter(Mandatory)][string]$Out)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
$AE = [System.Windows.Automation.AutomationElement]
$CT = [System.Windows.Automation.ControlType]
$results = New-Object System.Collections.Generic.List[string]
function Check([bool]$ok, [string]$name, [string]$detail) {
  $results.Add($(if ($ok) { "PASS $name  $detail" } else { "FAIL $name  $detail" }))
}
function Find-All($root, $type) {
  $cond = New-Object System.Windows.Automation.PropertyCondition($AE::ControlTypeProperty, $type)
  return @($root.FindAll([System.Windows.Automation.TreeScope]::Descendants, $cond))
}
function Names($elements) { return @($elements | ForEach-Object { $_.Current.Name }) }
function Named($root, [string]$name, $type) {
  $c = New-Object System.Windows.Automation.AndCondition(
    (New-Object System.Windows.Automation.PropertyCondition($AE::NameProperty, $name)),
    (New-Object System.Windows.Automation.PropertyCondition($AE::ControlTypeProperty, $type)))
  return $root.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $c)
}
Add-Type -Namespace YkUia -Name W -MemberDefinition @'
[DllImport("user32.dll")] public static extern bool SetForegroundWindow(System.IntPtr h);
[DllImport("user32.dll")] public static extern System.IntPtr GetForegroundWindow();
[DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, System.UIntPtr extra);
'@
# A key press for the focused widget of the editor (the window is brought to the foreground first).
function Key([byte]$vk) {
  if ([YkUia.W]::GetForegroundWindow() -ne $p.MainWindowHandle) {
    # Only the process with the last input may take the foreground: a lone Alt gives it this script. Never when the
    # editor is in front already (Alt would move the focus to its menu bar).
    [YkUia.W]::keybd_event(0x12, 0, 0, [UIntPtr]::Zero); [YkUia.W]::keybd_event(0x12, 0, 2, [UIntPtr]::Zero)
    [void][YkUia.W]::SetForegroundWindow($p.MainWindowHandle)
    Start-Sleep -Milliseconds 300
  }
  [YkUia.W]::keybd_event($vk, 0, 0, [UIntPtr]::Zero); [YkUia.W]::keybd_event($vk, 0, 2, [UIntPtr]::Zero)
  Start-Sleep -Milliseconds 700
}

# One block of checks: an exception fails that block only and leaves what it saw in uia-dump.txt.
$dump = Join-Path (Split-Path $Out) 'uia-dump.txt'
function Step([string]$name, [scriptblock]$body) {
  try { & $body } catch {
    Check $false $name "$($_.Exception.Message) (line $($_.InvocationInfo.ScriptLineNumber))"
    try {
      Add-Content $dump "== $name"
      foreach ($e in @($win.FindAll([System.Windows.Automation.TreeScope]::Descendants, [System.Windows.Automation.Condition]::TrueCondition))) {
        $pats = ($e.GetSupportedPatterns() | ForEach-Object { $_.ProgrammaticName -replace 'PatternIdentifiers.Pattern', '' }) -join ','
        Add-Content $dump ("{0} '{1}' [{2}]" -f $e.Current.ControlType.ProgrammaticName, $e.Current.Name, $pats)
      }
    } catch {}
  }
}

$p = $null
try {
  $p = Start-Process -FilePath $Exe -ArgumentList '--no-settings', "`"$Layout`"" -PassThru -WorkingDirectory (Split-Path $Exe)
  for ($i = 0; $i -lt 75 -and $p.MainWindowHandle -eq 0; $i++) { Start-Sleep -Milliseconds 200; $p.Refresh() }
  Start-Sleep 2
  $win = $AE::FromHandle($p.MainWindowHandle)
  $title = $win.Current.Name
  Check ($title -like '*YAKBD Editor') 'window' "name '$title'"

  Step 'window-parts' {
    $buttons = Names (Find-All $win $CT::Button)
    foreach ($b in 'Minimize', 'Maximize', 'Close') {
      Check ($buttons -contains $b) "title-bar-$($b.ToLower())" "buttons: $($buttons -join ', ')"
    }
    $menus = Names (Find-All $win $CT::MenuItem)
    foreach ($m in 'File', 'Edit', 'View', 'Layout', 'Help') {
      Check ($menus -contains $m) "menu-$($m.ToLower())" "menu items: $($menus -join ', ')"
    }
  }

  Step 'navigation' {
    $want = 'Keyboard', 'Touch Layout', 'Dead Keys', 'Metadata', 'Behaviour', 'Windows Target', 'macOS Target', 'Linux Target',
            'Android Target', 'iOS Target', 'ChromeOS, Keyman', 'QMK, Kanata', 'Other Targets', 'JSON'
    $cond = New-Object System.Windows.Automation.PropertyCondition($AE::NameProperty, 'Sections')
    $list = $win.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $cond)
    if (-not $list) {
      Check $false 'navigation' 'no element named Sections'
    } else {
      $items = Names (Find-All $list $CT::ListItem)
      $prefix = $items.Count -gt 0 -and ($items -join '|') -eq (($want | Select-Object -First $items.Count) -join '|')
      $seen = @($items)
      if (@($want | Where-Object { $seen -notcontains $_ }).Count -gt 0) {
        # Qt exposes only the rows in view (a small screen, 150 %): End brings the last ones in, as for a keyboard user.
        $list.SetFocus(); Key 0x23
        $seen += Names (Find-All $list $CT::ListItem)
        $list.SetFocus(); Key 0x24
      }
      $missing = @($want | Where-Object { $seen -notcontains $_ })
      Check ($prefix -and $missing.Count -eq 0) 'navigation' "$($items.Count) of 13 in view at first, in order: $prefix; missing: $($missing -join ', ')"
    }
  }

  Step 'problems-tabs' {
    # The Problems panel's tabs.
    $tabs = Names (Find-All $win $CT::TabItem)
    foreach ($t in 'Problems', 'Losses', 'Defaults', 'All', 'Output') {
      Check (@($tabs | Where-Object { $_ -like "$t*" }).Count -gt 0) "problems-tab-$($t.ToLower())" "tab items: $($tabs -join ', ')"
    }
  }

  Step 'keyboard' {
    # The Keyboard page: a list of keys; KeyQ selected through UI Automation shows in the key panel.
    $deck = Named $win 'Keyboard' $CT::List
    if (-not $deck) {
      Check $false 'keyboard-list' 'no list named Keyboard'
    } else {
      $keys = Find-All $deck $CT::ListItem
      $q = @($keys | Where-Object { $_.Current.Name -like 'KeyQ*' }) | Select-Object -First 1
      Check ($keys.Count -gt 20 -and $q) 'keyboard-list' "$($keys.Count) keys; KeyQ: '$(if ($q) { $q.Current.Name })'"
      if ($q) {
        $sel = $q.GetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern)
        $sel.Select()
        Start-Sleep 1
        Check ($sel.Current.IsSelected) 'keyboard-select-key' 'KeyQ selected through the SelectionItem pattern'
        $text = Named $win 'Text the key types' $CT::Edit
        $value = if ($text) { $text.GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern).Current.Value } else { '' }
        Check ($text -and $value -eq ($q.Current.Name -replace '^KeyQ, ', '')) 'key-panel-field' "field 'Text the key types' = '$value'"
      }
    }
  }

  Step 'preferences' {
    # Preferences from the status bar's yakbd button, a window of its own, closed again.
    $cliButton = @(Find-All $win $CT::Button | Where-Object { $_.Current.Name -like 'yakbd*' }) | Select-Object -First 1
    if (-not $cliButton) {
      Check $false 'preferences' 'no status bar button named yakbd...'
    } else {
      $cliButton.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
      $prefs = $null
      for ($i = 0; $i -lt 20 -and -not $prefs; $i++) {
        Start-Sleep -Milliseconds 300
        $c = New-Object System.Windows.Automation.AndCondition(
          (New-Object System.Windows.Automation.PropertyCondition($AE::ProcessIdProperty, $p.Id)),
          (New-Object System.Windows.Automation.PropertyCondition($AE::NameProperty, 'Preferences')))
        # A window the editor owns: UI Automation lists it under the desktop or under its owner.
      $prefs = $AE::RootElement.FindFirst([System.Windows.Automation.TreeScope]::Children, $c)
      if (-not $prefs) { $prefs = Named $win 'Preferences' $CT::Window }
      }
      $path = if ($prefs) { Named $prefs 'Path of yakbd' $CT::Edit }
    if (-not $prefs) {
      $c = New-Object System.Windows.Automation.PropertyCondition($AE::ProcessIdProperty, $p.Id)
      $results.Add("INFO preferences-windows  " + ((Names $AE::RootElement.FindAll([System.Windows.Automation.TreeScope]::Children, $c)) -join ', ') + "; inside: " + ((Names (Find-All $win $CT::Window)) -join ', '))
    }
      Check ($prefs -and $path) 'preferences' "window: $([bool]$prefs), field 'Path of yakbd': $([bool]$path)"
      if ($prefs) { $prefs.GetCurrentPattern([System.Windows.Automation.WindowPattern]::Pattern).Close(); Start-Sleep 1 }
    }
  }

  # An unedited layout closes at once (no unsaved-changes question).
  [void]$p.CloseMainWindow()
  Check ($p.WaitForExit(10000)) 'close-unedited' 'the window closed within 10 s'
} catch {
  Check $false 'script' "$($_.Exception.Message) (line $($_.InvocationInfo.ScriptLineNumber))"
} finally {
  if ($p -and -not $p.HasExited) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue }
  $results | Set-Content $Out
}
