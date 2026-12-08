"""Windows read-only storage inventory and volume binding checks."""
from contextlib import contextmanager
import ctypes
from ctypes import wintypes
from hashlib import sha256
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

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


LSBLK_COLUMNS = (
    "PATH,TYPE,SIZE,MODEL,SERIAL,TRAN,RM,RO,PKNAME,PARTN,START,FSTYPE,LABEL,UUID,PARTUUID,"
    "MOUNTPOINTS,WWN"
)
REMOVABLE_TRANSPORTS = {"usb", "mmc", "sd"}
MIN_KIDDOS_CARD_BYTES = 7_948_206_080
GAMES_FS_UUID = "ff77-fe05"


def _is_removable(value):
    return value is True or value == 1 or (isinstance(value, str) and value.casefold() in {"1", "true"})


def _mountpoints(value):
    if isinstance(value, str):
        return [value] if value and value != "[SWAP]" else []
    if isinstance(value, list):
        return [item for item in value if isinstance(item, str) and item and item != "[SWAP]"]
    return []


def native_sd_identity(disk, *, sysfs_root=Path("/sys")):
    """Return the validated CID for a native SD card, or reject its identity."""
    from_device = str(disk.get("path") or "").strip()
    device_name = Path(from_device).name
    if not re.fullmatch(r"mmcblk\d+", device_name):
        raise ValueError("Native SD path is not a whole MMC block device")
    attributes = Path(sysfs_root) / "class/block" / device_name / "device"
    try:
        card_type = (attributes / "type").read_text(encoding="ascii").strip().upper()
        card_name = (attributes / "name").read_text(encoding="ascii").strip()
        cid_text = (attributes / "cid").read_text(encoding="ascii").strip().casefold()
        serial_text = (attributes / "serial").read_text(encoding="ascii").strip().casefold()
    except (OSError, UnicodeError) as error:
        raise ValueError("Native MMC device lacks readable SD identity in sysfs") from error
    if card_type != "SD":
        raise ValueError("Native MMC device is not positively identified as an SD card")
    if (not re.fullmatch(r"[A-Za-z0-9._-]{1,32}", card_name)
            or not re.fullmatch(r"[0-9a-f]{32}", cid_text)):
        raise ValueError("Native SD device has a missing or malformed hardware CID/name")
    cid = bytes.fromhex(cid_text)
    if cid in (bytes(16), bytes([0xff]) * 16) or not cid[15] & 1:
        raise ValueError("Native SD device has an invalid hardware CID")
    try:
        cid_name = cid[3:8].decode("ascii").rstrip(" \x00")
    except UnicodeDecodeError as error:
        raise ValueError("Native SD CID has an invalid product name") from error
    cid_serial = int.from_bytes(cid[9:13], "big")
    if cid_name != card_name or not cid_serial or cid_serial == 0xffffffff:
        raise ValueError("Native SD CID does not contain a valid matching name and serial")
    def serial_number(value):
        value = str(value).strip().casefold()
        if value.startswith("0x"):
            value = value[2:]
        return int(value, 16) if re.fullmatch(r"[0-9a-f]{8}", value) else None

    if (serial_number(serial_text) != cid_serial
            or serial_number(disk.get("serial") or "") != cid_serial):
        raise ValueError("Native SD lsblk, sysfs, and CID serial identities do not match")
    wwn = str(disk.get("wwn") or "").strip().casefold()
    if wwn.startswith("0x"):
        wwn = wwn[2:]
    if wwn and wwn not in {f"{cid_serial:08x}", cid_text}:
        raise ValueError("Native SD WWN conflicts with its CID serial")
    return f"{card_name}|{cid_text}|{cid_serial:08x}"


def linux_volumes(inventory=None, *, sysfs_root=Path("/sys")):
    """Return mounted GAMES volumes on identifiable removable KiddOS cards."""
    from .sync import Volume

    if inventory is None:
        result = subprocess.run(
            ["lsblk", "--json", "--bytes", "--tree", "--output", LSBLK_COLUMNS],
            check=True, capture_output=True, text=True, timeout=15,
        )
        inventory = json.loads(result.stdout)
    volumes = []
    for disk in inventory.get("blockdevices", []):
        if disk.get("type") != "disk" or disk.get("ro"):
            continue
        transport = str(disk.get("tran") or "").casefold()
        if transport not in REMOVABLE_TRANSPORTS:
            continue
        removable = _is_removable(disk.get("rm"))
        sd_identity = ""
        if transport == "mmc" or (transport == "sd" and not removable):
            try:
                sd_identity = native_sd_identity(disk, sysfs_root=sysfs_root)
            except ValueError:
                continue
        elif not removable:
            continue
        try:
            capacity = int(disk.get("size") or 0)
        except (TypeError, ValueError):
            continue
        if capacity < MIN_KIDDOS_CARD_BYTES:
            continue
        children = sorted(
            (entry for entry in disk.get("children", []) if entry.get("type") == "part"),
            key=lambda entry: int(entry.get("partn") or 0),
        )
        if len(children) != 3:
            continue
        boot, storage, games = children
        try:
            starts = tuple(int(entry.get("start") or 0) for entry in children)
            numbers = tuple(int(entry.get("partn") or 0) for entry in children)
        except (TypeError, ValueError):
            continue
        if starts != (32_768, 4_227_072, 6_324_224) or numbers != (1, 2, 3):
            continue
        if (boot.get("fstype") not in {"vfat", "fat", "fat32"}
                or boot.get("label") != "RETROPIXEL"
                or storage.get("fstype") != "ext4" or storage.get("label") != "STORAGE"
                or games.get("fstype") != "exfat" or games.get("label") != "GAMES"):
            continue
        fs_uuid = str(games.get("uuid") or "").strip().casefold()
        device_id = str(disk.get("wwn") or disk.get("serial") or "").strip()
        disk_path = str(disk.get("path") or "").strip()
        mountpoints = _mountpoints(games.get("mountpoints"))
        if (fs_uuid != GAMES_FS_UUID or not device_id or not disk_path
                or len(mountpoints) != 1):
            continue
        root = Path(mountpoints[0]).resolve()
        if not root.is_dir():
            continue
        stable = f"{device_id}|{capacity}|{disk.get('model') or ''}|{transport}"
        if sd_identity:
            stable += "|" + sd_identity
        token = "linux:" + sha256(stable.encode("utf-8")).hexdigest() + ":" + fs_uuid
        try:
            cluster = os.statvfs(root).f_frsize or 32768
        except OSError:
            cluster = 32768
        model = str(disk.get("model") or "removable card").strip()
        volumes.append(Volume(
            root, token, f"{model} · GAMES", cluster,
            Path(disk_path), stable,
        ))
    return volumes


def host_volumes():
    if os.name == "nt":
        return windows_volumes()
    if sys.platform == "linux":
        return linux_volumes()
    return []


def verify_binding(volume):
    if volume.token.startswith("linux:"):
        matches = [candidate for candidate in linux_volumes()
                   if candidate.token == volume.token]
        if (len(matches) != 1 or matches[0].root != volume.root
                or matches[0].device != volume.device or matches[0].binding != volume.binding):
            raise ValueError("GAMES card identity or mount changed. Refresh the device list.")
        return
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
    if sys.platform == "linux":
        existing = Path(path).expanduser()
        while not existing.exists() and existing.parent != existing:
            existing = existing.parent
        existing = existing.resolve(strict=True)
        result = subprocess.run(
            ["findmnt", "--json", "--target", str(existing), "--output", "TARGET,SOURCE,FSTYPE"],
            check=True, capture_output=True, text=True, timeout=15,
        )
        records = json.loads(result.stdout).get("filesystems", [])
        if len(records) != 1:
            raise ValueError("Could not identify the library filesystem.")
        filesystem = str(records[0].get("fstype") or "").casefold()
        if filesystem in {"nfs", "nfs4", "cifs", "smb3", "sshfs", "9p", "ceph",
                          "glusterfs", "afs", "tmpfs", "ramfs"}:
            raise ValueError("Choose a writable local disk for the Media Manager library.")
        source = str(records[0].get("source") or "").split("[", 1)[0]
        if source.startswith("/dev/"):
            ancestry = subprocess.run(
                ["lsblk", "--inverse", "--noheadings", "--raw", "--output", "TYPE,RM,TRAN", source],
                check=True, capture_output=True, text=True, timeout=15,
            ).stdout.splitlines()
            for line in ancestry:
                values = line.split()
                if len(values) >= 3 and (
                    values[1] == "1" or values[2].casefold() in REMOVABLE_TRANSPORTS
                ):
                    raise ValueError("Keep the Media Manager library on the computer, not a removable card.")
        if not os.access(existing, os.W_OK):
            raise ValueError("Choose a writable local directory for the Media Manager library.")
        return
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


def safe_remove(volume):
    """Power off an explicitly selected Linux removable drive after verification."""
    if os.name == "nt":
        raise ValueError("Use Windows Safely Remove Hardware and wait for its completion message.")
    if not volume.token.startswith("linux:") or volume.device is None:
        raise ValueError("The selected volume has no verified removable-device binding.")
    verify_binding(volume)
    if not shutil.which("udisksctl"):
        raise ValueError("Install udisks2 or use the desktop's Safely Remove action.")
    try:
        subprocess.run(
            ["udisksctl", "power-off", "--block-device", str(volume.device)],
            check=True, capture_output=True, text=True, timeout=45,
        )
    except subprocess.CalledProcessError as error:
        detail = (error.stderr or error.stdout or "Device could not be safely removed.").strip()
        raise OSError(detail) from error
    except subprocess.TimeoutExpired as error:
        raise OSError("Safe removal timed out. Keep the card inserted and inspect its status.") from error
    return True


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
