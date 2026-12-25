# Building

## VitaSDK

Install [VitaSDK](https://vitasdk.org) with vdpm's bootstrap, then the libraries the app links
against (the same steps as `.github/workflows/cmake-psvita.yml`):

```sh
git clone --depth 1 https://github.com/vitasdk/vdpm.git && cd vdpm
./bootstrap-vitasdk.sh --install-dir /usr/local/vitasdk
export VITASDK=/usr/local/vitasdk PATH="$VITASDK/bin:$PATH"
vdpm install zlib bzip2 expat openssl curl opus libpng libjpeg-turbo freetype libvita2d
```

## Build the VPK

```sh
git clone --recurse-submodules https://github.com/LouisF37/VitaMoon.git
cd VitaMoon
cmake -S . -B build
cmake --build build -j
```

The result is `build/vitamoon.vpk` (and `build/vitamoon.elf` with debug symbols, for crash dumps).

- `-DVITA_OPT_LEVEL=-O0` builds without optimisation, for debugging (default `-O2`).
- The menu shows the version at the bottom left, and the first lines of the log the build (`branch-commit`), so
  a tester can tell which build is installed.
- A copy of the SDK that CI uses is on the page [sdk-export](https://github.com/LouisF37/VitaMoon/releases/tag/sdk-export):
  unpack it, set `VITASDK` to its folder, and the build gives the same app, without warnings.
- Submodules: ENet and inih. moonlight-common-c, mdnsniff and one file of libvita2d are copies in the repository with their patches
  ([third_party/patches/README.md](../third_party/patches/README.md)), so no patch step is needed.

## Continuous integration

Every push builds the VPK and runs the PC tests; the VPK is kept as an artifact of the workflow run.
Pushes to `main` also refresh the development build, a single page named `build-main` with a fixed
download link (`vitamoon-main.vpk`), and publish the version set in `CMakeLists.txt`
([RELEASING.md](RELEASING.md)). Build and test logs go to the `ci-logs` branch (`<branch>/build.log`,
`tests.log`, `status.txt`), readable with plain git.

## Developer scripts (`tools/dev`)

Set the Vita's address in `VITA_IP` or in `tools/dev/vita_ip.txt` (not committed).

| Script | Use |
|---|---|
| `deploy-vpk.sh` | build, send the VPK to VitaShell's FTP (`ux0:/ABM/`), open VitaShell |
| `deploy-eboot.sh` | build and replace only `eboot.bin` of the installed app, then start it (vitacompanion) |
| `crash-dump.sh` | fetch the newest `psp2core` dump and decode it against `build/vitamoon.elf` |
| `history.py` | writes the history pages from `docs/history/versions.json`, and checks them ([RELEASING.md](RELEASING.md)) |
| `release_pages.py` | keeps one page per version under Releases, made from the history and the changelog |

## Translations

Interface strings are written in English in the sources (`N_("...")` / `tr("...")`); their French and
Spanish are in the table of `src/i18n.c`. `python3 tools/i18n/check.py`, run by the tests, fails on a text
without a translation; `--unused` lists the entries no source uses any more, `--prune` removes them.

## Other tools

- `tools/sunshine-import.ps1`: adds the PC's installed Steam games (and PS1 games for DuckStation)
  to Sunshine with their cover art.
- `tools/wol_sniffer.py`: listens for Wake-on-LAN packets, to check them without turning the PC off.
- `tools/make_background.py`: draws the five menu backgrounds, a lunar sky per colour theme
  (`assets/bg_<theme>.png`). Needs numpy and Pillow.
- `tools/art/make_brand.py`: draws the logo and the images made from it (LiveArea bubble, gate and
  background, `assets/logo_mark.png`, the waiting moon `assets/moon.png`, `docs/assets/`). Needs
  Pillow, fontTools, `rsvg-convert` and the Poppins and Inter Display fonts.
- `tools/art/make_fonts.py`: cuts Inter (Regular, Light) and Poppins (Regular) down to the characters
  VitaMoon can meet, into `assets/`, and writes the table of the characters Poppins has
  (`src/gui/title_font_cover.h`). Needs fontTools and the two fonts (Debian's `fonts-inter`, the Google
  Fonts copy of Poppins).
