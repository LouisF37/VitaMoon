#!/usr/bin/env python3
"""Keeps the Releases page of GitHub as docs/history/versions.json and CHANGELOG.md say it: one page per
version, betas included (marked "Pre-release"), each with what it brought, what its tests showed, links to
the versions around it, its full notes and its files.

    python3 tools/dev/release_pages.py                      # says what would change, changes nothing
    python3 tools/dev/release_pages.py --apply              # what CI runs after each version
    ... --files v2.0.0-beta.1 a.vpk b.elf.xz                # the files of a version just built

The VPK of a version without its page yet comes from the files given, from the development build
(build-main), where the betas waited until 2.0, or from the zip of betas on a final release. Each upload
is read back and compared (SHA-256) before the copy on the development build is removed. No version, tag
or zip is ever deleted. Needs the GitHub CLI (`gh`), with GH_TOKEN in CI.
"""
import argparse
import hashlib
import io
import json
import os
import re
import subprocess
import sys
import tempfile
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import history

DEV_BUILD = 'build-main'
# Pages that are not a version of VitaMoon.
OTHER_PAGES = {
    'sdk-export': ('Not a version: the Vita SDK used by the builds',
                   'A copy of the public Vita SDK, as the automatic builds use it, to compile VitaMoon elsewhere with '
                   'the same tools. Nothing to install on a Vita here: the versions of VitaMoon are the other pages.'),
}


def gh(*args, binary=False):
    out = subprocess.run(['gh'] + list(args), capture_output=True)
    if out.returncode != 0:
        sys.exit('gh %s: %s' % (' '.join(args)[:200], out.stderr.decode('utf-8', 'replace').strip()))
    return out.stdout if binary else out.stdout.decode('utf-8')


def api(repo, path, method='GET', body=None):
    args = ['api', '-X', method, 'repos/%s/%s' % (repo, path)]
    if body is None:
        out = gh(*args)
    else:
        with tempfile.NamedTemporaryFile('w', suffix='.json', encoding='utf-8', delete=False) as f:
            json.dump(body, f)
        try:
            out = gh(*(args + ['--input', f.name]))
        finally:
            os.unlink(f.name)
    return json.loads(out) if out.strip() else None


def releases(repo):
    pages = json.loads(gh('api', '--paginate', '--slurp', 'repos/%s/releases?per_page=100' % repo))
    return {r['tag_name']: r for page in pages for r in page}


def download(repo, asset):
    return gh('api', '-H', 'Accept: application/octet-stream', 'repos/%s/releases/assets/%d' % (repo, asset['id']),
              binary=True)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def upload(repo, release, name, data):
    with tempfile.TemporaryDirectory() as folder:
        file = os.path.join(folder, name)
        with open(file, 'wb') as f:
            f.write(data)
        asset = json.loads(gh('api', '-X', 'POST', '-H', 'Content-Type: application/octet-stream', '--input', file,
                              'https://uploads.github.com/repos/%s/releases/%d/assets?name=%s' % (repo, release['id'], name)))
    if sha(download(repo, asset)) != sha(data):
        sys.exit('%s: the file read back from GitHub differs from the one sent' % name)
    return asset


def same_text(text):
    """GitHub may give a text back with other line ends."""
    return (text or '').replace('\r\n', '\n').strip()


def vpk_name(entry):
    """The name the file was first published under."""
    return entry.get('file', 'vitamoon-v%s.vpk' % entry['version'])


def title(entry):
    return 'VitaMoon %s: %s' % (entry['version'], entry['title']['en'])


def unwrap(text):
    """One line per paragraph or list item: GitHub shows every line break of a release's text."""
    out, code = [], False
    for line in text.split('\n'):
        if line.startswith('```'):
            code = not code
        starts = re.match(r'\s*([-*|>#]|\d+\.|```|<)', line) or not line.strip()
        if code or starts or not out or not out[-1].strip() or re.match(r'\s*(#|\||```)', out[-1]):
            out.append(line)
        else:
            out[-1] += ' ' + line.strip()
    return '\n'.join(out)


def absolute(section, tag):
    """The links of the changelog to the repository's files, from the Releases page."""
    base = '%s/blob/%s/' % (history.WEB, tag)
    return re.sub(r'\]\((?!https?://|#)([^)]+)\)', lambda m: '](' + base + m.group(1) + ')', section)


def body(entries, i, has_zip=False):
    e = entries[i]
    tag = 'v' + e['version']
    link = lambda v, text: '[%s](%s)' % (text, history.release_link(v))
    around = []
    if i > 0:
        around.append(link(entries[i - 1]['version'], '\u2190 ' + entries[i - 1]['version']))
    if i + 1 < len(entries):
        around.append(link(entries[i + 1]['version'], entries[i + 1]['version'] + ' \u2192'))
    around.append('[The whole journey](%s/blob/main/docs/HISTORY.md)' % history.WEB)
    around.append('[Le parcours en fran\u00e7ais](%s/blob/main/docs/HISTORIQUE.md)' % history.WEB)
    if history.is_final(e['version']):
        kind = 'final version'
    else:
        kind = 'to try' if i + 1 == len(entries) else 'kept for the record'
    parts = ['"%s" \u00b7 %s \u00b7 %s' % (e['name'], history.date_text(e['date'], 'en'), kind), ' \u00b7 '.join(around),
             '**What it brought.** ' + e['brought']['en']]
    if e['learned']['en']:
        parts.append('**What it showed.** ' + e['learned']['en'])
    parts.append('**To install it**: copy `%s` to the Vita and open it with VitaShell. It installs next to '
                 'Moonlight, without changing it.' % vpk_name(e))
    if has_zip:
        parts.append('The zip holds the betas of this version as they were first published, with their notes and figures. '
                     'Each beta also has its own page.')
    parts.append('<details%s><summary>Full notes</summary>\n\n%s\n\n</details>'
                 % (' open' if i + 1 == len(entries) else '', unwrap(absolute(history.changelog_section(e['version']), tag))))
    # What the app itself shows before it updates (src/update_logic.h), in its three languages; the
    # page does not show it.
    for language in ('en', 'fr', 'es'):
        if e['brought'].get(language):
            parts.append('<!-- vitamoon:%s %s -->' % (language, e['brought'][language].replace('--', '\u2013')))
    return '\n\n'.join(parts) + '\n'


class Sources:
    """Where the VPK of a version can be found."""

    def __init__(self, repo, pages, given):
        self.repo, self.pages, self.given = repo, pages, given
        self.zips = {}
        dev = pages.get(DEV_BUILD, {'assets': []})
        self.parked = {a['name']: a for a in dev['assets']}

    def from_zips(self, tag, name):
        for final, page in self.pages.items():
            for a in page['assets']:
                if a['name'] == 'vitamoon-%s-betas.zip' % final:
                    if final not in self.zips:
                        self.zips[final] = zipfile.ZipFile(io.BytesIO(download(self.repo, a)))
                    folder = [n for n in self.zips[final].namelist() if n.startswith(tag + '/') and n.endswith('.vpk')]
                    if folder:
                        return self.zips[final].read(folder[0])
        return None

    def files(self, entry):
        """The files a page should have: name -> function giving its content."""
        out, tag = {}, 'v' + entry['version']
        for file in self.given.get(tag, []):
            out[os.path.basename(file)] = lambda file=file: open(file, 'rb').read()
        name = vpk_name(entry)
        if name not in out:
            if name in self.parked:
                out[name] = lambda: download(self.repo, self.parked[name])
            else:
                out[name] = lambda: self.from_zips(tag, name)
        return out


def sync_version(repo, entries, i, pages, sources, latest, apply):
    e = entries[i]
    tag = 'v' + e['version']
    page = pages.get(tag)
    has_zip = bool(page) and any(a['name'].endswith('-betas.zip') for a in page['assets'])
    wanted = {'name': title(e), 'body': body(entries, i, has_zip), 'prerelease': not history.is_final(e['version']),
              'make_latest': 'true' if e['version'] == latest else 'false'}
    if page is None:
        print('%s: new page' % tag)
        if apply:
            page = api(repo, 'releases', 'POST', dict(wanted, tag_name=tag))
            pages[tag] = page
    elif (page['name'], same_text(page['body']), page['prerelease']) != (wanted['name'], same_text(wanted['body']), wanted['prerelease']):
        print('%s: page rewritten' % tag)
        if apply:
            api(repo, 'releases/%d' % page['id'], 'PATCH', wanted)
    there = {a['name'] for a in page['assets']} if page else set()
    for name, content in sources.files(e).items():
        if name in there:
            continue
        data = content()
        if data is None:
            sys.exit('%s: %s not found anywhere' % (tag, name))
        print('%s: %s added (%d bytes, SHA-256 %s)' % (tag, name, len(data), sha(data)[:16]))
        if apply:
            upload(repo, page, name, data)
            there.add(name)
    # On its own page, checked: the copy that waited on the development build can go.
    name = vpk_name(e)
    if name in sources.parked and (name in there or not apply):
        print('%s: %s no longer on %s' % (tag, name, DEV_BUILD))
        if apply:
            api(repo, 'releases/assets/%d' % sources.parked[name]['id'], 'DELETE')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--repo', default=history.REPO)
    ap.add_argument('--files', nargs='+', action='append', default=[], metavar='TAG FILE',
                    help='a tag, then the files of that version')
    ap.add_argument('--apply', action='store_true', help='change GitHub (otherwise only say what would change)')
    args = ap.parse_args()

    entries = history.load()
    pages = releases(args.repo)
    given = {f[0]: f[1:] for f in args.files}
    sources = Sources(args.repo, pages, given)
    tags = {r['ref'].split('/')[-1] for r in api(args.repo, 'git/matching-refs/tags/v')}
    finals = [e['version'] for e in entries if history.is_final(e['version']) and 'v' + e['version'] in tags]
    for i, e in enumerate(entries):
        if 'v' + e['version'] not in tags:
            print('v%s: not published yet' % e['version'])
            continue
        sync_version(args.repo, entries, i, pages, sources, finals[-1] if finals else None, args.apply)
    for tag, (name, text) in OTHER_PAGES.items():
        page = pages.get(tag)
        if page and (page['name'], same_text(page['body'])) != (name, text):
            print('%s: page rewritten' % tag)
            if args.apply:
                api(args.repo, 'releases/%d' % page['id'], 'PATCH', {'name': name, 'body': text, 'prerelease': True})
    print('done' if args.apply else 'nothing changed on GitHub (add --apply)')


if __name__ == '__main__':
    main()
