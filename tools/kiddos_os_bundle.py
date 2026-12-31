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

FORMAT_V2 = 'kiddos-os-update-v2'
FORMAT_V3 = 'kiddos-os-update-v3'
REQUIRED_V2 = {'boot/KERNEL', 'boot/SYSTEM', 'runtime/kiddos-ui', 'runtime/retropixel-server'}
REQUIRED_V3 = {'boot/KERNEL', 'boot/SYSTEM'}
SYSTEM_RUNTIME_INVENTORY = 'usr/share/kiddos-release/runtime/runtime-inventory.json'
SYSTEM_RUNTIME_UI_V1 = 'usr/share/kiddos-release/runtime/roms/.kiddos/kiddos-ui'
# Compatibility name used by the v2 bundle tests and older callers.
SYSTEM_RUNTIME_UI = SYSTEM_RUNTIME_UI_V1
SYSTEM_RUNTIME_UI_V2 = 'usr/bin/kiddos-ui'
SYSTEM_LEGACY_RUNTIME = 'usr/share/kiddos-release/runtime/legacy-v2-inventory.json'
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
    embedded_ui = read_squashfs_member(system, SYSTEM_RUNTIME_UI_V1)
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
        'embedded_path': 'usr/share/kiddos-release/runtime/roms/.kiddos/kiddos-ui',
        'inventory_path': SYSTEM_RUNTIME_INVENTORY,
        'ui_sha256': embedded_hash,
        'ui_size': len(embedded_ui),
        'inventory_sha256': hashlib.sha256(inventory_bytes).hexdigest(),
    }


def validate_legacy_runtime(entries):
    if not isinstance(entries, list):
        raise RuntimeError('SYSTEM legacy runtime inventory is invalid.')
    seen = {}
    valid = []
    for entry in entries:
        if not isinstance(entry, dict):
            raise RuntimeError('SYSTEM legacy runtime entry is invalid.')
        rel = safe_relative(entry.get('path', ''), {'.kiddos', '.kiddos-ui-assets'})
        key = (rel.as_posix(), entry.get('sha256'))
        if (not isinstance(entry.get('sha256'), str) or
                len(entry['sha256']) != 64 or
                any(c not in '0123456789abcdef' for c in entry['sha256']) or
                not isinstance(entry.get('size'), int) or isinstance(entry.get('size'), bool) or entry['size'] < 0 or
                not isinstance(entry.get('mode'), int) or
                isinstance(entry.get('mode'), bool) or
                entry['mode'] not in (0o644, 0o755)):
            raise RuntimeError(f'Invalid legacy runtime metadata: {rel}')
        previous = seen.get(key)
        if previous is not None:
            if previous != (entry['size'], entry['mode']):
                raise RuntimeError(f'Conflicting legacy runtime metadata: {rel}')
            continue
        seen[key] = (entry['size'], entry['mode'])
        valid.append({
            'path': rel.as_posix(), 'size': entry['size'],
            'sha256': entry['sha256'], 'mode': entry['mode'],
        })
    return valid


def verify_system_runtime_v3(system):
    """Validate direct SYSTEM runtime bytes and its exact legacy cleanup allowlist."""
    inventory_bytes = read_squashfs_member(system, SYSTEM_RUNTIME_INVENTORY)
    try:
        inventory = json.loads(inventory_bytes)
        if inventory.get('version') != 2 or not isinstance(inventory.get('files'), list):
            raise ValueError('unsupported inventory')
        records = {}
        system_paths = set()
        ui_record = None
        for raw in inventory['files']:
            if not isinstance(raw, dict):
                raise ValueError('invalid record')
            logical = safe_relative(raw.get('path', ''), {'.kiddos', '.kiddos-ui-assets'}).as_posix()
            system_path = safe_relative(raw.get('system_path', ''), {'usr'}).as_posix()
            if logical in records or system_path in system_paths:
                raise ValueError('duplicate logical runtime path')
            system_paths.add(system_path)
            mode = raw.get('mode')
            size = raw.get('size')
            expected = raw.get('sha256')
            if (not isinstance(mode, int) or isinstance(mode, bool) or mode not in (0o644, 0o755) or
                    not isinstance(size, int) or isinstance(size, bool) or size < 0 or
                    not isinstance(expected, str) or len(expected) != 64 or
                    any(c not in '0123456789abcdef' for c in expected)):
                raise ValueError('invalid runtime metadata')
            payload = read_squashfs_member(system, system_path)
            if len(payload) != size or hashlib.sha256(payload).hexdigest() != expected:
                raise ValueError(f'SYSTEM runtime checksum mismatch: {system_path}')
            records[logical] = raw
            if logical == '.kiddos/kiddos-ui':
                ui_record = raw
        if not ui_record:
            raise ValueError('SYSTEM runtime inventory has no UI executable')
        expected_direct_paths = {
            '.kiddos/kiddos-ui': SYSTEM_RUNTIME_UI_V2,
            '.kiddos/kiddos-ui-launch': 'usr/libexec/kiddos-ui-launch',
            '.kiddos/retropixel-server': 'usr/libexec/kiddos/retropixel-server',
            '.kiddos/wifi_helper.py': 'usr/libexec/kiddos/wifi-helper',
        }
        if any(records.get(logical, {}).get('system_path') != system_path
               for logical, system_path in expected_direct_paths.items()):
            raise ValueError('SYSTEM runtime inventory redirects a mandatory component')
        overlay = records.get('.kiddos/libkiddos-system-overlay.so')
        if (overlay is not None and
                overlay.get('system_path') != 'usr/lib/kiddos/libkiddos-system-overlay.so'):
            raise ValueError('SYSTEM runtime inventory redirects the game-control overlay')
        for logical, raw in records.items():
            if logical.startswith('.kiddos-ui-assets/'):
                expected = 'usr/share/kiddos/ui-assets/' + logical.rsplit('/', 1)[1]
                if raw.get('system_path') != expected:
                    raise ValueError('SYSTEM runtime inventory redirects an immutable UI asset')
        legacy_bytes = read_squashfs_member(system, SYSTEM_LEGACY_RUNTIME)
        legacy_document = json.loads(legacy_bytes)
        if legacy_document.get('version') != 1:
            raise ValueError('unsupported legacy inventory')
        legacy = validate_legacy_runtime(legacy_document.get('files'))
    except (KeyError, TypeError, ValueError, json.JSONDecodeError) as error:
        raise RuntimeError('SYSTEM direct runtime inventory is missing or inconsistent.') from error
    return {
        'system_inventory_sha256': hashlib.sha256(inventory_bytes).hexdigest(),
        'system_runtime_ui_sha256': ui_record['sha256'],
        'legacy_inventory_sha256': hashlib.sha256(legacy_bytes).hexdigest(),
        'legacy_runtime': legacy,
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
    inventory = json.loads(read_squashfs_member(
        files['boot/SYSTEM'], SYSTEM_RUNTIME_INVENTORY))
    manifest = {'files': {}}
    if inventory.get('version') == 1:
        runtime = games / '.kiddos'
        for path in runtime.rglob('*'):
            if path.is_file():
                files[f'runtime/{path.relative_to(runtime).as_posix()}'] = path
        if not REQUIRED_V2 <= files.keys():
            raise RuntimeError('Legacy SYSTEM update is missing required GAMES runtime files.')
        manifest['format'] = FORMAT_V2
        manifest['runtime_coherence'] = verify_system_runtime_ui(
            files['boot/SYSTEM'], files['runtime/kiddos-ui'])
    elif inventory.get('version') == 2:
        if not REQUIRED_V3 <= files.keys():
            raise RuntimeError('SYSTEM runtime update is missing required boot files.')
        direct = verify_system_runtime_v3(files['boot/SYSTEM'])
        manifest['format'] = FORMAT_V3
        manifest['runtime_coherence'] = {
            key: direct[key] for key in (
                'system_inventory_sha256', 'system_runtime_ui_sha256',
                'legacy_inventory_sha256')
        }
        manifest['legacy_runtime'] = direct['legacy_runtime']
    else:
        raise RuntimeError('SYSTEM runtime inventory version is unsupported.')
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
    format_name = manifest.get('format')
    required = REQUIRED_V2 if format_name == FORMAT_V2 else REQUIRED_V3 if format_name == FORMAT_V3 else None
    if required is None or not isinstance(files, dict) or not required <= files.keys():
        raise RuntimeError('Not a complete KiddOS OS update bundle.')
    coherence = manifest.get('runtime_coherence')
    if format_name == FORMAT_V2:
        ui_meta = files.get('runtime/kiddos-ui', {})
        if (not isinstance(coherence, dict) or
                coherence.get('embedded_path') != 'usr/share/kiddos-release/runtime/roms/.kiddos/kiddos-ui' or
                coherence.get('inventory_path') != SYSTEM_RUNTIME_INVENTORY or
                coherence.get('ui_sha256') != ui_meta.get('sha256') or
                coherence.get('ui_size') != ui_meta.get('size') or
                not isinstance(coherence.get('inventory_sha256'), str) or
                len(coherence['inventory_sha256']) != 64):
            raise RuntimeError('Update bundle SYSTEM/UI runtime coherence is missing or inconsistent.')
    else:
        if (not isinstance(coherence, dict) or
                any(not isinstance(coherence.get(key), str) or len(coherence[key]) != 64
                    for key in ('system_inventory_sha256', 'system_runtime_ui_sha256',
                                'legacy_inventory_sha256'))):
            raise RuntimeError('Update bundle SYSTEM runtime coherence is missing or inconsistent.')
        manifest['legacy_runtime'] = validate_legacy_runtime(manifest.get('legacy_runtime'))
    names = z.namelist()
    if len(names) != len(set(n.casefold() for n in names)) or set(names) != {'manifest.json', *files}:
        raise RuntimeError('Unexpected or duplicate files in update bundle.')
    for name, meta in files.items():
        validate_name(name)
        if z.getinfo(name).file_size != meta['size'] or meta['size'] <= 0 and name in required:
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


def checked_target(root, relative):
    """Join a card path without following any symlink in its parent chain."""
    root = Path(root)
    relative = Path(relative)
    target = root
    for part in relative.parts:
        if part in ('', '.', '..'):
            raise RuntimeError(f'Unsafe update target path: {relative}')
        target = target / part
        if target.is_symlink():
            raise RuntimeError(f'Refusing symlinked update path: {target}')
    return target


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
    """Install v2/v3 updates per file, preserving unrelated GAMES content.

    Recovery copies remain on the host if rollback fails or the process is killed.
    A power interruption during commit is not atomic; test on a spare card first.
    """
    boot, games = Path(boot), Path(games)
    if not boot.is_dir() or not games.is_dir():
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
            format_name = json.loads(z.read('manifest.json'))['format']
            bnew, gnew = stage / 'new' / 'boot', stage / 'new' / 'runtime'
            extract_verified(z, files, bnew, gnew)
            if format_name == FORMAT_V2:
                verify_system_runtime_ui(bnew / 'SYSTEM', gnew / 'kiddos-ui')
            else:
                direct = verify_system_runtime_v3(bnew / 'SYSTEM')
                manifest = json.loads(z.read('manifest.json'))
                expected_coherence = manifest['runtime_coherence']
                actual_coherence = {key: direct[key] for key in expected_coherence}
                if (actual_coherence != expected_coherence or
                        direct['legacy_runtime'] != manifest['legacy_runtime']):
                    raise RuntimeError('Update SYSTEM runtime or migration inventory differs from its manifest.')

            replacements = []
            for name in sorted(files):
                rel = validate_name(name)
                if rel.parts[0] == 'boot':
                    source_root, target_root, old_root = bnew, boot, stage / 'old' / 'boot'
                    volume = boot
                else:
                    source_root, target_root, old_root = gnew, games / '.kiddos', stage / 'old' / 'runtime'
                    volume = games
                relative = Path(*rel.parts[1:])
                target = checked_target(target_root, relative)
                replacements.append((source_root / relative, target,
                                     old_root / relative, volume, 'replace'))

            if format_name == FORMAT_V3:
                records_by_path = {}
                for entry in json.loads(z.read('manifest.json'))['legacy_runtime']:
                    records_by_path.setdefault(entry['path'], []).append(entry)
                for relative, expected_records in sorted(records_by_path.items()):
                    rel = safe_relative(relative, {'.kiddos', '.kiddos-ui-assets'})
                    try:
                        target = checked_target(games, rel)
                    except RuntimeError:
                        # Keep custom/symlinked legacy content untouched. New services never read it.
                        continue
                    if not target.exists() and not target.is_symlink():
                        continue
                    if target.is_symlink() or not target.is_file():
                        continue
                    actual = {
                        'sha256': digest(target), 'size': target.stat().st_size,
                        'mode': stat.S_IMODE(target.stat().st_mode),
                    }
                    if not any(all(actual[key] == entry[key] for key in actual)
                               for entry in expected_records):
                        continue
                    replacements.append((None, target,
                                         (stage / 'old' / 'legacy-runtime').joinpath(*Path(relative).parts),
                                         games, 'remove'))

            targets = [target for _, target, _, _, _ in replacements]
            if len(set(targets)) != len(targets):
                raise RuntimeError('Update bundle resolves multiple actions to one target path.')
            old_bytes = sum(allocated_size(target) for _, target, _, _, _ in replacements
                            if target.is_file() and not target.is_symlink())
            new_bytes = sum(v['size'] for v in files.values())
            if shutil.disk_usage(workspace).free < new_bytes + old_bytes:
                raise RuntimeError('Insufficient computer disk space for verified OS staging and rollback.')
            report(15, 'Verifying new OS files on the computer…')

        # Use actual allocation units to estimate net space; changed files are backed up on the host.
        changes = []
        for root in (boot, games):
            cluster = allocation_unit(root)
            group = []
            for source, target, old, volume, operation in replacements:
                if volume != root:
                    continue
                source_size = allocated_size(source, cluster) if source is not None else 0
                target_size = allocated_size(target, cluster) if target.is_file() and not target.is_symlink() else 0
                group.append((source, target, old, source_size - target_size, operation))
            free = shutil.disk_usage(root).free
            growth = sum(change[3] for change in group)
            if growth > free:
                raise RuntimeError(f'Insufficient final space on {root}: need {growth} additional bytes, {free} free.')
            # Shrinking replacements release space before growing replacements.
            changes.extend(sorted(group, key=lambda change: change[3]))

        report(35, 'Backing up existing OS files to the computer…')
        for _, target, old, _, operation in changes:
            validate()
            if target.is_symlink():
                raise RuntimeError(f'Refusing to replace symlinked OS path: {target}')
            if target.is_dir():
                raise RuntimeError(f'Refusing to replace directory with an OS file: {target}')
            if target.exists():
                copy_item(target, old)
        with (stage / 'recovery.json').open('w', encoding='utf-8') as f:
            json.dump({'boot': str(boot), 'games': str(games),
                       'originals': [{'target':str(target), 'backup':str(old), 'existed':old.exists()}
                                     for _, target, old, _, _ in changes]}, f, indent=2)
            flush_file(f)
        report(50, 'Backing up STORAGE before changes…')
        backup()
        validate()
        report(75, 'Replacing verified OS files…')
        for source, target, old, _, operation in changes:
            validate()
            root = boot if target.is_relative_to(boot) else games
            relative = target.relative_to(root)
            checked_target(root, relative)
            had_old = old.exists()
            if target.exists() != had_old:
                raise RuntimeError(f'Existing OS file changed after backup: {target}')
            journal.append((target, old, had_old))
            remove_item(target)
            if source is not None:
                install_item(source, target)
        for source, target, _, _, operation in changes:
            if source is None:
                if target.exists() or target.is_symlink():
                    raise RuntimeError(f'Legacy runtime cleanup did not remove: {target}')
            else:
                name = ('boot/' if target.is_relative_to(boot) else 'runtime/') + (
                    target.relative_to(boot if target.is_relative_to(boot) else games / '.kiddos').as_posix())
                meta = files[name]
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
