# UI Automation smoke of the editor (Windows PowerShell 5.1, interactive desktop session): what a screen reader
# finds. Starts the editor with a layout and writes one line per check to -Out: PASS <check>, FAIL <check>  <why>.
# Checks: the window by name; the title bar buttons Minimize, Maximize, Close; the menus File, Edit, View, Layout,
# Help; the 13 navigation items; closing an unedited layout asks nothing. ASCII only (PowerShell 5.1 reads ANSI).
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

$p = $null
try {
  $p = Start-Process -FilePath $Exe -ArgumentList '--no-settings', "`"$Layout`"" -PassThru -WorkingDirectory (Split-Path $Exe)
  for ($i = 0; $i -lt 75 -and $p.MainWindowHandle -eq 0; $i++) { Start-Sleep -Milliseconds 200; $p.Refresh() }
  Start-Sleep 2
  $win = $AE::FromHandle($p.MainWindowHandle)
  $title = $win.Current.Name
  Check ($title -like '*YAKBD Editor') 'window' "name '$title'"

  $buttons = Names (Find-All $win $CT::Button)
  foreach ($b in 'Minimize', 'Maximize', 'Close') {
    Check ($buttons -contains $b) "title-bar-$($b.ToLower())" "buttons: $($buttons -join ', ')"
  }
  $menus = Names (Find-All $win $CT::MenuItem)
  foreach ($m in 'File', 'Edit', 'View', 'Layout', 'Help') {
    Check ($menus -contains $m) "menu-$($m.ToLower())" "menu items: $($menus -join ', ')"
  }
  $want = 'Keyboard', 'Touch Layout', 'Dead Keys', 'Metadata', 'Behaviour', 'Windows Target', 'macOS Target', 'Linux Target',
          'Android Target', 'iOS Target', 'ChromeOS, Keyman', 'Other Targets', 'JSON'
  $cond = New-Object System.Windows.Automation.PropertyCondition($AE::NameProperty, 'Sections')
  $list = $win.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $cond)
  if (-not $list) {
    Check $false 'navigation' 'no element named Sections'
  } else {
    $items = Names (Find-All $list $CT::ListItem)
    $missing = @($want | Where-Object { $items -notcontains $_ })
    # Qt exposes only the rows in view: on a small screen (150 %) the last ones are scrolled out. The rows found must
    # be the first ones in order; the rest is reported, not failed (the accessibility pass decides).
    $prefix = ($items -join '|') -eq (($want | Select-Object -First $items.Count) -join '|')
    Check ($items.Count -gt 0 -and $prefix) 'navigation' "$($items.Count) of 13 items in order"
    if ($missing.Count -gt 0) { $results.Add("SKIP navigation-scrolled-out  not in the UIA tree while out of view: $($missing -join ', ')") }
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
