[CmdletBinding()]
param([string]$Output = (Join-Path $PSScriptRoot '../out/InkBle.exe'))
$ErrorActionPreference = 'Stop'
$fx = Join-Path $env:WINDIR 'Microsoft.NET/Framework64/v4.0.30319'
$sdk = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Windows Kits/10/UnionMetadata'
$winmd = Get-ChildItem -LiteralPath $sdk -Directory |
  Where-Object {$_.Name -match '^10\.0\.\d+\.0$'} |
  Sort-Object {[version]$_.Name} -Descending |
  ForEach-Object {Join-Path $_.FullName 'Windows.winmd'} |
  Where-Object {Test-Path -LiteralPath $_} | Select-Object -First 1
if (!$winmd) {throw 'Install Windows 10/11 SDK with Windows.winmd'}
$exe = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Output)
[void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($exe))
& "$fx/csc.exe" /nologo /target:exe /platform:x64 /optimize+ "/out:$exe" "/reference:$winmd" `
  "/reference:$fx\System.Runtime.dll" "/reference:$fx\System.Runtime.WindowsRuntime.dll" `
  "/reference:$fx\System.Runtime.InteropServices.WindowsRuntime.dll" "$PSScriptRoot\InkBle.cs"
if ($LASTEXITCODE) { throw 'BLE adapter compile failed' }
