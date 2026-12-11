#!/usr/bin/env python3
"""Render original 720x720 bezel layouts. Requires Pillow and DejaVu Sans fonts."""
from PIL import Image, ImageDraw, ImageFont
from pathlib import Path
import json, os, argparse
P=argparse.ArgumentParser(); P.add_argument('--output',default='kiddos-bezels'); args=P.parse_args(); out=Path(args.output); out.mkdir(parents=True,exist_ok=True)
fontdir=Path(os.environ.get('BEZEL_FONT_DIR','/usr/share/fonts/truetype/dejavu'))
if not fontdir.exists(): fontdir=Path('/usr/share/fonts/TTF')
S=3; manifest={}
def make(key,opening,bg):
 global im,d
 im=Image.new('RGBA',(720*S,720*S),bg); d=ImageDraw.Draw(im); manifest[key]={'png':key+'.png','overlay':key+'.cfg','canvas':[720,720],'viewport':dict(zip(['x','y','width','height'],opening))}
def rect(x,y,w,h,c,r=0):
 box=(x*S,y*S,(x+w)*S-1,(y+h)*S-1); d.rounded_rectangle(box,radius=r*S,fill=c)
def line(coords,c,w=1): d.line([(x*S,y*S) for x,y in coords],fill=c,width=w*S)
def label(x,y,t,size,c='#eeeeee',bold=False,italic=False,anchor='ls',spacing=0):
 style='-BoldOblique' if bold and italic else '-Bold' if bold else '-Oblique' if italic else ''
 f=ImageFont.truetype(str(fontdir/f'DejaVuSans{style}.ttf'),size*S)
 if spacing:
  widths=[d.textlength(ch,font=f) for ch in t]; total=sum(widths)+spacing*S*(len(t)-1); xx=x*S-(total/2 if anchor=='ms' else total if anchor=='rs' else 0)
  for ch,w in zip(t,widths): d.text((xx,y*S),ch,font=f,fill=c,anchor='ls'); xx+=w+spacing*S
 else: d.text((x*S,y*S),t,font=f,fill=c,anchor=anchor)
def finish(key):
 v=manifest[key]['viewport']; x,y,w,h=[v[k] for k in ('x','y','width','height')]; result=im.resize((720,720),Image.Resampling.LANCZOS); result.paste((0,0,0,0),(x,y,x+w,y+h)); result.save(out/(key+'.png'))
 a=result.getchannel('A'); assert a.crop((x,y,x+w,y+h)).getextrema()==(0,0); assert a.histogram()[0]==w*h and a.histogram()[255]==720*720-w*h
 (out/(key+'.cfg')).write_text(f'overlays = 1\noverlay0_overlay = "{key}.png"\noverlay0_full_screen = true\noverlay0_descs = 0\n')
for key,bg in [('gb','#777681'),('gbc','#242428')]:
 make(key,(0,36,720,648),bg); label(18,26,'GAME BOY',25,bold=True,italic=True)
 if key=='gb':
  line([(190,12),(700,12)],'#77364f',5); line([(190,23),(700,23)],'#414c80',5); label(360,709,'DOT MATRIX DISPLAY',20,anchor='ms',spacing=5)
 else:
  for i,(ch,c) in enumerate(zip('COLOR',['#d44580','#7956bb','#77b548','#e0c43d','#459bd2'])): label(190+i*23,26,ch,24,c,True)
  line([(320,18),(700,18)],'#49494f',3); label(360,709,'COLOR DISPLAY',20,'#aaaabb',anchor='ms',spacing=5)
 finish(key)
make('gba',(0,120,720,480),'#45416d'); rect(0,95,720,530,'#252532'); line([(20,95),(700,95)],'#69658b',3); line([(20,625),(700,625)],'#69658b',3); label(24,65,'GAME BOY',34,bold=True,italic=True); label(236,65,'ADVANCE',28,'#bbb9d0',italic=True); label(360,675,'ADVANCED PORTABLE GAMING',20,'#c3c0d3',anchor='ms',spacing=4); finish('gba')
make('nes',(0,90,720,540),'#b7b5b0'); rect(570,0,110,720,'#454547'); label(24,40,'NINTENDO',29,'#ad272c',True); label(24,65,'ENTERTAINMENT SYSTEM',19,'#ad272c',True); rect(24,660,65,32,'#424244',4); d.ellipse((102*S,670*S,114*S,682*S),fill='#c62828'); label(125,683,'POWER',18,'#454545'); finish('nes')
make('snes',(0,90,720,540),'#b9b8bf'); rect(465,0,225,720,'#aaa8b1'); label(22,40,'SUPER NINTENDO',30,'#53515c',True,True); label(24,65,'ENTERTAINMENT SYSTEM',19,'#53515c',spacing=1); rect(24,651,115,46,'#746292',9); rect(152,651,115,46,'#9181b4',9)
for x in range(505,646,20): line([(x,650),(x,696)],'#8c8b95',6)
finish('snes')
make('mastersystem',(0,90,720,540),'#262629'); rect(0,0,720,15,'#ad262c'); rect(0,705,720,15,'#ad262c');
for x in range(410,621,30): line([(x,20),(x+45,85)],'#4b4b50')
label(22,48,'SEGA',28,bold=True); label(22,73,'MASTER SYSTEM',22,bold=True); label(360,677,'8 BIT VIDEO GAME SYSTEM',24,'#bbbbbb',anchor='ms',spacing=5); finish('mastersystem')
make('genesis',(0,90,720,540),'#1b1b1e'); d.arc((400*S,-65*S,790*S,200*S),180,330,fill='#39393e',width=9*S); d.arc((435*S,-35*S,790*S,200*S),180,330,fill='#39393e',width=9*S); label(22,39,'SEGA',26,bold=True); label(22,74,'GENESIS',35,bold=True,italic=True,spacing=2); label(360,686,'16-BIT',37,'#939399',True,anchor='ms',spacing=7); d.ellipse((673*S,667*S,687*S,681*S),fill='#bf2938'); finish('genesis')
for key,bg in [('ngp','#555e69'),('ngpc','#30394f')]:
 make(key,(0,18,720,684),bg); label(12,14,'NEO GEO POCKET',16,bold=True,spacing=1); label(705,14,'SNK',16,bold=True,anchor='rs');
 if key=='ngpc':
  for i,(ch,c) in enumerate(zip('COLOR',['#ee726b','#f3cb61','#75c88b','#71ade4','#c29cde'])): label(198+i*13,14,ch,16,c,True)
 label(360,716,'COLOR DISPLAY' if key=='ngpc' else 'PORTABLE ENTERTAINMENT',12,anchor='ms',spacing=5); finish(key)
make('arcade-horizontal',(0,90,720,540),'#1d2027'); rect(0,79,720,562,'#373b44'); label(360,57,'ARCADE',40,bold=True,anchor='ms',spacing=13)
for x in (20,575): line([(x,37),(x+125,37)],'#54c6da',5); line([(x,48),(x+125,48)],'#b47bd6',5)
line([(20,657),(700,657)],'#54c6da',3); label(360,690,'CLASSIC ARCADE SYSTEM',21,'#bcbec8',anchor='ms',spacing=6); finish('arcade-horizontal')
make('arcade-vertical',(90,0,540,720),'#1d2027'); rect(79,0,562,720,'#373b44');
for x in (18,30,690,702): line([(x,20),(x,700)],'#54c6da' if x<90 else '#b47bd6',4)
def vertical(x,t,size,rotation):
 layer=Image.new('RGBA',(720*S,50*S)); ld=ImageDraw.Draw(layer); f=ImageFont.truetype(str(fontdir/'DejaVuSans-Bold.ttf'),size*S); ld.text((360*S,25*S),t,font=f,fill='#e5e8f0',anchor='mm'); layer=layer.rotate(rotation,expand=True); im.alpha_composite(layer,(int((x-25)*S),0))
vertical(61,'A R C A D E',29,90); vertical(659,'CLASSIC ARCADE SYSTEM',22,-90); finish('arcade-vertical')
(out/'viewports.json').write_text(json.dumps(manifest,indent=2)+'\n')
print(f'Validated {len(manifest)} PNG alpha masks and viewport definitions')
