"""make_release.py <repo> <out folder> <version>: the GitHub release (📄5.3k), from the files build_all.sh built.

  <out>/tdfmm_manager/                      the folder players copy into the game's mods folder:
      mod.json, tdfmm_manager.txt, basis/mod_icon.dds, bin/tdfmm_core.dll, README.txt,
      install/tdfmm_setup.exe, install/dbghelp.dll, install/tdfmm_crash.exe, LICENSE.txt, LICENSE-EXCEPTION.md
  <out>/for_mod_authors/                    MODDING.md, tdfmm.h, notice_kit/
  <out>/tdfmm_manager-<version>.zip         the two folders zipped, each with its folder at the top, so extracting
  <out>/tdfmm_for_mod_authors-<version>.zip the first one into mods puts everything in place
  <out>/SHA256SUMS.txt                      checksums of the zips and of every file in them

Upload the two zips and SHA256SUMS.txt to the GitHub release (docs/RELEASING.md). Nothing is overwritten: <out>
must not exist. The Steam release is packed differently (docs/STEAM.md)."""
import hashlib, os, re, shutil, sys, zipfile

if len(sys.argv) != 4: sys.exit(__doc__)
repo, out, version = sys.argv[1], sys.argv[2], sys.argv[3]
J = os.path.join
if not re.fullmatch(r'\d+\.\d+\.\d+(-[0-9A-Za-z.]+)?', version): sys.exit('version: like 0.2.0 or 0.2.0-beta1')

# the parts must say the same version (without the -beta part)
plain = version.split('-')[0]
for path, pat in (('core/core.cpp', r'CORE_VERSION = "([^"]+)"'), ('loader/loader.c', r'LOADER_VERSION L"([^"]+)"'),
                  ('installer/setup.c', r'SETUP_VERSION L"([^"]+)"')):
    m = re.search(pat, open(J(repo, path), encoding='utf-8').read())
    if not m or m.group(1) != plain: sys.exit('%s says %s, not %s' % (path, m.group(1) if m else '?', plain))

files = {
    'tdfmm_manager/mod.json': J(repo, 'manager_mod', 'mod.json'),
    'tdfmm_manager/tdfmm_manager.txt': J(repo, 'manager_mod', 'tdfmm_manager.txt'),
    'tdfmm_manager/basis/mod_icon.dds': J(repo, 'manager_mod', 'basis', 'mod_icon.dds'),
    'tdfmm_manager/bin/tdfmm_core.dll': J(repo, 'core', 'build', 'tdfmm_core.dll'),
    'tdfmm_manager/install/tdfmm_setup.exe': J(repo, 'installer', 'build', 'tdfmm_setup.exe'),
    'tdfmm_manager/install/dbghelp.dll': J(repo, 'loader', 'build', 'dbghelp.dll'),
    'tdfmm_manager/install/tdfmm_crash.exe': J(repo, 'loader', 'build', 'tdfmm_crash.exe'),
    'tdfmm_manager/README.txt': J(repo, 'docs', 'README.md'),
    'tdfmm_manager/LICENSE.txt': J(repo, 'LICENSE'),
    'tdfmm_manager/LICENSE-EXCEPTION.md': J(repo, 'LICENSE-EXCEPTION.md'),
    'for_mod_authors/MODDING.md': J(repo, 'docs', 'MODDING.md'),
    'for_mod_authors/tdfmm.h': J(repo, 'loader', 'tdfmm.h'),
    'for_mod_authors/notice_kit/NOTICE_KIT.txt': J(repo, 'notice', 'NOTICE_KIT.txt'),
}
for root, _, fs in os.walk(J(repo, 'notice', 'basis')):
    for f in fs:
        rel = os.path.relpath(J(root, f), J(repo, 'notice')).replace(os.sep, '/')
        files['for_mod_authors/notice_kit/' + rel] = J(root, f)
missing = [d for d, s in files.items() if not os.path.isfile(s)]
if missing: sys.exit('missing (run build_all.sh first?): ' + ', '.join(missing))
if os.path.exists(out): sys.exit(out + ' exists: remove it first (nothing is overwritten)')

sha = lambda p: hashlib.sha256(open(p, 'rb').read()).hexdigest()
sums = []
for d, s in sorted(files.items()):
    os.makedirs(os.path.dirname(J(out, d)), exist_ok=True)
    shutil.copyfile(s, J(out, d))

zips = {'tdfmm_manager': 'tdfmm_manager-%s.zip' % version, 'for_mod_authors': 'tdfmm_for_mod_authors-%s.zip' % version}
for top, name in zips.items():
    # fixed dates and order, so the same files always give the same zip
    with zipfile.ZipFile(J(out, name), 'w', zipfile.ZIP_DEFLATED) as z:
        for d in sorted(k for k in files if k.startswith(top + '/')):
            zi = zipfile.ZipInfo(d, (2026, 1, 1, 0, 0, 0))
            zi.compress_type = zipfile.ZIP_DEFLATED
            zi.external_attr = 0o644 << 16
            z.writestr(zi, open(J(out, d), 'rb').read())
    sums.append((sha(J(out, name)), name))
sums += [(sha(J(out, d)), d) for d in sorted(files)]
with open(J(out, 'SHA256SUMS.txt'), 'w', newline='\n') as f:
    f.writelines('%s  %s\n' % s for s in sums)
for h, n in sums: print(h[:16], n)
