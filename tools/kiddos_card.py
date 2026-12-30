"""Platform-specific KiddOS card discovery, identity checks and ejection."""
import ctypes
import json
import os
import re
import subprocess
from pathlib import Path

# Never discover targets by a drive letter or a label alone.
WINDOWS_SCAN = r"""
$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [System.Text.UTF8Encoding]::new($false)
$result = @(
  foreach ($d in @(Get-Disk)) {
    if ($d.IsBoot -or $d.IsSystem -or $d.IsOffline -or $d.IsReadOnly -or
        $d.PartitionStyle -ne 'MBR' -or $d.BusType -notin @('USB','SD','MMC')) { continue }
    $parts = @(Get-Partition -DiskNumber $d.Number | Sort-Object PartitionNumber)
    if ($parts.Count -ne 3) { continue }
    $p = @(foreach ($part in $parts) {
      $v = $part | Get-Volume -ErrorAction SilentlyContinue
      [pscustomobject]@{number=[int]$part.PartitionNumber; offset=[long]$part.Offset;
        size=[long]$part.Size; type=[int]$part.MbrType;
        letter=[string]$part.DriveLetter; label=[string]$v.FileSystemLabel;
        fs=[string]$v.FileSystem; volume=[string]$v.UniqueId}
    })
    $w = Get-CimInstance Win32_DiskDrive -Filter ("Index = " + $d.Number)
    [pscustomobject]@{number=[int]$d.Number; identity=[string]$d.UniqueId;
      serial=[string]$d.SerialNumber; signature=[string]$d.Signature; pnp=[string]$w.PNPDeviceID;
      size=[long]$d.Size; sector=[int]$d.LogicalSectorSize; parts=$p}
  }
)
ConvertTo-Json -InputObject $result -Depth 6 -Compress
"""


def windows_cards_from_records(records, exists=lambda p: (Path(p) / '.kiddos').is_dir()):
    cards = []
    games_label_count = sum(
        1 for disk in records for part in disk.get('parts', [])
        if (part.get('label') or '').strip().upper() == 'GAMES'
    )
    if games_label_count > 1:
        return cards
    for d in records:
        parts = d.get('parts', [])
        if len(parts) != 3 or [p['number'] for p in parts] != [1, 2, 3]:
            continue
        boot, storage, games = parts
        if (d.get('sector') != 512 or storage.get('type') != 0x83 or
                not storage.get('size') or
                boot.get('label', '').upper() != 'RETROPIXEL' or boot.get('fs', '').lower() not in ('fat', 'fat32') or
                games.get('label', '').upper() != 'GAMES' or games.get('fs', '').lower() != 'exfat'):
            continue
        letter = games.get('letter', '')
        if not re.fullmatch('[A-Za-z]', letter) or not games.get('volume') or not exists(letter + ':\\'):
            continue
        if not (d.get('identity') or d.get('serial') or d.get('signature')):
            continue
        mp = letter.upper() + ':\\'
        boot_letter = boot.get('letter', '')
        boot_mp = boot_letter.upper() + ':\\' if re.fullmatch('[A-Za-z]', boot_letter) else ''
        cards.append({'dev': f"windows:{d['number']}:{games['volume']}", 'mp': mp, 'boot_mp': boot_mp,
                      'text': f"Handheld SD Card — Disk {d['number']} — {mp} ({d['size'] / 1024**3:.1f} GiB)",
                      'windows': d})
    return cards


def find_windows_cards(require_marker=True):
    result = subprocess.run(['powershell.exe', '-NoProfile', '-NonInteractive', '-Command', WINDOWS_SCAN],
                            capture_output=True, encoding='utf-8', errors='replace',
                            timeout=30, check=True, creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
    records = json.loads(result.stdout or '[]')
    if require_marker:
        return windows_cards_from_records(records)
    return windows_cards_from_records(records, exists=lambda _p: True)


def revalidate_windows_card(card, scan=None):
    """Reject changed identity, drive letter, partition geometry or volume identifiers."""
    # An update can temporarily rename .kiddos; identity still must match.
    for fresh in (scan() if scan else find_windows_cards(require_marker=False)):
        if fresh['dev'] == card['dev'] and fresh['windows'] == card['windows'] and fresh['mp'] == card['mp']:
            return fresh
    raise RuntimeError('The selected KiddOS SD card changed or was removed. Rescan before continuing.')


def flush_file(file):
    file.flush()
    os.fsync(file.fileno())


def sync_filesystems():
    # Windows file writes are flushed individually; its eject API flushes any remaining cache.
    if hasattr(os, 'sync'):
        os.sync()


def eject_windows_card(card):
    card = revalidate_windows_card(card)
    pnp = card['windows'].get('pnp')
    if not pnp:
        raise RuntimeError('Windows did not provide the SD card device ID. Use Safely Remove Hardware instead.')
    cfg = ctypes.WinDLL('cfgmgr32')
    locate = cfg.CM_Locate_DevNodeW
    locate.argtypes = [ctypes.POINTER(ctypes.c_uint32), ctypes.c_wchar_p, ctypes.c_uint32]
    locate.restype = ctypes.c_uint32
    eject = cfg.CM_Request_Device_EjectW
    eject.argtypes = [ctypes.c_uint32, ctypes.POINTER(ctypes.c_uint32), ctypes.c_wchar_p,
                      ctypes.c_uint32, ctypes.c_uint32]
    eject.restype = ctypes.c_uint32
    node = ctypes.c_uint32()
    status = locate(ctypes.byref(node), pnp, 0)
    if status:
        raise RuntimeError(f'Windows could not locate the card (0x{status:x}). Use Safely Remove Hardware.')
    veto = ctypes.c_uint32()
    name = ctypes.create_unicode_buffer(512)
    status = eject(node, ctypes.byref(veto), name, len(name), 0)
    if status:
        raise RuntimeError(f'Windows refused eject (0x{status:x}, veto {veto.value}: {name.value}). '
                           'Close files on the SD card and use Safely Remove Hardware. Do not remove it yet.')



def finish_os_update(eject, success_message):
    """An eject failure must not misreport a verified OS update as failed."""
    try:
        eject()
    except Exception as exc:
        return (f'OS updated and verified, but automatic eject failed: {exc}. '
                'Do not remove the card until it is safely ejected.')
    return success_message

def safe_relative(name, roots):
    from pathlib import PurePosixPath
    p = PurePosixPath(name)
    reserved = {'CON', 'PRN', 'AUX', 'NUL', *(f'COM{i}' for i in range(1, 10)), *(f'LPT{i}' for i in range(1, 10))}
    if (not name or '\\' in name or any(c in name for c in ':*?"<>|\0') or
            p.is_absolute() or p.as_posix() != name or len(p.parts) < 2 or p.parts[0] not in roots or
            any(part in ('.', '..') or part.endswith(('.', ' ')) or part.split('.')[0].upper() in reserved for part in p.parts)):
        raise RuntimeError(f'Unsafe content path: {name}')
    return p


def card_path(root, path, roots):
    root = root.resolve()
    path = path.resolve()
    try:
        relative = path.relative_to(root)
    except ValueError:
        raise RuntimeError('Content path is outside the selected card.') from None
    safe_relative(relative.as_posix(), roots)
    return path


def apply_media_changes(root, removals, bundles, roots, videos, check_cancel, report, validate=lambda: None):
    """Preflight bundles and selected paths before deleting, then replace each file atomically."""
    import shutil
    import tempfile
    import zipfile

    root = Path(root).resolve()
    validate()
    plans = []
    for bundle in bundles:
        with zipfile.ZipFile(bundle) as z:
            members = []
            seen = set()
            for mem in z.infolist():
                if mem.is_dir():
                    continue
                rel = safe_relative(mem.filename, roots)
                key = rel.as_posix().casefold()
                if key in seen:
                    raise RuntimeError(f'Duplicate filename in bundle: {mem.filename}')
                seen.add(key)
                dest = card_path(root, root.joinpath(*rel.parts), roots)
                members.append((mem, dest))
            plans.append((bundle, members))
    removed_paths = []
    show_dirs = set()
    for entry in removals:
        paths = [card_path(root, Path(p), roots) for p in entry['paths']]
        removed_paths.append((entry, paths))
        if 'show_dir' in entry:
            show = card_path(root, Path(entry['show_dir']), roots)
            if show.parent != root / 'tvshows':
                raise RuntimeError('Invalid TV show directory.')
            show_dirs.add(show)
    # Count each existing file at most once and require room for temporary replacement files.
    reclaim = set()
    for _, paths in removed_paths:
        for p in paths:
            if p.is_dir():
                reclaim.update(x for x in p.rglob('*') if x.is_file())
            elif p.is_file():
                reclaim.add(p)
    needed = sum(mem.file_size for _, members in plans for mem, _ in members)
    if needed > shutil.disk_usage(root).free + sum(p.stat().st_size for p in reclaim):
        raise RuntimeError('Not enough free space on this SD card.')
    total = max(1, len(removals) + len(bundles))
    step = 0
    for entry, paths in removed_paths:
        check_cancel()
        validate()
        report(5 + step / total * 85, f"Removing {entry['label']}…")
        for p in paths:
            if p.is_dir():
                shutil.rmtree(p)
            elif p.exists():
                p.unlink()
                if p.parent != root and not any(p.parent.iterdir()):
                    p.parent.rmdir()
        step += 1
    for show in show_dirs:
        check_cancel()
        validate()
        if show.is_dir() and not any(x.is_file() and x.suffix.lower() in videos for x in show.rglob('*')):
            shutil.rmtree(show)
    for bundle, members in plans:
        check_cancel()
        validate()
        report(5 + step / total * 85, f'Adding {bundle.stem}…')
        with zipfile.ZipFile(bundle) as z:
            for mem, dest in members:
                check_cancel()
                validate()
                dest = card_path(root, dest, roots)
                dest.parent.mkdir(parents=True, exist_ok=True)
                partial = None
                try:
                    with z.open(mem) as source, tempfile.NamedTemporaryFile(
                            dir=dest.parent, prefix='.kiddos-media-', suffix='.part', delete=False) as target:
                        partial = Path(target.name)
                        while True:
                            check_cancel()
                            block = source.read(4 * 1024 * 1024)
                            if not block:
                                break
                            target.write(block)
                        flush_file(target)
                    check_cancel()
                    validate()
                    partial.replace(dest)
                finally:
                    if partial is not None:
                        partial.unlink(missing_ok=True)
        step += 1
    sync_filesystems()
