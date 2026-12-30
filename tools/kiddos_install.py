"""Guarded fresh provisioning and Linux portable updates.

Fresh installation is destructive and requires explicit physical target confirmation.
The Windows offline-disk route deliberately fails closed on unsupported readers.
"""
import argparse
import contextlib
import ctypes
import hashlib
import json
import os
import re
import shutil
import struct
import stat
import subprocess
import tempfile
from pathlib import Path

import kiddos_card as card_ops
import kiddos_os_bundle as bundle_ops

BLOCK = 4 * 1024 * 1024
COLUMNS = 'PATH,TYPE,TRAN,RM,RO,SIZE,MODEL,SERIAL,WWN,LOG-SEC,LABEL,FSTYPE,MOUNTPOINTS'


def linux_rows():
    result = subprocess.check_output(['lsblk', '-J', '-b', '-p', '--tree', '-o', COLUMNS], text=True)
    return json.loads(result)['blockdevices']


def descendants(row):
    for child in row.get('children') or []:
        yield child
        yield from descendants(child)


def linux_candidates(rows):
    result = []
    for d in rows:
        if (d['type'] != 'disk' or d['ro'] or d.get('log-sec') != 512 or
                not (d['rm'] or d.get('tran') in ('mmc', 'sd')) or d['size'] <= 0):
            continue
        # Never offer a mounted system/data disk (only normal removable-media mount roots).
        children = [d, *descendants(d)]
        if any(x['type'] not in ('disk', 'part') for x in children):
            continue
        if any(m and not m.startswith(('/run/media/', '/media/')) for x in children
               for m in x.get('mountpoints') or []):
            continue
        ident = {k: d.get(k) for k in ('path', 'size', 'model', 'serial', 'wwn', 'tran', 'rm', 'log-sec')}
        result.append({'id': d['path'], 'identity': ident,
                       'text': f"{d['path']} — {d.get('model') or 'Removable disk'} — {d['size']/1024**3:.1f} GiB"})
    return result


WINDOWS_DISKS = r"""
$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [System.Text.UTF8Encoding]::new($false)
$result = @(foreach ($d in @(Get-Disk)) {
  if ($d.IsBoot -or $d.IsSystem -or $d.IsReadOnly -or $d.BusType -notin @('USB','SD','MMC') -or
      $d.LogicalSectorSize -ne 512 -or $d.Size -le 0) { continue }
  $w = Get-CimInstance Win32_DiskDrive -Filter ("Index = " + $d.Number)
  if ($d.BusType -eq 'USB' -and $w.MediaType -notmatch 'Removable' -and $w.Capabilities -notcontains 7) { continue }
  if (-not $w.PNPDeviceID) { continue }
  [pscustomobject]@{number=[int]$d.Number; size=[long]$d.Size; sector=[int]$d.LogicalSectorSize;
    serial=[string]$d.SerialNumber; pnp=[string]$w.PNPDeviceID; model=[string]$d.FriendlyName;
    bus=[string]$d.BusType; offline=[bool]$d.IsOffline}
})
ConvertTo-Json -InputObject $result -Depth 4 -Compress
"""


def powershell(code):
    return subprocess.run(['powershell.exe', '-NoProfile', '-NonInteractive', '-Command', code],
                          capture_output=True, text=True, encoding='utf-8', errors='replace',
                          check=True, creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0)).stdout


def windows_candidates(records, include_offline=False):
    result = []
    for d in records:
        if d['offline'] and not include_offline:
            continue
        ident = {k: d[k] for k in ('number', 'size', 'sector', 'serial', 'pnp', 'model', 'bus')}
        result.append({'id': str(d['number']), 'identity': ident, 'offline': d['offline'],
                       'text': f"Disk {d['number']} — {d['model']} — {d['size']/1024**3:.1f} GiB"})
    return result


def scan_install_targets():
    if os.name == 'nt':
        return windows_candidates(json.loads(powershell(WINDOWS_DISKS)))
    return linux_candidates(linux_rows())


def revalidate(target, candidates):
    fresh = next((d for d in candidates if d['id'] == target['id'] and
                  d['identity'] == target['identity']), None)
    if fresh is None:
        raise RuntimeError('Selected removable disk changed or is no longer safe. Rescan.')
    return fresh


def image_layout(path):
    path = Path(path)
    if not path.is_file() or path.suffix.lower() != '.img':
        raise RuntimeError('Choose a full KiddOS .img file.')
    length = path.stat().st_size
    with path.open('rb') as f:
        mbr = f.read(512)
        if len(mbr) != 512 or mbr[510:] != b'\x55\xaa' or mbr[446+3*16+4] != 0:
            raise RuntimeError('Invalid three-partition KiddOS image.')
        parts = []
        for i, typ in enumerate((0x0c, 0x83, 0x07)):
            pos = 446 + 16*i
            start, count = struct.unpack_from('<II', mbr, pos+8)
            if mbr[pos+4] != typ or not count:
                raise RuntimeError('Unexpected image partition types.')
            off, size = start*512, count*512
            if off < (parts[-1]['offset']+parts[-1]['size'] if parts else 512) or off+size > length:
                raise RuntimeError('Invalid image partition geometry.')
            parts.append({'offset': off, 'size': size, 'type': typ})
        f.seek(parts[0]['offset'])
        if f.read(512)[82:90] != b'FAT32   ':
            raise RuntimeError('Missing FAT32 boot volume.')
        f.seek(parts[1]['offset']+1080)
        if f.read(2) != b'\x53\xef':
            raise RuntimeError('Missing EXT4 STORAGE volume.')
        f.seek(parts[2]['offset']+3)
        if f.read(8) != b'EXFAT   ':
            raise RuntimeError('Missing exFAT GAMES volume.')
    if length % 512:
        raise RuntimeError('Unaligned image length.')
    return length, parts


def report(pct, message):
    print(json.dumps({'pct': pct, 'message': message}), flush=True)


def stream_flash(image, destination, length, notify=report, flush=lambda: None):
    """Write the full image to an already validated and exclusively available disk handle."""
    expected = hashlib.sha256()
    actual = hashlib.sha256()
    with Path(image).open('rb') as source:
        before = os.fstat(source.fileno())
        destination.seek(0)
        done = 0
        while done < length:
            part = source.read(min(BLOCK, length-done))
            if not part:
                raise RuntimeError('Image became shorter during flash.')
            if destination.write(part) != len(part):
                raise RuntimeError('Short disk write.')
            expected.update(part)
            done += len(part)
            notify(5 + 45*done/length, 'Writing full OS image…')
        card_ops.flush_file(destination)
        after = os.fstat(source.fileno())
        if before.st_size != after.st_size or before.st_mtime_ns != after.st_mtime_ns:
            raise RuntimeError('Source image changed during flash.')
    flush()
    destination.seek(0)
    done = 0
    while done < length:
        part = destination.read(min(BLOCK, length-done))
        if not part:
            raise RuntimeError('Short disk readback.')
        actual.update(part)
        done += len(part)
        notify(50 + 30*done/length, 'Verifying full image readback…')
    if expected.digest() != actual.digest():
        raise RuntimeError('Full image SHA-256 readback mismatch. Do not boot this card.')


def linux_disk(target):
    rows = linux_rows()
    revalidate(target, linux_candidates(rows))
    return next(d for d in rows if d['path'] == target['id'])


def run(*args):
    subprocess.run(list(args), check=True)


def unmount_linux(target):
    disk = linux_disk(target)
    for d in reversed(list(descendants(disk))):
        if any(d.get('mountpoints') or []):
            run('umount', '--', d['path'])
    if any(m for d in [linux_disk(target), *descendants(linux_disk(target))]
           for m in d.get('mountpoints') or []):
        raise RuntimeError('Target is still mounted.')


def linux_partitions(target):
    d = linux_disk(target)
    parts = d.get('children') or []
    if len(parts) != 3 or any(p['type'] != 'part' for p in parts):
        raise RuntimeError('Expected three KiddOS partitions.')
    for p, label, fs in zip(parts, ('RETROPIXEL', 'STORAGE', 'GAMES'), ('vfat', 'ext4', 'exfat')):
        if p.get('label') != label or p.get('fstype') != fs:
            raise RuntimeError('Unexpected partition label or filesystem.')
    return parts


@contextlib.contextmanager
def mounted(dev, options):
    name = tempfile.mkdtemp(prefix='kiddos-mount-')
    active = False
    try:
        run('mount', '-o', options, '--', dev, name)
        active = True
        yield Path(name)
    finally:
        if active:
            # Never recursively delete a mountpoint if unmount fails.
            run('umount', '--', name)
        Path(name).rmdir()


def raw_linux_backup(part, outdir, owner):
    outdir = Path(outdir)
    outdir.mkdir(parents=True, exist_ok=True)
    if owner is not None:
        os.chown(outdir, owner, -1)
    length = part['size']
    if shutil.disk_usage(outdir).free < length:
        raise RuntimeError('Insufficient disk space for STORAGE backup.')
    fd, path = tempfile.mkstemp(prefix='kiddos-storage-', suffix='.part', dir=outdir)
    os.close(fd)
    path = Path(path)
    dest = path.with_suffix('.ext4.img')
    h = hashlib.sha256()
    try:
        with open(part['path'], 'rb', buffering=0) as f, path.open('wb') as out:
            if not stat.S_ISBLK(os.fstat(f.fileno()).st_mode):
                raise RuntimeError('STORAGE is not a block device.')
            f.seek(1080)
            if f.read(2) != b'\x53\xef':
                raise RuntimeError('Cannot verify EXT4 STORAGE signature.')
            f.seek(0)
            left = length
            while left:
                data = f.read(min(left, BLOCK))
                if not data:
                    raise RuntimeError('Short STORAGE backup.')
                out.write(data)
                h.update(data)
                left -= len(data)
            card_ops.flush_file(out)
        if bundle_ops.digest(path) != h.hexdigest():
            raise RuntimeError('STORAGE backup verification failed.')
        if owner is not None:
            os.chown(path, owner, -1)
        path.replace(dest)
        return dest
    finally:
        path.unlink(missing_ok=True)


def linux_update(target, update, backup_dir, do_backup, owner, notify=report):
    unmount_linux(target)
    boot, storage, games = linux_partitions(target)
    # The physical disk may have mount points assigned by this process; verify hardware
    # identity without treating our own temporary mount points as external mounts.
    def validate():
        rows = linux_rows()
        d = next((x for x in rows if x['path'] == target['id']), None)
        if not d:
            raise RuntimeError('SD card disappeared during update.')
        stripped = dict(d, mountpoints=[], children=[])
        revalidate(target, linux_candidates([stripped]))
        fresh_parts = d.get('children') or []
        if [(x['path'], x['size'], x['label']) for x in fresh_parts] != [
                (x['path'], x['size'], x['label']) for x in (boot, storage, games)]:
            raise RuntimeError('SD card partitions changed during update.')
        if any(fresh_parts[1].get('mountpoints') or []):
            raise RuntimeError('STORAGE is mounted. Refusing an inconsistent backup/update.')
    host_workspace = Path(backup_dir)
    host_workspace.mkdir(parents=True, exist_ok=True)
    if owner is not None:
        os.chown(host_workspace, owner, -1)
    with mounted(boot['path'], 'rw') as b, mounted(games['path'], 'rw') as g:
        def backup():
            if do_backup:
                dest = raw_linux_backup(storage, backup_dir, owner)
                notify(65, f'STORAGE backup verified: {dest}')
        bundle_ops.apply_update(update, b, g, validate, backup, notify, workspace=backup_dir)
    notify(96, 'Finishing and ejecting the updated SD card…')
    message = card_ops.finish_os_update(
        lambda: finish_linux_card(target),
        'OS updated and verified. All SD card partitions unmounted and flushed — safe to remove.',
    )
    notify(100, message)


def finish_linux_card(target):
    # A removable SD card is safe to remove after every partition is unmounted
    # and the whole device is flushed. Do not power down an entire USB reader
    # that may contain other media.
    unmount_linux(target)
    os.sync()
    run('blockdev', '--flushbufs', target['id'])
    row = linux_disk(target)
    if any(m for d in [row, *descendants(row)] for m in d.get('mountpoints') or []):
        raise RuntimeError('A card partition is still mounted')


def tree_inventory(root):
    root = Path(root)
    ignored = {'system volume information', '$recycle.bin'}
    paths = (f for child in root.iterdir() if child.name.casefold() not in ignored
             for f in ([child] if child.is_file() else child.rglob('*')) if f.is_file())
    return {p.relative_to(root).as_posix(): bundle_ops.digest(p) for p in paths}


def copy_tree(src, dst):
    src = Path(src)
    shutil.copytree(src, dst, dirs_exist_ok=True, copy_function=shutil.copyfile,
                    ignore=lambda root, names: [n for n in names if Path(root) == src and
                        n.casefold() in {'system volume information', '$recycle.bin'}])
    expected = tree_inventory(src)
    if expected != {name: bundle_ops.digest(Path(dst)/name) for name in expected}:
        raise RuntimeError('GAMES content verification failed.')


def linux_flash(target, image):
    length, _ = image_layout(image)
    if target['identity']['size'] < length:
        raise RuntimeError('SD card is smaller than the full image.')
    unmount_linux(target)
    disk = linux_disk(target)
    with open(disk['path'], 'r+b', buffering=0) as raw:
        if not stat.S_ISBLK(os.fstat(raw.fileno()).st_mode):
            raise RuntimeError('Target is not a block device.')
        linux_disk(target)
        stream_flash(image, raw, length, flush=lambda: run('blockdev', '--flushbufs', target['id']))
    run('blockdev', '--flushbufs', target['id'])
    run('partprobe', target['id'])
    run('udevadm', 'settle')
    unmount_linux(target)
    _, _, games = linux_partitions(target)
    if target['identity']['size'] > length + 16*1024*1024:
        report(85, 'Expanding the new GAMES partition…')
        with tempfile.TemporaryDirectory(prefix='kiddos-games-', dir='/var/tmp') as tmp:
            saved = Path(tmp)/'games'
            with mounted(games['path'], 'ro') as old:
                copy_tree(old, saved)
            linux_disk(target)
            run('parted', '-s', target['id'], 'resizepart', '3', '100%')
            run('partprobe', target['id'])
            run('udevadm', 'settle')
            unmount_linux(target)
            d = linux_disk(target)
            p = (d.get('children') or [])
            if len(p) != 3 or p[2]['path'] != games['path'] or p[2]['size'] <= games['size']:
                raise RuntimeError('GAMES expansion could not be verified.')
            run('mkfs.exfat', '-F', '-L', 'GAMES', '-c', '128K', games['path'])
            with mounted(games['path'], 'rw') as new:
                copy_tree(saved, new)
                os.sync()
            run('fsck.exfat', '-n', games['path'])
    report(100, 'Fresh KiddOS installation verified and ready.')


def windows_checked_ps(target, body, offline):
    # Embed only JSON encoded data in a single-quoted PowerShell string, not user code.
    ident = json.dumps(target['identity']).replace("'", "''")
    code = f"""
$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [System.Text.UTF8Encoding]::new($false)
$exp = '{ident}' | ConvertFrom-Json
$d = Get-Disk -Number $exp.number
$w = Get-CimInstance Win32_DiskDrive -Filter ("Index = " + $exp.number)
if ($d.IsBoot -or $d.IsSystem -or $d.IsReadOnly -or
    $d.IsOffline -ne ${str(offline).lower()} -or $d.Size -ne $exp.size -or
    $d.LogicalSectorSize -ne $exp.sector -or [string]$d.BusType -ne $exp.bus -or
    [string]$d.FriendlyName -ne $exp.model -or [string]$d.SerialNumber -ne $exp.serial -or
    [string]$w.PNPDeviceID -ne $exp.pnp -or
    ($d.BusType -eq 'USB' -and $w.MediaType -notmatch 'Removable' -and $w.Capabilities -notcontains 7)) {{
  throw 'Selected removable disk changed or is unsafe.'
}}
{body}
"""
    return powershell(code)


def windows_flash(target, image):
    if not ctypes.windll.shell32.IsUserAnAdmin():
        raise RuntimeError('Run Media Manager from Administrator PowerShell for fresh installation.')
    length, layout = image_layout(image)
    if target['identity']['size'] < length:
        raise RuntimeError('SD card is smaller than the full image.')
    revalidate(target, scan_install_targets())
    # Only proceed if Windows has successfully taken the selected disk offline.
    # Some removable SD readers do not support this; fail closed.
    windows_checked_ps(target, 'Set-Disk -Number $exp.number -IsOffline $true', False)
    try:
        windows_checked_ps(target, 'if (-not $d.IsOffline) { throw "Disk is not offline." }', True)
        raw_path = r'\\.\PhysicalDrive' + target['id']
        with open(raw_path, 'r+b', buffering=0) as raw:
            stream_flash(image, raw, length)
    finally:
        windows_checked_ps(target, 'Set-Disk -Number $exp.number -IsOffline $false', True)
    windows_checked_ps(target, 'Update-HostStorageCache', False)
    if target['identity']['size'] > length + 16*1024*1024:
        windows_expand(target, layout)
    report(100, 'Fresh KiddOS installation verified. Use Windows safe eject before removing.')


def windows_expand(target, layout):
    def get_card():
        revalidate(target, scan_install_targets())
        matches = [c for c in card_ops.find_windows_cards() if str(c['windows']['number']) == target['id']]
        if len(matches) != 1:
            raise RuntimeError('Flashed image verified, but Windows has not mounted the new GAMES partition. Do not use extra capacity until expansion succeeds.')
        return matches[0]
    current = get_card()
    actual = current['windows']['parts']
    if any({k:p[k] for k in ('offset','size','type')} != expected for p, expected in zip(actual, layout)):
        raise RuntimeError('Flashed partition geometry differs from image; refusing expansion.')
    report(85, 'Backing up freshly installed GAMES runtime before expansion…')
    with tempfile.TemporaryDirectory(prefix='kiddos-games-') as tmp:
        saved = Path(tmp)/'games'
        copy_tree(Path(current['mp']), saved)
        # A single checked script validates the expected original partition then replaces only p3.
        offsets = ','.join(str(p['offset']) for p in layout)
        sizes = ','.join(str(p['size']) for p in layout)
        body = f"""
$parts = @(Get-Partition -DiskNumber $exp.number | Sort-Object PartitionNumber)
$offs = @({offsets})
$sizes = @({sizes})
if ($parts.Count -ne 3) {{ throw 'Unexpected partition count' }}
for ($i=0; $i -lt 3; $i++) {{
  if ($parts[$i].PartitionNumber -ne ($i+1) -or $parts[$i].Offset -ne $offs[$i] -or $parts[$i].Size -ne $sizes[$i]) {{ throw 'Partition layout changed' }}
}}
$v = $parts[2] | Get-Volume
if ($v.FileSystemLabel -ne 'GAMES' -or $v.FileSystem -ne 'exFAT') {{ throw 'Expected GAMES volume' }}
Remove-Partition -DiskNumber $exp.number -PartitionNumber 3 -Confirm:$false
$p = New-Partition -DiskNumber $exp.number -Offset $offs[2] -UseMaximumSize -MbrType IFS -AssignDriveLetter
if ($p.PartitionNumber -ne 3 -or $p.Offset -ne $offs[2] -or $p.Size -le $sizes[2]) {{ throw 'Expanded partition verification failed' }}
$p | Format-Volume -FileSystem exFAT -AllocationUnitSize 131072 -NewFileSystemLabel GAMES -Confirm:$false -Force | Out-Null
[Console]::WriteLine([string]$p.DriveLetter)
"""
        letter = windows_checked_ps(target, body, False).strip()
        if not re.fullmatch('[A-Za-z]', letter):
            raise RuntimeError('Windows did not return the new GAMES drive letter. Reinstall from the image.')
        # Identify the formatted GAMES volume by the same disk/partition before restoring.
        mounted = card_ops.find_windows_cards(require_marker=False)
        match = next((c for c in mounted if str(c['windows']['number']) == target['id'] and
                      c['mp'].upper() == (letter+':\\').upper()), None)
        if not match or match['windows']['parts'][2]['offset'] != layout[2]['offset']:
            raise RuntimeError('Cannot verify the expanded GAMES destination.')
        revalidate(target, scan_install_targets())
        copy_tree(saved, Path(match['mp']))
        if not (Path(match['mp'])/'.kiddos').is_dir():
            raise RuntimeError('Runtime restore failed. Reinstall from the full image.')


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('action', choices=('flash', 'update'))
    parser.add_argument('target_json')
    parser.add_argument('source')
    parser.add_argument('--backup-dir')
    parser.add_argument('--no-backup', action='store_true')
    parser.add_argument('--confirm', default='')
    args = parser.parse_args()
    target = json.loads(args.target_json)
    if os.name != 'nt' and os.geteuid() != 0:
        raise RuntimeError('Elevated permissions required.')
    if args.action == 'flash':
        if args.confirm != 'ERASE ' + target['id']:
            raise RuntimeError('Fresh install requires exact target confirmation.')
        if os.name == 'nt':
            windows_flash(target, args.source)
        else:
            linux_flash(target, args.source)
    elif os.name == 'nt':
        raise RuntimeError('Use the native Windows update workflow.')
    else:
        owner = int(os.environ['PKEXEC_UID']) if 'PKEXEC_UID' in os.environ else None
        linux_update(target, args.source, args.backup_dir, not args.no_backup, owner)


if __name__ == '__main__':
    try:
        main()
    except Exception as e:
        import sys
        print(str(e), file=sys.stderr, flush=True)
        sys.exit(1)
