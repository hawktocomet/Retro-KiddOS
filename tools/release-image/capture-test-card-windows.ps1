param(
    [Parameter(Mandatory=$true)][string]$OutputDirectory,
    [Parameter(Mandatory=$true)][ValidatePattern('^[0-9a-fA-F]{64}$')][string]$ReaderIdentitySha256,
    [switch]$StorageOnly
)

$ErrorActionPreference = 'Stop'
$capacity = 7948206080L
$principal = [Security.Principal.WindowsPrincipal]::new([Security.Principal.WindowsIdentity]::GetCurrent())
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw 'Administrator PowerShell is required for a read-only whole-card capture.'
}

function Get-CaptureTarget {
    $matches = @(Get-Disk | Where-Object { $_.Size -eq $capacity -and $_.BusType -eq 'USB' })
    if ($matches.Count -ne 1) { throw 'The disposable card is absent or ambiguous.' }
    $disk = $matches[0]
    if ($disk.FriendlyName -ne 'Generic- SD/MMC' -or $disk.IsBoot -ne $false -or
        $disk.IsSystem -ne $false -or $disk.IsOffline -ne $false -or
        $disk.PartitionStyle -ne 'MBR' -or $disk.LogicalSectorSize -ne 512 -or
        -not $disk.UniqueId -or -not $disk.SerialNumber -or -not $disk.Path) {
        throw 'The disposable card safety flags or identity are unexpected.'
    }
    $reader = [Text.Encoding]::UTF8.GetBytes((@($disk.UniqueId, $disk.SerialNumber, $disk.Path) -join '|'))
    $sha = [Security.Cryptography.SHA256]::Create()
    try { $hash = [BitConverter]::ToString($sha.ComputeHash($reader)).Replace('-', '') }
    finally { $sha.Dispose() }
    if ($hash -ne $ReaderIdentitySha256) { throw 'The reader fingerprint changed.' }

    $parts = @(Get-Partition -DiskNumber $disk.Number | Sort-Object PartitionNumber)
    if ($parts.Count -ne 3 -or $parts[0].Offset -ne 16777216 -or $parts[0].Size -ne 2147483648 -or
        $parts[0].MbrType -ne 12 -or $parts[1].Offset -ne 2164260864 -or
        $parts[1].Size -ne 1056965120 -or $parts[1].MbrType -ne 131 -or
        $parts[2].Offset -ne 3238002688 -or $parts[2].Size -ne 4710203392 -or $parts[2].MbrType -ne 7) {
        throw 'Partition geometry no longer matches the observed failed-boot card.'
    }
    $boot = $parts[0] | Get-Volume
    $games = $parts[2] | Get-Volume
    if ($boot.FileSystemLabel -ne 'RETROPIXEL' -or $boot.FileSystem -ne 'FAT32' -or
        $games.FileSystemLabel -ne 'GAMES' -or $games.FileSystem -ne 'exFAT') {
        throw 'Expected post-boot volumes are missing.'
    }
    return $disk.Number
}

Add-Type -Path (Join-Path $PSScriptRoot 'WindowsRawCard.cs')
$folder = (Resolve-Path -LiteralPath $OutputDirectory).Path
$start = 0L
$length = $capacity
$path = Join-Path $folder 'card-postboot.img'
$receipt = Join-Path $folder 'raw-capture.json'
if ($StorageOnly) {
    $wholePartial = Join-Path $folder 'card-postboot.img.partial'
    if (Test-Path -LiteralPath $wholePartial) {
        try {
            $probe = [IO.File]::Open($wholePartial, 'Open', 'Read', 'ReadWrite')
            $probe.Dispose()
        } catch {
            throw 'Close the stalled whole-card capture before running STORAGE-only capture.'
        }
    }
    $start = 2164260864L
    $length = 1056965120L
    $path = Join-Path $folder 'storage-postboot.ext4'
    $receipt = Join-Path $folder 'storage-capture.json'
}
$temporary = $path + '.partial'
if ((Test-Path -LiteralPath $path) -or (Test-Path -LiteralPath $receipt)) {
    throw 'A completed capture already exists.'
}
$drive = [IO.DriveInfo]::new([IO.Path]::GetPathRoot($folder))
if ($drive.DriveType -ne [IO.DriveType]::Fixed -or $drive.AvailableFreeSpace -lt $length) {
    throw 'Use a fixed workstation drive with enough free space for the capture.'
}

$number = Get-CaptureTarget
$recheck = [Action]{
    if ((Get-CaptureTarget) -ne $number) { throw 'The device number changed during capture setup.' }
}
$stream = [IO.File]::Open($temporary, 'CreateNew', 'Write', 'None')
try {
    $expected = [KiddosRawCard]::CaptureReadOnlyRange($stream, $number, $capacity, $start, $length, $recheck)
    if ($stream.Length -ne $length) { throw 'Capture length does not match the requested range.' }
} finally { $stream.Dispose() }

$actual = (Get-FileHash -LiteralPath $temporary -Algorithm SHA256).Hash
if ($actual -ne $expected) { throw 'The saved copy did not match the read-only raw capture.' }
Move-Item -LiteralPath $temporary -Destination $path
@{ bytes = $length; offset = $start; sha256 = $actual; captured_at_utc = [DateTime]::UtcNow.ToString('o')
   physical_access = 'read-only' } | ConvertTo-Json |
   Set-Content -LiteralPath $receipt -Encoding utf8
"PASS: captured and verified $length bytes without writing to the card. SHA-256 $actual"
