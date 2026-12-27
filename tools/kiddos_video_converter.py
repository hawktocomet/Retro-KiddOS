#!/usr/bin/env python3
import tkinter as tk
from tkinter import ttk, filedialog, messagebox
from pathlib import Path
import subprocess, shutil, threading, queue, json, os

EXT = {'.mp4', '.mkv', '.avi', '.mov', '.webm', '.m4v', '.mpg', '.mpeg', '.ts', '.wmv'}
BASE = Path(__file__).resolve().parent

def tool(name):
    for p in (BASE / (name + '.exe'), BASE / name):
        if p.is_file():
            return str(p)
    return shutil.which(name)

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

def command(ffmpeg, src, dst, audio_index=None):
    # Fit within 640x480 without stretching or upscaling (640x360 for 16:9, 640x480 for 4:3)
    # and preserve source frame rate (e.g. 23.976 / 24 / 25 / 29.97 / 30 fps) without 3:2 judder.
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

class App:
    def __init__(self, root):
        self.root = root
        self.files = []
        self.overrides = {}
        self.events = queue.Queue()
        self.stop = threading.Event()
        self.running = False
        root.title('KiddOS Video Converter')
        root.geometry('900x600')
        root.minsize(560, 420)
        f = ttk.Frame(root, padding=20)
        f.pack(fill='both', expand=True)
        ttk.Label(f, text='KiddOS Video Converter', font=('TkDefaultFont', 20, 'bold')).pack(anchor='w')
        ttk.Label(f, text='Movies and TV seasons • 640×360 (16:9) / 640×480 (4:3) • H.264 / AAC • MP4').pack(anchor='w', pady=(4, 16))
        bar = ttk.Frame(f)
        bar.pack(fill='x')
        self.controls = []
        for label, fn in [('Add videos', self.add), ('Add season folder', self.folder), ('Clear', self.clear)]:
            b = ttk.Button(bar, text=label, command=fn)
            b.pack(side='left', padx=(0, 6))
            self.controls.append(b)
        self.list = tk.Listbox(f, height=10)
        self.list.pack(fill='both', expand=True, pady=10)
        audio = ttk.Frame(f)
        audio.pack(fill='x', pady=(0, 8))
        self.mode = tk.StringVar(value='Prefer English (skip ambiguous)')
        ttk.Label(audio, text='Audio:').pack(side='left')
        for label in ['Prefer English (skip ambiguous)', 'First audio track']:
            b = ttk.Radiobutton(audio, text=label, variable=self.mode, value=label)
            b.pack(side='left', padx=5)
            self.controls.append(b)
        b = ttk.Button(audio, text='Choose track…', command=self.choose_audio)
        b.pack(side='right')
        self.controls.append(b)
        self.out = tk.StringVar(value=str(Path.home() / 'KiddOS Videos'))
        ttk.Label(f, text='Output folder').pack(anchor='w')
        r = ttk.Frame(f)
        r.pack(fill='x', pady=5)
        e = ttk.Entry(r, textvariable=self.out)
        e.pack(side='left', fill='x', expand=True)
        self.controls.append(e)
        b = ttk.Button(r, text='Browse', command=self.browse)
        b.pack(side='left')
        self.controls.append(b)
        self.status = tk.StringVar(value='Add videos to begin.')
        ttk.Label(f, textvariable=self.status, wraplength=650).pack(anchor='w', pady=8)
        self.progress = ttk.Progressbar(f, maximum=100)
        self.progress.pack(fill='x')
        r = ttk.Frame(f)
        r.pack(fill='x', pady=10)
        self.start = ttk.Button(r, text='Convert all', command=self.run)
        self.start.pack(side='left')
        self.cancel = ttk.Button(r, text='Cancel', command=self.stop.set, state='disabled')
        self.cancel.pack(side='left', padx=8)
        root.protocol('WM_DELETE_WINDOW', self.close)
        root.after(100, self.poll)

    def insert(self, paths):
        for p in paths:
            p = Path(p).resolve()
            if p.suffix.lower() in EXT and p not in self.files:
                self.files.append(p)
                self.list.insert('end', str(p))
        self.status.set(f'{len(self.files)} videos queued')

    def choose_audio(self):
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
            self.list.delete(selected[0])
            self.list.insert(selected[0], str(src) + f' [audio stream {choice.get()}]')
            win.destroy()
        ttk.Button(win, text='Use selected track', command=save).pack(pady=12)

    def add(self):
        self.insert(filedialog.askopenfilenames(title='Select videos'))

    def folder(self):
        p = filedialog.askdirectory()
        if p:
            self.insert(sorted(x for x in Path(p).iterdir() if x.is_file()))

    def clear(self):
        self.files.clear()
        self.overrides.clear()
        self.list.delete(0, 'end')
        self.status.set('Queue cleared')

    def browse(self):
        p = filedialog.askdirectory()
        if p:
            self.out.set(p)

    def close(self):
        if self.running:
            self.stop.set()
            self.status.set('Cancelling — close after conversion stops.')
        else:
            self.root.destroy()

    def run(self):
        ff, fp = tool('ffmpeg'), tool('ffprobe')
        if not ff or not fp:
            messagebox.showerror('Missing FFmpeg', 'Install FFmpeg and FFprobe on PATH or place both executables beside this script.')
            return
        if not self.files or not self.out.get().strip():
            return
        out = Path(self.out.get()).expanduser().resolve()
        try:
            out.mkdir(parents=True, exist_ok=True)
        except OSError as e:
            messagebox.showerror('Output folder', str(e))
            return
        self.stop.clear()
        self.running = True
        self.start.config(state='disabled')
        self.cancel.config(state='normal')
        for b in self.controls:
            b.config(state='disabled')
        threading.Thread(
            target=self.worker,
            args=(ff, fp, list(self.files), out, self.mode.get(), dict(self.overrides)),
            daemon=True,
        ).start()

    def worker(self, ff, fp, files, out, mode, overrides):
        ok = skip = 0
        errors = []
        flags = subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0
        try:
            for i, src in enumerate(files, 1):
                if self.stop.is_set():
                    break
                dst = out / (src.stem + '.mp4')
                tmp = out / (src.stem + '.kiddos-partial.mp4')
                if dst.exists() or tmp.exists():
                    skip += 1
                    continue
                proc = None
                try:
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
                                raise RuntimeError('No clear English track; select this file and use Choose track')
                    audio_index = chosen['index'] if chosen else None
                    self.events.put(('progress', 0, f'{i}/{len(files)}: {src.name}'))
                    with open(out / 'kiddos-conversion.log', 'a', encoding='utf-8') as log:
                        log.write('\n' + str(src) + f' | audio stream {audio_index}\n')
                        log.flush()
                        proc = subprocess.Popen(
                            command(ff, src, tmp, audio_index),
                            stdout=subprocess.PIPE, stderr=log, text=True, creationflags=flags,
                        )
                        def reader():
                            for line in proc.stdout:
                                if line.startswith('out_time_us='):
                                    try:
                                        pct = min(99, 100 * int(line.split('=')[1]) / 1e6 / max(duration, 0.001))
                                        self.events.put(('progress', pct, f'{i}/{len(files)}: {src.name}'))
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
                    if proc.returncode != 0 or not tmp.exists():
                        raise RuntimeError('FFmpeg failed; see conversion log')
                    with dst.open('xb') as target:
                        try:
                            with tmp.open('rb') as source:
                                shutil.copyfileobj(source, target)
                        except Exception:
                            target.close()
                            dst.unlink(missing_ok=True)
                            raise
                    ok += 1
                except Exception as e:
                    errors.append(f'{src.name}: {e}')
                finally:
                    if proc and proc.poll() is None:
                        proc.kill()
                        proc.wait()
                    tmp.unlink(missing_ok=True)
        finally:
            self.events.put(('done', ok, skip, errors, self.stop.is_set()))

    def poll(self):
        try:
            while True:
                ev = self.events.get_nowait()
                if ev[0] == 'progress':
                    self.progress['value'] = ev[1]
                    self.status.set(f'{ev[2]} — {ev[1]:.0f}%')
                else:
                    _, ok, skip, errors, cancelled = ev
                    self.running = False
                    self.start.config(state='normal')
                    self.cancel.config(state='disabled')
                    for b in self.controls:
                        b.config(state='normal')
                    self.progress['value'] = 0 if cancelled or errors else 100
                    msg = f'{"Cancelled" if cancelled else "Finished"}: {ok} converted, {skip} skipped, {len(errors)} failed.'
                    self.status.set(msg)
                    if errors:
                        messagebox.showwarning('Conversion errors', msg + '\n\n' + '\n'.join(errors[:8]))
        except queue.Empty:
            pass
        self.root.after(100, self.poll)

if __name__ == '__main__':
    root = tk.Tk()
    App(root)
    root.mainloop()
