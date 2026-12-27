#!/usr/bin/env python3
import tkinter as tk
from tkinter import ttk, filedialog, messagebox
from pathlib import Path
import subprocess, shutil, threading, queue, json, os, re, tempfile, zipfile

VIDEO_EXT = {'.mp4', '.mkv', '.avi', '.mov', '.webm', '.m4v', '.mpg', '.mpeg', '.ts', '.wmv'}
AUDIO_EXT = {'.mp3', '.m4a', '.aac', '.flac', '.ogg', '.opus', '.wav', '.wma'}
ROM_EXT = {'.gb', '.gbc', '.gba', '.nes', '.sfc', '.smc', '.gen', '.md', '.bin', '.smd', '.ngp', '.ngc', '.zip', '.7z'}
IMG_EXT = {'.jpg', '.jpeg', '.png', '.webp'}
PLATFORMS = ['gb', 'gbc', 'gba', 'nes', 'snes', 'genesis', 'megadrive', 'ngp', 'ngpc', 'arcade']
ARCHIVE_FOLDERS = ('Games', 'Movies', 'TV Shows', 'Music')
BASE = Path(__file__).resolve().parent
SMB_SHARE_ROOT = Path("/run/user/1000/gvfs/smb-share:server=192.168.0.241,share=d_drive")
SMB_DEFAULT = SMB_SHARE_ROOT / "KiddOS Media"

def tool(name):
    for p in (BASE / (name + '.exe'), BASE / name):
        if p.is_file():
            return str(p)
    return shutil.which(name)

def native_pick_files(title, initial_dir, multiple=True, filter_label="Media files", patterns="*"):
    start = str(initial_dir if Path(initial_dir).is_dir() else Path.home())
    if not start.endswith('/'):
        start += '/'
    zenity = tool('zenity')
    if zenity:
        cmd = [zenity, '--file-selection', f'--title={title}', f'--filename={start}']
        if multiple:
            cmd.extend(['--multiple', '--separator=\n'])
        if patterns != "*":
            cmd.append(f'--file-filter={filter_label} | {patterns}')
            cmd.append('--file-filter=All files | *')
        res = subprocess.run(cmd, capture_output=True, text=True)
        if res.returncode == 0 and res.stdout.strip():
            return [p for p in res.stdout.strip().split('\n') if p]
        return []
    kdialog = tool('kdialog')
    if kdialog:
        cmd = [kdialog, '--getopenfilename', start, f'{patterns} | {filter_label}', '--title', title]
        if multiple:
            cmd.extend(['--multiple', '--separate-output'])
        res = subprocess.run(cmd, capture_output=True, text=True)
        if res.returncode == 0 and res.stdout.strip():
            return [p for p in res.stdout.strip().split('\n') if p]
        return []
    if multiple:
        return list(filedialog.askopenfilenames(title=title, initialdir=start))
    chosen = filedialog.askopenfilename(title=title, initialdir=start)
    return [chosen] if chosen else []

def native_pick_folder(title, initial_dir):
    start = str(initial_dir if Path(initial_dir).is_dir() else Path.home())
    if not start.endswith('/'):
        start += '/'
    zenity = tool('zenity')
    if zenity:
        res = subprocess.run([zenity, '--file-selection', '--directory', f'--title={title}', f'--filename={start}'], capture_output=True, text=True)
        return res.stdout.strip() if res.returncode == 0 else ''
    kdialog = tool('kdialog')
    if kdialog:
        res = subprocess.run([kdialog, '--getexistingdirectory', start, '--title', title], capture_output=True, text=True)
        return res.stdout.strip() if res.returncode == 0 else ''
    return filedialog.askdirectory(title=title, initialdir=start) or ''

def probe(fp, src):
    flags = subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0
    result = subprocess.run(
        [fp, '-v', 'error', '-show_streams', '-show_format', '-of', 'json', str(src)],
        capture_output=True, text=True, encoding='utf-8', errors='replace',
        timeout=30, creationflags=flags, check=True,
    )
    return json.loads(result.stdout)

def audio_tracks(info):
    return [x for x in info.get('streams', []) if x.get('codec_type') == 'audio']

def english_track(tracks):
    def english(t):
        tags = t.get('tags', {})
        lang = tags.get('language', '').lower().replace('_', '-')
        title = tags.get('title', '').lower()
        return lang.split('-')[0] in ('eng', 'en', 'english') or (lang in ('', 'und') and 'english' in title)
    candidates = [
        t for t in tracks
        if english(t)
        and not any(w in t.get('tags', {}).get('title', '').lower() for w in ('commentary', 'description', 'descriptive'))
        and not t.get('disposition', {}).get('comment', 0)
        and not t.get('disposition', {}).get('visual_impaired', 0)
    ]
    return next((t for t in candidates if t.get('disposition', {}).get('default')), candidates[0] if candidates else None)

def sanitize_name(name):
    cleaned = re.sub(r'[\\/:*?"<>|]+', ' ', name).strip()
    return re.sub(r'\s+', ' ', cleaned)

def prepare_poster(src_img, dst_img):
    try:
        from PIL import Image
        with Image.open(src_img) as im:
            rgb = im.convert('RGB')
            rgb.thumbnail((720, 720), Image.Resampling.LANCZOS)
            rgb.save(dst_img, format='JPEG', quality=90, optimize=True, progressive=False)
            return
    except ImportError:
        pass
    magick = tool('magick')
    if not magick:
        raise RuntimeError('Install python-pillow or imagemagick to resize cover/poster art')
    subprocess.run([magick, str(src_img), '-resize', '720x720>', '-strip', str(dst_img)], check=True)

def ffmpeg_command(ffmpeg, src, dst, audio_index=None):
    vf = "scale='min(640,iw)':'min(480,ih)':force_original_aspect_ratio=decrease,scale=trunc(iw/2)*2:trunc(ih/2)*2,setsar=1"
    return [
        ffmpeg, '-nostdin', '-hide_banner', '-loglevel', 'error', '-progress', 'pipe:1', '-y',
        '-i', str(src),
        '-map', '0:V:0',
        '-map', ('0:' + str(audio_index) if audio_index is not None else '0:a:0?'),
        '-vf', vf,
        '-c:v', 'libx264', '-profile:v', 'main', '-level:v', '3.1', '-pix_fmt', 'yuv420p',
        '-preset', 'fast', '-crf', '20', '-maxrate', '1500k', '-bufsize', '3000k',
        '-c:a', 'aac', '-profile:a', 'aac_low', '-ac', '2', '-b:a', '128k', '-ar', '48000',
        '-sn', '-dn', '-map_chapters', '-1', '-movflags', '+faststart',
        str(dst),
    ]

def detect_sd_targets():
    targets = []
    lsblk = tool('lsblk')
    if lsblk:
        try:
            res = subprocess.run([lsblk, '-J', '-o', 'NAME,PATH,LABEL,FSTYPE,SIZE,MOUNTPOINT,RM,TRAN'], capture_output=True, text=True, check=True)
            data = json.loads(res.stdout)
            def walk(nodes):
                for n in nodes:
                    label = (n.get('label') or '').strip()
                    fstype = (n.get('fstype') or '').lower()
                    mp = n.get('mountpoint') or ''
                    path = n.get('path') or ('/dev/' + n.get('name', ''))
                    size = n.get('size') or '?'
                    if label.upper() == 'GAMES' or (fstype == 'exfat' and mp and (Path(mp) / '.kiddos').exists()):
                        desc = f"{path} ({label or 'exFAT'}, {size}) — {'Mounted at ' + mp if mp else 'Unmounted (will auto-mount)'}"
                        targets.append({'path': path, 'mountpoint': mp, 'desc': desc})
                    walk(n.get('children') or [])
            walk(data.get('blockdevices') or [])
        except Exception:
            pass
    for base in (Path('/run/media'), Path('/media'), Path('/mnt')):
        if base.is_dir():
            for cand in base.rglob('GAMES'):
                if cand.is_dir() and not any(t['mountpoint'] == str(cand) for t in targets):
                    targets.append({'path': str(cand), 'mountpoint': str(cand), 'desc': f"Mounted folder: {cand}"})
    return targets

class App:
    def __init__(self, root):
        self.root = root
        self.files = []
        self.overrides = {}
        self.events = queue.Queue()
        self.stop = threading.Event()
        self.running = False
        self.controls = []
        self.archive_bundles = []
        self.sd_targets = []
        self.last_browse_dir = SMB_SHARE_ROOT if SMB_SHARE_ROOT.is_dir() else (Path.home() / 'Downloads')

        root.title('KiddOS Media Manager')
        root.geometry('980x760')
        root.minsize(720, 600)

        outer = ttk.Frame(root, padding=16)
        outer.pack(fill='both', expand=True)

        header = ttk.Frame(outer)
        header.pack(fill='x', pady=(0, 8))
        ttk.Label(header, text='KiddOS Media Manager', font=('TkDefaultFont', 19, 'bold')).pack(anchor='w')
        ttk.Label(header, text='Stage Games, Movies, TV Shows & Music Playlists into .zip bundles and send them to any handheld SD card').pack(anchor='w')

        arch_bar = ttk.LabelFrame(outer, text='KiddOS Media Archive Folder (Games/, Movies/, TV Shows/, Music/)', padding=8)
        arch_bar.pack(fill='x', pady=(0, 8))
        default_root = SMB_DEFAULT if SMB_DEFAULT.is_dir() else (Path.home() / 'KiddOS Media')
        self.out = tk.StringVar(value=str(default_root))
        e_out = ttk.Entry(arch_bar, textvariable=self.out)
        e_out.pack(side='left', fill='x', expand=True)
        self.controls.append(e_out)
        b_out = ttk.Button(arch_bar, text='Browse…', command=self.browse)
        b_out.pack(side='left', padx=(6, 0))
        self.controls.append(b_out)

        self.nb = ttk.Notebook(outer)
        self.nb.pack(fill='both', expand=True)

        self.tab_stage = ttk.Frame(self.nb, padding=10)
        self.tab_sd = ttk.Frame(self.nb, padding=10)
        self.nb.add(self.tab_stage, text='  1. Stage & Package into Archive  ')
        self.nb.add(self.tab_sd, text='  2. Send Bundles to SD Card  ')
        self.nb.bind('<<NotebookTabChanged>>', lambda _e: self.refresh_archive_and_sd())

        self._build_stage_tab(self.tab_stage)
        self._build_sd_tab(self.tab_sd)

        self.status = tk.StringVar(value='Ready.')
        ttk.Label(outer, textvariable=self.status, wraplength=920).pack(anchor='w', pady=(6, 4))
        self.progress = ttk.Progressbar(outer, maximum=100)
        self.progress.pack(fill='x')

        root.protocol('WM_DELETE_WINDOW', self.close)
        root.after(100, self.poll)
        self.refresh_archive_and_sd()

    def _build_stage_tab(self, f):
        meta = ttk.LabelFrame(f, text='Category, Title & Cover/Poster Art', padding=10)
        meta.pack(fill='x', pady=(0, 8))

        type_row = ttk.Frame(meta)
        type_row.pack(fill='x')
        self.kind = tk.StringVar(value='Movie')
        for val in ('Game', 'Movie', 'TV Season', 'Music Playlist'):
            rb = ttk.Radiobutton(type_row, text=val, variable=self.kind, value=val, command=self.toggle_kind)
            rb.pack(side='left', padx=(0, 14))
            self.controls.append(rb)

        title_row = ttk.Frame(meta)
        title_row.pack(fill='x', pady=(8, 0))
        self.title_label = ttk.Label(title_row, text='Movie Title:', width=15)
        self.title_label.pack(side='left')
        self.title_var = tk.StringVar()
        e_title = ttk.Entry(title_row, textvariable=self.title_var)
        e_title.pack(side='left', fill='x', expand=True)
        self.controls.append(e_title)

        self.platform_lbl = ttk.Label(title_row, text='  Platform:')
        self.platform_var = tk.StringVar(value='gb')
        self.platform_combo = ttk.Combobox(title_row, textvariable=self.platform_var, values=PLATFORMS, width=11, state='readonly')
        self.controls.append(self.platform_combo)

        self.season_lbl = ttk.Label(title_row, text='  Season #:')
        self.season_var = tk.StringVar(value='01')
        self.season_entry = ttk.Entry(title_row, textvariable=self.season_var, width=4)
        self.controls.append(self.season_entry)

        self.start_ep_lbl = ttk.Label(title_row, text='  Start Ep #:')
        self.start_ep_var = tk.StringVar(value='1')
        self.start_ep_entry = ttk.Entry(title_row, textvariable=self.start_ep_var, width=4)
        self.controls.append(self.start_ep_entry)

        self.story_var = tk.BooleanVar(value=False)
        self.story_chk = ttk.Checkbutton(title_row, text='Story / Audiobook mode', variable=self.story_var)
        self.controls.append(self.story_chk)

        art_row = ttk.Frame(meta)
        art_row.pack(fill='x', pady=(8, 0))
        ttk.Label(art_row, text='Cover / Poster:', width=15).pack(side='left')
        self.art_var = tk.StringVar()
        e_art = ttk.Entry(art_row, textvariable=self.art_var)
        e_art.pack(side='left', fill='x', expand=True)
        self.controls.append(e_art)
        b_art_dl = ttk.Button(art_row, text='From Downloads…', command=lambda: self.pick_art(Path.home() / 'Downloads'))
        b_art_dl.pack(side='left', padx=(6, 0))
        self.controls.append(b_art_dl)
        b_art = ttk.Button(art_row, text='Browse Image…', command=self.pick_art)
        b_art.pack(side='left', padx=(6, 0))
        self.controls.append(b_art)

        src_box = ttk.LabelFrame(f, text='Source File(s) / Playlist Tracks', padding=10)
        src_box.pack(fill='both', expand=True, pady=(0, 8))

        jump_bar = ttk.Frame(src_box)
        jump_bar.pack(fill='x', pady=(0, 6))
        ttk.Label(jump_bar, text='Quick Add From:').pack(side='left', padx=(0, 6))
        shortcuts = [
            ('Downloads', Path.home() / 'Downloads'),
            ('d_drive Share', SMB_SHARE_ROOT),
            ('Movies Share', SMB_SHARE_ROOT / 'MOVIES'),
            ('TV Share', SMB_SHARE_ROOT / 'TV SHOWS'),
            ('Music Share', SMB_SHARE_ROOT / 'MUSIC'),
            ('Home', Path.home()),
        ]
        for label, target_dir in shortcuts:
            b = ttk.Button(jump_bar, text=label, command=lambda d=target_dir: self.add(d))
            b.pack(side='left', padx=(0, 5))
            self.controls.append(b)

        bar = ttk.Frame(src_box)
        bar.pack(fill='x')
        for label, fn in [
            ('Add File(s)…', self.add),
            ('Add Folder…', self.folder),
            ('Move Up', lambda: self.move_item(-1)),
            ('Move Down', lambda: self.move_item(1)),
            ('Remove Selected', self.remove_selected),
            ('Clear', self.clear),
        ]:
            b = ttk.Button(bar, text=label, command=fn)
            b.pack(side='left', padx=(0, 6))
            self.controls.append(b)

        self.b_aud = ttk.Button(bar, text='Choose Video Audio Track…', command=self.choose_audio)
        self.b_aud.pack(side='right')
        self.controls.append(self.b_aud)

        self.list = tk.Listbox(src_box, height=8)
        self.list.pack(fill='both', expand=True, pady=8)

        audio_bar = ttk.Frame(src_box)
        audio_bar.pack(fill='x')
        self.mode = tk.StringVar(value='Prefer English (skip ambiguous)')
        ttk.Label(audio_bar, text='Video Audio Track:').pack(side='left')
        for label in ['Prefer English (skip ambiguous)', 'First audio track']:
            rb = ttk.Radiobutton(audio_bar, text=label, variable=self.mode, value=label)
            rb.pack(side='left', padx=6)
            self.controls.append(rb)

        actions = ttk.Frame(f)
        actions.pack(fill='x')
        self.start = ttk.Button(actions, text='Save .zip Bundle to Archive', command=self.run_stage)
        self.start.pack(side='left')
        self.cancel = ttk.Button(actions, text='Cancel', command=self.stop.set, state='disabled')
        self.cancel.pack(side='left', padx=8)

    def _build_sd_tab(self, f):
        top = ttk.LabelFrame(f, text='Target Handheld SD Card (GAMES Partition)', padding=10)
        top.pack(fill='x', pady=(0, 8))

        row = ttk.Frame(top)
        row.pack(fill='x')
        self.sd_var = tk.StringVar()
        self.sd_combo = ttk.Combobox(row, textvariable=self.sd_var, state='readonly')
        self.sd_combo.pack(side='left', fill='x', expand=True)
        self.controls.append(self.sd_combo)
        b_ref = ttk.Button(row, text='Refresh SD Cards & Archive', command=self.refresh_archive_and_sd)
        b_ref.pack(side='left', padx=(6, 0))
        self.controls.append(b_ref)

        mid = ttk.LabelFrame(f, text='Archived Bundles Ready to Send (Select one or more)', padding=10)
        mid.pack(fill='both', expand=True, pady=(0, 8))

        sel_bar = ttk.Frame(mid)
        sel_bar.pack(fill='x', pady=(0, 6))
        for label, fn in [
            ('Select All', lambda: self.bundle_list.select_set(0, 'end')),
            ('Select None', lambda: self.bundle_list.selection_clear(0, 'end')),
        ]:
            b = ttk.Button(sel_bar, text=label, command=fn)
            b.pack(side='left', padx=(0, 6))
            self.controls.append(b)

        self.eject_var = tk.BooleanVar(value=True)
        chk = ttk.Checkbutton(sel_bar, text='Safely unmount SD card when finished', variable=self.eject_var)
        chk.pack(side='right')
        self.controls.append(chk)

        self.bundle_list = tk.Listbox(mid, selectmode='extended', height=12)
        self.bundle_list.pack(fill='both', expand=True)

        actions = ttk.Frame(f)
        actions.pack(fill='x')
        self.send_btn = ttk.Button(actions, text='Send Selected Bundles to SD Card', command=self.run_send_sd)
        self.send_btn.pack(side='left')
        self.controls.append(self.send_btn)

    def refresh_archive_and_sd(self):
        self.sd_targets = detect_sd_targets()
        if self.sd_targets:
            self.sd_combo['values'] = [t['desc'] for t in self.sd_targets]
            if self.sd_var.get() not in self.sd_combo['values']:
                self.sd_var.set(self.sd_targets[0]['desc'])
        else:
            self.sd_combo['values'] = ['No GAMES SD card detected — insert SD card and click Refresh']
            self.sd_var.set(self.sd_combo['values'][0])

        self.archive_bundles = []
        self.bundle_list.delete(0, 'end')
        root_dir = Path(self.out.get()).expanduser()
        if root_dir.is_dir():
            for folder in ARCHIVE_FOLDERS:
                sub = root_dir / folder
                if sub.is_dir():
                    for zp in sorted(sub.glob('*.zip')):
                        size_mib = zp.stat().st_size / (1024 * 1024)
                        self.archive_bundles.append(zp)
                        self.bundle_list.insert('end', f"[{folder}]  {zp.name}  ({size_mib:.1f} MiB)")

    def allowed_exts(self):
        k = self.kind.get()
        if k == 'Game':
            return ROM_EXT
        if k == 'Music Playlist':
            return AUDIO_EXT
        return VIDEO_EXT

    def filter_spec(self):
        exts = sorted(self.allowed_exts())
        return f"{self.kind.get()} files", " ".join("*" + e for e in exts)

    def toggle_kind(self):
        for w in (self.platform_lbl, self.platform_combo, self.season_lbl, self.season_entry, self.start_ep_lbl, self.start_ep_entry, self.story_chk):
            w.pack_forget()
        k = self.kind.get()
        if k == 'Game':
            self.title_label.config(text='Game Title:')
            self.platform_lbl.pack(side='left')
            self.platform_combo.pack(side='left', padx=(4, 0))
        elif k == 'TV Season':
            self.title_label.config(text='Show Name:')
            self.season_lbl.pack(side='left')
            self.season_entry.pack(side='left', padx=(4, 0))
            self.start_ep_lbl.pack(side='left')
            self.start_ep_entry.pack(side='left', padx=(4, 0))
        elif k == 'Music Playlist':
            self.title_label.config(text='Playlist Name:')
            self.story_chk.pack(side='left', padx=(10, 0))
        else:
            self.title_label.config(text='Movie Title:')

    def pick_art(self, start_dir=None):
        base = start_dir if (start_dir and Path(start_dir).is_dir()) else (Path.home() / 'Downloads')
        chosen = native_pick_files('Select Cover or Poster Image', base, multiple=False, filter_label='Images', patterns='*.jpg *.jpeg *.png *.webp')
        if chosen:
            self.art_var.set(chosen[0])

    def refresh_list(self):
        self.list.delete(0, 'end')
        for p in self.files:
            suffix = f' [audio stream {self.overrides[p]}]' if p in self.overrides else ''
            self.list.insert('end', str(p) + suffix)

    def insert(self, paths):
        exts = self.allowed_exts()
        added = 0
        for p in paths:
            p = Path(p).resolve()
            if p.parent.is_dir():
                self.last_browse_dir = p.parent
            if p.suffix.lower() in exts and p not in self.files:
                self.files.append(p)
                added += 1
                if not self.title_var.get().strip():
                    guess = re.sub(r'\s*\((?:1080p|720p|480p|2160p|4K|USA|Europe|World|Rev.*?|v\d.*?)\)', '', p.stem, flags=re.I).strip()
                    self.title_var.set(guess)
                if not self.art_var.get().strip():
                    for cand in sorted(p.parent.iterdir()):
                        if cand.is_file() and cand.suffix.lower() in IMG_EXT:
                            self.art_var.set(str(cand))
                            break
        self.refresh_list()
        self.status.set(f'{len(self.files)} file(s) queued (+{added} added)')

    def move_item(self, delta):
        sel = self.list.curselection()
        if not sel:
            return
        idx = sel[0]
        new_idx = idx + delta
        if 0 <= new_idx < len(self.files):
            self.files[idx], self.files[new_idx] = self.files[new_idx], self.files[idx]
            self.refresh_list()
            self.list.selection_set(new_idx)

    def remove_selected(self):
        sel = self.list.curselection()
        if not sel:
            return
        p = self.files.pop(sel[0])
        self.overrides.pop(p, None)
        self.refresh_list()
        self.status.set(f'{len(self.files)} file(s) queued')

    def choose_audio(self):
        if self.kind.get() not in ('Movie', 'TV Season'):
            messagebox.showinfo('Audio Track', 'Audio track selection applies to Movies and TV Shows.')
            return
        selected = self.list.curselection()
        if not selected:
            messagebox.showinfo('Audio', 'Select a video in the queue first.')
            return
        src = self.files[selected[0]]
        fp = tool('ffprobe')
        if not fp:
            messagebox.showerror('Missing FFprobe', 'Install FFprobe first.')
            return
        try:
            tracks = audio_tracks(probe(fp, src))
        except Exception as e:
            messagebox.showerror('Audio scan', str(e))
            return
        if not tracks:
            messagebox.showinfo('Audio', 'No audio tracks found.')
            return
        win = tk.Toplevel(self.root)
        win.title('Choose audio track')
        win.transient(self.root)
        win.grab_set()
        ttk.Label(win, text=src.name, padding=12, wraplength=650).pack(anchor='w')
        preferred = english_track(tracks) or tracks[0]
        choice = tk.IntVar(value=self.overrides.get(src, preferred['index']))
        for t in tracks:
            tags = t.get('tags', {})
            label = f"Stream {t['index']} | {tags.get('language', 'Unknown')} | {tags.get('title', 'Untitled')} | {t.get('codec_name', '?')} | {t.get('channels', '?')} channels"
            ttk.Radiobutton(win, text=label, variable=choice, value=t['index']).pack(anchor='w', padx=15, pady=5)
        def save():
            self.overrides[src] = choice.get()
            self.refresh_list()
            win.destroy()
        ttk.Button(win, text='Use selected track', command=save).pack(pady=12)

    def add(self, start_dir=None):
        base = start_dir if (start_dir and Path(start_dir).is_dir()) else self.last_browse_dir
        lbl, pat = self.filter_spec()
        chosen = native_pick_files(f'Select {self.kind.get()} file(s)', base, multiple=True, filter_label=lbl, patterns=pat)
        if chosen:
            self.insert(chosen)

    def folder(self):
        p = native_pick_folder('Select Folder', self.last_browse_dir)
        if p:
            self.last_browse_dir = Path(p)
            self.insert(sorted(x for x in Path(p).rglob('*') if x.is_file()))

    def clear(self):
        self.files.clear()
        self.overrides.clear()
        self.refresh_list()
        self.status.set('Queue cleared')

    def browse(self):
        p = native_pick_folder('Select KiddOS Media Archive Folder', self.out.get())
        if p:
            self.out.set(p)
            self.refresh_archive_and_sd()

    def close(self):
        if self.running:
            self.stop.set()
            self.status.set('Cancelling — close after current job stops.')
        else:
            self.root.destroy()

    def _set_busy(self, busy):
        self.running = busy
        self.start.config(state='disabled' if busy else 'normal')
        self.cancel.config(state='normal' if busy else 'disabled')
        for b in self.controls:
            b.config(state='disabled' if busy else 'normal')

    def run_stage(self):
        kind = self.kind.get()
        if not self.files:
            messagebox.showinfo('No files', 'Add at least one file first.')
            return
        title = sanitize_name(self.title_var.get())
        if not title:
            messagebox.showinfo('Missing Title', 'Enter a title/name first.')
            return
        art_path = Path(self.art_var.get().strip()) if self.art_var.get().strip() else None
        if not art_path or not art_path.is_file():
            messagebox.showinfo('Missing Art', 'Select a Cover / Poster image so KiddOS displays the item.')
            return
        if kind in ('Game', 'Movie') and len(self.files) != 1:
            messagebox.showinfo(f'{kind} Mode', f'{kind} mode expects exactly 1 file.')
            return
        if kind in ('Movie', 'TV Season') and (not tool('ffmpeg') or not tool('ffprobe')):
            messagebox.showerror('Missing FFmpeg', 'Install FFmpeg and FFprobe first.')
            return

        season_num = self.season_var.get().strip().zfill(2) if kind == 'TV Season' else ''
        if kind == 'TV Season' and not season_num.isdigit():
            messagebox.showinfo('Invalid Season', 'Enter a numeric season number (e.g. 01).')
            return
        start_ep = 1
        if kind == 'TV Season':
            raw_ep = self.start_ep_var.get().strip()
            if not raw_ep.isdigit() or int(raw_ep) < 1:
                messagebox.showinfo('Invalid Episode', 'Enter a numeric starting episode number (e.g. 1 or 6).')
                return
            start_ep = int(raw_ep)

        platform = self.platform_var.get().strip().lower()
        archive_root = Path(self.out.get()).expanduser().resolve()
        folder_map = {'Game': 'Games', 'Movie': 'Movies', 'TV Season': 'TV Shows', 'Music Playlist': 'Music'}
        sub_dir = archive_root / folder_map[kind]
        if kind == 'Game':
            zip_name = f"{platform.upper()} - {title}.zip"
        elif kind == 'TV Season':
            end_ep = start_ep + len(self.files) - 1
            ep_tag = f"E{start_ep:02d}" if start_ep == end_ep else f"E{start_ep:02d}-E{end_ep:02d}"
            zip_name = f"{title} - Season {season_num} ({ep_tag}).zip"
        else:
            zip_name = f"{title}.zip"
        final_zip = sub_dir / zip_name
        if final_zip.exists():
            messagebox.showwarning('Already Exists', f"{final_zip} already exists. Delete or rename it first.")
            return

        self.stop.clear()
        self._set_busy(True)
        threading.Thread(
            target=self.worker_stage,
            args=(kind, title, platform, season_num, start_ep, self.story_var.get(), art_path, list(self.files), final_zip, self.mode.get(), dict(self.overrides)),
            daemon=True,
        ).start()

    def worker_stage(self, kind, title, platform, season_num, start_ep, is_story, art_path, files, final_zip, mode, overrides):
        flags = subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0
        stage_dir = Path(tempfile.mkdtemp(prefix='kiddos-pack-'))
        try:
            if kind == 'Game':
                rel_dir = Path(platform)
                poster_rel = rel_dir / f"{title}.jpg"
            elif kind == 'Movie':
                rel_dir = Path('movies')
                poster_rel = rel_dir / f"{title}.jpg"
            elif kind == 'TV Season':
                show_rel = Path('tvshows') / title
                rel_dir = show_rel / f"Season {season_num}"
                poster_rel = show_rel / 'poster.jpg'
            else:
                rel_dir = Path('music') / title
                poster_rel = rel_dir / 'cover.jpg'

            (stage_dir / rel_dir).mkdir(parents=True, exist_ok=True)
            self.events.put(('progress', 2, 'Resizing cover/poster artwork…'))
            prepare_poster(art_path, stage_dir / poster_rel)

            if kind == 'Game':
                rom_src = files[0]
                shutil.copy2(rom_src, stage_dir / rel_dir / f"{title}{rom_src.suffix.lower()}")
                self.events.put(('progress', 65, f'Staged ROM {rom_src.name}…'))
            elif kind == 'Music Playlist':
                if is_story:
                    (stage_dir / rel_dir / 'playlist.conf').write_text('playback_mode=story\n', encoding='utf-8')
                total = len(files)
                for idx, trk in enumerate(files, 1):
                    if self.stop.is_set():
                        break
                    trk_stem = sanitize_name(trk.stem)
                    if not re.match(r'^\d{2,3}\s*[-._]', trk_stem):
                        trk_stem = f"{idx:02d} - {trk_stem}"
                    shutil.copy2(trk, stage_dir / rel_dir / f"{trk_stem}{trk.suffix.lower()}")
                    self.events.put(('progress', 5 + (idx / total) * 85, f'Copied track {idx}/{total}: {trk.name}'))
            else:
                ff, fp = tool('ffmpeg'), tool('ffprobe')
                total = len(files)
                for idx, src in enumerate(files, 1):
                    if self.stop.is_set():
                        break
                    info = probe(fp, src)
                    duration = float(info.get('format', {}).get('duration') or 0)
                    tracks = audio_tracks(info)
                    chosen = None
                    if src in overrides:
                        chosen = next((t for t in tracks if t['index'] == overrides[src]), None)
                        if chosen is None:
                            raise RuntimeError('Selected audio track no longer exists')
                    elif tracks:
                        chosen = tracks[0] if mode == 'First audio track' else english_track(tracks)
                        if chosen is None:
                            if len(tracks) == 1 and tracks[0].get('tags', {}).get('language', 'und').lower() in ('', 'und'):
                                chosen = tracks[0]
                            else:
                                raise RuntimeError(f'No clear English track in {src.name}; use Choose Video Audio Track')
                    audio_index = chosen['index'] if chosen else None

                    if kind == 'Movie':
                        out_mp4 = stage_dir / rel_dir / f"{title}.mp4"
                    else:
                        ep_stem = sanitize_name(src.stem)
                        ep_num = start_ep + idx - 1
                        if not re.search(r'S\d{2}E\d{2}', ep_stem, re.I):
                            ep_stem = f"{title} - S{season_num}E{ep_num:02d} - {ep_stem}"
                        out_mp4 = stage_dir / rel_dir / f"{ep_stem}.mp4"

                    proc = subprocess.Popen(
                        ffmpeg_command(ff, src, out_mp4, audio_index),
                        stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, creationflags=flags,
                    )
                    def reader():
                        for line in proc.stdout:
                            if line.startswith('out_time_us='):
                                try:
                                    file_pct = min(1.0, int(line.split('=')[1]) / 1e6 / max(duration, 0.001))
                                    overall = ((idx - 1) + file_pct) / total * 92.0
                                    self.events.put(('progress', overall, f'Encoding {idx}/{total}: {src.name}'))
                                except ValueError:
                                    pass
                    t = threading.Thread(target=reader)
                    t.start()
                    while proc.poll() is None:
                        if self.stop.wait(.15):
                            proc.terminate()
                            try:
                                proc.wait(timeout=3)
                            except subprocess.TimeoutExpired:
                                proc.kill()
                                proc.wait()
                            break
                    t.join()
                    if self.stop.is_set():
                        break
                    if proc.returncode != 0 or not out_mp4.exists():
                        err = (proc.stderr.read() if proc.stderr else '').strip()
                        raise RuntimeError(f'FFmpeg failed on {src.name}: {err[-300:]}')

            if self.stop.is_set():
                self.events.put(('done', False, 'Cancelled.'))
                return

            self.events.put(('progress', 95, f'Writing store-mode bundle {final_zip.name}…'))
            final_zip.parent.mkdir(parents=True, exist_ok=True)
            tmp_zip = final_zip.with_suffix('.zip.tmp')
            try:
                with zipfile.ZipFile(tmp_zip, 'w', compression=zipfile.ZIP_STORED) as zf:
                    for item in sorted(stage_dir.rglob('*')):
                        if item.is_file():
                            zf.write(item, item.relative_to(stage_dir).as_posix())
                tmp_zip.replace(final_zip)
            finally:
                tmp_zip.unlink(missing_ok=True)

            size_mib = final_zip.stat().st_size / (1024 * 1024)
            self.events.put(('done', True, f'Archived {final_zip.name} ({size_mib:.1f} MiB)'))
        except Exception as e:
            self.events.put(('done', False, str(e)))
        finally:
            shutil.rmtree(stage_dir, ignore_errors=True)

    def run_send_sd(self):
        if not self.sd_targets:
            messagebox.showinfo('No SD Card', 'Insert a handheld SD card (GAMES partition) and click Refresh.')
            return
        sel = self.bundle_list.curselection()
        if not sel:
            messagebox.showinfo('No Bundles Selected', 'Select one or more .zip bundles from the list first.')
            return
        target = next((t for t in self.sd_targets if t['desc'] == self.sd_var.get()), self.sd_targets[0])
        chosen_zips = [self.archive_bundles[i] for i in sel]

        self.stop.clear()
        self._set_busy(True)
        threading.Thread(
            target=self.worker_send_sd,
            args=(target, chosen_zips, self.eject_var.get()),
            daemon=True,
        ).start()

    def worker_send_sd(self, target, zips, auto_unmount):
        mounted_by_us = None
        try:
            mp = target['mountpoint']
            dev = target['path']
            if not mp:
                self.events.put(('progress', 2, f'Mounting {dev}…'))
                udisks = tool('udisksctl')
                if udisks:
                    res = subprocess.run([udisks, 'mount', '-b', dev, '--no-user-interaction'], capture_output=True, text=True)
                    if res.returncode == 0:
                        m = re.search(r'at\s+(/\S+)', res.stdout)
                        if m:
                            mp = m.group(1).rstrip('.')
                            mounted_by_us = ('udisksctl', dev)
                if not mp:
                    tmp_mp = Path('/tmp/kiddos-games-send')
                    subprocess.run(['pkexec', 'sh', '-c', f'mkdir -p "{tmp_mp}" && mount -o uid={os.getuid()},gid={os.getgid()} "{dev}" "{tmp_mp}"'], check=True)
                    mp = str(tmp_mp)
                    mounted_by_us = ('pkexec', str(tmp_mp))

            dest_root = Path(mp)
            needed_bytes = sum(z.stat().st_size for z in zips)
            free_bytes = shutil.disk_usage(dest_root).free
            if needed_bytes > free_bytes:
                raise RuntimeError(f'Not enough free space on SD card ({free_bytes / (1024**3):.2f} GiB free, {needed_bytes / (1024**3):.2f} GiB needed).')

            total = len(zips)
            for idx, zp in enumerate(zips, 1):
                if self.stop.is_set():
                    break
                self.events.put(('progress', 5 + ((idx - 1) / total) * 85, f'Extracting {idx}/{total}: {zp.name}…'))
                with zipfile.ZipFile(zp, 'r') as zf:
                    for member in zf.infolist():
                        if member.is_dir():
                            continue
                        rel = Path(member.filename)
                        if rel.is_absolute() or '..' in rel.parts:
                            raise RuntimeError(f'Unsafe path inside archive: {member.filename}')
                        out_file = dest_root / rel
                        out_file.parent.mkdir(parents=True, exist_ok=True)
                        with zf.open(member, 'r') as src_f, out_file.open('wb') as dst_f:
                            shutil.copyfileobj(src_f, dst_f)

            self.events.put(('progress', 94, 'Flushing writes to SD card (sync)…'))
            os.sync()

            if auto_unmount:
                self.events.put(('progress', 97, 'Safely unmounting SD card…'))
                if mounted_by_us and mounted_by_us[0] == 'udisksctl':
                    subprocess.run([tool('udisksctl'), 'unmount', '-b', mounted_by_us[1], '--no-user-interaction'], check=False)
                elif mounted_by_us and mounted_by_us[0] == 'pkexec':
                    subprocess.run(['pkexec', 'sh', '-c', f'umount "{mounted_by_us[1]}" && rmdir "{mounted_by_us[1]}"'], check=False)
                elif tool('udisksctl') and dev.startswith('/dev/'):
                    subprocess.run([tool('udisksctl'), 'unmount', '-b', dev, '--no-user-interaction'], check=False)

            self.events.put(('done', True, f'Sent {len(zips)} bundle(s) to SD card! Safe to remove card.'))
        except Exception as e:
            self.events.put(('done', False, str(e)))

    def poll(self):
        try:
            while True:
                ev = self.events.get_nowait()
                if ev[0] == 'progress':
                    self.progress['value'] = ev[1]
                    self.status.set(f'{ev[2]} ({ev[1]:.0f}%)')
                else:
                    _, success, msg = ev
                    self._set_busy(False)
                    self.progress['value'] = 100 if success else 0
                    self.status.set(msg)
                    if success:
                        self.refresh_archive_and_sd()
                    elif msg != 'Cancelled.':
                        messagebox.showerror('Operation failed', msg)
        except queue.Empty:
            pass
        self.root.after(100, self.poll)

if __name__ == '__main__':
    root = tk.Tk()
    App(root)
    root.mainloop()
