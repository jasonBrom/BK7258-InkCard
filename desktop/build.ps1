#Requires -Version 7.2
[CmdletBinding()]
param([switch]$Offline,[switch]$SkipTests,[switch]$SkipFrontend)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
Set-StrictMode -Version Latest
$before = $env:CGO_ENABLED
Push-Location $PSScriptRoot
try {
  $env:CGO_ENABLED = '0'
  [void][IO.Directory]::CreateDirectory((Join-Path $PSScriptRoot 'out'))
  # GNU windres writes the single .rsrc section expected by the Go linker.
  $tool=Get-Command 'windres.exe' -ErrorAction SilentlyContinue
  if (!$tool) {throw 'Add a current 64-bit MinGW-w64 windres to PATH.'}
  # Use the Windows SDK resource compiler where available. This avoids a
  # second C compiler process and its scratch directory on managed Windows.
  $sdk = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Windows Kits/10'
  $version = Get-ChildItem (Join-Path $sdk 'bin') -Directory -ErrorAction SilentlyContinue |
    Where-Object { $_.Name -match '^10\.0\.\d+\.0$' } |
    Sort-Object { [version]$_.Name } -Descending |
    Where-Object {
      (Test-Path (Join-Path $_.FullName 'x64/rc.exe')) -and
      (Test-Path (Join-Path $sdk "Include/$($_.Name)/um/windows.h")) -and
      (Test-Path (Join-Path $sdk "Include/$($_.Name)/shared/winapifamily.h"))
    } | Select-Object -First 1 -ExpandProperty Name
  if ($version) {
    & "$sdk/bin/$version/x64/rc.exe" /nologo /l 0x409 /I "$sdk/Include/$version/um" /I "$sdk/Include/$version/shared" /fo out/InkCard.res tools/icon/InkCard.rc
    if ($LASTEXITCODE) {throw 'Windows SDK icon compilation failed.'}
    & $tool.Source --input-format res --input out/InkCard.res --output-format coff --output inkcard_windows_amd64.syso
  } else {
    & $tool.Source --input tools/icon/InkCard.rc --output-format coff --output inkcard_windows_amd64.syso
  }
  if ($LASTEXITCODE) {throw 'Windows icon compilation failed.'}
  & "$PSScriptRoot/bluetooth/build.ps1"
  if (!$SkipFrontend) {
    Push-Location ../web
    try {
      if (!$Offline) {& npm.cmd ci}
      if (!$SkipTests) {& npm.cmd test}
      & npm.cmd run desktop
    } finally {Pop-Location}
  }
  if (!(Test-Path -LiteralPath 'frontend/index.html')) {throw 'Missing embedded frontend.'}
  if (!$SkipTests) {
    # The lab exercises many tiny files. Re-running the tests takes less
    # time here than recording and hashing their inputs for go test's cache.
    & go test -count=1 -timeout 12m ./...
    & go build -trimpath -buildvcs=false -ldflags '-s -w' -o out/Manager-check.exe .
    & ./out/Manager-check.exe --manager-test
    & ./out/Manager-check.exe --self-test
  }
  & go build -trimpath -buildvcs=false -ldflags '-s -w -H=windowsgui' -o out/InkCard.exe .
  & go build -trimpath -buildvcs=false -ldflags '-s -w' -o out/InkMeter.exe ./cmd/inkmeter
  Compress-Archive -LiteralPath @('out/InkMeter.exe','out/InkBle.exe','../docs/pc-monitor.md','THIRD_PARTY.txt','../LICENSE') -DestinationPath out/InkMeter-Windows-x64.zip -Force
  $files = @('out/InkMeter.exe','licenses/MiSans.txt','licenses/MiSans-Agreement.pdf','out/InkCard.exe','out/InkBle.exe','THIRD_PARTY.txt','../web/public/WEB_LICENSES.txt','../LICENSE')
  Compress-Archive -LiteralPath $files -DestinationPath out/InkCard-Windows-x64.zip -Force
  # The two ZIPs are also used offline. Keep the picture next to the InkMeter guide.
  foreach ($name in 'InkCard', 'InkMeter') {
    $zip = [IO.Compression.ZipFile]::Open((Resolve-Path "out/$name-Windows-x64.zip").Path, 'Update')
    try {
      foreach ($entry in 'pc-monitor.md', 'assets/inkmeter.png') {
        if (-not $zip.GetEntry($entry)) {
          [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, (Resolve-Path "../docs/$entry").Path, $entry)
        }
      }
    } finally { $zip.Dispose() }
  }
  Get-FileHash -LiteralPath out/InkCard-Windows-x64.zip
} finally {
  $env:CGO_ENABLED = $before
  Pop-Location
}
