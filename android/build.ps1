param(
    [string]$Sdk=$env:ANDROID_HOME,
    [string]$Jdk=$env:JAVA_HOME,
    [string]$Platform="android-36.1",
    [string]$BuildTools="36.0.0",
    [string]$Work=(Join-Path $PSScriptRoot "build"),
    [string]$Apk=(Join-Path $PSScriptRoot "build/InkCard-Android.apk"),
    [string]$Keystore,[string]$KeyAlias="androiddebugkey"
)
Set-StrictMode -Version Latest
$ErrorActionPreference="Stop"
if(-not $Sdk -or -not $Jdk){throw "Set ANDROID_HOME and JAVA_HOME."}
function Invoke-InkAndroidTool {
    param([string]$Program,[string[]]$Arguments)
    & $Program @Arguments
    if($LASTEXITCODE -ne 0){throw "Build failed in $Program ($LASTEXITCODE)"}
}
$manifest=Join-Path $PSScriptRoot "AndroidManifest.xml"
$extra=@("--extra-packages","dev.inkcard.tap")
$bt=Join-Path $Sdk "build-tools/$BuildTools"
$jar=Join-Path $Sdk "platforms/$Platform/android.jar"
$build=Join-Path $Work ("build-"+[guid]::NewGuid().ToString("N"))
$assets=Join-Path $build "assets"
$classes=Join-Path $build "classes"
$dex=Join-Path $build "dex"
$gen=Join-Path $build "gen"
$null=New-Item -ItemType Directory -Force -Path $classes,$dex,$gen,$assets,(Split-Path -Parent $Apk)
$oldJava=$env:JAVA_HOME
$oldPass=$env:INKTAP_PASS
try {
    $env:JAVA_HOME=$Jdk
    $frames=Join-Path $PSScriptRoot "../docs/assets/screens"
    foreach($name in "MiSans.txt","MiSans-Agreement.pdf"){
        Copy-Item -LiteralPath (Join-Path $PSScriptRoot "../firmware/licenses/$name") -Destination $assets
    }
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot "../LICENSE") -Destination "$assets/InkCard-LICENSE.txt"
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot "../web/src/id62r.webp") -Destination $assets
    foreach($name in 'directory','settings','refresh_options','guide','ha_wifi_setup','ha_wifi','link',
                    'forget_clients','pc_wait','purge_confirm','voice_settings','alt_menu','17settings','tag_menu','21status',
                    'air_ready','02photo','03voice','book_absent','05nose','06link','game_empty','hub_functions','alt_calibrated','07history',
                    'hub_settings','10offline','wake_button','chat_silent','wake_key_silent',
                    'gallery_orbit','08album','orbit_matte','orbit_print','orbit_reverse','frame_matte','frame_print','frame_reverse',
                    'lighthouse','lighthouse_list','lighthouse_first','lighthouse_next','lighthouse_end'){
        Copy-Item -LiteralPath (Join-Path $frames "$name.png") -Destination $assets
    }
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot "../examples/summit/G01.IGP") -Destination $assets
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot "../examples/frame/ridgeline.png") -Destination $assets
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot "../examples/reader/lighthouse.epub") -Destination $assets
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot "../web/src/folio.png") -Destination $assets
    Invoke-InkAndroidTool "$bt/aapt2.exe" @("compile","--dir","$PSScriptRoot/res","-o","$build/res.zip")
    $res=@("$build/res.zip")
    Invoke-InkAndroidTool "$bt/aapt2.exe" (@("link","-o","$build/app.apk","--manifest",$manifest,"-I",$jar,"-A",$assets,"--java",$gen)+$extra+$res)
    $inputDirs=@("$PSScriptRoot/src",$gen)
    $inputDirs+="$PSScriptRoot/link/src"
    $sources=Get-ChildItem -Path $inputDirs -Filter "*.java" -File -Recurse |Select-Object -ExpandProperty FullName
    Invoke-InkAndroidTool "$Jdk/bin/javac.exe" (@("-encoding","UTF-8","-source","8","-target","8","-Xlint:-options","-classpath",$jar,"-d",$classes)+@($sources))
    Invoke-InkAndroidTool "$Jdk/bin/jar.exe" @("cf","$build/classes.jar","-C",$classes,".")
    Invoke-InkAndroidTool "$bt/d8.bat" @("--release","--min-api","26","--lib",$jar,"--output",$dex,"$build/classes.jar")
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $zip=[IO.Compression.ZipFile]::Open("$build/app.apk",[IO.Compression.ZipArchiveMode]::Update)
    try {
        $null=[IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,"$dex/classes.dex","classes.dex")
    } finally {$zip.Dispose()}
    Invoke-InkAndroidTool "$bt/zipalign.exe" @("-f","-p","4","$build/app.apk","$build/aligned.apk")
    if(-not $Keystore){
        # Local test signing key only. Never ship it in the release archive.
        $Keystore=Join-Path $Work "tap-test.jks"
        $env:INKTAP_PASS="android"
        if(-not (Test-Path -LiteralPath $Keystore)){
            Invoke-InkAndroidTool "$Jdk/bin/keytool.exe" @("-genkeypair","-storetype","PKCS12","-keystore",$Keystore,
                "-alias",$KeyAlias,"-keyalg","RSA","-keysize","3072","-validity","3650",
                "-storepass:env","INKTAP_PASS","-keypass:env","INKTAP_PASS","-dname","CN=InkCard Local Test,O=InkCard")
        }
    }
    if(-not $env:INKTAP_PASS){throw "Pass INKTAP_PASS for the signing keystore"}
    Invoke-InkAndroidTool "$bt/apksigner.bat" @("sign","--ks",$Keystore,"--ks-key-alias",$KeyAlias,
        "--ks-pass","env:INKTAP_PASS","--key-pass","env:INKTAP_PASS","--v4-signing-enabled","false",
        "--out",$Apk,"$build/aligned.apk")
    Invoke-InkAndroidTool "$bt/apksigner.bat" @("verify","--verbose","--print-certs",$Apk)
    Invoke-InkAndroidTool "$bt/zipalign.exe" @("-c","4",$Apk)
    Invoke-InkAndroidTool "$bt/aapt2.exe" @("dump","permissions",$Apk)
    $digest=(Get-FileHash -LiteralPath $Apk -Algorithm SHA256).Hash.ToLowerInvariant()
    Write-Output "APK SHA-256 $digest"
} finally {
    $env:JAVA_HOME=$oldJava
    $env:INKTAP_PASS=$oldPass
}
