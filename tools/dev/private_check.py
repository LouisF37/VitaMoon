#!/usr/bin/env python3
"""Refuses what could tell where or on what someone plays: a real Internet address, a network card's
address, a PC's name as Windows makes them, a mail, a dynamic DNS name, a Windows user folder.

    python3 tools/dev/private_check.py      # run by tools/tests/run.sh, so by every build

The logs and statistics people send hold such things. Tests and documents use made-up values: the addresses
kept for documentation (192.0.2.x, 198.51.100.x, 203.0.113.x, 00:00:5E:00:53:xx), example.org, MINI-PC. A value that is not
someone's is added to ALLOWED, with what it is.
"""
import ipaddress
import os
import re
import subprocess
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
SKIPPED = ('third_party/', 'assets/', 'src/font.c', 'tools/dev/private_check.py')   # font.c: its authors' notice
ALLOWED = {
    '8.8.8.8', '1.2.3.4',                                           # a public address, any
    '100.63.0.1', '100.128.0.1', '172.15.0.1', '172.32.0.1',        # just outside the private ranges
    '3.23.0.74',                                                    # Sunshine's version
    '00:00:00:00:00:00', 'aa:bb:cc:dd:ee:ff', 'a4:bb:6d:00:1f:09',  # made up
    'noreply@anthropic.com',
    'example.duckdns.org', 'b.duckdns.org', 'x.duckdns.org', 'myhome.ddns.net', 'x.ddns.net',
}
RULES = {
    'Internet address': r'(?<![\d.])(?:\d{1,3}\.){3}\d{1,3}(?![\d.])',
    'network card': r'(?<![0-9A-Fa-f:-])(?:[0-9A-Fa-f]{2}[:-]){5}[0-9A-Fa-f]{2}(?![0-9A-Fa-f:-])',
    'name of a PC': r'\b(?:DESKTOP|LAPTOP)-(?=[A-Z0-9]*\d)[A-Z0-9]{7,8}\b',
    'mail': r'\b[\w.+-]+@[\w-]+\.[a-z]{2,}\b',
    'dynamic DNS name': r'\b[\w-]+\.(?:ddns\.net|duckdns\.org|no-ip\.\w+|hopto\.org|zapto\.org|dyndns\.\w+)\b',
    'Windows user folder': r'[A-Za-z]:[\\/]+Users[\\/]+\w+',
}


def suspicious(rule, value):
    value = value.lower().replace('-', ':') if rule == 'network card' else value
    if value in ALLOWED or (rule == 'network card' and value.startswith('00:00:5e:00:53:')):
        return False
    if rule == 'Internet address':
        try:
            return ipaddress.ip_address(value).is_global
        except ValueError:
            return False
    return True


def findings(text):
    for rule, pattern in RULES.items():
        for match in re.finditer(pattern, text):
            if suspicious(rule, match.group(0)):
                yield rule, text.count('\n', 0, match.start()) + 1


def main():
    files = ['git', '-C', ROOT, 'ls-files', '-z', '--cached']
    if not os.environ.get('CI'):   # there everything is committed, and the SDK lies next to it
        files += ['--others', '--exclude-standard']
    names = subprocess.run(files, capture_output=True, check=True).stdout
    count = errors = 0
    for name in names.decode().split('\0'):
        if not name or name.startswith(SKIPPED) or not os.path.isfile(os.path.join(ROOT, name)):
            continue
        with open(os.path.join(ROOT, name), 'rb') as f:
            data = f.read()
        if b'\0' in data:
            continue   # a picture, a font
        count += 1
        for rule, line in findings(data.decode('utf-8', 'replace')):
            # the value itself is not repeated: the logs of the builds are public
            print('%s:%d: %s that looks real' % (name, line, rule))
            errors += 1
    message = subprocess.run(['git', '-C', ROOT, 'log', '-1', '--format=%B'], capture_output=True).stdout.decode()
    for rule, _ in findings(message):
        print('message of the last commit: %s that looks real' % rule)
        errors += 1
    # the rules themselves, on values made for them
    for rule, sample in (('Internet address', '93.184.1.2'), ('network card', '10:20:30:40:50:60'),
                         ('name of a PC', 'DESKTOP-A1B2C3D'), ('mail', 'someone@example.com'),
                         ('dynamic DNS name', 'someone.ddns.net'), ('Windows user folder', 'C:\\Users\\someone')):
        if [r for r, _ in findings('x ' + sample + ' x')] != [rule]:
            print('the rule "%s" does not work' % rule)
            errors += 1
    print('private details: %d files, %d errors' % (count, errors))
    return 1 if errors else 0


if __name__ == '__main__':
    sys.exit(main())
