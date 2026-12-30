"""Local restoration bootstrap. Only runs inside the separately named test APK."""
import os
import time
import traceback
import json
import sys
import unreal_engine as ue

_started = False
_attempted = False
_born = time.time()
_last = 0
_ticker = None

def publish_loadout():
    import gg
    from System.ConfigHelper import ConfigHelper
    from zuzong_catalog import CATALOG
    helper=gg.configData.config_helper
    profile=sys.modules['zuzong_runtime'].load_profile()
    ids=CATALOG['hero_ids']
    owned=profile.get('owned_heroes',ids)
    full=profile.get('full_collection',False)
    owned_items=profile.get('progression_v19',{}).get('owned_items',[])+[int(k) for k,v in profile.get('progression_v19',{}).get('timed_items',{}).items() if v>time.time()]
    helper.send_data_to_battle(ConfigHelper.NEED_TRAIN_TUTORIAL,'0')
    helper.send_data_to_battle(ConfigHelper.USE_ADVANCE_TUTORIAL,'0')
    helper.send_data_to_battle(ConfigHelper.FILTER_NOT_AVAILABLE_HERO,'0')
    helper.send_data_to_battle(ConfigHelper.AVAILABLE_HERO_ID_LIST,json.dumps({'LIST':ids}))
    helper.send_data_to_battle(ConfigHelper.UNLOCK_HERO_ID_LIST,json.dumps({'LIST':owned}))
    from tables import HeroSkin_Table
    available=getattr(gg.subPackageData,'_zuzong_mounted_resource_ids',set())
    hero_skins=[{'hero_id':hid,'skin_lst':[sid for sid,row in HeroSkin_Table.get_all().items() if row.get('Heros_ID')==hid and sid in available and (full or sid in owned_items or sid==__import__('tables.Heros_Table',fromlist=['get_var']).get_var(hid,'DefaultSkin_ID'))]} for hid in ids]
    hero_items=[]
    for hid in ids:
        melee=next((item['item_id'] for item in gg.heroshowData.hero_unlock_info.get(hid,{}).get('_optional',{}).get('weapon_list',[]) if item.get('state',0)>0),0)
        hero_items.append({'HeroID':hid,'Heirloom':melee,'bHeirloomLocked':False,'bHeirloomLocked_Real':False})
    helper.send_data_to_battle(ConfigHelper.TRAIN_HERO_ITEM_DATA,json.dumps({'bHeirloomFirst':bool(gg.weaponData.get_melee_priority()) and any(row['Heirloom'] for row in hero_items),'HeroItemList':hero_items}))
    from Utility import Utility
    weapon_skins=[dict(row,skin_lst=sorted([sid for sid in row['skin_lst'] if full or sid in owned_items or sid==row.get('default_skin_id')],key=Utility.get_merge_table_quality,reverse=True))
                  for row in CATALOG['weapon_skin_lst']]
    helper.send_data_to_battle(ConfigHelper.PLAYER_SKIN_DATA,json.dumps({'hero_skin_lst':hero_skins,'weapon_skin_lst':weapon_skins}))
    log('local catalog published: heroes=%d weapons=%d weapon_skins=%d' % (len(ids),len(CATALOG['weapon_skin_lst']),sum(len(r['skin_lst']) for r in CATALOG['weapon_skin_lst'])))

_log_writes = 0
_LOG_MAX_BYTES = 1024 * 1024
_LOG_KEEP_BYTES = 262144
_PROTECTED_FILES = (
    'offline_v2_ready.txt', 'zuzong_profile_v4.json', 'zuzong_match_history_v13.json',
    'zuzong_native.zip', 'zuzong_vi.py', 'zuzong_runtime.py', 'zuzong_features.py',
    'zuzong_lan.py', 'zuzong_skin_assets.py', 'zuzong_cosmetic_assets.py',
    'zuzong_progression.py', 'zuzong_progression_ui.py', 'zuzong_offline.py',
)

def _is_protected_offline_path(path):
    norm = str(path or '').replace('\\', '/').strip().lower()
    if not norm:
        return False
    if 'installedcontent' in norm or norm.endswith('.pak'):
        return True
    base = norm.rsplit('/', 1)[-1]
    return base in _PROTECTED_FILES

def install_early_storage_guard():
    if getattr(ue, '_zuzong_v31_delete_guard', False):
        return
    ue._zuzong_v31_delete_guard = True
    orig_del_dir = getattr(ue, 'delete_directory', None)
    if callable(orig_del_dir):
        ue._zuzong_orig_delete_directory = orig_del_dir
        def _safe_delete_directory(target, *args, **kwargs):
            if _is_protected_offline_path(target):
                log('V3.1 blocked delete_directory: ' + str(target))
                return False
            return orig_del_dir(target, *args, **kwargs)
        ue.delete_directory = _safe_delete_directory
    orig_del_file = getattr(ue, 'delete_file', None)
    if callable(orig_del_file):
        ue._zuzong_orig_delete_file = orig_del_file
        def _safe_delete_file(target, *args, **kwargs):
            if _is_protected_offline_path(target):
                log('V3.1 blocked delete_file: ' + str(target))
                return 0
            return orig_del_file(target, *args, **kwargs)
        ue.delete_file = _safe_delete_file

def _trim_log_if_needed(log_path):
    try:
        if os.path.isfile(log_path) and os.path.getsize(log_path) > _LOG_MAX_BYTES:
            with open(log_path, 'rb') as src:
                src.seek(-_LOG_KEEP_BYTES, os.SEEK_END)
                tail = src.read()
            nl = tail.find(b'\n')
            if nl != -1:
                tail = tail[nl + 1:]
            tmp = log_path + '.trim'
            with open(tmp, 'wb') as out:
                out.write(b'[ZUZONG_OFFLINE] V3.1 log rotated\n')
                out.write(tail)
            os.replace(tmp, log_path)
    except Exception:
        pass

_NX_DEBUG_LOG = False
try:
    _NX_DEBUG_LOG = os.path.isfile(os.path.join(ue.get_persistent_download_dir(), 'enable_debug_logs.txt'))
except Exception:
    _NX_DEBUG_LOG = False

def log(message):
    global _log_writes
    if not _NX_DEBUG_LOG:
        return
    message = '[ZUZONG_OFFLINE] ' + str(message)
    ue.log_warning(message)
    try:
        directory = ue.get_persistent_download_dir()
        ue.create_directory_tree(directory)
        log_path = os.path.join(directory, 'zuzong_offline.log')
        if _log_writes % 64 == 0:
            _trim_log_if_needed(log_path)
        _log_writes += 1
        with open(log_path, 'a', encoding='utf8') as target:
            target.write(message + '\n')
    except Exception:
        pass

def tick(delta):
    global _attempted, _last
    if _attempted:
        return False
    try:
        now = time.time()
        if 'gg' not in sys.modules:
            return True
        import gg
        if now - _last > 5:
            _last = now
            log('waiting: game=%s config=%s ui=%s age=%.1f' % (bool(gg.game), bool(gg.configData), bool(gg.ui), now - _born))
        if now - _born < 25 or not gg.game or not gg.configData or not gg.ui:
            return True
        _attempted = True
        from universal.game_define import RoomMode
        from unreal_engine.classes import BFStreamingLevelStatic
        gg.configData.room_mode = RoomMode.Train
        gg.trainModeData.current_game_play_mode_id = 1007
        gg.trainModeData.current_map_id = 100071007
        gg.trainModeData.sepecial_game_mode_id = 1007
        gg.trainModeData.is_standalone = 1
        publish_loadout()
        scene = BFStreamingLevelStatic.GetArtMainLevelPathFromCMainPath('/Game/Maps/Training/C_Training', False)
        options = 'Game=TN?ExtraLevel=/Game/Maps/Training/Gameplay/L_TN_Training_GamePlay,/Game/Maps/Training/Gameplay/L_Training_Global'
        log('opening original standalone: %s %s' % (scene, options))
        gg.ui.close_all_ui()
        gg.game.uobject.open_level(scene, options)
        log('open_level returned')
        return False
    except Exception:
        log(traceback.format_exc())
        return not _attempted

def start():
    global _started, _ticker
    if _started:
        return
    _started = True
    install_early_storage_guard()
    log('bootstrap v4 imported; native local frontend (V3.1 storage guard active)')
    path = os.path.join(ue.get_persistent_download_dir(), 'zuzong_runtime.py')
    if os.path.isfile(path):
        import types
        runtime = types.ModuleType('zuzong_runtime')
        sys.modules['zuzong_runtime'] = runtime
        with open(path, encoding='utf8') as source:
            exec(compile(source.read(), path, 'exec'), runtime.__dict__)
    else:
        import zuzong_runtime as runtime
    runtime.start()
