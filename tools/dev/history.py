#!/usr/bin/env python3
"""Keeps the history of every version in one place (docs/history/versions.json) and writes the pages
made from it:

    python3 tools/dev/history.py            # writes docs/HISTORY.md, docs/HISTORIQUE.md and the list
                                            # at the top of CHANGELOG.md
    python3 tools/dev/history.py --tag      # the tag of the version set in CMakeLists.txt
    python3 tools/dev/history.py --check    # changes nothing; an error when a page is not up to date, a
                                            # version lacks its entry or its changelog section, or a
                                            # link between the documents is broken (tools/tests/run.sh)

The releases pages are made from the same entries by tools/dev/release_pages.py.
"""
import json
import os
import re
import subprocess
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
REPO = 'LouisF37/VitaMoon'
WEB = 'https://github.com/' + REPO
MONTHS = {
    'en': ['January', 'February', 'March', 'April', 'May', 'June', 'July', 'August', 'September', 'October',
           'November', 'December'],
    'fr': ['janvier', 'février', 'mars', 'avril', 'mai', 'juin', 'juillet', 'août', 'septembre', 'octobre',
           'novembre', 'décembre'],
}
WORDS = {
    'en': {'head': '| Version | Date | In a word |', 'then': 'What it showed', 'notes': 'full notes', 'get': 'download',
           'code': 'code changes', 'final': 'final', 'colon': ':'},
    'fr': {'head': '| Version | Date | En un mot |', 'then': 'Ce qu\'elle a montré', 'notes': 'notes complètes',
           'get': 'télécharger', 'code': 'changements du code', 'final': 'finale', 'colon': ' :'},
}
# The subject of each family of versions, for the headings.
FAMILIES = {
    '2.1': {'en': 'finished, and at your hand', 'fr': 'finie, et à sa main'},
    '2.0': {'en': 'one app from end to end', 'fr': 'une appli d\'un seul tenant'},
    '1.7': {'en': 'the decoder', 'fr': 'le décodeur'},
    '1.6': {'en': 'away from home, and measuring', 'fr': 'loin de chez soi, et mesurer'},
    '1.5': {'en': 'the new home screen', 'fr': 'le nouvel accueil'},
    '1.1': {'en': 'towards the new home screen', 'fr': 'vers le nouvel accueil'},
    '1.0': {'en': 'an app of its own', 'fr': 'une appli à part entière'},
}
FIRST = 'legacy/vita-moonlight-0.13.2'


def path(*parts):
    return os.path.join(ROOT, *parts)


def read(name):
    with open(path(name), encoding='utf-8') as f:
        return f.read()


def load():
    """Every version, the oldest first."""
    return json.loads(read('docs/history/versions.json'))


def is_final(version):
    return '-' not in version


def family(version):
    return '.'.join(version.split('.')[:2])


def date_text(iso, lang):
    y, m, d = (int(p) for p in iso.split('-'))
    return '%d%s %s %d' % (d, 'er' if lang == 'fr' and d == 1 else '', MONTHS[lang][m - 1], y)


def heading(entry):
    return '%s "%s" (%s)' % (entry['version'], entry['name'], entry['date'])


def anchor(text):
    """The anchor GitHub gives to a heading."""
    return re.sub(r'[^\w\- ]', '', text.lower()).replace(' ', '-')


def changelog_section(version):
    m = re.search(r'^## %s(?=[ \t]|$)[^\n]*\n(.*?)(?=^## |\Z)' % re.escape(version), read('CHANGELOG.md'), re.M | re.S)
    return m.group(1).strip() if m else None


def release_link(version):
    return '%s/releases/tag/v%s' % (WEB, version)


def compare_link(entries, i):
    before = 'v' + entries[i - 1]['version'] if i else FIRST
    return '%s/compare/%s...v%s' % (WEB, before, entries[i]['version'])


def table(entries, lang):
    w = WORDS[lang]
    lines = [w['head'], '|---|---|---|']
    for e in reversed(entries):
        name = '**%s**' % e['version'] if is_final(e['version']) else e['version']
        lines.append('| [%s](#%s) | %s | %s |' % (name, anchor(entry_title(e, lang)), date_text(e['date'], lang),
                                                 e['title'][lang]))
    return '\n'.join(lines)


def entry_title(e, lang):
    return '%s%s %s' % (e['version'], WORDS[lang]['colon'], e['title'][lang])


def versions(entries, lang):
    w = WORDS[lang]
    out, last = [], None
    for i in reversed(range(len(entries))):
        e = entries[i]
        if family(e['version']) != last:
            last = family(e['version'])
            out.append('### %s "%s"%s %s\n' % (last, e['name'], w['colon'], FAMILIES[last][lang]))
        out.append('#### %s\n' % entry_title(e, lang))
        links = ['[%s](%s)' % (w['get'], release_link(e['version'])),
                 '[%s](../CHANGELOG.md#%s)' % (w['notes'], anchor(heading(e))),
                 '[%s](%s)' % (w['code'], compare_link(entries, i))]
        kind = ' · **%s**' % w['final'] if is_final(e['version']) else ''
        out.append('%s%s · %s\n' % (date_text(e['date'], lang), kind, ' · '.join(links)))
        out.append(e['brought'][lang] + '\n')
        if e['learned'][lang]:
            out.append('**%s%s** %s\n' % (w['then'], w['colon'], e['learned'][lang]))
    return '\n'.join(out).rstrip('\n')


def changelog_list(entries):
    """One line per family, every version a link to its section."""
    lines, last = [], None
    for e in reversed(entries):
        link = '[%s](#%s)' % (e['version'], anchor(heading(e)))
        if family(e['version']) != last:
            last = family(e['version'])
            lines.append('- **%s** "%s": %s' % (last, e['name'], link))
        else:
            lines[-1] += ', ' + link
    return '\n'.join(lines)


def between(text, mark, content, where):
    pattern = re.compile(r'(<!-- %s -->\n).*?(<!-- /%s -->)' % (mark, mark), re.S)
    if len(pattern.findall(text)) != 1:
        sys.exit('%s: the marks <!-- %s --> are missing' % (where, mark))
    return pattern.sub(lambda m: m.group(1) + content + '\n' + m.group(2), text)


def pages(entries):
    out = {}
    for name, lang in (('docs/HISTORY.md', 'en'), ('docs/HISTORIQUE.md', 'fr')):
        text = between(read(name), 'table', table(entries, lang), name)
        out[name] = between(text, 'versions', versions(entries, lang), name)
    out['CHANGELOG.md'] = between(read('CHANGELOG.md'), 'versions', changelog_list(entries), 'CHANGELOG.md')
    return out


def version_tags():
    """The tags of the versions, when this copy of the repository has them."""
    got = subprocess.run(['git', '-C', ROOT, 'tag', '-l', 'v*'], capture_output=True, text=True)
    return got.stdout.split() if got.returncode == 0 else []


def current_version():
    text = read('CMakeLists.txt')
    v = {k: re.search(r'^set\(VERSION_%s\s+"([^"]*)"\)' % k, text, re.M).group(1)
         for k in ('MAJOR', 'MINOR', 'PATCH', 'LABEL')}
    return '%s.%s.%s' % (v['MAJOR'], v['MINOR'], v['PATCH']) + ('-' + v['LABEL'] if v['LABEL'] else '')


def problems(entries):
    known = [e['version'] for e in entries]
    changelog = read('CHANGELOG.md')
    out = ['%s: in versions.json twice' % v for v in set(known) if known.count(v) > 1]
    for v in sorted({t[1:] for t in version_tags()} | {current_version()}):
        if v not in known:
            out.append('%s: no entry in docs/history/versions.json' % v)
    for i, e in enumerate(entries):
        if '\n## %s\n' % heading(e) not in changelog:
            out.append('%s: no "## %s" in CHANGELOG.md' % (e['version'], heading(e)))
        for field in ('title', 'brought', 'learned'):
            # What a version showed is only known once the next one is there.
            if field == 'learned' and i == len(entries) - 1:
                continue
            for lang in ('en', 'fr'):
                if not e[field].get(lang):
                    out.append('%s: "%s" is empty (%s)' % (e['version'], field, lang))
    for m in re.finditer(r'^## (\S+) "', changelog, re.M):
        if m.group(1) not in known:
            out.append('%s: in CHANGELOG.md but not in versions.json' % m.group(1))
    return out


def anchors(name):
    out = set()
    for m in re.finditer(r'^#{1,6} (.+)$', read(name), re.M):
        out.add(anchor(re.sub(r'\[([^\]]+)\]\([^)]+\)', r'\1', m.group(1)).replace('*', '').replace('`', '').strip()))
    return out


def broken_links():
    """The links between the documents that lead nowhere: a file, or a heading, that is not there."""
    names = [n for n in os.listdir(ROOT) if n.endswith('.md')]
    for folder in ('docs', os.path.join('third_party', 'patches')):
        for base, _, files in os.walk(path(folder)):
            names += [os.path.relpath(os.path.join(base, f), ROOT) for f in files if f.endswith('.md')]
    out = []
    for name in sorted(names):
        text = read(name)
        links = re.findall(r'\]\(([^)\s]+)\)', text) + re.findall(r'(?:src|srcset|href)="([^"]+)"', text)
        for link in links:
            # Pages of GitHub itself, written from the front page.
            if re.match(r'(https?:|mailto:|\.\./\.\./(releases|issues|actions|tree))', link):
                continue
            file, _, part = link.partition('#')
            target = os.path.normpath(os.path.join(os.path.dirname(name), file)) if file else name
            if not os.path.exists(path(target)):
                out.append('%s: %s does not exist' % (name, link))
            elif part and target.endswith('.md') and part not in anchors(target):
                out.append('%s: no heading for %s' % (name, link))
    return out


def main():
    if '--tag' in sys.argv:
        print('v' + current_version())
        return 0
    entries = load()
    errors = problems(entries)
    made = pages(entries)
    if '--check' in sys.argv:
        errors += ['%s: not up to date, run python3 tools/dev/history.py' % name
                   for name, text in made.items() if text != read(name)]
        errors += broken_links()
    else:
        for name, text in made.items():
            with open(path(name), 'w', encoding='utf-8') as f:
                f.write(text)
    for e in errors:
        print(e)
    print('history: %d versions, %d errors' % (len(entries), len(errors)))
    return 1 if errors else 0


if __name__ == '__main__':
    sys.exit(main())
