param(
    [Parameter(Mandatory=$true)][string]$Image,
    [Parameter(Mandatory=$true)][ValidatePattern('^[a-fA-F0-9]{64}$')][string]$ImageSha256,
    [Parameter(Mandatory=$true)][ValidatePattern('^[a-fA-F0-9]{64}$')][string]$DiskIdentitySha256,
    [string]$RecoveryEvidence,
    [switch]$ValidateOnly
)
$ErrorActionPreference = 'Stop'
$capacity = 7948206080L
$length = 2197815296L
if ($RecoveryEvidence) {
    $evidence = (Resolve-Path -LiteralPath $RecoveryEvidence).Path
    $rawCapture = Join-Path $evidence 'card-postboot.img'
    $captureReceipt = Get-Content -LiteralPath (Join-Path $evidence 'raw-capture.json') -Raw | ConvertFrom-Json
    if ($captureReceipt.physical_access -ne 'read-only' -or $captureReceipt.bytes -ne $capacity -or
        (Get-Item -LiteralPath $rawCapture).Length -ne $capacity -or
        (Get-FileHash -LiteralPath $rawCapture -Algorithm SHA256).Hash -ne $captureReceipt.sha256) {
        throw 'The full failed-boot capture is absent or does not match its verification receipt.'
    }
    $expectedReader = Get-Content -LiteralPath (Join-Path $evidence 'card-reader.sha256')
}

function Get-AuthorizedCard {
    $cards = @(Get-Disk | Where-Object { $_.Size -eq $capacity -and $_.BusType -eq 'USB' })
    if ($cards.Count -ne 1) { throw 'The disposable USB card is absent or ambiguous.' }
    $disk = $cards[0]
    if ($disk.FriendlyName -ne 'Generic- SD/MMC' -or $disk.IsBoot -ne $false -or
        $disk.IsSystem -ne $false -or $disk.IsReadOnly -ne $false -or $disk.IsOffline -ne $false -or
        $disk.HealthStatus -ne 'Healthy' -or $disk.PartitionStyle -ne 'MBR' -or
        $disk.LogicalSectorSize -ne 512 -or -not $disk.UniqueId -or -not $disk.SerialNumber -or -not $disk.Path) {
        throw 'The observed card model, layout, or safety flags do not match.'
    }
    $parts = @(Get-Partition -DiskNumber $disk.Number)
    $parts = @($parts | Sort-Object PartitionNumber)
    if ($parts.Count -lt 1 -or $parts[0].MbrType -ne 12 -or $parts[0].DriveLetter -notmatch '^[A-Z]$') {
        throw 'The expected FAT32 boot partition is missing.'
    }
    if ($RecoveryEvidence) {
        if ($parts.Count -ne 3 -or $parts[0].Offset -ne 16777216 -or $parts[0].Size -ne 2147483648 -or
            $parts[1].Offset -ne 2164260864 -or $parts[1].Size -ne 1056965120 -or $parts[1].MbrType -ne 131 -or
            $parts[1].DriveLetter -match '^[A-Z]$' -or $parts[2].Offset -ne 3238002688 -or
            $parts[2].Size -ne 4710203392 -or $parts[2].MbrType -ne 7 -or
            $parts[2].DriveLetter -notmatch '^[A-Z]$') {
            throw 'The expanded card no longer matches the captured partition geometry.'
        }
        $games = $parts[2] | Get-Volume
        if ($games.FileSystemLabel -ne 'GAMES' -or $games.FileSystem -ne 'exFAT') {
            throw 'The captured exFAT GAMES volume is missing.'
        }
    } elseif ($parts.Count -ne 1) {
        throw 'A card with expanded partitions requires a verified recovery capture.'
    }
    if (($parts[0] | Get-Volume).FileSystem -ne 'FAT32') { throw 'The card volume is not FAT32.' }
    $letter = [string]$parts[0].DriveLetter
    $logical = Get-CimInstance -ClassName Win32_LogicalDisk -Filter "DeviceID='${letter}:'"
    if (-not $logical.VolumeSerialNumber) { throw 'Windows did not return a FAT32 volume serial.' }
    $binding = [Text.Encoding]::UTF8.GetBytes((@($disk.UniqueId, $disk.SerialNumber, $disk.Path,
        $parts[0].Offset, $logical.VolumeSerialNumber) -join '|'))
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        $fingerprint = [BitConverter]::ToString($sha.ComputeHash($binding)).Replace('-', '')
        $reader = [Text.Encoding]::UTF8.GetBytes((@($disk.UniqueId, $disk.SerialNumber, $disk.Path) -join '|'))
        $readerHash = [BitConverter]::ToString($sha.ComputeHash($reader)).Replace('-', '')
    }
    finally { $sha.Dispose() }
    if ($fingerprint -ne $DiskIdentitySha256) { throw 'The physical reader and FAT32 volume binding differs.' }
    if ($RecoveryEvidence -and $readerHash -ne $expectedReader) { throw 'The reader differs from the preserved evidence.' }
    if (-not $RecoveryEvidence -and
        (Get-ChildItem -LiteralPath "${letter}:\" -Force | Where-Object Name -ne 'System Volume Information')) {
        throw 'Unexpected files appeared on the disposable card. No raw write was attempted.'
    }
    $letters = @($letter)
    if ($RecoveryEvidence) { $letters += [string]$parts[2].DriveLetter }
    [pscustomobject]@{ Number = $disk.Number; Letters = $letters }
}

Add-Type -Path (Join-Path $PSScriptRoot 'WindowsRawCard.cs')
$rawImage = (Resolve-Path -LiteralPath $Image).Path
$receipt = Join-Path (Split-Path $rawImage -Parent) 'flash-readback.json'
$stream = [IO.File]::Open($rawImage, 'Open', 'Read', 'Read')
try {
    if ($stream.Length -ne $length) { throw 'Use the compacted raw factory image.' }
    $sha = [Security.Cryptography.SHA256]::Create()
    try { $hash = [BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-', '') }
    finally { $sha.Dispose() }
    if ($hash -ne $ImageSha256) { throw 'The raw factory image SHA-256 differs.' }
    if ($ValidateOnly) {
        $card = Get-AuthorizedCard
        Write-Output "PASS: image and disposable card match. Disk $($card.Number), volumes $($card.Letters -join ', '). No raw handle opened."
        return
    }
    $principal = [Security.Principal.WindowsPrincipal]::new([Security.Principal.WindowsIdentity]::GetCurrent())
    if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
        throw 'Administrator PowerShell is required. No raw handle opened.'
    }
    if (Test-Path -LiteralPath $receipt) { throw 'A read-back receipt already exists.' }
    $card = Get-AuthorizedCard
    $checkBinding = [Action]{
        $current = Get-AuthorizedCard
        if ($current.Number -ne $card.Number -or ($current.Letters -join ',') -ne ($card.Letters -join ',')) {
            throw 'The card changed while opening raw device handles.'
        }
    }
    $result = [KiddosRawCard]::WriteVerified($stream, $hash, $card.Number, [string[]]$card.Letters, $capacity, $checkBinding)
    @{
        verified_bytes = $length
        image_sha256 = $hash
        readback_sha256 = $result
        verified_at_utc = [DateTime]::UtcNow.ToString('o')
    } | ConvertTo-Json | Set-Content -LiteralPath $receipt -Encoding utf8
    Write-Output "PASS: $length bytes verified with unbuffered read-back. SHA-256 $result"
} finally { $stream.Dispose() }
