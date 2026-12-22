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
  & $tool.Source --input tools/icon/InkCard.rc --output-format coff --output inkcard_windows_amd64.syso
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
    & go test -timeout 12m ./...
    & go build -trimpath -buildvcs=false -ldflags '-s -w' -o out/Manager-check.exe .
    & ./out/Manager-check.exe --manager-test
    & ./out/Manager-check.exe --self-test
  }
  & go build -trimpath -buildvcs=false -ldflags '-s -w -H=windowsgui' -o out/InkCard.exe .
  $files = @('licenses/MiSans.txt','licenses/MiSans-Agreement.pdf','out/InkCard.exe','out/InkBle.exe','THIRD_PARTY.txt','../web/public/WEB_LICENSES.txt','../LICENSE')
  Compress-Archive -LiteralPath $files -DestinationPath out/InkCard-Windows-x64.zip -Force
  Get-FileHash -LiteralPath out/InkCard-Windows-x64.zip
} finally {
  $env:CGO_ENABLED = $before
  Pop-Location
}
