"""Writes the Office viewer test files (synthetic: no real documents, no personal data).
usage: python tests/office/make_fixtures.py <folder> [--bomb]
  --bomb  also writes bomb.docx (a 300 MB part compressed to about 300 KB; takes a few seconds)
Every file is made here from scratch with zipfile, so the tests do not depend on Microsoft Office."""
import os
import struct
import sys
import zipfile
import zlib

NS_W = 'http://schemas.openxmlformats.org/wordprocessingml/2006/main'
NS_R = 'http://schemas.openxmlformats.org/officeDocument/2006/relationships'
NS_A = 'http://schemas.openxmlformats.org/drawingml/2006/main'
NS_P = 'http://schemas.openxmlformats.org/presentationml/2006/main'
NS_S = 'http://schemas.openxmlformats.org/spreadsheetml/2006/main'
NS_PR = 'http://schemas.openxmlformats.org/package/2006/relationships'
NS_CT = 'http://schemas.openxmlformats.org/package/2006/content-types'
REL = 'http://schemas.openxmlformats.org/officeDocument/2006/relationships/'
XML = '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>\n'


def png(width, height, rgb):
    """A solid PNG."""
    raw = b''.join(b'\x00' + bytes(rgb) * width for _ in range(height))
    def chunk(t, d):
        return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 2, 0, 0, 0))
            + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))


def rels(items):
    out = [XML, '<Relationships xmlns="%s">' % NS_PR]
    for rid, typ, target, *ext in items:
        out.append('<Relationship Id="%s" Type="%s%s" Target="%s"%s/>' % (rid, REL if not typ.startswith('http') else '', typ, target,
                                                                         ' TargetMode="External"' if ext else ''))
    out.append('</Relationships>')
    return ''.join(out)


def types(overrides, defaults=(('rels', 'application/vnd.openxmlformats-package.relationships+xml'), ('xml', 'application/xml'), ('png', 'image/png'))):
    out = [XML, '<Types xmlns="%s">' % NS_CT]
    for ext, ct in defaults:
        out.append('<Default Extension="%s" ContentType="%s"/>' % (ext, ct))
    for part, ct in overrides:
        out.append('<Override PartName="/%s" ContentType="%s"/>' % (part, ct))
    out.append('</Types>')
    return ''.join(out)


def write(path, parts):
    with zipfile.ZipFile(path, 'w', zipfile.ZIP_DEFLATED) as z:
        for name, data in parts:
            z.writestr(name, data)


CORE = (XML + '<cp:coreProperties xmlns:cp="http://schemas.openxmlformats.org/package/2006/metadata/core-properties" '
        'xmlns:dc="http://purl.org/dc/elements/1.1/" xmlns:dcterms="http://purl.org/dc/terms/" '
        'xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance"><dc:title>%s</dc:title><dc:creator>Test Author</dc:creator>'
        '<dcterms:created xsi:type="dcterms:W3CDTF">2026-01-02T03:04:05Z</dcterms:created></cp:coreProperties>')

# ------------------------------------------------------------------------------------------------ Word

WORD_CT = 'application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml'


def docx(path, body, styles=None, numbering=None, extra_rels=(), extra_parts=(), extra_types=(), header=None, footer=None, footnotes=None, title='Word test'):
    r = [('rId1', 'styles', 'styles.xml')] if styles else []
    parts = []
    ov = [('word/document.xml', WORD_CT), ('docProps/core.xml', 'application/vnd.openxmlformats-package.core-properties+xml')]
    if styles:
        parts.append(('word/styles.xml', styles))
        ov.append(('word/styles.xml', 'application/vnd.openxmlformats-officedocument.wordprocessingml.styles+xml'))
    if numbering:
        r.append(('rId2', 'numbering', 'numbering.xml'))
        parts.append(('word/numbering.xml', numbering))
    if header:
        r.append(('rIdH', 'header', 'header1.xml'))
        parts.append(('word/header1.xml', header))
    if footer:
        r.append(('rIdF', 'footer', 'footer1.xml'))
        parts.append(('word/footer1.xml', footer))
    if footnotes:
        r.append(('rIdN', 'footnotes', 'footnotes.xml'))
        parts.append(('word/footnotes.xml', footnotes))
    r.extend(extra_rels)
    doc = XML + '<w:document xmlns:w="%s" xmlns:r="%s" xmlns:a="%s" xmlns:wp="http://schemas.openxmlformats.org/drawingml/2006/wordprocessingDrawing" xmlns:pic="http://schemas.openxmlformats.org/drawingml/2006/picture"><w:body>%s</w:body></w:document>' % (NS_W, NS_R, NS_A, body)
    write(path, [('[Content_Types].xml', types(ov + list(extra_types))),
                 ('_rels/.rels', rels([('rId1', 'officeDocument', 'word/document.xml'), ('rId2', 'http://schemas.openxmlformats.org/package/2006/relationships/metadata/core-properties', 'docProps/core.xml')])),
                 ('docProps/core.xml', CORE % title),
                 ('word/document.xml', doc), ('word/_rels/document.xml.rels', rels(r))] + parts + list(extra_parts))


def p(text, style=None, ppr='', rpr=''):
    s = '<w:pStyle w:val="%s"/>' % style if style else ''
    return '<w:p><w:pPr>%s%s</w:pPr><w:r><w:rPr>%s</w:rPr><w:t xml:space="preserve">%s</w:t></w:r></w:p>' % (s, ppr, rpr, text)


WORD_STYLES = (XML + '<w:styles xmlns:w="%s">'
               '<w:docDefaults><w:rPrDefault><w:rPr><w:rFonts w:ascii="Calibri" w:hAnsi="Calibri"/><w:sz w:val="22"/></w:rPr></w:rPrDefault></w:docDefaults>'
               '<w:style w:type="paragraph" w:default="1" w:styleId="Normal"><w:name w:val="Normal"/></w:style>'
               '<w:style w:type="paragraph" w:styleId="Heading1"><w:name w:val="heading 1"/><w:basedOn w:val="Normal"/><w:pPr><w:outlineLvl w:val="0"/></w:pPr><w:rPr><w:b/><w:sz w:val="32"/><w:color w:val="2F5496"/></w:rPr></w:style>'
               '<w:style w:type="paragraph" w:styleId="Heading2"><w:name w:val="heading 2"/><w:basedOn w:val="Heading1"/><w:pPr><w:outlineLvl w:val="1"/></w:pPr><w:rPr><w:sz w:val="26"/></w:rPr></w:style>'
               '</w:styles>') % NS_W

WORD_NUMBERING = (XML + '<w:numbering xmlns:w="%s">'
                  '<w:abstractNum w:abstractNumId="0"><w:lvl w:ilvl="0"><w:start w:val="1"/><w:numFmt w:val="bullet"/><w:lvlText w:val="\uf0b7"/><w:rPr><w:rFonts w:ascii="Symbol" w:hAnsi="Symbol"/></w:rPr></w:lvl></w:abstractNum>'
                  '<w:abstractNum w:abstractNumId="1"><w:lvl w:ilvl="0"><w:start w:val="1"/><w:numFmt w:val="decimal"/><w:lvlText w:val="%%1."/></w:lvl>'
                  '<w:lvl w:ilvl="1"><w:start w:val="1"/><w:numFmt w:val="lowerLetter"/><w:lvlText w:val="%%2)"/></w:lvl></w:abstractNum>'
                  '<w:num w:numId="1"><w:abstractNumId w:val="0"/></w:num><w:num w:numId="2"><w:abstractNumId w:val="1"/></w:num>'
                  '</w:numbering>') % NS_W


def num(text, numid, lvl=0):
    return p(text, ppr='<w:numPr><w:ilvl w:val="%d"/><w:numId w:val="%d"/></w:numPr>' % (lvl, numid))


def drawing(rid, cx=1905000, cy=952500, name='Picture 1'):
    return ('<w:r><w:drawing><wp:inline><wp:extent cx="%d" cy="%d"/><wp:docPr id="1" name="%s" descr="A blue rectangle"/>'
            '<a:graphic><a:graphicData uri="http://schemas.openxmlformats.org/drawingml/2006/picture"><pic:pic><pic:nvPicPr><pic:cNvPr id="1" name="%s"/><pic:cNvPicPr/></pic:nvPicPr>'
            '<pic:blipFill><a:blip r:embed="%s"/></pic:blipFill><pic:spPr><a:xfrm><a:off x="0" y="0"/><a:ext cx="%d" cy="%d"/></a:xfrm><a:prstGeom prst="rect"/></pic:spPr></pic:pic></a:graphicData></a:graphic></wp:inline></w:drawing></w:r>'
            % (cx, cy, name, name, rid, cx, cy))


def make_word(out):
    body = ''.join([
        p('Quarterly Report', 'Heading1'),
        p('Introduction', 'Heading2'),
        '<w:p><w:r><w:t xml:space="preserve">Plain, </w:t></w:r><w:r><w:rPr><w:b/></w:rPr><w:t xml:space="preserve">bold, </w:t></w:r>'
        '<w:r><w:rPr><w:i/></w:rPr><w:t xml:space="preserve">italic, </w:t></w:r><w:r><w:rPr><w:u w:val="single"/><w:color w:val="C00000"/></w:rPr><w:t>red underlined</w:t></w:r>'
        '<w:r><w:t xml:space="preserve"> and a note</w:t></w:r><w:r><w:rPr><w:vertAlign w:val="superscript"/></w:rPr><w:footnoteReference w:id="1"/></w:r><w:r><w:t>.</w:t></w:r></w:p>',
        p('Tiếng Việt có dấu: Hà Nội, Đà Nẵng, Thành phố Hồ Chí Minh.'),
        p('中文测试：你好，世界。日本語のテキスト。한국어 텍스트.'),
        num('First bullet', 1), num('Second bullet', 1),
        num('Step one', 2), num('Sub step', 2, 1), num('Step two', 2),
        '<w:p><w:hyperlink r:id="rIdL1"><w:r><w:t>Example web link</w:t></w:r></w:hyperlink></w:p>',
        '<w:p><w:hyperlink r:id="rIdL2"><w:r><w:t>Script link</w:t></w:r></w:hyperlink></w:p>',
        '<w:p><w:hyperlink w:anchor="target"><w:r><w:t>Jump to the bookmark</w:t></w:r></w:hyperlink></w:p>',
        '<w:tbl><w:tblPr><w:tblBorders><w:top w:val="single" w:sz="4"/><w:bottom w:val="single" w:sz="4"/><w:insideH w:val="single" w:sz="4"/><w:insideV w:val="single" w:sz="4"/></w:tblBorders></w:tblPr>'
        '<w:tblGrid><w:gridCol w:w="2000"/><w:gridCol w:w="2000"/><w:gridCol w:w="2000"/></w:tblGrid>'
        '<w:tr><w:tc><w:tcPr><w:gridSpan w:val="2"/><w:shd w:fill="D9E2F3"/></w:tcPr>' + p('Merged header') + '</w:tc><w:tc>' + p('C1') + '</w:tc></w:tr>'
        '<w:tr><w:tc><w:tcPr><w:vMerge w:val="restart"/></w:tcPr>' + p('Tall cell') + '</w:tc><w:tc>' + p('B2') + '</w:tc><w:tc>' + p('C2') + '</w:tc></w:tr>'
        '<w:tr><w:tc><w:tcPr><w:vMerge/></w:tcPr><w:p/></w:tc><w:tc>' + p('B3') + '</w:tc><w:tc>' + p('C3') + '</w:tc></w:tr></w:tbl>',
        '<w:p>' + drawing('rIdI1') + '</w:p>',
        '<w:p><w:r><w:br w:type="page"/></w:r></w:p>',
        '<w:p><w:bookmarkStart w:id="0" w:name="target"/><w:r><w:t>Second page text</w:t></w:r><w:bookmarkEnd w:id="0"/></w:p>',
        '<w:p><w:pPr><w:sectPr><w:pgSz w:w="11906" w:h="16838"/><w:pgMar w:top="1440" w:right="1440" w:bottom="1440" w:left="1440"/></w:sectPr></w:pPr><w:r><w:t>End of section one</w:t></w:r></w:p>',
        p('Final section, findme here and FINDME again.'),
        '<w:sectPr><w:headerReference w:type="default" r:id="rIdH"/><w:footerReference w:type="default" r:id="rIdF"/><w:pgSz w:w="11906" w:h="16838"/></w:sectPr>',
    ])
    hdr = XML + '<w:hdr xmlns:w="%s">%s</w:hdr>' % (NS_W, p('Header text'))
    ftr = XML + '<w:ftr xmlns:w="%s">%s</w:ftr>' % (NS_W, p('Footer text'))
    notes = XML + '<w:footnotes xmlns:w="%s"><w:footnote w:id="0" w:type="separator"><w:p/></w:footnote><w:footnote w:id="1">%s</w:footnote></w:footnotes>' % (NS_W, p('The footnote text.'))
    docx(os.path.join(out, 'basic.docx'), body, WORD_STYLES, WORD_NUMBERING,
         extra_rels=[('rIdL1', 'hyperlink', 'https://example.com/page?a=1&amp;b=2', True),
                     ('rIdL2', 'hyperlink', 'javascript:alert(1)', True),
                     ('rIdI1', 'image', 'media/image1.png')],
         extra_parts=[('word/media/image1.png', png(40, 20, (40, 90, 200)))], header=hdr, footer=ftr, footnotes=notes, title='Basic Word Test')
    # a picture stored outside the file: must never be fetched
    docx(os.path.join(out, 'external_image.docx'),
         '<w:p>' + drawing('rIdX').replace('r:embed', 'r:link') + '</w:p>' + p('External picture above'),
         extra_rels=[('rIdX', 'image', 'http://127.0.0.1:9/never.png', True)])
    # XML attacks
    xxe = (XML.replace('?>\n', '?>') + '<!DOCTYPE w:document [<!ENTITY xxe SYSTEM "file:///c:/windows/win.ini"><!ENTITY a "aaaaaaaaaa"><!ENTITY b "&a;&a;&a;&a;&a;&a;&a;&a;&a;&a;">]>'
           '<w:document xmlns:w="%s"><w:body><w:p><w:r><w:t>&xxe;&b;</w:t></w:r></w:p></w:body></w:document>' % NS_W)
    write(os.path.join(out, 'xxe.docx'), [('[Content_Types].xml', types([('word/document.xml', WORD_CT)])),
                                          ('_rels/.rels', rels([('rId1', 'officeDocument', 'word/document.xml')])), ('word/document.xml', xxe)])
    deep = '<w:document xmlns:w="%s"><w:body>' % NS_W + '<w:sdt><w:sdtContent>' * 600 + p('deep') + '</w:sdtContent></w:sdt>' * 600 + '</w:body></w:document>'
    write(os.path.join(out, 'deep.docx'), [('[Content_Types].xml', types([('word/document.xml', WORD_CT)])),
                                           ('_rels/.rels', rels([('rId1', 'officeDocument', 'word/document.xml')])), ('word/document.xml', XML + deep)])
    # path traversal and absolute names in the archive (ignored), the document itself is fine
    docx(os.path.join(out, 'traversal.docx'), p('Traversal test'), extra_parts=[('../../evil.txt', 'x'), ('/abs/evil.txt', 'x'), ('C:/evil.txt', 'x')])
    # broken and unexpected files
    with open(os.path.join(out, 'basic.docx'), 'rb') as f:
        data = f.read()
    with open(os.path.join(out, 'truncated.docx'), 'wb') as f:
        f.write(data[:len(data) // 2])
    open(os.path.join(out, 'empty.docx'), 'wb').close()
    with open(os.path.join(out, 'text.docx'), 'w') as f:
        f.write('This is a plain text file with a .docx name.\n')
    write(os.path.join(out, 'plain.zip.docx'), [('readme.txt', 'just a zip')])
    with open(os.path.join(out, 'cfb_encrypted.docx'), 'wb') as f:
        f.write(cfb(['EncryptionInfo', 'EncryptedPackage']))
    with open(os.path.join(out, 'legacy.doc'), 'wb') as f:
        f.write(cfb(['WordDocument', '1Table']))
    with open(os.path.join(out, 'legacy.xls'), 'wb') as f:
        f.write(cfb(['Workbook']))
    with open(os.path.join(out, 'legacy.ppt'), 'wb') as f:
        f.write(cfb(['PowerPoint Document']))
    # a workbook with a Word name
    make_xlsx(os.path.join(out, 'wrongkind.docx'))


def make_bomb(out):
    """bomb.docx: a 300 MB document part (spaces) compressed about 1000 times."""
    path = os.path.join(out, 'bomb.docx')
    with zipfile.ZipFile(path, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        z.writestr('[Content_Types].xml', types([('word/document.xml', WORD_CT)]))
        z.writestr('_rels/.rels', rels([('rId1', 'officeDocument', 'word/document.xml')]))
        with z.open('word/document.xml', 'w', force_zip64=True) as f:
            f.write((XML + '<w:document xmlns:w="%s"><w:body><w:p><w:r><w:t>' % NS_W).encode())
            block = b' ' * (1024 * 1024)
            for _ in range(300):
                f.write(block)
            f.write(b'</w:t></w:r></w:p></w:body></w:document>')


def cfb(streams):
    """A minimal compound file whose directory holds the given stream names (enough for the detection)."""
    header = bytearray(512)
    header[0:8] = bytes([0xD0, 0xCF, 0x11, 0xE0, 0xA1, 0xB1, 0x1A, 0xE1])
    struct.pack_into('<HHHHH', header, 0x18, 0x3E, 3, 0xFFFE, 9, 6)
    struct.pack_into('<I', header, 0x30, 1)           # first directory sector
    struct.pack_into('<I', header, 0x2C, 1)           # FAT sectors
    fat = bytearray(b'\xff' * 512)
    struct.pack_into('<II', fat, 0, 0xFFFFFFFD, 0xFFFFFFFE)
    header[0x4C:0x50] = struct.pack('<I', 0)
    directory = bytearray(512)
    for i, name in enumerate(['Root Entry'] + streams[:3]):
        e = bytearray(128)
        raw = name.encode('utf-16-le')
        e[0:len(raw)] = raw
        struct.pack_into('<H', e, 64, len(raw) + 2)
        e[66] = 5 if i == 0 else 2
        directory[i * 128:(i + 1) * 128] = e
    return bytes(header) + bytes(fat) + bytes(directory)

# ------------------------------------------------------------------------------------------------ Excel

XL_CT = 'application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml'
SHEET_CT = 'application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml'


def make_xlsx(path, sheet1=None, sheets=None, strings=None, styles=None, extra=(), macros=False, date1904=False):
    strings = strings if strings is not None else ['Name', 'Amount', 'Date', 'Tiếng Việt', '中文', 'Total', 'Hidden sheet text']
    sst = XML + '<sst xmlns="%s" count="%d" uniqueCount="%d">%s</sst>' % (NS_S, len(strings), len(strings), ''.join('<si><t xml:space="preserve">%s</t></si>' % s for s in strings))
    styles = styles or (XML + '<styleSheet xmlns="%s">'
                        '<numFmts count="3"><numFmt numFmtId="164" formatCode="yyyy-mm-dd"/><numFmt numFmtId="165" formatCode="#,##0.00;[Red]-#,##0.00"/><numFmt numFmtId="166" formatCode="0.0%%"/></numFmts>'
                        '<fonts count="2"><font><sz val="11"/><name val="Calibri"/></font><font><b/><sz val="11"/><color rgb="FFFF0000"/><name val="Calibri"/></font></fonts>'
                        '<fills count="3"><fill><patternFill patternType="none"/></fill><fill><patternFill patternType="gray125"/></fill><fill><patternFill patternType="solid"><fgColor rgb="FFFFFF00"/></patternFill></fill></fills>'
                        '<borders count="2"><border/><border><left style="thin"/><right style="thin"/><top style="thin"/><bottom style="double"/></border></borders>'
                        '<cellXfs count="6"><xf numFmtId="0" fontId="0" fillId="0" borderId="0"/><xf numFmtId="164" fontId="0" fillId="0" borderId="0" applyNumberFormat="1"/>'
                        '<xf numFmtId="165" fontId="0" fillId="0" borderId="0"/><xf numFmtId="166" fontId="0" fillId="0" borderId="0"/>'
                        '<xf numFmtId="0" fontId="1" fillId="2" borderId="1"><alignment horizontal="center" wrapText="1"/></xf><xf numFmtId="4" fontId="0" fillId="0" borderId="0"/></cellXfs>'
                        '</styleSheet>') % NS_S
    sheet1 = sheet1 or (XML + '<worksheet xmlns="%s" xmlns:r="%s"><sheetViews><sheetView workbookViewId="0"><pane ySplit="1" topLeftCell="A2" state="frozen"/><selection activeCell="B2"/></sheetView></sheetViews>'
                        '<sheetFormatPr defaultRowHeight="15"/><cols><col min="1" max="1" width="20" customWidth="1"/><col min="4" max="4" width="9" hidden="1"/></cols><sheetData>'
                        '<row r="1"><c r="A1" t="s" s="4"><v>0</v></c><c r="B1" t="s" s="4"><v>1</v></c><c r="C1" t="s" s="4"><v>2</v></c></row>'
                        '<row r="2"><c r="A2" t="s"><v>3</v></c><c r="B2" s="2"><v>1234.5</v></c><c r="C2" s="1"><v>46023</v></c><c r="D2"><v>99</v></c></row>'
                        '<row r="3"><c r="A3" t="s"><v>4</v></c><c r="B3" s="2"><v>-42</v></c><c r="C3" s="1"><v>60</v></c><c r="E3" s="3"><v>0.256</v></c></row>'
                        '<row r="4" hidden="1"><c r="A4" t="inlineStr"><is><t>Inline hidden row</t></is></c></row>'
                        '<row r="5"><c r="A5" t="s"><v>5</v></c><c r="B5" s="5"><f>SUM(B2:B3)</f><v>1192.5</v></c><c r="C5"><f t="shared" ref="C5:C7" si="0">B5*2</f><v>2385</v></c></row>'
                        '<row r="6"><c r="C6"><f t="shared" si="0"/><v>0</v></c><c r="D6" t="b"><v>1</v></c><c r="E6" t="e"><v>#DIV/0!</v></c></row>'
                        '<row r="7"><c r="C7"><f t="shared" si="0"/><v>0</v></c><c r="D7"><f>NOW()</f></c><c r="E7" t="str"><f>"a"&amp;"b"</f><v>ab</v></c></row>'
                        '<row r="10"><c r="A10" t="inlineStr"><is><t>findme cell</t></is></c><c r="XFD10"><v>7</v></c></row>'
                        '<row r="1048576"><c r="A1048576"><v>1</v></c></row>'
                        '</sheetData><mergeCells count="1"><mergeCell ref="A8:C9"/></mergeCells>'
                        '<hyperlinks><hyperlink ref="A2" r:id="rIdH1"/><hyperlink ref="A3" location="Second!A1"/></hyperlinks></worksheet>') % (NS_S, NS_R)
    sheets = sheets or [('Data', sheet1, 'visible'),
                        ('Second', XML + '<worksheet xmlns="%s"><sheetData><row r="1"><c r="A1"><v>3.14159</v></c></row></sheetData><conditionalFormatting sqref="A1"><cfRule type="cellIs" priority="1"/></conditionalFormatting></worksheet>' % NS_S, 'visible'),
                        ('Secret', XML + '<worksheet xmlns="%s"><sheetData><row r="1"><c r="A1" t="s"><v>6</v></c></row></sheetData></worksheet>' % NS_S, 'hidden')]
    wb = [XML, '<workbook xmlns="%s" xmlns:r="%s"><workbookPr%s/><bookViews><workbookView activeTab="0"/></bookViews><sheets>' % (NS_S, NS_R, ' date1904="1"' if date1904 else '')]
    wrels = [('rIdS', 'styles', 'styles.xml'), ('rIdT', 'sharedStrings', 'sharedStrings.xml')]
    parts = []
    ov = [('xl/workbook.xml', XL_CT), ('xl/styles.xml', 'application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml'),
          ('xl/sharedStrings.xml', 'application/vnd.openxmlformats-officedocument.spreadsheetml.sharedStrings+xml')]
    for i, (name, xml, state) in enumerate(sheets, 1):
        wb.append('<sheet name="%s" sheetId="%d"%s r:id="rId%d"/>' % (name, i, '' if state == 'visible' else ' state="%s"' % state, i))
        wrels.append(('rId%d' % i, 'worksheet', 'worksheets/sheet%d.xml' % i))
        parts.append(('xl/worksheets/sheet%d.xml' % i, xml))
        ov.append(('xl/worksheets/sheet%d.xml' % i, SHEET_CT))
    wb.append('</sheets></workbook>')
    parts.append(('xl/worksheets/_rels/sheet1.xml.rels', rels([('rIdH1', 'hyperlink', 'https://example.com/', True)])))
    if macros:
        parts.append(('xl/vbaProject.bin', b'not a real project'))
    write(path, [('[Content_Types].xml', types(ov)), ('_rels/.rels', rels([('rId1', 'officeDocument', 'xl/workbook.xml')])),
                 ('xl/workbook.xml', ''.join(wb)), ('xl/_rels/workbook.xml.rels', rels(wrels)), ('xl/styles.xml', styles),
                 ('xl/sharedStrings.xml', sst)] + parts + list(extra))


def make_excel(out):
    make_xlsx(os.path.join(out, 'basic.xlsx'))
    make_xlsx(os.path.join(out, 'macros.xlsx'), macros=True)
    make_xlsx(os.path.join(out, 'date1904.xlsx'), date1904=True)
    # bad indexes: shared string out of range, cells outside the grid, rows out of order
    bad = (XML + '<worksheet xmlns="%s"><sheetData><row r="3"><c r="A3" t="s"><v>99999999</v></c></row><row r="1"><c r="A1"><v>1</v></c><c r="ZZZZ1"><v>2</v></c></row>'
           '<row r="2000000"><c r="A2000000"><v>3</v></c></row><row r="2"><c r="B2" s="9999"><v>4</v></c><c r="Q99"><v>5</v></c></row></sheetData></worksheet>') % NS_S
    make_xlsx(os.path.join(out, 'badindex.xlsx'), sheets=[('Bad', bad, 'visible')])
    # a large sheet: 100,000 rows x 10 columns (streamed)
    rows = []
    for r in range(1, 100001):
        rows.append('<row r="%d">%s</row>' % (r, ''.join('<c r="%s%d"><v>%d</v></c>' % (chr(65 + c), r, r * 10 + c) for c in range(10))))
    big = XML + '<worksheet xmlns="%s"><sheetData>%s</sheetData></worksheet>' % (NS_S, ''.join(rows))
    make_xlsx(os.path.join(out, 'large.xlsx'), sheets=[('Large', big, 'visible')])

# ------------------------------------------------------------------------------------------------ PowerPoint

PPT_CT = 'application/vnd.openxmlformats-officedocument.presentationml.presentation.main+xml'
THEME = (XML + '<a:theme xmlns:a="%s" name="Test"><a:themeElements><a:clrScheme name="Test"><a:dk1><a:sysClr val="windowText" lastClr="000000"/></a:dk1><a:lt1><a:sysClr val="window" lastClr="FFFFFF"/></a:lt1>'
         '<a:dk2><a:srgbClr val="1F2A44"/></a:dk2><a:lt2><a:srgbClr val="E7E6E6"/></a:lt2><a:accent1><a:srgbClr val="4472C4"/></a:accent1><a:accent2><a:srgbClr val="ED7D31"/></a:accent2>'
         '<a:accent3><a:srgbClr val="A5A5A5"/></a:accent3><a:accent4><a:srgbClr val="FFC000"/></a:accent4><a:accent5><a:srgbClr val="5B9BD5"/></a:accent5><a:accent6><a:srgbClr val="70AD47"/></a:accent6>'
         '<a:hlink><a:srgbClr val="0563C1"/></a:hlink><a:folHlink><a:srgbClr val="954F72"/></a:folHlink></a:clrScheme>'
         '<a:fontScheme name="Test"><a:majorFont><a:latin typeface="Calibri Light"/><a:ea typeface=""/><a:cs typeface=""/></a:majorFont><a:minorFont><a:latin typeface="Calibri"/><a:ea typeface=""/><a:cs typeface=""/></a:minorFont></a:fontScheme>'
         '<a:fmtScheme name="Test"><a:fillStyleLst><a:solidFill><a:schemeClr val="phClr"/></a:solidFill><a:solidFill><a:schemeClr val="phClr"><a:tint val="50000"/></a:schemeClr></a:solidFill><a:solidFill><a:schemeClr val="phClr"/></a:solidFill></a:fillStyleLst>'
         '<a:lnStyleLst><a:ln w="6350"><a:solidFill><a:schemeClr val="phClr"/></a:solidFill></a:ln><a:ln w="12700"><a:solidFill><a:schemeClr val="phClr"/></a:solidFill></a:ln><a:ln w="19050"><a:solidFill><a:schemeClr val="phClr"/></a:solidFill></a:ln></a:lnStyleLst>'
         '<a:effectStyleLst><a:effectStyle><a:effectLst/></a:effectStyle><a:effectStyle><a:effectLst/></a:effectStyle><a:effectStyle><a:effectLst/></a:effectStyle></a:effectStyleLst>'
         '<a:bgFillStyleLst><a:solidFill><a:schemeClr val="phClr"/></a:solidFill><a:solidFill><a:schemeClr val="phClr"/></a:solidFill><a:solidFill><a:schemeClr val="phClr"/></a:solidFill></a:bgFillStyleLst></a:fmtScheme>'
         '</a:themeElements></a:theme>') % NS_A


def sp(id_, name, x, y, cx, cy, body='', ph=None, geom='rect', fill='', extra_sppr='', rot=0, style=''):
    if ph is None:
        nvpr = '<p:nvPr/>'
    elif ph.startswith('idx'):
        nvpr = '<p:nvPr><p:ph idx="%s"/></p:nvPr>' % ph[3:]
    else:
        nvpr = '<p:nvPr><p:ph type="%s"/></p:nvPr>' % ph
    xfrm = '<a:xfrm%s><a:off x="%d" y="%d"/><a:ext cx="%d" cy="%d"/></a:xfrm>' % (' rot="%d"' % rot if rot else '', x, y, cx, cy) if cx else ''
    geo = '<a:prstGeom prst="%s"><a:avLst/></a:prstGeom>' % geom if cx else ''
    txt = '<p:txBody><a:bodyPr/><a:lstStyle/>%s</p:txBody>' % body if body is not None else ''
    return ('<p:sp><p:nvSpPr><p:cNvPr id="%d" name="%s"/><p:cNvSpPr/>%s</p:nvSpPr><p:spPr>%s%s%s%s</p:spPr>%s%s</p:sp>'
            % (id_, name, nvpr, xfrm, geo, fill, extra_sppr, style, txt))


def para(text, lvl=0, rpr='', ppr=''):
    return '<a:p><a:pPr lvl="%d"%s/><a:r><a:rPr lang="en-US"%s/><a:t>%s</a:t></a:r></a:p>' % (lvl, ppr, rpr, text)


def slide_xml(shapes, extra='', show=True, bg=''):
    return (XML + '<p:sld xmlns:a="%s" xmlns:r="%s" xmlns:p="%s"%s><p:cSld>%s<p:spTree><p:nvGrpSpPr><p:cNvPr id="1" name=""/><p:cNvGrpSpPr/><p:nvPr/></p:nvGrpSpPr><p:grpSpPr/>%s</p:spTree></p:cSld>%s</p:sld>'
            % (NS_A, NS_R, NS_P, '' if show else ' show="0"', bg, shapes, extra))


def make_powerpoint(out, path_name='basic.pptx', n_extra=0):
    W, H = 12192000, 6858000
    master = (XML + '<p:sldMaster xmlns:a="%s" xmlns:r="%s" xmlns:p="%s"><p:cSld><p:bg><p:bgRef idx="1001"><a:schemeClr val="bg1"/></p:bgRef></p:bg><p:spTree><p:nvGrpSpPr><p:cNvPr id="1" name=""/><p:cNvGrpSpPr/><p:nvPr/></p:nvGrpSpPr><p:grpSpPr/>'
              % (NS_A, NS_R, NS_P)
              + sp(2, 'Title Placeholder', 838200, 365125, 10515600, 1325563, '', 'title')
              + sp(3, 'Text Placeholder', 838200, 1825625, 10515600, 4351338, '', 'body')
              + sp(4, 'Master band', 0, 6600000, W, 258000, None, fill='<a:solidFill><a:schemeClr val="accent1"/></a:solidFill>')
              + '</p:spTree></p:cSld><p:clrMap bg1="lt1" tx1="dk1" bg2="lt2" tx2="dk2" accent1="accent1" accent2="accent2" accent3="accent3" accent4="accent4" accent5="accent5" accent6="accent6" hlink="hlink" folHlink="folHlink"/>'
              '<p:sldLayoutIdLst><p:sldLayoutId id="2147483649" r:id="rId1"/></p:sldLayoutIdLst>'
              '<p:txStyles><p:titleStyle><a:lvl1pPr algn="l"><a:defRPr sz="4400"><a:solidFill><a:schemeClr val="tx1"/></a:solidFill><a:latin typeface="+mj-lt"/></a:defRPr></a:lvl1pPr></p:titleStyle>'
              '<p:bodyStyle><a:lvl1pPr marL="228600" indent="-228600"><a:buFont typeface="Arial"/><a:buChar char="&#8226;"/><a:defRPr sz="2800"><a:solidFill><a:schemeClr val="tx1"/></a:solidFill></a:defRPr></a:lvl1pPr>'
              '<a:lvl2pPr marL="685800" indent="-228600"><a:buFont typeface="Arial"/><a:buChar char="&#8211;"/><a:defRPr sz="2400"/></a:lvl2pPr></p:bodyStyle>'
              '<p:otherStyle><a:lvl1pPr><a:defRPr sz="1800"/></a:lvl1pPr></p:otherStyle></p:txStyles></p:sldMaster>')
    layout = (XML + '<p:sldLayout xmlns:a="%s" xmlns:r="%s" xmlns:p="%s" type="obj"><p:cSld name="Title and Content"><p:spTree><p:nvGrpSpPr><p:cNvPr id="1" name=""/><p:cNvGrpSpPr/><p:nvPr/></p:nvGrpSpPr><p:grpSpPr/>'
              % (NS_A, NS_R, NS_P) + sp(2, 'Title 1', 0, 0, 0, 0, '', 'title') + sp(3, 'Content', 0, 0, 0, 0, '', 'idx1')
              + '</p:spTree></p:cSld><p:clrMapOvr><a:masterClrMapping/></p:clrMapOvr></p:sldLayout>')
    pic = ('<p:pic><p:nvPicPr><p:cNvPr id="10" name="Picture"/><p:cNvPicPr/><p:nvPr/></p:nvPicPr><p:blipFill><a:blip r:embed="rIdImg"/><a:stretch><a:fillRect/></a:stretch></p:blipFill>'
           '<p:spPr><a:xfrm><a:off x="8000000" y="2000000"/><a:ext cx="2000000" cy="1000000"/></a:xfrm><a:prstGeom prst="rect"><a:avLst/></a:prstGeom></p:spPr></p:pic>')
    table = ('<p:graphicFrame><p:nvGraphicFramePr><p:cNvPr id="20" name="Table"/><p:cNvGraphicFramePr/><p:nvPr/></p:nvGraphicFramePr><p:xfrm><a:off x="838200" y="4300000"/><a:ext cx="6000000" cy="1200000"/></p:xfrm>'
             '<a:graphic><a:graphicData uri="http://schemas.openxmlformats.org/drawingml/2006/table"><a:tbl><a:tblPr firstRow="1" bandRow="1"/><a:tblGrid><a:gridCol w="3000000"/><a:gridCol w="3000000"/></a:tblGrid>'
             '<a:tr h="400000"><a:tc><a:txBody><a:bodyPr/><a:lstStyle/><a:p><a:r><a:t>Region</a:t></a:r></a:p></a:txBody><a:tcPr/></a:tc><a:tc><a:txBody><a:bodyPr/><a:lstStyle/><a:p><a:r><a:t>Sales</a:t></a:r></a:p></a:txBody><a:tcPr/></a:tc></a:tr>'
             '<a:tr h="400000"><a:tc><a:txBody><a:bodyPr/><a:lstStyle/><a:p><a:r><a:t>Hà Nội</a:t></a:r></a:p></a:txBody><a:tcPr/></a:tc><a:tc><a:txBody><a:bodyPr/><a:lstStyle/><a:p><a:r><a:t>findme 42</a:t></a:r></a:p></a:txBody><a:tcPr/></a:tc></a:tr>'
             '</a:tbl></a:graphicData></a:graphic></p:graphicFrame>')
    chart = ('<p:graphicFrame><p:nvGraphicFramePr><p:cNvPr id="30" name="Chart"/><p:cNvGraphicFramePr/><p:nvPr/></p:nvGraphicFramePr><p:xfrm><a:off x="7500000" y="4000000"/><a:ext cx="3500000" cy="2000000"/></p:xfrm>'
             '<a:graphic><a:graphicData uri="http://schemas.openxmlformats.org/drawingml/2006/chart"><c:chart xmlns:c="http://schemas.openxmlformats.org/drawingml/2006/chart" r:id="rIdChart"/></a:graphicData></a:graphic></p:graphicFrame>')
    group = ('<p:grpSp><p:nvGrpSpPr><p:cNvPr id="40" name="Group"/><p:cNvGrpSpPr/><p:nvPr/></p:nvGrpSpPr><p:grpSpPr><a:xfrm><a:off x="8000000" y="500000"/><a:ext cx="2000000" cy="1000000"/><a:chOff x="0" y="0"/><a:chExt cx="4000000" cy="2000000"/></a:xfrm></p:grpSpPr>'
             + sp(41, 'Grouped ellipse', 0, 0, 2000000, 2000000, None, geom='ellipse', fill='<a:solidFill><a:srgbClr val="70AD47"/></a:solidFill>')
             + sp(42, 'Grouped star', 2000000, 0, 2000000, 2000000, None, geom='star5', fill='<a:solidFill><a:schemeClr val="accent2"/></a:solidFill>')
             + '</p:grpSp>')
    s1 = slide_xml(sp(2, 'Title 1', 0, 0, 0, 0, para('Viewer Test Deck'), 'title')
                   + sp(3, 'Content', 0, 0, 0, 0, para('First point') + para('Nested point', 1) + para('Tiếng Việt và 中文'), 'idx1')
                   + sp(5, 'Rotated', 5000000, 2500000, 2000000, 800000, para('Rotated box'), geom='roundRect', fill='<a:solidFill><a:srgbClr val="FFC000"/></a:solidFill>', rot=1800000)
                   + pic + group,
                   extra='<p:timing><p:tnLst><p:par><p:cTn id="1"/></p:par></p:tnLst></p:timing>')
    s2 = slide_xml(sp(2, 'Title 1', 0, 0, 0, 0, para('Table and chart'), 'title') + table + chart,
                   bg='<p:bg><p:bgPr><a:gradFill><a:gsLst><a:gs pos="0"><a:srgbClr val="FFFFFF"/></a:gs><a:gs pos="100000"><a:srgbClr val="DDEBF7"/></a:gs></a:gsLst><a:lin ang="5400000"/></a:gradFill></p:bgPr></p:bg>')
    s3 = slide_xml(sp(2, 'Title 1', 0, 0, 0, 0, para('Hidden slide'), 'title'), show=False)
    slides = [s1, s2, s3] + [slide_xml(sp(2, 'Title 1', 0, 0, 0, 0, para('Slide %d' % (i + 4)), 'title')) for i in range(n_extra)]
    pres = [XML, '<p:presentation xmlns:a="%s" xmlns:r="%s" xmlns:p="%s"><p:sldMasterIdLst><p:sldMasterId id="2147483648" r:id="rIdM"/></p:sldMasterIdLst><p:sldIdLst>' % (NS_A, NS_R, NS_P)]
    prels = [('rIdM', 'slideMaster', 'slideMasters/slideMaster1.xml'), ('rIdTh', 'theme', 'theme/theme1.xml')]
    parts = []
    ov = [('ppt/presentation.xml', PPT_CT), ('ppt/slideMasters/slideMaster1.xml', 'application/vnd.openxmlformats-officedocument.presentationml.slideMaster+xml'),
          ('ppt/slideLayouts/slideLayout1.xml', 'application/vnd.openxmlformats-officedocument.presentationml.slideLayout+xml'),
          ('ppt/theme/theme1.xml', 'application/vnd.openxmlformats-officedocument.theme+xml')]
    for i, s in enumerate(slides, 1):
        pres.append('<p:sldId id="%d" r:id="rIdS%d"/>' % (255 + i, i))
        prels.append(('rIdS%d' % i, 'slide', 'slides/slide%d.xml' % i))
        parts.append(('ppt/slides/slide%d.xml' % i, s))
        srels = [('rId1', 'slideLayout', '../slideLayouts/slideLayout1.xml')]
        if i == 1:
            srels += [('rIdImg', 'image', '../media/image1.png'), ('rIdN', 'notesSlide', '../notesSlides/notesSlide1.xml')]
        if i == 2:
            srels += [('rIdChart', 'chart', '../charts/chart1.xml')]
        parts.append(('ppt/slides/_rels/slide%d.xml.rels' % i, rels(srels)))
        ov.append(('ppt/slides/slide%d.xml' % i, 'application/vnd.openxmlformats-officedocument.presentationml.slide+xml'))
    pres.append('</p:sldIdLst><p:sldSz cx="%d" cy="%d"/><p:notesSz cx="6858000" cy="9144000"/>'
                '<p:defaultTextStyle><a:lvl1pPr><a:defRPr sz="1800"><a:solidFill><a:schemeClr val="tx1"/></a:solidFill><a:latin typeface="+mn-lt"/></a:defRPr></a:lvl1pPr></p:defaultTextStyle></p:presentation>' % (W, H))
    notes = (XML + '<p:notes xmlns:a="%s" xmlns:r="%s" xmlns:p="%s"><p:cSld><p:spTree><p:nvGrpSpPr><p:cNvPr id="1" name=""/><p:cNvGrpSpPr/><p:nvPr/></p:nvGrpSpPr><p:grpSpPr/>' % (NS_A, NS_R, NS_P)
             + sp(2, 'Notes', 0, 0, 0, 0, para('Speaker notes for slide one'), 'body') + '</p:spTree></p:cSld></p:notes>')
    write(os.path.join(out, path_name), [('[Content_Types].xml', types(ov)), ('_rels/.rels', rels([('rId1', 'officeDocument', 'ppt/presentation.xml')])),
                                         ('ppt/presentation.xml', ''.join(pres)), ('ppt/_rels/presentation.xml.rels', rels(prels)),
                                         ('ppt/slideMasters/slideMaster1.xml', master),
                                         ('ppt/slideMasters/_rels/slideMaster1.xml.rels', rels([('rId1', 'slideLayout', '../slideLayouts/slideLayout1.xml'), ('rId2', 'theme', '../theme/theme1.xml')])),
                                         ('ppt/slideLayouts/slideLayout1.xml', layout),
                                         ('ppt/slideLayouts/_rels/slideLayout1.xml.rels', rels([('rId1', 'slideMaster', '../slideMasters/slideMaster1.xml')])),
                                         ('ppt/theme/theme1.xml', THEME), ('ppt/media/image1.png', png(64, 32, (220, 60, 60))),
                                         ('ppt/notesSlides/notesSlide1.xml', notes)] + parts)


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    make_word(out)
    make_excel(out)
    make_powerpoint(out)
    make_powerpoint(out, 'many.pptx', 197)   # 200 slides
    if '--bomb' in sys.argv:
        make_bomb(out)
    print('fixtures written to', out)


if __name__ == '__main__':
    main()
