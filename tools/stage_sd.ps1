param(
    [string]$RootDir = 'e:\!port\Hyper_Front_Offline',
    [switch]$IncludeGameData
)

$ErrorActionPreference = 'Stop'
$env:TEMP = Join-Path $RootDir '.tmp'
$env:TMP  = Join-Path $RootDir '.tmp'

$apk = Join-Path $RootDir 'Hyper_Front_Offline_V3_13_Hotfix4.apk'
$dst = Join-Path $RootDir 'switch\Hyper-Front-nx'
$assetsDst = Join-Path $dst 'assets'
$obbDst = Join-Path $dst 'obb'
$filesDst = Join-Path $dst 'files'

New-Item -ItemType Directory -Force -Path $dst, $assetsDst, $obbDst, $filesDst, (Join-Path $dst 'logs'), (Join-Path $dst 'shader_cache'), (Join-Path $dst 'cache') | Out-Null

# 1. Copy user's startup.png (resized 1280x720)
$st = Join-Path $RootDir 'resources\startup.png'
if (Test-Path $st) {
    Copy-Item -Path $st -Destination (Join-Path $dst 'startup.png') -Force
    Write-Host "[stage] startup.png -> $dst\startup.png"
}

# 2. Extract libc++_shared.so & assets/UE4CommandLine.txt from APK
Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip = [System.IO.Compression.ZipFile]::OpenRead($apk)
try {
    $cppOut = Join-Path $dst 'libc++_shared.so'
    if (-not (Test-Path $cppOut)) {
        $e = $zip.GetEntry('lib/arm64-v8a/libc++_shared.so')
        [System.IO.Compression.ZipFileExtensions]::ExtractToFile($e, $cppOut, $true)
        Write-Host "[stage] Extracted libc++_shared.so ($( (Get-Item $cppOut).Length ) B)"
    }
    $cmdOut = Join-Path $assetsDst 'UE4CommandLine.txt'
    $eCmd = $zip.GetEntry('assets/UE4CommandLine.txt')
    if ($eCmd) {
        [System.IO.Compression.ZipFileExtensions]::ExtractToFile($eCmd, $cmdOut, $true)
        Write-Host "[stage] Extracted assets/UE4CommandLine.txt"
    }

    if ($IncludeGameData) {
        $obbOut = Join-Path $obbDst 'main.obb.png'
        if (-not (Test-Path $obbOut)) {
            Write-Host "[stage] Extracting assets/main.obb.png (1.95 GB)..."
            $eObb = $zip.GetEntry('assets/main.obb.png')
            [System.IO.Compression.ZipFileExtensions]::ExtractToFile($eObb, $obbOut, $true)
            Write-Host "[stage] Extracted main.obb.png"
        }
    }
} finally {
    $zip.Dispose()
}

# 3. Copy libUE4.so from data/staged
$ue4Src = Join-Path $RootDir 'data\staged\lib\arm64-v8a\libUE4.so'
$ue4Out = Join-Path $dst 'libUE4.so'
if ((Test-Path $ue4Src) -and -not (Test-Path $ue4Out)) {
    Copy-Item -Path $ue4Src -Destination $ue4Out -Force
    Write-Host "[stage] Copied libUE4.so ($( [math]::Round((Get-Item $ue4Out).Length / 1MB, 2) ) MB)"
}

# 4. Optional full game data staging (2.42 GB remote files)
if ($IncludeGameData) {
    $remote = Join-Path $RootDir 'data\remote'
    Write-Host "[stage] Copying data\remote -> $filesDst ..."
    Copy-Item -Path "$remote\InstalledContent" -Destination $filesDst -Recurse -Force
    Get-ChildItem $remote -File -Filter 'zuzong_*' | ForEach-Object {
        Copy-Item -Path $_.FullName -Destination $filesDst -Force
    }
    Write-Host "[stage] Full game data staged under $dst"
} else {
    Write-Host "[stage] Lightweight staging done (use -IncludeGameData to also stage 4.4 GB OBB + PAKs)."
}
