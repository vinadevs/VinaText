"""make_demo.py: the demonstration folder for the promotional video (generated content only).

It extends the screenshot demo (tools/screenshots/make_demo.py) with a Python file, a Markdown image, a larger
landscape picture, a short audio clip and a short video clip. Every file is generated here: no third-party text,
pictures, music or footage, so all of it can be published.

usage: python tools/promo/make_demo.py <folder>      e.g. D:\\VinaTextPromoVideo\\DemoFiles\\WeatherStation
"""
import os, sys, math, struct, subprocess, shutil, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'screenshots'))
import make_demo as base                                     # noqa: E402

FFMPEG = shutil.which('ffmpeg')

base.FILES['src/station.py'] = '''"""Weather station report: the daily summary of data/readings.csv."""
import csv
from dataclasses import dataclass
from statistics import mean


@dataclass
class Summary:
    minimum: float
    maximum: float
    average: float


def summarize(path: str) -> Summary:
    with open(path, newline="") as f:
        temperatures = [float(row["temperature"]) for row in csv.DictReader(f)]
    return Summary(min(temperatures), max(temperatures), round(mean(temperatures), 1))


if __name__ == "__main__":
    s = summarize("data/readings.csv")
    print(f"Today: {s.minimum} to {s.maximum} C, average {s.average} C")
'''

base.FILES['README.md'] = base.FILES['README.md'].replace(
    '## Features\n',
    '![The garden at sunset](images/sunset.png)\n\n## Features\n')


def make_wav(path, seconds=10.0, rate=44100):
    """a calm generated chime melody (sine tones with soft decay)"""
    notes = [523.25, 659.25, 783.99, 659.25, 587.33, 698.46, 880.00, 783.99]
    n = int(seconds * rate)
    beat = seconds / len(notes)
    data = bytearray()
    for i in range(n):
        t = i / rate
        k = int(t / beat) % len(notes)
        tt = t - int(t / beat) * beat
        env = math.exp(-3.0 * tt) * min(1.0, tt * 80)
        s = 0.32 * env * (math.sin(2 * math.pi * notes[k] * t) + 0.35 * math.sin(4 * math.pi * notes[k] * t))
        s += 0.08 * math.sin(2 * math.pi * 130.81 * t) * (0.6 + 0.4 * math.sin(2 * math.pi * 0.25 * t))
        fade = min(1.0, t / 0.3, (seconds - t) / 0.8)
        data += struct.pack('<h', int(max(-1, min(1, s * fade)) * 32000))
    hdr = b'RIFF' + struct.pack('<I', 36 + len(data)) + b'WAVEfmt ' + struct.pack('<IHHIIHH', 16, 1, 1, rate, rate * 2, 2, 16)
    open(path, 'wb').write(hdr + b'data' + struct.pack('<I', len(data)) + bytes(data))


def make_video(path, seconds=8, fps=30, w=1280, h=720):
    """a generated time-lapse: the sun crosses the sky above the hills (H.264 + AAC MP4)"""
    from PIL import Image, ImageDraw, ImageFilter
    work = tempfile.mkdtemp(prefix='vt-promo-video-')
    try:
        frames = seconds * fps
        for f in range(frames):
            p = f / (frames - 1)
            sun_y = h * (0.75 - 0.55 * math.sin(math.pi * p))
            img = Image.new('RGB', (w, h))
            d = ImageDraw.Draw(img)
            day = math.sin(math.pi * p)
            for y in range(0, h, 4):
                t = y / h
                r = int(30 + 120 * day + 90 * t * (1 - day)); g = int(40 + 130 * day + 30 * t); b = int(90 + 150 * day - 40 * t)
                d.rectangle((0, y, w, y + 4), fill=(min(r, 255), min(g, 255), min(b, 255)))
            sx = w * (0.1 + 0.8 * p)
            d.ellipse((sx - 60, sun_y - 60, sx + 60, sun_y + 60), fill=(255, 220, 130))
            img = img.filter(ImageFilter.GaussianBlur(2))
            d = ImageDraw.Draw(img)
            for layer, (color, basey, amp) in enumerate([((70, 110, 80), .70, 60), ((45, 80, 60), .80, 50), ((25, 50, 40), .90, 35)]):
                pts = [(0, h)] + [(x, h * basey - amp * (0.5 + 0.5 * math.sin(x / (150 + 50 * layer) + layer * 2))) for x in range(0, w + 20, 20)] + [(w, h)]
                d.polygon(pts, fill=color)
            img.save(os.path.join(work, 'f%04d.png' % f))
        subprocess.run([FFMPEG, '-y', '-loglevel', 'error', '-framerate', str(fps), '-i', os.path.join(work, 'f%04d.png'),
                        '-f', 'lavfi', '-i', 'sine=frequency=220:sample_rate=44100,volume=0.05', '-shortest',
                        '-c:v', 'libx264', '-pix_fmt', 'yuv420p', '-crf', '20', '-c:a', 'aac', '-b:a', '96k',
                        '-movflags', '+faststart', path], check=True)
    finally:
        shutil.rmtree(work, ignore_errors=True)


def office_helpers():
    """the generators of the Office viewer tests (tests/office/make_fixtures.py): OOXML written with zipfile"""
    import importlib.util
    spec = importlib.util.spec_from_file_location('office_fixtures', os.path.join(HERE, '..', '..', 'tests', 'office', 'make_fixtures.py'))
    m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
    return m


def readings_rows(root):
    import csv
    with open(os.path.join(root, 'data', 'readings.csv'), newline='') as f:
        return list(csv.reader(f))


def make_word(m, path):
    cell = lambda text, fill='': ('<w:tc><w:tcPr><w:tcW w:w="2400" w:type="dxa"/>%s</w:tcPr>%s</w:tc>'
                                  % ('<w:shd w:val="clear" w:fill="%s"/>' % fill if fill else '', m.p(text)))
    row = lambda cells, fill='': '<w:tr>' + ''.join(cell(c, fill) for c in cells) + '</w:tr>'
    table = ('<w:tbl><w:tblPr><w:tblBorders><w:top w:val="single" w:sz="4"/><w:bottom w:val="single" w:sz="4"/><w:insideH w:val="single" w:sz="4"/>'
             '<w:insideV w:val="single" w:sz="4"/><w:left w:val="single" w:sz="4"/><w:right w:val="single" w:sz="4"/></w:tblBorders></w:tblPr>'
             '<w:tblGrid>' + '<w:gridCol w:w="2400"/>' * 4 + '</w:tblGrid>'
             + row(['Week', 'Lowest', 'Highest', 'Average'], 'D9E2F3')
             + row(['1 to 7 November', '6.8 C', '17.9 C', '12.1 C']) + row(['8 to 14 November', '5.2 C', '16.4 C', '10.8 C'])
             + row(['15 to 21 November', '3.9 C', '14.1 C', '8.7 C']) + row(['22 to 30 November', '2.6 C', '12.8 C', '7.4 C']) + '</w:tbl>')
    body = ''.join([
        m.p('Weather Station: November Report', 'Heading1'),
        m.p('The garden station recorded one reading per minute for the whole month. This report summarizes temperature, '
            'humidity and pressure, and lists the maintenance done on the sensors.'),
        m.p('Highlights', 'Heading2'),
        m.num('The warmest afternoon was 1 November, with 17.9 C.', 1),
        m.num('Nights below 4 C started in the third week.', 1),
        m.num('The humidity sensor was calibrated on 12 November.', 1),
        m.p('Weekly temperatures', 'Heading2'), table,
        m.p('Next steps', 'Heading2'),
        m.num('Replace the battery of the rain gauge.', 2), m.num('Add a second temperature sensor in the shade.', 2),
    ])
    m.docx(path, body, styles=m.WORD_STYLES, numbering=m.WORD_NUMBERING, title='Weather Station: November Report')


def make_excel(m, path, rows):
    names = {'time': 'Time', 'temperature': 'Temperature (C)', 'humidity': 'Humidity (%)', 'pressure': 'Pressure (hPa)'}
    header, data = [names.get(h, h) for h in rows[0]], rows[1:31]
    strings = header + [s for s in ('Average', 'Lowest', 'Highest', 'Temperature (C)', 'Humidity (%)', 'Summary of the readings') if s not in header]
    si = {s: i for i, s in enumerate(strings)}
    col = lambda c: chr(65 + c)
    styles = (m.XML + '<styleSheet xmlns="%s"><numFmts count="1"><numFmt numFmtId="164" formatCode="0.0"/></numFmts>'
              '<fonts count="2"><font><sz val="11"/><name val="Calibri"/></font><font><b/><sz val="11"/><color rgb="FFFFFFFF"/><name val="Calibri"/></font></fonts>'
              '<fills count="3"><fill><patternFill patternType="none"/></fill><fill><patternFill patternType="gray125"/></fill>'
              '<fill><patternFill patternType="solid"><fgColor rgb="FF2F5496"/></patternFill></fill></fills>'
              '<borders count="1"><border/></borders><cellXfs count="3"><xf numFmtId="0" fontId="0" fillId="0" borderId="0"/>'
              '<xf numFmtId="0" fontId="1" fillId="2" borderId="0" applyFont="1" applyFill="1"/><xf numFmtId="164" fontId="0" fillId="0" borderId="0" applyNumberFormat="1"/></cellXfs>'
              '</styleSheet>') % m.NS_S
    def value(c, r, v):
        try: return '<c r="%s%d" s="2"><v>%s</v></c>' % (col(c), r, float(v))
        except ValueError: return '<c r="%s%d" t="inlineStr"><is><t>%s</t></is></c>' % (col(c), r, v)
    xml = ['<row r="1">' + ''.join('<c r="%s1" t="s" s="1"><v>%d</v></c>' % (col(c), si[h]) for c, h in enumerate(header)) + '</row>']
    for r, rec in enumerate(data, 2):
        xml.append('<row r="%d">' % r + ''.join(value(c, r, v) for c, v in enumerate(rec)) + '</row>')
    sheet1 = (m.XML + '<worksheet xmlns="%s"><sheetViews><sheetView workbookViewId="0"><pane ySplit="1" topLeftCell="A2" state="frozen"/></sheetView></sheetViews>'
              '<cols><col min="1" max="1" width="22" customWidth="1"/><col min="2" max="%d" width="16" customWidth="1"/></cols><sheetData>%s</sheetData></worksheet>'
              % (m.NS_S, len(header), ''.join(xml)))
    temps = [float(r[1]) for r in data]; hums = [float(r[2]) for r in data]
    srow = lambda r, label, f, a, b: ('<row r="%d"><c r="A%d" t="s"><v>%d</v></c><c r="B%d" s="2"><f>%s(Readings!B2:B%d)</f><v>%.2f</v></c>'
                                      '<c r="C%d" s="2"><f>%s(Readings!C2:C%d)</f><v>%.2f</v></c></row>' % (r, r, si[label], r, f, len(data) + 1, a, r, f, len(data) + 1, b))
    sheet2 = (m.XML + '<worksheet xmlns="%s"><cols><col min="1" max="3" width="18" customWidth="1"/></cols><sheetData>'
              '<row r="1"><c r="A1" t="s" s="1"><v>%d</v></c><c r="B1" t="s" s="1"><v>%d</v></c><c r="C1" t="s" s="1"><v>%d</v></c></row>%s%s%s</sheetData></worksheet>'
              % (m.NS_S, si['Summary of the readings'], si['Temperature (C)'], si['Humidity (%)'],
                 srow(2, 'Average', 'AVERAGE', sum(temps) / len(temps), sum(hums) / len(hums)),
                 srow(3, 'Lowest', 'MIN', min(temps), min(hums)), srow(4, 'Highest', 'MAX', max(temps), max(hums))))
    m.make_xlsx(path, sheets=[('Readings', sheet1, 'visible'), ('Summary', sheet2, 'visible')], strings=strings, styles=styles)


def make_powerpoint(m, path):
    """the test deck's master, layout and theme with three slides of its own"""
    import zipfile
    work = tempfile.mkdtemp(prefix='vt-promo-pptx-')
    try:
        m.make_powerpoint(work)
        src = os.path.join(work, 'basic.pptx')
        cell = lambda t: '<a:tc><a:txBody><a:bodyPr/><a:lstStyle/><a:p><a:r><a:rPr lang="en-US" sz="2000"/><a:t>%s</a:t></a:r></a:p></a:txBody><a:tcPr/></a:tc>' % t
        trow = lambda cells: '<a:tr h="500000">' + ''.join(cell(c) for c in cells) + '</a:tr>'
        table = ('<p:graphicFrame><p:nvGraphicFramePr><p:cNvPr id="20" name="Table"/><p:cNvGraphicFramePr/><p:nvPr/></p:nvGraphicFramePr>'
                 '<p:xfrm><a:off x="838200" y="1900000"/><a:ext cx="10515600" cy="2500000"/></p:xfrm><a:graphic><a:graphicData uri="http://schemas.openxmlformats.org/drawingml/2006/table">'
                 '<a:tbl><a:tblPr firstRow="1" bandRow="1"/><a:tblGrid>' + '<a:gridCol w="3505200"/>' * 3 + '</a:tblGrid>'
                 + trow(['Week', 'Average temperature', 'Rain']) + trow(['1 to 7 November', '12.1 C', '8 mm']) + trow(['8 to 14 November', '10.8 C', '21 mm'])
                 + trow(['15 to 21 November', '8.7 C', '14 mm']) + trow(['22 to 30 November', '7.4 C', '30 mm']) + '</a:tbl></a:graphicData></a:graphic></p:graphicFrame>')
        title = lambda t: m.sp(2, 'Title 1', 0, 0, 0, 0, m.para(t), 'title')
        body = lambda *ps: m.sp(3, 'Content', 0, 0, 0, 0, ''.join(m.para(p) for p in ps), 'idx1')
        slides = {
            'ppt/slides/slide1.xml': m.slide_xml(title('Weather Station: November') + body('One reading per minute, all month', 'Temperature, humidity and pressure', 'Sensor maintenance')),
            'ppt/slides/slide2.xml': m.slide_xml(title('Weekly results') + table),
            'ppt/slides/slide3.xml': m.slide_xml(title('Next steps') + body('Replace the rain gauge battery', 'Add a shaded temperature sensor', 'Share the data with the garden club')),
        }
        notes = m.XML + ('<p:notes xmlns:a="%s" xmlns:r="%s" xmlns:p="%s"><p:cSld><p:spTree><p:nvGrpSpPr><p:cNvPr id="1" name=""/><p:cNvGrpSpPr/><p:nvPr/></p:nvGrpSpPr><p:grpSpPr/>'
                         % (m.NS_A, m.NS_R, m.NS_P)) + m.sp(2, 'Notes', 0, 0, 0, 0, m.para('Thank the garden club for checking the sensors.'), 'body') + '</p:spTree></p:cSld></p:notes>'
        with zipfile.ZipFile(src) as zin, zipfile.ZipFile(path, 'w', zipfile.ZIP_DEFLATED) as zout:
            for item in zin.infolist():
                data = slides.get(item.filename) or (notes if item.filename == 'ppt/notesSlides/notesSlide1.xml' else zin.read(item.filename))
                zout.writestr(item.filename, data)
    finally:
        shutil.rmtree(work, ignore_errors=True)


def make_archive(root, path):
    """a ZIP of the project folder, as a backup someone received (opened in the archive viewer without extracting)"""
    import zipfile
    with zipfile.ZipFile(path, 'w', zipfile.ZIP_DEFLATED) as z:
        for d, ds, fs in os.walk(root):
            ds[:] = sorted(x for x in ds if x != 'media')
            for f in sorted(fs):
                full = os.path.join(d, f)
                if os.path.abspath(full) == os.path.abspath(path): continue
                z.write(full, os.path.join('WeatherStation', os.path.relpath(full, root)))


def main(root):
    if not FFMPEG: raise SystemExit('ffmpeg is needed (winget install Gyan.FFmpeg)')
    base.main(root)
    base.make_png(os.path.join(root, 'images', 'sunset.png'), 1920, 1200)
    os.makedirs(os.path.join(root, 'media'), exist_ok=True)
    make_wav(os.path.join(root, 'media', 'garden-chimes.wav'))
    make_video(os.path.join(root, 'media', 'garden-timelapse.mp4'))
    m = office_helpers()                                       # version 2.1: the Office and archive viewers
    office = os.path.join(root, 'office'); os.makedirs(office, exist_ok=True)
    make_word(m, os.path.join(office, 'november-report.docx'))
    make_excel(m, os.path.join(office, 'readings.xlsx'), readings_rows(root))
    make_powerpoint(m, os.path.join(office, 'november-review.pptx'))
    make_archive(root, os.path.join(root, 'weather-station-backup.zip'))
    print('promo demo folder:', root)


if __name__ == '__main__':
    main(os.path.abspath(sys.argv[1]))
