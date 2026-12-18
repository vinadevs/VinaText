"""build_video.py: edits the promotional videos from the recordings of record.py (ffmpeg + Pillow, no CapCut needed).

Outputs (in <root>/Exports unless noted):
  VinaText-Introduction-1080p.mp4             main video, about 2 minutes, 1920x1080 30 fps, H.264 + AAC, burned-in subtitles
  VinaText-Introduction-1080p-NoSubtitles.mp4 the same without subtitles
  VinaText-Promo-30s.mp4                      30-second 16:9 cut
  VinaText-Vertical-Promo.mp4                 1080x1920 cut for Shorts and social media (footage reframed, not cropped blindly)
  VinaText-Website-Intro.mp4 / .webm          smaller website versions (+ VinaText-English.vtt, VinaText-Poster.png)
  Subtitles/VinaText-English.srt              subtitles of the main video (also .vtt and the styled .ass used to burn them)
  Thumbnails/VinaText-Thumbnail.png           YouTube thumbnail 1280x720
  CapCutProject/                              the editable layers: footage of every scene, titles, callouts, backgrounds,
                                              intro and outro, logo, and timeline.json with the start of every layer
The audio track is silent AAC: background music is added in CapCut (see Documentation/CapCut-Editing-Guide.md).

usage: python tools/promo/build_video.py [root]      (root default D:\\VinaTextPromoVideo)
       python tools/promo/build_video.py [root] --only main|short|vertical|web|stills
"""
import os, sys, json, shutil, subprocess
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import graphics as G                                         # noqa: E402

FF = shutil.which('ffmpeg'); FP = shutil.which('ffprobe')          # without ffprobe, durations are read from ffmpeg
FPS = 30
XF = 0.5                                                     # crossfade between scenes (s)
args = [a for a in sys.argv[1:] if not a.startswith('--')]
ROOT = os.path.abspath(args[0]) if args else r'D:\VinaTextPromoVideo'
ONLY = sys.argv[sys.argv.index('--only') + 1] if '--only' in sys.argv else None
REC = os.path.join(ROOT, 'ScreenRecordings')
EXP, SUB, THUMB, CAP, BRAND = (os.path.join(ROOT, d) for d in ('Exports', 'Subtitles', 'Thumbnails', 'CapCutProject', 'Branding'))
TIMELINE = json.load(open(os.path.join(REC, 'timeline.json')))
# the measured memory of VinaText (record.py ... memory, VT_MEMORY=basic and the default set): shown in the RAM scene
MEMORY = {s: json.load(open(os.path.join(REC, 'memory-%s.json' % s))) for s in ('basic', 'all')}


def mark(clip, name, k=0):
    hits = [t for t, n in TIMELINE[clip] if n == name]
    return hits[k]


def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode: raise SystemExit('ffmpeg failed:\n' + ' '.join(cmd)[:2000] + '\n' + r.stderr[-3000:])


def duration(path):
    if FP:
        return float(subprocess.run([FP, '-v', 'error', '-show_entries', 'format=duration', '-of', 'csv=p=0', path], capture_output=True, text=True).stdout)
    import re
    err = subprocess.run([FF, '-hide_banner', '-i', path], capture_output=True, text=True).stderr
    h, m, s = re.search(r'Duration: (\d+):(\d+):([\d.]+)', err).groups()
    return int(h) * 3600 + int(m) * 60 + float(s)


# ---------------------------------------------------------------- layouts

class Wide:
    name, W, H = 'wide', 1920, 1080
    STAGE = (232, 120, 1456, 819)               # x, y, w, h of the footage (76 % of the recording: UI text stays readable)
    CROP = None
    def title(self, heading, sub):
        return G.title(self.W, self.H, heading, sub, 42, 24, 232, 16)
    def callout_xy(self, img): return (self.STAGE[0] + self.STAGE[2] - img.size[0] + 10, 26)


class Vertical:
    name, W, H = 'vertical', 1080, 1920
    STAGE = (40, 380, 1000, 1250)               # 864 x 1080 of the recording, enlarged 1.16x
    CROP = (864, 1080)
    def title(self, heading, sub):
        img = G.title(self.W, self.H, heading, sub, 54, 30, 60, 170)
        img.alpha_composite(G.logo(84), (60, 62))
        img.alpha_composite(G.text_layer(self.W, self.H, [('VinaText', G.font(40, 'bold'), (160, 104), (255, 255, 255, 255), 'lm'),
                                                          ('Free & Open Source', G.font(40, 'semibold'), (self.W // 2, 1735), (255, 255, 255, 255), 'mm'),
                                                          ('vinasofts.org', G.font(46, 'bold'), (self.W // 2, 1805), G.AMBER + (255,), 'mm')]))
        return img
    def callout_xy(self, img): return (self.W - img.size[0] - 30, 300)


# ---------------------------------------------------------------- scenes
# parts: (clip, from, to, speed); callouts: (clip, mark, text, seconds shown); zoom: (end zoom, center x, center y)
# vx: left edge of the 864-pixel-wide part of the recording shown in the vertical video (a list: one for each part)

def P(clip, a, b, s=1.0): return (clip, a, b, s)

MAIN = [
    dict(id='01-intro', gen='intro', dur=6.0, captions=['Introducing VinaText.']),
    dict(id='02-overview', parts=[P('overview', 1.0, 12.6, 1.25)], title=('All-in-One File Viewer, Editor & Explorer', 'View. Edit. Play. Explore.'),
         callouts=[(  # record.py marks a tab after its 1.2 s activation wait: the tab changed 1.2 s earlier
             'overview', 'tab station.py', 'Python', 1.3, -1.2), ('overview', 'tab config.json', 'JSON', 1.2, -1.2), ('overview', 'tab README.md', 'Markdown', 1.2, -1.2),
                   ('overview', 'tab manual.pdf', 'PDF', 1.5, -1.2), ('overview', 'tab sunset.png', 'Images', 1.5, -1.2), ('overview', 'tab main.cpp', 'C++', 1.2, -1.2)],
         zoom=(1.03, .5, .5), vx=230,
         captions=['Meet VinaText, a free and open-source application', 'that brings your everyday files together', 'in one powerful Windows workspace.']),
    dict(id='03-code', parts=[P('code', 1.0, 19.3, 1.35)], title=('Powerful Text & Code Editing', 'Syntax Highlighting  ·  Search in Files  ·  Smart Navigation'),
         callouts=[('code', 'scroll down', 'Minimap', 2.0), ('code', 'fold all', 'Code folding', 2.0), ('code', 'type', 'Editing', 1.6),
                   ('code', 'search all', 'Search in files', 2.6)],
         vx=240,
         captions=['Edit text and source code with powerful editing tools,', 'syntax highlighting, fast search', 'and intuitive document navigation.']),
    dict(id='04-compare', parts=[P('compare', 1.0, 13.8, 1.25)], title=('Compare Files with Confidence', 'Git-Style Read-Only Diff Viewer'),
         callouts=[('compare', 'next difference', 'Next difference', 1.2), ('compare', 'unified', 'Unified view', 2.0), ('compare', 'side by side', 'Side by side', 1.8)],
         zoom=(1.04, .5, .45), vx=480,
         captions=['Compare text files side by side and instantly identify', 'additions, deletions and modifications', 'with a dedicated read-only difference viewer.']),
    dict(id='05-markdown', parts=[P('markdown', 1.0, 11.2, 1.0)], title=('Bring Your Documentation to Life', 'Markdown Preview'),
         callouts=[('markdown', 'start', 'Markdown source', 2.5), ('markdown', 'open preview', 'Rendered preview', 3.0)],
         zoom=(1.05, .55, .35), vx=420,
         captions=['Turn Markdown documents into clean, readable previews,', 'making technical documentation and everyday notes', 'easier to explore.']),
    dict(id='06-pdf', parts=[P('pdf', 1.0, 16.3, 1.45)], title=('Read PDF Documents', 'Simple. Clear. Convenient.'),
         callouts=[('pdf', 'next page', 'Page navigation', 1.6), ('pdf', 'fit width', 'Zoom and fit', 1.8), ('pdf', 'find', 'Text search', 2.4)],
         vx=500,
         captions=['Open PDF documents, navigate pages', 'and find the information you need', 'without leaving your workspace.']),
    dict(id='07-image', parts=[P('image', 1.0, 18.9, 1.5)], title=('View & Edit Images', 'Zoom  ·  Rotate  ·  Crop  ·  Adjust  ·  Resize'),
         callouts=[('image', 'rotate right', 'Rotate', 1.4), ('image', 'crop', 'Crop', 1.6), ('image', 'adjust', 'Adjust colors', 1.7), ('image', 'resize', 'Resize', 2.2)],
         vx=420,
         captions=['Explore your images and perform everyday', 'image editing tasks directly within VinaText.']),
    dict(id='08-media', parts=[P('media', 1.0, 11.7, 1.0)], title=('Enjoy Your Multimedia Files', 'Audio & Video Playback'),
         callouts=[('media', 'play audio', 'Audio player', 3.0), ('media', 'play video', 'Video player', 3.5)],
         zoom=(1.04, .45, .45), vx=420,
         captions=['Listen to audio and watch videos using integrated media viewers,', 'all within the same application.']),
    dict(id='09-office', parts=[P('office', 1.0, mark('office', 'end') - 0.3, 1.3)],
         title=('Read Office Documents', 'Word  ·  Excel  ·  PowerPoint  ·  Read-only'),
         callouts=[('office', 'open word', 'Word document', 2.2), ('office', 'select', 'Excel sheets', 1.6), ('office', 'summary sheet', 'Formulas as saved', 1.8),
                   ('office', 'open powerpoint', 'PowerPoint slides', 2.4)],
         vx=430,
         captions=['Read Word, Excel and PowerPoint files in a tab,', 'search them and copy from them,', 'and nothing in the file is ever changed.']),
    dict(id='10-archive', parts=[P('archive', 1.0, mark('archive', 'end') - 0.3, 1.3)],
         title=('Look Inside Archives', 'ZIP  ·  RAR  ·  7z  ·  No extracting'),
         callouts=[('archive', 'folder', 'Folder tree', 1.8), ('archive', 'preview text', 'Text preview', 2.0), ('archive', 'preview picture', 'Picture preview', 2.0),
                   ('archive', 'open inside', 'Opened without extracting', 2.6)],
         vx=430,
         captions=['Look inside ZIP, RAR and 7z archives', 'with a folder tree and a preview,', 'and open the files inside without extracting them.']),
    dict(id='10b-prompt', parts=[P('prompt', mark('prompt', 'library') - 0.4, mark('prompt', 'end') - 0.3, 1.55)],
         title=('AI Prompt Studio', '240 templates  ·  Your files as context  ·  Works offline'),
         callouts=[('prompt', 'category', '240 templates', 2.4), ('prompt', 'fill in', 'Fill in a form', 1.8), ('prompt', 'add file', 'Files as context', 2.0),
                   ('prompt', 'json', 'Markdown, JSON or text', 2.4)],
         vx=660,
         captions=['Write better prompts with AI Prompt Studio.', 'Choose a template, fill in a form and add your files', 'to write one complete prompt for any AI model.',
                   'It works offline: VinaText uploads nothing.']),
    dict(id='11-explorer-terminal', parts=[P('explorer', 1.0, 9.4, 1.5), P('explorer', 12.1, 27.0, 1.6)],
         title=('Explore Files. Work Smarter.', 'Integrated File Explorer & Terminal'),
         callouts=[('explorer', 'locate main.cpp', 'File Explorer', 2.0), ('explorer', 'terminal 1', 'Terminal tab', 2.2), ('explorer', 'terminal 2', 'A second terminal tab', 2.2)],
         zoom=(1.03, .3, .4), vx=40,
         captions=['Navigate your folders, manage files', 'and work with command-line tools', 'through an integrated file explorer and terminal.']),
    dict(id='12-themes-settings', parts=[P('theme-tokyo-night', 1.2, 3.0), P('theme-solarized-light', 1.2, 3.0), P('theme-nord', 1.2, 3.0),
                                         P('theme-vinatext-light', 1.2, 3.0), P('settings', 1.0, mark('settings', 'end') - 0.3, 1.25)],
         title=('Make It Your Own', 'Themes. Settings. Your Workspace.'),
         callouts=[('theme-tokyo-night', 'start', 'Tokyo Night', 1.7, .25), ('theme-solarized-light', 'start', 'Solarized Light', 1.7, .25), ('theme-nord', 'start', 'Nord', 1.7, .25),
                   ('theme-vinatext-light', 'start', 'VinaText Light', 1.7, .25), ('settings', 'start', 'Settings Center', 3.0)],
         vx=380,
         captions=['Personalize your workspace with application-wide themes,', 'flexible settings and a consistent document-based experience.']),
    dict(id='12b-languages', parts=[P('languages', 1.0, mark('languages', 'end') - 0.3, 1.45)],
         title=('In Your Language', 'Nine display languages  ·  Switch at once, no restart'),
         callouts=[('languages', 'language vi-VN', 'Vietnamese', 1.4), ('languages', 'language ja-JP', 'Japanese', 1.4),
                   ('languages', 'language de-DE', 'German', 1.4), ('languages', 'language es-ES', 'Spanish', 1.4)],
         vx=420,
         captions=['Use VinaText in nine languages,', 'and switch between them at once, without a restart.']),
    dict(id='13-lightweight', gen='light', dur=13.5,
         captions=['In the age of AI, you no longer need a heavy IDE', 'or tool that takes 1 to 2 GB of RAM.',
                   'VinaText is a lightweight workspace for everyday work', 'that uses very little memory,', 'so you can spend your RAM on your AI agents.']),
    dict(id='14-closing', gen='outro', dur=13.0, montage=True,
         captions=["Whether you're working, learning, creating", 'or simply exploring your files,', 'VinaText brings everything together.',
                   'Download VinaText for free at vinasofts.org.']),
]

SHORT = [
    dict(id='s01-intro', gen='intro', dur=2.8, fast=True),
    dict(id='s02-overview', parts=[P('overview', 1.0, 6.2, 2.0)], title=('All-in-One File Viewer, Editor & Explorer', 'View. Edit. Play. Explore.')),
    dict(id='s03-code', parts=[P('code', 1.0, 6.0, 2.0)], title=('Powerful Text & Code Editing', 'Syntax Highlighting  ·  Minimap  ·  Code Folding')),
    dict(id='s04-compare', parts=[P('compare', 1.5, 8.5, 2.0)], title=('Compare Files with Confidence', 'Read-Only Diff Viewer')),
    dict(id='s05-markdown', parts=[P('markdown', 4.4, 9.4, 1.6)], title=('Markdown Preview', 'Bring Your Documentation to Life')),
    dict(id='s06-office', parts=[P('office', mark('office', 'open excel') + 0.6, mark('office', 'open excel') + 5.6, 2.0)], title=('Read Office Documents', 'Word · Excel · PowerPoint')),
    dict(id='s07-archive', parts=[P('archive', mark('archive', 'folder') - 0.2, mark('archive', 'preview text') + 2.6, 2.0)], title=('Look Inside Archives', 'ZIP · RAR · 7z')),
    dict(id='s08-prompt', parts=[P('prompt', mark('prompt', 'fill in') + 1.4, mark('prompt', 'json') + 1.6, 3.0)], title=('AI Prompt Studio', '240 templates · Works offline')),
    dict(id='s08b-languages', parts=[P('languages', mark('languages', 'language vi-VN') - 0.7, mark('languages', 'language de-DE') + 1.4, 2.6)], title=('In Your Language', 'Nine display languages')),
    dict(id='s09-lightweight', gen='light', dur=4.6, fast=True),
    dict(id='s10-closing', gen='outro', dur=4.8, montage=False),
]

VERTICAL = [
    dict(id='v01-intro', gen='intro', dur=3.2, fast=True),
    dict(id='v02-overview', parts=[P('overview', 1.0, 10.0, 1.8)], title=('One Application.', 'All your files in one workspace'), vx=230),
    dict(id='v03-code', parts=[P('code', 1.0, 10.0, 1.8)], title=('Text & Code Editing', 'Syntax highlighting · Minimap · Folding'), vx=240),
    dict(id='v04-compare', parts=[P('compare', 6.8, 12.0, 1.3)], title=('Compare Files', 'Read-only diff viewer'), vx=310),
    dict(id='v05-markdown', parts=[P('markdown', 4.4, 9.8, 1.35)], title=('Markdown Preview', 'Readable documentation'), vx=330),
    dict(id='v06-pdf', parts=[P('pdf', 9.6, 14.6, 1.25)], title=('Read PDFs', 'Navigate, zoom and search'), vx=840),
    dict(id='v07-image', parts=[P('image', mark('image', 'crop') + 0.3, mark('image', 'cancel') - 0.1, 1.5), P('image', mark('image', 'adjust') + 0.3, mark('image', 'cancel', 1) - 0.1, 1.5)],
         title=('View & Edit Images', 'Crop · Adjust colors'), vx=[580, 1040]),
    dict(id='v08-media', parts=[P('media', 5.7, 11.0, 1.3)], title=('Audio & Video', 'Built-in playback'), vx=420),
    dict(id='v08b-office', parts=[P('office', mark('office', 'open excel') - 1.2, mark('office', 'next slide') - 1.2, 1.8), P('office', mark('office', 'next slide') - 1.2, mark('office', 'end') - 0.3, 1.8)],
         title=('Office Documents', 'Word · Excel · PowerPoint'), vx=[330, 650]),
    dict(id='v08c-archive', parts=[P('archive', mark('archive', 'folder') - 0.2, mark('archive', 'preview text') + 0.2, 1.9),
                                   P('archive', mark('archive', 'preview text') + 0.2, mark('archive', 'preview text') + 2.4, 1.5),
                                   P('archive', mark('archive', 'preview picture') + 0.2, mark('archive', 'preview picture') + 2.4, 1.5),
                                   P('archive', mark('archive', 'open inside') - 0.2, mark('archive', 'end') - 0.3, 1.9)],
         title=('Inside Archives', 'ZIP · RAR · 7z · No extracting'), vx=[310, 1040, 1040, 310]),
    dict(id='v08d-prompt', parts=[P('prompt', mark('prompt', 'fill in') + 0.6, mark('prompt', 'json') + 1.8, 2.0)], title=('AI Prompt Studio', '240 templates · Works offline'), vx=660),
    dict(id='v09-terminal', parts=[P('explorer', 12.0, 19.0, 1.7)], title=('Explorer & Terminal', 'Terminal tabs in the workspace'), vx=40),
    dict(id='v10-themes', parts=[P('theme-tokyo-night', 1.2, 2.6), P('theme-solarized-light', 1.2, 2.6), P('theme-nord', 1.2, 2.6)],
         title=('Make It Your Own', 'Application-wide themes'), vx=40),
    dict(id='v10a-languages', parts=[P('languages', mark('languages', 'language vi-VN') - 0.7, mark('languages', 'end') - 0.3, 2.4)], title=('In Your Language', 'Nine display languages'), vx=420),
    dict(id='v10b-lightweight', gen='light', dur=6.0, fast=True),
    dict(id='v11-closing', gen='outro', dur=5.0, montage=False),
]


# ---------------------------------------------------------------- generated scenes (intro, outro)

def pipe_frames(path, w, h, n, frame):
    p = subprocess.Popen([FF, '-y', '-loglevel', 'error', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-s', '%dx%d' % (w, h), '-r', str(FPS), '-i', '-',
                          '-c:v', 'libx264', '-crf', '14', '-preset', 'medium', '-pix_fmt', 'yuv420p', path], stdin=subprocess.PIPE)
    for i in range(n): p.stdin.write(frame(i / FPS).convert('RGB').tobytes())
    p.stdin.close(); p.wait()


def layer_at(base, img, xy, alpha):
    if alpha <= 0: return
    if alpha < 1:
        img = img.copy(); a = img.getchannel('A').point(lambda v: int(v * alpha)); img.putalpha(a)
    base.alpha_composite(img, (int(xy[0]), int(xy[1])))


def intro(path, lay, dur, fast=False):
    W, H = lay.W, lay.H
    k = 0.6 if fast else 1.0
    bg = G.background(W, H, 0).convert('RGBA')
    L = 300 if lay.name == 'vertical' else 250
    logo = G.logo(L)
    big = G.font(120 if lay.name == 'wide' else 110, 'bold')
    cy = H // 2 - (150 if lay.name == 'wide' else 260)
    name = G.text_layer(W, 200, [('VinaText', big, (W // 2, 100), (255, 255, 255, 255), 'mm')])
    slogan_lines = ['One Application. All Your Files.'] if lay.name == 'wide' else ['One Application.', 'All Your Files.']
    slogan = G.text_layer(W, 240, [(s, G.font(54, 'light'), (W // 2, 60 + 70 * i), (255, 255, 255, 255), 'mm') for i, s in enumerate(slogan_lines)])
    tag_text = 'All-in-One File Viewer, Editor & Explorer for Windows' if lay.name == 'wide' else 'File Viewer, Editor & Explorer'
    tag = G.text_layer(W, 80, [(tag_text, G.font(32, 'semibold'), (W // 2, 40), G.LAVENDER + (255,), 'mm')])
    def frame(t):
        f = bg.copy()
        a = G.ease(t / (0.9 * k)); s = 0.86 + 0.14 * a
        lg = logo.resize((int(L * s), int(L * s)))
        layer_at(f, lg, (W / 2 - lg.size[0] / 2, cy - lg.size[1] / 2), a)
        a2 = G.ease((t - 0.8 * k) / (0.6 * k)); layer_at(f, name, (0, cy + L / 2 + 10 + 30 * (1 - a2)), a2)
        a3 = G.ease((t - 1.5 * k) / (0.6 * k)); layer_at(f, slogan, (0, cy + L / 2 + 190 + 20 * (1 - a3)), a3)
        a4 = G.ease((t - 2.2 * k) / (0.6 * k)); layer_at(f, tag, (0, cy + L / 2 + 190 + 70 * len(slogan_lines) + 50), a4)
        return f
    pipe_frames(path, W, H, int(dur * FPS), frame)


def light(path, lay, dur, fast=False):
    """the RAM scene: heavy IDEs and tools (1 to 2 GB, the claim of the brief) next to VinaText as measured by record.py"""
    W, H = lay.W, lay.H
    vert = lay.name == 'vertical'
    k = 0.6 if fast else 1.0
    basic, full = MEMORY['basic'], MEMORY['all']
    mb = basic['total_working_set_mb']
    files = len([t for t in basic['tabs'] if t])
    bg = G.background(W, H, 1).convert('RGBA')
    x0, x1 = (120, W - 120) if vert else (330, W - 330)
    gb = (x1 - x0) / 2.0                                  # the bar scale: 2 GB = the full width
    y = 300 if vert else 175
    head = G.text_layer(W, 320, [(s, G.font(72 if vert else 70, 'bold'), (W // 2, 60 + 88 * i), (255, 255, 255, 255), 'mm')
                                 for i, s in enumerate(['Save Your RAM', 'for AI Agents'] if vert else ['Save Your RAM for AI Agents'])])
    subl = G.text_layer(W, 80, [('A lightweight workspace for the AI era', G.font(36 if vert else 34, 'semibold'), (W // 2, 40), G.LAVENDER + (255,), 'mm')])
    rows = [('Heavy IDEs and tools', '1 to 2 GB of RAM', (110, 96, 150), 2 * gb, 1 * gb),
            ('VinaText, %d everyday files open' % files, 'about %d MB' % (round(mb / 10.0) * 10), G.AMBER, mb / 1024.0 * gb, 0)]
    labels = [G.text_layer(W, 70, [(a, G.font(36 if vert else 34, 'semibold'), (x0, 35), (255, 255, 255, 255), 'lm'),
                                   (b, G.font(36 if vert else 34, 'bold'), (x1, 35), (c if i else (205, 196, 240)) + (255,), 'rm')])
              for i, (a, b, c, *_ ) in enumerate(rows)]
    tag = G.text_layer(W, 200, [(s, G.font(54 if vert else 52, 'bold'), (W // 2, 50 + 70 * i), (G.AMBER if i == len(lines) - 1 else (255, 255, 255)) + (255,), 'mm')
                                for lines in [['More free memory', 'for your AI agents'] if vert else ['More free memory for your AI agents']] for i, s in enumerate(lines)])
    note_lines = ['Measured: VinaText 2.1 on Windows 11 x64, VinaText and its helper processes (working set).',
                  'Everyday files: code, text, Markdown, JSON, a PDF and a picture.',
                  'With Word, Excel, PowerPoint and ZIP files also open: about %d MB.' % (round(full['total_working_set_mb'] / 10.0) * 10)]
    if vert:
        note_lines = ['Measured: VinaText 2.1, Windows 11 x64,', 'VinaText and its helper processes.', 'Everyday files: code, text, Markdown,', 'JSON, a PDF and a picture.',
                      'With Word, Excel, PowerPoint and ZIP', 'files also open: about %d MB.' % (round(full['total_working_set_mb'] / 10.0) * 10)]
    note = G.text_layer(W, 260, [(s, G.font(26, 'regular'), (W // 2, 20 + 36 * i), (190, 184, 225, 255), 'mm') for i, s in enumerate(note_lines)])
    bar_y = [y + (360 if vert else 230), y + (560 if vert else 400)]
    def frame(t):
        f = bg.copy()
        a = G.ease(t / (0.6 * k)); layer_at(f, head, (0, y - 60 + 20 * (1 - a)), a)
        a = G.ease((t - 0.4 * k) / (0.6 * k)); layer_at(f, subl, (0, y + (130 if vert else 50)), a)
        d = ImageDraw.Draw(f)
        for i, ((name, value, color, length, start), lab, by) in enumerate(zip(rows, labels, bar_y)):
            a = G.ease((t - (1.0 + 1.6 * i) * k) / (0.5 * k))
            layer_at(f, lab, (0, by - 80), a)
            if a <= 0: continue
            track = Image.new('RGBA', f.size, (0, 0, 0, 0))
            ImageDraw.Draw(track).rounded_rectangle((x0, by, x1, by + 44), radius=22, fill=(255, 255, 255, int(28 * a)))
            f.alpha_composite(track)
            g = G.ease((t - (1.2 + 1.6 * i) * k) / (1.1 * k))
            if g > 0:
                w = max(44, length * g)
                if start:                                   # the 1 to 2 GB range: solid to 1 GB, lighter above it
                    d.rounded_rectangle((x0, by, x0 + max(44, min(w, start)), by + 44), radius=22, fill=color + (255,))
                    if w > start: d.rounded_rectangle((x0 + start - 22, by, x0 + w, by + 44), radius=22, fill=(150, 136, 200, 255))
                else:
                    d.rounded_rectangle((x0, by, x0 + w, by + 44), radius=22, fill=color + (255,))
        a = G.ease((t - 4.4 * k) / (0.7 * k)); layer_at(f, tag, (0, bar_y[1] + (130 if vert else 95) + 15 * (1 - a)), a)
        a = G.ease((t - 5.2 * k) / (0.7 * k)); layer_at(f, note, (0, H - (620 if vert else 285)), a)        # above the subtitles
        return f
    pipe_frames(path, W, H, int(dur * FPS), frame)


def outro(path, lay, dur, montage=True):
    W, H = lay.W, lay.H
    bg = G.background(W, H, 1).convert('RGBA')
    M = 4.2 if montage else 0.0
    tiles = []
    if montage:
        shots = [os.path.join(REC, s) for s in ('markdown-preview.png', 'compare-side-by-side.png', 'office-excel.png', 'archive-preview.png')]
        tw, th = 800, 450
        for i, s in enumerate(shots):
            im = G.rounded(Image.open(s).convert('RGB').resize((tw, th), Image.LANCZOS), 14)
            x = W // 2 - tw - 20 + (i % 2) * (tw + 40); y = H // 2 - th - 20 + (i // 2) * (th + 40)
            tiles.append((im, x, y, 0.25 * i))
    L = 200
    logo = G.logo(L)
    vert = lay.name == 'vertical'
    top = H // 2 - (330 if not vert else 520)
    line1 = G.text_layer(W, 120, [('One Application. All Your Files.' if not vert else 'One Application.', G.font(64, 'bold'), (W // 2, 60), (255, 255, 255, 255), 'mm')])
    line1b = G.text_layer(W, 120, [('All Your Files.', G.font(64, 'bold'), (W // 2, 60), (255, 255, 255, 255), 'mm')]) if vert else None
    line2 = G.text_layer(W, 80, [('Free. Open Source. Built for Everyone.' if not vert else 'Free. Open Source.', G.font(38, 'light'), (W // 2, 40), G.LAVENDER + (255,), 'mm')])
    cta = G.pill('Download VinaText', 40)
    url = G.text_layer(W, 110, [('vinasofts.org', G.font(70, 'bold'), (W // 2, 55), (255, 255, 255, 255), 'mm')])
    dev = G.text_layer(W, 60, [('Developed by VinaDevs', G.font(30, 'semibold'), (W // 2, 30), G.LAVENDER + (255,), 'mm')])
    def frame(t):
        f = bg.copy()
        if montage and t < M + 0.6:
            out = 1 - G.ease((t - (M - 0.4)) / 0.8)
            for im, x, y, d0 in tiles:
                a = G.ease((t - d0) / 0.6) * out
                s = 0.94 + 0.06 * G.ease((t - d0) / 0.6)
                ims = im.resize((int(im.size[0] * s), int(im.size[1] * s)))
                layer_at(f, ims, (x + (im.size[0] - ims.size[0]) / 2, y + (im.size[1] - ims.size[1]) / 2), a)
        t2 = t - M
        y = top
        a = G.ease(t2 / 0.8); lg = logo.resize((int(L * (0.9 + 0.1 * a)),) * 2)
        layer_at(f, lg, (W / 2 - lg.size[0] / 2, y + (L - lg.size[0]) / 2), a); y += L + 30
        a = G.ease((t2 - 0.4) / 0.6); layer_at(f, line1, (0, y + 20 * (1 - a)), a); y += 100
        if line1b is not None: layer_at(f, line1b, (0, y + 20 * (1 - a)), a); y += 100
        a = G.ease((t2 - 0.9) / 0.6); layer_at(f, line2, (0, y + 15 * (1 - a)), a); y += 110
        a = G.ease((t2 - 1.4) / 0.6); layer_at(f, cta, (W / 2 - cta.size[0] / 2, y), a); y += cta.size[1] + 20
        a = G.ease((t2 - 1.8) / 0.6); layer_at(f, url, (0, y), a); y += 130
        a = G.ease((t2 - 2.3) / 0.6); layer_at(f, dev, (0, y), a)
        fade = min(1.0, max(0.0, (dur - t) / 0.8))
        if fade < 1: f = Image.blend(Image.new('RGBA', f.size, (0, 0, 0, 255)), f, fade)
        return f
    pipe_frames(path, W, H, int(dur * FPS), frame)


# ---------------------------------------------------------------- footage scenes

def part_offsets(seg):
    out, t = [], 0.0
    for clip, a, b, s in seg['parts']:
        out.append((clip, a, b, s, t)); t += (b - a) / s
    return out, t


def callout_times(seg):
    offs, _ = part_offsets(seg)
    res = []
    for c in seg.get('callouts', []):
        clip, name, text, hold = c[:4]
        m = mark(clip, name) + (c[4] if len(c) > 4 else 0.0)        # optional shift: the action happened before its mark
        for c, a, b, s, t0 in offs:
            if c == clip and a - 0.05 <= m <= b:
                st = t0 + (m - a) / s
                res.append((max(0.15, st), text, hold)); break
    return res


def scene(seg, lay, path, layers_dir=None):
    offs, dur = part_offsets(seg)
    W, H = lay.W, lay.H
    sx, sy, sw, sh = lay.STAGE
    tmp = os.path.join(os.path.dirname(path), '_layers'); os.makedirs(tmp, exist_ok=True)
    bgp = os.path.join(tmp, '%s-%s-background.png' % (lay.name, seg['id']))
    G.stage(G.background(W, H, sum(map(ord, seg['id'])) % 2), lay.STAGE).save(bgp)
    tp = os.path.join(tmp, '%s-%s-title.png' % (lay.name, seg['id']))
    lay.title(*seg['title']).save(tp)
    calls = []
    for i, (st, text, hold) in enumerate(callout_times(seg)):
        img = G.pill(text, 28 if lay.name == 'wide' else 32)
        cp = os.path.join(tmp, '%s-%s-callout-%d.png' % (lay.name, seg['id'], i)); img.save(cp)
        calls.append((cp, st, min(dur - 0.1, st + hold), lay.callout_xy(img), text))
    cmd = [FF, '-y', '-loglevel', 'error']
    for clip, a, b, s, t0 in offs: cmd += ['-ss', '%.3f' % a, '-t', '%.3f' % (b - a), '-i', os.path.join(REC, clip + '.mp4')]
    n = len(offs)
    cmd += ['-loop', '1', '-t', '%.3f' % dur, '-i', bgp, '-loop', '1', '-t', '%.3f' % dur, '-i', tp]
    for cp, *_ in calls: cmd += ['-loop', '1', '-t', '%.3f' % dur, '-i', cp]
    f = []
    for i, (clip, a, b, s, t0) in enumerate(offs):
        crop = ''
        if lay.CROP:
            vx = seg.get('vx', 400)
            crop = ',crop=%d:%d:%d:0' % (lay.CROP + (vx[i] if isinstance(vx, list) else vx,))
        f.append('[%d:v]setpts=(PTS-STARTPTS)/%.4f,fps=%d,format=yuv420p%s[p%d]' % (i, s, FPS, crop, i))
    f.append(''.join('[p%d]' % i for i in range(n)) + 'concat=n=%d:v=1:a=0[v0]' % n)
    chain = '[v0]'
    if lay.CROP:
        srcw, srch = lay.CROP
    else:
        srcw, srch = 1920, 1080
    z = seg.get('zoom')
    nf = int(round(dur * FPS))
    if z:
        ze, cx, cy = z
        chain += ('scale=%d:%d:flags=lanczos,zoompan=z=\'1+%.4f*on/%d\':x=\'(iw-iw/zoom)*%.3f\':y=\'(ih-ih/zoom)*%.3f\':d=1:s=%dx%d:fps=%d,'
                  % (srcw * 2, srch * 2, ze - 1, max(1, nf), cx, cy, srcw * 2, srch * 2, FPS))
    chain += 'scale=%d:%d:flags=lanczos,setsar=1[foot]' % (sw, sh)
    f.append(chain)
    f.append('[%d:v][foot]overlay=%d:%d[b0]' % (n, sx, sy))
    f.append('[%d:v]format=rgba,fade=in:st=0.15:d=0.6:alpha=1[ti]' % (n + 1))
    f.append("[b0][ti]overlay=x='-36*pow(1-min(1,max(0,(t-0.15)/0.6)),3)':y=0[b1]")
    last = 'b1'
    for i, (cp, st, en, (cx_, cy_), _t) in enumerate(calls):
        f.append('[%d:v]format=rgba,fade=in:st=%.2f:d=0.25:alpha=1,fade=out:st=%.2f:d=0.25:alpha=1[c%d]' % (n + 2 + i, st, max(st + 0.3, en - 0.25), i))
        f.append("[%s][c%d]overlay=%d:%d:enable='between(t,%.2f,%.2f)'[b%d]" % (last, i, cx_, cy_, st, en, i + 2))
        last = 'b%d' % (i + 2)
    f.append('[%s]format=yuv420p[out]' % last)
    cmd += ['-filter_complex', ';'.join(f), '-map', '[out]', '-t', '%.3f' % dur, '-r', str(FPS),
            '-c:v', 'libx264', '-crf', '14', '-preset', 'medium', '-pix_fmt', 'yuv420p', path]
    run(cmd)
    if layers_dir:                                    # the editable layers for CapCut: the footage alone, full size
        foot = os.path.join(layers_dir, 'Footage', seg['id'] + '.mp4'); os.makedirs(os.path.dirname(foot), exist_ok=True)
        c2 = [FF, '-y', '-loglevel', 'error']
        for clip, a, b, s, t0 in offs: c2 += ['-ss', '%.3f' % a, '-t', '%.3f' % (b - a), '-i', os.path.join(REC, clip + '.mp4')]
        g = ['[%d:v]setpts=(PTS-STARTPTS)/%.4f,fps=%d,format=yuv420p[p%d]' % (i, o[3], FPS, i) for i, o in enumerate(offs)]
        g.append(''.join('[p%d]' % i for i in range(n)) + 'concat=n=%d:v=1:a=0[out]' % n)
        run(c2 + ['-filter_complex', ';'.join(g), '-map', '[out]', '-c:v', 'libx264', '-crf', '14', '-preset', 'medium', '-pix_fmt', 'yuv420p', foot])
        for src, kind in ((bgp, 'Backgrounds'), (tp, 'Titles')):
            d = os.path.join(layers_dir, kind); os.makedirs(d, exist_ok=True); shutil.copy(src, os.path.join(d, os.path.basename(src)))
        for cp, st, en, xy, _t in calls:
            d = os.path.join(layers_dir, 'Callouts'); os.makedirs(d, exist_ok=True); shutil.copy(cp, os.path.join(d, os.path.basename(cp)))
    return dur, calls


def join(files, lengths, work):
    """the scenes with crossfades. Every transition and every body between two transitions is a piece of its own, and the
    pieces are put together without encoding again: one graph with all scenes open needs several GB of memory."""
    enc = ['-c:v', 'libx264', '-crf', '14', '-preset', 'medium', '-bf', '0', '-pix_fmt', 'yuv420p', '-r', str(FPS)]
    x, frames, pieces = int(round(XF * FPS)), [int(round(d * FPS)) for d in lengths], []
    def piece(cmd, graph):
        pieces.append('_piece-%02d.mp4' % len(pieces))
        run([FF, '-y', '-loglevel', 'error'] + cmd + ['-filter_complex', graph, '-map', '[o]'] + enc + [os.path.join(work, pieces[-1])])
    for i, (p, n) in enumerate(zip(files, frames)):
        last = i + 1 == len(files)
        piece(['-i', p], '[0:v]trim=start_frame=%d%s,setpts=PTS-STARTPTS[o]' % (x if i else 0, '' if last else ':end_frame=%d' % (n - x)))
        if not last:
            piece(['-i', p, '-i', files[i + 1]], '[0:v]trim=start_frame=%d:end_frame=%d,setpts=PTS-STARTPTS[a];[1:v]trim=end_frame=%d,setpts=PTS-STARTPTS[b];'
                  '[a][b]blend=all_expr=\'A*(1-(N+1)/%d)+B*(N+1)/%d\'[o]' % (n - x, n, x, x + 1, x + 1))
    names = os.path.join(work, '_pieces.txt')
    open(names, 'w').write(''.join("file '%s'\n" % p for p in pieces))
    master = os.path.join(work, '_master.mp4')
    run([FF, '-y', '-loglevel', 'error', '-f', 'concat', '-safe', '0', '-i', names, '-c', 'copy', master])
    for p in pieces: os.remove(os.path.join(work, p))
    os.remove(names)
    return master


def build(segments, lay, name, layers_dir=None):
    work = os.path.join(CAP, 'Media', 'Scenes', name); os.makedirs(work, exist_ok=True)
    files, info = [], []
    for seg in segments:
        p = os.path.join(work, seg['id'] + '.mp4')
        print('  scene', seg['id'])
        calls = []
        if seg.get('gen') == 'intro': intro(p, lay, seg['dur'], seg.get('fast', False))
        elif seg.get('gen') == 'outro': outro(p, lay, seg['dur'], seg.get('montage', True))
        elif seg.get('gen') == 'light': light(p, lay, seg['dur'], seg.get('fast', False))
        else: _, calls = scene(seg, lay, p, layers_dir)
        if layers_dir and seg.get('gen'):
            d = os.path.join(layers_dir, 'Footage'); os.makedirs(d, exist_ok=True); shutil.copy(p, os.path.join(d, seg['id'] + '.mp4'))
        files.append(p); info.append((seg, duration(p), calls))
    # crossfades
    starts, t = [], 0.0
    for i, (seg, d, _) in enumerate(info):
        starts.append(t); t += d - XF
    total = t + XF
    master = join(files, [d for _, d, _ in info], work)
    return master, info, starts, duration(master)


def finish(master, out, subs_ass=None, crf=18, extra=()):
    """H.264 high profile + silent AAC stereo (music is added in CapCut), fast start for the web"""
    d = duration(master)
    vf = []
    cwd = None
    if subs_ass:
        cwd = os.path.dirname(subs_ass); vf = ['-vf', "subtitles='%s'" % os.path.basename(subs_ass)]
    cmd = [FF, '-y', '-loglevel', 'error', '-i', master, '-f', 'lavfi', '-t', '%.3f' % d, '-i', 'anullsrc=channel_layout=stereo:sample_rate=48000'] + vf + \
          ['-map', '0:v', '-map', '1:a', '-c:v', 'libx264', '-profile:v', 'high', '-crf', str(crf), '-preset', 'slow', '-pix_fmt', 'yuv420p',
           '-r', str(FPS), '-c:a', 'aac', '-b:a', '128k', '-shortest', '-movflags', '+faststart'] + list(extra) + [out]
    r = subprocess.run(cmd, capture_output=True, text=True, cwd=cwd)
    if r.returncode: raise SystemExit('ffmpeg failed: ' + r.stderr[-2000:])


# ---------------------------------------------------------------- subtitles

def cues(info, starts):
    out = []
    for (seg, d, _), st in zip(info, starts):
        caps = seg.get('captions') or []
        if not caps: continue
        a, b = st + (0.45 if st else 0.6), st + d - XF - 0.25
        weights = [max(len(c), 18) for c in caps]
        t = a
        for c, w in zip(caps, weights):
            span = (b - a) * w / sum(weights)
            out.append((t, t + span - 0.12, c)); t += span
    return out


def ts(t, sep=','):
    h, r = divmod(t, 3600); m, s = divmod(r, 60)
    return '%02d:%02d:%02d%s%03d' % (h, m, int(s), sep, int(round((s - int(s)) * 1000)))


def write_subs(cs, base, lay):
    srt = '\n'.join('%d\n%s --> %s\n%s\n' % (i + 1, ts(a), ts(b), c) for i, (a, b, c) in enumerate(cs))
    open(base + '.srt', 'w', encoding='utf-8').write(srt)
    vtt = 'WEBVTT\n\n' + '\n'.join('%s --> %s\n%s\n' % (ts(a, '.'), ts(b, '.'), c) for a, b, c in cs)
    open(base + '.vtt', 'w', encoding='utf-8').write(vtt)
    def ats(t):
        h, r = divmod(t, 3600); m, s = divmod(r, 60); return '%d:%02d:%05.2f' % (h, m, s)
    margin = (lay.H - (lay.STAGE[1] + lay.STAGE[3])) // 2 - 26
    ass = ['[Script Info]', 'ScriptType: v4.00+', 'PlayResX: %d' % lay.W, 'PlayResY: %d' % lay.H, 'WrapStyle: 0', '',
           '[V4+ Styles]',
           'Format: Name, Fontname, Fontsize, PrimaryColour, SecondaryColour, OutlineColour, BackColour, Bold, Italic, Underline, StrikeOut, '
           'ScaleX, ScaleY, Spacing, Angle, BorderStyle, Outline, Shadow, Alignment, MarginL, MarginR, MarginV, Encoding',
           'Style: Default,Segoe UI Semibold,40,&H00FFFFFF,&H00FFFFFF,&H50140F1C,&H00000000,0,0,0,0,100,100,0,0,3,14,0,2,80,80,%d,1' % max(20, margin),
           '', '[Events]', 'Format: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text']
    ass += ['Dialogue: 0,%s,%s,Default,,0,0,0,,%s' % (ats(a), ats(b), c) for a, b, c in cs]
    open(base + '.ass', 'w', encoding='utf-8-sig').write('\n'.join(ass) + '\n')


# ---------------------------------------------------------------- stills

def thumbnail(path, w=1280, h=720):
    bg = G.background(w, h, 0).convert('RGBA')
    shot = Image.open(os.path.join(REC, 'markdown-preview.png')).convert('RGB')
    sw = 860; sh = int(sw * shot.size[1] / shot.size[0])
    s = G.rounded(shot.resize((sw, sh), Image.LANCZOS), 16)
    glow = Image.new('L', (w, h), 0); ImageDraw.Draw(glow).rounded_rectangle((560, 230, 560 + sw, 230 + sh), 24, fill=170)
    from PIL import ImageFilter
    bg = Image.composite(Image.new('RGBA', (w, h), (5, 4, 12, 255)), bg, glow.filter(ImageFilter.GaussianBlur(24)))
    bg.alpha_composite(s, (560, 215))
    scrim = Image.new('RGBA', (w, h), (0, 0, 0, 0))                  # the headline stays readable over the screenshot
    sp = scrim.load()
    for x in range(420, 900):                                          # rises before the screenshot, fades over it: no seam
        a_ = 235 * (x - 420) / 140.0 if x < 560 else 235 * max(0.0, 1 - (x - 560) / 340.0)
        for y in range(h): sp[x, y] = (22, 18, 52, int(a_ * (0.35 if x < 560 else 1.0)))
    bg.alpha_composite(scrim)
    bg.alpha_composite(G.logo(150), (60, 60))
    bg.alpha_composite(G.text_layer(w, h, [('VinaText', G.font(64, 'bold'), (230, 135), (255, 255, 255, 255), 'lm'),
                                           ('One App.', G.font(92, 'bold'), (60, 330), (255, 255, 255, 255), 'lm'),
                                           ('All Your Files.', G.font(92, 'bold'), (60, 440), G.AMBER + (255,), 'lm')]))
    p = G.pill('Free Windows Software', 34)
    bg.alpha_composite(p, (50, 545))
    bg.convert('RGB').save(path)


def poster(path, lay=Wide()):
    """the website poster: the first look of the video (logo, slogan) over a dimmed workspace"""
    W, H = lay.W, lay.H
    bg = G.background(W, H, 0).convert('RGBA')
    shot = Image.open(os.path.join(REC, 'overview.png')).convert('RGBA').resize((1456, 819), Image.LANCZOS)
    shot.putalpha(70)
    bg.alpha_composite(shot, (232, 160))
    bg.alpha_composite(G.logo(220), (W // 2 - 110, 250))
    bg.alpha_composite(G.text_layer(W, H, [('VinaText', G.font(110, 'bold'), (W // 2, 560), (255, 255, 255, 255), 'mm'),
                                         ('One Application. All Your Files.', G.font(54, 'light'), (W // 2, 680), (255, 255, 255, 255), 'mm'),
                                         ('Free. Open Source. Built for Everyone.', G.font(34, 'semibold'), (W // 2, 760), G.LAVENDER + (255,), 'mm')]))
    bg.convert('RGB').save(path)


# ---------------------------------------------------------------- main

def main():
    if not FF: raise SystemExit('ffmpeg is needed (winget install Gyan.FFmpeg)')
    for d in (EXP, SUB, THUMB, CAP, BRAND): os.makedirs(d, exist_ok=True)
    for s in (128, 256, 512, 1024): G.logo(s).save(os.path.join(BRAND, 'VinaText-Logo-%d.png' % s))
    report = {}
    if ONLY in (None, 'main', 'web'):
        print('== main video')
        master, info, starts, total = build(MAIN, Wide(), 'main', os.path.join(CAP, 'Layers'))
        cs = cues(info, starts)
        base = os.path.join(SUB, 'VinaText-English')
        write_subs(cs, base, Wide())
        finish(master, os.path.join(EXP, 'VinaText-Introduction-1080p.mp4'), base + '.ass')
        finish(master, os.path.join(EXP, 'VinaText-Introduction-1080p-NoSubtitles.mp4'))
        shutil.copy(base + '.srt', os.path.join(EXP, 'VinaText-English.srt'))
        tl = [dict(scene=s['id'], start=round(st, 3), duration=round(d, 3), title=s.get('title'),
                   callouts=[dict(text=c[4], file=os.path.basename(c[0]), x=c[3][0], y=c[3][1], start=round(st + c[1], 2), end=round(st + c[2], 2)) for c in calls])
              for (s, d, calls), st in zip(info, starts)]
        json.dump(dict(fps=FPS, crossfade=XF, total=round(total, 3), scenes=tl, subtitles=[dict(start=round(a, 2), end=round(b, 2), text=c) for a, b, c in cs]),
                  open(os.path.join(CAP, 'timeline.json'), 'w'), indent=1)
        report['main'] = total
        if ONLY in (None, 'web'):
            print('== website version')
            web = os.path.join(EXP, 'VinaText-Website-Intro')
            finish(master, web + '.mp4', None, 26, ['-maxrate', '3500k', '-bufsize', '7000k'])
            run([FF, '-y', '-loglevel', 'error', '-i', master, '-c:v', 'libvpx-vp9', '-crf', '36', '-b:v', '0', '-row-mt', '1', '-deadline', 'good',
                 '-cpu-used', '2', '-pix_fmt', 'yuv420p', '-an', web + '.webm'])
            shutil.copy(base + '.vtt', os.path.join(EXP, 'VinaText-English.vtt'))
    if ONLY in (None, 'short'):
        print('== 30-second version')
        master, info, starts, total = build(SHORT, Wide(), 'short')
        finish(master, os.path.join(EXP, 'VinaText-Promo-30s.mp4')); report['short'] = total
    if ONLY in (None, 'vertical'):
        print('== vertical version')
        master, info, starts, total = build(VERTICAL, Vertical(), 'vertical')
        finish(master, os.path.join(EXP, 'VinaText-Vertical-Promo.mp4')); report['vertical'] = total
    if ONLY in (None, 'stills', 'web'):
        thumbnail(os.path.join(THUMB, 'VinaText-Thumbnail.png'))
        shutil.copy(os.path.join(THUMB, 'VinaText-Thumbnail.png'), os.path.join(EXP, 'VinaText-Thumbnail.png'))
        poster(os.path.join(EXP, 'VinaText-Poster.png'))
    print('done', report)


if __name__ == '__main__':
    main()
