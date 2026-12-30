#!/usr/bin/env python3
import tkinter as tk
from tkinter import ttk, filedialog, messagebox
from pathlib import Path
import subprocess, shutil, threading, queue, json, os, re, tempfile, zipfile, concurrent.futures
import errno
import kiddos_card as card_ops
import kiddos_os_bundle as os_bundle
import kiddos_install as installer
import sys
from tkinter import simpledialog

VIDEOS = {'.mp4', '.mkv', '.avi', '.mov', '.webm', '.m4v', '.mpg', '.mpeg', '.ts', '.wmv'}
AUDIO = {'.mp3', '.m4a', '.aac', '.flac', '.ogg', '.opus', '.wav', '.wma'}
ROMS = {'.gb', '.gbc', '.gba', '.nes', '.sfc', '.smc', '.gen', '.md', '.bin', '.smd', '.ngp', '.ngc', '.zip', '.7z'}
IMAGES = {'.jpg', '.jpeg', '.png', '.webp'}
SYSTEMS = ['gb', 'gbc', 'gba', 'nes', 'snes', 'genesis', 'megadrive', 'ngp', 'ngpc', 'arcade']
FOLDERS = ('Games', 'Movies', 'TV Shows', 'Music')
HERE = Path(__file__).resolve().parent
NAS_MEDIA = (Path("D:/KiddOS Media") if os.name == "nt" else
             Path("/run/user/1000/gvfs/smb-share:server=192.168.0.241,share=d_drive/KiddOS Media"))

class PackCancelled(Exception):
    """The user stopped media preparation."""


def check_cancel(cancel):
    if cancel.is_set():
        raise PackCancelled()


def copy_media_checked(src, dst, cancel, report=lambda message: None, attempts=3):
    """Copy file data only, bypassing GVFS-incompatible fast copy and metadata calls.

    Each retry starts from byte zero. Publish only a complete, size-checked copy.
    The temporary file is on the destination filesystem so rename is atomic.
    """
    src, dst = Path(src), Path(dst)
    # Not every POSIX errno is exported by every Windows Python build.
    transient = {getattr(errno, name) for name in (
        'EIO', 'EAGAIN', 'EINTR', 'ETIMEDOUT', 'ECONNRESET', 'ECONNABORTED',
        'ENETDOWN', 'ENETUNREACH', 'ENOTCONN', 'ESTALE',
    ) if hasattr(errno, name)}
    for attempt in range(1, attempts + 1):
        check_cancel(cancel)
        partial = None
        try:
            before = src.stat()
            with src.open('rb') as sf, tempfile.NamedTemporaryFile(
                mode='wb', dir=dst.parent, prefix='.kiddos-copy-', suffix='.part',
                delete=False,
            ) as df:
                partial = Path(df.name)
                copied = 0
                while True:
                    check_cancel(cancel)
                    data = sf.read(4 * 1024 * 1024)
                    if not data:
                        break
                    df.write(data)
                    copied += len(data)
            after = src.stat()
            if (copied != before.st_size or after.st_size != before.st_size
                    or after.st_mtime_ns != before.st_mtime_ns):
                raise OSError(errno.EIO, 'Source changed or copy was incomplete')
            check_cancel(cancel)
            partial.replace(dst)
            return
        except OSError as exc:
            if exc.errno not in transient or attempt == attempts:
                raise RuntimeError(
                    f"Could not copy {src.name} to {dst.parent} "
                    f"(attempt {attempt}/{attempts}): {exc}. "
                    "Check the source connection and destination free space; "
                    "if using SMB, reconnect the share or copy the file locally first."
                ) from exc
            report(f"Retrying {src.name} ({attempt + 1}/{attempts})…")
        finally:
            if partial is not None:
                partial.unlink(missing_ok=True)
        if cancel.wait(attempt):
            raise PackCancelled()


def encode_video(ff, fp, source, destination, audio_index, threads, cancel, progress):
    """Probe a staged input and encode it, preserving FFmpeg's error details."""
    check_cancel(cancel)
    try:
        info = scan_media(fp, source)
    except (subprocess.SubprocessError, ValueError) as exc:
        detail = getattr(exc, 'stderr', None) or str(exc)
        raise RuntimeError(f"Could not inspect {source.name}: {detail.strip()}") from exc
    duration = float(info.get('format', {}).get('duration') or 1)
    if audio_index is None:
        audio_index = pick_english_stream(info.get('streams', []))
    check_cancel(cancel)
    # A separate file prevents a full stderr pipe from deadlocking the encoder.
    with tempfile.TemporaryFile(mode='w+b') as errors:
        with subprocess.Popen(
            build_ffmpeg_args(ff, source, destination, audio_index, threads=threads),
            stdout=subprocess.PIPE, stderr=errors, text=True,
        ) as proc:
            try:
                for line in proc.stdout:
                    check_cancel(cancel)
                    if line.startswith('out_time_us='):
                        try:
                            progress(min(1.0, int(line.split('=')[1]) / 1e6 / max(duration, 0.1)))
                        except ValueError:
                            pass
                if proc.wait() != 0:
                    check_cancel(cancel)
                    errors.seek(max(0, errors.tell() - 8192))
                    detail = errors.read().decode('utf-8', errors='replace').strip()
                    raise RuntimeError(f"FFmpeg could not convert {source.name}: {detail or 'No diagnostic output'}")
                check_cancel(cancel)
            finally:
                if proc.poll() is None:
                    proc.terminate()
                    try:
                        proc.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        proc.kill()
                        proc.wait()


def default_os_update(library, workspace=None, windows=None):
    # Both platforms install existing-card updates from the same portable ZIP.
    shared = Path(library).expanduser() / 'kiddos-os-update.zip'
    return str(shared) if shared.is_file() else ''


def default_os_install(library, workspace):
    shared = Path(library).expanduser() / 'kiddos-os.img'
    if shared.is_file():
        return str(shared)
    if os.name != 'nt' and Path(workspace).is_dir():
        found = sorted(Path(workspace).glob('release-output-*/kiddos-os.img'))
        if found:
            return str(found[-1])
    return ''


def find_bin(name):
    for p in (HERE / f"{name}.exe", HERE / name):
        if p.is_file():
            return str(p)
    return shutil.which(name)

def run_dialog(title, start_dir, pick_dir=False, multi=False, patterns="*"):
    start = str(start_dir if Path(start_dir).is_dir() else Path.home())
    if not start.endswith('/'):
        start += '/'
    zen = find_bin('zenity')
    if zen:
        args = [zen, '--file-selection', f'--title={title}', f'--filename={start}']
        if pick_dir:
            args.append('--directory')
        elif multi:
            args.extend(['--multiple', '--separator=\n'])
        if not pick_dir and patterns != "*":
            args.extend([f'--file-filter=Supported | {patterns}', '--file-filter=All | *'])
        res = subprocess.run(args, capture_output=True, text=True)
        return [x for x in res.stdout.strip().split('\n') if x] if res.returncode == 0 else []
    if pick_dir:
        d = filedialog.askdirectory(title=title, initialdir=start)
        return [d] if d else []
    if multi:
        return list(filedialog.askopenfilenames(title=title, initialdir=start))
    f = filedialog.askopenfilename(title=title, initialdir=start)
    return [f] if f else []

def clean_label(text):
    return re.sub(r'\s+', ' ', re.sub(r'[\\/:*?"<>|]+', ' ', text)).strip()

def scan_media(ffprobe_bin, path):
    flags = subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0
    res = subprocess.run(
        [ffprobe_bin, '-v', 'error', '-show_streams', '-show_format', '-of', 'json', str(path)],
        capture_output=True, text=True, encoding='utf-8', errors='replace', timeout=30, creationflags=flags, check=True,
    )
    return json.loads(res.stdout)

def pick_english_stream(streams):
    aud = [s for s in streams if s.get('codec_type') == 'audio']
    if not aud:
        return None
    for s in aud:
        tags = s.get('tags', {})
        lang = tags.get('language', '').lower()
        title = tags.get('title', '').lower()
        if any(w in title for w in ('commentary', 'descriptive')):
            continue
        if lang.startswith(('en', 'eng')) or 'english' in title:
            return s['index']
    return aud[0]['index']

def save_art(src_img, dst_img):
    try:
        from PIL import Image
        with Image.open(src_img) as im:
            im = im.convert('RGB')
            im.thumbnail((720, 720), Image.Resampling.LANCZOS)
            im.save(dst_img, format='JPEG', quality=90, progressive=False)
            return
    except ImportError:
        pass
    mag = find_bin('magick')
    if not mag:
        raise RuntimeError('Install python-pillow or imagemagick to resize cover images.')
    subprocess.run([mag, str(src_img), '-resize', '720x720>', '-strip', str(dst_img)], check=True)

_HW_ENC_CACHE = None


def amf_video_args():
    # Keep the software encoder's handheld resolution/profile/bitrate contract.
    # Peak-constrained VBR avoids unrestricted AMF default output sizes.
    return ['-c:v', 'h264_amf', '-profile:v', 'main', '-level:v', '31',
            '-pix_fmt', 'yuv420p', '-quality', 'speed', '-rc', 'vbr_peak',
            '-b:v', '1100k', '-maxrate', '1500k', '-bufsize', '3000k']


def detect_video_encoder(ffmpeg_bin):
    global _HW_ENC_CACHE
    if _HW_ENC_CACHE is not None:
        return _HW_ENC_CACHE
    try:
        out = subprocess.check_output([ffmpeg_bin, '-hide_banner', '-encoders'],
                                      text=True, stderr=subprocess.DEVNULL, timeout=15)
    except (OSError, subprocess.SubprocessError):
        out = ''
    candidates = ('h264_nvenc', 'h264_amf', 'h264_vaapi', 'h264_qsv', 'h264_videotoolbox')
    for enc in candidates:
        if enc not in out:
            continue
        if enc == 'h264_vaapi' and os.name == 'nt':
            continue
        pre = ['-vaapi_device', '/dev/dri/renderD128'] if enc == 'h264_vaapi' else []
        if enc == 'h264_vaapi':
            args = ['-vf', 'format=nv12,hwupload', '-c:v', enc]
        elif enc == 'h264_amf':
            # Exercise exactly the settings we'll use for actual conversions.
            args = amf_video_args()
        else:
            args = ['-pix_fmt', 'yuv420p', '-c:v', enc]
        try:
            test = subprocess.run(
                [ffmpeg_bin, '-nostdin', '-hide_banner', '-loglevel', 'error', *pre,
                 '-f', 'lavfi', '-i', 'testsrc2=size=640x360:rate=30', '-t', '0.2',
                 *args, '-f', 'null', '-'],
                capture_output=True, timeout=15,
            )
        except (OSError, subprocess.SubprocessError):
            continue
        if test.returncode == 0:
            _HW_ENC_CACHE = enc
            return enc
    _HW_ENC_CACHE = 'libx264'
    return _HW_ENC_CACHE


def build_ffmpeg_args(ffmpeg_bin, src, dst, stream_idx=None, threads=0):
    enc = detect_video_encoder(ffmpeg_bin)
    scale = "scale='min(640,iw)':'min(480,ih)':force_original_aspect_ratio=decrease,scale=trunc(iw/2)*2:trunc(ih/2)*2,setsar=1"
    pre = []
    if enc == 'h264_vaapi':
        pre = ['-vaapi_device', '/dev/dri/renderD128']
        v_args = ['-vf', f'{scale},format=nv12,hwupload', '-c:v', 'h264_vaapi', '-qp', '21', '-maxrate', '1500k', '-bufsize', '3000k']
    elif enc == 'h264_nvenc':
        v_args = ['-vf', scale, '-c:v', 'h264_nvenc', '-preset', 'p4', '-cq', '21', '-pix_fmt', 'yuv420p', '-maxrate', '1500k', '-bufsize', '3000k']
    elif enc == 'h264_amf':
        v_args = ['-vf', scale, *amf_video_args()]
    elif enc == 'h264_qsv':
        v_args = ['-vf', scale, '-c:v', 'h264_qsv', '-global_quality', '21', '-pix_fmt', 'nv12', '-maxrate', '1500k', '-bufsize', '3000k']
    elif enc == 'h264_videotoolbox':
        v_args = ['-vf', scale, '-c:v', 'h264_videotoolbox', '-b:v', '1100k', '-maxrate', '1500k', '-bufsize', '3000k']
    else:
        t_args = ['-threads', str(threads)] if threads > 0 else []
        v_args = ['-vf', scale, '-c:v', 'libx264', '-profile:v', 'main', '-level:v', '3.1', '-pix_fmt', 'yuv420p',
                  '-preset', 'veryfast', '-crf', '21', '-maxrate', '1500k', '-bufsize', '3000k'] + t_args
    return [
        ffmpeg_bin, '-nostdin', '-hide_banner', '-loglevel', 'error', '-progress', 'pipe:1', '-y',
        *pre, '-i', str(src), '-map', '0:V:0', '-map', f'0:{stream_idx}' if stream_idx is not None else '0:a:0?',
        *v_args,
        '-af', 'dynaudnorm=f=150:g=15:p=0.9',
        '-c:a', 'aac', '-ac', '2', '-b:a', '128k', '-ar', '48000', '-sn', '-dn', '-movflags', '+faststart', str(dst),
    ]

def find_handheld_cards():
    if os.name == "nt":
        return card_ops.find_windows_cards()
    lsblk = find_bin('lsblk')
    if not lsblk:
        return []
    try:
        out = subprocess.check_output([
            lsblk, '-J', '-b', '-p', '--tree', '-o',
            'PATH,TYPE,RM,RO,TRAN,SIZE,PARTN,LABEL,FSTYPE,MOUNTPOINT',
        ], text=True)
        return linux_handheld_cards(json.loads(out).get('blockdevices') or [])
    except Exception:
        return []


def _lsblk_true(value):
    return value is True or str(value).strip().lower() in ('1', 'true', 'yes')


def linux_handheld_cards(rows):
    """Return only removable physical disks with one unambiguous KiddOS layout.

    Restrict discovery to disk parents with physical-removable indicators. That
    excludes loop-backed image files (including build templates), device mapper
    volumes, and other virtual block devices before inspecting their children.
    """
    removable_disks = []
    for disk in rows:
        if disk.get('type') != 'disk' or _lsblk_true(disk.get('ro')):
            continue
        transport = (disk.get('tran') or '').strip().lower()
        if not (_lsblk_true(disk.get('rm')) or transport in ('mmc', 'sd')):
            continue
        children = disk.get('children') or []
        removable_disks.append((disk, children))

    # A duplicate GAMES label makes label-based mounting ambiguous. Do not
    # offer either physical card when that ambiguity is present.
    games_labels = sum(
        1 for _, children in removable_disks for part in children
        if (part.get('label') or '').strip().upper() == 'GAMES'
    )
    if games_labels > 1:
        return []

    cards = []
    for disk, children in removable_disks:
        if len(children) != 3 or any(p.get('type') != 'part' for p in children):
            continue
        parts = sorted(children, key=lambda p: p.get('partn') or 0)
        if [p.get('partn') for p in parts] != [1, 2, 3]:
            continue
        boot, storage, games = parts
        if (boot.get('label', '').strip().upper() != 'RETROPIXEL' or
                boot.get('fstype', '').strip().lower() not in ('vfat', 'fat', 'fat32') or
                storage.get('label', '').strip().upper() != 'STORAGE' or
                storage.get('fstype', '').strip().lower() != 'ext4' or
                games.get('label', '').strip().upper() != 'GAMES' or
                games.get('fstype', '').strip().lower() != 'exfat'):
            continue
        dev = games.get('path')
        if not dev or not disk.get('path'):
            continue
        mp = games.get('mountpoint') or ''
        state = f"Ready ({mp})" if mp else "Inserted (auto-mounts)"
        cards.append({
            'dev': dev,
            'disk': disk['path'],
            'mp': mp,
            'text': f"Handheld SD Card — {disk.get('size', '?')} — {state}",
        })
    return cards

class MediaManagerApp:
    def __init__(self, root):
        self.root = root
        self.items = []
        self.audio_map = {}
        self.q = queue.Queue()
        self.cancel_flag = threading.Event()
        self.busy = False
        self.widgets = []
        self.cat_bundles = {k: [] for k in FOLDERS}
        self.visible_games = []
        self.selected_game_paths = set()
        self.cat_boxes = {}
        self.cards = []
        self.scanned_card = None
        self.thumb_img = None

        root.title('KiddOS Media Manager')
        sw = root.winfo_screenwidth()
        sh = root.winfo_screenheight()
        win_w = min(900, max(720, sw - 80))
        win_h = min(640, max(480, sh - 120))
        pos_x = max(0, (sw - win_w) // 2)
        pos_y = max(0, (sh - win_h) // 2 - 20)
        root.geometry(f'{win_w}x{win_h}+{pos_x}+{pos_y}')
        root.minsize(680, 460)

        main = ttk.Frame(root, padding=16)
        main.pack(fill='both', expand=True)

        ttk.Label(main, text='KiddOS Media Manager', font=('TkDefaultFont', 18, 'bold')).pack(anchor='w')
        ttk.Label(main, text='Prepare games, movies, shows, or playlists once and copy them onto any handheld SD card.').pack(anchor='w', pady=(2, 10))

        # Pack bottom footer first so status line and progress bar never clip
        self.bar = ttk.Progressbar(main, maximum=100)
        self.bar.pack(side='bottom', fill='x')
        self.msg = tk.StringVar(value='Choose a category below to get started.')
        ttk.Label(main, textvariable=self.msg, wraplength=820).pack(side='bottom', anchor='w', pady=(6, 4))

        self.tabs = ttk.Notebook(main)
        self.tabs.pack(fill='both', expand=True)
        self.p_add = ttk.Frame(self.tabs, padding=10)
        self.p_send = ttk.Frame(self.tabs, padding=10)
        self.p_os = ttk.Frame(self.tabs, padding=10)
        self.tabs.add(self.p_add, text='  Prepare Media  ')
        self.tabs.add(self.p_send, text='  Manage SD Card  ')
        self.tabs.add(self.p_os, text='  Manage OS  ')
        self.tabs.bind('<<NotebookTabChanged>>', self.on_tab_changed)

        self._init_prepare_tab(self.p_add)
        self._init_send_tab(self.p_send)
        self._init_os_tab(self.p_os)

        root.protocol('WM_DELETE_WINDOW', self.on_close)
        root.after(100, self.tick)
        self.on_type_change()

        # Fit window cleanly to its actual requested content height within screen bounds
        root.update_idletasks()
        sw = root.winfo_screenwidth()
        sh = root.winfo_screenheight()
        req_w = max(860, root.winfo_reqwidth() + 24)
        req_h = max(620, root.winfo_reqheight() + 24)
        win_w = min(req_w, max(720, sw - 60))
        win_h = min(req_h, max(500, sh - 90))
        pos_x = max(0, (sw - win_w) // 2)
        pos_y = max(0, (sh - win_h) // 2 - 20)
        root.geometry(f'{win_w}x{win_h}+{pos_x}+{pos_y}')

    def _init_prepare_tab(self, parent):
        # Step A: Category
        cat_box = ttk.LabelFrame(parent, text='1. What are you adding?', padding=10)
        cat_box.pack(fill='x', pady=(0, 10))
        self.cat = tk.StringVar(value='Movie')
        for name in ('Game', 'Movie', 'TV Show', 'Music', 'Story'):
            rb = ttk.Radiobutton(cat_box, text=name, variable=self.cat, value=name, command=self.on_type_change)
            rb.pack(side='left', padx=(0, 18))
            self.widgets.append(rb)

        # Step B: Files & Cover Art side by side
        mid = ttk.Frame(parent)
        mid.pack(fill='both', expand=True, pady=(0, 10))

        left = ttk.LabelFrame(mid, text='2. Pick Files & Name', padding=10)
        left.pack(side='left', fill='both', expand=True, padx=(0, 8))

        btn_row = ttk.Frame(left)
        btn_row.pack(fill='x', pady=(0, 6))
        self.btn_pick_file = ttk.Button(btn_row, text='Choose File…', command=self.pick_files)
        self.btn_pick_folder = ttk.Button(btn_row, text='Choose Folder…', command=self.pick_folder)
        self.btn_clear_files = ttk.Button(btn_row, text='Clear', command=self.clear_files)
        for b in (self.btn_pick_file, self.btn_pick_folder, self.btn_clear_files):
            self.widgets.append(b)

        self.listbox = tk.Listbox(left, height=4)
        self.listbox.pack(fill='both', expand=True, pady=(0, 8))

        name_row = ttk.Frame(left)
        name_row.pack(fill='x', pady=(0, 6))
        self.name_lbl = ttk.Label(name_row, text='Title:', width=17)
        self.name_lbl.pack(side='left')
        self.name_var = tk.StringVar()
        self.e_name = ttk.Entry(name_row, textvariable=self.name_var)
        self.e_name.pack(side='left', fill='x', expand=True)
        self.widgets.append(self.e_name)
        self.show_combo = ttk.Combobox(name_row, textvariable=self.name_var)
        self.show_combo.bind('<<ComboboxSelected>>', lambda _e: self.on_existing_show_selected())
        self.widgets.append(self.show_combo)

        self.extra_row = ttk.Frame(left)
        self.extra_row.pack(fill='x')
        self.sys_lbl = ttk.Label(self.extra_row, text='System:', width=17)
        self.sys_var = tk.StringVar(value='gb')
        self.sys_box = ttk.Combobox(self.extra_row, textvariable=self.sys_var, values=SYSTEMS, width=10, state='readonly')
        self.widgets.append(self.sys_box)

        self.sea_lbl = ttk.Label(self.extra_row, text='Season #:', width=17)
        self.sea_var = tk.StringVar(value='01')
        self.sea_ent = ttk.Entry(self.extra_row, textvariable=self.sea_var, width=5)
        self.sea_ent.bind('<FocusOut>', lambda _e: self.sync_next_episode_for_season())
        self.sea_ent.bind('<KeyRelease>', lambda _e: self.sync_next_episode_for_season())
        self.widgets.append(self.sea_ent)

        self.ep_lbl = ttk.Label(self.extra_row, text='  First Ep #:')
        self.ep_var = tk.StringVar(value='1')
        self.ep_ent = ttk.Entry(self.extra_row, textvariable=self.ep_var, width=5)
        self.widgets.append(self.ep_ent)



        self.aud_btn = ttk.Button(self.extra_row, text='Audio Track…', command=self.pick_audio_stream)
        self.widgets.append(self.aud_btn)

        # Right: Cover preview
        right = ttk.LabelFrame(mid, text='3. Cover / Poster Image', padding=10, width=220)
        right.pack(side='right', fill='y')
        right.pack_propagate(False)

        self.preview = ttk.Label(right, text='No image selected', anchor='center', relief='groove')
        self.preview.pack(fill='both', expand=True, pady=(0, 8))
        self.art_path = tk.StringVar()
        b_img = ttk.Button(right, text='Choose Cover Image…', command=self.pick_image)
        b_img.pack(fill='x')
        self.widgets.append(b_img)

        # Bottom: Save action
        foot = ttk.Frame(parent)
        foot.pack(fill='x')
        default_dir = NAS_MEDIA if NAS_MEDIA.is_dir() else (Path.home() / 'KiddOS Media')
        self.lib_dir = tk.StringVar(value=str(default_dir))
        ttk.Label(foot, text='Library Folder:').pack(side='left')
        e_lib = ttk.Entry(foot, textvariable=self.lib_dir, width=32)
        e_lib.pack(side='left', fill='x', expand=True, padx=6)
        self.widgets.append(e_lib)
        b_lib = ttk.Button(foot, text='Change…', command=self.pick_library)
        b_lib.pack(side='left', padx=(0, 12))
        self.widgets.append(b_lib)

        self.save_btn = ttk.Button(foot, text='Save to Library', command=self.start_pack)
        self.save_btn.pack(side='left')
        self.stop_btn = ttk.Button(foot, text='Stop', command=self.cancel_flag.set, state='disabled')
        self.stop_btn.pack(side='left', padx=(6, 0))

    def _init_send_tab(self, parent):
        top = ttk.LabelFrame(parent, text='Handheld SD Card', padding=8)
        top.pack(fill='x', pady=(0, 8))
        row = ttk.Frame(top)
        row.pack(fill='x')
        self.card_var = tk.StringVar()
        self.card_box = ttk.Combobox(row, textvariable=self.card_var, state='readonly')
        self.card_box.pack(side='left', fill='x', expand=True)
        self.card_box.bind('<<ComboboxSelected>>', lambda _e: self.scan_card_content())
        self.widgets.append(self.card_box)

        b_scan = ttk.Button(row, text='Scan Card', command=self.scan_card_content)
        b_scan.pack(side='left', padx=(8, 0))
        self.widgets.append(b_scan)

        self.space_lbl = ttk.Label(top, text='')
        self.space_lbl.pack(anchor='w', pady=(4, 0))
        self.mgr_space_lbl = self.space_lbl

        bot = ttk.Frame(parent)
        bot.pack(side='bottom', fill='x')

        self.pending_summary = tk.StringVar(value='Pending: None selected')
        ttk.Label(bot, textvariable=self.pending_summary).pack(side='left')

        self.finish_btn = ttk.Button(bot, text='Finish & Eject', command=self.eject_card_now)
        self.finish_btn.pack(side='right')
        self.widgets.append(self.finish_btn)

        self.apply_btn = ttk.Button(bot, text='Apply Changes', command=self.start_apply_card_changes)
        self.apply_btn.pack(side='right', padx=(0, 8))
        self.widgets.append(self.apply_btn)

        prev_bar = ttk.Frame(parent)
        prev_bar.pack(side='bottom', fill='x', pady=(4, 6))
        self.sd_thumb_img = None
        self.sd_preview_art = ttk.Label(prev_bar, text='No preview', width=10, anchor='center', relief='groove')
        self.sd_preview_art.pack(side='left', padx=(0, 8))
        self.sd_preview_lbl = tk.StringVar(value='Click any item in Library or On SD Card to preview its cover art.')
        ttk.Label(prev_bar, textvariable=self.sd_preview_lbl, wraplength=680).pack(side='left', fill='x', expand=True)

        split = ttk.Frame(parent)
        split.pack(fill='both', expand=True)
        split.columnconfigure(0, weight=1)
        split.columnconfigure(1, weight=1)
        split.rowconfigure(0, weight=1)

        left_pane = ttk.LabelFrame(split, text='Library (Select items to Add)', padding=5)
        left_pane.grid(row=0, column=0, sticky='nsew', padx=(0, 4))
        left_pane.columnconfigure(0, weight=1)
        left_pane.columnconfigure(1, weight=1)
        left_pane.rowconfigure(0, weight=1)
        left_pane.rowconfigure(1, weight=1)

        for idx, folder in enumerate(FOLDERS):
            box_frame = ttk.LabelFrame(left_pane, text=folder, padding=4)
            box_frame.grid(row=idx // 2, column=idx % 2, sticky='nsew', padx=3, pady=2)
            if folder == 'Games':
                fbar = ttk.Frame(box_frame)
                fbar.pack(fill='x', pady=(0, 2))
                ttk.Label(fbar, text='System:').pack(side='left')
                self.game_filter_var = tk.StringVar(value='All Systems')
                self.game_filter_box = ttk.Combobox(fbar, textvariable=self.game_filter_var, values=['All Systems'], width=11, state='readonly')
                self.game_filter_box.pack(side='left', padx=(4, 0))
                self.game_filter_box.bind('<<ComboboxSelected>>', lambda _e: self.apply_game_filter())
                self.widgets.append(self.game_filter_box)
            list_wrap = ttk.Frame(box_frame)
            list_wrap.pack(fill='both', expand=True)
            sb = ttk.Scrollbar(list_wrap, orient='vertical')
            lb = tk.Listbox(list_wrap, selectmode='extended', exportselection=False, height=3, yscrollcommand=sb.set)
            sb.config(command=lb.yview)
            sb.pack(side='right', fill='y')
            lb.pack(side='left', fill='both', expand=True)
            if folder == 'Games':
                lb.bind('<<ListboxSelect>>', lambda _e: self.on_game_select())
            else:
                lb.bind('<<ListboxSelect>>', lambda _e: self.update_selected_summary())
            lb.bind('<Button-1>', lambda e, f=folder: self.toggle_list_item(e, f))
            self.cat_boxes[folder] = lb

        right_pane = ttk.LabelFrame(split, text='On SD Card (Select items to Remove)', padding=5)
        right_pane.grid(row=0, column=1, sticky='nsew', padx=(4, 0))
        wrap = ttk.Frame(right_pane)
        wrap.pack(fill='both', expand=True)
        sb_r = ttk.Scrollbar(wrap, orient='vertical')
        self.mgr_list = tk.Listbox(wrap, selectmode='extended', exportselection=False, height=8, yscrollcommand=sb_r.set)
        sb_r.config(command=self.mgr_list.yview)
        sb_r.pack(side='right', fill='y')
        self.mgr_list.pack(side='left', fill='both', expand=True)
        self.mgr_list.bind('<Button-1>', self.toggle_mgr_item)
        self.mgr_list.bind('<<ListboxSelect>>', lambda _e: self.update_mgr_summary())
        self.mgr_entries = []

    def _init_os_tab(self, parent):
        mode = ttk.Frame(parent)
        mode.pack(fill='x', pady=(0, 8))
        self.os_mode = tk.StringVar(value='update')
        for text, value in (('Update Existing OS (ZIP)', 'update'), ('Fresh Installation (IMG)', 'flash')):
            w = ttk.Radiobutton(mode, text=text, value=value, variable=self.os_mode, command=self.on_os_mode)
            w.pack(side='left', padx=(0, 12))
            self.widgets.append(w)
        card_box = ttk.LabelFrame(parent, text='Target SD Card', padding=10)
        card_box.pack(fill='x', pady=(0, 8))
        r1 = ttk.Frame(card_box)
        r1.pack(fill='x')
        self.os_card_box = ttk.Combobox(r1, textvariable=self.card_var, state='readonly')
        self.os_card_box.pack(side='left', fill='x', expand=True)
        self.widgets.append(self.os_card_box)
        self.install_targets = []
        self.install_var = tk.StringVar()
        self.install_box = ttk.Combobox(r1, textvariable=self.install_var, state='readonly')
        self.widgets.append(self.install_box)
        b_scan = ttk.Button(r1, text='Scan for SD Card', command=self.scan_os_targets)
        b_scan.pack(side='right', padx=(8, 0))
        self.widgets.append(b_scan)

        img_box = ttk.LabelFrame(parent, text='OS Source File', padding=10)
        img_box.pack(fill='x', pady=(0, 8))
        r2 = ttk.Frame(img_box)
        r2.pack(fill='x')
        self._auto_os_path = default_os_update(self.lib_dir.get())
        self.os_img_var = tk.StringVar(value=self._auto_os_path)
        e_img = ttk.Entry(r2, textvariable=self.os_img_var)
        e_img.pack(side='left', fill='x', expand=True)
        self.widgets.append(e_img)
        b_img = ttk.Button(r2, text='Choose File…', command=self.pick_os_image)
        b_img.pack(side='left', padx=(8, 0))
        self.widgets.append(b_img)

        self.os_info = tk.StringVar(value='Update: preserve media, saves and settings. Uses the shared ZIP.')
        ttk.Label(parent, textvariable=self.os_info, wraplength=760, justify='left').pack(anchor='w', pady=(4, 8))
        bot = ttk.Frame(parent)
        bot.pack(fill='x')
        self.os_backup_var = tk.BooleanVar(value=True)
        self.os_backup_box = ttk.Checkbutton(bot, text='Back up STORAGE before updating', variable=self.os_backup_var)
        self.os_backup_box.pack(side='left')
        self.widgets.append(self.os_backup_box)
        self.os_btn = ttk.Button(bot, text='Update KiddOS OS', command=self.start_os_update)
        self.os_btn.pack(side='right')
        self.widgets.append(self.os_btn)

    def scan_os_targets(self):
        if self.os_mode.get() == 'flash':
            try:
                previous = self.install_var.get()
                self.install_targets = installer.scan_install_targets()
                values = [d['text'] for d in self.install_targets]
                self.install_box['values'] = values
                self.install_var.set(previous if previous in values else '')
                self.msg.set('Select the removable target explicitly. All existing data on that card will be erased.')
            except Exception as exc:
                self.install_targets = []
                self.install_box['values'] = []
                self.install_var.set('')
                messagebox.showerror('Scan removable disks', str(exc))
        else:
            self.reload_send_tab()

    def on_os_mode(self):
        flash = self.os_mode.get() == 'flash'
        if flash:
            self.os_card_box.pack_forget()
            self.install_box.pack(side='left', fill='x', expand=True)
            self.os_backup_box.config(state='disabled')
            self.os_btn.config(text='Fresh Install — Erase Card')
            self.os_info.set('Fresh installation erases the selected SD card, verifies the full IMG, and expands GAMES. Use a blank/spare card. Windows requires Administrator and a reader that supports taking the disk offline.')
        else:
            self.install_box.pack_forget()
            self.os_card_box.pack(side='left', fill='x', expand=True)
            self.os_backup_box.config(state='normal')
            self.os_btn.config(text='Update KiddOS OS')
            self.os_info.set('Update: preserve media, saves and settings. Uses the shared ZIP; STORAGE backup is recommended.')
        self.os_img_var.set('')
        self.refresh_os_default()
        self.scan_os_targets()

    def refresh_existing_shows(self):
        tv_dir = Path(self.lib_dir.get()).expanduser() / 'TV Shows'
        shows = set()
        if tv_dir.is_dir():
            for z in tv_dir.glob('*.zip'):
                if ' - Season ' in z.stem:
                    shows.add(z.stem.split(' - Season ', 1)[0].strip())
        self.show_combo['values'] = sorted(shows)

    def on_existing_show_selected(self):
        chosen_show = clean_label(self.name_var.get())
        if not chosen_show:
            return
        tv_dir = Path(self.lib_dir.get()).expanduser() / 'TV Shows'
        if not tv_dir.is_dir():
            return
        seasons_found = []
        poster_extracted = None
        for z in sorted(tv_dir.glob(f"{chosen_show} - Season *.zip")):
            m_sea = re.search(r' - Season (\d{1,2})\b', z.stem)
            if m_sea:
                seasons_found.append(int(m_sea.group(1)))
            if poster_extracted is None:
                try:
                    with zipfile.ZipFile(z, 'r') as zf:
                        for name in zf.namelist():
                            if name.lower().endswith('/poster.jpg'):
                                cache_art = Path(tempfile.gettempdir()) / f"kiddos-poster-{chosen_show}.jpg"
                                cache_art.write_bytes(zf.read(name))
                                poster_extracted = cache_art
                                break
                except Exception:
                    pass
        if poster_extracted and not self.art_path.get().strip():
            self.update_preview(poster_extracted)
        if seasons_found:
            self.sea_var.set(str(max(seasons_found)).zfill(2))
        self.sync_next_episode_for_season()

    def sync_next_episode_for_season(self):
        chosen_show = clean_label(self.name_var.get())
        raw_sea = self.sea_var.get().strip()
        if not chosen_show or not raw_sea.isdigit():
            return
        target_sea = raw_sea.zfill(2)
        tv_dir = Path(self.lib_dir.get()).expanduser() / 'TV Shows'
        if not tv_dir.is_dir():
            return
        max_ep = 0
        for z in sorted(tv_dir.glob(f"{chosen_show} - Season {target_sea}*.zip")):
            try:
                with zipfile.ZipFile(z, 'r') as zf:
                    for name in zf.namelist():
                        m = re.search(r'S(\d{2})E(\d{2})', name, re.I)
                        if m and m.group(1) == target_sea:
                            max_ep = max(max_ep, int(m.group(2)))
            except Exception:
                pass
        self.ep_var.set(str(max_ep + 1))

    def clear_cover_preview(self):
        self.art_path.set('')
        self.thumb_img = None
        self.preview.config(image='', text='No image selected')

    def on_type_change(self):
        self.clear_files()
        self.name_var.set('')
        self.clear_cover_preview()
        for w in (
            self.sys_lbl, self.sys_box, self.sea_lbl, self.sea_ent, self.ep_lbl, self.ep_ent,
            self.aud_btn, self.show_combo,
            self.btn_pick_file, self.btn_pick_folder, self.btn_clear_files,
        ):
            w.pack_forget()
        if not self.e_name.winfo_ismapped():
            self.e_name.pack(side='left', fill='x', expand=True)
        c = self.cat.get()
        if c == 'Game':
            self.btn_pick_file.config(text='Choose Game ROM…')
            self.btn_pick_file.pack(side='left', padx=(0, 6))
            self.btn_clear_files.pack(side='left')
            self.name_lbl.config(text='Game Name:')
            self.sys_lbl.pack(side='left')
            self.sys_box.pack(side='left')
        elif c == 'TV Show':
            self.btn_pick_folder.config(text='Choose Season / Episode Folder…')
            self.btn_pick_folder.pack(side='left', padx=(0, 6))
            self.btn_clear_files.pack(side='left')
            self.e_name.pack_forget()
            self.show_combo.pack(side='left', fill='x', expand=True)
            self.refresh_existing_shows()
            self.name_lbl.config(text='Show Name:')
            self.sea_lbl.pack(side='left')
            self.sea_ent.pack(side='left')
            self.ep_lbl.pack(side='left')
            self.ep_ent.pack(side='left', padx=(4, 0))
            self.aud_btn.pack(side='right')
        elif c in ('Music', 'Story'):
            self.btn_pick_file.config(text='Add Track(s)…' if c == 'Music' else 'Add Chapter(s)…')
            self.btn_pick_folder.config(text='Add Album Folder…' if c == 'Music' else 'Add Book Folder…')
            self.btn_pick_file.pack(side='left', padx=(0, 6))
            self.btn_pick_folder.pack(side='left', padx=(0, 6))
            self.btn_clear_files.pack(side='left')
            self.name_lbl.config(text='Playlist Name:' if c == 'Music' else 'Story / Book Title:')
        else:
            self.btn_pick_file.config(text='Choose Movie File…')
            self.btn_pick_file.pack(side='left', padx=(0, 6))
            self.btn_clear_files.pack(side='left')
            self.name_lbl.config(text='Movie Title:')
            self.aud_btn.pack(side='right')

    def update_preview(self, img_file):
        self.art_path.set(str(img_file))
        try:
            from PIL import Image, ImageTk
            with Image.open(img_file) as im:
                im.thumbnail((180, 180))
                self.thumb_img = ImageTk.PhotoImage(im)
                self.preview.config(image=self.thumb_img, text='')
                return
        except Exception:
            pass
        self.preview.config(image='', text=Path(img_file).name)

    def pick_image(self):
        res = run_dialog('Choose Cover or Poster Image', Path.home() / 'Downloads', multi=False, patterns='*.jpg *.jpeg *.png *.webp')
        if res:
            self.update_preview(res[0])

    def pick_library(self):
        res = run_dialog('Choose Library Folder', self.lib_dir.get(), pick_dir=True)
        if res:
            self.lib_dir.set(res[0])
            self.refresh_os_default()
            self.reload_send_tab()

    def allowed_set(self):
        c = self.cat.get()
        return ROMS if c == 'Game' else (AUDIO if c in ('Music', 'Story') else VIDEOS)

    def add_paths(self, paths):
        valid = self.allowed_set()
        for raw in paths:
            p = Path(raw).resolve()
            if p.suffix.lower() in valid and p not in self.items:
                self.items.append(p)
                self.listbox.insert('end', p.name)
                if not self.name_var.get().strip():
                    guess = re.sub(r'\s*\((?:1080p|720p|480p|2160p|4K|USA|Europe|World|Rev.*?)\)', '', p.stem, flags=re.I).strip()
                    if self.cat.get() == 'TV Show':
                        m_ep = re.search(r'[\s._-]+S(\d{1,2})E(\d{1,2})\b.*', guess, flags=re.I)
                        if m_ep:
                            self.sea_var.set(m_ep.group(1).zfill(2))
                            self.ep_var.set(str(int(m_ep.group(2))))
                            guess = guess[:m_ep.start()].strip(' -._')
                        else:
                            guess = re.sub(r'[\s._-]+Season\s*\d+.*', '', guess, flags=re.I).strip(' -._')
                    self.name_var.set(guess)
                if not self.art_path.get().strip():
                    for cand in sorted(p.parent.iterdir()):
                        if cand.is_file() and cand.suffix.lower() in IMAGES:
                            self.update_preview(cand)
                            break
        self.msg.set(f"{len(self.items)} file(s) ready.")

    def pick_files(self):
        c = self.cat.get()
        single = c in ('Game', 'Movie')
        pats = " ".join("*" + e for e in sorted(self.allowed_set()))
        start = NAS_MEDIA.parent if NAS_MEDIA.parent.is_dir() else (Path.home() / 'Downloads')
        chosen = run_dialog(f'Choose {c} File', start, multi=not single, patterns=pats)
        if chosen:
            if single:
                self.clear_files()
            self.add_paths(chosen)

    def pick_folder(self):
        start = NAS_MEDIA.parent if NAS_MEDIA.parent.is_dir() else (Path.home() / 'Downloads')
        res = run_dialog('Choose Folder', start, pick_dir=True)
        if res:
            self.add_paths(sorted(x for x in Path(res[0]).rglob('*') if x.is_file()))

    def clear_files(self):
        self.items.clear()
        self.audio_map.clear()
        self.listbox.delete(0, 'end')
        self.msg.set('Cleared.')

    def pick_audio_stream(self):
        sel = self.listbox.curselection()
        if not sel:
            messagebox.showinfo('Audio Track', 'Click a video in the list first.')
            return
        fp = find_bin('ffprobe')
        if not fp:
            return
        src = self.items[sel[0]]
        tracks = [s for s in scan_media(fp, src).get('streams', []) if s.get('codec_type') == 'audio']
        if len(tracks) <= 1:
            messagebox.showinfo('Audio Track', 'This video only has one audio track.')
            return
        win = tk.Toplevel(self.root)
        win.title('Choose Audio Language')
        choice = tk.IntVar(value=self.audio_map.get(src, tracks[0]['index']))
        for t in tracks:
            tags = t.get('tags', {})
            lbl = f"Track {t['index']}: {tags.get('language', 'Unknown')} — {tags.get('title', 'Main')}"
            ttk.Radiobutton(win, text=lbl, variable=choice, value=t['index']).pack(anchor='w', padx=14, pady=4)
        def ok():
            self.audio_map[src] = choice.get()
            win.destroy()
        ttk.Button(win, text='OK', command=ok).pack(pady=10)

    def toggle_mgr_item(self, event):
        if event.state & 0x0001:
            return None
        if self.mgr_list.size() == 0:
            return "break"
        idx = self.mgr_list.nearest(event.y)
        bbox = self.mgr_list.bbox(idx)
        if not bbox or not (bbox[1] <= event.y <= bbox[1] + bbox[3]):
            return "break"
        selecting = not self.mgr_list.selection_includes(idx)
        if selecting:
            self.mgr_list.selection_set(idx)
        else:
            self.mgr_list.selection_clear(idx)
        self.mgr_list.activate(idx)
        self.update_mgr_summary()
        if selecting:
            self.preview_sd_entry(self.mgr_entries[idx])
        else:
            self.refresh_sd_preview_fallback()
        return "break"

    def clear_mgr_selection(self):
        self.mgr_list.selection_clear(0, 'end')
        self.update_mgr_summary()

    def update_mgr_summary(self):
        self.update_pending_summary()

    def update_pending_summary(self):
        to_add = self.selected_bundles()
        to_rem = [self.mgr_entries[i] for i in self.mgr_list.curselection()]
        add_mb = sum(z.stat().st_size for z in to_add) / (1024 * 1024)
        rem_mb = sum(e['bytes'] for e in to_rem) / (1024 * 1024)
        parts = []
        if to_add:
            parts.append(f"Add {len(to_add)} ({add_mb:.0f} MB)")
        if to_rem:
            parts.append(f"Remove {len(to_rem)} ({rem_mb:.0f} MB)")
        self.pending_summary.set("Pending: " + (", ".join(parts) if parts else "None selected"))

    def selected_card(self):
        return next((c for c in self.cards if c['text'] == self.card_var.get()), None)

    def _ensure_card_mounted(self, card):
        if 'windows' in card:
            current = card_ops.revalidate_windows_card(card)
            return Path(current['mp']), None
        mp, dev = card['mp'], card['dev']
        if mp and Path(mp).is_dir():
            return Path(mp), None
        ud = find_bin('udisksctl')
        if not ud:
            raise RuntimeError('udisksctl not found; mount the GAMES SD card partition first.')
        res = subprocess.run([ud, 'mount', '-b', dev, '--no-user-interaction'], capture_output=True, text=True, check=True)
        m = re.search(r'at\s+(/\S+)', res.stdout)
        mounted_path = Path(m.group(1).rstrip('.'))
        return mounted_path, dev

    def eject_card_now(self):
        card = self.selected_card()
        if not card:
            messagebox.showinfo('Eject Card', 'No handheld SD card is currently detected.')
            return
        try:
            if 'windows' in card:
                card_ops.eject_windows_card(card)
            else:
                ud = find_bin('udisksctl')
                if not ud or not card['dev'].startswith('/dev/'):
                    raise RuntimeError('Safe eject is unavailable for this device.')
                card_ops.sync_filesystems()
                subprocess.run([ud, 'unmount', '-b', card['dev'], '--no-user-interaction'], check=True)
            self.post_card_action_refresh(True)
            self.msg.set('SD card ejected — safe to remove.')
        except Exception as exc:
            messagebox.showerror('Eject Card', str(exc))

    def post_card_action_refresh(self, ejected):
        self.clear_send_selection()
        self.clear_mgr_selection()
        self.refresh_sd_preview_fallback()
        if ejected:
            self.mgr_list.delete(0, 'end')
            self.mgr_entries.clear()
            self.reload_send_tab()
            self.space_lbl.config(text='SD card ejected — safe to remove.')
        else:
            self.scan_card_content()

    def scan_card_content(self):
        self.scanned_card = None
        self.reload_send_tab()
        card = self.selected_card()
        if not card:
            self.mgr_list.delete(0, 'end')
            self.mgr_entries.clear()
            if not self.mgr_space_lbl.cget('text'):
                self.mgr_space_lbl.config(text='No handheld SD card detected.')
            return
        try:
            root_mp, _ = self._ensure_card_mounted(card)
            self.reload_send_tab()
        except Exception as e:
            messagebox.showerror('Scan Card', str(e))
            return

        entries = []
        # 1. Movies
        mov_dir = root_mp / 'movies'
        if mov_dir.is_dir():
            for f in sorted(mov_dir.iterdir()):
                if f.is_file() and f.suffix.lower() in VIDEOS:
                    related = [f] + [art for art in mov_dir.glob(f"{f.stem}.*") if art.suffix.lower() in IMAGES]
                    sz = sum(x.stat().st_size for x in related if x.is_file())
                    entries.append({'cat': 'Movie', 'label': f"[Movie]  {f.stem}", 'paths': related, 'bytes': sz})

        # 2. TV Shows (individual episodes)
        tv_dir = root_mp / 'tvshows'
        if tv_dir.is_dir():
            for show in sorted(tv_dir.iterdir()):
                if not show.is_dir() or show.name.startswith('.'):
                    continue
                for ep in sorted(show.rglob('*')):
                    if ep.is_file() and ep.suffix.lower() in VIDEOS:
                        sz = ep.stat().st_size
                        rel_ep = ep.relative_to(show).as_posix()
                        entries.append({'cat': 'TV Episode', 'label': f"[TV Show]  {show.name} / {rel_ep}", 'paths': [ep], 'bytes': sz, 'show_dir': show})

        # 3. Music / Story Playlists (per playlist folder)
        mus_dir = root_mp / 'music'
        if mus_dir.is_dir():
            for pl in sorted(mus_dir.iterdir()):
                if pl.is_dir() and not pl.name.startswith('.'):
                    sz = sum(x.stat().st_size for x in pl.rglob('*') if x.is_file())
                    entries.append({'cat': 'Playlist', 'label': f"[Music / Story]  {pl.name}", 'paths': [pl], 'bytes': sz})

        # 4. Games (per ROM file + matching artwork)
        for sys_name in SYSTEMS:
            sdir = root_mp / sys_name
            if not sdir.is_dir():
                continue
            for rom in sorted(sdir.iterdir()):
                if rom.is_file() and rom.suffix.lower() in ROMS:
                    related = [rom] + [art for art in sdir.glob(f"{rom.stem}.*") if art.suffix.lower() in IMAGES]
                    sz = sum(x.stat().st_size for x in related if x.is_file())
                    entries.append({'cat': 'Game', 'label': f"[{sys_name.upper()} Game]  {rom.stem}", 'paths': related, 'bytes': sz})

        self.scanned_card = card
        self.mgr_entries = entries
        self.mgr_list.delete(0, 'end')
        for e in entries:
            mb = e['bytes'] / (1024 * 1024)
            self.mgr_list.insert('end', f"{e['label']}  ({mb:.1f} MB)")

        free_gb = shutil.disk_usage(root_mp).free / (1024 ** 3)
        self.mgr_space_lbl.config(text=f"Found {len(entries)} item(s) on SD card — {free_gb:.1f} GB free")
        self.update_mgr_summary()

    def start_apply_card_changes(self):
        to_add = self.selected_bundles()
        to_rem = [self.mgr_entries[i] for i in self.mgr_list.curselection()]
        card = self.selected_card()
        if not card:
            messagebox.showinfo('Manage SD Card', 'Plug in a handheld SD card and click Scan Card first.')
            return
        if to_rem and card != self.scanned_card:
            messagebox.showinfo('Manage SD Card', 'Rescan the selected SD card before removing content.')
            return
        if not to_add and not to_rem:
            messagebox.showinfo('Manage SD Card', 'Select items to add from Library or remove from On SD Card first.')
            return
        if to_rem:
            if not messagebox.askyesno('Confirm Changes', f"Remove {len(to_rem)} item(s) and add {len(to_add)} item(s) on this SD card?"):
                return
        self.cancel_flag.clear()
        self.set_locked(True)
        threading.Thread(
            target=self.run_apply_card_changes,
            args=(card, to_rem, to_add),
            daemon=True,
        ).start()

    def run_apply_card_changes(self, card, to_rem, to_add):
        try:
            dest, _ = self._ensure_card_mounted(card)
            validate = (lambda: card_ops.revalidate_windows_card(card)) if 'windows' in card else (lambda: None)
            card_ops.apply_media_changes(
                dest, to_rem, to_add, set(SYSTEMS) | {'movies', 'tvshows', 'music'}, VIDEOS,
                lambda: check_cancel(self.cancel_flag),
                lambda pct, msg: self.q.put(('pct', pct, msg)), validate,
            )
            self.q.put(('done', True, f"Updated SD card (removed {len(to_rem)}, added {len(to_add)}). Click Finish & Eject when done."))
            self.root.after(150, lambda: self.post_card_action_refresh(False))
        except PackCancelled:
            self.q.put(('done', False, 'Stopped.'))
        except Exception as e:
            self.q.put(('done', False, str(e)))

    def reload_send_tab(self):
        previous = self.card_var.get()
        scan_error = None
        try:
            self.cards = find_handheld_cards()
        except Exception as exc:
            self.cards = []
            scan_error = str(exc)
        if self.cards:
            vals = [c['text'] for c in self.cards]
            self.card_box['values'] = vals
            self.os_card_box['values'] = vals
            self.card_var.set(previous if previous in vals else vals[0])
            mp = self.selected_card()['mp']
            if mp and Path(mp).is_dir():
                free_gb = shutil.disk_usage(mp).free / (1024 ** 3)
                self.space_lbl.config(text=f"Free space on card: {free_gb:.1f} GB")
            else:
                self.space_lbl.config(text="Card will mount automatically when you click Send.")
        else:
            vals = ['No handheld SD card found — plug in SD card and click Scan']
            self.card_box['values'] = vals
            self.os_card_box['values'] = vals
            self.card_var.set(vals[0])
            self.space_lbl.config(text=scan_error or '')

        root_dir = Path(self.lib_dir.get()).expanduser()
        for folder in FOLDERS:
            self.cat_bundles[folder].clear()
            sub = root_dir / folder
            if sub.is_dir():
                self.cat_bundles[folder] = sorted(sub.glob('*.zip'))
            if folder != 'Games':
                lb = self.cat_boxes[folder]
                lb.delete(0, 'end')
                for z in self.cat_bundles[folder]:
                    mb = z.stat().st_size / (1024 * 1024)
                    lb.insert('end', f"{z.stem}  ({mb:.0f} MB)")

        existing_games = set(self.cat_bundles['Games'])
        self.selected_game_paths.intersection_update(existing_games)
        found_systems = sorted({z.stem.split(' - ', 1)[0].upper() for z in self.cat_bundles['Games'] if ' - ' in z.stem})
        filter_opts = ['All Systems'] + found_systems
        self.game_filter_box['values'] = filter_opts
        if self.game_filter_var.get() not in filter_opts:
            self.game_filter_var.set('All Systems')
        self.apply_game_filter()

    def apply_game_filter(self):
        wanted = self.game_filter_var.get()
        lb = self.cat_boxes['Games']
        lb.delete(0, 'end')
        self.visible_games = []
        for z in self.cat_bundles['Games']:
            sys_tag = z.stem.split(' - ', 1)[0].upper() if ' - ' in z.stem else 'OTHER'
            if wanted == 'All Systems' or sys_tag == wanted:
                self.visible_games.append(z)
                mb = z.stat().st_size / (1024 * 1024)
                lb.insert('end', f"{z.stem}  ({mb:.0f} MB)")
                if z in self.selected_game_paths:
                    lb.selection_set(len(self.visible_games) - 1)
        self.update_selected_summary()

    def on_game_select(self):
        lb = self.cat_boxes['Games']
        sel_indices = set(lb.curselection())
        for idx, z in enumerate(self.visible_games):
            if idx in sel_indices:
                self.selected_game_paths.add(z)
            else:
                self.selected_game_paths.discard(z)
        self.update_selected_summary()

    def selected_bundles(self):
        chosen = [z for z in self.cat_bundles['Games'] if z in self.selected_game_paths]
        for folder in FOLDERS:
            if folder == 'Games':
                continue
            lb = self.cat_boxes[folder]
            for idx in lb.curselection():
                chosen.append(self.cat_bundles[folder][idx])
        return chosen

    def on_tab_changed(self, _event=None):
        if self.busy:
            return
        idx = self.tabs.index(self.tabs.select())
        if idx == 1:
            self.scan_card_content()
        elif idx == 2:
            self.refresh_os_default()
            self.scan_os_targets()

    def show_sd_preview_from_bytes(self, raw_bytes, caption):
        try:
            import io
            from PIL import Image, ImageTk
            with Image.open(io.BytesIO(raw_bytes)) as im:
                im.thumbnail((56, 56))
                self.sd_thumb_img = ImageTk.PhotoImage(im)
                self.sd_preview_art.config(image=self.sd_thumb_img, text='', width=0)
                self.sd_preview_lbl.set(caption)
                return
        except Exception:
            pass
        self.sd_thumb_img = None
        self.sd_preview_art.config(image='', text='No art', width=10)
        self.sd_preview_lbl.set(caption)

    def preview_zip_bundle(self, zip_path):
        try:
            with zipfile.ZipFile(zip_path, 'r') as zf:
                art_name = next((n for n in zf.namelist() if Path(n).suffix.lower() in IMAGES), None)
                if art_name:
                    self.show_sd_preview_from_bytes(zf.read(art_name), f"Library: {zip_path.stem}")
                    return
        except Exception:
            pass
        self.show_sd_preview_from_bytes(b'', f"Library: {zip_path.stem}")

    def preview_sd_entry(self, entry):
        art_file = next((p for p in entry.get('paths', []) if p.is_file() and p.suffix.lower() in IMAGES), None)
        if not art_file and 'show_dir' in entry:
            art_file = next((p for p in entry['show_dir'].glob('poster.*') if p.is_file()), None)
        if not art_file and entry.get('cat') == 'Playlist':
            pl = entry['paths'][0]
            art_file = next((p for p in pl.glob('cover.*') if p.is_file()), None)
        if art_file and art_file.is_file():
            self.show_sd_preview_from_bytes(art_file.read_bytes(), f"On SD Card: {entry['label']}")
        else:
            self.show_sd_preview_from_bytes(b'', f"On SD Card: {entry['label']}")

    def refresh_sd_preview_fallback(self):
        mgr_sel = self.mgr_list.curselection()
        if mgr_sel:
            self.preview_sd_entry(self.mgr_entries[mgr_sel[-1]])
            return
        lib_sel = self.selected_bundles()
        if lib_sel:
            self.preview_zip_bundle(lib_sel[-1])
            return
        self.sd_thumb_img = None
        self.sd_preview_art.config(image='', text='No preview', width=10)
        self.sd_preview_lbl.set('Click any item in Library or On SD Card to preview its cover art.')

    def toggle_list_item(self, event, folder):
        # Allow Shift+click range selection to behave normally
        if event.state & 0x0001:
            return None
        lb = self.cat_boxes[folder]
        if lb.size() == 0:
            return "break"
        idx = lb.nearest(event.y)
        bbox = lb.bbox(idx)
        if not bbox or not (bbox[1] <= event.y <= bbox[1] + bbox[3]):
            return "break"
        selecting = not lb.selection_includes(idx)
        if selecting:
            lb.selection_set(idx)
        else:
            lb.selection_clear(idx)
        lb.activate(idx)
        if folder == 'Games':
            self.on_game_select()
        else:
            self.update_selected_summary()
        if selecting:
            zp = self.visible_games[idx] if folder == 'Games' else self.cat_bundles[folder][idx]
            self.preview_zip_bundle(zp)
        else:
            self.refresh_sd_preview_fallback()
        return "break"

    def clear_send_selection(self):
        self.selected_game_paths.clear()
        for lb in self.cat_boxes.values():
            lb.selection_clear(0, 'end')
        self.update_selected_summary()

    def update_selected_summary(self):
        self.update_pending_summary()

    def set_locked(self, locked):
        self.busy = locked
        self.save_btn.config(state='disabled' if locked else 'normal')
        self.stop_btn.config(state='normal' if locked else 'disabled')
        cur_idx = self.tabs.index(self.tabs.select())
        for idx in range(self.tabs.index('end')):
            if idx != cur_idx:
                self.tabs.tab(idx, state='disabled' if locked else 'normal')
        for w in self.widgets:
            w.config(state='disabled' if locked else 'normal')
        if not locked:
            for box in (self.card_box, self.os_card_box, self.install_box, self.sys_box, self.game_filter_box):
                box.config(state='readonly')
            if self.os_mode.get() == 'flash':
                self.os_backup_box.config(state='disabled')

    def start_pack(self):
        c = self.cat.get()
        title = clean_label(self.name_var.get())
        art = Path(self.art_path.get().strip()) if self.art_path.get().strip() else None
        if not self.items or not title or not art or not art.is_file():
            messagebox.showinfo('Missing Details', 'Please choose your files, enter a title, and pick a cover image.')
            return
        if c in ('Game', 'Movie') and len(self.items) != 1:
            messagebox.showinfo(c, f'Please select 1 file for a {c}.')
            return

        sea, ep1 = '01', 1
        if c == 'TV Show':
            raw_season = self.sea_var.get().strip()
            raw_episode = self.ep_var.get().strip() or '1'
            if not re.fullmatch(r'[0-9]{1,2}', raw_season) or not re.fullmatch(r'[0-9]{1,3}', raw_episode) or int(raw_episode) < 1:
                messagebox.showinfo('TV Show', 'Enter a season from 0 to 99 and a positive episode number (1–999).')
                return
            sea, ep1 = raw_season.zfill(2), int(raw_episode)
        sys_name = self.sys_var.get().strip().lower()
        sub = {'Game': 'Games', 'Movie': 'Movies', 'TV Show': 'TV Shows', 'Music': 'Music', 'Story': 'Music'}[c]
        if c == 'Game':
            zname = f"{sys_name.upper()} - {title}.zip"
        elif c == 'TV Show':
            ep2 = ep1 + len(self.items) - 1
            tag = f"E{ep1:02d}" if ep1 == ep2 else f"E{ep1:02d}-E{ep2:02d}"
            zname = f"{title} - Season {sea} ({tag}).zip"
        else:
            zname = f"{title}.zip"

        out_zip = Path(self.lib_dir.get()).expanduser() / sub / zname
        if out_zip.exists():
            messagebox.showinfo('Already Saved', f"{zname} is already in your library.")
            return

        self.cancel_flag.clear()
        self.set_locked(True)
        threading.Thread(
            target=self.run_pack,
            args=(c, title, sys_name, sea, ep1, c == 'Story', True, art, list(self.items), out_zip, dict(self.audio_map)),
            daemon=True,
        ).start()

    def run_pack(self, c, title, sys_name, sea, ep1, is_story, norm_audio, art, files, out_zip, audio_map):
        stage = Path(tempfile.mkdtemp(prefix='kiddos-'))
        payload = stage / 'payload'
        try:
            if c == 'Game':
                rel, cover = Path(sys_name), Path(sys_name) / f"{title}.jpg"
            elif c == 'Movie':
                rel, cover = Path('movies'), Path('movies') / f"{title}.jpg"
            elif c == 'TV Show':
                rel, cover = Path('tvshows') / title / f"Season {sea}", Path('tvshows') / title / 'poster.jpg'
            else:
                rel, cover = Path('music') / title, Path('music') / title / 'cover.jpg'

            (payload / rel).mkdir(parents=True, exist_ok=True)
            self.q.put(('pct', 3, 'Preparing cover image…'))
            save_art(art, payload / cover)

            if c == 'Game':
                shutil.copy2(files[0], payload / rel / f"{title}{files[0].suffix.lower()}")
            elif c in ('Music', 'Story'):
                if is_story:
                    (payload / rel / 'playlist.conf').write_text('playback_mode=story\n', encoding='utf-8')
                ff = find_bin('ffmpeg') if norm_audio else None
                done_tracks = [0]
                t_lock = threading.Lock()
                def prep_track(idx, trk):
                    if self.cancel_flag.is_set():
                        return
                    stem = clean_label(trk.stem)
                    if not re.match(r'^\d{2,3}\s*[-._]', stem):
                        stem = f"{idx:02d} - {stem}"
                    if ff:
                        out_trk = payload / rel / f"{stem}.m4a"
                        ch, br = ('1', '64k') if is_story else ('2', '192k')
                        subprocess.run(
                            [ff, '-nostdin', '-hide_banner', '-loglevel', 'error', '-y', '-i', str(trk),
                             '-vn', '-af', 'dynaudnorm=f=250:g=31:p=0.85', '-c:a', 'aac', '-ac', ch, '-b:a', br, '-ar', '48000', str(out_trk)],
                            check=True,
                        )
                    else:
                        shutil.copy2(trk, payload / rel / f"{stem}{trk.suffix.lower()}")
                    with t_lock:
                        done_tracks[0] += 1
                        self.q.put(('pct', 10 + done_tracks[0] / len(files) * 80, f'Prepared track {done_tracks[0]} of {len(files)}…'))

                with concurrent.futures.ThreadPoolExecutor(max_workers=min(len(files), max(2, os.cpu_count() or 4))) as pool:
                    for fut in concurrent.futures.as_completed([pool.submit(prep_track, i, trk) for i, trk in enumerate(files, 1)]):
                        fut.result()
            else:
                ff, fp = find_bin('ffmpeg'), find_bin('ffprobe')
                if not ff or not fp:
                    raise RuntimeError('Install FFmpeg and ffprobe before converting videos.')
                enc_used = detect_video_encoder(ff)
                workers = min(len(files), 2 if enc_used != 'libx264' else max(2, min(4, (os.cpu_count() or 4) // 2)))
                per_threads = max(2, (os.cpu_count() or 4) // workers) if enc_used == 'libx264' else 0
                prog_lock = threading.Lock()
                staging_lock = threading.Lock()
                per_file_pct = [0.0] * len(files)
                completed_count = [0]
                batch_stop = threading.Event()

                class BatchCancel:
                    def is_set(inner):
                        return self.cancel_flag.is_set() or batch_stop.is_set()

                    def wait(inner, seconds):
                        # Check both stop events while waiting between retries.
                        for _ in range(int(seconds * 10)):
                            if inner.is_set() or self.cancel_flag.wait(0.1):
                                return True
                        return inner.is_set()

                cancel = BatchCancel()
                inputs = stage / 'inputs'
                inputs.mkdir()
                destinations = []
                for i, src in enumerate(files):
                    if c == 'Movie':
                        stem = title
                    else:
                        stem = clean_label(src.stem)
                        if not re.search(r'S\d{2}E\d{2}', stem, re.I):
                            stem = f"{title} - S{sea}E{ep1 + i:02d} - {stem}"
                    destinations.append(payload / rel / f"{stem}.mp4")
                if len({str(p).casefold() for p in destinations}) != len(destinations):
                    raise RuntimeError('Multiple videos would have the same output filename. Rename the source files and try again.')

                def status(message):
                    with prog_lock:
                        self.q.put(('pct', 3 + sum(per_file_pct) / len(files) * 89, message))

                def convert_one(idx_zero, src):
                    check_cancel(cancel)
                    local_src = src
                    try:
                        if '/gvfs/' in str(src):
                            # Never run concurrent bulk reads against the GVFS share.
                            local_src = inputs / f"{idx_zero}{src.suffix.lower()}"
                            with staging_lock:
                                check_cancel(cancel)
                                status(f"Copying video {idx_zero + 1}/{len(files)} locally: {src.name}")
                                copy_media_checked(src, local_src, cancel, status)

                        def update(p_val):
                            with prog_lock:
                                per_file_pct[idx_zero] = max(per_file_pct[idx_zero], p_val)
                                overall = 3 + sum(per_file_pct) / len(files) * 89
                                self.q.put(('pct', overall, f"Converting ({completed_count[0]}/{len(files)} done, {enc_used}, {workers}x parallel)…"))

                        encode_video(ff, fp, local_src, destinations[idx_zero],
                                     audio_map.get(src), per_threads, cancel, update)
                        with prog_lock:
                            completed_count[0] += 1
                        update(1.0)
                    except PackCancelled:
                        raise
                    except Exception as exc:
                        raise RuntimeError(f"Video {idx_zero + 1}/{len(files)}: {src.name}\n{exc}") from exc
                    finally:
                        if local_src != src:
                            local_src.unlink(missing_ok=True)

                with concurrent.futures.ThreadPoolExecutor(max_workers=workers) as pool:
                    futs = [pool.submit(convert_one, i, src) for i, src in enumerate(files)]
                    try:
                        for fut in concurrent.futures.as_completed(futs):
                            fut.result()
                    except BaseException:
                        batch_stop.set()
                        for fut in futs:
                            fut.cancel()
                        raise

            if self.cancel_flag.is_set():
                self.q.put(('done', False, 'Stopped.'))
                return

            self.q.put(('pct', 94, 'Packaging bundle locally…'))
            local_zip = stage / 'bundle.zip'
            with zipfile.ZipFile(local_zip, 'w', compression=zipfile.ZIP_STORED) as zf:
                for item in sorted(payload.rglob('*')):
                    check_cancel(self.cancel_flag)
                    if item.is_file():
                        zf.write(item, item.relative_to(payload).as_posix())

            self.q.put(('pct', 97, 'Copying bundle to library…'))
            out_zip.parent.mkdir(parents=True, exist_ok=True)
            copy_media_checked(local_zip, out_zip, self.cancel_flag,
                               lambda msg: self.q.put(('pct', 97, msg)))
            self.q.put(('done', True, f"Saved '{out_zip.stem}' to your library!"))
        except PackCancelled:
            self.q.put(('done', False, 'Stopped.'))
        except Exception as e:
            self.q.put(('done', False, str(e)))
        finally:
            shutil.rmtree(stage, ignore_errors=True)

    def tick(self):
        try:
            while True:
                kind, a, b = self.q.get_nowait()
                if kind == 'pct':
                    self.bar['value'] = a
                    self.msg.set(b)
                else:
                    self.set_locked(False)
                    self.bar['value'] = 100 if a else 0
                    self.msg.set(b)
                    if a:
                        self.reload_send_tab()
                    elif b != 'Stopped.':
                        messagebox.showerror('Notice', b)
        except queue.Empty:
            pass
        self.root.after(100, self.tick)

    def refresh_os_default(self):
        if not hasattr(self, 'os_img_var'):
            return
        current = self.os_img_var.get()
        if not current or current == self._auto_os_path:
            self._auto_os_path = (default_os_install(self.lib_dir.get(), HERE.parent.parent / 'Build-Workspace')
                                  if self.os_mode.get() == 'flash' else default_os_update(self.lib_dir.get()))
            self.os_img_var.set(self._auto_os_path)

    def pick_os_image(self):
        library = Path(self.lib_dir.get()).expanduser()
        ws = HERE.parent.parent / 'Build-Workspace'
        start = library if library.is_dir() else (ws if ws.is_dir() else (Path.home() / 'Downloads'))
        flash = self.os_mode.get() == 'flash'
        picked = run_dialog('Choose full OS image (.img)' if flash else 'Choose OS update bundle (.zip)', start, multi=False, patterns='*.img' if flash else '*.zip')
        if picked:
            self.os_img_var.set(picked[0])

    def start_os_update(self):
        if self.os_mode.get() == 'flash':
            self.start_fresh_install()
            return
        card = self.selected_card()
        if not card:
            messagebox.showinfo('Update KiddOS OS', 'Plug in a handheld SD card and click Scan for SD Card first.')
            return
        chosen_img = self.os_img_var.get().strip()
        if not chosen_img or not Path(chosen_img).is_file() or not chosen_img.lower().endswith('.zip'):
            messagebox.showinfo('Choose Update', 'Please choose a valid KiddOS OS update ZIP first.')
            return
        if 'windows' in card:
            if not card.get('boot_mp'):
                messagebox.showerror('Update KiddOS OS', 'RETROPIXEL has no drive letter. Assign one using Windows Disk Management, then rescan.')
                return
            if not chosen_img.lower().endswith('.zip'):
                messagebox.showerror('Update KiddOS OS', 'Windows requires a portable OS update ZIP exported from the .img on Linux.')
                return
            do_backup = self.os_backup_var.get()
            if do_backup:
                import ctypes
                if not ctypes.windll.shell32.IsUserAnAdmin():
                    messagebox.showerror('Update KiddOS OS', 'Restart Media Manager from an Administrator PowerShell window to back up the Linux STORAGE partition.')
                    return
            if not messagebox.askyesno('Update KiddOS OS',
                f"Update {card['text']}?\nBack up STORAGE: {'yes' if do_backup else 'NO'}\n"
                "Do not unplug the card during the update. Test on a spare card first."):
                return
            self.set_locked(True)
            threading.Thread(target=self.run_windows_update, args=(card, chosen_img, do_backup), daemon=True).start()
            return
        try:
            targets = installer.scan_install_targets()
            # Resolve the selected GAMES partition to its exact parent, never guess by stripping digits.
            rows = installer.linux_rows()
            row = next((r for r in rows if any(p['path'] == card['dev'] for p in (r.get('children') or []))), None)
            target = next((t for t in targets if row and t['id'] == row['path']), None)
            if target is None:
                raise RuntimeError('Cannot verify a safe removable parent disk for the selected card.')
        except Exception as exc:
            messagebox.showerror('Update OS', str(exc))
            return
        do_backup = self.os_backup_var.get()
        if not messagebox.askyesno('Update KiddOS OS', f"Update {target['text']}?\nBack up STORAGE: {'yes' if do_backup else 'NO'}"):
            return
        self.cancel_flag.clear()
        self.set_locked(True)
        threading.Thread(target=self.run_privileged_os, args=('update', target, chosen_img, do_backup, ''), daemon=True).start()

    def start_fresh_install(self):
        target = next((d for d in self.install_targets if d['text'] == self.install_var.get()), None)
        image = self.os_img_var.get()
        if not target:
            messagebox.showinfo('Fresh Install', 'Scan and explicitly select a removable SD card.')
            return
        try:
            length, _ = installer.image_layout(image)
            if target['identity']['size'] < length:
                raise RuntimeError('SD card is smaller than the image.')
            installer.revalidate(target, installer.scan_install_targets())
            if os.name == 'nt':
                import ctypes
                if not ctypes.windll.shell32.IsUserAnAdmin():
                    raise RuntimeError('Restart Media Manager from Administrator PowerShell to provision cards.')
        except Exception as exc:
            messagebox.showerror('Fresh Install', str(exc))
            return
        confirm = 'ERASE ' + target['id']
        typed = simpledialog.askstring('Erase selected SD card',
            f"ALL DATA ON {target['text']} WILL BE ERASED.\nUse only a blank or spare card.\nType {confirm} to proceed.")
        if typed != confirm:
            return
        self.cancel_flag.clear()
        self.set_locked(True)
        threading.Thread(target=self.run_privileged_os, args=('flash', target, image, False, typed), daemon=True).start()

    def run_privileged_os(self, action, target, source, do_backup, confirm):
        stage = None
        try:
            source = Path(source).resolve()
            if os.name != 'nt' and '/gvfs/' in str(source):
                # Root cannot normally read a per-user GVFS FUSE mount.
                cache = Path.home() / '.cache' / 'kiddos'
                cache.mkdir(parents=True, exist_ok=True)
                stage = Path(tempfile.mkdtemp(prefix='os-', dir=cache))
                copied = stage / source.name
                self.q.put(('pct', 1, 'Copying OS file locally for elevated helper…'))
                copy_media_checked(source, copied, self.cancel_flag)
                source = copied
            cmd = [sys.executable, str(HERE / 'kiddos_install.py'), action,
                   json.dumps(target), str(source), '--backup-dir', str(Path.home() / 'KiddOS-Backups'),
                   '--confirm', confirm]
            if not do_backup:
                cmd.append('--no-backup')
            if os.name != 'nt':
                cmd.insert(0, 'pkexec')
            proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                                    encoding='utf-8', errors='replace')
            last = ''
            last_event = None
            for line in proc.stdout:
                if line.strip():
                    last = line.strip()
                    try:
                        event = json.loads(last)
                        self.q.put(('pct', event['pct'], event['message']))
                        last_event = event
                    except (ValueError, KeyError, TypeError):
                        self.q.put(('pct', 0, last))
            if proc.wait():
                raise RuntimeError(last or 'OS operation failed. Do not boot a partially written card.')
            msg = (last_event['message'] if action == 'update' and last_event and last_event['pct'] == 100
                   else 'OS operation complete. Remove the card only after safe ejection.')
            self.q.put(('done', True, msg))
        except PackCancelled:
            self.q.put(('done', False, 'Stopped.'))
        except Exception as e:
            self.q.put(('done', False, str(e)))
        finally:
            if stage is not None:
                shutil.rmtree(stage, ignore_errors=True)

    def run_windows_update(self, card, bundle, do_backup):
        try:
            validate = lambda: card_ops.revalidate_windows_card(card)
            backup_path = []
            def backup():
                if do_backup:
                    backup_path.append(os_bundle.backup_storage(validate(), Path.home() / 'KiddOS-Backups'))
            os_bundle.apply_update(bundle, card['boot_mp'], card['mp'], validate, backup,
                                   lambda pct, msg: self.q.put(('pct', pct, msg)),
                                   workspace=Path.home() / 'KiddOS-Backups')
            self.q.put(('pct', 96, 'Finishing and ejecting the updated SD card…'))
            msg = card_ops.finish_os_update(
                lambda: card_ops.eject_windows_card(card),
                'KiddOS OS updated and verified. SD card ejected — safe to remove.',
            )
            if backup_path:
                msg += f' STORAGE backup: {backup_path[0]}'
            self.q.put(('done', True, msg))
        except Exception as exc:
            self.q.put(('done', False, str(exc)))

    def on_close(self):
        if self.busy:
            self.cancel_flag.set()
        else:
            self.root.destroy()

if __name__ == '__main__':
    root = tk.Tk()
    MediaManagerApp(root)
    root.mainloop()

