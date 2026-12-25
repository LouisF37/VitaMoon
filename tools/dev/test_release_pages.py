"""tools/dev/release_pages.py against an imitation of GitHub, kept in memory."""
import io
import json
import os
import re
import sys
import tempfile
import unittest
import zipfile
from unittest import mock

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import history
import release_pages


class FakeGitHub:
    """Answers the calls that release_pages.gh() makes."""

    def __init__(self, tags):
        self.tags, self.releases, self.assets, self.next_id, self.calls = tags, {}, {}, 100, []

    def add_release(self, tag, files, **fields):
        self.next_id += 1
        rel = dict({'id': self.next_id, 'tag_name': tag, 'name': tag, 'body': 'old', 'prerelease': False}, **fields)
        self.releases[rel['id']] = rel
        for name, data in files.items():
            self.add_asset(rel['id'], name, data)
        return rel

    def add_asset(self, release_id, name, data):
        self.next_id += 1
        self.assets[self.next_id] = dict(id=self.next_id, release=release_id, name=name, data=data)
        return self.assets[self.next_id]

    def view(self, rel):
        return dict(rel, assets=[{'id': a['id'], 'name': a['name']} for a in self.assets.values() if a['release'] == rel['id']])

    def page(self, tag):
        return next((self.view(r) for r in self.releases.values() if r['tag_name'] == tag), None)

    def data(self, tag, name):
        return next(self.assets[a['id']]['data'] for a in self.page(tag)['assets'] if a['name'] == name)

    def gh(self, *args, binary=False):
        method = args[args.index('-X') + 1] if '-X' in args else 'GET'
        where = next(a for a in args if 'repos/' in a)
        content = open(args[args.index('--input') + 1], 'rb').read() if '--input' in args else b''
        if method != 'GET':
            self.calls.append((method, where))
        if where.endswith('/releases?per_page=100'):
            return json.dumps([[self.view(r) for r in self.releases.values()]])
        if where.endswith('/git/matching-refs/tags/v'):
            return json.dumps([{'ref': 'refs/tags/' + t} for t in self.tags])
        m = re.search(r'/releases/assets/(\d+)$', where)
        if m:
            if method == 'DELETE':
                del self.assets[int(m.group(1))]
                return ''
            return self.assets[int(m.group(1))]['data']
        m = re.search(r'/releases/(\d+)/assets\?name=(.+)$', where)
        if m:
            a = self.add_asset(int(m.group(1)), m.group(2), content)
            return json.dumps({'id': a['id'], 'name': a['name']})
        m = re.search(r'/releases/(\d+)$', where)
        if m and method == 'PATCH':
            self.releases[int(m.group(1))].update(json.loads(content))
            return json.dumps(self.view(self.releases[int(m.group(1))]))
        if where.endswith('/releases') and method == 'POST':
            f = json.loads(content)
            assert f['tag_name'] in self.tags and self.page(f['tag_name']) is None
            return json.dumps(self.view(self.add_release(f.pop('tag_name'), {}, **f)))
        raise AssertionError('unexpected call: %s %s' % (method, where))


def zip_of(files):
    out = io.BytesIO()
    with zipfile.ZipFile(out, 'w') as z:
        for name, data in files.items():
            z.writestr(name, data)
    return out.getvalue()


class ReleasePages(unittest.TestCase):
    def setUp(self):
        self.entries = history.load()
        self.versions = [e['version'] for e in self.entries]
        self.last = self.versions[-1]
        self.github = FakeGitHub(['v' + v for v in self.versions])
        first = [v for v in self.versions if v.startswith('1.0.0-')]
        second = [v for v in self.versions if v.startswith('1.1.0-')]
        zipped = lambda vs: zip_of({'v%s/vitamoon-v%s.vpk' % (v, v): v.encode() for v in vs})
        self.github.add_release('v1.0.0', {'vitamoon-v1.0.0.vpk': b'1.0.0', 'vitamoon-v1.0.0-betas.zip': zipped(first)})
        self.github.add_release('v1.5.0', {'vitamoon-v1.5.0.vpk': b'1.5.0', 'vitamoon-v1.5.0-betas.zip': zipped(second)})
        self.parked = [v for v in self.versions if v not in first + second + ['1.0.0', '1.5.0', self.last]]
        files = {'vitamoon-v%s.vpk' % v: v.encode() for v in self.parked}
        self.github.add_release('build-main', dict(files, **{'vitamoon-main.vpk': b'main'}), prerelease=True)
        self.github.add_release('sdk-export', {'sdk.zst': b'sdk'}, prerelease=True)
        self.folder = tempfile.TemporaryDirectory()
        self.built = []
        for name in ('vitamoon-v%s.vpk' % self.last, 'vitamoon-v%s.elf.xz' % self.last):
            self.built.append(os.path.join(self.folder.name, name))
            with open(self.built[-1], 'wb') as f:
                f.write(name.encode())

    def run_tool(self, *args):
        with mock.patch.object(release_pages, 'gh', self.github.gh), mock.patch.object(sys, 'argv', ['x'] + list(args)), \
                mock.patch('sys.stdout', io.StringIO()) as out:
            release_pages.main()
        return out.getvalue()

    def files(self):
        return ['--files', 'v' + self.last] + self.built

    def test_nothing_changes_without_apply(self):
        out = self.run_tool(*self.files())
        self.assertEqual(self.github.calls, [])
        self.assertIn('v1.0.0-beta.1: new page', out)

    def test_every_version_gets_its_page_and_its_file(self):
        self.run_tool('--apply', *self.files())
        for e in self.entries:
            v = e['version']
            page = self.github.page('v' + v)
            self.assertEqual(page['prerelease'], '-' in v)
            self.assertIn(e['brought']['en'], page['body'])
            # what the app shows before it updates: each on its own line, closed
            for language in ('en', 'fr'):
                self.assertIn('\n\n<!-- vitamoon:%s ' % language, page['body'])
            self.assertEqual(page['body'].count('<!-- vitamoon:'), page['body'].count(' -->'))
            if v != self.last:
                self.assertEqual(self.github.data('v' + v, release_pages.vpk_name(e)), v.encode())
        self.assertEqual({a['name'] for a in self.github.page('v' + self.last)['assets']},
                         {os.path.basename(f) for f in self.built})
        self.assertEqual([a['name'] for a in self.github.page('build-main')['assets']], ['vitamoon-main.vpk'])
        self.assertIn('vitamoon-v1.0.0-betas.zip', [a['name'] for a in self.github.page('v1.0.0')['assets']])
        latest = [r['tag_name'] for r in self.github.releases.values() if r.get('make_latest') == 'true']
        self.assertEqual(latest, ['v' + [v for v in self.versions if '-' not in v][-1]])
        self.assertIn('Not a version', self.github.page('sdk-export')['name'])

    def test_a_second_run_changes_nothing(self):
        self.run_tool('--apply', *self.files())
        self.github.calls.clear()
        self.run_tool('--apply', *self.files())
        self.assertEqual(self.github.calls, [])

    def test_a_version_not_tagged_is_left_out(self):
        self.github.tags.remove('v' + self.last)
        self.assertIn('v%s: not published yet' % self.last, self.run_tool('--apply'))
        self.assertIsNone(self.github.page('v' + self.last))

    def test_a_file_changed_on_the_way_stops_everything(self):
        real = self.github.add_asset
        self.github.add_asset = lambda r, name, data: real(r, name, data + b'!')
        with self.assertRaises(SystemExit):
            self.run_tool('--apply', *self.files())
        self.assertIn('vitamoon-v%s.vpk' % self.parked[0], [a['name'] for a in self.github.page('build-main')['assets']])

    def test_notes_are_unwrapped(self):
        self.assertEqual(release_pages.unwrap('One\ntwo.\n\n- a\n  b\n- c\n\n| x |\n| y |\n\n```\n1\n2\n```'),
                         'One two.\n\n- a b\n- c\n\n| x |\n| y |\n\n```\n1\n2\n```')

    def tearDown(self):
        self.folder.cleanup()


if __name__ == '__main__':
    unittest.main()
