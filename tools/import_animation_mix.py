"""Import optional Punchy first-person tracks into a new mix directory.

Pass pack IDs in descending resource priority. Existing caches are never
overwritten and no pack code or arbitrary zip paths are executed/extracted.
"""
import argparse
from hashlib import sha256
from pathlib import Path
import re
import tempfile
from zipfile import ZipFile
from export_animations import compile_group, decode, encode, verify, MAX_BYTES

ROOTS = ('assets/minecraft/punchy/', 'resourcepacks/punchy/assets/minecraft/punchy/')
FIELDS = ('name', 'animation', 'start', 'looping', 'end', 'keep_looping',
          'stage_1', 'stage_2', 'stage_3', 'stage_1_cancel', 'stage_2_cancel', 'stage_3_cancel',
          'var_1', 'var_2', 'var_3', 'critical_hit', 'critical_var_1', 'critical_var_2',
          'critical_var_3', 'throw', 'pull')
ACTIONS = {'attack', 'mining_v2', 'mining', 'inspect', 'triggerable', 'useitem',
           'use_crossbow', 'use_crossbow_shot', 'use_shield', 'use_bow', 'spear_charge',
           'hand_in', 'hand_out', 'eating', 'drinking', 'fishingrod', 'use_drink'}

def text_field(entry, *fields):
    return next((entry[k].strip() for k in fields if isinstance(entry.get(k), str) and entry[k].strip()), '')

def trigger_id(entry):
    # Punchy 3.2d TriggerableKeybinds.idFor normalizes before registering a key.
    value = text_field(entry, 'id', 'name', 'animation', 'key')
    return re.sub('[^a-z0-9.-]', '_', value.lower())

def triggers(groups, tuning, index, data, controls):
    clips = {c['name']: data['animations'][n] for n,c in index['clips'].items() if 'events_only' not in c}
    profiles = [('kind:' + k.lower(), p) for k,p in tuning.get('item', {}).items()]
    profiles += [('specific:' + k.lower(), p) for k,p in tuning.get('itemSpecific', {}).items()]
    for slot, profile in profiles:
        for entry in profile.get('customAnimation', ()):
            if text_field(entry, 'type').lower() != 'triggerable':
                continue
            ident = trigger_id(entry)
            name = text_field(entry, 'name', 'animation')
            if not name or ident in ('punchy_sword_inspect_rework','punchy_sword_inspect_old'):
                continue
            title = text_field(entry, 'title', 'name', 'animation', 'id')
            if not 1<=len(ident)<=100 or not 1<=len(title.encode())<=160 or re.search(r'[\x00-\x1f\x7f|]',title):
                raise ValueError(f'Invalid animation shortcut for {slot}')
            for side in ('right', 'left'):
                variant = name + '_' + side
                actual = variant if variant in clips else name
                clip = clips.get(actual, {})
                arm = clip.get('bones', {}).get(side + '_arm', {})
                if not (clip.get('animation_length', 0)>0 and ('position' in arm or 'rotation' in arm)):
                    continue
                # The manifest contains no executable key mapping. Imported
                # shortcuts start unbound even when the pack supplies a key.
                controls.setdefault(ident, title)
                if len(controls)>28:
                    raise ValueError('Too many new animation shortcuts (maximum 28)')
                alias = '@' + ident + '/' + side
                routes = groups.setdefault(slot, {}).setdefault('triggerable', {})
                if routes.setdefault(alias, actual) != actual:
                    raise ValueError(f'Conflicting trigger {ident} in {slot}')

def entries(profile):
    result = {}
    for entry in profile.get('customAnimation', ()):
        action = str(entry.get('type', '')).strip().lower()
        if action not in ACTIONS:
            continue
        identifier = trigger_id(entry) if action == 'triggerable' else ''
        for field in FIELDS:
            name = entry.get(field)
            if isinstance(name, str) and name.strip():
                result[action, identifier, field] = name.strip()
    return result

def slots(tuning):
    data = {'kind:' + k.lower(): entries(v) for k, v in tuning.get('item', {}).items()}
    data.update({'specific:' + k.lower(): entries(v) for k, v in tuning.get('itemSpecific', {}).items()})
    if 'emptyHand' in tuning:
        data['kind:empty_hand'] = entries(tuning['emptyHand'])
    return data

def infer(item):
    for suffix in ('pickaxe','axe','shovel','spear','hoe','sword'):
        if item.endswith('_' + suffix):
            return 'kind:' + suffix
    if item in ('minecraft:bow','minecraft:crossbow','minecraft:mace','minecraft:shield','minecraft:trident'):
        return 'kind:' + item.split(':')[1]
    return 'kind:ingredient'

def pack_data(path):
    sources, tuning, size = [], {}, 0
    with ZipFile(path) as z:
        if len(z.namelist()) != len(set(z.namelist())):
            raise ValueError('Duplicate paths in pack')
        for name in sorted(z.namelist()):
            root = next((x for x in ROOTS if name.startswith(x)), None)
            if not root:
                continue
            rel = name[len(root):]
            compat = rel in ('compat/item_tuning.json','compat/tuning_template.json')
            if not compat and not re.fullmatch(r'animations/[A-Za-z0-9_.-]+\.animation\.json', rel):
                continue
            size += z.getinfo(name).file_size
            if size > MAX_BYTES:
                raise ValueError('Excessive animation data')
            data = decode(z.read(name))
            if compat:
                if tuning:
                    raise ValueError('Ambiguous tuning files')
                tuning = data
            else:
                sources.append((name, data['animations']))
    if not sources:
        raise ValueError('No first-person Punchy animation file')
    return sources, tuning

def aliases(base, overlay, tuning):
    stock = base['tuning']
    originals, custom = slots(stock), slots(tuning)
    defaults = entries({'customAnimation':stock.get('default_animations', ())})
    defaults = {k:v for k,v in defaults.items() if k[0] in ('eating','drinking','hand_in','hand_out')}
    changed = entries({'customAnimation':tuning.get('default_animations', ())})
    originals.setdefault('kind:ingredient', {})
    names = {v['name']:v for v in base['clips'].values() if 'events_only' not in v}
    supplied = {v['name']:v for v in overlay['clips'].values() if 'events_only' not in v}
    # When the base already ships native potion routes, bind their optional
    # replacements to the existing overlay keys instead of the plain throw.
    for item in ('experience_bottle','splash_potion','lingering_potion','potion','honey_bottle','ominous_bottle'):
        slot = 'specific:minecraft:' + item
        route = 'throwing_pose_' + item
        if route + '_right' in names:
            originals[slot] = {('hand_in','','name'):route, ('useitem','','name'):'throw_potions'}
        elif item in ('potion','honey_bottle','ominous_bottle') and 'use_drink_right' in names:
            originals[slot] = {('use_drink','','name'):'drink_honey' if item=='honey_bottle' else 'use_drink'}
    groups, families = {}, {}
    for key in sorted(originals.keys() | custom.keys()):
        setup, replacement = originals.get(key, {}), custom.get(key, {})
        if key.startswith('specific:'):
            item = key[9:]
            spec = tuning.get('itemSpecific', {}).get(item, stock.get('itemSpecific', {}).get(item, {}))
            family = 'kind:' + spec['kind'].lower() if spec.get('kind') else infer(item)
            if item in ('minecraft:egg','minecraft:ender_pearl','minecraft:experience_bottle','minecraft:splash_potion',
                        'minecraft:lingering_potion','minecraft:wind_charge','minecraft:ender_eye','minecraft:snowball'):
                family = 'kind:throw_group'
            families[item] = family
            setup = originals.get(family, {}) | setup
            if key not in custom:
                continue
        if key.startswith('kind:') and not setup and key != 'kind:ingredient':
            continue
        refs = defaults | setup
        for field, target in refs.items():
            action, trigger, role = field
            actual = replacement.get(field, changed.get(field,target) if field in defaults else target)
            if key.startswith('specific:') and field not in replacement:
                continue
            for side in ('', '_right', '_left'):
                before = target + side
                if before not in names:
                    continue
                after = actual + side
                if after not in supplied and side and actual in supplied:
                    after = actual
                if after not in supplied:
                    continue
                if names[before]['source'].endswith('/potion.animation.json') and not supplied[after]['source'].endswith('/potion.animation.json'):
                    raise ValueError(f'Expected potion.animation.json for {before}')
                if names[before]['v2'] != supplied[after]['v2']:
                    raise ValueError(f'Incompatible animation format for {before}')
                bucket = groups.setdefault(key, {}).setdefault(action, {})
                if bucket.setdefault(before, after) != after:
                    raise ValueError(f'Conflicting aliases for {key} {before}')
    return groups, families, set(originals)

def build(base_dir, destination, packs):
    if destination.exists():
        raise FileExistsError('Choose an unused mix folder')
    if not 1 <= len(packs) <= 16:
        raise ValueError('Expected 1 to 16 packs')
    base = decode((base_dir/'index.json').read_bytes())
    if base.get('group') != 'first' or 'tuning' not in base:
        raise ValueError('Use the exported base first-person cache')
    verify(base_dir)
    catalog = {'schema':1,'packs':[],'stock':{},'families':{}}
    controls = {}
    seen, total = set(), 0
    destination.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=destination.parent) as staging:
        cache = Path(staging)/'mix'
        for n, (pack_id, path) in enumerate(packs):
            ident = pack_id.strip().lower().removeprefix('pack:')
            if not re.fullmatch(r'[a-z0-9_.:-]{1,100}',ident) or ident.endswith(':punchy') or ident in (
                    'punchy','punchy_default','vanilla','mod_resources') or ident in seen:
                raise ValueError(f'Reserved or duplicate pack ID {ident}')
            seen.add(ident)
            sources, tuning = pack_data(path)
            data, idx = compile_group(sources,'first')
            idx['skeleton'] = base['skeleton']
            groups, families, originals = aliases(base,idx,tuning)
            triggers(groups, tuning, idx, data, controls)
            if not groups:
                raise ValueError(f'{ident} has no compatible first-person action replacements')
            payload = encode(data)
            idx['animation_sha256'] = sha256(payload).hexdigest()
            total += idx['counts']['keys']
            if total > 262144 or len(payload) > (32 << 20):
                raise ValueError('Animation cache exceeds native limits')
            folder = cache/str(n)
            (folder/'animations').mkdir(parents=True)
            (folder/'index.json').write_bytes(encode(idx))
            (folder/'animations/player.animation.json').write_bytes(payload)
            verify(folder)
            catalog['families'].update({k:v for k,v in families.items() if k not in catalog['families']})
            catalog['packs'].append({'id':'pack:'+ident,'slots':groups})
            for key, group in groups.items():
                if key not in originals:
                    continue
                for action, values in group.items():
                    catalog['stock'].setdefault(key,{}).setdefault(action,{}).update({k:k for k in values})
        if controls:
            catalog['triggers'] = [{'id': k, 'title': v} for k,v in controls.items()]
        payload = encode(catalog)
        if len(payload)>1024*1024:
            raise ValueError('Animation catalogue too large')
        (cache/'catalog.json').write_bytes(payload)
        cache.rename(destination)
        return catalog

if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('base',type=Path,help='Unmodified config/first folder')
    p.add_argument('output',type=Path,help='New output folder to install at config/first/mix')
    p.add_argument('--pack',action='append',nargs=2,required=True,metavar=('ID','ARCHIVE'),
                   help='Highest priority first')
    args=p.parse_args()
    packs = [(name,Path(path)) for name,path in args.pack]
    result = build(args.base,args.output,packs)
    print('Imported',len(result['packs']),'packs')
