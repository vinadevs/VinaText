"""build_templates.py: makes the built-in prompt templates (.vtemplate) from their sources.

usage: python tools/prompts/build_templates.py           (writes Packages/prompt-templates of the Release and Debug folders)
       python tools/prompts/build_templates.py --check   (writes nothing; fails when the files are not up to date)

Source: tools/prompts/templates/NN-category.txt, UTF-8, one file for each category:

  # Category name
  V text                      a line of the review section of every template of the category (medical, legal, ...)
  = Template name | tag, tag
  d description
  r who the model is to be
  t the task; {{field}} uses a field. Several t lines are several paragraphs
  s Section title             a section with the fields that follow
  f id* Label | type | options, columns or details | ...      * = required
  g Label / end               a collapsible group of fields
  c rule                      a line of "Requirements"
  o part: what it holds       a numbered part of "Output structure"
  v text                      a line of the review section of this template

Types: text multi num drop sel check radio slider date file folder code list table
Details of a field, each after a "|":
  a; b; c     options (drop, sel, radio) or columns (table)       =value      default
  ?text       tooltip            >text     placeholder            #1..10      range, length or number of items (#1..10/2: step)
  @id=value   shown only if      @id       shown if not empty     @id!=value  @id~value (contains)
  %sql        language of code   /regex/ message                  the text must match
"""
import json
import os
import re
import shutil
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
SOURCE = os.path.join(ROOT, 'tools', 'prompts', 'templates')
TARGETS = [os.path.join(ROOT, 'bin', 'x64', c, 'Packages', 'prompt-templates') for c in ('Release', 'Debug')]
TYPES = dict(text='text', multi='multiline', num='number', drop='dropdown', sel='multiselect', check='checkbox', radio='radio', slider='slider',
             date='date', file='file', folder='folder', code='code', list='list', table='table')


def slug(s):
    return re.sub(r'[^a-z0-9]+', '-', s.lower()).strip('-')


def number(s):
    v = float(s)
    return int(v) if v == int(v) else v


class Bad(Exception):
    pass


def field(line):
    parts = [p.strip() for p in line.split(' | ')]
    m = re.match(r'([a-z][a-z0-9_]*)(\*?) (.+)$', parts[0])
    if not m or len(parts) < 2 or parts[1] not in TYPES:
        raise Bad('not a field: ' + line)
    f = dict(id=m.group(1), label=m.group(3), type=TYPES[parts[1]])
    if m.group(2): f['required'] = True
    t = f['type']
    for p in parts[2:]:
        if p.startswith('='):
            v = p[1:]
            if t in ('number', 'slider'): v = number(v)
            elif t == 'checkbox': v = v == 'yes'
            elif t in ('multiselect', 'list'): v = [x.strip() for x in v.split(';')]
            f['default'] = v
        elif p.startswith('?'): f['tooltip'] = p[1:]
        elif p.startswith('>'): f['placeholder'] = p[1:]
        elif p.startswith('%'): f['language'] = p[1:]
        elif p.startswith('#'):
            m = re.match(r'#(-?[\d.]*?)\.\.(-?[\d.]*)(?:/([\d.]+))?$', p)
            if not m: raise Bad('not a range: ' + p)
            names = ('min', 'max') if t in ('number', 'slider') else ('minItems', 'maxItems') if t in ('list', 'table', 'multiselect') else ('minLength', 'maxLength')
            for name, v in zip(names, m.groups()):
                if v: f[name] = number(v)
            if m.group(3): f['step'] = number(m.group(3))
        elif p.startswith('@'):
            m = re.match(r'@([a-z0-9_]+)(?:(!=|=|~)(.+))?$', p)
            if not m: raise Bad('not a condition: ' + p)
            c = dict(field=m.group(1), op={'=': 'equals', '!=': 'notEquals', '~': 'contains', None: 'notEmpty'}[m.group(2)])
            if m.group(3): c['value'] = {'yes': 'true', 'no': 'false'}.get(m.group(3), m.group(3))
            f['visibleIf'] = c
        elif p.startswith('/'):
            m = re.match(r'/(.+)/ (.+)$', p)
            if not m: raise Bad('not a pattern: ' + p)
            f['pattern'], f['patternMessage'] = m.groups()
        elif t == 'table': f['columns'] = [x.strip() for x in p.split(';')]
        elif t in ('dropdown', 'multiselect', 'radio'): f['options'] = [x.strip() for x in p.split(';')]
        else: raise Bad('unknown detail: ' + p)
    return f


def parse(path):
    """-> category, [template]"""
    category, shared, found = '', [], []
    t = group = None
    for n, line in enumerate(open(path, encoding='utf-8').read().split('\n'), 1):
        line = line.strip()
        if not line: continue
        try:
            key, _, rest = line.partition(' ')
            rest = rest.strip()
            if key == '#': category = rest
            elif key == 'V': shared.append(rest)
            elif key == '=':
                name, _, tags = rest.partition('|')
                t = dict(name=name.strip(), tags=[x.strip() for x in tags.split(',') if x.strip()], d='', r='', t=[], s=[], c=[], o=[], v=[], line=n)
                group = None
                found.append(t)
            elif t is None: raise Bad('no template yet')
            elif key in ('d', 'r'): t[key] = rest
            elif key in ('t', 'c', 'o', 'v'): t[key].append(rest)
            elif key == 's': t['s'].append(dict(title=rest, fields=[])); group = None
            elif key == 'g':
                group = dict(id=slug(rest).replace('-', '_') + '_group', label=rest, type='group', collapsed=True, fields=[])
                t['s'][-1]['fields'].append(group)
            elif key == 'end': group = None
            elif key == 'f': (group or t['s'][-1])['fields'].append(field(rest))
            else: raise Bad('unknown line: ' + line)
        except (Bad, IndexError, ValueError) as e:
            raise SystemExit('%s:%d: %s' % (os.path.basename(path), n, e))
    return category, shared, found


def build(category, shared, t):
    folder = slug(category)
    sections = [dict(id='role', title='Role', body=t['r']),
                dict(id='task', title='Task', required=True, body='\n\n'.join(t['t']))]
    for s in t['s']:
        sections.append(dict(id=slug(s['title']).replace('-', '_'), title=s['title'], fields=s['fields']))
    sections.append(dict(id='requirements', title='Requirements', body='\n'.join('- ' + c for c in t['c'])))
    parts = []
    for i, o in enumerate(t['o'], 1):
        name, _, what = o.partition(': ')
        parts.append('%d. **%s**%s' % (i, name, ': ' + what if what else ''))
    sections.append(dict(id='output_structure', title='Output structure', body='Answer in {{output_language}} with these parts, in this order:\n\n' + '\n'.join(parts)))
    if shared or t['v']:
        sections.append(dict(id='limits_and_review', title='Assumptions, limits and professional review', required=True, body='\n'.join('- ' + v for v in t['v'] + shared)))
    return dict(format='vinatext-prompt-template', formatVersion=1, id='%s/%s' % (folder, slug(t['name'])), version='1.0', name=t['name'], category=category,
                description=t['d'], author='vinadevs', tags=t['tags'],
                variables=[dict(name='output_language', value='English', description='The language of the answer')], sections=sections)


def main():
    files, problems = {}, []
    for name in sorted(os.listdir(SOURCE)):
        if not name.endswith('.txt'): continue
        category, shared, found = parse(os.path.join(SOURCE, name))
        for t in found:
            where = '%s:%d %s' % (name, t['line'], t['name'])
            for key, least in (('d', 1), ('r', 1), ('t', 1), ('s', 1), ('c', 2), ('o', 3), ('tags', 2)):
                if len(t[key]) < least: problems.append('%s: not enough "%s"' % (where, key))
            j = build(category, shared, t)
            titles = [x['title'] for x in j['sections']]
            if len(set(titles)) != len(titles): problems.append(where + ': two sections have the same title')
            path = '%s/%s.vtemplate' % (name[:-4], slug(t['name']))
            if path in files: problems.append(where + ': the name is used twice')
            files[path] = json.dumps(j, ensure_ascii=False, indent=1) + '\n'
        print('%-40s %d' % (category, len(found)))
    print('%d templates' % len(files))
    if problems: raise SystemExit('\n'.join(problems))
    for target in TARGETS:
        if '--check' in sys.argv:
            have = {}
            for d, _, fs in os.walk(target):
                for f in fs: have[os.path.relpath(os.path.join(d, f), target).replace('\\', '/')] = open(os.path.join(d, f), encoding='utf-8', newline='').read().replace('\r\n', '\n')
            if have != files: raise SystemExit('%s is not up to date: run tools/prompts/build_templates.py' % target)
            continue
        shutil.rmtree(target, ignore_errors=True)
        for path, text in files.items():
            p = os.path.join(target, *path.split('/'))
            os.makedirs(os.path.dirname(p), exist_ok=True)
            open(p, 'w', encoding='utf-8', newline='\n').write(text)


if __name__ == '__main__':
    main()
