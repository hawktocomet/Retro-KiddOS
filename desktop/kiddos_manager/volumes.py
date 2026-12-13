"""Windows read-only storage inventory and volume binding checks."""
from contextlib import contextmanager
import ctypes
from ctypes import wintypes
import json
import os
from pathlib import Path
import subprocess

# Only query Windows storage metadata; the Storage partition is never opened.
INVENTORY = r"""
$ErrorActionPreference='Stop'
$items = @(
  foreach ($disk in Get-Disk | Where-Object {
    $_.BusType -in @('USB','SD','MMC') -and $_.PartitionStyle -eq 'MBR' -and $_.OperationalStatus -eq 'Online'
  }) {
    $parts = @(Get-Partition -DiskNumber $disk.Number | Sort-Object PartitionNumber)
    if ($parts.Count -ne 3 -or $parts[0].Size -lt 1GB -or $parts[0].Size -gt 4GB -or $parts[1].MbrType -ne 131) { continue }
    $boot = $parts[0] | Get-Volume -ErrorAction SilentlyContinue
    if ($boot.FileSystem -ne 'FAT32' -or $boot.FileSystemLabel -ne 'RETROPIXEL') { continue }
    $games = $parts[2] | Get-Volume -ErrorAction SilentlyContinue
    if ($games.FileSystem -ne 'exFAT' -or $games.FileSystemLabel -ne 'GAMES' -or $games.HealthStatus -ne 'Healthy') { continue }
    [pscustomobject]@{ guid=$games.UniqueId; letter=[string]$games.DriveLetter; cluster=$games.AllocationUnitSize }
  }
)
ConvertTo-Json -InputObject $items -Compress
"""


def windows_volumes():
    from .sync import Volume

    if os.name != "nt":
        return []
    windows = Path(os.environ["SystemRoot"])
    powershell = windows / "System32/WindowsPowerShell/v1.0/powershell.exe"
    result = subprocess.run(
        [str(powershell), "-NoProfile", "-NonInteractive", "-Command", INVENTORY],
        timeout=30, check=True, capture_output=True, text=True,
        creationflags=subprocess.CREATE_NO_WINDOW,
    )
    volumes = []
    for entry in json.loads(result.stdout):
        guid = entry["guid"]
        letter = entry["letter"]
        if (not guid or not guid.lower().startswith("\\\\?\\volume{")
                or len(letter) != 1 or letter not in "ABCDEFGHIJKLMNOPQRSTUVWXYZ"):
            continue
        volume = Volume(Path(guid), "win:" + guid.casefold(),
                        f"GAMES ({letter}:)", int(entry["cluster"] or 32768))
        verify_binding(volume)
        volumes.append(volume)
    return volumes


def verify_binding(volume):
    if not volume.token.startswith("win:"):
        return
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    get_information = kernel.GetVolumeInformationW
    get_information.argtypes = [wintypes.LPCWSTR, wintypes.LPWSTR, wintypes.DWORD,
                                ctypes.POINTER(wintypes.DWORD), ctypes.POINTER(wintypes.DWORD),
                                ctypes.POINTER(wintypes.DWORD), wintypes.LPWSTR, wintypes.DWORD]
    get_information.restype = wintypes.BOOL
    label = ctypes.create_unicode_buffer(261)
    filesystem = ctypes.create_unicode_buffer(261)
    if not get_information(str(volume.root), label, len(label), None, None, None,
                           filesystem, len(filesystem)):
        raise OSError("GAMES volume is no longer accessible")
    if label.value != "GAMES" or filesystem.value.casefold() != "exfat":
        raise ValueError("Registered root no longer identifies the GAMES filesystem")
    if "win:" + str(volume.root).casefold() != volume.token:
        raise ValueError("Volume binding changed")


def validate_library_root(path):
    if os.name != "nt":
        return
    existing = path
    while not existing.exists() and existing.parent != existing:
        existing = existing.parent
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    volume_path = ctypes.create_unicode_buffer(32768)
    get_path = kernel.GetVolumePathNameW
    get_path.argtypes = [wintypes.LPCWSTR, wintypes.LPWSTR, wintypes.DWORD]
    if not get_path(str(existing), volume_path, len(volume_path)):
        raise OSError("Could not identify the library filesystem")
    drive_type = kernel.GetDriveTypeW
    drive_type.argtypes = [wintypes.LPCWSTR]
    fs_name = ctypes.create_unicode_buffer(261)
    get_info = kernel.GetVolumeInformationW
    get_info.argtypes = [wintypes.LPCWSTR, wintypes.LPWSTR, wintypes.DWORD,
                         wintypes.LPVOID, wintypes.LPVOID, wintypes.LPVOID,
                         wintypes.LPWSTR, wintypes.DWORD]
    if (drive_type(volume_path.value) != 3 or
        not get_info(volume_path.value, None, 0, None, None, None, fs_name, len(fs_name)) or
        fs_name.value.casefold() != "ntfs"):
        raise ValueError("Choose a library directory on a local fixed NTFS drive.")


@contextmanager
def pin_directory(path):
    from .sync import verify_directory

    verify_directory(path)
    if os.name != "nt":
        yield
        return

    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    open_file = kernel.CreateFileW
    open_file.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, wintypes.LPVOID,
                          wintypes.DWORD, wintypes.DWORD, wintypes.HANDLE]
    open_file.restype = wintypes.HANDLE
    close = kernel.CloseHandle
    close.argtypes = [wintypes.HANDLE]
    # Open the directory itself without following reparse points. Withhold
    # FILE_SHARE_DELETE so the directory cannot be replaced while in use.
    handle = open_file(str(path), 0x80, 3, None, 3, 0x02200000, None)
    if handle == ctypes.c_void_p(-1).value:
        raise ctypes.WinError(ctypes.get_last_error())
    try:
        # BY_HANDLE_FILE_INFORMATION is thirteen DWORDs, beginning with
        # dwFileAttributes. The legacy call also works on the exFAT root.
        attributes = (wintypes.DWORD * 13)()
        get_info = kernel.GetFileInformationByHandle
        get_info.argtypes = [wintypes.HANDLE, wintypes.LPVOID]
        if not get_info(handle, attributes):
            raise ctypes.WinError(ctypes.get_last_error())
        if attributes[0] & 0x400 or not attributes[0] & 0x10:
            raise ValueError(f"Unsafe destination directory: {path.name}")
        yield
    finally:
        close(handle)
