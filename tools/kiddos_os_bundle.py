"""Portable, content-free KiddOS file update bundles; never write raw disk sectors."""
import hashlib
import json
import os
import shutil
import struct
import tempfile
import time
import zipfile
from pathlib import Path

from kiddos_card import flush_file, safe_relative, revalidate_windows_card

FORMAT = 'kiddos-os-update-v1'
REQUIRED = {'boot/KERNEL', 'boot/SYSTEM', 'runtime/kiddos-ui', 'runtime/retropixel-server'}
BOOT_FILES = {'kernel', 'system', 'kernel.md5', 'system.md5', 'dtb.img'}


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
    manifest = {'format': FORMAT, 'files': {}}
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
                manifest['files'][name] = {'size': path.stat().st_size, 'sha256': digest(path)}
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
    names = z.namelist()
    if len(names) != len(set(n.casefold() for n in names)) or set(names) != {'manifest.json', *files}:
        raise RuntimeError('Unexpected or duplicate files in update bundle.')
    for name, meta in files.items():
        validate_name(name)
        if z.getinfo(name).file_size != meta['size'] or meta['size'] <= 0 and name in REQUIRED:
            raise RuntimeError(f'Invalid file size: {name}')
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


def apply_update(bundle, boot, games, validate, backup, report):
    """Prepare verified replacements before modifying boot/runtime; roll back on errors.

    A power interruption during commit is not atomic; use a spare card for first tests.
    """
    boot, games = Path(boot), Path(games)
    if not boot.is_dir() or not (games / '.kiddos').is_dir():
        raise RuntimeError('Missing mounted KiddOS boot or runtime directory.')
    validate()
    with zipfile.ZipFile(bundle) as z:
        files = read_manifest(z)
        boot_bytes = sum(v['size'] for k, v in files.items() if k.startswith('boot/'))
        runtime_bytes = sum(v['size'] for k, v in files.items() if k.startswith('runtime/'))
        if shutil.disk_usage(boot).free < boot_bytes or shutil.disk_usage(games).free < runtime_bytes:
            raise RuntimeError('Insufficient card space to safely stage update and retain old files.')
        report(15, 'Checking and staging update files…')
        bstage = Path(tempfile.mkdtemp(prefix='.kiddos-update-', dir=boot))
        try:
            gstage = Path(tempfile.mkdtemp(prefix='.kiddos-update-', dir=games))
        except Exception:
            shutil.rmtree(bstage)
            raise
        journal = []
        preserve = False
        try:
            bnew, gnew = bstage / 'new', gstage / 'new'
            extract_verified(z, files, bnew, gnew)
            validate()
            report(45, 'Backing up STORAGE before changes…')
            backup()
            validate()
            report(75, 'Updating system and runtime files…')
            # Individual boot files mirror the Linux updater (do not remove other boot assets).
            (bstage / 'old').mkdir()
            (gstage / 'old').mkdir()
            replacements = [(bnew.joinpath(*validate_name(n).parts[1:]),
                             boot.joinpath(*validate_name(n).parts[1:]),
                             (bstage / 'old').joinpath(*validate_name(n).parts[1:]))
                            for n in sorted(files) if n.startswith('boot/')]
            replacements.append((gnew, games / '.kiddos', gstage / 'old' / '.kiddos'))
            for source, target, old in replacements:
                validate()
                had_old = target.exists()
                old.parent.mkdir(parents=True, exist_ok=True)
                target.parent.mkdir(parents=True, exist_ok=True)
                if had_old:
                    target.replace(old)
                journal.append((target, old, had_old))
                source.replace(target)
            for name, meta in files.items():
                rel = validate_name(name)
                target = (boot if rel.parts[0] == 'boot' else games / '.kiddos').joinpath(*rel.parts[1:])
                if digest(target) != meta['sha256']:
                    raise RuntimeError(f'Update readback failed: {name}')
        except BaseException as original:
            try:
                if journal:
                    validate()
                for target, old, had_old in reversed(journal):
                    if target.is_dir():
                        shutil.rmtree(target)
                    elif target.exists():
                        target.unlink()
                    if had_old:
                        old.replace(target)
            except Exception as rollback:
                preserve = True
                raise RuntimeError(f'Update and rollback failed. Do not boot the card. Recovery files: '
                                   f'{bstage}, {gstage}. Original error: {original}; rollback: {rollback}') from original
            raise
        finally:
            if not preserve:
                shutil.rmtree(bstage)
                shutil.rmtree(gstage)


if __name__ == '__main__':
    import argparse
    cli = argparse.ArgumentParser(description='Export a portable KiddOS OS update bundle.')
    cli.add_argument('boot')
    cli.add_argument('games')
    cli.add_argument('output')
    args = cli.parse_args()
    export_bundle(args.boot, args.games, args.output)
