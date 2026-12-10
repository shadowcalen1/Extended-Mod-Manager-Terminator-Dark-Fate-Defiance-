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

F18 = ['f%d' % i for i in range(1, 19)]   # 18 forces: two mods adding two each go past the game's 20
def forces_book(names):
    return book({'items': [['sysname', 'color']] + [[n, '1'] for n in names]})
def relations_book(names):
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
        z.writestr('scripts/species/forces.xml', forces_book(F18))
        z.writestr('scripts/species/forces_relations.xml', relations_book(F18))
        # for the classes (0.3): a squad table, a shop, an icon and a model
        z.writestr('scripts/species/squads.xml', book({'tanks': [['sysname', 'cost'], ['sq_a', '10'], ['sq_b', '20'], ['sq_c', '30']]}))
        z.writestr('scripts/species/shop_presets.xml', book({'shops': [['sysname', 'squads', 'tanks'], ['sector_1', 'sq_a:3,sq_b', 'tank_a']]}))
        z.writestr('scripts/species/weapon_slots.xml', book({'s': [['sysname', 'slot_type', 'squad_default_item'], ['slot_rifle', 'rifles', 'item_rifle']]}))
        z.writestr('scripts/species/inventory_items.xml', book({'s': [['sysname', 'slot_type', 'item_type', 'hover_icon', 'squad_gunmount'], ['item_rifle', 'rifles', '', '', ''],
                                                                ['item_rpg', 'rpg,universal_slot', 'weapon', 'h_rpg', 'm_rpg'], ['item_gl', 'hand_gl', 'weapon', 'h_gl', 'm_gl']]}))
        z.writestr('scripts/species/gun_mounts.xml', book({'s': [['sysname', 'gun'], ['m_rpg', 'g_rpg'], ['m_gl', 'g_gl']]}))
        # for the links check (0.3.5): a car naming two modules
        z.writestr('scripts/species/modules.xml', book({'voices': [['sysname', 'hp'], ['mod_hull', '10'], ['mod_turret', '20']]}))
        z.writestr('scripts/species/cars.xml', book({'cars': [['sysname', 'modules', 'cost'], ['car_a', 'mod_hull,mod_turret', '5']]}))
        z.writestr('textures/ui/pictures/icon_a.dds', 'VANILLA-ICON')
        z.writestr('models/vehicles/tank_a.model', 'VANILLA-MODEL')
    with zipfile.ZipFile(os.path.join(g, 'patch_001.pak'), 'w', zipfile.ZIP_STORED) as z:
        z.writestr('scripts/species/guns.xml', book(V2))
    with zipfile.ZipFile(os.path.join(g, 'localization', 'en', 'basis_en.pak'), 'w') as z:
        z.writestr('locale/strres.xml', book({'tanks': [['sysname', 'content'], ['k1', 'one'], ['k2', 'two']]}))
    with zipfile.ZipFile(os.path.join(g, 'dlc', 'Canada', 'basis.pak'), 'w') as z:
        z.writestr('scripts/species/guns.xml', book(DLC))
        z.writestr('spawns/gm.swt', swt([('g_c', 0)] + RMV, [('dlc_start', 'dlc map')]))
    return g


# Combine (📄5.3m §5): scripts whose triggers spawn units
def cb_act(g, name, params): return '<Action guid="%d" disabled="0"><Name>%s</Name>\n%s</Action>\n' % (g, name, ''.join('<Param>%s</Param>\n' % p for p in params))
def cb_spawn(g, unit, group, species, zone): return cb_act(g, 'a_spawnUnitGroupToZone', [unit, group, 'tank', species, '', zone, 'player'])
def cb_trig(g, name, acts): return '<Trigger any="0" active="1" cutsceneActive="0" guid="%d"><Name>%s</Name>\n<ExecNumber>1</ExecNumber>\n%s</Trigger>\n' % (g, name, ''.join(acts))
def cb_script(trigs): return '<Root>\n' + ''.join(trigs) + '</Root>\n'

def cu_rec(props):   # a placed unit: u32 1, "CWP", 1, u32 count, then key\0 type value
    import struct as _s
    b = _s.pack('<I', 1) + b'CWP' + bytes([1]) + _s.pack('<I', len(props))
    for k, t, v in props:
        b += k.encode() + b'\0' + bytes([t])
        if t == 2: b += v.encode() + b'\0'
        elif t == 0: b += _s.pack('<I', v)
        elif t == 5: b += _s.pack('<3f', *v)
        elif t == 7: b += _s.pack('<4f', *v)
    return b
def cu_unit(typ, name, x, y, entity=None, tractor=0, trailer=0, squad=None):
    p = [('script_id', 2, 'scripts/species/tanks.txt#' + typ), ('position', 5, (x, y, 0.0)), ('orientation', 7, (0.0, 0.0, 0.0, 1.0)),
         ('team', 2, 'legion'), ('name', 2, name)]
    if entity is not None: p.append(('entity_id', 0, entity))
    if squad is not None: p.append(('squad_id', 0, squad))
    if tractor: p.append(('tractor_link_id', 0, tractor))
    if trailer: p.append(('trailer_link_id', 0, trailer))
    return cu_rec(p)
def cu_file(units):
    import struct as _s
    return _s.pack('<II', 2, len(units)) + b''.join(units)
def cu_names(data):
    import struct as _s, re as _re
    n = _s.unpack_from('<I', data, 4)[0]
    return n, _re.findall(rb'name\x00\x02([^\x00]*)\x00', data)

def mod(g, name, files, tdfmm=None):
    d = os.path.join(g, 'mods', name)
    shutil.rmtree(d, ignore_errors=True)
    for rel, text in files.items():
        p = os.path.join(d, rel)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        if isinstance(text, bytes): open(p, 'wb').write(text)   # binary files (placed units)
        else: open(p, 'w', encoding='utf-8', newline='').write(text)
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

def suggest(exe, g):   # the slot-type tracer (📄5.3n): two launchers copied from the game's pair my_rpg with rpg; the file only grows
    d = os.path.join(g, 'mods', 'sg_a')
    mod(g, 'sg_a', {'basis/scripts/species/inventory_items.xml': book({'s': [['sysname', 'slot_type', 'item_type', 'hover_icon', 'squad_gunmount'],
        ['my_l1', 'my_rpg', 'weapon', 'h_rpg', 'my_m1'], ['my_l2', 'my_rpg,my_hero', 'weapon', 'h_rpg', 'm_rpg'], ['my_g1', 'my_gl', 'weapon', 'h_gl', 'm_gl']]}),
        'basis/scripts/species/gun_mounts.xml': book({'s': [['sysname', 'gun'], ['my_m1', 'g_rpg']]}),
        'EMM Files/slot_types.txt': 'my_hero = hero\n'})
    try:
        r = subprocess.run([exe, 'suggest-slots', '--game', g, d, '--write'], capture_output=True, text=True)
        assert r.returncode == 0, r.stderr
        assert 'my_rpg = rpg' in r.stdout and 'my_gl' not in r.stdout, r.stdout   # one item isn't enough
        t = open(os.path.join(d, 'EMM Files', 'slot_types.txt')).read()
        assert t == 'my_hero = hero\nmy_rpg = rpg\n', t
        r = subprocess.run([exe, 'suggest-slots', '--game', g, d, '--write'], capture_output=True, text=True)
        assert '0 lines added' in r.stdout and open(os.path.join(d, 'EMM Files', 'slot_types.txt')).read() == t, r.stdout
        print('PASS suggest_slots')
        return True
    except Exception as e:
        print(f'FAIL suggest_slots: {e!r}')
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
    # a full overhaul for the classes: a changed squad, a new one, a shop list with a new and an existing squad added,
    # a changed and a new icon, a changed model
    mod(g, 'c_full', {'basis/scripts/species/squads.xml': book({'tanks': [['sysname', 'cost'], ['sq_a', '99'], ['sq_b', '20'], ['sq_c', '30'], ['sq_new', '5']]}),
                      'basis/scripts/species/shop_presets.xml': book({'shops': [['sysname', 'squads', 'tanks'], ['sector_1', 'sq_a:3,sq_b,sq_new:2,sq_c', 'tank_a']]}),
                      'basis/textures/ui/pictures/icon_a.dds': 'MOD-ICON', 'basis/textures/ui/pictures/icon_new.dds': 'NEW-ICON',
                      'basis/models/vehicles/tank_a.model': 'MOD-MODEL'})
    # the shop list forms vanilla uses: a pick from alternatives (a;b), a loadout (car@preset), another case
    mod(g, 'c_alts', {'basis/scripts/species/squads.xml': book({'tanks': [['sysname', 'cost'], ['sq_a', '10'], ['sq_b', '20'], ['sq_c', '30'], ['sq_alt', '5'], ['sq_car', '6']]}),
                      'basis/scripts/species/shop_presets.xml': book({'shops': [['sysname', 'squads', 'tanks'], ['sector_1', 'sq_a:3,sq_b,sq_b;sq_alt:2,SQ_A,sq_car@pre', 'tank_a']]})})
    # slot-type maps (📄5.3n): sm_a renames its own inf_rpg to the game's rpg; names inside longer names and other columns stay
    SM_WS = book({'s': [['sysname', 'slot_type', 'squad_default_item'], ['slot_rifle', 'rifles', 'item_rifle'], ['slot_rk', 'inf_rpg', 'item_stinger'], ['inf_rpg', 'inf_rpg_x', 'item_both']]})
    SM_IT = book({'s': [['sysname', 'slot_type', 'note'], ['item_rifle', 'rifles', ''], ['item_stinger', 'inf_rpg, inf_lgn', 'inf_rpg'], ['item_both', 'inf_rpg,rpg', '']]})
    mod(g, 'sm_a', {'basis/scripts/species/weapon_slots.xml': SM_WS, 'basis/scripts/species/inventory_items.xml': SM_IT,
                    'EMM Files/slot_types.txt': '# Re:Fate-like names\ninf_rpg = rpg\nnot two names here\ninf_lgn\tlgn\n'})
    mod(g, 'sm_n', {'basis/scripts/species/weapon_slots.xml': SM_WS, 'basis/scripts/species/inventory_items.xml': SM_IT})
    # Combine, squads: a squad record and its soldiers share a squad_id; both mods fill slots 7 and 8 differently
    def cu_squad(prefix, sid, typ, x): return [cu_unit(typ, prefix, x, 0, squad=sid), cu_unit(typ + '_m', prefix + '_1', x + 1, 0, squad=sid), cu_unit(typ + '_m', prefix + '_2', x + 2, 0, squad=sid)]
    mod(g, 'cq_b', {'basis/spawns/q.units.swp': cu_file(cu_squad('b7', 7, 'Fnd_inf', 0) + cu_squad('b8', 8, 'Fnd_rng', 50)),
                    'basis/spawns/q.swt': cb_script([cb_trig(1, 't', [cb_act(2, 'a_waitTime', ['5'])])])})
    mod(g, 'cq_a', {'basis/spawns/q.units.swp': cu_file(cu_squad('a7', 7, 'Founders_inf', 0) + cu_squad('a8', 8, 'Founders_rng', 50))})
    # Combine, placed units: cu_a's script names 'boss'
    mod(g, 'cu_b', {'basis/spawns/m.units.swp': cu_file([cu_unit('T1', 'boss', 0, 0, 1), cu_unit('T1', 'b2', 100, 0), cu_unit('T2', 'b3', 200, 0, 5, trailer=6),
                                                        cu_unit('T3', 'b4', 205, 0, 6, tractor=5)]),
                    'basis/spawns/m.swt': cb_script([cb_trig(1, 't', [cb_act(2, 'a_gotoIfObjectAlive', ['boss', 'x'])])])})
    mod(g, 'cu_a', {'basis/spawns/m.units.swp': cu_file([cu_unit('T1', 'a1', 100, 0), cu_unit('T4', 'a2', 300, 0), cu_unit('T5', 'a3', 1, 1),
                                                        cu_unit('T6', 'a4', 400, 0, 1)])})
    # Combine: cb_a (top) and cb_b share 'wave1'; a wait splits it in two stretches; cb_a names a1 elsewhere
    W = cb_act(90, 'a_waitTime', ['10'])
    mod(g, 'cb_a', {'basis/spawns/cb.swt': cb_script([
        cb_trig(1, 'wave1', [cb_spawn(11, 'a1', 'g1', 'tankA', 'z1'), cb_spawn(12, 'a2', 'g1', 'tankA', 'z2'), cb_spawn(13, 'a3', 'g2', 'infA', 'z1'), W,
                             cb_spawn(14, 'a4', 'g3', 'tankA', 'z3')]),
        cb_trig(2, 'check', [cb_act(21, 'a_gotoIfObjectAlive', ['a1', 'lbl'])])])})
    mod(g, 'cb_b', {'basis/spawns/cb.swt': cb_script([
        cb_trig(1, 'wave1', [cb_spawn(11, 'b1', 'g1', 'tankA', 'z1'), cb_spawn(12, 'b2', 'g1', 'tankB', 'z2'), cb_spawn(13, 'b3', 'g4', 'infB', 'z1'), W,
                             cb_spawn(14, 'b4', 'g3', 'tankA', 'z3')]),
        cb_trig(2, 'check', [cb_act(21, 'a_gotoIfObjectAlive', ['b1', 'lbl'])])])})
    mod(g, 'cb_c', {'basis/spawns/cb.swt': cb_script([   # two waits: another structure
        cb_trig(1, 'wave1', [cb_spawn(11, 'c1', 'g5', 'tankC', 'z1'), W, W, cb_spawn(14, 'c4', 'g3', 'tankC', 'z3')])])})
    # a new squad with a new slot and item (Units and Weapons): with Weapons off its slot is missing
    mod(g, 'c_slots', {'basis/scripts/species/squads.xml': book({'tanks': [['sysname', 'cost', 'weapon_slots_standard'], ['sq_a', '10', 'slot_rifle'], ['sq_b', '20', ''], ['sq_c', '30', ''], ['sq_x', '1', 'slot_new']]}),
                       'basis/scripts/species/weapon_slots.xml': book({'s': [['sysname', 'slot_type', 'squad_default_item'], ['slot_rifle', 'rifles', 'item_rifle'], ['slot_new', 'new', 'item_new']]}),
                       'basis/scripts/species/inventory_items.xml': book({'s': [['sysname', 'slot_type'], ['item_rifle', 'rifles'], ['item_new', 'new']]})})
    # a modules table from before the game added mod_turret (a game patch); the car still names it
    mod(g, 'old_modules', {'basis/scripts/species/modules.xml': book({'voices': [['sysname', 'hp'], ['mod_hull', '15']]})})
    FX, FR = 'basis/scripts/species/forces.xml', 'basis/scripts/species/forces_relations.xml'
    for name, add in (('fa2', ['a1', 'a2']), ('fb2', ['b1', 'b2']), ('fa1', ['a1']), ('fb1', ['b1'])):
        mod(g, name, {FX: forces_book(F18 + add), FR: relations_book(F18 + add)})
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

    def run(case, mods, check, user_types=None, default='merge', class_rules=False):
        top['mods'] = mods
        json.dump([{'enabled': True, 'folder': m} for m in mods], open(os.path.join(user, 'mods', 'mods.json'), 'w'))
        ut = os.path.join(user, 'mods', 'tdfmm.json')  # the player's load types (the MODS menu's drop-downs, 📄5.3h)
        if user_types is not None: json.dump(user_types, open(ut, 'w'))
        elif os.path.exists(ut): os.remove(ut)
        out = os.path.join(work, 'out_' + case)
        args = [exe, 'build', '--game', g, '--user', user, '--out', out, '--workshop', os.path.join(work, 'ws')]
        if default: args += ['--default-mode', default]   # the cases test merging; '' = the engine's own default
        if not class_rules: args += ['--no-class-rules']   # the older cases test the merges themselves (scripts too)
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
    def c_user_type_case(out, rep):   # the player's types apply though tdfmm.json spells the folders differently
        assert 's_drop_old (replace)' in rep and 'user type' not in rep.lower().split('mods, top')[0], rep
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
    def c_forces_over(out, rep):   # 22 forces: nothing written for either file, the report and status say why
        assert not os.path.exists(os.path.join(out, 'basis/scripts/species/forces.xml')), 'forces.xml written'
        assert not os.path.exists(os.path.join(out, 'basis/scripts/species/forces_relations.xml')), 'relations written'
        assert '22 forces (the game allows 20)' in rep, rep
    def c_forces_twenty(out, rep):   # 20: merged, square, rows and columns in the same order
        b = read_book(eff(out, 'basis/scripts/species/forces_relations.xml'))['items']
        assert 'a1' in b and 'b1' in b and b['a1']['b1'] == '' and b['b1']['b1'] == '1', b
        f = read_book(eff(out, 'basis/scripts/species/forces.xml'))['items']
        assert len(f) == 20, f
        assert 'factions check' not in rep, rep
    # ---- the classes (0.3, 📄5.3m), with the class rules on
    def rd(out, rel): return open(os.path.join(out, rel), encoding='utf-8').read() if os.path.exists(os.path.join(out, rel)) else None
    def c_new_content(out, rep):   # the preset: new squad in, its shop entry in, nothing else; existing icon/model hidden
        sq = read_book(eff(out, 'basis/scripts/species/squads.xml'))['tanks']
        assert sq['sq_a']['cost'] == '10' and 'sq_new' in sq, sq
        sh = read_book(eff(out, 'basis/scripts/species/shop_presets.xml'))['shops']
        assert sh['sector_1']['squads'] == 'sq_a:3,sq_b,sq_new:2', sh
        assert 'new items added: sq_new' in rep, rep
        assert rd(out, 'basis/textures/ui/pictures/icon_a.dds') == 'VANILLA-ICON', 'icon not hidden'
        assert rd(out, 'basis/textures/ui/pictures/icon_new.dds') is None, 'new icon written'
        assert rd(out, 'basis/models/vehicles/tank_a.model') == 'VANILLA-MODEL', 'model not hidden'
    def c_slot_map(out, rep):   # a Replace mod with a map: its slot types renamed as whole names, in its slot-type cells only
        ws = read_book(eff(out, 'basis/scripts/species/weapon_slots.xml'))['s']
        it = read_book(eff(out, 'basis/scripts/species/inventory_items.xml'))['s']
        assert ws['slot_rk']['slot_type'] == 'rpg' and ws['inf_rpg']['slot_type'] == 'inf_rpg_x', ws
        assert it['item_stinger']['slot_type'] == 'rpg, lgn' and it['item_stinger']['note'] == 'inf_rpg', it
        assert it['item_both']['slot_type'] == 'rpg', it
        assert 'slot types renamed by EMM Files/slot_types.txt: 2 cells' in rep and 'slot types renamed by EMM Files/slot_types.txt: 1 cell\n' in rep, rep
        assert 'line 3 isn' in rep, rep
    def c_slot_map_none(out, rep):   # the same mod without a map: left to the game (Replace, one copy)
        assert not os.path.exists(os.path.join(out, 'basis/scripts/species/inventory_items.xml')), 'written'
        assert 'slot types renamed' not in rep, rep
    def c_icons_add_only(out, rep):   # Add only on icons is Off: the changed icon hidden, the new one loads from the mod
        assert rd(out, 'basis/textures/ui/pictures/icon_a.dds') == 'VANILLA-ICON', 'icon not hidden'
        assert rd(out, 'basis/textures/ui/pictures/icon_new.dds') is None, 'new icon written'
    def c_replace_all(out, rep):
        sq = read_book(eff(out, 'basis/scripts/species/squads.xml'))['tanks']
        assert sq['sq_a']['cost'] == '99', sq
        assert rd(out, 'basis/textures/ui/pictures/icon_a.dds') is None, 'icon hidden'
    # cb_a on Combine above cb_b (Replace: combined into); cb_c another base
    CB = {'cb_a': {'mode': 'merge', 'classes': {'campaign': 'combine'}}, 'cb_b': {'mode': 'replace'}, 'cb_c': {'mode': 'replace'}}
    def c_combine(out, rep):   # 6 units, a1 the same spawn as b1: 3 kept (the average): b1 (named), b3 (group g4), a2
        t = rd(out, 'basis/spawns/cb.swt')
        assert t is not None, rep
        w1 = t[t.index('<Name>wave1</Name>'):t.index('</Trigger>')]
        units = [u for u in ('a1', 'a2', 'a3', 'a4', 'b1', 'b2', 'b3', 'b4') if '<Param>%s</Param>' % u in w1]
        assert units == ['a2', 'b1', 'b3', 'b4'], (units, w1)   # b2 and a3 out, a1 and a4 duplicates
        assert w1.index('b3') < w1.index('a2') < w1.index('a_waitTime') < w1.index('b4'), w1   # after cb_b's last spawn of the stretch
        assert "'b1'" not in t and '<Param>b1</Param>\n<Param>lbl' in t, t   # cb_b's own 'check' trigger
        import re as _re
        g = _re.findall(r'guid="(\d+)"', t)
        assert len(g) == len(set(g)), g   # the added action has a guid of its own
        assert 'combined into cb_b' in rep, rep
    def c_combine_units(out, rep):   # 8 units, average 4: boss (named), a2, b2, then b3 with its trailer b4
        p = os.path.join(out, 'basis/spawns/m.units.swp')
        assert os.path.exists(p), rep
        n, names = cu_names(open(p, 'rb').read())
        assert n == 5 and sorted(names) == [b'a2', b'b2', b'b3', b'b4', b'boss'], (n, names, rep)
        assert 'too close' in rep and 'entity id taken' in rep and '1 the same in both' in rep, rep
    def c_combine_squads(out, rep):   # squads 7 and 8 in both, other soldiers: one whole squad from each mod, no mixing
        n, names = cu_names(open(os.path.join(out, 'basis/spawns/q.units.swp'), 'rb').read())
        assert n == 6 and sorted(names) == [b'a8', b'a8_1', b'a8_2', b'b7', b'b7_1', b'b7_2'], (n, names, rep)
    def c_combine_struct(out, rep):   # cb_a's wave1 has one wait, cb_c's (the base) two: left as cb_c has it, reported
        assert 'another structure' in rep, rep
    def c_combine_one(out, rep):   # one mod on Combine, none below: its file, nothing written
        assert rd(out, 'basis/spawns/cb.swt') is None, rep
    # Run in (📄5.3m §3): c_full changes sq_a to 99 and ships icon_a.dds; the Canada DLC has no copy of either
    SQ, ICON = 'scripts/species/squads.xml', 'textures/ui/pictures/icon_a.dds'
    def c_run_not_dlc(out, rep):   # runs in base mode only: the DLC's layer carries the game's copies
        assert read_book(eff(out, 'basis/' + SQ))['tanks']['sq_a']['cost'] == '99'
        assert read_book(os.path.join(out, 'dlc/Canada/basis/' + SQ))['tanks']['sq_a']['cost'] == '10'
        assert rd(out, 'basis/' + ICON) is None and rd(out, 'dlc/Canada/basis/' + ICON) == 'VANILLA-ICON'
    def c_run_not_base(out, rep):   # runs in the DLC only: the base layer hides it, the DLC's layer shows it again
        assert read_book(os.path.join(out, 'basis/' + SQ))['tanks']['sq_a']['cost'] == '10'
        assert read_book(os.path.join(out, 'dlc/Canada/basis/' + SQ))['tanks']['sq_a']['cost'] == '99'
        assert rd(out, 'basis/' + ICON) == 'VANILLA-ICON' and rd(out, 'dlc/Canada/basis/' + ICON) == 'MOD-ICON'
    def c_run_all(out, rep):   # runs everywhere: nothing written for the DLC
        assert not os.path.exists(os.path.join(out, 'dlc/Canada/basis/' + SQ)) and rd(out, 'dlc/Canada/basis/' + ICON) is None
    def c_icons_off(out, rep):   # one class off: the icon hidden, the tables merged as the mod says
        assert rd(out, 'basis/textures/ui/pictures/icon_a.dds') == 'VANILLA-ICON', 'icon not hidden'
        assert rd(out, 'basis/models/vehicles/tank_a.model') is None, 'model hidden'
        sq = read_book(eff(out, 'basis/scripts/species/squads.xml'))['tanks']
        assert sq['sq_a']['cost'] == '99', sq
    def c_weapons_off(out, rep):   # a table class off: the game's table is written over the mod's
        assert guns(out)['gun_b']['damage'] == '20', guns(out)
    def c_campaign_replace(out, rep):   # scripts aren't merged with the class rules on: the top mod's whole file
        s = text(out, 'basis/spawns/test.swt')
        assert '<Name>one</Name>' in s and '<Name>two</Name>' not in s, s
    def c_files_beat_class(out, rep):   # a per-file pattern still merges scripts
        s = text(out, 'basis/spawns/test.swt')
        assert '<Name>one</Name>' in s and '<Name>two</Name>' in s, s
    def c_allow_remove_off(out, rep):
        b = read_book(eff(out, 'basis/scripts/species/rel.xml'))['items']
        assert 'civilian' in b and 'bandits' in b, b
        assert 'removed (not in its copy)' not in rep, rep
    def c_refs_ok(out, rep):
        assert 'main game: 0 missing slots, 0 missing default items' in rep, rep
    def c_alts(out, rep):   # the pick and the loadout entry are new content; SQ_A is sq_a; none of them reported missing
        sh = read_book(eff(out, 'basis/scripts/species/shop_presets.xml'))['shops']
        assert sh['sector_1']['squads'] == 'sq_a:3,sq_b,sq_b;sq_alt:2,sq_car@pre', sh
        assert '0 shop entries for missing content' in rep, rep
    def c_links_missing(out, rep):   # Replace with the old table: mod_turret gone, the car names it
        assert '1 modules named but missing' in rep and 'cars car_a: modules mod_turret missing' in rep, rep
    def c_links_ok(out, rep):
        assert 'links between vehicle and weapon tables: none missing' in rep, rep
    def c_refs_missing(out, rep):   # Weapons off: the new squad's slot isn't loaded
        assert 'main game: 1 missing slots' in rep and 'squad sq_x: slot slot_new missing' in rep, rep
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
        # tdfmm.json and mods.json may spell a folder in different cases (4 Dec): still the same mod
        run('user_type_case', ['s_gb_old', 's_drop_old'], c_user_type_case, user_types={'S_Drop_Old': {'mode': 'replace'}, 'S_GB_OLD': {'mode': 'Merge'}}),
        run('swt_same_trigger', ['s_start2', 's_start'], c_swt_clash),
        # a vanilla element missing from a mod's copy was removed by its author (Uprising Sandbox's sector_shaffle)
        run('swt_removed', ['s_one_r', 's_drop'], c_swt_removed),
        run('swt_partial_keeps', ['s_part', 's_one_r'], c_swt_partial_keeps),
        run('swt_small_keeps', ['s_one', 's_drop_old'], c_swt_small_keeps),
        run('table_removed', ['r_drop'], c_rel_removed),
        run('class_new_content', ['c_full'], c_new_content, user_types={'c_full': {'mode': 'merge', 'preset': 'new_content_only'}}, class_rules=True),
        run('combine', ['cb_a', 'cb_b'], c_combine, user_types=CB, class_rules=True),
        run('combine_units', ['cu_a', 'cu_b'], c_combine_units, user_types={'cu_a': {'mode': 'merge', 'preset': 'combine'}, 'cu_b': {'mode': 'replace'}}, class_rules=True),
        run('combine_squads', ['cq_a', 'cq_b'], c_combine_squads, user_types={'cq_a': {'mode': 'merge', 'preset': 'combine'}, 'cq_b': {'mode': 'replace'}}, class_rules=True),
        run('combine_structure', ['cb_a', 'cb_c'], c_combine_struct, user_types=CB, class_rules=True),
        run('combine_one', ['cb_a'], c_combine_one, user_types=CB, class_rules=True),
        run('run_in_not_dlc', ['c_full'], c_run_not_dlc, user_types={'c_full': {'mode': 'merge', 'off_in': ['Canada']}}, class_rules=True),
        run('run_in_not_base', ['c_full'], c_run_not_base, user_types={'c_full': {'mode': 'merge', 'off_in': ['campaign']}}, class_rules=True),
        run('run_in_all', ['c_full'], c_run_all, user_types={'c_full': {'mode': 'merge'}}, class_rules=True),
        run('class_replace_all', ['c_full'], c_replace_all, user_types={'c_full': {'mode': 'merge', 'preset': 'replace_all'}}, class_rules=True),
        run('slot_map', ['sm_a'], c_slot_map, user_types={'sm_a': {'mode': 'replace'}}, class_rules=True),
        run('slot_map_merge', ['sm_a'], c_slot_map, user_types={'sm_a': {'mode': 'merge'}}, class_rules=True),
        run('slot_map_none', ['sm_n'], c_slot_map_none, user_types={'sm_n': {'mode': 'replace'}}, class_rules=True),
        run('class_icons_add_only', ['c_full'], c_icons_add_only, user_types={'c_full': {'mode': 'append'}}, class_rules=True),
        run('class_icons_append', ['c_full'], c_icons_add_only, user_types={'c_full': {'mode': 'merge', 'classes': {'icons': 'append'}}}, class_rules=True),
        run('class_icons_off', ['c_full'], c_icons_off, user_types={'c_full': {'mode': 'merge', 'classes': {'icons': 'off'}}}, class_rules=True),
        run('class_weapons_off', ['m_dmg'], c_weapons_off, user_types={'m_dmg': {'mode': 'merge', 'classes': {'weapons': 'off'}}}, class_rules=True),
        run('class_campaign_replace', ['s_one', 's_two'], c_campaign_replace, class_rules=True),
        run('class_files_beat_class', ['s_one', 's_two'], c_files_beat_class, user_types={m: {'mode': 'merge', 'files': {'spawns/*.swt': 'merge'}} for m in ('s_one', 's_two')}, class_rules=True),
        run('refs_ok', ['c_slots'], c_refs_ok, class_rules=True),
        run('links_missing', ['old_modules'], c_links_missing, user_types={'old_modules': {'mode': 'replace'}}, class_rules=True),
        run('links_ok', ['old_modules'], c_links_ok, user_types={'old_modules': {'mode': 'merge'}}, class_rules=True),
        run('shop_list_forms', ['c_alts'], c_alts, user_types={'c_alts': {'mode': 'merge', 'preset': 'new_content_only'}}, class_rules=True),
        run('refs_missing', ['c_slots'], c_refs_missing, user_types={'c_slots': {'mode': 'merge', 'classes': {'weapons': 'off'}}}, class_rules=True),
        run('class_allow_remove_off', ['r_drop'], c_allow_remove_off, user_types={'r_drop': {'mode': 'merge', 'allow_remove': False}}, class_rules=True),
        run('forces_over_20', ['fa2', 'fb2'], c_forces_over),
        run('forces_twenty', ['fa1', 'fb1'], c_forces_twenty),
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
        suggest(exe, g),
        in_mod_folder(exe, work, g, user),
    ])
    print('ALL PASS' if ok else 'SOME FAILED')
    return 0 if ok else 1

if __name__ == '__main__':
    sys.exit(main())
