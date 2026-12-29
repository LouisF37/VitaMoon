# Publishing a version

A version is published by pushing to `main` with a new number. Everything else follows: the build, the
tests, the tag, the page under Releases with its files, and the links between versions.

## Numbers and names

The version is set at the top of `CMakeLists.txt`:

```cmake
set(VERSION_MAJOR "2")
set(VERSION_MINOR "0")
set(VERSION_PATCH "0")
set(VERSION_LABEL "beta.1")         # empty for a final version, e.g. "beta.1" or "rc.1" before one
set(VERSION_NAME "Pleine Lune")
```

Numbering follows [Semantic Versioning](https://semver.org): the patch number for fixes, the minor for
features, the major for a change of the whole. Names are the phases of the moon, in French: *Nouvelle Lune*
(1.0), *Premier Croissant* (1.1 to 1.6), *Premier Quartier* (1.7), *Pleine Lune* (2.0 and 2.1).

A beta is worth publishing when it brings something to try or to measure; two changes that could be
mistaken for one another in a game go in two betas.

## Nothing private

The repository is public, its history and the logs of its builds too. Tests, documents and screens use made-up
values, never one taken from someone's log: `tools/dev/private_check.py` refuses a real Internet address, a
network card's address, a PC's name as Windows makes them, a mail, a dynamic DNS name. It runs with the tests, so
nothing that fails it is published; run it before a push as well, since a push is public at once.

## Steps

1. **The notes**: a section `## <version> "<name>" (<date>)` at the top of `CHANGELOG.md`.
2. **The history**: an entry at the end of `docs/history/versions.json`, in English and French: `title`,
   `brought`, and an empty `learned`. VitaMoon shows `brought` before it updates itself, so it says in a few
   sentences what changes for the player; an `es` text next to the other two is shown to those who use the app
   in Spanish, the English one otherwise. In the entry **before** it, fill `learned`: what that version showed.
   Then `python3 tools/dev/history.py`, which writes [HISTORY.md](HISTORY.md),
   [HISTORIQUE.md](HISTORIQUE.md) and the list at the top of the changelog.
3. **The version** in `CMakeLists.txt`.
4. **The checks**: the PC tests and the interface preview ([TESTING.md](TESTING.md)). The tests refuse a
   version without its notes or its history.
5. **Push to `main`.** When the build and the tests pass, CI tags the commit `v<version>` and runs
   `tools/dev/release_pages.py`: the version's page under Releases, with
   - `vitamoon-v<version>.vpk`, to install;
   - `vitamoon-v<version>.elf.xz`, its symbols, to read a crash file (`tools/dev/crash-dump.sh`).

A push that keeps the same version publishes nothing new; the pages are still put in line with the history
and the changelog, so a text corrected there is corrected under Releases too.
`python3 tools/dev/release_pages.py` says what would change, without changing anything.

## The Releases page

One page per version, betas included (marked *Pre-release*), all made alike from `versions.json` and the
changelog: what it brought, what it showed, the versions around it, its full notes, its files. *Latest* is
the last final version. Two pages are not versions, and say so: `build-main`, the last build of the code,
replaced at every push; and `sdk-export`, a copy of the Vita SDK that the builds use, to compile elsewhere.

The pages of the betas have a story of their own. Until 22 November 2026 each one had its page; that day
they were moved into a zip on the final version they led to (`vitamoon-v1.0.0-betas.zip`,
`vitamoon-v1.5.0-betas.zip`), and the next ones waited on the development build. Since 2.0.0-beta.1 every
beta has its page again: GitHub shows the day it was made again, the text gives the real one. The files are
the ones first published, and the zips stay, with the figures of the first pages.

## What the app needs from it

VitaMoon updates itself from these pages (*Help > About*): it reads the tag, the `.vpk` with its size and its
SHA-256, and the text of `brought`, written in comments of the page. A page without a `.vpk`, or a tag that is not
`v<version>`, is not offered. If GitHub changes the authority that signs its sites, add it to
`tools/dev/make_roots.py` and make `assets/roots.pem` again **before** the old certificate ends: the versions already
installed only know the authorities they came with, and the Vita's own list.

## Identity

The package identity is set in `CMakeLists.txt` too (`TITLE_ID` `VMOON0001`, `TITLE`, the LiveArea texts).
The name used by the code and the data folder (`ux0:data/vitamoon`) are in `src/app_info.h`. Changing the
title ID makes a different app for the Vita; changing the data folder leaves the settings and pairings behind
unless the old folder is moved, as `src/check_dir.c` does for the one of *Lune*, the name of 1.0.0-beta.1.
The logo and every image made from it are drawn by `tools/art/make_brand.py`.

## Branches and tags

`main` is the code; every version has its tag. `legacy/vita-moonlight-0.13.2` is the version VitaMoon started
from, untouched (`vita` is the same commit). `ci-logs` holds the logs of the builds. `release-1.7` follows
`main` up to 1.7.0-rc.1. `dev` and `phase2`, from the first days, are entirely part of `main`; `sdk-export`
holds the workflow that copied the SDK.
