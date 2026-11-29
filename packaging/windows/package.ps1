# The editor's Windows payload for one architecture, the contents of the install folder YAKBD\Editor\: yakbd-gui.exe,
# qt.conf and the licence texts, with Qt, its plugins (the WinUI3Style plugin among them) and the Visual C++
# runtime in the subfolder qt\ (a private side-by-side assembly; the build needs -DYAKBD_QT_SUBFOLDER=ON). The
# editor finds the CLI at ..\CLI\yakbd.exe, which the installer puts there with the CLI's own LICENSE and NOTICE.
# Run in a Visual Studio developer shell of the target architecture (for VCToolsRedistDir).
#   pwsh packaging/windows/package.ps1 -Build build -Arch x64|arm64 -Out dist -WinUI3Style <qwinui3style.dll>
# Writes <Out>\payload-<Arch>\.
param(
  [Parameter(Mandatory)] [string] $Build,
  [Parameter(Mandatory)] [ValidateSet("x64", "arm64")] [string] $Arch,
  [Parameter(Mandatory)] [string] $Out,
  [Parameter(Mandatory)] [string] $WinUI3Style,
  [string] $VcRedist = $env:VCToolsRedistDir
)
$ErrorActionPreference = "Stop"
$Build = (Resolve-Path $Build).Path
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$Out = (Resolve-Path $Out).Path
$stage = Join-Path $Out "payload-$Arch"
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }

# 1. Qt's deployment script (windeployqt): Qt DLLs and plugins next to the exe.
cmake --install $Build --prefix $stage
if ($LASTEXITCODE -ne 0) { throw "cmake --install failed" }
# If the deployment script still put the DLLs into bin\, flatten: everything beside yakbd-gui.exe.
if (Test-Path (Join-Path $stage "bin/Qt6Core.dll")) {
  Get-ChildItem (Join-Path $stage "bin") | Move-Item -Destination $stage -Force
  Remove-Item (Join-Path $stage "bin") -Recurse -Force
  Set-Content -Encoding ascii (Join-Path $stage "qt.conf") "[Paths]`r`nPrefix = .`r`n"
}
if (-not (Test-Path (Join-Path $stage "Qt6Core.dll")) -or -not (Test-Path (Join-Path $stage "yakbd-gui.exe"))) {
  throw "the install is not flat: yakbd-gui.exe and Qt6Core.dll must be in one folder"
}
# The WinUI3Style widget style (LGPL-2.1) is its own plugin, qwinui3style.dll, built from the pinned source by
# tools/winui3style.cmake and loaded at run time by its key; the editor never links it. Qt's own modern Windows
# style (qmodernwindowsstyle.dll, from the deployment) stays as the fallback.
if (-not (Test-Path $WinUI3Style)) { throw "no WinUI3Style plugin at $WinUI3Style (tools/winui3style.cmake builds it)" }
New-Item -ItemType Directory -Force -Path (Join-Path $stage "plugins/styles") | Out-Null
Copy-Item $WinUI3Style (Join-Path $stage "plugins/styles/qwinui3style.dll")
# Only what the editor uses: Qt Widgets (raster: no shader compiler, no software OpenGL), no network code, SVG and
# ICO images only.
$unused = "Qt6Test.dll", "plugins/tls", "plugins/networkinformation", "plugins/generic",
  "plugins/imageformats/qjpeg.dll", "plugins/imageformats/qgif.dll",
  "dxcompiler.dll", "dxil.dll", "d3dcompiler_47.dll", "opengl32sw.dll"
foreach ($u in $unused) { Remove-Item -Recurse -Force -ErrorAction SilentlyContinue (Join-Path $stage $u) }
foreach ($p in "platforms/qwindows.dll", "styles/qwinui3style.dll", "styles/qmodernwindowsstyle.dll",
               "iconengines/qsvgicon.dll", "imageformats/qsvg.dll", "imageformats/qico.dll") {
  if (-not (Test-Path (Join-Path $stage "plugins/$p"))) { throw "the payload lacks plugins/$p" }
}

# 2. The Visual C++ runtime DLLs the payload imports, app-local (Microsoft's redistributable files, from the build's
#    own toolset); dumpbin lists every import, so a DLL nobody imports is not shipped.
$crt = Get-ChildItem -Directory (Join-Path $VcRedist $Arch) -Filter "Microsoft.VC*.CRT" | Select-Object -First 1
if (-not $crt) { throw "no Visual C++ runtime in $VcRedist\$Arch (run in a Visual Studio developer shell)" }
$available = @{}
Get-ChildItem (Join-Path $crt.FullName "*.dll") | ForEach-Object { $available[$_.Name.ToLower()] = $_.FullName }
$needed = @{}
$queue = [System.Collections.Generic.Queue[string]]::new()
Get-ChildItem -Recurse -File $stage -Include *.dll, *.exe | ForEach-Object { $queue.Enqueue($_.FullName) }
while ($queue.Count -gt 0) {
  $file = $queue.Dequeue()
  foreach ($line in (& dumpbin /nologo /dependents $file)) {
    $dll = $line.Trim().ToLower()
    if ($available.ContainsKey($dll) -and -not $needed.ContainsKey($dll)) {
      $needed[$dll] = $true
      $queue.Enqueue($available[$dll])
    }
  }
}
foreach ($dll in $needed.Keys) { Copy-Item $available[$dll] $stage }
Write-Host "Visual C++ runtime from $($crt.FullName): $(($needed.Keys | Sort-Object) -join ', ')"

# 2b. Qt, its plugins and the runtime into the subfolder qt\, so that the install folder holds only
#     yakbd-gui.exe, qt.conf and the licences. The DLLs become a private side-by-side assembly named "qt": the exe
#     (built with YAKBD_QT_SUBFOLDER) declares it in its manifest, and Windows looks for a private assembly in
#     <exe folder>\<assembly name>\ (Microsoft Learn, "Assembly Searching Sequence"), so no PATH is needed. qt.conf
#     points Qt at qt\plugins.
$qt = Join-Path $stage "qt"
New-Item -ItemType Directory -Force -Path $qt | Out-Null
Get-ChildItem (Join-Path $stage "*.dll") | Move-Item -Destination $qt
Move-Item (Join-Path $stage "plugins") (Join-Path $qt "plugins")
$asmArch = if ($Arch -eq "x64") { "amd64" } else { "arm64" }  # PowerShell names ignore case: not $arch
$files = (Get-ChildItem (Join-Path $qt "*.dll") | Sort-Object Name | ForEach-Object { "  <file name=`"$($_.Name)`"/>" }) -join "`r`n"
Set-Content -Encoding utf8 (Join-Path $qt "qt.manifest") @"
<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<assembly xmlns="urn:schemas-microsoft-com:asm.v1" manifestVersion="1.0">
  <assemblyIdentity type="win32" name="qt" version="6.12.1.0" processorArchitecture="$asmArch"/>
$files
</assembly>
"@
Set-Content -Encoding ascii (Join-Path $stage "qt.conf") "[Paths]`r`nPrefix = qt`r`n"
Write-Host "qt\: $((Get-ChildItem (Join-Path $qt '*.dll')).Count) DLLs in the private assembly"

# 3. Licences: ours, Qt's (LGPL) and the other texts NOTICE names.
$docs = Join-Path $stage "licenses"
New-Item -ItemType Directory -Force -Path $docs | Out-Null
Copy-Item LICENSE, NOTICE $stage
Copy-Item third_party/licenses/* $docs
foreach ($bad in "yakbd.exe", "setup.exe") {
  if (Test-Path (Join-Path $stage $bad)) { throw "the payload must not contain $bad" }
}
$files = Get-ChildItem -Recurse -File $stage
Write-Host "payload-${Arch}: $($files.Count) files, $([math]::Round(($files | Measure-Object Length -Sum).Sum / 1MB, 1)) MB"
