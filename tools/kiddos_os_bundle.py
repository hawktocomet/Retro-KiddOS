"""Portable, content-free KiddOS file update bundles; never write raw disk sectors."""
import hashlib
import json
import os
import shutil
import stat
import struct
import subprocess
import tempfile
import time
import zipfile
from pathlib import Path

from kiddos_card import flush_file, safe_relative, revalidate_windows_card

FORMAT = 'kiddos-os-update-v2'
REQUIRED = {'boot/KERNEL', 'boot/SYSTEM', 'runtime/kiddos-ui', 'runtime/retropixel-server'}
SYSTEM_RUNTIME_INVENTORY = 'usr/share/kiddos-release/runtime/runtime-inventory.json'
SYSTEM_RUNTIME_UI = 'usr/share/kiddos-release/runtime/roms/.kiddos/kiddos-ui'
BOOT_FILES = {
    'kernel', 'system', 'kernel.md5', 'system.md5', 'dtb.img',
    'rk3326-rppocket_v6_0-linux.dtb', 'logo.bmp', 'logo_kernel.bmp',
    'post-sysroot.sh',
}


def digest(path):
    with Path(path).open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest() if hasattr(hashlib, 'file_digest') else _digest_stream(f)


def _digest_stream(f):
    h = hashlib.sha256()
    for chunk in iter(lambda: f.read(4 * 1024 * 1024), b''):
        h.update(chunk)
    return h.hexdigest()


def validate_name(name):
    rel = safe_relative(name, {'boot', 'runtime'})
    if rel.parts[0] == 'boot' and not (
            (len(rel.parts) == 2 and rel.name.lower() in BOOT_FILES) or
            (len(rel.parts) >= 3 and rel.parts[1] == 'extlinux')):
        raise RuntimeError(f'Unexpected boot file: {name}')
    return rel


def read_squashfs_member(system, member):
    """Read one SYSTEM member with unsquashfs without extracting the image."""
    try:
        result = subprocess.run(
            ['unsquashfs', '-cat', '-no-progress', str(system), member],
            check=False, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            timeout=60,
        )
    except (OSError, subprocess.TimeoutExpired) as error:
        raise RuntimeError(
            f'Cannot inspect SYSTEM runtime member {member}: {error}') from error
    if result.returncode != 0:
        detail = result.stderr.decode('utf-8', errors='replace')[-1200:].strip()
        raise RuntimeError(
            f'Cannot inspect SYSTEM runtime member {member}: {detail or result.returncode}')
    return result.stdout


def verify_system_runtime_ui(system, update_ui):
    """Require SYSTEM, its immutable inventory, and ZIP UI to name identical bytes."""
    inventory_bytes = read_squashfs_member(system, SYSTEM_RUNTIME_INVENTORY)
    embedded_ui = read_squashfs_member(system, SYSTEM_RUNTIME_UI)
    try:
        inventory = json.loads(inventory_bytes)
        records = {record['path']: record for record in inventory['files']}
        record = records['.kiddos/kiddos-ui']
    except (KeyError, TypeError, ValueError, json.JSONDecodeError) as error:
        raise RuntimeError('SYSTEM runtime inventory has no valid KiddOS UI record.') from error

    embedded_hash = hashlib.sha256(embedded_ui).hexdigest()
    update_hash = digest(update_ui)
    if (not isinstance(record.get('mode'), int) or
            isinstance(record.get('mode'), bool) or
            record.get('mode') not in (0o644, 0o755)):
        raise RuntimeError('SYSTEM runtime inventory has an invalid KiddOS UI mode.')
    if (embedded_hash != record.get('sha256') or
            len(embedded_ui) != record.get('size')):
        raise RuntimeError(
            'SYSTEM embedded KiddOS UI differs from its runtime integrity inventory.')
    update_mode = stat.S_IMODE(Path(update_ui).stat().st_mode)
    if (embedded_hash != update_hash or
            len(embedded_ui) != Path(update_ui).stat().st_size or
            update_mode != record.get('mode')):
        raise RuntimeError(
            'Update runtime/kiddos-ui differs from the UI embedded in SYSTEM.')
    return {
        'embedded_path': SYSTEM_RUNTIME_UI,
        'inventory_path': SYSTEM_RUNTIME_INVENTORY,
        'ui_sha256': embedded_hash,
        'ui_size': len(embedded_ui),
        'inventory_sha256': hashlib.sha256(inventory_bytes).hexdigest(),
    }


def export_bundle(boot, games, output):
    boot, games, output = Path(boot), Path(games), Path(output)
    files = {}
    for path in boot.iterdir():
        if path.is_file() and path.name.lower() in BOOT_FILES:
            name = path.name
            if name.lower() in ('kernel', 'system'):
                name = name.upper()
            files[f'boot/{name}'] = path
    for path in (boot / 'extlinux').rglob('*'):
        if path.is_file():
            files[f'boot/{path.relative_to(boot).as_posix()}'] = path
    runtime = games / '.kiddos'
    for path in runtime.rglob('*'):
        if path.is_file():
            files[f'runtime/{path.relative_to(runtime).as_posix()}'] = path
    if not REQUIRED <= files.keys():
        raise RuntimeError('Image is missing required KiddOS boot/runtime files.')
    runtime_coherence = verify_system_runtime_ui(
        files['boot/SYSTEM'], files['runtime/kiddos-ui'])
    manifest = {'format': FORMAT, 'files': {}}
    manifest['runtime_coherence'] = runtime_coherence
    output.parent.mkdir(parents=True, exist_ok=True)
    if output.exists():
        raise RuntimeError(f'Output already exists: {output}')
    fd, name = tempfile.mkstemp(dir=output.parent, suffix='.part')
    os.close(fd)
    tmp = Path(name)
    try:
        with zipfile.ZipFile(tmp, 'w', compression=zipfile.ZIP_STORED) as z:
            for name, path in sorted(files.items()):
                validate_name(name)
                if path.is_symlink():
                    raise RuntimeError(f'Unexpected symlink: {path}')
                mode = stat.S_IMODE(path.stat().st_mode)
                if mode not in (0o644, 0o755):
                    raise RuntimeError(f'Unsupported runtime/boot file mode: {name}: {mode:o}')
                manifest['files'][name] = {
                    'size': path.stat().st_size,
                    'sha256': digest(path),
                    'mode': mode,
                }
                z.write(path, name)
            z.writestr('manifest.json', json.dumps(manifest, indent=2))
        tmp.replace(output)
    finally:
        tmp.unlink(missing_ok=True)


def read_manifest(z):
    manifest = json.loads(z.read('manifest.json'))
    files = manifest.get('files', {})
    if manifest.get('format') != FORMAT or not REQUIRED <= files.keys():
        raise RuntimeError('Not a complete KiddOS OS update bundle.')
    coherence = manifest.get('runtime_coherence')
    ui_meta = files.get('runtime/kiddos-ui', {})
    if (not isinstance(coherence, dict) or
            coherence.get('embedded_path') != SYSTEM_RUNTIME_UI or
            coherence.get('inventory_path') != SYSTEM_RUNTIME_INVENTORY or
            coherence.get('ui_sha256') != ui_meta.get('sha256') or
            coherence.get('ui_size') != ui_meta.get('size') or
            not isinstance(coherence.get('inventory_sha256'), str) or
            len(coherence['inventory_sha256']) != 64):
        raise RuntimeError('Update bundle SYSTEM/UI runtime coherence is missing or inconsistent.')
    names = z.namelist()
    if len(names) != len(set(n.casefold() for n in names)) or set(names) != {'manifest.json', *files}:
        raise RuntimeError('Unexpected or duplicate files in update bundle.')
    for name, meta in files.items():
        validate_name(name)
        if z.getinfo(name).file_size != meta['size'] or meta['size'] <= 0 and name in REQUIRED:
            raise RuntimeError(f'Invalid file size: {name}')
        if not isinstance(meta.get('mode'), int) or meta['mode'] not in (0o644, 0o755):
            raise RuntimeError(f'Invalid file mode: {name}')
    return files


def extract_verified(z, files, boot_stage, runtime_stage):
    for name, meta in files.items():
        rel = validate_name(name)
        root = boot_stage if rel.parts[0] == 'boot' else runtime_stage
        out = root.joinpath(*rel.parts[1:])
        out.parent.mkdir(parents=True, exist_ok=True)
        with z.open(name) as source, out.open('wb') as target:
            shutil.copyfileobj(source, target, 4 * 1024 * 1024)
            flush_file(target)
        out.chmod(meta['mode'])
        if digest(out) != meta['sha256']:
            raise RuntimeError(f'Checksum mismatch: {name}')


def backup_storage(card, destination, open_raw=open):
    """Read only the confirmed EXT4 partition, preserve every byte as a recovery image."""
    disk = card['windows']
    part = disk['parts'][1]
    sector = disk['sector']
    if sector != 512 or part['type'] != 0x83 or part['offset'] % sector or part['size'] % sector:
        raise RuntimeError('Unexpected STORAGE partition geometry.')
    destination = Path(destination)
    destination.mkdir(parents=True, exist_ok=True)
    if shutil.disk_usage(destination).free < part['size']:
        raise RuntimeError('Insufficient space for full STORAGE backup.')
    target = destination / f"kiddos-storage-disk{disk['number']}-{time.strftime('%Y%m%d-%H%M%S')}.ext4.img"
    with open_raw(r'\\.\PhysicalDrive' + str(disk['number']), 'rb', buffering=0) as raw:
        mbr = raw.read(512)
        if len(mbr) != 512 or mbr[510:] != b'\x55\xaa':
            raise RuntimeError('Cannot verify SD card MBR.')
        signature = disk.get('signature')
        if signature and int(signature) and struct.unpack_from('<I', mbr, 440)[0] != int(signature):
            raise RuntimeError('Raw disk signature does not match the selected card.')
        for i, expected in enumerate(disk['parts']):
            offset = 446 + i * 16
            typ = mbr[offset + 4]
            start, count = struct.unpack_from('<II', mbr, offset + 8)
            if (typ != expected['type'] or start * sector != expected['offset'] or
                    count * sector != expected['size']):
                raise RuntimeError('Raw card partition table does not match selected card.')
        raw.seek(part['offset'])
        header = raw.read(4096)
        if len(header) != 4096 or header[1080:1082] != b'\x53\xef':
            raise RuntimeError('STORAGE is not a recognizable EXT4 filesystem.')
        raw.seek(part['offset'])
        partial = target.with_suffix('.part')
        completed = False
        expected_hash = hashlib.sha256()
        try:
            with partial.open('xb') as dest:
                remaining = part['size']
                while remaining:
                    data = raw.read(min(4 * 1024 * 1024, remaining))
                    if not data:
                        raise RuntimeError('Incomplete STORAGE backup.')
                    dest.write(data)
                    expected_hash.update(data)
                    remaining -= len(data)
                flush_file(dest)
            if digest(partial) != expected_hash.hexdigest():
                raise RuntimeError('STORAGE backup failed readback verification.')
            if target.exists():
                raise RuntimeError('Backup filename already exists.')
            partial.replace(target)
            completed = True
        finally:
            if not completed:
                partial.unlink(missing_ok=True)
    return target


def item_files(path):
    path = Path(path)
    if path.is_symlink():
        raise RuntimeError(f'Unexpected symlink in OS files: {path}')
    if path.is_file():
        return [path]
    if path.is_dir():
        files = []
        for child in path.rglob('*'):
            if child.is_symlink():
                raise RuntimeError(f'Unexpected symlink in OS files: {child}')
            if child.is_file():
                files.append(child)
        return files
    return []


def allocated_size(path, cluster=1):
    return sum(((f.stat().st_size + cluster - 1) // cluster) * cluster for f in item_files(path))


def allocation_unit(root):
    if hasattr(os, 'statvfs'):
        return max(1, os.statvfs(root).f_frsize)
    # Windows FAT/exFAT free-space accounting is per allocation unit.
    import ctypes
    sectors, bytes_per_sector = ctypes.c_uint32(), ctypes.c_uint32()
    free, total = ctypes.c_uint32(), ctypes.c_uint32()
    get_space = ctypes.windll.kernel32.GetDiskFreeSpaceW
    get_space.argtypes = [ctypes.c_wchar_p] + [ctypes.POINTER(ctypes.c_uint32)] * 4
    get_space.restype = ctypes.c_int
    if not get_space(str(Path(root).anchor), ctypes.byref(sectors), ctypes.byref(bytes_per_sector),
                     ctypes.byref(free), ctypes.byref(total)):
        raise RuntimeError(f'Cannot determine allocation unit for {root}')
    return max(1, sectors.value * bytes_per_sector.value)


def verified_copy(source, target):
    """Copy data and verify the destination; never silently accept a partial file."""
    with source.open('rb') as sf, target.open('xb') as df:
        shutil.copyfileobj(sf, df, 4 * 1024 * 1024)
        flush_file(df)
    target.chmod(stat.S_IMODE(source.stat().st_mode))
    if digest(source) != digest(target):
        raise RuntimeError(f'Copy verification failed: {source}')


def copy_item(source, target):
    source, target = Path(source), Path(target)
    # Validate the complete source tree before copying it.
    item_files(source)
    target.parent.mkdir(parents=True, exist_ok=True)
    if source.is_dir():
        shutil.copytree(source, target, copy_function=lambda a, b: verified_copy(Path(a), Path(b)))
    else:
        verified_copy(source, target)


def remove_item(target):
    if target.is_dir():
        shutil.rmtree(target)
    elif target.exists():
        target.unlink()


def install_item(source, target):
    """Install after the old version is safely backed up on the host."""
    target.parent.mkdir(parents=True, exist_ok=True)
    # The temporary item lives on the card, but the old copy does not occupy card space.
    holder = Path(tempfile.mkdtemp(prefix='.kiddos-part-', dir=target.parent))
    partial = holder / 'payload'
    try:
        copy_item(source, partial)
        partial.replace(target)
    finally:
        shutil.rmtree(holder)


def apply_update(bundle, boot, games, validate, backup, report, workspace=None):
    """Stage and back up on the host; require only the net final space on the card.

    Recovery copies remain on the host if rollback fails or the process is killed.
    A power interruption during commit is not atomic; test on a spare card first.
    """
    boot, games = Path(boot), Path(games)
    if not boot.is_dir() or not (games / '.kiddos').is_dir():
        raise RuntimeError('Missing mounted KiddOS boot or runtime directory.')
    validate()
    workspace = Path(workspace or tempfile.gettempdir()).resolve()
    if any(workspace.is_relative_to(root.resolve()) for root in (boot, games)):
        raise RuntimeError('OS update workspace must be on the computer, not the SD card.')
    workspace.mkdir(parents=True, exist_ok=True)
    stage = Path(tempfile.mkdtemp(prefix='kiddos-os-recovery-', dir=workspace))
    preserve = False
    journal = []
    try:
        with zipfile.ZipFile(bundle) as z:
            files = read_manifest(z)
            bnew, gnew = stage / 'new' / 'boot', stage / 'new' / 'runtime'
            replacements = [(bnew.joinpath(*validate_name(n).parts[1:]),
                             boot.joinpath(*validate_name(n).parts[1:]),
                             (stage / 'old' / 'boot').joinpath(*validate_name(n).parts[1:]), boot)
                            for n in sorted(files) if n.startswith('boot/')]
            replacements.append((gnew, games / '.kiddos', stage / 'old' / 'runtime', games))
            old_bytes = sum(allocated_size(target) for _, target, _, _ in replacements)
            new_bytes = sum(v['size'] for v in files.values())
            if shutil.disk_usage(workspace).free < new_bytes + old_bytes:
                raise RuntimeError('Insufficient computer disk space for verified OS staging and rollback.')
            report(15, 'Verifying new OS files on the computer…')
            extract_verified(z, files, bnew, gnew)
            # A self-consistent manifest is not enough: inspect the actual
            # extracted SYSTEM and refuse a bundle whose UI differs from its
            # immutable fallback or inventory.
            verify_system_runtime_ui(bnew / 'SYSTEM', gnew / 'kiddos-ui')

        # Use actual allocation units to estimate the net space, not a second copy.
        changes = []
        for root in (boot, games):
            cluster = allocation_unit(root)
            group = [(source, target, old, allocated_size(source, cluster) - allocated_size(target, cluster))
                     for source, target, old, vol in replacements if vol == root]
            free = shutil.disk_usage(root).free
            growth = sum(change[3] for change in group)
            if growth > free:
                raise RuntimeError(f'Insufficient final space on {root}: need {growth} additional bytes, {free} free.')
            # Shrinking replacements release space before growing replacements.
            changes.extend(sorted(group, key=lambda change: change[3]))

        report(35, 'Backing up existing boot and runtime files to the computer…')
        for _, target, old, _ in changes:
            validate()
            if target.exists():
                copy_item(target, old)
        with (stage / 'recovery.json').open('w', encoding='utf-8') as f:
            json.dump({'boot': str(boot), 'games': str(games),
                       'originals': [{'target':str(target), 'backup':str(old), 'existed':old.exists()}
                                     for _, target, old, _ in changes]}, f, indent=2)
            flush_file(f)
        report(50, 'Backing up STORAGE before changes…')
        backup()
        validate()
        report(75, 'Replacing verified OS files…')
        for source, target, old, _ in changes:
            validate()
            had_old = old.exists()
            if target.exists() != had_old:
                raise RuntimeError(f'Existing OS file changed after backup: {target}')
            journal.append((target, old, had_old))
            remove_item(target)
            install_item(source, target)
        for name, meta in files.items():
            rel = validate_name(name)
            target = (boot if rel.parts[0] == 'boot' else games / '.kiddos').joinpath(*rel.parts[1:])
            if digest(target) != meta['sha256']:
                raise RuntimeError(f'Update readback failed: {name}')
    except BaseException as original:
        try:
            if journal:
                validate()
            # Release every changed item first so restoration cannot run out of
            # space merely because a new version is larger than the old one.
            for target, _, _ in reversed(journal):
                validate()
                remove_item(target)
            for target, old, had_old in reversed(journal):
                if had_old:
                    validate()
                    install_item(old, target)
        except Exception as rollback:
            preserve = True
            raise RuntimeError(f'Update and rollback failed. Do not boot the card. Recovery files: '
                               f'{stage}. Original error: {original}; rollback: {rollback}') from original
        raise
    finally:
        if not preserve:
            shutil.rmtree(stage)


if __name__ == '__main__':
    import argparse
    cli = argparse.ArgumentParser(description='Export a portable KiddOS OS update bundle.')
    cli.add_argument('boot')
    cli.add_argument('games')
    cli.add_argument('output')
    args = cli.parse_args()
    export_bundle(args.boot, args.games, args.output)
