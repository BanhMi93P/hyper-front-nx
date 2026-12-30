param(
    [string]$RootDir = 'e:\!port\Hyper_Front_Offline',
    [int]$MaxConcurrency = 4,
    [int]$MaxRetries = 4
)

$ErrorActionPreference = 'Stop'
$tmpDir = Join-Path $RootDir '.tmp'
$remoteDir = Join-Path $RootDir 'data\remote'
$env:TEMP = $tmpDir
$env:TMP  = $tmpDir

New-Item -ItemType Directory -Force -Path $tmpDir, $remoteDir | Out-Null

$manifestUrl = 'https://raw.githubusercontent.com/zuzongdnt/hyper-front-offline-updates/main/stable-v2.json'
Write-Host "[dl] Fetching manifest: $manifestUrl"
$envObj = Invoke-RestMethod -Uri $manifestUrl -Headers @{ 'User-Agent' = 'HyperFrontNX/1.0' }
$payloadJson = [System.Text.Encoding]::UTF8.GetString([System.Convert]::FromBase64String($envObj.payload))
$payload = $payloadJson | ConvertFrom-Json

$manifestJson = [System.Text.Encoding]::UTF8.GetString([System.Convert]::FromBase64String($payload.data.manifest_b64))
$manifestPath = Join-Path $remoteDir 'manifest_v3_13_hotfix4.json'
[System.IO.File]::WriteAllText($manifestPath, $manifestJson, [System.Text.UTF8Encoding]::new($false))
$stableOut = Join-Path $remoteDir 'stable-v2.decoded.json'
[System.IO.File]::WriteAllText($stableOut, $payloadJson, [System.Text.UTF8Encoding]::new($false))

$manifest = $manifestJson | ConvertFrom-Json
$urlsMap = @{}
foreach ($prop in $payload.data.urls.PSObject.Properties) {
    $urlsMap[$prop.Name] = $prop.Value
}

$files = @($manifest.files)
$totalBytes = ($files | Measure-Object -Property size -Sum).Sum
Write-Host ("[dl] Release: {0} | Files: {1} | Total: {2:N2} MB" -f $manifest.release, $files.Count, ($totalBytes / 1MB))

$jobs = New-Object System.Collections.Generic.List[object]
$skipped = 0
foreach ($f in $files) {
    $relPath = $f.path -replace '/', '\'
    $dstPath = Join-Path $remoteDir $relPath
    $url = $urlsMap[$f.path]
    if (-not $url) {
        throw "Missing URL in stable-v2.json for $($f.path)"
    }
    $expectedHash = $f.sha256.ToLowerInvariant()
    $expectedSize = [int64]$f.size

    if ((Test-Path -LiteralPath $dstPath) -and ((Get-Item -LiteralPath $dstPath).Length -eq $expectedSize)) {
        $actual = (Get-FileHash -LiteralPath $dstPath -Algorithm SHA256).Hash.ToLowerInvariant()
        if ($actual -eq $expectedHash) {
            $skipped++
            continue
        }
    }

    $parent = Split-Path -Parent $dstPath
    if (-not (Test-Path -LiteralPath $parent)) {
        New-Item -ItemType Directory -Force -Path $parent | Out-Null
    }
    $jobs.Add([PSCustomObject]@{
        Path         = $f.path
        Dst          = $dstPath
        Url          = $url
        ExpectedSize = $expectedSize
        ExpectedHash = $expectedHash
    })
}

Write-Host "[dl] Already verified: $skipped | To download: $($jobs.Count)"

if ($jobs.Count -gt 0) {
    Add-Type -AssemblyName System.Net.Http
    $pool = [RunspaceFactory]::CreateRunspacePool(1, $MaxConcurrency)
    $pool.Open()

    $worker = {
        param($item, $tmpDir, $maxRetries)
        $handler = New-Object System.Net.Http.HttpClientHandler
        $handler.AllowAutoRedirect = $true
        $client = New-Object System.Net.Http.HttpClient($handler)
        $client.Timeout = [TimeSpan]::FromMinutes(10)
        $client.DefaultRequestHeaders.UserAgent.ParseAdd('HyperFrontNX/1.0')
        $partName = ($item.ExpectedHash.Substring(0, 16) + '_' + [System.IO.Path]::GetFileName($item.Dst) + '.part')
        $partPath = Join-Path $tmpDir $partName
        $lastErr = $null

        try {
            for ($attempt = 1; $attempt -le $maxRetries; $attempt++) {
                try {
                    if (Test-Path -LiteralPath $partPath) { Remove-Item -LiteralPath $partPath -Force }
                    $resp = $client.GetAsync($item.Url, [System.Net.Http.HttpCompletionOption]::ResponseHeadersRead).GetAwaiter().GetResult()
                    $resp.EnsureSuccessStatusCode() | Out-Null
                    $inStream = $resp.Content.ReadAsStreamAsync().GetAwaiter().GetResult()
                    $outStream = [System.IO.File]::Create($partPath)
                    $sha = [System.Security.Cryptography.SHA256]::Create()
                    $buf = New-Object byte[] (1024 * 1024)
                    $total = 0L
                    try {
                        while (($read = $inStream.Read($buf, 0, $buf.Length)) -gt 0) {
                            $outStream.Write($buf, 0, $read)
                            $sha.TransformBlock($buf, 0, $read, $null, 0) | Out-Null
                            $total += $read
                        }
                        $sha.TransformFinalBlock([byte[]]::new(0), 0, 0) | Out-Null
                    } finally {
                        $outStream.Dispose()
                        $inStream.Dispose()
                        $resp.Dispose()
                    }
                    $actualHash = ([System.BitConverter]::ToString($sha.Hash) -replace '-', '').ToLowerInvariant()
                    $sha.Dispose()
                    if ($total -ne $item.ExpectedSize) {
                        throw "Size mismatch: got $total expected $($item.ExpectedSize)"
                    }
                    if ($actualHash -ne $item.ExpectedHash) {
                        throw "SHA-256 mismatch: got $actualHash expected $($item.ExpectedHash)"
                    }
                    if (Test-Path -LiteralPath $item.Dst) { Remove-Item -LiteralPath $item.Dst -Force }
                    Move-Item -LiteralPath $partPath -Destination $item.Dst -Force
                    return [PSCustomObject]@{ Ok = $true; Path = $item.Path; Size = $total; Attempt = $attempt; Error = '' }
                } catch {
                    $lastErr = $_.Exception.Message
                    if (Test-Path -LiteralPath $partPath) { Remove-Item -LiteralPath $partPath -Force -ErrorAction SilentlyContinue }
                    Start-Sleep -Seconds ([Math]::Min(10, $attempt * 2))
                }
            }
            return [PSCustomObject]@{ Ok = $false; Path = $item.Path; Size = 0; Attempt = $maxRetries; Error = $lastErr }
        } finally {
            $client.Dispose()
            $handler.Dispose()
        }
    }

    $handles = New-Object System.Collections.Generic.List[object]
    foreach ($j in $jobs) {
        $ps = [PowerShell]::Create()
        $ps.RunspacePool = $pool
        [void]$ps.AddScript($worker).AddArgument($j).AddArgument($tmpDir).AddArgument($MaxRetries)
        $async = $ps.BeginInvoke()
        $handles.Add([PSCustomObject]@{ PS = $ps; Async = $async; Path = $j.Path; Size = $j.ExpectedSize })
    }

    $done = 0
    $failed = New-Object System.Collections.Generic.List[object]
    $dlBytes = 0L
    $sw = [System.Diagnostics.Stopwatch]::StartNew()

    $pending = New-Object System.Collections.Generic.List[object]
    $pending.AddRange($handles)
    while ($pending.Count -gt 0) {
        $progressed = $false
        for ($i = $pending.Count - 1; $i -ge 0; $i--) {
            $h = $pending[$i]
            if ($h.Async.IsCompleted) {
                $progressed = $true
                $res = $h.PS.EndInvoke($h.Async) | Select-Object -First 1
                $h.PS.Dispose()
                $pending.RemoveAt($i)
                $done++
                if ($res.Ok) {
                    $dlBytes += [int64]$res.Size
                    if (($done % 10 -eq 0) -or ($done -eq $jobs.Count) -or ($res.Size -ge 50MB)) {
                        $rate = if ($sw.Elapsed.TotalSeconds -gt 0.1) { ($dlBytes / 1MB) / $sw.Elapsed.TotalSeconds } else { 0 }
                        Write-Host ("[dl] {0}/{1} OK  {2} ({3:N2} MB) | {4:N1} MB/s" -f $done, $jobs.Count, $res.Path, ($res.Size / 1MB), $rate)
                    }
                } else {
                    Write-Host ("[dl/FAIL] {0} -> {1}" -f $res.Path, $res.Error) -ForegroundColor Red
                    $failed.Add($res)
                }
            }
        }
        if (-not $progressed) { Start-Sleep -Milliseconds 200 }
    }

    $pool.Close()
    $pool.Dispose()

    if ($failed.Count -gt 0) {
        Write-Host ("[dl] COMPLETED WITH {0} FAILURES" -f $failed.Count) -ForegroundColor Red
        exit 1
    }
}

Write-Host "[dl] ALL $($files.Count) FILES DOWNLOADED AND SHA-256 VERIFIED!"
