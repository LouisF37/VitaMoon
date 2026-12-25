#!/usr/bin/env python3
"""Checks the translation table of src/i18n.c against the sources (run by tools/tests/run.sh).

An error for a text shown by the app and missing from the table, for printf directives that
differ between languages, and for a table entry in double. `check.py --prune` removes the entries
no source uses any more; `check.py --unused` lists them."""
import glob
import os
import re
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
TABLE = os.path.join(ROOT, 'src', 'i18n.c')
STRING = r'"(?:[^"\\]|\\.)*"'
CALL = re.compile(r'\b(?:tr|N_|TRN?)\(\s*((?:%s\s*)+)\)' % STRING)
LITERAL = re.compile(r'"((?:[^"\\]|\\.)*)"')
ENTRY = re.compile(r'  \{((?:%s\s*)+),\s*((?:%s\s*)+),\s*((?:%s\s*)+)\},\n' % (STRING, STRING, STRING))
DIRECTIVE = re.compile(r'%(?:%|[-+ #0]*\d*(?:\.\d+)?(?:hh|h|ll|l|z)?[diouxXcsfgeEp])')


def text(literals):
    return ''.join(LITERAL.findall(literals))


def main():
    source = open(TABLE, encoding='utf-8').read()
    start = source.index('static const tr_entry table[] = {')
    end = source.index('\n};\n', start)
    entries = [(m, text(m.group(1)), text(m.group(2)), text(m.group(3))) for m in ENTRY.finditer(source, start, end + 1)]
    known = {en for _, en, _, _ in entries}
    shown, everything = {}, ''
    for path in sorted(glob.glob(os.path.join(ROOT, 'src', '**', '*.[ch]'), recursive=True)):
        if path.endswith('i18n.c'):
            continue
        code = open(path, encoding='utf-8').read()
        everything += code
        for call in CALL.finditer(code):
            shown.setdefault(text(call.group(1)), os.path.relpath(path, ROOT))

    errors = ['no translation: "%s" (%s)' % (s, where) for s, where in shown.items() if s not in known]
    seen = set()
    for _, en, fr, es in entries:
        if en in seen:
            errors.append('twice in the table: "%s"' % en)
        seen.add(en)
        for other in (fr, es):
            if DIRECTIVE.findall(other) != DIRECTIVE.findall(en):
                errors.append('directives differ: "%s" / "%s"' % (en, other))
    # A text can also reach tr() through an array: look for it as a plain string before calling it unused.
    unused = [m for m, en, _, _ in entries if en not in shown and '"%s"' % en not in everything]
    if '--unused' in sys.argv:
        for m in unused:
            print(text(m.group(1)))
    if '--prune' in sys.argv:
        for m in reversed(unused):
            source = source[:m.start()] + source[m.end():]
        open(TABLE, 'w', encoding='utf-8').write(source)
        print('%d entries removed' % len(unused))
    for e in errors:
        print(e)
    print('translations: %d texts shown, %d in the table, %d unused, %d errors'
          % (len(shown), len(entries), len(unused), len(errors)))
    return 1 if errors else 0


if __name__ == '__main__':
    sys.exit(main())
