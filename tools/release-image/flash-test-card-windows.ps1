param(
    [Parameter(Mandatory=$true)][string]$Image,
    [Parameter(Mandatory=$true)][ValidatePattern('^[a-fA-F0-9]{64}$')][string]$ImageSha256,
    [Parameter(Mandatory=$true)][ValidatePattern('^[a-fA-F0-9]{64}$')][string]$DiskIdentitySha256,
    [switch]$ValidateOnly
)
$ErrorActionPreference = 'Stop'
$capacity = 7948206080L
$length = 2197815296L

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
    if ($parts.Count -ne 1 -or $parts[0].MbrType -ne 12 -or $parts[0].DriveLetter -notmatch '^[A-Z]$') {
        throw 'The card no longer has its original single FAT32 partition.'
    }
    if (($parts[0] | Get-Volume).FileSystem -ne 'FAT32') { throw 'The card volume is not FAT32.' }
    $letter = [string]$parts[0].DriveLetter
    $logical = Get-CimInstance -ClassName Win32_LogicalDisk -Filter "DeviceID='${letter}:'"
    if (-not $logical.VolumeSerialNumber) { throw 'Windows did not return a FAT32 volume serial.' }
    $binding = [Text.Encoding]::UTF8.GetBytes((@($disk.UniqueId, $disk.SerialNumber, $disk.Path,
        $parts[0].Offset, $logical.VolumeSerialNumber) -join '|'))
    $sha = [Security.Cryptography.SHA256]::Create()
    try { $fingerprint = [BitConverter]::ToString($sha.ComputeHash($binding)).Replace('-', '') }
    finally { $sha.Dispose() }
    if ($fingerprint -ne $DiskIdentitySha256) { throw 'The physical reader and FAT32 volume binding differs.' }
    if (Get-ChildItem -LiteralPath "${letter}:\" -Force | Where-Object Name -ne 'System Volume Information') {
        throw 'Unexpected files appeared on the disposable card. No raw write was attempted.'
    }
    [pscustomobject]@{ Number = $disk.Number; Letter = $letter }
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
        Write-Output "PASS: image and disposable card match. Disk $($card.Number), volume $($card.Letter). No raw handle opened."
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
        if ($current.Number -ne $card.Number -or $current.Letter -ne $card.Letter) {
            throw 'The card changed while opening raw device handles.'
        }
    }
    $result = [KiddosRawCard]::WriteVerified($stream, $hash, $card.Number, $card.Letter, $capacity, $checkBinding)
    @{
        verified_bytes = $length
        image_sha256 = $hash
        readback_sha256 = $result
        verified_at_utc = [DateTime]::UtcNow.ToString('o')
    } | ConvertTo-Json | Set-Content -LiteralPath $receipt -Encoding utf8
    Write-Output "PASS: $length bytes verified with unbuffered read-back. SHA-256 $result"
} finally { $stream.Dispose() }
