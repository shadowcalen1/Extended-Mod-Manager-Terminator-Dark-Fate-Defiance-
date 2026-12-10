"""make_release.py <repo> <out folder> <version>: the GitHub release (📄5.3k), from the files build_all.sh built.

  <out>/tdfmm_manager/                      the folder players copy into the game's mods folder:
      mod.json, tdfmm_manager.txt, basis/mod_icon.dds, bin/tdfmm_core.dll, README.txt,
      install/tdfmm_setup.exe, install/dbghelp.dll, install/tdfmm_crash.exe, LICENSE.txt, LICENSE-EXCEPTION.md
  <out>/for_mod_authors/                    MODDING.md, tdfmm.h, notice_kit/
  <out>/tdfmm_manager-<version>.zip         the two folders zipped, each with its folder at the top, so extracting
  <out>/tdfmm_for_mod_authors-<version>.zip the first one into mods puts everything in place
  <out>/tdfmm_setup-<version>.zip           the setup alone, for players of the Steam Workshop release
  <out>/SHA256SUMS.txt                      checksums of the zips and of every file in them

Upload the three zips and SHA256SUMS.txt to the GitHub release (docs/RELEASING.md). Nothing is overwritten: <out>
must not exist.

make_release.py --workshop <repo> <out folder> <version> [--key <secret key file>]: the Steam Workshop release
(docs/STEAM.md) instead:
  <out>/tdfmm_manager/                      the Workshop item's folder (publish it with the game's mod_publisher.exe):
      the same files, plus install/dbghelp.dll.sig and install/tdfmm_crash.exe.sig, signed with your key
  <out>/tdfmm_setup-<version>.zip           the separate setup download (for the GitHub release page)
  <out>/SHA256SUMS.txt
The key is your own (tdfmm_sign keygen), kept outside the repository; its public half must be the one in
installer/signing_public_key.txt, which the setup was built with (checked here)."""
import hashlib, os, re, shutil, sys, zipfile

args = sys.argv[1:]
workshop = '--workshop' in args
key = None
if workshop:
    args.remove('--workshop')
    if '--key' in args:
        i = args.index('--key'); key = args[i + 1]; del args[i:i + 2]
if len(args) != 3: sys.exit(__doc__)
repo, out, version = args
J = os.path.join
if not re.fullmatch(r'\d+\.\d+\.\d+(-[0-9A-Za-z.]+)?', version): sys.exit('version: like 0.2.0 or 0.2.0-beta1')

# the parts must say the same version (without the -beta part)
plain = version.split('-')[0]
for path, pat in (('core/core.cpp', r'CORE_VERSION = "([^"]+)"'), ('loader/loader.c', r'LOADER_VER "([^"]+)"'),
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
if workshop:   # the item: the manager's folder only (the setup goes alone); the authors' kit stays on GitHub
    files = {d: s for d, s in files.items() if d.startswith('tdfmm_manager/')}
    # the publisher wants the preview image inside the item's folder
    files['tdfmm_manager/preview.png'] = J(repo, 'manager_mod', 'workshop_preview.png')
    if not os.path.isfile(J(repo, 'manager_mod', 'workshop_description.txt')): sys.exit('missing manager_mod/workshop_description.txt')
missing = [d for d, s in files.items() if not os.path.isfile(s)]
if missing: sys.exit('missing (run build_all.sh first?): ' + ', '.join(missing))
if os.path.exists(out): sys.exit(out + ' exists: remove it first (nothing is overwritten)')

sha = lambda p: hashlib.sha256(open(p, 'rb').read()).hexdigest()
sums = []
for d, s in sorted(files.items()):
    os.makedirs(os.path.dirname(J(out, d)), exist_ok=True)
    shutil.copyfile(s, J(out, d))

if workshop:
    import subprocess
    tool = J(repo, 'installer', 'build', 'tdfmm_sign' + ('.exe' if os.name == 'nt' else ''))
    pub = J(repo, 'installer', 'signing_public_key.txt')
    if not os.path.isfile(pub): sys.exit('no installer/signing_public_key.txt: the setup has no key to check signatures with')
    # the item's mod.json: the Workshop description (install steps, the setup's download page) instead of the in-game one
    import json
    mj = json.load(open(J(out, 'tdfmm_manager', 'mod.json'), encoding='utf-8'))
    mj['description'] = open(J(repo, 'manager_mod', 'workshop_description.txt'), encoding='utf-8').read().strip()
    with open(J(out, 'tdfmm_manager', 'mod.json'), 'w', encoding='utf-8', newline='\n') as f:
        json.dump(mj, f, indent=4, ensure_ascii=False)
        f.write('\n')
    signed = [J(out, 'tdfmm_manager', 'install', f) for f in ('dbghelp.dll', 'tdfmm_crash.exe')]
    if key:
        if not os.path.isfile(tool): sys.exit('missing %s (run installer/build.sh)' % tool)
        subprocess.run([tool, 'sign', key] + signed, check=True)
        if subprocess.run([tool, 'verify', pub] + signed).returncode:
            sys.exit('the key does not match installer/signing_public_key.txt: the setup would refuse these files')
        for f in signed: files['tdfmm_manager/install/' + os.path.basename(f) + '.sig'] = f + '.sig'
    else:
        print('NOT SIGNED: drop tdfmm_manager/install/dbghelp.dll and tdfmm_crash.exe on tdfmm_sign.exe before publishing')
    setup_zip = 'tdfmm_setup-%s.zip' % version
    with zipfile.ZipFile(J(out, setup_zip), 'w', zipfile.ZIP_DEFLATED) as z:
        zi = zipfile.ZipInfo('tdfmm_setup.exe', (2026, 1, 1, 0, 0, 0))
        zi.compress_type = zipfile.ZIP_DEFLATED
        zi.external_attr = 0o755 << 16
        z.writestr(zi, open(J(out, 'tdfmm_manager', 'install', 'tdfmm_setup.exe'), 'rb').read())
    sums.append((sha(J(out, setup_zip)), setup_zip))
    sums += [(sha(J(out, d)), d) for d in sorted(files)]
    with open(J(out, 'SHA256SUMS.txt'), 'w', newline='\n') as f:
        f.writelines('%s  %s\n' % s for s in sums)
    for h, n in sums: print(h[:16], n)
    sys.exit(0)

zips = {'tdfmm_manager': 'tdfmm_manager-%s.zip' % version, 'for_mod_authors': 'tdfmm_for_mod_authors-%s.zip' % version}
# the setup alone, for players of the Workshop release (docs/STEAM.md)
setup_zip = 'tdfmm_setup-%s.zip' % version
with zipfile.ZipFile(J(out, setup_zip), 'w', zipfile.ZIP_DEFLATED) as z:
    zi = zipfile.ZipInfo('tdfmm_setup.exe', (2026, 1, 1, 0, 0, 0))
    zi.compress_type = zipfile.ZIP_DEFLATED
    zi.external_attr = 0o755 << 16
    z.writestr(zi, open(J(out, 'tdfmm_manager', 'install', 'tdfmm_setup.exe'), 'rb').read())
sums.append((sha(J(out, setup_zip)), setup_zip))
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
