#!/usr/bin/env python3
"""Makes assets/roots.pem: the certificate authorities that the sites of GitHub
are signed by (github.com, api.github.com and *.githubusercontent.com), today or
in the past years. VitaMoon asks GitHub for its new versions and downloads them;
the Vita's own list dates from its last firmware and may not know them.

  python3 tools/dev/make_roots.py [/etc/ssl/certs/ca-certificates.crt]

Needs openssl. The list given is the one of the system by default (Mozilla's).
"""
import pathlib
import re
import subprocess
import sys

WANTED = [
    "USERTrust ECC Certification Authority", "USERTrust RSA Certification Authority",
    "Sectigo Public Server Authentication Root E46", "Sectigo Public Server Authentication Root R46",
    "DigiCert Global Root G2", "DigiCert Global Root G3", "DigiCert TLS ECC P384 Root G5", "DigiCert TLS RSA4096 Root G5",
    "ISRG Root X1", "ISRG Root X2",
]
source = sys.argv[1] if len(sys.argv) > 1 else "/etc/ssl/certs/ca-certificates.crt"
found = {}
for cert in re.findall(r"-----BEGIN CERTIFICATE-----.*?-----END CERTIFICATE-----", open(source).read(), re.S):
    said = subprocess.run(["openssl", "x509", "-noout", "-subject", "-enddate"], input=cert, capture_output=True, text=True).stdout
    name = re.search(r"CN = ([^\n]+)", said)
    if name and name.group(1) in WANTED:
        found[name.group(1)] = (re.search(r"notAfter=([^\n]+)", said).group(1), cert)
missing = [n for n in WANTED if n not in found]
if missing:
    sys.exit("not in %s: %s" % (source, ", ".join(missing)))
out = pathlib.Path(__file__).resolve().parent.parent.parent / "assets/roots.pem"
text = "Certificate authorities of GitHub's sites (tools/dev/make_roots.py).\n"
for name in WANTED:
    text += "\n%s, until %s\n%s\n" % (name, *found[name])
out.write_text(text)
print("%s: %d authorities, %d bytes" % (out.name, len(WANTED), len(text)))
