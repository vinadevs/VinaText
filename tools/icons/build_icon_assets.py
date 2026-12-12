"""Download, validate and deploy the icon assets of VinaText.

usage: python tools/icons/build_icon_assets.py <repo root> <cache dir> <deploy dir> [<deploy dir> ...]

- <cache dir> keeps the downloaded upstream files (they are untrusted input: validated before use).
- <deploy dir> is a Packages\\icons folder next to VinaText.exe (Release and Debug).
- writes src/IconCommandTable.inc (command name -> command ID, compile checked).
Sources (all fetched from the official repositories, pinned to the branch named below):
  Fluent UI System Icons (MIT)   https://github.com/microsoft/fluentui-system-icons
  Codicons (CC BY 4.0)           https://github.com/microsoft/vscode-codicons
  Material Icon Theme (MIT)      https://github.com/material-extensions/vscode-material-icon-theme
"""
import glob
import json
import os
import re
import shutil
import sys
import urllib.parse
import urllib.request

sys.path.insert(0, os.path.dirname(__file__))
from icon_map import COMMAND_ICONS, FOLDER_ICON_NAMES  # noqa: E402

FLUENT = 'https://raw.githubusercontent.com/microsoft/fluentui-system-icons/main/'
CODICONS = 'https://raw.githubusercontent.com/microsoft/vscode-codicons/main/'
MATERIAL = 'https://raw.githubusercontent.com/material-extensions/vscode-material-icon-theme/main/'
MAX_SVG_BYTES = 64 * 1024
FORBIDDEN = [r'<script', r'<foreignObject', r'<image\b', r'\bon\w+\s*=', r'javascript:', r'<!ENTITY', r'<!DOCTYPE']


def fetch(url, path):
    if os.path.exists(path):
        return open(path, 'rb').read() if os.path.getsize(path) else None
    os.makedirs(os.path.dirname(path), exist_ok=True)
    try:
        with urllib.request.urlopen(url, timeout=30) as r:
            data = r.read()
    except Exception:
        data = b''
    open(path, 'wb').write(data)
    return data or None


def validate_svg(data, name):
    if data is None:
        return 'missing upstream'
    if len(data) > MAX_SVG_BYTES:
        return 'larger than %d bytes' % MAX_SVG_BYTES
    text = data.decode('utf-8', errors='replace')
    if '<svg' not in text:
        return 'not an SVG'
    for pat in FORBIDDEN:
        if re.search(pat, text, re.I):
            return 'forbidden content %s' % pat
    for m in re.finditer(r'(?:xlink:)?href\s*=\s*"([^"]*)"', text):
        if not m.group(1).startswith('#'):
            return 'external reference %s' % m.group(1)
    if re.search(r'url\(\s*[^#)\s]', text):
        return 'external url()'
    return None


def fluent_url(name, variant):
    folder = ' '.join(w.capitalize() for w in name.split('_'))
    return FLUENT + 'assets/%s/SVG/ic_fluent_%s_20_%s.svg' % (urllib.parse.quote(folder), name, variant)


def parse_ts_entries(text, list_key):
    """entries { name: 'x', <list_key>: [...], light: true } of the Material icon tables"""
    entries = []
    for m in re.finditer(r"\{\s*name:\s*'([^']+)'(.*?)\}", text, re.S):
        name, body = m.group(1), m.group(2)
        if re.search(r'\bdisabled:\s*true', body):
            continue
        item = {'name': name, 'light': bool(re.search(r'\blight:\s*true', body))}
        for key in ('fileExtensions', 'fileNames', 'folderNames', 'ids'):
            km = re.search(key + r":\s*\[(.*?)\]", body, re.S)
            item[key] = re.findall(r"'([^']+)'", km.group(1)) if km else []
        entries.append(item)
    return entries


def main(root, cache, deploys):
    resource = open(os.path.join(root, 'src', 'Resource.h'), encoding='utf-8', errors='replace').read()
    defined = set(re.findall(r'^#define\s+(\w+)\s+\d+', resource, re.M))
    # standard MFC commands (ID_FILE_NEW, ID_EDIT_UNDO, ...) are defined in afxres.h
    afxres = glob.glob(os.path.join('C:' + os.sep, 'Program Files*', 'Microsoft Visual Studio', '*', '*', 'VC', 'Tools', 'MSVC', '*', 'atlmfc', 'include', 'afxres.h'))
    if afxres:
        defined |= set(re.findall(r'^#define\s+(ID_\w+)\s+0x[0-9A-Fa-f]+', open(afxres[0], encoding='latin-1').read(), re.M))
    else:
        print('NOTE afxres.h not found: standard MFC command names cannot be checked')
    problems = []

    # --- application icons
    themes = {'fluent-regular': {}, 'fluent-filled': {}, 'codicons': {}}
    files = {}  # deploy relative path -> bytes
    commands = {}
    for sid, fluent, codicon, cmds, role in COMMAND_ICONS:
        for c in cmds:
            if c not in defined:
                problems.append('%s: command %s is not defined in Resource.h' % (sid, c))
            else:
                commands.setdefault(c, sid)
        regular = fetch(fluent_url(fluent, 'regular'), os.path.join(cache, 'fluent', fluent + '_20_regular.svg'))
        err = validate_svg(regular, fluent)
        if err:
            problems.append('%s: fluent %s regular: %s' % (sid, fluent, err))
            continue
        files['fluent/%s_20_regular.svg' % fluent] = regular
        entry = {'source': 'fluent/%s_20_regular.svg' % fluent, 'colorRole': role}
        themes['fluent-regular'][sid] = entry
        filled = fetch(fluent_url(fluent, 'filled'), os.path.join(cache, 'fluent', fluent + '_20_filled.svg'))
        if validate_svg(filled, fluent) is None:
            files['fluent/%s_20_filled.svg' % fluent] = filled
            themes['fluent-filled'][sid] = {'source': 'fluent/%s_20_filled.svg' % fluent, 'colorRole': role}
        else:
            themes['fluent-filled'][sid] = dict(entry, note='no filled variant upstream: regular used')
        if codicon:
            data = fetch(CODICONS + 'src/icons/%s.svg' % codicon, os.path.join(cache, 'codicons', codicon + '.svg'))
            if validate_svg(data, codicon) is None:
                files['codicons/%s.svg' % codicon] = data
                themes['codicons'][sid] = {'source': 'codicons/%s.svg' % codicon, 'colorRole': role}
            else:
                problems.append('%s: codicon %s unavailable, Fluent fallback' % (sid, codicon))
                themes['codicons'][sid] = dict(entry, note='Fluent fallback')
        else:
            themes['codicons'][sid] = dict(entry, note='Fluent fallback')

    # --- file and folder icons (Material Icon Theme associations)
    tables = {}
    for t in ('fileIcons.ts', 'folderIcons.ts', 'languageIcons.ts'):
        data = fetch(MATERIAL + 'src/core/icons/' + t, os.path.join(cache, 'material', t))
        tables[t] = data.decode('utf-8') if data else ''
    file_entries = parse_ts_entries(tables['fileIcons.ts'], 'fileExtensions')
    folder_entries = parse_ts_entries(tables['folderIcons.ts'], 'folderNames')
    language_entries = parse_ts_entries(tables['languageIcons.ts'], 'ids')

    # languages and extensions known to VinaText
    lang_dir = os.path.join(deploys[0], '..', 'syntax', 'languages')
    our_ext, our_ids, our_names = set(), set(), set()
    for f in glob.glob(os.path.join(lang_dir, '*.json')):
        d = json.load(open(f, encoding='utf-8'))
        our_ids.add(d['id'])
        our_ext.update(e.lstrip('.').lower() for e in d.get('extensions', []))
        our_names.update(n.lower() for n in d.get('filenames', []))
    general_ext = {'png', 'jpg', 'jpeg', 'gif', 'bmp', 'ico', 'webp', 'tif', 'tiff', 'svg', 'mp3', 'wav', 'flac', 'ogg',
                   'm4a', 'mp4', 'avi', 'mkv', 'mov', 'wmv', 'webm', 'pdf', 'zip', '7z', 'rar', 'tar', 'gz', 'bz2', 'xz',
                   'exe', 'msi', 'dll', 'lib', 'so', 'bin', 'dat', 'iso', 'txt', 'log', 'csv', 'doc', 'docx', 'xls', 'xlsx',
                   'ppt', 'pptx', 'ttf', 'otf', 'woff', 'woff2', 'lock', 'pem', 'crt', 'key', 'url'}
    special_names = {'cmakelists.txt', 'dockerfile', 'makefile', 'package.json', 'cargo.toml', 'requirements.txt',
                     'readme.md', 'license', 'license.md', 'license.txt', '.gitignore', '.gitattributes', '.editorconfig',
                     'docker-compose.yml', 'docker-compose.yaml', 'tsconfig.json', '.npmrc', 'package-lock.json',
                     'cargo.lock', 'go.mod', 'go.sum', 'pyproject.toml', 'setup.py', 'pom.xml', 'build.gradle',
                     'jenkinsfile', '.env', 'changelog.md', 'contributing.md', 'authors', 'todo.md', 'vcpkg.json'}

    ext_map, name_map, lang_map, folder_map = {}, {}, {}, {}
    # icons that exist upstream (the "-open" folder variants and the root folder are generated by the Material
    # build and are not in the repository: the closed icon is used for both states)
    tree = fetch('https://api.github.com/repos/material-extensions/vscode-material-icon-theme/git/trees/main?recursive=1',
                 os.path.join(cache, 'material', 'tree.json'))
    upstream = {p['path'][6:-4] for p in json.loads(tree.decode('utf-8'))['tree']
                if p['path'].startswith('icons/') and p['path'].endswith('.svg')} if tree else set()
    needed = {'document', 'folder-base', 'folder-project', 'hex', 'exe', 'image', 'audio', 'video', 'pdf', 'zip'}
    light_variants = set()
    for e in file_entries:
        for ext in e['fileExtensions']:
            ext = ext.lower()
            if (ext in our_ext or ext in general_ext) and ext not in ext_map:
                ext_map[ext] = e['name']
                needed.add(e['name'])
                if e['light']:
                    light_variants.add(e['name'])
        for n in e['fileNames']:
            n = n.lower()
            if (n in special_names or n in our_names) and n not in name_map:
                name_map[n] = e['name']
                needed.add(e['name'])
                if e['light']:
                    light_variants.add(e['name'])
    for e in language_entries:
        for i in e['ids']:
            if i in our_ids and i not in lang_map:
                lang_map[i] = e['name']
                needed.add(e['name'])
                if e['light']:
                    light_variants.add(e['name'])
    wanted_folders = set(FOLDER_ICON_NAMES)
    for e in folder_entries:
        if e['name'] in wanted_folders:
            for n in e['folderNames']:
                folder_map.setdefault(n.lower(), e['name'])
            needed.add(e['name'])
    material_icons = {}
    for name in sorted(needed):
        if upstream and name not in upstream:
            problems.append('material %s: not in the upstream icon set (association dropped)' % name)
            continue
        for variant in ([name, name + '_light'] if name in light_variants else [name]):
            if upstream and variant not in upstream:
                continue
            data = fetch(MATERIAL + 'icons/%s.svg' % variant, os.path.join(cache, 'material', 'icons', variant + '.svg'))
            err = validate_svg(data, variant)
            if err:
                if variant == name:
                    problems.append('material %s: %s' % (variant, err))
                continue
            files['material/%s.svg' % variant] = data
            material_icons[variant] = 'material/%s.svg' % variant
    # drop associations whose icon is unavailable
    ext_map = {k: v for k, v in ext_map.items() if v in material_icons}
    name_map = {k: v for k, v in name_map.items() if v in material_icons}
    lang_map = {k: v for k, v in lang_map.items() if v in material_icons}
    folder_map = {k: v for k, v in folder_map.items() if v in material_icons}

    file_theme = {
        'schemaVersion': 1, 'id': 'material', 'displayName': 'Material File Icons',
        'source': 'Material Icon Theme (MIT) associations: fileIcons.ts, folderIcons.ts, languageIcons.ts',
        'defaultFile': 'document', 'binaryFile': 'hex', 'defaultFolder': 'folder-base', 'rootFolder': 'folder-project',
        'icons': {k: material_icons[k] for k in sorted(material_icons)},
        'lightVariants': sorted(v for v in light_variants if v + '_light' in material_icons),
        'fileNames': dict(sorted(name_map.items())), 'fileExtensions': dict(sorted(ext_map.items())),
        'languageIds': dict(sorted(lang_map.items())), 'folderNames': dict(sorted(folder_map.items())),
    }

    # --- licenses
    licenses = {
        'fluentui-system-icons-LICENSE.txt': FLUENT + 'LICENSE',
        'vscode-codicons-LICENSE.txt': CODICONS + 'LICENSE',
        'vscode-codicons-LICENSE-CODE.txt': CODICONS + 'LICENSE-CODE',
        'material-icon-theme-LICENSE.txt': MATERIAL + 'LICENSE',
    }
    for name, url in licenses.items():
        data = fetch(url, os.path.join(cache, 'licenses', name))
        if not data:
            problems.append('license %s could not be downloaded' % name)
        else:
            files['licenses/' + name] = data

    files['licenses/NOTICE.txt'] = '''VinaText uses the following third-party icons (unmodified SVG files; monochrome icons are recolored at run time).

Fluent UI System Icons
  Copyright (c) Microsoft Corporation. Licensed under the MIT License (fluentui-system-icons-LICENSE.txt).
  https://github.com/microsoft/fluentui-system-icons

Codicons (Visual Studio Code icons)
  Copyright (c) Microsoft Corporation. Icons licensed under the Creative Commons Attribution 4.0 International
  License (CC BY 4.0, vscode-codicons-LICENSE.txt); source code under the MIT License (vscode-codicons-LICENSE-CODE.txt).
  https://github.com/microsoft/vscode-codicons

Material Icon Theme
  Copyright (c) Material Extensions contributors (formerly Philipp Kief). Licensed under the MIT License
  (material-icon-theme-LICENSE.txt). File and folder icons and their file name / extension associations.
  https://github.com/material-extensions/vscode-material-icon-theme

The icons are used as icons only; no Microsoft product logo or branding is used.
'''.replace('\n', '\r\n').encode('utf-8')

    meta = {
        'fluent-regular': ('Fluent Modern', 'Microsoft Fluent UI System Icons, regular 20 px (MIT)'),
        'fluent-filled': ('Fluent Filled', 'Microsoft Fluent UI System Icons, filled 20 px where available (MIT)'),
        'codicons': ('Codicons', 'Visual Studio Code Codicons (CC BY 4.0); Fluent regular where no Codicon fits'),
    }
    for tid, icons in themes.items():
        doc = {'schemaVersion': 1, 'id': tid, 'displayName': meta[tid][0], 'description': meta[tid][1],
               'fallbackTheme': None if tid == 'fluent-regular' else 'fluent-regular',
               'commands': {c: s for c, s in sorted(commands.items())}, 'icons': icons}
        files['themes/%s.json' % tid] = json.dumps(doc, indent=1).encode('utf-8')
    files['file-themes/material.json'] = json.dumps(file_theme, indent=1).encode('utf-8')

    for d in deploys:
        if os.path.isdir(d):
            shutil.rmtree(d)
        for rel, data in files.items():
            p = os.path.join(d, rel)
            os.makedirs(os.path.dirname(p), exist_ok=True)
            open(p, 'wb').write(data)

    inc = ['// generated by tools/icons/build_icon_assets.py: command names used by the icon themes', '']
    for c in sorted(commands):
        inc.append('{ "%s", %s },' % (c, c))
    open(os.path.join(root, 'src', 'IconCommandTable.inc'), 'w', encoding='utf-8', newline='\r\n').write('\n'.join(inc) + '\n')

    print('application icons: %d semantic ids, %d commands' % (len(COMMAND_ICONS), len(commands)))
    print('file icons: %d icons, %d extensions, %d file names, %d language ids, %d folder names'
          % (len(material_icons), len(ext_map), len(name_map), len(lang_map), len(folder_map)))
    print('deployed %d files to %d folder(s)' % (len(files), len(deploys)))
    for p in problems:
        print('NOTE', p)


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2], sys.argv[3:])
