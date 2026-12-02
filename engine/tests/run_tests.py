"""run_tests.py - the merge engine's hand-made cases (📄5.3f pass test 3).

  python3 run_tests.py <tdfmm_merge binary> [work dir]

Builds a small fake game (plain zips as paks), a set of mods and one mods.json per case, runs
`tdfmm_merge build` and checks the composite against what each case should give.
"""
import json, os, shutil, subprocess, sys, zipfile
import xml.etree.ElementTree as ET

SS = '{urn:schemas-microsoft-com:office:spreadsheet}'

def book(sheets):
    """sheets: {name: [[header...], [row...], ...]} -> Excel 2003 XML text (cells as strings, '' skipped with ss:Index)"""
    out = ['<?xml version="1.0"?>\n<?mso-application progid="Excel.Sheet"?>\n<Workbook xmlns="urn:schemas-microsoft-com:office:spreadsheet"\n'
           ' xmlns:o="urn:schemas-microsoft-com:office:office"\n xmlns:x="urn:schemas-microsoft-com:office:excel"\n'
           ' xmlns:ss="urn:schemas-microsoft-com:office:spreadsheet">\n <Styles>\n  <Style ss:ID="Default" ss:Name="Normal"/>\n  <Style ss:ID="s62"/>\n </Styles>\n']
    for name, rows in sheets.items():
        out.append(f' <Worksheet ss:Name="{name}">\n  <Table ss:ExpandedColumnCount="{max(len(r) for r in rows)}" ss:ExpandedRowCount="{len(rows)}" x:FullColumns="1" x:FullRows="1">\n')
        for r in rows:
            out.append('   <Row>\n')
            skip = False
            for i, v in enumerate(r):
                if v == '':
                    skip = True
                    continue
                idx = f' ss:Index="{i + 1}"' if skip else ''
                skip = False
                v = v.replace('&', '&amp;').replace('<', '&lt;').replace('\n', '&#10;')
                out.append(f'    <Cell{idx} ss:StyleID="s62"><Data ss:Type="String">{v}</Data></Cell>\n')
            out.append('   </Row>\n')
        out.append('  </Table>\n </Worksheet>\n')
    out.append('</Workbook>\n')
    return ''.join(out)

def read_book(path):
    root = ET.parse(path).getroot()
    res = {}
    for ws in root.findall(SS + 'Worksheet'):
        rows = []
        for r in ws.iter(SS + 'Row'):
            row = []
            for c in r.findall(SS + 'Cell'):
                idx = c.get(SS + 'Index')
                if idx:
                    while len(row) < int(idx) - 1: row.append('')
                d = c.find(SS + 'Data')
                row.append(''.join(d.itertext()) if d is not None else '')
            rows.append(row)
        hdr = rows[0]
        res[ws.get(SS + 'Name')] = {r[0]: {hdr[i]: (r[i] if i < len(r) else '') for i in range(len(hdr))} for r in rows[1:] if r and r[0]}
    return res

def swt(vars_, trigs):
    s = '<Root>\n'
    for n, v in vars_: s += f'<Variable name="{n}" type="int" default="{v}" />\n'
    for n, body in trigs: s += f'<Trigger any="0" active="1" cutsceneActive="0" guid="1"><Name>{n}</Name>\n<ExecNumber>1</ExecNumber>\n{body}\n</Trigger>\n'
    return s + '</Root>\n'

HDR = ['sysname', 'comments', 'damage', 'range']
V1 = {'guns': [HDR, ['gun_a', 'A gun', '10', '100'], ['gun_b', 'B gun', '20', '200'], ['gun_c', 'C gun', '30', '300']]}
V2 = {'guns': [HDR, ['gun_a', 'A gun', '11', '100'], ['gun_b', 'B gun', '20', '200'], ['gun_c', 'C gun', '30', '300'], ['gun_d', 'D gun', '40', '400']]}
DLC = {'guns': [HDR, ['gun_a', 'A gun', '11', '100'], ['gun_b', 'B gun', '20', '200'], ['gun_c', 'C gun', '30', '300'], ['gun_d', 'D gun', '40', '400'], ['gun_x', 'DLC gun', '99', '999']]}
LUA = ''.join(f'line {i}\n' for i in range(1, 21))
CORNER = 'Root\twidget\t0, 0, 100, 100\n\t\t\t\t\tenabled\ttrue\nBackButton\tbutton\t1, 1, 2, 2\n\t\t\t\t\ttext\tingame_back\n'

RMV = [('v1', 0), ('v2', 0), ('v3', 0), ('v4', 0), ('v5', 0)]
# a force-relations-like matrix: rows and columns by the same names (Uprising Sandbox drops 'civilian' from both)
FN = ['player', 'legion', 'civilian', 'marauders', 'founders']
REL = {'items': [['sysname'] + FN] + [[a] + ['1' if a == b else '0' for b in FN] for a in FN]}
def rel_without(drop, add=()):
    names = [n for n in FN if n != drop] + list(add)
    return book({'items': [['sysname'] + names] + [[a] + ['1' if a == b else '0' for b in names] for a in names]})

def make_game(root):
    g = os.path.join(root, 'game')
    os.makedirs(os.path.join(g, 'localization', 'en'), exist_ok=True)
    os.makedirs(os.path.join(g, 'dlc', 'Canada'), exist_ok=True)
    with zipfile.ZipFile(os.path.join(g, 'basis.pak'), 'w', zipfile.ZIP_DEFLATED) as z:
        z.writestr('scripts/species/guns.xml', book(V1))
        z.writestr('spawns/test.swt', swt([('g_a', 0), ('g_b', 0)], [('start', '<Action guid="2" disabled="0"><Name>a_x</Name>\n</Action>')]))
        z.writestr('scripts/lua/test.lua', LUA)
        z.writestr('scripts/ui/MainMenuCorner.txt', CORNER)
        z.writestr('spawns/gm.swt', swt([('g_a', 0)], [('base_start', 'base map')]))   # each mode has its own map script
        z.writestr('spawns/rm.swt', swt(RMV, [('start', 'go')]))   # for removals: big enough that one missing element leaves a full copy
        z.writestr('scripts/species/rel.xml', book(REL))
    with zipfile.ZipFile(os.path.join(g, 'patch_001.pak'), 'w', zipfile.ZIP_STORED) as z:
        z.writestr('scripts/species/guns.xml', book(V2))
    with zipfile.ZipFile(os.path.join(g, 'localization', 'en', 'basis_en.pak'), 'w') as z:
        z.writestr('locale/strres.xml', book({'tanks': [['sysname', 'content'], ['k1', 'one'], ['k2', 'two']]}))
    with zipfile.ZipFile(os.path.join(g, 'dlc', 'Canada', 'basis.pak'), 'w') as z:
        z.writestr('scripts/species/guns.xml', book(DLC))
        z.writestr('spawns/gm.swt', swt([('g_c', 0)] + RMV, [('dlc_start', 'dlc map')]))
    return g

def mod(g, name, files, tdfmm=None):
    d = os.path.join(g, 'mods', name)
    shutil.rmtree(d, ignore_errors=True)
    for rel, text in files.items():
        p = os.path.join(d, rel)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        open(p, 'w', encoding='utf-8', newline='').write(text)
    mj = {'name': name}
    if tdfmm: mj['tdfmm'] = tdfmm
    json.dump(mj, open(os.path.join(d, 'mod.json'), 'w'))

def row_edit(base, edits, add=(), header=HDR):
    """a full copy of `base` (V1/V2 rows) with cell edits {key: {col: value}} and extra rows"""
    rows = [list(header)] + [list(r) + [''] * (len(header) - len(r)) for r in base['guns'][1:]]
    for r in rows[1:]:
        for col, v in edits.get(r[0], {}).items(): r[header.index(col)] = v
    return book({'guns': rows + [list(a) for a in add]})

def in_mod_folder(exe, work, g, user):
    """the composite written into the manager's own folder (📄5.3j): its own files kept, stale generated ones removed"""
    try:
        m = os.path.join(work, 'mgr')
        shutil.rmtree(m, ignore_errors=True)
        for rel, data in (('mod.json', '{"name": "Manager"}'), ('tdfmm_manager.txt', 'marker'), ('bin/core.dll', 'MZ'),
                          ('basis/mod_icon.dds', 'icon'), ('basis/scripts/own.txt', 'own')):
            os.makedirs(os.path.dirname(os.path.join(m, rel)), exist_ok=True)
            open(os.path.join(m, rel), 'w').write(data)
        def build(mods):
            json.dump([{'enabled': True, 'folder': 'mgr'}] + [{'enabled': True, 'folder': x} for x in mods], open(os.path.join(user, 'mods', 'mods.json'), 'w'))
            ut = os.path.join(user, 'mods', 'tdfmm.json')
            if os.path.exists(ut): os.remove(ut)
            r = subprocess.run([exe, 'build', '--game', g, '--user', user, '--out', m, '--workshop', os.path.join(work, 'ws'), '--in-mod-folder', '--default-mode', 'merge'], capture_output=True, text=True)
            assert r.returncode == 0, r.stderr
        shutil.copytree(m, os.path.join(g, 'mods', 'mgr'), dirs_exist_ok=True)   # the manager as the game sees it
        build(['m_rng', 'm_dmg'])
        guns = os.path.join(m, 'basis/scripts/species/guns.xml')
        gen = open(os.path.join(m, 'tdfmm_generated.txt')).read().split()
        assert os.path.exists(guns) and 'basis/scripts/species/guns.xml' in gen and all(os.path.exists(os.path.join(m, x)) for x in gen), gen
        assert open(os.path.join(m, 'mod.json')).read() == '{"name": "Manager"}'
        assert not os.path.exists(os.path.join(m, 'tdfmm_composite.txt'))
        build(['m_dmg'])   # one mod: the base file is the game's pick now, so the old result goes (its DLC copy stays)
        assert not os.path.exists(guns), 'stale merged file left'
        assert not os.path.exists(os.path.join(m, 'basis/scripts/species')), 'empty directory left'
        gen = open(os.path.join(m, 'tdfmm_generated.txt')).read().split()
        assert 'basis/scripts/species/guns.xml' not in gen and all(os.path.exists(os.path.join(m, x)) for x in gen), gen
        for rel in ('mod.json', 'tdfmm_manager.txt', 'bin/core.dll', 'basis/mod_icon.dds', 'basis/scripts/own.txt'):
            assert os.path.exists(os.path.join(m, rel)), rel + ' removed'
        # a failed build leaves nothing half-done: a directory where the merged table should go makes the write fail
        build(['m_rng', 'm_dmg'])
        os.remove(guns); os.makedirs(guns); open(os.path.join(guns, 'x'), 'w').write('x')
        json.dump([{'enabled': True, 'folder': 'mgr'}, {'enabled': True, 'folder': 'm_rng'}, {'enabled': True, 'folder': 'm_dmg'}], open(os.path.join(user, 'mods', 'mods.json'), 'w'))
        r = subprocess.run([exe, 'build', '--game', g, '--user', user, '--out', m, '--workshop', os.path.join(work, 'ws'), '--in-mod-folder', '--default-mode', 'merge'], capture_output=True, text=True)
        assert r.returncode != 0, 'the build should fail'
        assert not os.path.exists(os.path.join(m, 'tdfmm_manifest.txt')), 'manifest left after a failure'
        assert open(os.path.join(m, 'tdfmm_generated.txt')).read() == '', 'generated list not emptied'
        assert not os.path.exists(os.path.join(m, 'dlc')), 'files of the failed build left'
        shutil.rmtree(guns)
        # a tampered list of generated files can't reach outside the folder (audit 1 Dec, item 5)
        outside = os.path.join(work, 'outside.txt')
        open(outside, 'w').write('keep me')
        open(os.path.join(m, 'tdfmm_generated.txt'), 'w').write(outside + '\n/' + outside.lstrip('/') + '\nC:/Windows/x.txt\nbasis/../../outside.txt\n')
        build(['m_rng', 'm_dmg'])
        assert open(outside).read() == 'keep me', 'a file outside the folder was removed'
        # writes go through a temp file that is always gone afterwards (item 2)
        left = [os.path.join(r, f) for r, _, fs in os.walk(m) for f in fs if f.endswith('.tdfmm_tmp')]
        assert not left, left
        print('PASS in_mod_folder')
        return True
    except Exception as e:
        print(f'FAIL in_mod_folder: {e!r}')
        return False

def helpers(exe, work):
    """the core's two helpers: mods.json rewrite and the language lookup"""
    try:
        mj = os.path.join(work, 'h_mods.json')
        open(mj, 'w').write('[\n    {\n        "enabled": true,\n        "folder": "a"\n    },\n    {\n        "enabled": false,\n        "folder": "tdfmm_merged"\n    }\n]')
        r = subprocess.run([exe, 'ensure-first', mj], capture_output=True, text=True)
        l = json.load(open(mj))
        assert r.stdout.strip() == 'rewritten' and l == [{'enabled': True, 'folder': 'tdfmm_merged'}, {'enabled': True, 'folder': 'a'}], (r.stdout, l)
        assert open(mj).read().startswith('[\n    {\n        "enabled": true,'), open(mj).read()
        r = subprocess.run([exe, 'ensure-first', mj], capture_output=True, text=True)
        assert r.stdout.strip() == 'already first', r.stdout
        # the composite in the manager's own folder (📄5.3j): the manager first and on, the old zz_tdfmm switched off
        open(mj, 'w').write(json.dumps([{'enabled': True, 'folder': 'a'}, {'enabled': True, 'folder': 'zz_tdfmm'}, {'enabled': False, 'folder': 'mgr'}]))
        before = open(mj).read()
        r = subprocess.run([exe, 'ensure-first', mj, 'mgr', 'zz_tdfmm'], capture_output=True, text=True)
        l = json.load(open(mj))
        assert open(os.path.join(work, 'mods.json.tdfmm_backup')).read() == before, 'no backup of the old mods.json'
        assert r.stdout.strip() == 'rewritten' and l == [{'enabled': True, 'folder': 'mgr'}, {'enabled': True, 'folder': 'a'}, {'enabled': False, 'folder': 'zz_tdfmm'}], (r.stdout, r.stderr, l)
        r = subprocess.run([exe, 'ensure-first', mj, 'mgr', 'zz_tdfmm'], capture_output=True, text=True)
        assert r.stdout.strip() == 'already first', r.stdout
        # the manager's status in its own mod.json description (📄5.3k): its own text kept, the status replaced
        mjs = os.path.join(work, 'h_mod.json')
        open(mjs, 'w').write('{\n    "name": "M",\n    "description": "Merges mods.",\n    "icon": "basis/mod_icon.dds"\n}\n')
        for st in ('merged 2 files', 'merged 3 files, 1 conflict'):
            r = subprocess.run([exe, 'status', mjs, st], capture_output=True, text=True)
            assert r.returncode == 0, r.stderr
        j = json.load(open(mjs))
        assert j['description'] == 'Merges mods.\n\nStatus: merged 3 files, 1 conflict' and j['name'] == 'M' and list(j) == ['name', 'description', 'icon'], j
        u = os.path.join(work, 'h_user')
        os.makedirs(os.path.join(u, 'profiles', 'p1'), exist_ok=True)
        open(os.path.join(u, 'profiles', 'current'), 'w').write('p1')
        open(os.path.join(u, 'profiles', 'p1', 'gameoptions.xml'), 'w').write('<GameOptions>\n<game.language>de</game.language>\n</GameOptions>')
        r = subprocess.run([exe, 'language', u], capture_output=True, text=True)
        assert r.stdout.strip() == 'de', r.stdout
        r = subprocess.run([exe, 'language', os.path.join(work, 'nowhere')], capture_output=True, text=True)
        assert r.stdout.strip() == 'en', r.stdout
        print('PASS core_helpers')
        return True
    except Exception as e:
        print(f'FAIL core_helpers: {e!r}')
        return False

def main():
    exe = os.path.abspath(sys.argv[1])
    work = os.path.abspath(sys.argv[2] if len(sys.argv) > 2 else 'tdfmm_test_work')
    shutil.rmtree(work, ignore_errors=True)
    g = make_game(work)
    user = os.path.join(work, 'user')
    os.makedirs(os.path.join(user, 'mods'), exist_ok=True)
    T = 'basis/scripts/species/guns.xml'
    # the mods (each case enables a few; the list is top first)
    mod(g, 'm_dmg', {T: row_edit(V2, {'gun_b': {'damage': '25'}})})
    mod(g, 'm_rng', {T: row_edit(V2, {'gun_b': {'range': '250'}})})
    mod(g, 'm_dmg2', {T: row_edit(V2, {'gun_b': {'damage': '27'}})})
    mod(g, 'm_old', {T: row_edit(V1, {'gun_c': {'damage': '35'}})})  # made on V1: gun_a 10 is old vanilla, gun_d missing
    mod(g, 'm_append', {T: row_edit(V2, {'gun_a': {'damage': '1'}}, add=[['gun_new', 'New', '5', '50']])}, {'mode': 'append'})
    mod(g, 'm_append_u', {T: row_edit(V2, {'gun_a': {'damage': '1'}}, add=[['gun_new', 'New', '5', '50']])})  # no author type
    mod(g, 'm_replace', {T: row_edit(V2, {'gun_c': {'range': '333'}})}, {'mode': 'replace'})
    mod(g, 'm_delete', {T: book({'guns': [['sysname', '$delete'], ['gun_c', '1']]})})
    mod(g, 'm_col', {T: row_edit(V2, {'gun_a': {'weight': '7'}}, header=HDR + ['weight'])})
    mod(g, 'm_dlc', {'dlc/Canada/basis/scripts/species/guns.xml': row_edit(DLC, {'gun_x': {'damage': '100'}}, add=[['gun_y', 'Y', '1', '1']])})
    mod(g, 'm_same', {T: book(V2)})  # identical to vanilla: nothing to write
    STR = [['sysname', 'content'], ['k1', 'one'], ['k2', 'two']]
    mod(g, 'l_base', {'localization/en/basis_en/locale/strres.xml': book({'tanks': [STR[0], STR[1], ['k2', 'TWO (base layer)']]})})
    mod(g, 'l_dlc', {'dlc/Canada/localization/en/basis_en/locale/strres.xml': book({'tanks': [STR[0], ['k1', 'ONE (dlc layer)'], STR[2]]})})
    S = 'basis/spawns/test.swt'
    mod(g, 's_one', {S: swt([('g_a', 0), ('g_b', 0), ('g_one', 1)], [('start', '<Action guid="2" disabled="0"><Name>a_x</Name>\n</Action>'), ('one', 'x')])})
    mod(g, 's_two', {S: swt([('g_a', 5), ('g_b', 0)], [('start', '<Action guid="2" disabled="0"><Name>a_x</Name>\n</Action>'), ('two', 'y')])})
    mod(g, 's_start', {S: swt([('g_a', 0), ('g_b', 0)], [('start', 'changed by s_start')])})
    mod(g, 'gm_base', {'basis/spawns/gm.swt': swt([('g_a', 0)], [('base_start', 'base map'), ('base_story', 'base only')])})
    mod(g, 'gm_dlc', {'dlc/Canada/basis/spawns/gm.swt': swt([('g_c', 0)], [('dlc_start', 'dlc map'), ('dlc_story', 'dlc only')])})
    mod(g, 'gm_dlc_drop', {'dlc/Canada/basis/spawns/gm.swt': swt([('g_c', 0)] + RMV + [('g_drop', 1)], [])})   # removes dlc_start
    R = 'basis/spawns/rm.swt'
    RV2 = [x for x in RMV if x[0] != 'v2']
    mod(g, 's_one_r', {R: swt(RMV + [('v_one', 1)], [('start', 'go'), ('one', 'x')])})
    mod(g, 's_drop', {R: swt(RV2, [('start', 'go')])})   # a full copy without v2
    mod(g, 's_gb', {R: swt([('v1', 0), ('v2', 7)] + RMV[2:], [('start', 'go')])})
    mod(g, 's_part', {R: swt([('v1', 9)], [])})   # a partial script: only what it changes
    mod(g, 'r_drop', {'basis/scripts/species/rel.xml': rel_without('civilian', add=['bandits'])})
    mod(g, 'r_part', {'basis/scripts/species/rel.xml': book({'items': [['sysname', 'legion'], ['player', '5']]})})
    mod(g, 's_drop_old', {S: swt([('g_a', 0)], [('start', '<Action guid="2" disabled="0"><Name>a_x</Name>\n</Action>')])})   # 2 of 3: partial
    mod(g, 's_gb_old', {S: swt([('g_a', 0), ('g_b', 7)], [('start', '<Action guid="2" disabled="0"><Name>a_x</Name>\n</Action>')])})
    mod(g, 's_start2', {S: swt([('g_a', 0), ('g_b', 0)], [('start', 'changed by s_start2')])})
    L = 'basis/scripts/lua/test.lua'
    mod(g, 't_top', {L: LUA.replace('line 2\n', 'line 2 (t_top)\n')})
    mod(g, 't_bottom', {L: LUA.replace('line 18\n', 'line 18 (t_bottom)\n')})
    mod(g, 't_clash', {L: LUA.replace('line 2\n', 'line 2 (t_clash)\n')})
    N = 'basis/scripts/ui/MainMenuCorner.txt'
    notice = 'tdfmm_required_notice\twidget\t 91, 790, 911, 890\t\t\t\t\n\t\t\t\t\tenabled\ttrue\n\t\t\t\t\timage\ttdfmm\\required_notice.dds\n'
    mod(g, 'n_one', {N: CORNER.replace('BackButton', notice + 'BackButton')})
    mod(g, 'n_two', {N: CORNER.replace('BackButton', notice + 'Extra\tlabel\t5, 5, 6, 6\nBackButton')}, {'mode': 'replace'})

    def run(case, mods, check, user_types=None, default='merge'):
        top['mods'] = mods
        json.dump([{'enabled': True, 'folder': m} for m in mods], open(os.path.join(user, 'mods', 'mods.json'), 'w'))
        ut = os.path.join(user, 'mods', 'tdfmm.json')  # the player's load types (the MODS menu's drop-downs, 📄5.3h)
        if user_types is not None: json.dump(user_types, open(ut, 'w'))
        elif os.path.exists(ut): os.remove(ut)
        out = os.path.join(work, 'out_' + case)
        args = [exe, 'build', '--game', g, '--user', user, '--out', out, '--workshop', os.path.join(work, 'ws')]
        if default: args += ['--default-mode', default]   # the cases test merging; '' = the engine's own default
        r = subprocess.run(args, capture_output=True, text=True)
        report = open(os.path.join(out, 'tdfmm_merge_report.txt'), encoding='utf-8').read() if os.path.exists(os.path.join(out, 'tdfmm_merge_report.txt')) else ''
        try:
            assert r.returncode == 0, r.stderr
            check(out, report + '\n' + r.stdout)   # the build's status line too
            print(f'PASS {case}')
            return True
        except Exception as e:
            print(f'FAIL {case}: {e!r}\n{r.stdout}{r.stderr}\n{report}')
            return False

    # what the game loads: the composite's file, or (when the merge gave exactly that) the top mod's own copy
    top = {}
    def eff(out, rel):
        p = os.path.join(out, rel)
        if os.path.exists(p): return p
        for m in top['mods']:
            q = os.path.join(g, 'mods', m, rel)
            if os.path.exists(q): return q
        raise AssertionError('no copy of ' + rel)
    def guns(out, layer='basis'):
        return read_book(eff(out, layer + '/scripts/species/guns.xml'))['guns']
    def text(out, rel):
        return open(eff(out, rel), encoding='utf-8').read()

    def c_default_replace(out, rep):
        # the default load type is Replace (user, 2 Dec): with nothing set, the top mod's file is used whole, as in the
        # game without the manager; a mod the player set to Merge still merges
        t = guns(out)
        assert t['gun_b']['range'] == '250' and t['gun_b']['damage'] == '20', t   # m_rng's whole file: m_dmg's change lost
        assert '1. m_rng "m_rng" (replace, the default)' in rep, rep
    def c_default_user_merge(out, rep):
        t = guns(out)
        assert t['gun_b']['damage'] == '25' and t['gun_b']['range'] == '250', t
    def c_cells(out, rep):
        t = guns(out)
        assert t['gun_b']['damage'] == '25' and t['gun_b']['range'] == '250', t
        assert t['gun_a']['damage'] == '11' and 'gun_d' in t
        assert 'conflict:' not in rep, rep
        assert 'status: merged guns.xml (2 mods), out of your 2 enabled mods. Report:' in rep, rep   # the status, from data
    def c_same(out, rep):
        t = guns(out)
        assert t['gun_b']['damage'] == '27', t['gun_b']  # m_dmg2 is higher (listed first)
        assert "conflict: [guns] 'gun_b' damage" in rep, rep
        assert '1 conflict (guns.xml): where two mods' in rep, rep
    def c_old(out, rep):
        t = guns(out)
        assert t['gun_c']['damage'] == '35' and t['gun_a']['damage'] == '11' and 'gun_d' in t, t
        assert 'old vanilla values kept current' in rep
    def c_append(out, rep):
        t = guns(out)
        assert t['gun_a']['damage'] == '11' and t['gun_new']['damage'] == '5', t
        assert 'changes to existing keys ignored: gun_a' in rep, rep
    def c_replace(out, rep):
        t = guns(out)  # m_replace is lower: its file, then m_dmg's change on top
        assert t['gun_c']['range'] == '333' and t['gun_b']['damage'] == '25', t
    def c_user_replace(out, rep):
        t = guns(out)  # the player set the top mod (m_dmg) to replace: its whole file, m_rng's range lost
        assert t['gun_b']['damage'] == '25' and t['gun_b']['range'] != '250', t
        assert 'm_dmg" (replace)' in rep or 'm_dmg (replace)' in rep, rep
    def c_user_over_author(out, rep):
        t = guns(out)  # m_replace's author says replace, the player says append: its gun_c change is ignored
        assert t['gun_c']['range'] != '333' and t['gun_b']['damage'] == '25', t
        assert 'changes to existing keys ignored: gun_c' in rep, rep
    def c_delete(out, rep):
        t = guns(out)
        assert 'gun_c' not in t and t['gun_b']['damage'] == '25', t
    def c_col(out, rep):
        t = guns(out)
        assert t['gun_a']['weight'] == '7' and t['gun_b']['damage'] == '25', t
        assert "new column 'weight'" in rep
    def c_gm_layers(out, rep):
        # first tester, 2 Dec: a base-campaign mod's map-script triggers must not reach a DLC's own map script
        d = text(out, 'dlc/Canada/basis/spawns/gm.swt')
        assert 'dlc_story' in d and 'base_story' not in d and 'base_start' not in d, d
        assert 'base_story' in text(out, 'basis/spawns/gm.swt')
    def c_dlc(out, rep):
        # merges stay within a layer (user, 2 Dec): m_dmg's base change applies in base mode; in the DLC's mode the
        # DLC's own table hides every base layer, as in the game, so only m_dlc's dlc change is there
        b, d = guns(out), guns(out, 'dlc/Canada/basis')
        assert b['gun_b']['damage'] == '25'
        assert d['gun_b']['damage'] == '20' and d['gun_x']['damage'] == '100' and 'gun_y' in d, d
    def c_swt(out, rep):
        s = text(out, 'basis/spawns/test.swt')
        assert '<Name>one</Name>' in s and '<Name>two</Name>' in s and 'name="g_one"' in s and 'name="g_a" type="int" default="5"' in s, s
        assert 'conflict:' not in rep, rep
    def c_swt_bad(out, rep):
        s = text(out, 'basis/spawns/test.swt')
        assert 'name="g_b" type="int" default="7"' in s, s
    def c_swt_clash(out, rep):
        s = text(out, 'basis/spawns/test.swt')
        assert 'changed by s_start2' in s and 'changed by s_start\n' not in s, s
        # the result is s_start2's own file, so nothing is written
    RS = 'basis/spawns/rm.swt'
    def c_swt_removed(out, rep):
        s = text(out, RS)
        assert 'name="v2"' not in s and '<Name>one</Name>' in s and 'name="v_one"' in s, s
        assert 'Variable:v2 removed' in rep, rep
    def c_swt_removed_back(out, rep):   # a higher mod that changed it brings it back
        s = text(out, RS)
        assert 'name="v2" type="int" default="7"' in s, s
    def c_swt_append_keeps(out, rep):   # Append only adds, so it doesn't remove
        s = text(out, RS)
        assert 'name="v2"' in s and '<Name>one</Name>' in s, s
    def c_swt_removed_over_change(out, rep):
        s = text(out, RS)
        assert 'name="v2"' not in s, s
        assert 'v2: s_drop removes it' in rep, rep
    def c_swt_partial_keeps(out, rep):   # a partial script leaves the rest alone
        s = text(out, RS)
        assert 'name="v1" type="int" default="9"' in s and 'name="v2"' in s and 'name="v5"' in s and '<Name>start</Name>' in s, s
        assert 'removed' not in rep, rep
    def c_swt_small_keeps(out, rep):   # 2 of 3 elements is not a full copy: g_b stays (the old swt_bad_mode case)
        s = text(out, 'basis/spawns/test.swt')
        assert 'name="g_b"' in s, s
    def c_rel_removed(out, rep):
        b = read_book(eff(out, 'basis/scripts/species/rel.xml'))['items']
        assert 'civilian' not in b and 'bandits' in b, b
        assert all('civilian' not in r for r in b.values()), b   # the column too
        assert b['player']['legion'] == '0', b
    def c_rel_partial_kept(out, rep):   # the partial mod's change survives; the full copy above removes 'civilian'
        b = read_book(eff(out, 'basis/scripts/species/rel.xml'))['items']
        assert 'civilian' not in b and b['player']['legion'] == '5' and 'bandits' in b, b
    def c_rel_partial_alone(out, rep):
        b = read_book(eff(out, 'basis/scripts/species/rel.xml'))['items']
        assert 'civilian' in b and b['player']['legion'] == '5' and 'civilian' in b['player'], b
    def c_old_copy_keeps(out, rep):   # m_old is a full copy made before gun_d existed: gun_d stays
        b = read_book(eff(out, 'basis/scripts/species/guns.xml'))['guns']
        assert 'gun_d' in b and b['gun_c']['damage'] == '35', b
    def c_dlc_removed(out, rep):   # the base map's versions are no history for the DLC's map
        d = text(out, 'dlc/Canada/basis/spawns/gm.swt')
        assert 'dlc_start' not in d and 'dlc_story' in d and 'g_drop' in d, d
    def c_text(out, rep):
        s = text(out, 'basis/scripts/lua/test.lua')
        assert 'line 2 (t_top)' in s and 'line 18 (t_bottom)' in s, s
    def c_text_clash(out, rep):
        s = text(out, 'basis/scripts/lua/test.lua')
        assert 'line 2 (t_top)' in s and 'line 2 (t_clash)' not in s, s  # the top mod's whole file (reported in the DLC-free base fold or left to the game)
        assert 'status: nothing needed merging among your 2 enabled mods. 1 conflict (test.lua)' in rep, rep
    def c_notice(out, rep):
        s = text(out, 'basis/scripts/ui/MainMenuCorner.txt')
        assert 'tdfmm_required_notice' not in s and 'Extra' in s, s
    def c_notice_only(out, rep):
        s = text(out, 'basis/scripts/ui/MainMenuCorner.txt')
        assert s == CORNER, s
    def c_dlc_loc(out, rep):
        p = os.path.join(out, 'dlc/Canada/localization/en/basis_en/locale/strres.xml')
        t = read_book(p)['tanks']
        assert t['k1']['content'] == 'ONE (dlc layer)' and t['k2']['content'] == 'TWO (base layer)', t
    def c_unchanged(out, rep):
        assert not os.path.exists(os.path.join(out, 'basis/scripts/species/guns.xml'))
        assert 'Composed 0 files' in rep, rep

    ok = all([
        run('different_cells', ['m_rng', 'm_dmg'], c_cells),
        run('default_replace', ['m_rng', 'm_dmg'], c_default_replace, default=''),
        run('default_user_merge', ['m_rng', 'm_dmg'], c_default_user_merge, user_types={'m_rng': {'mode': 'merge'}, 'm_dmg': {'mode': 'merge'}}, default=''),
        run('same_cell', ['m_dmg2', 'm_dmg'], c_same),
        run('old_vanilla', ['m_old'], c_old),
        run('append', ['m_append'], c_append),
        run('user_append', ['m_append_u'], c_append, {'m_append_u': {'mode': 'append'}}),
        run('user_replace', ['m_dmg', 'm_rng'], c_user_replace, {'m_dmg': {'mode': 'replace'}}),
        run('user_over_author', ['m_dmg', 'm_replace'], c_user_over_author, {'m_replace': {'mode': 'append'}}),
        run('replace_below_merge', ['m_dmg', 'm_replace'], c_replace),
        run('delete', ['m_delete', 'm_dmg'], c_delete),
        run('new_column', ['m_col', 'm_dmg'], c_col),
        run('dlc_within_layer', ['m_dlc', 'm_dmg'], c_dlc),
        run('dlc_script_kept_apart', ['gm_dlc', 'gm_base'], c_gm_layers),
        run('swt_two_triggers', ['s_one', 's_two'], c_swt),
        # a load type that isn't one ("Merge") is skipped, so the mod merges in every format: here it brings back the
        # variable a replace-mod below dropped (the script merge used to read an unknown value as replace)
        run('swt_bad_mode', ['s_gb_old', 's_drop_old'], c_swt_bad, user_types={'s_drop_old': {'mode': 'replace'}, 's_gb_old': {'mode': 'Merge'}}),
        run('swt_same_trigger', ['s_start2', 's_start'], c_swt_clash),
        # a vanilla element missing from a mod's copy was removed by its author (Uprising Sandbox's sector_shaffle)
        run('swt_removed', ['s_one_r', 's_drop'], c_swt_removed),
        run('swt_partial_keeps', ['s_part', 's_one_r'], c_swt_partial_keeps),
        run('swt_small_keeps', ['s_one', 's_drop_old'], c_swt_small_keeps),
        run('table_removed', ['r_drop'], c_rel_removed),
        run('table_partial_kept', ['r_drop', 'r_part'], c_rel_partial_kept),
        run('table_partial_alone', ['r_part'], c_rel_partial_alone),
        run('table_old_copy_keeps', ['m_old'], c_old_copy_keeps),
        run('dlc_swt_removed', ['gm_dlc', 'gm_dlc_drop'], c_dlc_removed),
        run('swt_removed_back', ['s_gb', 's_drop'], c_swt_removed_back),
        run('swt_append_keeps', ['s_one_r', 's_drop'], c_swt_append_keeps, user_types={'s_drop': {'mode': 'append'}}),
        run('swt_removed_over_change', ['s_drop', 's_gb'], c_swt_removed_over_change),
        run('text_diff3', ['t_top', 't_bottom'], c_text),
        run('text_overlap', ['t_top', 't_clash'], c_text_clash),
        run('notice_dropped', ['n_one', 'n_two'], c_notice),
        run('notice_only', ['n_one'], c_notice_only),
        run('no_change_left_alone', ['m_same'], c_unchanged),
        run('dlc_localization_layer', ['l_dlc', 'l_base'], c_dlc_loc),
        helpers(exe, work),
        in_mod_folder(exe, work, g, user),
    ])
    print('ALL PASS' if ok else 'SOME FAILED')
    return 0 if ok else 1

if __name__ == '__main__':
    sys.exit(main())
