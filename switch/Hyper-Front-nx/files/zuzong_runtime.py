"""Original-client local profile and frontend hooks; no original account is used."""
import os,json,time,traceback,sys,types,random,re,gc
import unreal_engine as ue

_timer=None
_ready=False
_born=time.time()
_command_mtime=0
_retained=[]
_installed=False
_profile=None
_lobby_requested=False
_last_tick=0
_boot_target='start'
_lobby_entered_at=0
_pending_mode=None
_restarting=False
_frontend_loading=False
_pending_frontend=False
_native_transition=None
_travel_target=None
_last_match_trace=None
_skin_refresh_state={}
_preloaded_skin_classes={}
_local_spectator_deaths={}
_native_skin_replacements=set()
_nav_recovery_state={}
_match_init_generation=0
_rooted_native_classes=getattr(ue,'_zuzong_match_roots',[])
ue._zuzong_match_roots=_rooted_native_classes
_loading_ui_classes=getattr(ue,'_zuzong_loading_ui_roots',[])
ue._zuzong_loading_ui_roots=_loading_ui_classes
COMBAT_ALIASES={'BM','IM','Storm','DF','DFknife','DFpistol','DFsniper','AR',
                'TDM','TDMknife','TDMpistol','TDMsniper','TDMskill','TDMmoney','HW','Xmas','HWpumpkin'}
PRODUCTION_BOT_TREES={
    'BM':('/Game/Blueprints/AI/Stable_BehaviorTree/BT_BM/VisAI_BM.VisAI_BM','/Game/Blueprints/AI/BehaviorTree/BT_BM/BT_BM_Rookie.BT_BM_Rookie'),
    'IM':('/Game/Blueprints/AI/Stable_BehaviorTree/BT_BM/VisAI_BM.VisAI_BM','/Game/Blueprints/AI/BehaviorTree/BT_BM/BT_BM_Rookie.BT_BM_Rookie'),
    'Storm':('/Game/Blueprints/AI/Stable_BehaviorTree/BT_BM/VisAI_BM.VisAI_BM','/Game/Blueprints/AI/BehaviorTree/BT_BM/BT_BM_Rookie.BT_BM_Rookie'),
    'TDM':('/Game/Blueprints/AI/Stable_BehaviorTree/BT_TDM/TDM_AllWeapon/TDM_AllWeapon.TDM_AllWeapon','/Game/Blueprints/AI/BehaviorTree/BT_TDM/BT_TDM_Rookie.BT_TDM_Rookie'),
    'TDMmoney':('/Game/Blueprints/AI/Stable_BehaviorTree/BT_TDM/TDM_Money/TDM_Money.TDM_Money','/Game/Blueprints/AI/BehaviorTree/BT_TDM/BT_TDM_Rookie.BT_TDM_Rookie'),
    'TDMpistol':('/Game/Blueprints/AI/Stable_BehaviorTree/BT_TDM/TDM_Pistol/TDM_Pistol.TDM_Pistol','/Game/Blueprints/AI/BehaviorTree/BT_TDM/BT_TDM_Rookie.BT_TDM_Rookie'),
    'TDMknife':('/Game/Blueprints/AI/Stable_BehaviorTree/BT_TDM/VisAI_TDM.VisAI_TDM','/Game/Blueprints/AI/BehaviorTree/BT_TDM/BT_TDM_Rookie.BT_TDM_Rookie'),
    'TDMsniper':('/Game/Blueprints/AI/Stable_BehaviorTree/BT_TDM/VisAI_TDM.VisAI_TDM','/Game/Blueprints/AI/BehaviorTree/BT_TDM/BT_TDM_Rookie.BT_TDM_Rookie'),
    'TDMskill':('/Game/Blueprints/AI/Stable_BehaviorTree/BT_TDM/BT_TDMSkill.BT_TDMSkill','/Game/Blueprints/AI/Stable_BehaviorTree/BT_TDM/TDM_AllWeapon/TDM_AllWeapon.TDM_AllWeapon'),
    'HW':('/Game/Blueprints/AI/Stable_BehaviorTree/BT_DF/BT_BigHead.BT_BigHead','/Game/Blueprints/AI/BehaviorTree/BT_TDM/BT_TDM_Rookie.BT_TDM_Rookie'),
    'HWpumpkin':('/Game/Blueprints/AI/Stable_BehaviorTree/BT_DF/BT_BigHead.BT_BigHead','/Game/Blueprints/AI/BehaviorTree/BT_TDM/BT_TDM_Rookie.BT_TDM_Rookie'),
    'Xmas':('/Game/Blueprints/AI/BehaviorTree/BT_TDM/BT_TDM_XMas.BT_TDM_XMas','/Game/Blueprints/AI/BehaviorTree/BT_TDM/BT_TDM_XMas_1.BT_TDM_XMas_1'),
    'DF':('/Game/Blueprints/AI/Stable_BehaviorTree/BT_DF/BT_DF.BT_DF','/Game/Blueprints/AI/BehaviorTree/BT_DF/BT_DFmode_Rookie.BT_DFmode_Rookie'),
    'DFknife':('/Game/Blueprints/AI/Stable_BehaviorTree/BT_DF/BT_DF.BT_DF','/Game/Blueprints/AI/BehaviorTree/BT_DF/BT_DFmode_Rookie.BT_DFmode_Rookie'),
    'DFpistol':('/Game/Blueprints/AI/Stable_BehaviorTree/BT_DF/BT_DF.BT_DF','/Game/Blueprints/AI/BehaviorTree/BT_DF/BT_DFmode_Rookie.BT_DFmode_Rookie'),
    'DFsniper':('/Game/Blueprints/AI/Stable_BehaviorTree/BT_DF/BT_Sniper_DF.BT_Sniper_DF','/Game/Blueprints/AI/BehaviorTree/BT_DF/BT_DFmode_Rookie.BT_DFmode_Rookie'),
    'AR':('/Game/Blueprints/AI/Stable_BehaviorTree/BT_DF/BT_AR.BT_AR','/Game/Blueprints/AI/BehaviorTree/BT_DF/BT_DFmode_Rookie.BT_DFmode_Rookie'),
}
LOCAL_MODES={(1007,100071007):'Sân tập',
             (2020,100402020):'Luyện đặt bom • Dust',
             (1027,200011027):'Đấu đội tân thủ • Bản thử',
             (1031,200011031):'Đấu đội bot • Hồng Diệp Xuyên',
             (1031,100111031):'Đấu đội bot • Kho Năng Lượng',
             (1031,200021031):'Đấu đội bot • Chiến Hạm',
             (1031,200031031):'Đấu đội bot • Vườn Gió',
             (1026,200011026):'Luyện bản đồ • Hồng Diệp Xuyên'}

_rt_log_writes=0
_PROTECTED_OFFLINE_FILES=(
    'offline_v2_ready.txt','zuzong_profile_v4.json','zuzong_match_history_v13.json',
    'zuzong_native.zip','zuzong_vi.py','zuzong_runtime.py','zuzong_features.py',
    'zuzong_lan.py','zuzong_skin_assets.py','zuzong_cosmetic_assets.py',
    'zuzong_progression.py','zuzong_progression_ui.py','zuzong_offline.py',
)

def _is_protected_offline_path(path):
    norm=str(path or '').replace('\\','/').strip().lower()
    if not norm:return False
    if 'installedcontent' in norm or norm.endswith('.pak'):return True
    return norm.rsplit('/',1)[-1] in _PROTECTED_OFFLINE_FILES

def install_early_storage_guard():
    """Zero-import engine boundary guard installed in start() before LaunchView mounts paks."""
    if getattr(ue,'_zuzong_v31_delete_guard',False):return
    ue._zuzong_v31_delete_guard=True
    orig_dir=getattr(ue,'delete_directory',None)
    if callable(orig_dir):
        ue._zuzong_orig_delete_directory=orig_dir
        def _safe_delete_directory(target,*args,**kwargs):
            if _is_protected_offline_path(target):
                log('V3.1 blocked delete_directory: '+str(target))
                return False
            return orig_dir(target,*args,**kwargs)
        ue.delete_directory=_safe_delete_directory
    orig_file=getattr(ue,'delete_file',None)
    if callable(orig_file):
        ue._zuzong_orig_delete_file=orig_file
        def _safe_delete_file(target,*args,**kwargs):
            if _is_protected_offline_path(target):
                log('V3.1 blocked delete_file: '+str(target))
                return 0
            return orig_file(target,*args,**kwargs)
        ue.delete_file=_safe_delete_file

def _trim_offline_log_if_needed():
    try:
        log_path=os.path.join(ue.get_persistent_download_dir(),'zuzong_offline.log')
        if os.path.isfile(log_path) and os.path.getsize(log_path)>1048576:
            with open(log_path,'rb') as src_f:
                src_f.seek(-262144,os.SEEK_END)
                tail=src_f.read()
            nl=tail.find(b'\n')
            if nl!=-1:tail=tail[nl+1:]
            tmp=log_path+'.trim'
            with open(tmp,'wb') as out_f:
                out_f.write(b'[ZUZONG_OFFLINE] V3.1 log rotated\n')
                out_f.write(tail)
            os.replace(tmp,log_path)
    except Exception:pass

def log(message):
    global _rt_log_writes
    _zo = sys.modules.get('zuzong_offline')
    if _zo is None or not getattr(_zo, '_NX_DEBUG_LOG', False):
        return
    if _rt_log_writes%64==0:_trim_offline_log_if_needed()
    _rt_log_writes+=1
    _zo.log('V4 '+time.strftime('%H:%M:%S')+' '+str(message))

def attempt(label,function,*args,**kwargs):
    try:return function(*args,**kwargs)
    except Exception:log(label+' '+traceback.format_exc())

def schedule_ticker(fn,interval=0.0):
    """Self-cleaning UE4 ticker wrapper: drops its handle from _retained once completed."""
    state={'handle':None,'done':False}
    def _wrapped(delta):
        keep=False
        try:
            keep=bool(fn(delta))
        except Exception:
            log('V3.1 ticker error '+traceback.format_exc())
            keep=False
        if not keep:
            state['done']=True
            h=state['handle']
            if h is not None:
                try:_retained.remove(h)
                except ValueError:pass
                state['handle']=None
        return keep
    handle=ue.add_ticker(_wrapped,interval)
    state['handle']=handle
    if not state['done']:
        _retained.append(handle)
    return handle

def _prune_skin_refresh_state():
    if len(_skin_refresh_state)<=128:return
    now=time.time()
    stale=[k for k,v in _skin_refresh_state.items() if isinstance(v,dict) and (now-v.get('last',v.get('born',0)))>120.0]
    for k in stale:_skin_refresh_state.pop(k,None)
    if len(_skin_refresh_state)>128:
        for k in list(_skin_refresh_state)[:len(_skin_refresh_state)-64]:
            _skin_refresh_state.pop(k,None)

def install_offline_storage_guard():
    """Prevent stock subpackage/repair paths from deleting imported InstalledContent or spinning on dead CDN."""
    install_early_storage_guard()
    try:
        from System import SubPackageData as _spd
        _spd.SubPackageData.is_subpackage=staticmethod(lambda *a,**k:True)
        _spd.SubPackageInfoFile.check_delete_sign_pak=lambda self,*a,**k:None
        _spd.SubPackageInfoFile.add_sign_delete_pak_list=lambda self,*a,**k:None
        _spd.SubpackageListFile.delete_save_file=lambda self,*a,**k:1
        _spd.SubpackageListFile.delete_redundancy_pak_files=lambda self,*a,**k:None
        _spd.SubpackageListFile.download_file=lambda self,finish_callback=None,*a,**k:(finish_callback() if callable(finish_callback) else None)
        _spd.SubpackageListFile.download_finish=lambda self,*a,**k:None
        _spd.SubPackageData.init_subpackage_data=lambda self,callback=None,*a,**k:(callback() if callable(callback) else None)
    except Exception as err:
        log('V3.1 subpackage guard partial: '+str(err))
    try:
        from System.SubPackageDownLoadMgr import SubPackageDownLoadMgr as _mgr
        _mgr.download_subpackage_list=lambda self,*a,**k:None
    except Exception:pass
    try:
        from ue_ui.ui_system.Launch.LaunchLogic import LaunchLogic as _ll
        def _block_repair(*a,**k):
            log('V3.1 blocked LaunchLogic.DeleteTempAndSavedDirectory')
            try:__import__('gg').ui.show_tips('Tài nguyên offline đã đầy đủ.')
            except Exception:pass
            return False
        _ll.DeleteTempAndSavedDirectory=_block_repair
    except Exception:pass
    try:
        from ue_ui.ui_system.Subpackage.SubpackageDownloadBtn import SubpackageDownloadBtn as _dlb
        if hasattr(_dlb,'on_click_btn_download'):
            _dlb.on_click_btn_download=lambda self,*a,**k:__import__('gg').ui.show_tips('Tài nguyên offline đã đầy đủ.')
    except Exception:pass
    log('V3.1 offline storage & anti-CDN guard active')


def native_plain(value):
    if hasattr(value,'fields') and hasattr(value,'get_field'):
        result={}
        for field in value.fields():
            try:result[field]=native_plain(value.get_field(field))
            except Exception:pass
        return result
    if isinstance(value,(tuple,list)):return [native_plain(item) for item in value]
    if isinstance(value,dict):return {str(key):native_plain(item) for key,item in value.items()}
    if value is None or isinstance(value,(str,int,float,bool)):return value
    return str(value)

def directory():return ue.get_persistent_download_dir()

def import_local_module(name):
    if name in sys.modules:return sys.modules[name]
    path=os.path.join(directory(),name+'.py')
    if os.path.isfile(path):
        import importlib.util
        spec=importlib.util.spec_from_file_location(name,path)
        module=importlib.util.module_from_spec(spec);sys.modules[name]=module;spec.loader.exec_module(module)
        return module
    return __import__(name)

def set_destination(target):
    global _boot_target
    _boot_target=target
    path=os.path.join(directory(),'zuzong_session_v4.json')
    with open(path,'w',encoding='utf8') as out:json.dump({'pid':os.getpid(),'destination':target},out)

def load_profile():
    global _profile
    path=os.path.join(directory(),'zuzong_profile_v4.json')
    if _profile is None:
        prog_mod=import_local_module('zuzong_progression')
        if not os.path.exists(path):
            _profile=prog_mod.new_profile(random.randint(100000000,999999999))
            save_profile()
            log('V22.1 created brand-new profile uid=%s starter=%s'%(_profile['uid'],_profile['local_wallet']))
            return _profile
        raw_text=None
        try:
            with open(path,encoding='utf8') as source:raw_text=source.read()
            loaded=json.loads(raw_text)
        except Exception as err:
            stamp=int(time.time())
            bak=path+'.corrupt.%d.bak'%stamp
            try:
                if raw_text is not None:
                    with open(bak,'w',encoding='utf8') as b_out:b_out.write(raw_text)
            except Exception:pass
            log('V22.1 WARNING existing profile unreadable (%s); backup=%s; NO starter grant issued'%(err,bak))
            _profile=prog_mod.recover_existing_profile({},random.randint(100000000,999999999),now=stamp,corrupt=True)
            save_profile()
            return _profile
        if not isinstance(loaded,dict):
            stamp=int(time.time())
            bak=path+'.corrupt.%d.bak'%stamp
            try:
                with open(bak,'w',encoding='utf8') as b_out:b_out.write(raw_text or '')
            except Exception:pass
            log('V22.1 WARNING existing profile non-dict; backup=%s; NO starter grant issued'%bak)
            _profile=prog_mod.recover_existing_profile({},random.randint(100000000,999999999),now=stamp,corrupt=True)
            save_profile()
            return _profile
        # Existing valid profile: preserve progress; explicit HF3 wallet policy is applied below.
        needs_upgrade=int(loaded.get('schema_version',0) or 0)<getattr(prog_mod,'SCHEMA_VERSION',3)
        if needs_upgrade:
            bak=path+'.pre_v22_1.bak'
            if not os.path.exists(bak):
                try:
                    with open(bak,'w',encoding='utf8') as b_out:b_out.write(raw_text)
                except Exception:pass
            _profile=prog_mod.recover_existing_profile(loaded,loaded.get('uid') or random.randint(100000000,999999999),corrupt=False)
            save_profile()
        else:
            _profile=loaded
            _v34_dirty=False
            _owned_h=_profile.setdefault('owned_heroes',[20000006])
            for _hid in getattr(prog_mod,'ALL_HERO_IDS',()):
                if _hid not in _owned_h:
                    _owned_h.append(_hid);_v34_dirty=True
            if not isinstance(_profile.get('rank_v34'),dict) and hasattr(prog_mod,'default_rank_state'):
                _profile['rank_v34']=prog_mod.default_rank_state();_v34_dirty=True
            if _v34_dirty:
                save_profile()
                log('V3.4 profile compatibility normalized; owned items and progress preserved (wallet/progress preserved)')
    if import_local_module('zuzong_progression').enable_unlimited_wallet(_profile):
        save_profile()
        log('V3.13 hotfix3 unlimited Gold/Gems enabled; levels and EXP retained')
    if not _profile.get('full_collection',False):
        _profile['full_collection']=True
        save_profile()
        log('V3.13 hotfix2 full cosmetic collection enabled; wallet and levels retained')
    return _profile

def save_profile():
    if _profile is not None:
        import_local_module('zuzong_progression').enable_unlimited_wallet(_profile)
        path=os.path.join(directory(),'zuzong_profile_v4.json')
        with open(path+'.tmp','w',encoding='utf8') as target:json.dump(_profile,target,ensure_ascii=False)
        os.replace(path+'.tmp',path)

def install_native_archive():
    """Fallback to unchanged shipped modules when the stock pak finder misses them."""
    import importlib.util,marshal,zipfile,io
    path=os.path.join(directory(),'zuzong_native.zip')
    if any(getattr(finder,'_zuzong_native_archive',False) for finder in sys.meta_path):return
    if os.path.isfile(path):
        def open_archive():return zipfile.ZipFile(path)
    else:
        from zuzong_native_bundle import DATA
        import zlib
        archive_data=zlib.decompress(DATA)
        def open_archive():return zipfile.ZipFile(io.BytesIO(archive_data))
    with open_archive() as archive:names=set(archive.namelist())
    class NativeLoader:
        def __init__(self,entry):self.entry=entry
        def create_module(self,spec):return None
        def exec_module(self,module):
            with open_archive() as archive:code=marshal.loads(archive.read(self.entry))
            log('V6 native module fallback '+module.__name__)
            exec(code,module.__dict__)
    class NativeFinder:
        _zuzong_native_archive=True
        def find_spec(self,fullname,path=None,target=None):
            stem=fullname.replace('.','/')
            for entry,is_package in ((stem+'.marshal',False),(stem+'/__init__.marshal',True)):
                if entry in names:
                    return importlib.util.spec_from_loader(fullname,NativeLoader(entry),origin='shipped:'+entry,is_package=is_package)
            return None
    sys.meta_path.append(NativeFinder())
    log('V6 shipped native module archive available='+str(len(names)))

def hydrate():
    import gg
    profile=load_profile()
    gg.roleData.insert_role(profile['uid'],profile['name'],profile['level'])
    gg.roleData.login_name=profile['name']
    avatar=gg.avatarData
    avatar.uid=profile['uid'];avatar.name=profile['name'];avatar.level=profile['level']
    avatar.set_level_exp({'level':int(profile.get('level',1)),'exp':int(profile.get('account_exp',0))})
    avatar.super_data.update(uid=avatar.uid,name=avatar.name,level=avatar.level,show_hero_id=profile.get('selected_hero',20000006))
    gg.loginData.region='local'
    from common import Config
    Config.set_server_time_ts(int(time.time()))
    Config.set_server_time_ms(int(time.time()),0)
    if not gg.matchModeData._select_team_mode_list:
        gg.matchModeData._select_team_mode_list=[10001]
    for mode_group in gg.matchModeData._mode_config.values():
        for mode in mode_group:
            mode.update(TimeLimitStartTime_TimeStamp=-1,TimeLimitEndTime_TimeStamp=-1,
                        RotateOpenByWeek=[1,2,3,4,5,6,7],RewardMaxNum=0)
    from ue_ui.ui_system.Launch import LaunchGG
    LaunchGG.has_enter_game=True
    log('local profile ready')

def enter_lobby(*args,**kwargs):
    global _lobby_requested,_lobby_entered_at,_frontend_loading
    if _pending_mode is not None:
        log('ignored lobby request while native match startup is pending');return
    import gg
    hydrate()
    reset_match_runtime_state('enter_lobby')
    gg.configData.set_is_in_gameplay(False)
    stop_launch_movie()
    set_destination('lobby')
    _lobby_requested=True
    _lobby_entered_at=time.time()
    world=gg.game.uobject.get_world().get_name()
    if world not in ('Launch','Default','L_Frontend_Main'):
        stage_native_transition('lobby')
        return
    if world in ('Launch','Default'):
        if _frontend_loading:return
        _frontend_loading=True
        gg.ui.close_all_ui()
        def travel_frontend(delta):
            log('loading original frontend world before lobby systems')
            gg.game.uobject.open_level('/Game/Maps/Frontend/L_Frontend_Main','Game=/Game/Blueprints/FrontEnd/Lobby/LobbyMode.LobbyMode_C')
            def finish_frontend(delta):
                global _frontend_loading
                from System.SystemSceneManager import SystemSceneManager
                if gg.game.uobject.get_world().get_name()!='L_Frontend_Main':return True
                ensure_frontend_actors()
                if SystemSceneManager()._SystemSceneManager__level_manager is None:return True
                gg.ui=gg.front_end_ui
                gg.ui.close_all_ui()
                gg.ui.close_ui_ex('Labby.Labby')
                def show_lobby(delta):
                    global _frontend_loading,_travel_target
                    if _boot_target!='lobby' or gg.game.uobject.get_world().get_name()!='L_Frontend_Main':return False
                    _frontend_loading=False
                    _travel_target=None
                    open_native_lobby()
                    report_state()
                    return False
                schedule_ticker(show_lobby,1.0)
                return False
            schedule_ticker(finish_frontend,0.5)
            return False
        schedule_ticker(travel_frontend,1.0)
        return
    ensure_frontend_actors()
    open_native_lobby()
    log('native lobby on existing frontend world')

def stop_launch_movie():
    from ue_ui.ui_system.Launch import LaunchGG
    if LaunchGG.launch_cg_instance is not None:
        attempt('pause launch movie',LaunchGG.launch_cg_instance.pause_cg)
        attempt('hide launch movie',LaunchGG.launch_cg_instance.uobject.set_visibility,1)

def request_lobby(*args,**kwargs):
    def delayed(delta):
        attempt('deferred start',enter_lobby)
        return False
    schedule_ticker(delayed,0.15)

def _iter_uobj_widgets(root,max_nodes=320):
    if root is None:return []
    out=[];seen=set();q=[root]
    while q and len(seen)<max_nodes:
        w=q.pop(0)
        if w is None or w in seen:continue
        seen.add(w);out.append(w)
        try:
            if w.has_property('WidgetTree'):
                wt=w.get_property('WidgetTree')
                if wt is not None:
                    rw=wt.get_property('RootWidget')
                    if rw is not None and rw not in seen:q.append(rw)
        except Exception:pass
        try:
            if 'GetAllChildren' in w.functions():
                for ch in (w.GetAllChildren() or ()):
                    if ch is not None and ch not in seen:q.append(ch)
        except Exception:pass
    return out

def _apply_start_branding(view):
    """Display clean, non-overlapping @zuzong credit on the LoginSDK start screen."""
    uo=getattr(view,'uobject',None)
    if uo is None:return
    ver_done=False;banner_done=False
    for w in _iter_uobj_widgets(uo,380):
        if not (hasattr(w,'get_text') and hasattr(w,'set_text')):continue
        try:
            t=str(w.get_text() or '')
        except Exception:
            continue
        ts=t.strip()
        if not ts:continue
        if (ts.startswith('App:') or 'Res:' in ts) and '@zuzong' not in ts:
            try:
                w.set_text(ts+'  •  @zuzong')
                ver_done=True
            except Exception:pass
        elif (not banner_done) and any(k in ts for k in ('健康游戏忠告','抵制不良游戏','Khuyến cáo chơi game','Tránh game xấu','Chơi game lành mạnh','reject pirated games','Moderate gaming','self-protection','healthy gaming','Enjoy healthy')):
            try:
                if '@zuzong' not in ts:
                    w.set_text('Hyper Front Offline V3.13  •  @zuzong')
                    try:
                        font=w.get_property('Font').clone()
                        font.set_field('Size',16)
                        w.SetFont(font)
                    except Exception:pass
                banner_done=True
            except Exception:pass
        elif any(k in ts for k in ('National Press and Publication','Notice on Preventing Minors','Approval Number:','ICP Filing:','Game Copyright Holder:','Publishing Service Entity:')):
            try:
                if 'National Press' in ts or 'Preventing Minors' in ts:
                    w.set_text('100% Offline Edition  •  EXP x3 & Ranked Bots  •  No Internet Required')
                    font=w.get_property('Font').clone()
                    font.set_field('Size',12)
                    w.SetFont(font)
                else:
                    w.set_visibility(1)
            except Exception:pass
    # Also ensure VersionTips fallback if present and still lacks @zuzong
    if not ver_done:
        for attr in ('VersionTips','TextBlock_Version','Txt_Version','AppVersionText'):
            try:
                if uo.has_property(attr):
                    vw=uo.get_property(attr)
                    if vw is not None and hasattr(vw,'get_text') and hasattr(vw,'set_text'):
                        vt=str(vw.get_text() or '').strip()
                        if '@zuzong' not in vt:
                            vw.set_text((vt+'  •  @zuzong').strip(' •'))
                            ver_done=True
                            break
            except Exception:pass
    log('V22.2 @zuzong start screen badge applied ver=%s banner=%s'%(ver_done,banner_done))

def _unwrap_uobj(v):
    while isinstance(v,(tuple,list)):
        v=next((x for x in v if x is not None),None)
    return v

def _unwrap_bool(v):
    while isinstance(v,(tuple,list)):
        v=v[0] if v else False
    return bool(v)

def _ensure_original_login_video(cg):
    """Ensure WBP_LaunchCG plays the original .mp4 via AndroidMedia (never static fallback)."""
    try:
        _exec_ue_cvar('r.ForceDesiredMediaPlayer',-1)
        log('CG DIAG: set r.ForceDesiredMediaPlayer -1')
    except Exception as e:
        log('CG DIAG: set r.ForceDesiredMediaPlayer err: %s'%e)
    if cg is None:
        log('CG DIAG: launch_cg_instance is None')
        return
    uo=getattr(cg,'uobject',None)
    if uo is None:
        log('CG DIAG: launch_cg_instance.uobject is None')
        return
    try:
        vis=uo.get_visibility() if hasattr(uo,'get_visibility') else None
    except Exception:
        vis=None
    try:
        en_mv=uo.get_property('bEnableMovie') if uo.has_property('bEnableMovie') else None
    except Exception:
        en_mv=None
    log('CG DIAG: vis=%s bEnableMovie=%s'%(vis,en_mv))
    try:
        fns=uo.functions() if hasattr(uo,'functions') else ()
        if 'SetEnableMovie' in fns:
            uo.SetEnableMovie(True)
            log('CG DIAG: called SetEnableMovie(True)')
    except Exception as e:
        log('CG DIAG: SetEnableMovie err: %s'%e)
    try:
        if uo.has_property('bEnableMovie'):
            uo.set_property('bEnableMovie',True)
    except Exception:pass
    attempt('show launch cg widget',uo.set_visibility,0)
    # Hide ImageMask & static ImageBackground so ONLY the live .mp4 video can show; keep video containers visible
    def _ensure_vid_vis(tag=''):
        for _pn,_want in (('ImageMask',2),('ImageBackground',2),('ScaleBox_Bg',4),('ScaleBox_2',4),('CG_Panel',4),('WBP_LaunchGenericVideoPlayer',4),('VedioPanel',0)):
            try:
                _pw=uo.get_property(_pn) if uo.has_property(_pn) else None
                if _pw is None:
                    for _w in _iter_uobj_widgets(uo,64):
                        if str(_w.get_name() or '')==_pn:
                            _pw=_w;break
                if _pw is not None and hasattr(_pw,'set_visibility'):
                    _pw.set_visibility(_want)
                if tag:
                    _pv=_pw.get_visibility() if _pw is not None and hasattr(_pw,'get_visibility') else None
                    log('CG DIAG(%s): %s vis=%s'%(tag,_pn,_pv))
            except Exception:pass
    _ensure_vid_vis('init')
    # Find child WBP_LaunchGenericVideoPlayer widget & disable ElectraPlayer
    vid_w=None
    for w in _iter_uobj_widgets(uo,64):
        try:
            wn=str(w.get_name() or '')
            if 'GenericVideoPlayer' in wn or w.has_property('UseElectraPlayer'):
                if vid_w is None:vid_w=w
            if w.has_property('UseElectraPlayer'):
                w.set_property('UseElectraPlayer',False)
                log('CG DIAG: disabled UseElectraPlayer on %s'%wn)
        except Exception:pass
    def _get_player():
        p=None
        try:
            fns=uo.functions() if hasattr(uo,'functions') else ()
            if 'GetWBPMediaPlayer' in fns:
                p=_unwrap_uobj(uo.GetWBPMediaPlayer())
        except Exception:pass
        if p is None and vid_w is not None:
            try:
                wfns=vid_w.functions() if hasattr(vid_w,'functions') else ()
                if 'GetMediaPlayer' in wfns:
                    p=_unwrap_uobj(vid_w.GetMediaPlayer())
                elif 'GetWBPMediaPlayer' in wfns:
                    p=_unwrap_uobj(vid_w.GetWBPMediaPlayer())
            except Exception:pass
        if p is None:
            for w in _iter_uobj_widgets(uo,64):
                try:
                    wfns=w.functions() if hasattr(w,'functions') else ()
                    if 'GetMediaPlayer' in wfns:
                        p=_unwrap_uobj(w.GetMediaPlayer())
                        if p is not None:break
                    if 'GetWBPMediaPlayer' in wfns:
                        p=_unwrap_uobj(w.GetWBPMediaPlayer())
                        if p is not None:break
                except Exception:pass
        if p is None and uo.has_property('MediaPlayer'):
            try:p=_unwrap_uobj(uo.get_property('MediaPlayer'))
            except Exception:pass
        return p
    def _get_tex():
        t=None
        try:
            fns=uo.functions() if hasattr(uo,'functions') else ()
            if 'GetWBPMediaTexture' in fns:
                t=_unwrap_uobj(uo.GetWBPMediaTexture())
        except Exception:pass
        if t is None and vid_w is not None:
            try:
                wfns=vid_w.functions() if hasattr(vid_w,'functions') else ()
                if 'GetMediaTexture' in wfns:
                    t=_unwrap_uobj(vid_w.GetMediaTexture())
            except Exception:pass
        return t
    def _force_android_media(p):
        if p is None:return
        try:
            if hasattr(p,'SetDesiredPlayerName'):
                p.SetDesiredPlayerName('AndroidMedia')
                log('CG DIAG: forced DesiredPlayerName=AndroidMedia')
                return
        except Exception:pass
        try:
            if hasattr(p,'SetDesiredPlayerName'):
                p.SetDesiredPlayerName('')
                log('CG DIAG: cleared DesiredPlayerName')
        except Exception as e2:
            log('CG DIAG: SetDesiredPlayerName err: %s'%e2)
    def _log_state(tag,p,t):
        try:
            dp=p.GetDesiredPlayerName() if p and hasattr(p,'GetDesiredPlayerName') else None
            pn=p.GetPlayerName() if p and hasattr(p,'GetPlayerName') else None
            pl=p.IsPlaying() if p and hasattr(p,'IsPlaying') else None
            rd=p.IsReady() if p and hasattr(p,'IsReady') else None
            ur=p.GetUrl() if p and hasattr(p,'GetUrl') else None
            du=p.GetDuration() if p and hasattr(p,'GetDuration') else None
            tm=p.GetTime() if p and hasattr(p,'GetTime') else None
            tw=t.GetWidth() if t and hasattr(t,'GetWidth') else None
            th=t.GetHeight() if t and hasattr(t,'GetHeight') else None
            log('CG DIAG(%s): type=%s desired=%s name=%s playing=%s ready=%s url=%s dur=%s tm=%s tex=%sx%s'%(tag,type(p).__name__ if p else None,dp,pn,pl,rd,ur,du,tm,tw,th))
        except Exception as e:
            log('CG DIAG(%s) err: %s'%(tag,e))
    try:
        if hasattr(ue,'get_console_variable'):
            log('CG DIAG: r.ForceDesiredMediaPlayer=%s'%(ue.get_console_variable('r.ForceDesiredMediaPlayer'),))
    except Exception as e:
        log('CG DIAG: get_console_variable err: %s'%e)
    player=_get_player()
    tex=_get_tex()
    _log_state('pre',player,tex)
    _force_android_media(player)
    attempt('start original login video',cg.start_cg)
    player=_get_player() or player
    tex=_get_tex() or tex
    if player is not None:
        _force_android_media(player)
        try:
            if hasattr(player,'SetLooping'):player.SetLooping(True)
        except Exception:pass
        try:
            if hasattr(player,'SetPlayOnOpen'):player.SetPlayOnOpen(True)
        except Exception:pass
        _wbp_candidates=(
            './Movies/FrontEnd/CG/Movie/S1_CG1.mp4',
            '../../../MF/Content/Movies/FrontEnd/CG/Movie/S1_CG1.mp4',
            '../../../MF/Content/Movies/FrontEnd/CG/Movie/LOOP.mp4',
        )
        _mp4_candidates=(
            '../../../MF/Content/Movies/FrontEnd/CG/Movie/S1_CG1.mp4',
            '../../../MF/Content/Movies/FrontEnd/CG/Movie/LOOP.mp4',
            'MF/Content/Movies/FrontEnd/CG/Movie/S1_CG1.mp4',
        )
        is_playing=False
        try:is_playing=_unwrap_bool(player.IsPlaying())
        except Exception:pass
        if not is_playing and vid_w is not None:
            try:
                wfns=vid_w.functions() if hasattr(vid_w,'functions') else ()
                if 'WBPOpenFile' in wfns:
                    for _mp4 in _wbp_candidates:
                        _r=vid_w.WBPOpenFile(_mp4)
                        log('CG DIAG: vid_w.WBPOpenFile(%s) -> %s'%(_mp4,_r))
                        if _unwrap_bool(_r):
                            is_playing=True
                            break
            except Exception as e:
                log('CG DIAG: vid_w.WBPOpenFile err: %s'%e)
        if not is_playing:
            for _mp4 in _mp4_candidates:
                if hasattr(player,'OpenFile'):
                    try:
                        _r=player.OpenFile(_mp4)
                        ok=_unwrap_bool(_r)
                    except Exception as e:
                        ok=False;log('CG DIAG: OpenFile(%s) err: %s'%(_mp4,e))
                    log('CG DIAG: OpenFile(%s) -> %s'%(_mp4,ok))
                    if ok:
                        try:player.SetLooping(True)
                        except Exception:pass
                        try:player.Play()
                        except Exception:pass
                        is_playing=True
                        break
                if hasattr(player,'OpenUrl'):
                    _url='file://'+_mp4
                    try:
                        _r=player.OpenUrl(_url)
                        ok=_unwrap_bool(_r)
                    except Exception as e:
                        ok=False;log('CG DIAG: OpenUrl(%s) err: %s'%(_url,e))
                    log('CG DIAG: OpenUrl(%s) -> %s'%(_url,ok))
                    if ok:
                        try:player.SetLooping(True)
                        except Exception:pass
                        try:player.Play()
                        except Exception:pass
                        is_playing=True
                        break
        try:
            if not _unwrap_bool(player.IsPlaying()) and hasattr(player,'Play'):
                player.Play()
        except Exception:pass
        _t0_cg=time.time()
        def _cg_check_fn(tag,delay_s,_p=player,_t=tex,_t0=_t0_cg):
            def _tick(delta):
                if time.time()-_t0<delay_s:return True
                _ensure_vid_vis(tag)
                _log_state(tag,_p,_t)
                try:
                    if _p and hasattr(_p,'IsReady') and _unwrap_bool(_p.IsReady()) and not _unwrap_bool(_p.IsPlaying()) and hasattr(_p,'Play'):
                        _p.Play()
                        log('CG DIAG(%s): retried Play()'%tag)
                except Exception:pass
                return False
            return _tick
        schedule_ticker(_cg_check_fn('+0.5s',0.5),0.25)
        schedule_ticker(_cg_check_fn('+2.0s',2.0),0.25)
        schedule_ticker(_cg_check_fn('+5.0s',5.0),0.25)
    else:
        log('CG DIAG: no UMediaPlayer found on WBP_LaunchCG')

def login_open(view,*args,**kwargs):
    view._state=0;view._clicking_ticker=None
    if _pending_mode is not None or _pending_frontend or _native_transition is not None or _frontend_loading:
        attempt('hide login during native startup',view.uobject.set_visibility,1)
        log('native destination pending; login screen hidden');return
    attempt('login panel',view._show_enter_game_panel,False)
    for name in ('Button_Login','RoleEnterBtn'):
        def bind(n=name):
            widget=view.uobject.get_property(n)
            view.unbind_button_event_for_widget(widget)
            view.bind_button_event(widget,'OnClicked',request_lobby)
        attempt('local start binding '+name,bind)
    for name in ('Button_User','Button_OldLogin','Button_Hunter','Button_16Logo','Button_ParentGuide','Button_QAAccount','DebugLoginBox'):
        attempt('hide '+name,lambda n=name:view.uobject.get_property(n).set_visibility(1))
    attempt('start screen @zuzong badge',_apply_start_branding,view)
    try:
        view.add_next_frame_task(lambda _v=view:attempt('start screen @zuzong badge deferred',_apply_start_branding,_v))
    except Exception:pass
    attempt('login bgm',view._play_bgm)
    from ue_ui.ui_system.Launch import LaunchGG
    attempt('ensure original login video',_ensure_original_login_video,LaunchGG.launch_cg_instance)
    log('local start button ready')

def ensure_frontend_actors():
    import gg
    from ue_ui.ui_system.hero.New.LobbySceneController import LobbySceneController
    if gg.game.uobject.get_world().get_name()!='L_Frontend_Main':return
    gg.ui=gg.front_end_ui
    controller=LobbySceneController()
    if controller.camera_manager is None:
        attempt('recreate native lobby camera',controller.try_create_camera_manager)
    if not controller.actor_manager:
        attempt('recreate native lobby hero',controller.try_create_frontend_hero_actor)

def open_native_lobby(*args,**kwargs):
    import gg
    if _frontend_loading:return
    if gg.game.uobject.get_world().get_name()!='L_Frontend_Main' or _boot_target=='match':
        log('V8 ignored stale lobby callback outside frontend');return
    gg.ui=gg.front_end_ui
    gg.configData.room_mode=0
    _had_match_roots=bool(_rooted_native_classes or _preloaded_skin_classes)
    for native_class in _rooted_native_classes:
        attempt('release match class root',native_class.remove_from_root)
    _rooted_native_classes.clear()
    _preloaded_skin_classes.clear();_skin_refresh_state.clear();_native_skin_replacements.clear();_local_spectator_deaths.clear()
    gg.ui.close_ui_ex('Labby.Labby')
    gg.ui.open_stack_ui('Labby.Labby',False)
    log('original lobby opened')
    if _had_match_roots:
        def _nx_lobby_return_gc(delta):
            try:gc.collect()
            except Exception:pass
            try:_exec_ue_console_cmd('obj gc')
            except Exception:pass
            log('NX v98 lobby return GC completed')
            return False
        schedule_ticker(_nx_lobby_return_gc,0.6)
    if 'zuzong_features' in sys.modules:
        attempt('show original local result',sys.modules['zuzong_features'].show_local_result)

def report_state():
    import gg
    from System.SystemSceneManager import SystemSceneManager
    from ue_ui.ui_system.hero.New.LobbySceneController import LobbySceneController
    data={'pid':os.getpid(),'world':gg.game.uobject.get_world().get_name(),
          'top_ui':gg.ui.get_top_canvas_name(),
          'scene_manager_ready':SystemSceneManager()._SystemSceneManager__level_manager is not None,
          'camera_ready':LobbySceneController().camera_manager is not None,
          'hero_actors':len(LobbySceneController().actor_manager),
          'weapons':len(gg.weaponData.weapons),'skins':len(gg.weaponData.total_skins)}
    data['game_world']=gg.game.get_game_world().get_name()
    mode=attempt('read current authority game mode',gg.game.uobject.get_world().get_property,'AuthorityGameMode')
    data['native_game_mode']=mode.get_name() if mode is not None else None
    data['in_gameplay']=gg.configData.get_is_in_gameplay()
    if gg.selfCreateRoomData.is_in_self_create_room():
        data['local_room']={'players':gg.selfCreateRoomData.player_info,'settings':gg.selfCreateRoomData.room_setting_data}
    data['controls']={str(key):gg.configData.get_setting_by_key(key) for key in (1,2,3,27,28,29,30)}
    scheme=gg.configData.get_setting_by_key(49)
    layout=gg.configData.custom_save_config.get(scheme,{})
    data['control_layout']={'scheme':scheme,'items':{key:layout.get(key) for key in ('2','7')}}
    data['system_scene']=SystemSceneManager().current_scene
    data['display_scene']=SystemSceneManager().current_display_scene
    from ue_ui.ui_system.setting.SettingEnum import ESettingID
    data['graphics']={'quality':gg.configData.get_setting_by_key(ESettingID.GraphicsQuality),
                      'console_read_api':[name for name in dir(ue) if 'console' in name.lower()],
                      'manager_methods':[name for name in dir(ue.IConsoleManager) if not name.startswith('_')]}
    values={}
    for name in ('r.MaterialQualityLevel','r.PSOMaterialQualityLevel','r.MobileMSAA','r.MobileHDR','r.TextureStreaming','r.MobileRuntimeNumDynamicPointLights','sg.TextureQuality','sg.ShadowQuality'):
        try:values[name]=ue.IConsoleManager.get_int(name)
        except Exception:values[name]=None
    data['graphics']['cvars']=values
    profile=load_profile()
    data['local_profile']={'heroes':len(profile.get('owned_heroes',[])),
                           'wallet':profile.get('local_wallet'),
                           'pendants':profile.get('equipped_pendants')}
    view=gg.ui.canvas.get_canvas_list().get('weapon.WeaponMain4')
    if view is not None and getattr(view,'weapon_stage_builder',None) is not None:
        stage=view.weapon_stage_builder.ui_actor_stage
        actor=stage.stage_actor.TargetActor
        data['preview']={'item':stage.item_id,'actor':actor.get_name() if actor is not None else None,
                         'blueprint':stage.current_actor_instance.get_item_blueprint_path(stage.item_id)}
    training=gg.ui.canvas.get_canvas_list().get('Train.TrainMainUI')
    if training is not None and hasattr(training,'current_checked_mode_id'):
        data['training_selection']={'mode':training.current_checked_mode_id,'map':training.current_checked_map_id,
                                    'default_map':training.default_checked_map_id,'maps':training._train_modedata_dic.get(training.current_checked_mode_id)}
    with open(os.path.join(directory(),'zuzong_status.json'),'w',encoding='utf8') as out:json.dump(data,out)
    log('status '+str(data))

_lobby_bgm_logged=False

def _ensure_lobby_bgm(view=None):
    global _lobby_bgm_logged
    if view is not None and hasattr(view,'play_bgm'):
        try:
            view.play_bgm()
            if not _lobby_bgm_logged:
                _lobby_bgm_logged=True
                log('V3.13 lobby bgm started via LabbyView.play_bgm')
            return True
        except Exception:pass
    try:
        from System.AudioManager import AudioManager
        for target in (AudioManager,):
            for mname in ('play_music_with_key','play_sound'):
                fn=getattr(target,mname,None)
                if callable(fn):
                    try:
                        fn('BGMLobby')
                        if not _lobby_bgm_logged:
                            _lobby_bgm_logged=True
                            log('V3.13 lobby bgm started via AudioManager.%s'%mname)
                        return True
                    except Exception:pass
        try:
            inst=AudioManager()
        except Exception:
            inst=None
        if inst is not None:
            for mname in ('play_music_with_key','play_sound'):
                fn=getattr(inst,mname,None)
                if callable(fn):
                    try:
                        fn('BGMLobby')
                        if not _lobby_bgm_logged:
                            _lobby_bgm_logged=True
                            log('V3.13 lobby bgm started via AudioManager().%s'%mname)
                        return True
                    except Exception:pass
    except Exception:pass
    return False

def lobby_scene_start(scene):
    from SceneManager.SceneBase import SceneBase
    SceneBase.start_scene(scene)
    attempt('enable frontend input',scene.enable_input)
    attempt('lobby scene bgm',_ensure_lobby_bgm,None)

_default_return_scheduled=False
_bomb_ai_trackers={}
_v34_bot_state={}

def native_world_ready(*args,**kwargs):
    global _default_return_scheduled
    if _travel_target is not None or _frontend_loading or _default_return_scheduled:return
    _default_return_scheduled=True
    # PostLoadMap can run while GameWorld still points to the previous world.
    def finish(delta):
        global _default_return_scheduled
        import gg
        _default_return_scheduled=False
        if _frontend_loading or _travel_target is not None:return False
        world=gg.game.uobject.get_world().get_name()
        if world=='Default':
            log('native frontend/return world ready '+world)
            enter_lobby()
        return False
    schedule_ticker(finish,0.5)

def lobby_create(view):
    if _boot_target=='match':
        view.uobject.set_visibility(1);return
    for name in ('init_labby_view','init_live_state','init_weapon_tag_state','init_test_config','on_bind_button_event','init_system_entries','refresh_self','set_gapeffect_name','check_battlepass_info','_LabbyView__play_lobby_video','_start_battle_anim'):
        attempt('lobby '+name,getattr(view,name))
    attempt('lobby bindings',bind_lobby,view)
    try:
        from ue_ui.ui_system.Labby.Labby import LabbyView as _LV35
        _LV35.set_update_manual_visibility=lambda _v,*_a,**_k:(_v.uobject.UpdateManualBtn.set_visibility(1) if getattr(_v,'uobject',None) is not None and _v.uobject.has_property('UpdateManualBtn') else None)
    except Exception:pass
    try:
        from ue_ui.ui_system.Labby.Labby import LabbyView as _LV37
        _LV37.save_happy_enter_enter=lambda _v,*_a,**_k:None
    except Exception:pass
    for _fn_h in ('init_happy_space_enter','check_music_box_open'):
        if hasattr(view,_fn_h):attempt('V3.7 lobby '+_fn_h,getattr(view,_fn_h))
    if hasattr(view,'set_invite_binding_visibility'):
        attempt('V3.7 lobby hide invite binding',view.set_invite_binding_visibility,False)
    for _hn in ('UpdateManualBtn','HyperNewsB7','HyperNewsB71','HyperNewsB8','Btn_HyperNews','HyperNews','BtnHappySpace','BtnHappySquareAds','WBP_InviteBindingBtn','WBP_AppStorePlayerEntry'):
        try:
            if view.uobject.has_property(_hn):view.uobject.get_property(_hn).set_visibility(1)
        except Exception:pass
    log('native lobby widgets initialized')

def bind_lobby(view):
    attempt('name',view.uobject.Text_Name.set_text,load_profile()['name'])
    from ue_ui.ui_system import UISystem
    for name,callback in (('Weapon',UISystem.open_weapon),('ModeBtn',UISystem.open_mode_view),
                          ('StartGame',start_match),('Inventory',UISystem.open_inventory)):
        def bind(n=name,fn=callback):
            widget=view.uobject.get_property(n)
            view.unbind_button_event_for_widget(widget)
            view.bind_button_event(widget,'OnClicked',fn)
        attempt('local lobby button '+name,bind)

def lobby_open(view,*args):
    if view is None or view.uobject is None:return
    if _boot_target=='match':
        view.uobject.set_visibility(1);return
    profile=load_profile()
    if 'zuzong_progression_ui' in sys.modules:
        attempt('refresh lobby progression',sys.modules['zuzong_progression_ui'].publish)
    pair=(profile.get('selected_mode'),profile.get('selected_map'))
    if pair==(1027,200011027):
        pair=(1031,200011031)
        profile.update(selected_mode=pair[0],selected_map=pair[1]);save_profile()
    if pair not in LOCAL_MODES:
        pair=(1007,100071007)
        profile.update(selected_mode=pair[0],selected_map=pair[1]);save_profile()
    from tables import GameplayMode_Table
    combat=GameplayMode_Table.get_var(pair[0],'GameplayModePath') in COMBAT_ALIASES
    label=re.split('[•·]',LOCAL_MODES[pair])
    def mode_name():
        widget=view.uobject.ModeName;title=label[0].strip()
        if not hasattr(view,'_zuzong_mode_font'):
            view._zuzong_mode_font=widget.get_property('Font').clone()
        font=view._zuzong_mode_font.clone()
        if len(title)>=16:
            font.set_field('Size',min(font.get_field('Size'),12))
        elif len(title)>=14:
            font.set_field('Size',min(font.get_field('Size'),13))
        widget.SetFont(font);widget.set_text(title)
    attempt('lobby mode label',mode_name)
    if hasattr(view,'init_happy_space_enter'):
        attempt('V3.7 lobby_open init_happy_space_enter',view.init_happy_space_enter)
    if hasattr(view,'set_invite_binding_visibility'):
        attempt('V3.7 lobby_open hide invite binding',view.set_invite_binding_visibility,False)
    for _hn in ('UpdateManualBtn','HyperNewsB7','HyperNewsB71','HyperNewsB8','BtnHappySpace','BtnHappySquareAds','WBP_InviteBindingBtn','WBP_AppStorePlayerEntry'):
        try:
            if view.uobject.has_property(_hn):view.uobject.get_property(_hn).set_visibility(1)
        except Exception:pass
    description=label[-1].strip() if combat else __import__('zuzong_vi').t('Luyện tập','Practice')
    attempt('lobby mode status',view.uobject.ModeDes.set_text,description)
    def mode_icon():
        from tables import GameplayMode_Table
        from Utility import Utility
        path=GameplayMode_Table.get_var(pair[0],'UnSelectedModeMiniImagePath')
        if path:Utility.set_image_with_path(path,view.uobject.ModeIcon,True)
    attempt('lobby mode icon',mode_icon)
    attempt('frontend scale',lambda:__import__('gg').ui.creator.set_frontend_resoultion(True))
    # The native frontend call above restores 1080p; apply the saved choice afterwards.
    attempt('V3.6 restore saved graphics after frontend scale',_restore_v36_saved_graphics)
    attempt('lobby open bgm',_ensure_lobby_bgm,view)

def start_match(*args,**kwargs):
    if time.time()-_lobby_entered_at<1.0:
        log('ignored transition click-through');return
    profile=load_profile()
    profile['local_match_custom']=False
    profile['local_bot_counts']={'1':4,'2':5}
    profile['local_player_camp']=1
    mode_id,map_id=profile.get('selected_mode'),profile.get('selected_map')
    from tables import GameplayMode_Table
    if GameplayMode_Table.get_var(mode_id,'GameplayModePath') in COMBAT_ALIASES:
        import zuzong_features
        import zuzong_progression_ui as _hf2_ui
        if not _hf2_ui._hf2_bind_offline_match_backend():return False
        if profile.get('selected_front_mode')==10006:return _hf2_ui._hf2_open_rank_party()
        front=profile.get('selected_front_mode')
        if front in getattr(zuzong_features,'_local_front_modes',{}):
            rolled=zuzong_features.choose_local_map_pair(front,exclude_last=True)
            if rolled is not None:
                mode_id,map_id=rolled[0],rolled[1]
                profile.update(selected_mode=mode_id,selected_map=map_id)
                save_profile()
        zuzong_features.open_local_party(mode_id,map_id)
    else:request_supported_mode(mode_id,map_id)

def request_supported_mode(mode_id,map_id):
    if (mode_id,map_id) not in LOCAL_MODES:
        import gg
        gg.ui.show_tips('Chế độ này cần máy chủ gốc. Mở Luyện tập để chọn chế độ cục bộ.')
        return
    from tables import GameplayMode_Table
    if GameplayMode_Table.get_var(mode_id,'GameplayModePath') in COMBAT_ALIASES:open_local_hero_choice(mode_id,map_id)
    else:start_mode(mode_id,map_id)


def sync_local_native_team(state):
    """Keep the replicated team ID aligned with its actual native membership."""
    for comp in state.get_actor_components():
        if not comp.has_property('TeamInfo') or not comp.has_property('TeamID'):continue
        team=comp.get_property('TeamInfo')
        if team is None:continue
        private=team.get_property('PrivatedInfo')
        if private is None:continue
        team_id=int(private.get_property('TeamID'))
        if int(comp.get_property('TeamID'))!=team_id:
            comp.set_property('TeamID',team_id)
            comp.OnRep_TeamID()
            log('V11 native team membership synchronized id='+str(team_id))
        return team_id


def sync_native_spectator_hud(pc,target,marker):
    """Deliver the original observer target notification missing on local authority."""
    if marker.get('hud_target')==target:return
    now=time.time()
    if now<marker.get('next_hud_sync',0):return
    marker['next_hud_sync']=now+1
    from unreal_engine.classes import WidgetBlueprintLibrary,Object
    cls=ue.load_object(Object,'/Game/Blueprints/UI/GameHUD/System/OB/BP_HUD_ObserveBottomInfo.BP_HUD_ObserveBottomInfo_C')
    widgets=WidgetBlueprintLibrary.get_cdo().GetAllWidgetsOfClass(WorldContextObject=pc,WidgetClass=cls,TopLevelOnly=False)
    # The shipped Python bridge returns output arguments as a one-element tuple.
    if len(widgets)==1 and isinstance(widgets[0],(list,tuple)):widgets=widgets[0]
    notified=False
    for widget in widgets:
        if widget.get_property('SpectatedPS')!=target:
            widget.OnSpectatedPlayerChanged(NewSpectatedPlayer=target)
        notified=True
    if notified:
        marker['hud_target']=target
        log('V16 native observer HUD target='+target.get_name())


def resume_native_bomb_spectator():
    """Complete the original client spectating entry for local bomb authority."""
    import gg
    if not gg.configData.get_is_in_gameplay():return
    pc=gg.game.uobject.get_player_controller();world=pc.get_world()
    gs=world.get_property('GameState');state=pc.get_property('PlayerState')
    if gs is None or state is None or not state.has_property('MainCharacter'):return
    comp=next((c for c in pc.get_actor_components() if c.get_class().get_name()=='BP_BFPlayerControllerCompSpectated_Bomb_C'),None)
    if comp is None:return
    sync_local_native_team(state)
    main=state.get_property('MainCharacter')
    entry=next((e for e in gs.get_property('GSCharacterPoolStates') if e.get_field('Character')==main),None)
    key=gs.get_name()
    if entry is None or not entry.get_field('bIsDead'):
        _local_spectator_deaths.pop(key,None)
        return
    token=int(entry.get_field('Token'))
    marker=_local_spectator_deaths.get(key)
    if marker is None or marker['token']!=token:
        marker={'token':token,'since':time.time(),'entered':False}
        _local_spectator_deaths[key]=marker
    if time.time()-marker['since']<5:return
    if str(gs.get_property('GameFlowState'))!='InProgress':return
    if comp.has_property('bSpectatingC4State') and comp.get_property('bSpectatingC4State'):return
    target=comp.GetSpectatedPlayerState()
    if target is not None and target!=state:
        character=target.get_property('MainCharacter')
        target_entry=next((e for e in gs.get_property('GSCharacterPoolStates') if e.get_field('Character')==character),None)
        if (character is not None and target_entry is not None and not target_entry.get_field('bIsDead')
                and not character.IsInPool() and sync_local_native_team(target)==sync_local_native_team(state)):
            # Standalone selects the native observer/HUD target, but leaves the
            # controller camera on SpectatorPawn without the server view update.
            if pc.GetViewTarget()!=character:
                pc.SetViewTargetWithBlend(character,0.0,0,0.0,False)
                log('V15 native spectator camera linked to '+character.get_name())
            marker['entered']=True
            attempt('native spectator HUD target',sync_native_spectator_hud,pc,target,marker)
            return
    now=time.time()
    if marker.get('requests',0)>=4 or now-marker.get('last_request',0)<1.5:return
    marker['last_request']=now;marker['requests']=marker.get('requests',0)+1
    if not marker.get('begin_sent'):
        marker['begin_sent']=True
        comp.ClientBeginSpectating()
    comp.ServerViewNextPlayer(Dir=1)
    log('V15 requested native bomb spectating token=%s attempt=%s'%(token,marker['requests']))


def select_bot_behavior_tree_path(alias):
    """Pick the mode's shipped production BehaviorTree, falling back safely if unmounted."""
    candidates=PRODUCTION_BOT_TREES.get(alias,('/Game/Blueprints/AI/BehaviorTree/BT_TDM/BT_TDM_Rookie.BT_TDM_Rookie',))
    exists=getattr(ue,'is_package_exist',None)
    for path in candidates:
        if not callable(exists) or exists(path.split('.')[0]):
            return path
    return candidates[-1]


def order_extra_levels_global_first(extra_levels):
    """Place *_Global sublevels first so baked RecastNavMesh registers before empty Gameplay duplicates."""
    if not extra_levels or not isinstance(extra_levels,str):
        return extra_levels or ''
    parts=[]
    for item in extra_levels.split(','):
        item=item.strip()
        if item and item not in parts:
            parts.append(item)
    globals_first=[p for p in parts if p.rsplit('/',1)[-1].lower().endswith('_global')]
    others=[p for p in parts if p not in globals_first]
    return ','.join(globals_first+others)


def reset_match_runtime_state(reason=''):
    """Clear per-match readiness, NavMesh recovery, rooted class refs, and surrender flags on world travel."""
    global _match_init_generation
    _match_init_generation+=1
    _nav_recovery_state.clear()
    _local_spectator_deaths.clear()
    _bomb_ai_trackers.clear()
    _v34_bot_state.clear()
    _v37_bot_weapon_state.clear()
    _v37_glow_state.clear()
    _v37_setting_sync_state.clear()
    if 'zuzong_features' in sys.modules:
        try:sys.modules['zuzong_features']._party_stage=None
        except Exception:pass
    for native_class in list(_rooted_native_classes):
        attempt('release match class root',native_class.remove_from_root)
    _rooted_native_classes.clear()
    _preloaded_skin_classes.clear()
    _skin_refresh_state.clear()
    _native_skin_replacements.clear()
    try:
        ue._zuzong_configured_matches=set()
    except Exception:
        pass
    if 'zuzong_features' in sys.modules:
        feat=sys.modules['zuzong_features']
        if hasattr(feat,'reset_surrender_state'):
            attempt('reset surrender state '+str(reason),feat.reset_surrender_state,reason)
        if hasattr(feat,'reset_match_stats'):
            attempt('V3.2 reset match stats '+str(reason),feat.reset_match_stats,reason)
    attempt('V3.1 gc collect on reset',gc.collect)


def _streaming_levels_ready(world,map_id=None):
    """Return True when all world streaming sublevels (including Global/Gameplay/AI) are loaded and visible."""
    try:
        if not world.has_property('StreamingLevels'):
            return True
        levels=list(world.get_property('StreamingLevels') or ())
        loaded_names=set()
        for lvl in levels:
            if lvl is None:continue
            loaded=lvl.IsLevelLoaded() if 'IsLevelLoaded' in lvl.functions() else True
            visible=lvl.IsLevelVisible() if 'IsLevelVisible' in lvl.functions() else True
            if not (loaded and visible):
                return False
            pkg=''
            try:
                if lvl.has_property('PackageNameToLoad'):pkg=str(lvl.get_property('PackageNameToLoad') or '')
                elif lvl.has_property('WorldAsset'):pkg=str(lvl.get_property('WorldAsset') or '')
                if not pkg and 'GetLoadedLevel' in lvl.functions():
                    ll=lvl.GetLoadedLevel()
                    if ll is not None and ll.get_outer() is not None:pkg=str(ll.get_outer().get_name())
            except Exception:
                pass
            if pkg:
                loaded_names.add(pkg.rsplit('/',1)[-1].split('.')[0].lower())
        if map_id:
            try:
                from tables import MapEntry_Table
                mrow=MapEntry_Table.get_data(map_id) or {}
                for fld in ('GlobalLevelPath','GameplayLevelPath','AILevelPath'):
                    p=mrow.get(fld)
                    if isinstance(p,str) and p.strip():
                        stem=p.strip().rsplit('/',1)[-1].split('.')[0].lower()
                        if loaded_names and stem not in loaded_names:
                            return False
            except Exception:
                pass
        return True
    except Exception:
        return True


def _navmesh_outer_world_name(actor):
    try:
        outer=actor.get_outer()
        if outer is not None:
            outer2=outer.get_outer()
            if outer2 is not None and hasattr(outer2,'get_name'):
                return str(outer2.get_name())
            if hasattr(outer,'get_name'):
                return str(outer.get_name())
    except Exception:
        pass
    return ''


def _find_global_streaming_level(world,map_id=None):
    """Locate the *_Global ULevelStreaming handle via World.StreamingLevels or GameplayStatics.GetStreamingLevel."""
    try:
        if world.has_property('StreamingLevels'):
            for lvl in (world.get_property('StreamingLevels') or ()):
                if lvl is None:continue
                pkg=''
                try:
                    if lvl.has_property('PackageNameToLoad'):pkg=str(lvl.get_property('PackageNameToLoad') or '')
                    elif lvl.has_property('WorldAsset'):pkg=str(lvl.get_property('WorldAsset') or '')
                    if not pkg and 'GetLoadedLevel' in lvl.functions():
                        ll=lvl.GetLoadedLevel()
                        if ll is not None and ll.get_outer() is not None:pkg=str(ll.get_outer().get_name())
                except Exception:
                    continue
                if '_global' in pkg.lower():
                    return lvl
    except Exception:
        pass
    if map_id:
        try:
            from tables import MapEntry_Table
            from unreal_engine.classes import GameplayStatics
            gp=MapEntry_Table.get_var(map_id,'GlobalLevelPath') or ''
            if isinstance(gp,str) and gp.strip():
                gs_cdo=GameplayStatics.get_cdo()
                if 'GetStreamingLevel' in gs_cdo.functions():
                    clean=gp.strip().split('.')[0]
                    short=clean.rsplit('/',1)[-1]
                    for cand in (clean,short):
                        lvl=gs_cdo.GetStreamingLevel(world,cand)
                        if lvl is not None:
                            return lvl
        except Exception:
            pass
    return None


def _ensure_global_navmesh_ready(world,starts,mode_key,map_id=None):
    """Verify baked RecastNavMesh is navigable; recover if an empty Gameplay NavMesh won the streaming race."""
    try:
        from unreal_engine.classes import NavigationSystemV1
        nav_cdo=NavigationSystemV1.get_cdo()
        nav_sys=nav_cdo.GetNavigationSystem(world) if 'GetNavigationSystem' in nav_cdo.functions() else None
        if nav_sys is None:
            return 'waiting'
        if 'IsNavigationBeingBuilt' in nav_cdo.functions() and nav_cdo.IsNavigationBeingBuilt(world):
            return 'waiting'
        extent=ue.FVector(500.0,500.0,500.0) if hasattr(ue,'FVector') else None
        projected=False
        for spot in starts[:3]:
            try:
                loc=spot.get_actor_location()
                res=nav_cdo.K2_ProjectPointToNavigation(WorldContextObject=world,Point=loc,QueryExtent=extent) if extent is not None else nav_cdo.K2_ProjectPointToNavigation(WorldContextObject=world,Point=loc)
                ok=res[0] if isinstance(res,(tuple,list)) and res else bool(res)
                if ok:
                    projected=True
                    break
            except Exception:
                continue
        if projected:
            return 'ready'
        # V3.2: Check if *_Global's RecastNavMesh is ALREADY loaded and valid before evicting/unloading!
        global_nav=None
        for actor in list(world.all_actors()):
            try:
                cname=actor.get_class().get_name()
                if 'RecastNavMesh' not in cname:continue
                if '_global' in _navmesh_outer_world_name(actor).lower():
                    global_nav=actor;break
            except Exception:
                continue
        if global_nav is not None:
            for spot in starts[:3]:
                try:
                    loc=spot.get_actor_location()
                    res=nav_cdo.K2_ProjectPointToNavigation(WorldContextObject=world,Point=loc,NavData=global_nav,QueryExtent=extent) if extent is not None else nav_cdo.K2_ProjectPointToNavigation(WorldContextObject=world,Point=loc,NavData=global_nav)
                    ok=res[0] if isinstance(res,(tuple,list)) and res else bool(res)
                    if ok:
                        if nav_sys.has_property('MainNavData'):
                            nav_sys.set_property('MainNavData',global_nav)
                        log('V3.2 adopted loaded Global RecastNavMesh directly without sublevel reload')
                        return 'ready'
                except Exception:
                    continue
        state=_nav_recovery_state.setdefault(mode_key,{'phase':'idle','attempts':0,'since':time.time()})
        global_stream=_find_global_streaming_level(world,map_id)
        if state['phase']=='unloading':
            elapsed_u=time.time()-state['since']
            is_loaded=False
            if global_stream is not None:
                try:
                    is_loaded=bool(global_stream.IsLevelLoaded()) if 'IsLevelLoaded' in global_stream.functions() else False
                except Exception:
                    is_loaded=False
            if (is_loaded and elapsed_u<3.5) or elapsed_u<0.6:
                return 'waiting'
            if global_stream is not None:
                try:
                    if 'SetShouldBeLoaded' in global_stream.functions():
                        global_stream.SetShouldBeLoaded(True)
                    elif global_stream.has_property('bShouldBeLoaded'):
                        global_stream.set_property('bShouldBeLoaded',True)
                    if 'SetShouldBeVisible' in global_stream.functions():
                        global_stream.SetShouldBeVisible(True)
                    elif global_stream.has_property('bShouldBeVisible'):
                        global_stream.set_property('bShouldBeVisible',True)
                except Exception as err:
                    log('V22.4 nav recovery reload err: '+str(err))
            state['phase']='reloading';state['since']=time.time()
            log('V22.4 nav recovery reloading Global sublevel attempt=%s'%state['attempts'])
            return 'waiting'
        if state['phase']=='reloading':
            is_ready_lvl=False
            if global_stream is not None:
                try:
                    is_ready_lvl=bool(global_stream.IsLevelLoaded() and global_stream.IsLevelVisible())
                except Exception:
                    is_ready_lvl=False
            if (not is_ready_lvl and (time.time()-state['since'])<6.0) or (time.time()-state['since'])<1.2:
                return 'waiting'
            if nav_sys.has_property('bAutoCreateNavigationData'):
                try:nav_sys.set_property('bAutoCreateNavigationData',True)
                except Exception:pass
            state['phase']='idle'
        if state['attempts']>=1:
            # V3.2: Never unload/reload *_Global a 2nd time (causes libUE4 UAF crash on C_Commons).
            if nav_sys.has_property('bAutoCreateNavigationData'):
                try:nav_sys.set_property('bAutoCreateNavigationData',True)
                except Exception:pass
            if global_stream is not None:
                try:
                    if 'SetShouldBeLoaded' in global_stream.functions():global_stream.SetShouldBeLoaded(True)
                    if 'SetShouldBeVisible' in global_stream.functions():global_stream.SetShouldBeVisible(True)
                except Exception:pass
            log('V3.2 nav recovery finished single safe attempt; proceeding with current NavMesh')
            return 'ready'
        # V3.2: Suppress auto-spawning persistent-level empty NavMesh during Global sublevel reload!
        if nav_sys.has_property('bAutoCreateNavigationData'):
            try:nav_sys.set_property('bAutoCreateNavigationData',False)
            except Exception:pass
        # Evict any empty non-Global RecastNavMesh/BFONavigationData that won RegisterNavData() first.
        evicted=[]
        for actor in list(world.all_actors()):
            try:
                cname=actor.get_class().get_name()
                if 'RecastNavMesh' not in cname and 'BFONavigationData' not in cname:
                    continue
                owner_name=_navmesh_outer_world_name(actor)
                if '_global' in owner_name.lower():
                    continue
                aname=actor.get_name()
                if 'K2_DestroyActor' in actor.functions():
                    actor.K2_DestroyActor()
                    evicted.append((aname,owner_name))
            except Exception:
                continue
        state['attempts']+=1;state['since']=time.time()
        if global_stream is not None:
            try:
                try:
                    import gg as _gg_nav
                    _pc_nav=_gg_nav.game.uobject.get_player_controller()
                    _lp_nav=_pc_nav.get_property('Pawn') if _pc_nav is not None else None
                    _v35_suspend_all_pawns_gravity(world,_lp_nav,'nav_global_unload')
                except Exception:pass
                if 'SetShouldBeLoaded' in global_stream.functions():
                    global_stream.SetShouldBeLoaded(False)
                elif global_stream.has_property('bShouldBeLoaded'):
                    global_stream.set_property('bShouldBeLoaded',False)
                state['phase']='unloading'
                log('V22.4 nav recovery evicted empty NavMesh=%s and unloading Global sublevel attempt=%s'%(evicted,state['attempts']))
                return 'waiting'
            except Exception as err:
                log('V22.4 nav recovery unload err: '+str(err))
        log('V22.4 nav recovery evicted=%s (no Global stream handle found)'%evicted)
        return 'waiting'
    except Exception as err:
        log('V22.4 nav check retry after err: '+str(err))
        return 'waiting'


def _configure_native_surrender_comp(mode,allow_surrender):
    """Enable native surrender component thresholds for local 2-team bot matches (player-initiated only)."""
    if mode is None:return
    for comp in mode.get_actor_components():
        if 'Surrender' not in comp.get_class().get_name():continue
        if not allow_surrender:
            if comp.has_property('bSurrenderEnable'):comp.set_property('bSurrenderEnable',False)
            continue
        for prop,val in (
            ('bSurrenderEnable',True),
            ('RoundNumMin',0),
            ('OfflinePlayerCountMin',0),
            ('BeginTimeLimit',0.0),
            ('HalfGameSurrenderCountMax',99),
            ('AllBotVoteTime',1.2),
            ('AIVoteDelayMin',0.2),
            ('AIVoteDelayMax',0.5),
            ('DelayGameOverTick',1.5),
        ):
            if comp.has_property(prop):
                try:comp.set_property(prop,val)
                except Exception:pass
        if 'Activate' in comp.functions():
            try:comp.Activate(True)
            except Exception:pass


def setup_local_bot_match(force=False):
    """Initialize local match authority, verified NavMesh, production AI trees, and chosen hero.
    Returns True when setup completed (or not applicable), False when world/sublevels are still loading.
    """
    import gg
    from unreal_engine.classes import Object
    from unreal_engine.enums import ESpawnAIType
    from tables import Heros_Table,GameplayMode_Table
    mode_id=gg.trainModeData.current_game_play_mode_id
    row=GameplayMode_Table.get_data(mode_id) or {}
    alias=row.get('GameplayModePath')
    is_beginer=(alias=='BeginerTDM' or mode_id==1027)
    if alias not in COMBAT_ALIASES and not is_beginer:
        if alias=='TN':
            try:
                from System.ConfigHelper import ConfigHelper
                gg.configData.config_helper.send_data_to_battle(ConfigHelper.ON_GATE_SERVER_CONNECT_STATE_CHANGED,json.dumps({'NetValid':1}))
            except Exception:
                pass
            try:
                _w_tn=gg.game.uobject.get_world()
                _pc_tn=gg.game.uobject.get_player_controller()
                if _pc_tn is not None:
                    _v35_restore_all_pawns_gravity(_w_tn,_pc_tn.get_property('Pawn'),None,'training_ready')
                attempt('V3.7 apply training settings',_v37_apply_gameplay_settings,'training_ready')
                attempt('V3.7 schedule training setting sync',_start_v37_match_setting_sync)
                attempt('V3.5 start training guards',_start_v35_match_guards)
            except Exception:pass
        return True
    world=gg.game.uobject.get_world()
    if world is None:return False
    mode=world.get_property('AuthorityGameMode')
    gs=world.get_property('GameState')
    if mode is None or gs is None:return False
    mode_key=mode.get_name()
    configured=getattr(ue,'_zuzong_configured_matches',set())
    if mode_key in configured:return True
    pc=gg.game.uobject.get_player_controller()
    if pc is None:return False
    pawn=pc.get_property('Pawn');state=pc.get_property('PlayerState')
    if pawn is None or state is None:return False
    nav_recovering=_nav_recovery_state.get(mode_key,{}).get('phase') in ('unloading','reloading')
    if not nav_recovering and not _v35_streaming_levels_ready(world,gg.trainModeData.current_map_id):
        return False
    profile=load_profile()
    if is_beginer:
        if state.has_property('bIsConnected'):
            state.set_property('bIsConnected',True)
            if 'OnRep_IsConnected' in state.functions():state.OnRep_IsConnected()
        if state.has_property('ServerID'):
            state.set_property('ServerID',profile['uid'])
            if 'OnRep_ServerID' in state.functions():state.OnRep_ServerID()
        gg.run_command('AFKSwitcher')
        for comp in pc.get_actor_components():
            if 'SetAFKEnable' in comp.functions():comp.SetAFKEnable(False)
        if pc.has_property('MinAfkTime'):pc.set_property('MinAfkTime',36000)
        if gs.has_property('AFKGiveUpTimeout'):gs.set_property('AFKGiveUpTimeout',36000)
        if 'OnLoadingSceneClosed' in pc.functions():
            attempt('V22.4 BeginerTDM loading closed',pc.OnLoadingSceneClosed)
        if 'StandaloneResumeFlow' in mode.functions():
            attempt('V22.4 BeginerTDM resume flow',mode.StandaloneResumeFlow,pc)
        # BeginerTDM pauses its WarnUp timer ~1-3s after load waiting for the retired tutorial popup;
        # RemainingTime is a UScriptStruct {'Value': N}, so extract its plain scalar before comparing.
        gen=_match_init_generation
        w_started=time.time()
        last_rem=[None,0]
        def _resume_beginer_watch(delta):
            if gen!=_match_init_generation or (time.time()-w_started)>45.0:
                return False
            try:
                cw=gg.game.uobject.get_world()
                if cw is None or cw.get_name() in ('Launch','Default','L_Frontend_Main'):
                    return False
                cgs=cw.get_property('GameState');cmode=cw.get_property('AuthorityGameMode')
                cpc=gg.game.uobject.get_player_controller()
                if cgs is None or cmode is None or cpc is None:
                    return True
                cflow=str(cgs.get_property('GameFlowState')) if cgs.has_property('GameFlowState') else ''
                if cflow=='InProgress':
                    # BeginerTDM spawns AI controllers with BrainComponent stopped while waiting for retired guide steps.
                    # Start the shipped production TDM BehaviorTree on any idle controller cleanly.
                    idle=[]
                    for act in list(cw.all_actors()):
                        try:
                            if 'AIController' not in act.get_class().get_name():continue
                            br=act.get_property('BrainComponent') if act.has_property('BrainComponent') else None
                            if br is None or ('IsRunning' in br.functions() and not br.IsRunning()):
                                idle.append(act)
                        except Exception:
                            continue
                    if idle:
                        bt_path=select_bot_behavior_tree_path('TDM')
                        tree=ue.load_object(Object,bt_path)
                        started=0
                        if tree is not None:
                            for act in idle:
                                try:
                                    if 'RunBehaviorTree' in act.functions() and act.RunBehaviorTree(tree):
                                        started+=1
                                except Exception:
                                    pass
                        log('V22.4 BeginerTDM started native TDM BehaviorTree on %d/%d idle bots'%(started,len(idle)))
                    return False
                rem_val=None
                if cgs.has_property('RemainingTime'):
                    raw_rem=native_plain(cgs.get_property('RemainingTime'))
                    if isinstance(raw_rem,dict):rem_val=raw_rem.get('Value')
                    else:rem_val=raw_rem
                if rem_val is not None and last_rem[0]==rem_val:
                    last_rem[1]+=1
                else:
                    last_rem[0]=rem_val;last_rem[1]=0
                if cflow=='WarnUp' and last_rem[1]>=1:
                    if 'OnLoadingSceneClosed' in cpc.functions():
                        cpc.OnLoadingSceneClosed()
                    if 'StandaloneResumeFlow' in cmode.functions():
                        cmode.StandaloneResumeFlow(cpc)
                        log('V22.4 BeginerTDM resumed stalled WarnUp rem=%s'%rem_val)
                    last_rem[1]=0
            except Exception:
                return False
            return True
        if hasattr(ue,'add_ticker'):
            schedule_ticker(_resume_beginer_watch,1.0)
        configured.add(mode_key);ue._zuzong_configured_matches=configured
        attempt('V3.7 apply BeginerTDM settings',_v37_apply_gameplay_settings,'beginer_tdm')
        attempt('V3.7 schedule BeginerTDM setting sync',_start_v37_match_setting_sync)
        log('V22.4 BeginerTDM flow resumed cleanly mode=%s'%mode_id)
        return True
    if not state.has_property('bIsConnected'):return True
    starts=[a for a in world.all_actors() if a.get_class().get_name()=='BFPlayerStart']
    if nav_recovering and not force:
        nav_status=_ensure_global_navmesh_ready(world,starts,mode_key,gg.trainModeData.current_map_id)
        if nav_status!='ready':
            return False
    if not starts:
        if force:raise RuntimeError('Map has no local spawn points')
        return False
    if not force:
        nav_status=_ensure_global_navmesh_ready(world,starts,mode_key,gg.trainModeData.current_map_id)
        if nav_status!='ready':
            return False
    elif nav_recovering:
        # Safety net: if force timeout fired mid-recovery, ensure *_Global is loaded & visible!
        gs_lvl=_find_global_streaming_level(world,gg.trainModeData.current_map_id)
        if gs_lvl is not None:
            try:
                if 'SetShouldBeLoaded' in gs_lvl.functions():gs_lvl.SetShouldBeLoaded(True)
                if 'SetShouldBeVisible' in gs_lvl.functions():gs_lvl.SetShouldBeVisible(True)
            except Exception:pass
    _floor_start=_v35_pick_safe_spawn(world,int(profile.get('local_player_camp',1))-1)
    if not _v35_floor_collision_ready(world,pawn,_v35_cache_world_spawns(world),probe_xyz=_floor_start):
        _v35_suspend_all_pawns_gravity(world,pawn,'v39_waiting_for_spawn_collision')
        return False
    ai=next((comp for comp in mode.get_actor_components() if 'GameModeGenerateAI_Immediate' in comp.functions()),None)
    if ai is None:
        if force:raise RuntimeError('Mode has no AI generator component')
        return False
    hero=profile.get('selected_hero',20000006)
    state.set_property('bIsConnected',True)
    state.set_property('ServerID',profile['uid'])
    state.OnRep_IsConnected();state.OnRep_ServerID()
    gg.run_command('AFKSwitcher')
    for comp in pc.get_actor_components():
        if 'SetAFKEnable' in comp.functions():comp.SetAFKEnable(False)
    camp=max(1,min(2,int(profile.get('local_player_camp',1))))
    state.set_property('ServerTeamId',camp-1)
    # Native team IDs are 1/2; spawn-point indexes and server camps are 0/1.
    # Writing the latter to this component leaves no eligible teammate to watch.
    sync_local_native_team(state)
    skin=profile.get('hero_skins',{}).get(str(hero)) or Heros_Table.get_var(hero,'DefaultSkin_ID')
    if state.get_property('HeroID')!=hero:
        state.set_property('HeroID',hero)
        pawn.SetHeroID(hero)
        state.OnRep_HeroID()
    state.set_property('HeroSkinID',skin)
    state.OnRep_HeroSkinID()
    pawn.set_property('HeroSkinID',skin)
    pawn.BP_HandledleCharacterSkin()
    pc.set_property('MinAfkTime',36000)
    gs.set_property('AFKGiveUpTimeout',36000)
    if gs.has_property('bUsePoolSetSkinID'):gs.set_property('bUsePoolSetSkinID',True)
    if gs.has_property('bNeedGuide'):gs.set_property('bNeedGuide',False)
    attempt('local custom room rules',apply_local_room_rules,gs,mode)
    # The native pool replication reads the equipment held on PlayerState.
    # Populate it before applying the initial active-character pool state.
    attempt('native local weapon skin list',apply_local_weapon_skins)
    pool=gs.get_property('GSCharacterPoolStates')
    previous=[entry.clone() for entry in pool]
    for entry in pool:
        if entry.get_field('Character')==pawn:entry.set_field('HeroSkinID',skin)
    gs.set_property('GSCharacterPoolStates',pool)
    gs.OnRep_GSCharacterPoolState(previous)
    mode.ChangeName(pc,profile['name'],True)
    bomb=alias in ('BM','IM','Storm')
    free_for_all=int(row.get('TeamNub') or 2)>2
    attempt('V22.4 configure native surrender component',_configure_native_surrender_comp,mode,not free_for_all)
    tree_path=select_bot_behavior_tree_path(alias)
    tree=ue.load_object(Object,tree_path)
    bot_class=ue.load_object(Object,'/Game/Blueprints/Character/BP_Hero06.BP_Hero06_C')
    total=max(2,min(16,int(row.get('ModePlayerNum') or 10)))
    team_config={str(index):1 for index in range(2,total+1)} if free_for_all else {str(t):total//2-int(t==camp) for t in (1,2)}
    if profile.get('local_match_custom') and not free_for_all:team_config=profile.get('local_bot_counts',team_config)
    expected_bots=sum(max(0,min(8,int(team_config.get(str(k),0)))) for k in team_config)
    _roster_ctrls=[a for a in world.all_actors() if 'AIController' in a.get_class().get_name()]
    _roster_counts={}
    _roster_pending=False
    for _ctrl in _roster_ctrls:
        _pawn=_ctrl.get_property('Pawn') if _ctrl.has_property('Pawn') else None
        _team=_v34_pawn_team_id(_pawn) if _pawn is not None else None
        if _team is None:_roster_pending=True
        else:_roster_counts[str(_team)]=_roster_counts.get(str(_team),0)+1
    if _roster_pending:return False
    existing_ai=sum(_roster_counts.values())
    _roster_missing=any(_roster_counts.get(str(_t),0)<max(0,min(8,int(_n))) for _t,_n in team_config.items())
    _spawn_state=_nav_recovery_state.setdefault('roster:'+mode_key,{'last':0.0,'attempts':0})
    if _roster_missing:
        if time.time()-_spawn_state['last']<5.0:return False
        _spawn_state['last']=time.time();_spawn_state['attempts']+=1
    _bot_prof=_v34_target_bot_profile()
    _v34_configure_gamemode_ai_difficulty(mode,_bot_prof)
    if _roster_missing:
        roster=profile.get('local_match_roster',[])
        for camp_key in team_config:
            camp=int(camp_key)
            spots=[spot for spot in starts if spot.get_property('TeamIndex')==camp-1] or starts
            count=max(0,min(8,int(team_config.get(str(camp),0))))
            for index in range(_roster_counts.get(str(camp),0),count):
                spot=spots[index%len(spots)]
                member=next((p for p in roster if p.get('camp')==camp and p.get('slot')==index+1+(camp==int(profile.get('local_player_camp',1)))),None)
                bot_hero=member['hero_id'] if member else 20000006
                path='/Game/Blueprints/Character/BP_Hero%02d.BP_Hero%02d_C'%(bot_hero%100,bot_hero%100)
                chosen_class=ue.load_object(Object,path) if ue.is_package_exist(path.split('.')[0]) else bot_class
                ai.GameModeGenerateAI_Immediate(Location=spot.get_actor_location(),Rotator=spot.get_actor_rotation(),
                    BehaviorTreeTemplate=tree,DefaultCharacter=chosen_class,AutoReborn=not bomb,
                    TeamAlias=camp,RebornTimeBase=3.0,HeroID=bot_hero,
                    SpawnType=ESpawnAIType.From_Command,pStartSpot=spot,CustomAIId=camp*100+index)
    else:
        log('V22.4 skipped duplicate bot spawn existing_ai=%s expected=%s'%(existing_ai,expected_bots))
    _verified_ctrls=[a for a in world.all_actors() if 'AIController' in a.get_class().get_name()]
    _verified_teams={}
    for _c in _verified_ctrls:
        _p=_c.get_property('Pawn') if _c.has_property('Pawn') else None
        _t=_v34_pawn_team_id(_p) if _p is not None else None
        if _t is not None:_verified_teams[str(_t)]=_verified_teams.get(str(_t),0)+1
    _verified=sum(_verified_teams.values())
    if any(_verified_teams.get(str(_t),0)<max(0,min(8,int(_n))) for _t,_n in team_config.items()):
        log('V3.13 waiting for generated bot pawns %s/%s'%(_verified,expected_bots))
        return False
    log('V3.13 bot roster verified %s/%s'%(_verified,expected_bots))
    attempt('NX v101 post-spawn UE4 GC',_exec_ue_console_cmd,'obj gc')
    attempt('NX v101 post-spawn python GC',gc.collect)
    configured.add(mode_key);ue._zuzong_configured_matches=configured
    attempt('V3.7 apply match settings & custom UI',_v37_apply_gameplay_settings,'match_setup')
    attempt('V3.7 schedule post-load setting sync',_start_v37_match_setting_sync)
    attempt('V3.6 restore saved graphics after match setup',_restore_v36_saved_graphics)
    attempt('V3.5 restore streaming gravity',_v35_restore_all_pawns_gravity,world,pawn,camp-1,'match_ready')
    attempt('V3.5 start match guards',_start_v35_match_guards)
    if _bot_prof.get('boost_enabled'):
        attempt('V3.7 start fixed bot combat ticker',_start_v34_bot_combat_ticker)
    elif _bot_prof.get('apply_gamemode_level') and int(_bot_prof.get('ai_level',0))>0:
        attempt('V3.7 enforce Easy native AILevel',_v37_enforce_easy_bot_level,int(_bot_prof['ai_level']))
    log('V3.7 native local mode=%s alias=%s bots=%s tree=%s ai_level=%s boost=%s rank=%s casual_diff=%s tier=%s'%(
        mode_id,alias,team_config,tree_path,_bot_prof['ai_level'],_bot_prof.get('boost_enabled'),_bot_prof['is_rank'],_bot_prof.get('casual_diff',0),_bot_prof.get('rank_id')))
    return True


def retain_match_class(native_class):
    """Python references alone do not protect these loaded classes during travel GC."""
    if not native_class.is_rooted():
        native_class.add_to_root()
        _rooted_native_classes.append(native_class)


def wants_hero_melee():
    profile=load_profile()
    return bool(profile.get('hero_melee',{}).get(str(profile.get('selected_hero'))) and profile.get('hero_melee_priority',1))


def equipped_weapon_pairs():
    pairs={int(key):int(value) for key,value in load_profile().get('equipped_skins',{}).items()
            if int(key)!=207000001 or not wants_hero_melee()}
    if wants_hero_melee():pairs[207000001]=int(load_profile()['hero_melee'][str(load_profile()['selected_hero'])])
    return pairs


def desired_final_kill_state(skin_id):
    skin_id=int(skin_id or 0)
    if skin_id<=0:return 0
    overrides=load_profile().get('final_kill_states',{})
    if str(skin_id) in overrides:return 1 if int(overrides[str(skin_id)])==1 else 0
    return 1


def seed_native_equipment(state):
    from unreal_engine.structs import WeaponSkinListItem,SkinItem
    profile=load_profile()
    if state.has_property('bHeirloomFirst'):state.set_property('bHeirloomFirst',bool(profile.get('hero_melee_priority',1)))
    choices=[WeaponSkinListItem(ItemID=int(weapon),CurrentWeaponSkinList=[int(skin)]+local_spare_skins(weapon,skin))
             for weapon,skin in equipped_weapon_pairs().items()]
    equipped={int(weapon):SkinItem(SkinID=int(skin),PendantID=int(profile.get('equipped_pendants',{}).get(str(weapon),0) or 0),
                                   FinalKillState=desired_final_kill_state(skin),SpareSkinIds=local_spare_skins(weapon,skin))
              for weapon,skin in equipped_weapon_pairs().items()}
    for comp in state.get_actor_components():
        if comp.has_property('WeaponSkinList'):comp.set_property('WeaponSkinList',choices)
        if comp.has_property('WeaponSkins'):comp.set_property('WeaponSkins',equipped)
        if comp.has_property('KnifeSkinID'):
            knife=equipped_weapon_pairs().get(207000001,0)
            comp.set_property('KnifeSkinID',knife)


def local_spare_skins(weapon,primary):
    from tables import WeaponSkin_Table
    return [int(skin) for skin in load_profile().get('spare_skins',{}).get(str(weapon),[])
            if int(skin)!=int(primary) and WeaponSkin_Table.get_var(int(skin),'Weapons_ID')==int(weapon)][:1]


def apply_local_room_rules(gs,mode):
    profile=load_profile()
    if not profile.get('local_match_custom'):return
    values={row.get('key'):row.get('value') for row in profile.get('local_room_settings',[]) if isinstance(row,dict)}
    target=max(10,min(200,int(values.get('TargetKilling',50))))
    duration=max(300,min(1800,int(values.get('InProgressTime',600))))
    if gs.has_property('TargetKilling'):gs.set_property('TargetKilling',target)
    if gs.has_property('InProgressTime'):gs.set_property('InProgressTime',duration)
    if gs.has_property('FlowTotalTime'):gs.set_property('FlowTotalTime',duration)
    for comp in mode.get_actor_components():
        if 'InProgress' in comp.get_name() and comp.has_property('TotalTime'):
            comp.set_property('TotalTime',duration)
    log('V22.4 custom room rules target=%s duration=%s'%(target,duration))


def apply_local_weapon_skins():
    import gg
    from unreal_engine.structs import WeaponSkinListItem
    state=gg.game.uobject.get_player_controller().get_property('PlayerState')
    if state is None:return
    attempt('seed live native equipment',seed_native_equipment,state)
    skins=[WeaponSkinListItem(ItemID=int(weapon),CurrentWeaponSkinList=[int(skin)]+local_spare_skins(weapon,skin))
           for weapon,skin in equipped_weapon_pairs().items()]
    for comp in state.get_actor_components():
        if comp.has_property('WeaponSkinList'):
            comp.set_property('WeaponSkinList',skins)
            comp.OnRep_WeaponSkinList()
            log('V8 native equipped skin entries='+str(len(comp.get_property('WeaponSkinList'))))
    apply_current_weapon_skin()


def _collect_local_inventories(pawn,state,manager):
    items=[]
    current=manager.get_property('CurrentInventory')
    if current is not None:items.append(current)
    for comp in state.get_actor_components():
        if comp.has_property('CacheInventories'):
            for item in comp.get_property('CacheInventories') or ():
                if item is not None and item not in items:
                    if 'GetCharacterOwner' in item.functions() and item.GetCharacterOwner()!=pawn:continue
                    items.append(item)
    return items


def apply_current_weapon_skin():
    import gg
    if not gg.configData.get_is_in_gameplay():return
    pc=gg.game.uobject.get_player_controller();pawn=pc.get_property('Pawn')
    if pawn is None:return
    if 'IsInPool' in pawn.functions() and pawn.IsInPool():return
    if pawn.has_property('bIsDead') and pawn.get_property('bIsDead'):return
    state=pc.get_property('PlayerState')
    if state is None or (state.has_property('bIsConnected') and not state.get_property('bIsConnected')):return
    manager=next((comp for comp in pawn.get_actor_components() if comp.has_property('CurrentInventory')),None)
    if manager is None:return
    # V3.5 Bug #2 guard: never replay inventory/skin replication while a skill item is equipped.
    cur_inv=manager.get_property('CurrentInventory')
    if cur_inv is not None and not _v35_is_weapon_inventory(cur_inv):return
    for item in _collect_local_inventories(pawn,state,manager):
        if item is not None and 'SetSkinInfo' in item.functions():apply_inventory_skin(item,pawn,state,manager)


def apply_inventory_skin(item,pawn,state,manager):
    import gg
    from tables import WeaponSkin_Table,Treasure_Table,GameplayMode_Table
    if 'GetCharacterOwner' in item.functions() and item.GetCharacterOwner()!=pawn:return
    weapon=int(item.GetInvID());profile=load_profile()
    skin=equipped_weapon_pairs().get(weapon)
    source=Treasure_Table if weapon==207000001 and wants_hero_melee() else WeaponSkin_Table
    if not skin or source.get_var(skin,'Weapons_ID')!=weapon:return
    pendant=int(profile.get('equipped_pendants',{}).get(str(weapon),0) or 0)
    info=item.GetSkinInfo()
    current=int(info.get_field('SkinID'))
    is_training=GameplayMode_Table.get_var(gg.trainModeData.current_game_play_mode_id,'GameplayModePath')=='TN'
    # A picked-up skin, original spare-skin choice, and live Training skin switch
    # own their SkinInfo. Replacing the inventory drops another gun and loses provenance.
    valid_current=(current!=0 and (WeaponSkin_Table.get_var(current,'Weapons_ID')==weapon
                                   or (weapon==207000001 and Treasure_Table.get_var(current,'Weapons_ID')==weapon)))
    if valid_current and (weapon!=207000001 or is_training or current in local_spare_skins(weapon,skin)):
        skin=current;pendant=int(info.get_field('PendantID'))
    fk_state=desired_final_kill_state(skin)
    key=('weapon',pawn.get_world().get_name(),item.get_name(),item.get_property('SpawnCount'),skin,pendant,fk_state)
    _prune_skin_refresh_state()
    now=time.time();refresh=_skin_refresh_state.setdefault(key,{'born':now,'passes':0,'last':0})
    changed=(info.get_field('SkinID')!=skin or info.get_field('PendantID')!=pendant
             or int(info.get_field('FinalKillState'))!=fk_state)
    expected=_preloaded_skin_classes.get(skin)
    asset=next((c for c in item.get_actor_components() if c.has_property('CacheSkinClass')),None)
    if not changed:
        if refresh['passes']>=1 and expected is not None and asset is not None and asset.get_property('CacheSkinClass')==expected:
            return
        if refresh['passes']>=2 or now-refresh['last']<1.5:
            preload_native_weapon_skin(skin)
            attempt('native skin lifecycle',initialize_native_inventory_skin,item,state,manager,skin)
            return
    preload_native_weapon_skin(skin)
    info=info.clone()
    info.set_field('SkinID',skin);info.set_field('PendantID',pendant);info.set_field('FinalKillState',fk_state)
    item.SetSkinInfo(info);item.OnRepSkinInfo()
    if 'OnInventorySkinInfoChanged' in manager.functions():manager.OnInventorySkinInfoChanged(item)
    # Replay OnRep_ServerPoolState before LoadSkinAsset so CacheSkinClass does not
    # suppress native pool asset/audio/FX rebuild on the first pooled inventory.
    attempt('native skin lifecycle',initialize_native_inventory_skin,item,state,manager,skin)
    expected=_preloaded_skin_classes.get(skin)
    asset=next((c for c in item.get_actor_components() if c.has_property('CacheSkinClass')),None)
    if expected is None or asset is None or asset.get_property('CacheSkinClass')!=expected:
        for comp in item.get_actor_components():
            if 'LoadSkinAsset' in comp.functions():comp.LoadSkinAsset(True)
    refresh['passes']+=1;refresh['last']=now
    log('V20 active inventory skin actor=%s weapon=%s skin=%s pendant=%s fk=%s'%(item.get_name(),weapon,skin,pendant,fk_state))


def initialize_native_inventory_skin(item,state,manager,skin_id):
    """Replay native standalone inventory initialization with its real SkinInfo."""
    expected=_preloaded_skin_classes.get(skin_id)
    asset=next((c for c in item.get_actor_components() if c.has_property('CacheSkinClass')),None)
    if expected is None or asset is None or asset.get_property('CacheSkinClass')==expected:return
    key=('native_assets',item.get_world().get_name(),item.get_name(),item.get_property('SpawnCount'),skin_id)
    if key in _skin_refresh_state or not item.has_property('ServerPoolState'):return
    # Standalone misses this replicated payload; SkinID alone keeps the base
    # animation/audio/FX cache on the first pooled inventory.
    param=item.get_property('ServerPoolState').clone()
    info=param.get_field('ItemInfo').clone()
    info.set_field('ItemID',int(item.GetInvID()));info.set_field('SkinInfo',item.GetSkinInfo().clone())
    # CachedItems may belong to the previous round or a different copy of the
    # same weapon. The actor owns current ammunition and pickup/buy provenance.
    for field in ('ItemInnerData','Count','MaxCount','RoundTempCount'):
        if item.has_property(field):info.set_field(field,item.get_property(field))
    clip=int(item.GetClipAmmoCount()) if 'GetClipAmmoCount' in item.functions() else None
    reserve=int(item.GetSpareAmmoCount()) if 'GetSpareAmmoCount' in item.functions() else None
    if clip is not None:info.set_field('ClipAmmoCount',clip)
    if reserve is not None:info.set_field('SpareAmmoCount',reserve)
    if item.has_property('ArmorDurability'):info.set_field('ArmorDurability',item.get_property('ArmorDurability'))
    param.set_field('ItemInfo',info);param.set_field('bInitFromPool',True);param.set_field('bInPool',False)
    item.set_property('ServerPoolState',param);item.OnRep_ServerPoolState()
    key=('native_assets',item.get_world().get_name(),item.get_name(),item.get_property('SpawnCount'),skin_id)
    _skin_refresh_state[key]={'initialized':True}
    manager.OnInventorySkinInfoChanged(item)
    if manager.get_property('CurrentInventory')==item and _v35_is_weapon_inventory(item):
        old=manager.get_property('ServerInventorySwitchInfo').clone()
        old.set_field('RepInventory',None);old.set_field('CheckRepInvSkinID',0)
        manager.OnRepCurrentInventory(old)
    # Native attachment can refill the magazine from reserve while replaying
    # initialization. Skin repair must not spend or refill any ammunition.
    if clip is not None and 'SetClipAmmoCount' in item.functions():item.SetClipAmmoCount(clip)
    if reserve is not None and 'SetSpareAmmoCount' in item.functions():item.SetSpareAmmoCount(reserve)
    log('V14 native inventory lifecycle actor=%s skin=%s class=%s'%(item.get_name(),skin_id,asset.get_property('CacheSkinClass')))


def native_local_equipment_ready():
    import gg
    pc=gg.game.uobject.get_player_controller();pawn=pc.get_property('Pawn');state=pc.get_property('PlayerState')
    if pawn is None or state is None:return False
    manager=next((c for c in pawn.get_actor_components() if c.has_property('CurrentInventory')),None)
    if manager is None:return False
    items=_collect_local_inventories(pawn,state,manager)
    if not items:return False
    for item in items:
        if item is None:return False
        skin=equipped_weapon_pairs().get(int(item.GetInvID()))
        if not skin:continue
        info=item.GetSkinInfo()
        if info.get_field('SkinID')!=skin:return False
        if int(info.get_field('FinalKillState'))!=desired_final_kill_state(skin):return False
        expected=_preloaded_skin_classes.get(skin)
        asset=next((c for c in item.get_actor_components() if c.has_property('CacheSkinClass')),None)
        if expected is not None and (asset is None or asset.get_property('CacheSkinClass')!=expected):return False
    return True


def preload_native_weapon_skin(skin_id):
    """Resolve the mounted in-game class beside the weapon's shipped base class."""
    if skin_id in _preloaded_skin_classes:return
    from tables import WeaponSkin_Table,Weapons_Table
    from unreal_engine.classes import Object
    manifest=import_local_module('zuzong_skin_assets')
    verified=getattr(manifest,'CLASS_PATHS',{}).get(skin_id)
    if verified and ue.is_package_exist(verified.split('.')[0]):
        cls=ue.load_object(Object,verified)
        if cls:
            _preloaded_skin_classes[skin_id]=cls;retain_match_class(cls)
            log('V12 preloaded verified skin class '+str(skin_id)+' '+verified)
            return
    weapon=WeaponSkin_Table.get_var(skin_id,'Weapons_ID')
    system=WeaponSkin_Table.get_var(skin_id,'System_Bluprint_Path') or ''
    base=Weapons_Table.get_var(weapon,'Weapon_Blueprint02_Path') or ''
    if skin_id==Weapons_Table.get_var(weapon,'DefaultSkin_ID') and base:
        cls=ue.load_object(Object,base)
        if cls:
            _preloaded_skin_classes[skin_id]=cls;retain_match_class(cls)
        return
    name=system.rsplit('/',1)[-1].split('.')[0].replace('BP_System_','BP_InGame_',1)
    package=base.rsplit('/',1)[0]+'/'+name
    if not name.startswith('BP_InGame_') or not ue.is_package_exist(package):return
    _preloaded_skin_classes[skin_id]=ue.load_object(Object,package+'.'+name+'_C')
    retain_match_class(_preloaded_skin_classes[skin_id])
    log('V9 preloaded mounted in-game weapon skin '+str(skin_id))


def apply_local_hero_skin():
    import gg
    from tables import Heros_Table
    from tables import GameplayMode_Table
    if GameplayMode_Table.get_var(gg.trainModeData.current_game_play_mode_id,'GameplayModePath') not in COMBAT_ALIASES or not gg.configData.get_is_in_gameplay():return
    pawn=gg.game.uobject.get_player_controller().get_property('Pawn')
    if pawn is None or not pawn.has_property('HeroSkinID') or 'BP_HandledleCharacterSkin' not in pawn.functions():return
    if pawn.IsInPool():return
    profile=load_profile();hero=profile['selected_hero']
    if pawn.get_property('HeroID')!=hero:return
    skin=profile.get('hero_skins',{}).get(str(hero)) or Heros_Table.get_var(hero,'DefaultSkin_ID')
    gs=pawn.get_world().get_property('GameState')
    pool=gs.get_property('GSCharacterPoolStates') if gs and gs.has_property('GSCharacterPoolStates') else []
    token=next((int(e.get_field('Token')) for e in pool if e.get_field('Character')==pawn),0)
    # V3.7 Bugfix (Hand Stay Glowing After Respawn): NEVER run BP_HandledleCharacterSkin() while
    # spawn invincibility (Buff.Invincible / MI_EACP_1P_Invincible) is active — doing so corrupts
    # GC_Invicible_ARRevivel's cached 1P hand material so hands stay permanently glowing!
    if _v37_pawn_has_invincible_state(pawn):
        return
    key=('hero',pawn.get_world().get_name(),pawn.get_name(),skin,token)
    _prune_skin_refresh_state()
    now=time.time();refresh=_skin_refresh_state.setdefault(key,{'born':now,'passes':0,'last':0})
    cur_skin=pawn.get_property('HeroSkinID')
    if cur_skin==skin and (refresh['passes']>=1 or now-refresh['last']<1.5):return
    pawn.set_property('HeroSkinID',skin)
    pawn.BP_HandledleCharacterSkin()
    refresh['passes']+=1;refresh['last']=now
    # Re-apply Left-Handed setting cleanly if active so skin mesh rebuild never flips weapon back to right hand
    try:
        if int(gg.configData.get_setting_by_key(155) or 0)==1:
            _v37_apply_gameplay_settings('post_hero_skin')
    except Exception:pass
    log('V3.7 active character skin '+str(skin))


def trace_local_match():
    global _last_match_trace
    import gg
    from tables import GameplayMode_Table
    if GameplayMode_Table.get_var(gg.trainModeData.current_game_play_mode_id,'GameplayModePath') not in COMBAT_ALIASES:return
    if _boot_target!='match':return
    world=gg.game.uobject.get_world()
    if world.get_name() in ('Launch','Default','L_Frontend_Main'):return
    pc=gg.game.uobject.get_player_controller()
    ps=pc.get_property('PlayerState')
    gs=world.get_property('GameState')
    if ps is None or gs is None or not ps.has_property('MainCharacter'):return
    pawn=pc.get_property('Pawn');main=ps.get_property('MainCharacter')
    row={'pid':os.getpid(),'world':world.get_name(),'pawn':pawn.get_name() if pawn else None,
         'main':main.get_name() if main else None,'hero':ps.get_property('HeroID'),
         'pawn_skin':main.get_property('HeroSkinID') if main else None,
         'skin':ps.get_property('HeroSkinID'),'connected':ps.get_property('bIsConnected'),
         'result':gs.get_property('GameResult').as_dict(),'flow':str(gs.get_property('GameFlowState'))}
    for entry in gs.get_property('GSCharacterPoolStates'):
        if entry.get_field('Character')==main:
            row.update(token=entry.get_field('Token'),dead=entry.get_field('bIsDead'),
                       pooled=entry.get_field('ServerInPool'),resurrecting=entry.get_field('bIsResurrecting'))
            break
    key=json.dumps(row,sort_keys=True)
    if key!=_last_match_trace:
        _last_match_trace=key;row['time']=time.time()
        tpath=os.path.join(directory(),'zuzong_match_trace_v8.jsonl')
        try:
            if os.path.isfile(tpath) and os.path.getsize(tpath)>262144:
                with open(tpath,'rb') as src_t:
                    src_t.seek(-65536,os.SEEK_END)
                    tail=src_t.read()
                nl=tail.find(b'\n')
                if nl!=-1:tail=tail[nl+1:]
                with open(tpath+'.trim','wb') as tmp_t:tmp_t.write(tail)
                os.replace(tpath+'.trim',tpath)
        except Exception:pass
        with open(tpath,'a',encoding='utf8') as out:
            out.write(json.dumps(row)+'\n')


def open_local_hero_choice(mode_id,map_id):
    import gg
    from ue_ui.ui_system.casual.CasualStandaloneHero import Canvas
    from System.CasualMatchData import CasualMatchText
    from tables import MapEntry_Table
    if not MapEntry_Table.get_data(map_id) or MapEntry_Table.get_var(map_id,'GameplayModeID')!=mode_id:
        raise ValueError('Mode/map mismatch before hero selection')
    profile=load_profile()
    # WBP_StandaloneHeroChoose.SetText takes FString, not a localized FText tuple.
    import zuzong_vi as _zv
    CasualMatchText.Ok=_zv.t('Xác nhận','Confirm')
    CasualMatchText.In_Choosing=_zv.t('Chọn tướng','Select Hero')
    CasualMatchText.Other=_zv.t('Đang chọn','Selecting')
    for name in ('on_create','on_open'):
        original_name='_zuzong_native_'+name
        if not hasattr(Canvas,original_name):setattr(Canvas,original_name,getattr(Canvas,name))
        def guarded(view,*args,_original=getattr(Canvas,original_name),_name=name,**kwargs):
            try:return _original(view,*args,**kwargs)
            except Exception:
                log('V8 hero choice '+_name+' '+traceback.format_exc())
                raise
        setattr(Canvas,name,guarded)
    def init_mode(view):
        view.game_mode_id=mode_id;view.map_id=map_id
        view.default_select_hero_id=profile.get('selected_hero',20000006)
        view.time_remain=60
    def confirm(view):
        hero=view.previous_select_hero_id
        if hero not in profile.get('owned_heroes',[]):
            gg.ui.show_tips('Hãy chọn một tướng trước khi bắt đầu.');return
        view.remove_timer()
        profile['selected_hero']=hero;save_profile()
        gg.resultData.set_settle_hero_id(hero)
        gg.configData.config_helper.set_train_heroid(hero)
        start_mode(mode_id,map_id)
    Canvas.init_game_mode=init_mode
    Canvas.confirm=confirm
    from ue_ui.ui_system.hero.New.LobbySceneController import LobbySceneController
    LobbySceneController().enter_self_create_matchroom()
    gg.ui.close_all_ui()
    gg.ui.open_stack_ui('casual.CasualStandaloneHero',False)
    log('V8 hero choice opened '+str(gg.ui.get_top_canvas_name()))

def install_modes():
    import gg
    from ue_ui.ui_system import UISystem
    from ue_ui.ui_system.Train.TrainMainUI import Canvas as TrainCanvas
    from ue_ui.ui_system.casual.MatchMode.MatchMode import Canvas as ModeCanvas
    from tables import GameplayMode_Table
    from ue_ui.ui_system.casual.MatchMode.MatchItem import Item as MatchItem
    if not hasattr(MatchItem,'_zuzong_native_weekly'):
        MatchItem._zuzong_native_weekly=MatchItem.on_set_weekly
    def weekly(item):
        if hasattr(item.uobject,'TxtWeekly'):return MatchItem._zuzong_native_weekly(item)
    MatchItem.on_set_weekly=weekly
    GameplayMode_Table.get_data(1027)['GameplayModeLocalName']=__import__('zuzong_vi').t('Đấu đội tân thủ (thử)','Rookie TDM (Trial)')
    GameplayMode_Table.get_data(1031)['GameplayModeLocalName']=__import__('zuzong_vi').t('Đấu đội bot','Bot TDM')
    def open_modes(gameplay_id=None,pre_sys_hide=False,is_quit=False):
        # The stock preflight asks the retired server manifest about equipped items.
        gg.ui.open_stack_ui('casual.MatchMode.MatchMode',pre_sys_hide,gameplay_id)
    UISystem.open_mode_view=open_modes
    def open_tutorial(game_play_mode_id=None):
        import zuzong_features
        if zuzong_features.is_local_solo_party():zuzong_features.leave_local_party()
        gg.ui.open_stack_ui('Train.TrainMainUI',False,game_play_mode_id)
    UISystem.open_game_tutorial=open_tutorial
    if not hasattr(ModeCanvas,'_zuzong_native_mode_buttons'):
        ModeCanvas._zuzong_native_mode_buttons=ModeCanvas.show_mode_btn
    def mode_buttons(view):
        ModeCanvas._zuzong_native_mode_buttons(view)
        import zuzong_features
        if zuzong_features.is_local_solo_party():
            from Utility import Utility
            Utility.set_widge_visibility(view.uobject.HorizontalBox_Btn,True)
    ModeCanvas.show_mode_btn=mode_buttons
    UISystem.open_training=lambda *a,**k:request_supported_mode(1007,100071007)
    if not hasattr(TrainCanvas,'_zuzong_original_modes'):
        TrainCanvas._zuzong_original_modes=TrainCanvas.create_mode_list
    if not hasattr(TrainCanvas,'_zuzong_original_map_checked'):
        def native_map_checked(view,map_id):
            from tables import MapEntry_Table
            view.current_checked_map_id=map_id
            view.main_download_proxy.set_item_id(MapEntry_Table.get_var(map_id,'SceneID'))
            view.init_info()
        TrainCanvas._zuzong_original_map_checked=native_map_checked
    if not hasattr(TrainCanvas,'_zuzong_original_close'):
        def native_close(view):
            from System.SubPackageDownLoadMgr import SubPackageDownLoadMgr,InterfacePriorityType
            view.close();SubPackageDownLoadMgr().leave_priority_download(InterfacePriorityType.Map)
        TrainCanvas._zuzong_original_close=native_close
    def create_modes(view):
        TrainCanvas._zuzong_original_modes(view)
        view.mode_data_dict=dict(view.mode_data_dict)
        view.mode_data_dict[1031]=dict(view.mode_data_dict[1031],isTrain=1,
                                      GameplayModeLocalName=__import__('zuzong_vi').t('Đấu đội bot','Bot TDM'))
        if 1031 not in view._train_modedata_dic:
            item=ue.new_object(view.obj);item.Key=1031
            view.list_view_mode.AddItem(item)
            view._train_modedata_dic[1031]=[{'map_id':map_id,'sort_id':index} for index,(_,map_id) in enumerate(pair for pair in LOCAL_MODES if pair[0]==1031)]
    TrainCanvas.create_mode_list=create_modes
    def map_checked(view,map_id):
        TrainCanvas._zuzong_original_map_checked(view,map_id)
        pair=(view.current_checked_mode_id,map_id)
        if pair in LOCAL_MODES:
            profile=load_profile();profile.update(selected_mode=pair[0],selected_map=pair[1]);save_profile()
    TrainCanvas.on_map_list_checked=map_checked
    def close(view):
        TrainCanvas._zuzong_original_close(view)
        lobby=gg.ui.get_canvas('Labby.Labby')
        if lobby is not None:lobby_open(lobby)
    TrainCanvas.on_click_btn_close=close
    def choose(view):
        pair=(view.current_checked_mode_id,view.current_checked_map_id)
        if pair not in LOCAL_MODES:
            gg.ui.show_tips('Bản đồ này chưa được kiểm tra cục bộ. Chọn Sân tập, Luyện đặt bom hoặc Đấu đội tân thủ.');return
        profile=load_profile();profile.update(selected_mode=pair[0],selected_map=pair[1]);save_profile()
        log('local mode selected '+str(pair))
        request_supported_mode(*pair)
    TrainCanvas.on_click_btn_confirm=choose
    ModeCanvas.on_confirm_click=lambda view:__import__('zuzong_features').select_local_catalog(view)
    log('original mode catalog and persistent local selection restored')

def show_local_loading():
    """Use original art, but finish local loading without a DS close message."""
    import gg
    from tables import RoomMode_Table
    from tables import GameplayMode_Table
    mode=gg.trainModeData.current_game_play_mode_id
    combat=GameplayMode_Table.get_var(mode,'GameplayModePath') in COMBAT_ALIASES and _boot_target=='match'
    row=RoomMode_Table.get_data(3 if combat else 4 if _boot_target=='lobby' else 6)
    path=row['BP_Path']
    if combat:
        from universal.game_define import RoomMode
        _prof_rm=load_profile()
        _is_rk=(not _prof_rm.get('local_match_custom',False)) and (_prof_rm.get('selected_front_mode')==10006 or getattr(gg.casualMatchData,'team_type',0)==RoomMode.Rank)
        gg.configData.room_mode=RoomMode.Rank if _is_rk else RoomMode.Casual
        __import__('zuzong_features').prepare_local_match_data(mode,gg.trainModeData.current_map_id)
        if (GameplayMode_Table.get_var(mode,'ModePlayerNum') or 10)>10:
            path='/Game/Blueprints/FrontEnd/Loading/Loading_8v8.Loading_8v8_C'
    # Loading UMG continues drawing while the previous world is collected.
    # Keep its original generated class alive for the application session.
    from unreal_engine.classes import Object
    loading_class=ue.load_object(Object,path)
    if loading_class and not loading_class.is_rooted():
        loading_class.add_to_root();_loading_ui_classes.append(loading_class)
    gg.configData.config_helper.set_loading_bp_name(path,True,combat)


def stage_native_transition(target,pair=None):
    """Unload through the empty return map; never re-enter the startup world."""
    global _restarting,_native_transition,_pending_mode,_frontend_loading,_lobby_requested,_travel_target
    import gg
    if _restarting:return False
    reset_match_runtime_state('stage_transition:'+str(target))
    _restarting=True;_native_transition=target;_pending_mode=pair
    _travel_target=target
    set_destination(target)
    _frontend_loading=True;_lobby_requested=False
    save_profile();stop_launch_movie()
    if pair:
        gg.trainModeData.current_game_play_mode_id=pair[0]
        gg.trainModeData.current_map_id=pair[1]
        gg.configData.game_play_mode=pair[0]
    attempt('show original local loading image',show_local_loading)
    gg.ui.close_all_ui()
    gg.ui.clear_proload_ui()
    from System.SystemSceneManager import SystemSceneManager
    attempt('clear frontend before native travel',SystemSceneManager().clear_scene)
    started=time.time();launch_seen=[None]
    log('V6 same-process world handoff target=%s pair=%s pid=%s'%(target,pair,os.getpid()))
    def wait_launch(delta):
        global _restarting,_native_transition,_pending_mode,_frontend_loading
        if time.time()-started>45:
            _restarting=False;_native_transition=None;_pending_mode=None;_frontend_loading=False
            gg.ui.show_tips('Chuyển cảnh quá lâu. Chưa thể mở chế độ này.')
            log('V6 world handoff timeout');return False
        if gg.game.uobject.get_world().get_name()!='Default':return True
        stop_launch_movie()
        if launch_seen[0] is None:
            launch_seen[0]=time.time()
            attempt('NX v104 neutral map streaming CVars',_v36_apply_scalability_cvars,_v36_collect_graphics_dict(),target=='match')
            attempt('NX v104 neutral map UE4 GC',_exec_ue_console_cmd,'obj gc')
            attempt('NX v104 neutral map python GC',gc.collect)
            return True
        if time.time()-launch_seen[0]<1.1:return True
        gg.ui=gg.front_end_ui
        gg.ui.close_all_ui()
        _restarting=False;_native_transition=None;_pending_mode=None;_frontend_loading=False
        attempt('NX v104 neutral map final UE4 GC',_exec_ue_console_cmd,'obj gc')
        attempt('V3.1 neutral map gc',gc.collect)
        log('V8 neutral return map ready pid='+str(os.getpid()))
        if target=='lobby':enter_lobby()
        else:start_mode(*pair)
        return False
    def unload(delta):
        gg.game.uobject.open_level('/Game/Maps/Default','Game=/Script/Engine.GameMode')
        schedule_ticker(wait_launch,0.25)
        return False
    schedule_ticker(unload,0.25)
    return True

def start_mode(mode_id=1027,map_id=200011027,*args,**kwargs):
    global _restarting,_travel_target
    import gg
    from tables import GameplayMode_Table,MapEntry_Table,CommonParam_Table,Heros_Table
    from universal.game_define import RoomMode
    from zuzong_offline import publish_loadout
    _resolved=_v39_resolve_map_pair(mode_id,map_id)
    if _resolved!=(mode_id,map_id):
        log('V3.13 Civic City legacy map redirected %s -> %s'%(map_id,_resolved[1]))
        mode_id,map_id=_resolved
    row=MapEntry_Table.get_data(map_id)
    if not row or row.get('GameplayModeID')!=mode_id:raise ValueError('Mode/map mismatch')
    if gg.game.uobject.get_world().get_name() not in ('Launch','Default'):
        stage_native_transition('match',(mode_id,map_id))
        return
    _travel_target='match'
    reset_match_runtime_state('start_mode:'+str(mode_id))
    gm=GameplayMode_Table.get_var(mode_id,'GameplayModePath')
    train=gg.trainModeData
    train.current_game_play_mode_id=mode_id;train.current_map_id=map_id;train.current_game_name=gm
    train.is_standalone=1;train.sepecial_game_mode_id=mode_id
    train.temp_game_play_mode_id=mode_id;train.temp_map_id=map_id
    _prof_rm=load_profile()
    _is_rk=(gm in COMBAT_ALIASES) and (not _prof_rm.get('local_match_custom',False)) and (_prof_rm.get('selected_front_mode')==10006 or getattr(gg.casualMatchData,'team_type',0)==RoomMode.Rank)
    gg.configData.room_mode=(RoomMode.Rank if _is_rk else RoomMode.Casual) if gm in COMBAT_ALIASES else RoomMode.Train
    gg.configData.game_play_mode=mode_id
    gg.configData.set_is_in_gameplay(True)
    if gm in COMBAT_ALIASES:
        __import__('zuzong_features').prepare_local_match_data(mode_id,map_id)
    publish_loadout()
    attempt('original hero melee data for native match',train.send_train_hero_item_data_to_battle)
    attempt('original equipped spray disk for native match',train.send_equip_disk_list_to_battle)
    attempt('equipped weapon data for native match',gg.configData.config_helper.get_weapon_info_to_battle)
    if load_profile().get('graphics_material_sync'):
        quality=ue.IConsoleManager.get_int('r.MaterialQualityLevel')
        ue.set_console_variable('r.PSOMaterialQualityLevel',quality)
        log('V5 match PSO/material quality synchronized '+str(quality))
    hero_id=load_profile().get('selected_hero') or CommonParam_Table.get_var('SinglePlayerNoviceBureauHero','Common_Num') or 20000006
    gg.configData.config_helper.set_train_heroid(hero_id)
    gg.resultData.set_settle_hero_id(hero_id)
    if gm in COMBAT_ALIASES or gm=='TN':
        # NX v107: Do NOT preload & add_to_root() all ~20 equipped weapon skins upfront
        # (burns ~200-350 MB of un-collectable Switch RAM!). Preload only starting melee
        # here; guns load on-demand in apply_local_weapon_skin() when equipped/bought.
        _melee_skin=equipped_weapon_pairs().get(207000001)
        if _melee_skin:
            attempt('preload equipped melee class',preload_native_weapon_skin,_melee_skin)
    from zuzong_catalog import CATALOG
    hero_info={r['hero_id']:{'skin_id':load_profile().get('hero_skins',{}).get(str(r['hero_id'])) or Heros_Table.get_var(r['hero_id'],'DefaultSkin_ID'),'weapon_skin_id':load_profile().get('hero_melee',{}).get(str(r['hero_id']),0)} for r in CATALOG['hero_skin_lst']}
    gg.configData.config_helper.uobject.get_hero_info_to_battle({'json_string':json.dumps(hero_info)})
    if gm in COMBAT_ALIASES:
        from unreal_engine.classes import Object
        hero_class=ue.load_object(Object,'/Game/Blueprints/Character/BP_Hero%02d.BP_Hero%02d_C'%(hero_id%100,hero_id%100))
        paths={'BM':'BP_GameMode_BM','IM':'BP_GameMode_IM','Storm':'BP_GameMode_Storm',
            'DF':'GameMode_DF/BP_GameMode_DF','AR':'BP_GameMode_AR',
            'TDM':'GameMode_TDM/BP_GameMode_TDM','TDMknife':'GameMode_TDM/BP_GameMode_TDM_Knife',
            'TDMpistol':'GameMode_TDM/BP_GameMode_TDM_Pistol','TDMsniper':'GameMode_TDM/BP_GameMode_TDM_Sniper',
            'TDMskill':'GameMode_TDM/BP_GameMode_TDM_Skill','TDMmoney':'GameMode_TDM/BP_GameMode_TDM_Money',
            'DFknife':'GameMode_DF/BP_GameMode_DF_Knife','DFpistol':'GameMode_DF/BP_GameMode_DF_Pistol',
            'DFsniper':'GameMode_DF/BP_GameMode_DF_Sniper','HW':'BP_GameMode_Halloween',
            'Xmas':'BP_GameMode_Xmas','HWpumpkin':'BP_GameMode_HWPumpkin'}
        relative=paths[gm];asset=relative.rsplit('/',1)[-1]
        game_class=ue.load_object(Object,'/Game/Blueprints/Game/GameMode/'+relative+'.'+asset+'_C')
        retain_match_class(game_class);retain_match_class(hero_class)
        defaults=game_class.get_cdo()
        defaults.set_property('DefaultPawnClass',hero_class)
        player_class=defaults.get_property('PlayerStateClass')
        defaults=player_class.get_cdo()
        defaults.set_property('HeroID',hero_id)
        defaults.set_property('HeroSkinID',hero_info[hero_id]['skin_id'])
        defaults.set_property('bHeirloomFirst',bool(load_profile().get('hero_melee_priority',1)))
        attempt('native local player identity',gg.configData.config_helper.load_self_player_info)
        train.used_map_id=map_id
        attempt('native local room identity',gg.configData.config_helper.load_room_data)
        log('V9 seeded initial player alias=%s hero=%s skin=%s'%(gm,hero_id,hero_info[hero_id]['skin_id']))
    if gm in COMBAT_ALIASES:
        try:
            _p_lm=load_profile()
            _fm=_p_lm.get('selected_front_mode')
            if _fm is not None:
                _p_lm.setdefault('last_played_maps',{})[str(_fm)]=int(map_id)
                save_profile()
        except Exception:pass
    attempt('V3.7 pre-travel apply settings',_v37_apply_gameplay_settings,'pre_travel')
    scene=train.get_scene_main_path(map_id)
    extra_levels=order_extra_levels_global_first(train.get_extra_level_path(map_id))
    options='Game='+gm+'?ExtraLevel='+extra_levels
    _lan=globals().get('_v313_lan_state',{})
    if _lan.get('role')=='host':options='listen?Port='+str(_lan['port'])+'?'+options
    elif _lan.get('role')=='join':scene=_lan['host']+':'+str(_lan['port']);options=''

    stop_launch_movie()
    set_destination('match')
    gg.ui.close_all_ui()
    attempt('pre-travel UE4 GC',_exec_ue_console_cmd,'obj gc')
    attempt('pre-travel python GC',gc.collect)
    # Leave UMG delegates and media teardown before initiating native travel.
    def travel(delta):
        attempt('NX v102 pre-travel match streaming CVars',_v36_apply_scalability_cvars,_v36_collect_graphics_dict(),True)
        attempt('travel UE4 GC',_exec_ue_console_cmd,'obj gc')
        attempt('travel python GC',gc.collect)
        log('start native local match '+scene+' '+options)
        gg.game.uobject.open_level(scene,options)
        return False
    schedule_ticker(travel,0.25)

RES_SCALE_PERCENTAGES=(60.0,70.0,80.0,90.0,100.0)
RES_1440P_INDEX=4
RES_1440P_MCSF=2.0

def _viewport_height_px():
    try:
        if hasattr(ue,'get_viewport_size'):
            sz=ue.get_viewport_size()
            if sz and len(sz)>=2 and float(sz[1])>0:return float(sz[1])
    except Exception:pass
    try:
        import gg
        pc=gg.game.uobject.get_player_controller()
        if pc is not None and 'GetViewportSize' in pc.functions():
            sz=pc.GetViewportSize()
            if isinstance(sz,(tuple,list)) and len(sz)>=2 and float(sz[1])>0:return float(sz[1])
    except Exception:pass
    return 1080.0

RES_TARGET_HEIGHTS=(640.0,720.0,860.0,1080.0,1440.0)

def compute_resolution_cvars(res_choice,scale_choice,viewport_h=1080.0):
    """V3.6: Compute MCSF AND viewport-aware ScreenPercentage so 640P/720P/860P genuinely reduce GPU pixel load on 1080p+ weak phones."""
    sc_idx=int(scale_choice) if scale_choice is not None and 0<=int(scale_choice)<len(RES_SCALE_PERCENTAGES) else 4
    base_pct=RES_SCALE_PERCENTAGES[sc_idx]
    rc=max(0,min(RES_1440P_INDEX,int(res_choice) if res_choice is not None else 3))
    vp=float(viewport_h or 1080.0)
    if rc==RES_1440P_INDEX:
        return {'mode':'1440P','mcsf':RES_1440P_MCSF,'screen_percentage':base_pct,'base_scale_pct':base_pct,'target_h':1440.0,'supersampled':False}
    mcsf_map={0:round(640.0/720.0,4),1:1.0,2:round(860.0/720.0,4),3:1.5}
    target_h=RES_TARGET_HEIGHTS[rc]
    # On Android GLES 3.1 an already-created 1080p EGL surface does not shrink live when MCSF drops;
    # scale ScreenPercentage proportionally when viewport height exceeds requested target height.
    if vp>target_h*1.05:
        eff_sp=round(max(40.0,min(100.0,(target_h/vp)*base_pct)),2)
    else:
        eff_sp=round(max(40.0,min(100.0,base_pct)),2)
    return {'mode':('640P','720P','860P','1080P')[rc],'mcsf':mcsf_map.get(rc,1.5),'screen_percentage':eff_sp,'base_scale_pct':base_pct,'target_h':target_h,'supersampled':False}

def _v36_collect_graphics_dict():
    import gg
    from tables import Setting_Options_Table
    out={}
    for row in Setting_Options_Table.get_all().values():
        if not isinstance(row,dict):continue
        k=row.get('Key')
        if k is not None and row.get('Option_Type') in (9,20):
            try:
                v=gg.configData.get_setting_by_key(k)
                if v is not None:out[int(k)]=int(v)
            except Exception:pass
    return out

_v36_cvar_cache={'world':None,'in_match':None,'vals':{}}

def _v36_apply_scalability_cvars(complete,force_match=None):
    """Explicitly enforce UE4 mobile scalability CVars so lowering Graphics Quality works immediately on weak Android GPUs."""
    try:
        import gg
        wname=gg.game.uobject.get_world().get_name()
    except Exception:
        wname=None
    if force_match is not None:
        in_match=bool(force_match)
    else:
        in_match=bool(wname and wname not in ('Launch','Default','L_Frontend_Main'))
    if wname!=_v36_cvar_cache['world'] or in_match!=_v36_cvar_cache['in_match']:
        _v36_cvar_cache['world']=wname
        _v36_cvar_cache['in_match']=in_match
        _v36_cvar_cache['vals'].clear()
    q=max(0,min(4,int(complete.get(167,2) if complete.get(167) is not None else 2)))
    sg_lvl=(0,0,1,2,3)[q]
    mat_q=(0,0,2,1,1)[q]  # UE4 mobile MaterialQualityLevel: 0=Low, 2=Medium, 1=High
    fx_raw=complete.get(137)
    fx_lvl=max(0,min(3,int(fx_raw))) if fx_raw is not None else sg_lvl
    tex_raw=complete.get(159)
    tex_lvl=max(0,min(3,int(tex_raw))) if tex_raw is not None else sg_lvl
    sh_raw=complete.get(136)
    if q<=1:sh_lvl=0
    elif q==2:sh_lvl=1
    else:sh_lvl=2 if (sh_raw is not None and int(sh_raw)==0) else 1
    # Switch dkgles3 is 1x single-sample only (glTexStorage2DMultisample is a NOOP).
    msaa_val=1
    bloom_on=(int(complete.get(132,0))==0) if complete.get(132) is not None else True
    dof_on=(int(complete.get(131,1))==0) if complete.get(131) is not None else False
    eye_on=(int(complete.get(130,1))==0) if complete.get(130) is not None else (q>=4)
    base_mip_bias=(2,1,0,0,0)[q]
    # Keep Lobby/Hero Select at mip_bias=0 (q>=2) for razor-sharp previews.
    # In Combat Match (540p handheld / 720p docked), apply MipBias>=1 so UE4 drops
    # 2048/1024 mip0 allocations on heavy maps (C_Commons), saving ~150-200 MB VRAM
    # and preventing FMallocBinned2 4MB mmap OOM while quadrupling effective pool count.
    mip_bias=max(base_mip_bias,1) if in_match else base_mip_bias
    lod_scale=(2.0,1.5,1.0,0.85,0.75)[q]
    skel_bias=(2,1,0,0,0)[q]
    detail_m=(0,0,1,2,2)[q]
    cvars=(
        ('sg.ViewDistanceQuality',sg_lvl),
        ('sg.PostProcessQuality',sg_lvl),
        ('sg.FoliageQuality',sg_lvl),
        ('sg.ShadingQuality',sg_lvl),
        ('sg.AntiAliasingQuality',sg_lvl),
        ('sg.EffectsQuality',fx_lvl),
        ('sg.TextureQuality',tex_lvl),
        ('sg.ShadowQuality',sh_lvl),
        ('r.DetailMode',detail_m),
        ('r.PSOMaterialQualityLevel',mat_q),
        ('r.MaterialQualityLevel',mat_q),
        ('r.MobileMSAA',msaa_val),
        ('r.BloomQuality',3 if bloom_on else 0),
        ('r.DepthOfFieldQuality',2 if dof_on else 0),
        ('r.EyeAdaptationQuality',2 if eye_on else 0),
        ('r.MipMapLODBias',mip_bias),
        ('r.Streaming.MipBias',float(mip_bias)),
        ('r.StaticMeshLODDistanceScale',lod_scale),
        ('r.SkeletalMeshLODBias',skel_bias),
        ('r.Streaming.PoolSize',(110,125,140,155,170)[q] if in_match else 240),
        ('r.Streaming.LimitPoolSizeToVRAM',0),
        ('r.Streaming.MaxTempMemoryAllowed',24 if in_match else 32),
        ('r.Streaming.MaxNumTexturesToStreamPerFrame',0),
        ('r.Streaming.AmortizeCPUToGPUCopy',0),
        ('r.Streaming.PoolSizeForMeshes',24 if in_match else 32),
        ('r.Streaming.Boost',1.0 if in_match else 1.5),
        ('r.Streaming.FramesForFullUpdate',1),
        ('r.Streaming.UseFixedPoolSize',1),
        ('r.Streaming.HiddenPrimitiveScale',0.25),
        ('r.Streaming.MaxEffectiveScreenSize',720 if in_match else 0),
        ('r.Shadow.MaxResolution',512 if in_match else 1024),
        ('r.Shadow.MaxCSMResolution',512 if in_match else 1024),
        ('r.Streaming.DefragDynamicBounds',1),
        ('s.AsyncLoadingTimeLimit',5.0),
        ('s.LevelStreamingActorsUpdateTimeLimit',5.0),
        ('gc.TimeBetweenPurgingPendingKillObjects',10),
        ('r.ForceDesiredMediaPlayer',-1),
    )
    vals_cache=_v36_cvar_cache['vals']
    for cname,cval in cvars:
        if vals_cache.get(cname)==cval:
            continue
        _exec_ue_cvar(cname,cval)
        vals_cache[cname]=cval
    return {'q':q,'sg':sg_lvl,'mat':mat_q,'fx':fx_lvl,'tex':tex_lvl,'shadow':sh_lvl,'msaa':msaa_val,'bloom':3 if bloom_on else 0,'mip_bias':mip_bias,'lod_scale':lod_scale}

def _v36_apply_quality_preset(grade_idx):
    """Cascade a Graphics Quality (Key=167) tap to all grade-mapped options (incl. 138 & 156) and clear stale manual_resolution."""
    import gg,json as _json
    from tables import Setting_Options_Table
    g=max(0,min(4,int(grade_idx)))
    prof=load_profile()
    prof['manual_resolution']={}
    gg.configData.add_change(167,g)
    for row in Setting_Options_Table.get_all().values():
        if not isinstance(row,dict):continue
        k=row.get('Key')
        if k is None or k==167 or row.get('Option_Type') not in (9,20):continue
        wp=row.get('WidgetParams')
        if not wp:continue
        try:info=_json.loads(wp)
        except Exception:continue
        gr=info.get('grade')
        if isinstance(gr,(list,tuple)) and len(gr)>g:
            try:gg.configData.add_change(int(k),int(gr[g]))
            except Exception:pass
    try:gg.configData.add_change(132,0)
    except Exception:pass
    save_profile()
    log('V3.6 applied GraphicsQuality preset grade=%d (cleared manual_resolution)'%g)

def _v36_save_and_apply_graphics():
    import gg
    complete=_v36_collect_graphics_dict()
    prof=load_profile()
    prof['saved_graphics']={str(k):int(v) for k,v in complete.items()}
    save_profile()
    if getattr(gg,'configData',None) is not None and getattr(gg.configData,'config_helper',None) is not None:
        gg.configData.config_helper.get_graphic_setting_config(complete)
    return complete

def _restore_v36_saved_graphics():
    import gg
    prof=load_profile()
    saved=prof.get('saved_graphics') or {}
    mr=prof.get('manual_resolution') or {}
    merged=_v36_collect_graphics_dict()
    for k,v in saved.items():
        try:merged[int(k)]=int(v)
        except Exception:pass
    for k,v in mr.items():
        if v is not None:
            try:merged[int(k)]=int(v)
            except Exception:pass
    if merged and getattr(gg,'configData',None) is not None:
        sm=getattr(gg.configData,'setting_map',None)
        for k,v in merged.items():
            try:
                if isinstance(sm,dict):sm[k]=v
                else:gg.configData.set_setting_by_key(k,v)
            except Exception:pass
        if getattr(gg.configData,'config_helper',None) is not None:
            gg.configData.config_helper.get_graphic_setting_config(merged)
            return merged
    return apply_resolution_override()

def _exec_ue_console_cmd(cmd):
    """Execute a raw UE4 console command (e.g. 'obj gc') safely."""
    try:
        import gg
        find_cls=getattr(ue,'find_class',None)
        if callable(find_cls):
            ksl_cls=find_cls('KismetSystemLibrary')
            ksl=ksl_cls.get_cdo() if ksl_cls is not None and hasattr(ksl_cls,'get_cdo') else None
            uobj=getattr(getattr(gg,'game',None),'uobject',None)
            world=uobj.get_world() if uobj is not None and hasattr(uobj,'get_world') else None
            pc=uobj.get_player_controller() if uobj is not None and hasattr(uobj,'get_player_controller') else None
            if ksl is not None and world is not None and hasattr(ksl,'ExecuteConsoleCommand'):
                ksl.ExecuteConsoleCommand(world,str(cmd),pc)
                return True
    except Exception:pass
    return False

def _exec_ue_cvar(name,val):
    """Set a UE4 console variable via both ExecuteConsoleCommand and ue.set_console_variable (Shipping builds may no-op ExecuteConsoleCommand)."""
    used_console=False
    try:
        import gg
        find_cls=getattr(ue,'find_class',None)
        if callable(find_cls):
            ksl_cls=find_cls('KismetSystemLibrary')
            ksl=ksl_cls.get_cdo() if ksl_cls is not None and hasattr(ksl_cls,'get_cdo') else None
            uobj=getattr(getattr(gg,'game',None),'uobject',None)
            world=uobj.get_world() if uobj is not None and hasattr(uobj,'get_world') else None
            pc=uobj.get_player_controller() if uobj is not None and hasattr(uobj,'get_player_controller') else None
            if ksl is not None and world is not None and hasattr(ksl,'ExecuteConsoleCommand'):
                v_str=str(val) if isinstance(val,int) else ('%.4f'%float(val)).rstrip('0').rstrip('.')
                ksl.ExecuteConsoleCommand(world,'%s %s'%(name,v_str),pc)
                used_console=True
    except Exception:pass
    try:ue.set_console_variable(name,val)
    except Exception:pass
    return used_console

def apply_resolution_override(res_choice=None,scale_choice=None):
    """V3.6: Apply real UE4 resolution CVars for 640P..1440P + 60%..100% scale WITHOUT ever shrinking Lobby UMG canvas."""
    import gg
    prof=load_profile()
    mr=prof.get('manual_resolution',{})
    sg=prof.get('saved_graphics',{})
    in_gp=False
    try:in_gp=bool(gg.configData.get_is_in_gameplay())
    except Exception:in_gp=False
    if res_choice is None:
        res_choice=mr.get('138')
        if res_choice is None:res_choice=sg.get('138')
        if res_choice is None:
            # Never force fresh/unconfigured users down to table default 0 (640P) when GraphicsQuality is High/Ultra!
            try:
                q=max(0,min(4,int(gg.configData.get_setting_by_key(167))))
                res_choice=(0,0,1,2,3)[q]
            except Exception:
                res_choice=3
    if scale_choice is None:
        scale_choice=mr.get('156')
        if scale_choice is None:scale_choice=sg.get('156')
        if scale_choice is None:
            try:
                q=max(0,min(4,int(gg.configData.get_setting_by_key(167))))
                scale_choice=(0,1,2,3,4)[q]
            except Exception:
                scale_choice=4
    if res_choice is None:return None
    rc=max(0,min(RES_1440P_INDEX,int(res_choice)))
    vp_h=_viewport_height_px()
    spec=compute_resolution_cvars(rc,scale_choice,vp_h)
    _exec_ue_cvar('r.DynamicRes.OperationMode',0)
    _exec_ue_cvar('r.DynamicRes.AutoAdjustFSR',0)
    try:
        find_cls=getattr(ue,'find_class',None)
        bfs_cls=find_cls('BFGameStatics') if callable(find_cls) else None
        bfs=bfs_cls.get_cdo() if bfs_cls is not None and hasattr(bfs_cls,'get_cdo') else getattr(ue,'BFGameStatics',None)
        if bfs is not None and hasattr(bfs,'SetCustomContentScaleInGame'):
            bfs.SetCustomContentScaleInGame(max(1.5,float(spec['mcsf'])))
    except Exception:pass
    if rc==RES_1440P_INDEX:
        _exec_ue_cvar('r.MobileContentScaleFactor',float(spec['mcsf']))
        _exec_ue_cvar('r.MobileContentScaleFactorInGame',float(spec['mcsf']))
        _exec_ue_cvar('r.MobileContentScaleFactorInLobby',float(spec['mcsf']))
        _exec_ue_cvar('r.ScreenPercentage',float(spec['screen_percentage']))
        _exec_ue_cvar('sg.ResolutionQuality',float(spec['screen_percentage']))
        _exec_ue_cvar('r.Streaming.MipBias',1.0 if in_gp else 0.0)
        log('V3.6 1440P applied in_gp=%s vp_h=%.0f mcsf=%.2f sp=%.2f'%(in_gp,vp_h,spec['mcsf'],spec['screen_percentage']))
    else:
        # Keep Lobby MCSF at 1.5 so UMG widgets ALWAYS fill 100% of the screen cleanly without shrinking/offsetting!
        # Lower 3D render pixels via r.ScreenPercentage + sg.ResolutionQuality (works live in BOTH Lobby & Match!)
        # and apply r.MobileContentScaleFactorInGame for in-match EGL resolution scaling.
        _mcsf_nx=max(1.5,float(spec['mcsf']))
        _exec_ue_cvar('r.MobileContentScaleFactorInGame',_mcsf_nx)
        _exec_ue_cvar('r.MobileContentScaleFactorInLobby',1.5)
        if in_gp:
            _exec_ue_cvar('r.MobileContentScaleFactor',_mcsf_nx)
        else:
            _exec_ue_cvar('r.MobileContentScaleFactor',1.5)
        _exec_ue_cvar('r.ScreenPercentage',float(spec['screen_percentage']))
        _exec_ue_cvar('sg.ResolutionQuality',float(spec['screen_percentage']))
        log('V3.6 res %s in_gp=%s vp_h=%.0f mcsf_game=%.4f sp=%.2f base=%.0f%%'%(spec['mode'],in_gp,vp_h,spec['mcsf'],spec['screen_percentage'],spec['base_scale_pct']))
    return spec

def _v36_unlock_option_buttons(option):
    """Unlock ALL buttons on graphics/FPS option rows (including Power Saving index 0 and low-tier Button_Disable overlay)."""
    try:
        od=getattr(option,'option_data',None) or {}
        if od.get('Option_Type') not in (9,20):return
        for btn in (getattr(option,'btns',None) or ()):
            try:btn.set_enable(True)
            except Exception:pass
            u=getattr(btn,'uobject',None)
            if u is None:continue
            try:u.set_visibility(0)  # Unhide Power Saving (Key=167 index 0) on all Android devices
            except Exception:pass
            try:
                if hasattr(u,'SetState'):u.SetState(True)
            except Exception:pass
            try:
                if hasattr(u,'SetIsEnabled'):u.SetIsEnabled(True)
            except Exception:pass
            try:
                bd=getattr(u,'Button_Disable',None)
                if bd is None and hasattr(u,'has_property') and u.has_property('Button_Disable'):
                    bd=u.get_property('Button_Disable')
                if bd is not None:bd.set_visibility(1)  # Collapsed so Graphic_Lock never blocks tap
            except Exception:pass
    except Exception:pass

def unlock_graphics():
    from System.SpecialMobileSetting import SpecialMobileSetting
    SpecialMobileSetting.Setting_Data['Option_Data']={}
    try:
        from tables import Setting_Options_Table
        r138=Setting_Options_Table.get_data(500904)
        if isinstance(r138,dict):
            r138['Toggles']=('640P','720P','860P','1080P','1440P')
            r138['Lobby_Show']=True;r138['GamePlay_Show']=True
            r138['WidgetParams']='{"grade":[0,0,1,2,3],"not_disable":1}'
            r138['Option_Tips']=getattr(__import__('zuzong_vi'),'t',lambda x:x)('1440P cần màn hình Android/giả lập 2560x1440 hoặc cao hơn. Chọn tỷ lệ 100% để giữ độ nét; mức thủ công tắt tự giảm độ phân giải. Sau khi đổi kích thước màn hình, mở lại game toàn màn hình.')
        r143=Setting_Options_Table.get_data(500905)
        if isinstance(r143,dict):
            r143['WidgetParams']='{"grade":[0,0,1,1,1]}'
        r156=Setting_Options_Table.get_data(500915)
        if isinstance(r156,dict):
            r156['Toggles']=('60%','70%','80%','90%','100%')
            r156['Lobby_Show']=True;r156['GamePlay_Show']=True
            r156['WidgetParams']='{"grade":[0,1,2,3,4],"not_disable":1}'
    except Exception as exc:
        log('V3.6 graphics table patch skipped: '+str(exc))
    from ue_ui.ui_system.setting.setting_option_template import Template_Option
    previous=Template_Option.update_disabled
    if not hasattr(Template_Option,'_zuzong_original_update_disabled'):
        Template_Option._zuzong_original_update_disabled=previous
    def update(option):
        if (getattr(option,'option_data',None) or {}).get('Option_Type') in (9,20):
            _v36_unlock_option_buttons(option)
        else:
            Template_Option._zuzong_original_update_disabled(option)
    Template_Option.update_disabled=update
    log('V3.6 device graphics whitelist lifted; Power Saving + 640P..1440P + 60%..100% unlocked')

def install_setting_lifecycle():
    """Keep the native in-match menu without resizing the active render surface."""
    import gg
    from ue_ui.ui_system.setting.SettingMain import Canvas
    if not hasattr(Canvas,'_zuzong_native_load_subLayer'):
        Canvas._zuzong_native_load_subLayer=Canvas.load_subLayer
        Canvas._zuzong_native_setting_open=Canvas.on_open
        Canvas._zuzong_native_setting_close=Canvas.close_view
    def load_layers(view):
        # Non-preloaded stock menus reset this flag to False before loading layers.
        view.is_in_gameplay=bool(gg.configData.get_is_in_gameplay())
        return Canvas._zuzong_native_load_subLayer(view)
    def call_without_viewport_change(view,callback,method):
        original=getattr(ue,method)
        setattr(ue,method,lambda:None)
        try:
            log('V6 settings '+method+' suppressed; in_match='+str(view.is_in_gameplay))
            return callback(view)
        finally:setattr(ue,method,original)
    Canvas.load_subLayer=load_layers
    Canvas.on_open=lambda view:call_without_viewport_change(view,Canvas._zuzong_native_setting_open,'enter_fullscreen')
    def _v36_safe_close(view):
        if getattr(view,'uobject',None) is None:return None
        return call_without_viewport_change(view,Canvas._zuzong_native_setting_close,'leave_fullscreen')
    Canvas.close_view=_v36_safe_close
    if not hasattr(Canvas,'_zuzong_v36_save_setting'):
        Canvas._zuzong_v36_save_setting=Canvas.save_setting
        def _v36_save_setting(view):
            r=Canvas._zuzong_v36_save_setting(view)
            attempt('V3.6 persist & apply graphics on save_setting',_v36_save_and_apply_graphics)
            attempt('V3.7 persist all settings on save_setting',_v37_persist_all_settings,True)
            if gg.configData.get_is_in_gameplay():
                attempt('V3.7 apply gameplay settings on save_setting',_v37_apply_gameplay_settings,'save_setting')
            return r
        Canvas.save_setting=_v36_save_setting
    def local_exit(view):
        _z=__import__('zuzong_vi')
        gg.Dialog.two_button(_z.t('Rời trận và quay về sảnh?','Leave match and return to lobby?'),request_lobby,None,None,_z.t('Đồng ý','Confirm'),_z.t('Hủy','Cancel'))
    Canvas.gameplay_exit=local_exit
    from ue_ui.ui_system.setting.setting_option_template import Template_Option
    if not hasattr(Template_Option,'_zuzong_native_bind_btn'):
        Template_Option._zuzong_native_bind_btn=Template_Option.bind_btn
        Template_Option._zuzong_native_set_data=Template_Option.set_data
        Template_Option._zuzong_native_set_state=Template_Option.set_state
    def display_refresh(view,callback,*args,**kwargs):
        previous=getattr(view,'_zuzong_display_refresh',False)
        view._zuzong_display_refresh=True
        try:return callback(view,*args,**kwargs)
        finally:view._zuzong_display_refresh=previous
    def bind_option(view,btn,option,value,key,option_data,set_to_custom):
        Template_Option._zuzong_native_bind_btn(view,btn,option,value,key,option_data,set_to_custom)
        widget=btn.uobject.CheckBox_Btn
        callback=view.bind_btn_map[widget]
        def selected(is_checked):
            if getattr(view,'_zuzong_display_refresh',False) or getattr(view,'_zuzong_selecting',False):return
            if not is_checked and option_data.get('Widget_Path')!='Multiple_Btn':return
            view._zuzong_selecting=True
            try:
                is_gfx=option_data.get('Option_Type') in (9,20)
                if is_checked and key==167:
                    load_profile()['manual_resolution']={}
                    save_profile()
                elif is_checked and key in (138,156):
                    load_profile().setdefault('manual_resolution',{})[str(key)]=int(value)
                    save_profile()
                result=callback(is_checked)
                if is_checked and key==167:
                    _v36_apply_quality_preset(int(value))
                if is_checked and is_gfx:
                    attempt('V3.6 apply graphics immediately',_v36_save_and_apply_graphics)
                elif is_checked:
                    if int(key)==155:
                        try:gg.configData.add_change(157,int(value))
                        except Exception:pass
                    attempt('V3.7 persist option immediately',_v37_persist_all_settings,True)
                    if gg.configData.get_is_in_gameplay():
                        attempt('V3.7 apply option live in-match',_v37_apply_gameplay_settings,'option_'+str(key))
                log('V3.7 setting selected key=%s value=%s saved=%s gfx=%s'%(key,value,gg.configData.get_setting_by_key(key),is_gfx))
                return result
            finally:view._zuzong_selecting=False
        view.unbind_button_event_for_widget(widget)
        view.bind_btn_map[widget]=selected
        view.bind_button_event(widget,'OnCheckStateChanged',selected,sound_key='Click_OptionSwitch')
    Template_Option.bind_btn=bind_option
    def _v36_opt_set_data(view,*a,**k):
        res=display_refresh(view,Template_Option._zuzong_native_set_data,*a,**k)
        _v36_unlock_option_buttons(view)
        return res
    def _v36_opt_set_state(view,*a,**k):
        res=display_refresh(view,Template_Option._zuzong_native_set_state,*a,**k)
        _v36_unlock_option_buttons(view)
        return res
    Template_Option.set_data=_v36_opt_set_data
    Template_Option.set_state=_v36_opt_set_state
    helper=gg.configData.config_helper
    if not hasattr(helper,'_zuzong_native_controls'):
        helper._zuzong_native_controls=helper.get_setting_config
    def controls_apply(values):
        log('V7 native control payload crouch=%s saved=%s'%(values.get(3),gg.configData.get_setting_by_key(3)))
        return helper._zuzong_native_controls(values)
    helper.get_setting_config=controls_apply
    if not hasattr(helper,'_zuzong_native_graphics'):
        helper._zuzong_native_graphics=helper.get_graphic_setting_config
    _in_graphic_apply=[False]
    _last_gfx_sig=[None]
    def graphic_apply(values):
        if _in_graphic_apply[0]:
            return None
        _in_graphic_apply[0]=True
        try:
            complete=_v36_collect_graphics_dict()
            prof=load_profile()
            for k,v in (prof.get('saved_graphics') or {}).items():
                try:complete.setdefault(int(k),int(v))
                except Exception:pass
            for k,v in (values or {}).items():
                try:complete[int(k)]=int(v)
                except Exception:pass
            mr=prof.get('manual_resolution') or {}
            for key in (138,156):
                if str(key) in mr and mr[str(key)] is not None:
                    complete[key]=int(mr[str(key)])
            desired_res=complete.get(138)
            desired_scale=complete.get(156)
            native_complete=dict(complete)
            in_gp_now=False
            try:in_gp_now=bool(gg.configData.get_is_in_gameplay())
            except Exception:in_gp_now=False
            try:wname_now=gg.game.uobject.get_world().get_name()
            except Exception:wname_now=None
            # Never let native C++ shrink the Switch EGL/deko3d surface (Lobby or match)
            # or request unbacked MSAA resolve targets on Tegra X1 hardware.
            native_complete[143]=1
            native_complete[134]=0
            if desired_res==RES_1440P_INDEX:
                native_complete[138]=3
                native_complete[143]=1
            sig=(wname_now,in_gp_now,tuple(sorted(native_complete.items())),desired_res,desired_scale)
            if sig==_last_gfx_sig[0]:
                return None
            log('V3.6 native graphics full payload q=%s res=%s scale=%s msaa=%s bloom=%s'%(
                complete.get(167),desired_res,desired_scale,native_complete.get(134),complete.get(132)))
            result=helper._zuzong_native_graphics(native_complete)
            if desired_res==RES_1440P_INDEX:
                try:
                    if gg.configData.get_setting_by_key(138)!=RES_1440P_INDEX:
                        gg.configData.set_setting_by_key(138,RES_1440P_INDEX)
                except Exception:pass
            attempt('V3.6 apply scalability CVars',_v36_apply_scalability_cvars,complete)
            attempt('V3.6 apply resolution override',apply_resolution_override,desired_res,desired_scale)
            _last_gfx_sig[0]=sig
            return result
        finally:
            _in_graphic_apply[0]=False
    helper.get_graphic_setting_config=graphic_apply
    # Restore persisted saved_graphics & manual_resolution cleanly on boot (single batched apply)!
    try:
        prof=load_profile()
        _in_graphic_apply[0]=True
        try:
            for k,v in (prof.get('saved_graphics') or {}).items():
                try:gg.configData.set_setting_by_key(int(k),int(v))
                except Exception:pass
            for k,v in (prof.get('manual_resolution') or {}).items():
                if v is not None:
                    try:gg.configData.set_setting_by_key(int(k),int(v))
                    except Exception:pass
        finally:
            _in_graphic_apply[0]=False
        graphic_apply({})
    except Exception:pass
    from SceneManager.BattleScene import BattleScene
    if not hasattr(BattleScene,'_zuzong_native_post_load'):BattleScene._zuzong_native_post_load=BattleScene.post_load_map
    def battle_loaded(scene,*args):
        global _travel_target
        _travel_target=None
        result=BattleScene._zuzong_native_post_load(scene,*args)
        world=gg.game.uobject.get_world().get_name()
        gen=_match_init_generation
        started=time.time()
        graphics_done=[False]
        _v35_noclip_state.update({'world':world,'suspended':False,'min_spawn_z':None,'spawns':[],'last_safe':None,'bot_orig_g':{}})
        try:
            _w0=gg.game.uobject.get_world()
            _pc0=gg.game.uobject.get_player_controller()
            _p0=_pc0.get_property('Pawn') if _pc0 is not None else None
            _v35_suspend_all_pawns_gravity(_w0,_p0,'battle_loaded_immediate')
        except Exception:pass
        def apply_loaded(delta):
            if gen!=_match_init_generation:return False
            cur_world=gg.game.uobject.get_world()
            if cur_world is None or cur_world.get_name()!=world or not gg.configData.get_is_in_gameplay():
                return False
            elapsed=time.time()-started
            # Keep ALL pawns' gravity suspended until Art Scene floor + Global sublevel + collision are ready!
            _pc_ld=None;_pawn_ld=None
            try:
                _pc_ld=gg.game.uobject.get_player_controller()
                _pawn_ld=_pc_ld.get_property('Pawn') if _pc_ld is not None else None
                if elapsed<30.0:
                    _v35_suspend_all_pawns_gravity(cur_world,_pawn_ld,'map_streaming')
            except Exception:pass
            if not graphics_done[0] and elapsed>=1.0:
                graphics_done[0]=True
                attempt('restore saved graphics after map load',gg.configData.config_helper.get_graphic_setting_config,{})
                log('V6 match graphics restored after native map load')
            if elapsed<26.0 and (not _v35_global_stream_visible(cur_world,gg.trainModeData.current_map_id) or not _v35_streaming_levels_ready(cur_world,gg.trainModeData.current_map_id)):
                return True
            if elapsed<28.0:
                _sp=_v35_cache_world_spawns(cur_world)
                if not _v35_floor_collision_ready(cur_world,_pawn_ld,_sp):
                    return True
            ready=attempt('initialize normal local bot match',setup_local_bot_match,elapsed>=28.0)
            if ready:
                try:
                    _pc_r=gg.game.uobject.get_player_controller()
                    if _pc_r is not None:
                        _camp_idx=max(0,min(1,int(load_profile().get('local_player_camp',1))-1))
                        _v35_restore_all_pawns_gravity(cur_world,_pc_r.get_property('Pawn'),_camp_idx,'battle_loaded_ready')
                except Exception:pass
                attempt('V3.5 start match guards',_start_v35_match_guards)
                if not graphics_done[0]:
                    graphics_done[0]=True
                    attempt('restore saved graphics after map load',gg.configData.config_helper.get_graphic_setting_config,{})
                return False
            if elapsed>=90.0:
                return _v39_abort_unready_match('setup timeout world=%s'%world,gen)
            return True
        schedule_ticker(apply_loaded,0.25)
        return result
    BattleScene.post_load_map=battle_loaded
    log('V6 native settings gameplay flag and viewport lifecycle installed')

def install_local_returns():
    if not hasattr(ue,'_zuzong_native_restart'):ue._zuzong_native_restart=ue.restart
    def local_restart(*args,**kwargs):
        if _native_transition is not None:
            log('V6 ignored native app restart during local world handoff');return
        log('V6 converted native app restart into local lobby return')
        request_lobby()
    ue.restart=local_restart
    import gg
    # A neutral Launch world has no dedicated server to dismiss CloseByDS screens.
    gg.configData.set_special_train_loading=show_local_loading
    gg.configData.set_battle_loading_mode=show_local_loading
    from ue_ui.ui_system.loading.Loading import LoadingBase
    if not hasattr(LoadingBase,'_zuzong_original_construct'):
        LoadingBase._zuzong_original_construct=LoadingBase.on_construct
    def loading_construct(view):
        try:
            result=LoadingBase._zuzong_original_construct(view)
            log('V9 original team loading cards='+str(len(view.player_info_list)))
            return result
        except Exception:
            log('V9 original team loading '+traceback.format_exc());raise
    LoadingBase.on_construct=loading_construct
    if not hasattr(LoadingBase,'_zuzong_original_close_delay'):
        LoadingBase._zuzong_original_close_delay=LoadingBase.close_loading_delay
    def close_when_ready(view):
        from tables import GameplayMode_Table
        if _boot_target!='match' or GameplayMode_Table.get_var(gg.trainModeData.current_game_play_mode_id,'GameplayModePath') not in COMBAT_ALIASES:
            return LoadingBase._zuzong_original_close_delay(view)
        if getattr(view,'_zuzong_close_pending',False):return
        view._zuzong_close_pending=True
        born=time.time()
        generation=_match_init_generation
        def ready(delta):
            if generation!=_match_init_generation:return False
            if not view.uobject or not ue.is_valid_uobject(view.uobject):return False
            world=gg.game.uobject.get_world();gs=world.get_property('GameState')
            pc=gg.game.uobject.get_player_controller()
            configured=bool(gs and world.get_property('AuthorityGameMode') and world.get_property('AuthorityGameMode').get_name() in getattr(ue,'_zuzong_configured_matches',set()))
            if world.get_name() not in ('Launch','Default','L_Frontend_Main') and pc and pc.get_property('Pawn') and configured and native_local_equipment_ready():
                log('V13 closing original loading after native match is ready')
                LoadingBase._zuzong_original_close_delay(view);return False
            if time.time()-born>100.0:
                return _v39_abort_unready_match('loading readiness timeout',generation)
            return True
        schedule_ticker(ready,0.1)
    LoadingBase.close_loading_delay=close_when_ready
    if not hasattr(gg.configData,'_zuzong_native_loading_name'):
        gg.configData._zuzong_native_loading_name=gg.configData.set_loading_bp_name
    def loading_name(*args,**kwargs):
        if _native_transition is not None or _travel_target is not None:return show_local_loading()
        return gg.configData._zuzong_native_loading_name(*args,**kwargs)
    gg.configData.set_loading_bp_name=loading_name
    from ue_ui.ui_system.loading.RookieLoading import RookieLoading
    if not hasattr(RookieLoading,'_zuzong_native_loading_info'):
        RookieLoading._zuzong_native_loading_info=RookieLoading.init_loading_info
    def map_loading_info(view):
        from tables import MapEntry_Table,SceneEntry_Table
        from Utility import Utility
        map_id=gg.trainModeData.current_map_id
        scene_id=MapEntry_Table.get_var(map_id,'SceneID')
        background=SceneEntry_Table.get_var(scene_id,'SpectatorLoadingImagePath') if scene_id else None
        if background:
            Utility.set_texture_with_addr(background,view.uobject.bg)
            view.uobject.Text_Tips.set_text(__import__('zuzong_vi').t('Đang vào trận • ','Entering match • ')+str(LOCAL_MODES.get((gg.trainModeData.current_game_play_mode_id,map_id),__import__('zuzong_vi').t('Chế độ cục bộ','Local Mode'))))
        else:RookieLoading._zuzong_native_loading_info(view)
    RookieLoading.init_loading_info=map_loading_info
    from SceneManager.SceneManager import SceneManager
    if not hasattr(SceneManager,'_zuzong_native_loading_ui'):SceneManager._zuzong_native_loading_ui=SceneManager.change_loading_ui
    def change_loading(manager):
        if _native_transition is not None or _travel_target is not None:
            show_local_loading()
            return
        return SceneManager._zuzong_native_loading_ui(manager)
    SceneManager.change_loading_ui=change_loading

def _load_py_cached(path,mod_name):
    import marshal as _m, struct as _st
    mod=types.ModuleType(mod_name)
    st=os.stat(path)
    key_sz=int(st.st_size); key_mt=int(st.st_mtime)
    cpath=path+'.m38'
    code=None
    if os.path.isfile(cpath):
        try:
            with open(cpath,'rb') as cf:
                hdr=cf.read(16)
                if len(hdr)==16:
                    csz,cmt=_st.unpack('<QQ',hdr)
                    if csz==key_sz and cmt==key_mt:
                        code=_m.loads(cf.read())
        except Exception:
            code=None
    if code is None:
        with open(path,encoding='utf8') as sf:
            code=compile(sf.read(),path,'exec')
        try:
            tmp=cpath+'.tmp'
            with open(tmp,'wb') as cf:
                cf.write(_st.pack('<QQ',key_sz,key_mt))
                cf.write(_m.dumps(code))
            os.replace(tmp,cpath)
        except Exception:pass
    exec(code,mod.__dict__)
    sys.modules[mod_name]=mod
    return mod

def install_vietnamese():
    module=sys.modules.get('zuzong_vi')
    if module is None:
        path=os.path.join(directory(),'zuzong_vi.py')
        if os.path.isfile(path):module=_load_py_cached(path,'zuzong_vi')
        else:import zuzong_vi as module
    log('native table display fields translated='+str(module.install()))

def install_features():
    path=os.path.join(directory(),'zuzong_features.py')
    if os.path.isfile(path):module=_load_py_cached(path,'zuzong_features')
    else:import zuzong_features as module
    module.install(sys.modules[__name__])

def hydrate_weapons():
    import gg
    from zuzong_catalog import CATALOG
    from ue_ui.ui_system.weapon.WeaponTypes import WeaponItemState
    selected=load_profile().setdefault('equipped_skins',{})
    progress=load_profile().get('progression_v19',{})
    timed=progress.get('timed_items',{})
    unlocked=set(progress.get('owned_items',[]))|{int(k) for k,v in timed.items() if v>time.time()}
    collection=load_profile().get('full_collection',False)
    for entry in CATALOG['weapon_skin_lst']:
        weapon_id=entry['weapon_id']
        weapon=gg.weaponData.weapons.get(weapon_id)
        if weapon is None:continue
        skin_id=selected.get(str(weapon_id),entry['default_skin_id'])
        if skin_id not in entry['skin_lst'] or (not collection and skin_id not in unlocked and skin_id!=entry['default_skin_id']):
            skin_id=entry['default_skin_id']
            if str(weapon_id) in selected:selected[str(weapon_id)]=skin_id
        weapon['datas'].update(state=WeaponItemState.UnEquip,skin=skin_id)
        for item_id in entry['skin_lst']:
            skin=gg.weaponData.total_skins.get(item_id)
            if skin is not None:
                owned=collection or item_id in unlocked or item_id==entry['default_skin_id']
                if owned:
                    state=WeaponItemState.UnEquip
                else:
                    # Only mark UnOwned when a verified positive direct-buy price exists; otherwise Locked
                    # so Blueprint default placeholders ("nan" / "800") never appear.
                    prog_ui=sys.modules.get('zuzong_progression_ui')
                    if prog_ui is not None and hasattr(prog_ui,'unowned_weapon_state'):
                        state=prog_ui.unowned_weapon_state(item_id)
                    else:
                        from tables import WeaponSkin_Table as _WST
                        unum=_WST.get_var(item_id,'Unlock_Item_Num')
                        state=WeaponItemState.UnOwned if (isinstance(unum,int) and unum>0) else WeaponItemState.Locked
                skin.update(src_state=state,dst_state=WeaponItemState.Equip if owned and item_id==skin_id else state,
                            final_kill_state=desired_final_kill_state(item_id) if owned else -1,
                            end_time=timed.get(str(item_id),-1) if not collection and item_id not in progress.get('owned_items',[]) else -1,can_show=True)
    def equip(weapon_id,skin_id):
        entry=next((r for r in CATALOG['weapon_skin_lst'] if r['weapon_id']==weapon_id),None)
        if not entry or skin_id not in entry['skin_lst']:
            gg.ui.show_tips('Skin này chưa có đủ tài nguyên trong bản sao.');return
        if not load_profile().get('full_collection',False) and skin_id!=entry['default_skin_id'] and skin_id not in load_profile().get('progression_v19',{}).get('owned_items',[]) and load_profile().get('progression_v19',{}).get('timed_items',{}).get(str(skin_id),0)<=time.time():
            gg.ui.show_tips('Cần mở khóa skin từ nhiệm vụ, pass, shop hoặc vòng quay.');return
        previous=gg.weaponData.weapons[weapon_id]['datas']['skin']
        if skin_id in gg.weaponData.weapons[weapon_id]['datas'].get('spare_skin_ids',[]):
            gg.weaponData.request_weapon_spare_skin_unequip(weapon_id,skin_id)
        load_profile().setdefault('equipped_skins',{})[str(weapon_id)]=skin_id
        save_profile()
        gg.weaponData.response_attach_skin({'err_code':0,'skin':{'weapon_id':weapon_id,'skin_id':skin_id,'src_skin_id':previous}})
        log('local weapon skin equipped %s %s'%(weapon_id,skin_id))
    def set_final_kill_state(skin_id,state_val):
        skin_id=int(skin_id);state_val=1 if int(state_val)==1 else 0
        load_profile().setdefault('final_kill_states',{})[str(skin_id)]=state_val
        save_profile()
        gg.weaponData.notify_final_kill_state({'err_code':0,'skin_id':skin_id,'state':state_val})
    def weapon_info_to_battle():
        from tables import WeaponSkin_Table,WeaponSkinAwake_Table
        weapon_data={}
        for weapon_id,data in gg.weaponData.weapons.items():
            datas=data.get('datas',{})
            pendant_id=datas.get('pendant')
            skin_id=datas.get('skin')
            if skin_id is None:continue
            awake_index=0
            skin_data=gg.weaponData.total_skins.get(skin_id)
            if skin_data is not None:
                awake_index=WeaponSkinAwake_Table.get_var(skin_data.get('advance_id'),'Item_Index',0) or 0
            unlock_awake_ids=[aid for aid in (WeaponSkin_Table.get_var(skin_id,'Awake_Weapons') or ())
                              if gg.weaponData.has_advanced_skin_data(aid)]
            weapon_data[weapon_id]={'pendant_id':pendant_id,'skin_id':skin_id,'awake_id':awake_index,
                                    'item_index':awake_index,'final_kill_state':desired_final_kill_state(skin_id),
                                    'unlock_awake_ids':unlock_awake_ids}
        gg.configData.config_helper.uobject.get_weapon_info_to_battle({'json_string':json.dumps(weapon_data)})
    gg.weaponData.request_attach_skin=equip
    gg.weaponData.request_detach_skin=lambda weapon_id:equip(weapon_id,next(r['default_skin_id'] for r in CATALOG['weapon_skin_lst'] if r['weapon_id']==weapon_id))
    gg.weaponData.request_use_kill_state=set_final_kill_state
    gg.configData.config_helper.get_weapon_info_to_battle=weapon_info_to_battle
    from ue_ui.ui_system import UISystem
    gg.weaponData.request_weapon_datas=lambda *args:UISystem.open_weapon()
    save_profile()
    log('native weapon inventory hydrated from shipped catalog')

def use_mounted_resources():
    import gg
    from tables import WeaponSkin_Table,SystemScene_Table,SceneEntry_Table,MapEntry_Table,WeaponPendant_Table,HeroSkin_Table,Treasure_Table,Weapons_Table,Robot_Table,Item_Table,HeadIcon_Table,HeadFrame_Table
    from zuzong_catalog import CATALOG
    path=os.path.join(directory(),'zuzong_mounted_resources.json')
    available=None
    if os.path.isfile(path):
        try:
            with open(path,'r',encoding='utf8') as cf:
                cached=json.load(cf)
            if isinstance(cached,list) and len(cached)>=100:
                available=set(cached)
                for entry in CATALOG['weapon_skin_lst']:
                    extra=[sid for sid,row in WeaponSkin_Table.get_all().items() if sid in available and row.get('Weapons_ID')==entry['weapon_id']]
                    entry['skin_lst']=sorted(set(entry['skin_lst'])|set(extra))
                log('mounted native preview resources cached='+str(len(available)))
        except Exception:
            available=None
    if available is None:
        candidates=set(WeaponSkin_Table.get_all())
        available=set()
        def exists(p):
            if not isinstance(p,str):return False
            match=re.search(r"/Game/[^'\"\s]+",p)
            return bool(match) and ue.is_package_exist(match.group(0).split('.')[0])
        for skin_id in candidates:
            if exists(WeaponSkin_Table.get_var(skin_id,'System_Bluprint_Path')):available.add(skin_id)
        for entry in CATALOG['weapon_skin_lst']:
            extra=[sid for sid,row in WeaponSkin_Table.get_all().items() if sid in available and row.get('Weapons_ID')==entry['weapon_id']]
            entry['skin_lst']=sorted(set(entry['skin_lst'])|set(extra))
        for table in (Item_Table,HeadIcon_Table,HeadFrame_Table):
            for item_id,row in table.get_all().items():
                paths=[row.get(field) for field in ('Item_Icon_Path','Item_List_Path','Item_Confirm_Path') if row.get(field)]
                if paths and all(exists(p) for p in paths):available.add(item_id)
        import importlib as _imp
        extra_asset_tables=(
            ('Namecard_Table',('Item_Icon_Path','Item_List_Path','Item_Confirm_Path','Namecard_Unlock_Path','Namecard_Horizon_Path')),
            ('Spray_Paint_Table',('Item_Icon_Path','Item_List_Path','Item_Confirm_Path','HeroPosture_Preview_Path')),
            ('Activity_Token_Table',('Item_Icon_Path','Item_List_Path','Item_Confirm_Path')),
            ('Badge_Table',('Badge_Unlock_Path',)),
            ('Role_Background_Table',('Item_Icon_Path','Item_List_Path','Backgroun_Resources_Picture')),
            ('Imprint_Table',('Item_Icon_Path','Item_Path')),
            ('Trophy_Table',('Item_Icon_Path','Item_List_Path','Trophy_Blueprint_Path')),
            ('HeadToy_Table',('Item_Icon_Path','Item_List_Path','Item_Confirm_Path')),
            ('HeroAction_Table',('Item_Icon_Path','Item_List_Path','HeroAction_Path')),
            ('HeroPose_Table',('Item_Icon_Path','Item_List_Path','Hero_Idle_Path')),
            ('HeroVoice_Table',('Item_Icon_Path','Item_List_Path','Item_Confirm_Path')),
            ('WeaponSticker_Table',('Item_Icon_Path','Item_List_Path','Item_Confirm_Path')),
            ('WeaponSkinAwake_Table',('Item_Icon_Path','Item_List_Path','Weapons_Main_Path')),
            ('CasualDress_Table',('Item_Icon_Path','Skin_Path','Heros_3D_Model_Path')),
            ('CasualGunPet_Table',('GunPet_Icon_Path','GunPet_System_BP')),
            ('CasualItem_Table',('Item_Display_Path','Item_BP')),
            ('CasualSkin_Table',('SkinIconPath',)),
            ('Achievement_Title_Table',('Achievement_Title_Icon',)),
            ('Glory_Title_Table',('Glory_Title_Icon','Glory_Title_Background')),
        )
        for tname,fields in extra_asset_tables:
            try:tmod=_imp.import_module('tables.'+tname)
            except Exception:continue
            for item_id,row in tmod.get_all().items():
                if not isinstance(row,dict):continue
                paths=[row.get(field) for field in fields if isinstance(row.get(field),str) and '/Game/' in row.get(field)]
                if paths and any(exists(p) for p in paths):available.add(item_id)
        for item_id,row in Robot_Table.get_all().items():
            paths=[row.get('Robot_Default_Blueprint_Path'),row.get('Robot_Blueprint02_Path')]
            paths=[p for p in paths if p]
            if paths and all(exists(p) for p in paths):
                available.add(item_id)
                if row.get('Robot_Resource_ID'):available.add(row['Robot_Resource_ID'])
        for item_id,row in WeaponPendant_Table.get_all().items():
            if exists(row.get('WeaponPendant_Blueprint_Path')):available.add(item_id)
        for item_id,row in Treasure_Table.get_all().items():
            if all(exists(row.get(field)) for field in ('System_Bluprint_Path','InGame_Bluprint_Path')):
                available.add(item_id)
        from ue_ui.ui_system.hero.New.LobbySceneController import LobbySceneController
        from ue_ui.ui_system.hero.HeroDefine import HeroResourceList
        from tables import Heros_Table
        def resource_paths(value):
            if isinstance(value,str):return [value] if '/Game/' in value else []
            if isinstance(value,(list,tuple)):
                return [p for item in value for p in resource_paths(item)]
            return []
        for skin_id,row in HeroSkin_Table.get_all().items():
            hero_id=row.get('Heros_ID')
            if hero_id not in CATALOG['hero_ids']:continue
            paths=attempt('verify hero base assets',LobbySceneController().get_hero_resource_list,skin_id,HeroResourceList.BaseAnim)
            paths=resource_paths(paths)
            if paths and all(exists(p) for p in paths):
                available.add(skin_id)
                if skin_id==Heros_Table.get_var(hero_id,'DefaultSkin_ID'):available.add(hero_id)
        for scene_id,row in SystemScene_Table.get_all().items():
            paths=[]
            for field in ('SystemScene_Light','SystemScene_Mesh'):
                value=row.get(field)
                base=row.get('SystemScene_Path') or ''
                if isinstance(value,str):paths.append(value if value.startswith('/Game/') else base+value)
                elif value:paths.extend(p if p.startswith('/Game/') else base+p for p in value)
            if paths and all(exists(p) for p in paths):available.add(scene_id)
        for map_id,row in MapEntry_Table.get_all().items():
            scene_id=row.get('SceneID')
            paths=[SceneEntry_Table.get_var(scene_id,'SceneMainPath')]
            paths.extend(row.get(field) for field in ('GlobalLevelPath','GameplayLevelPath','AILevelPath') if row.get(field))
            if all(exists(p) for p in paths):available.update((scene_id,map_id))
        with open(path,'w',encoding='utf8') as out:json.dump(sorted(available),out)
        log('mounted native preview resources verified='+str(len(available)))
    data=gg.subPackageData
    if not hasattr(data,'_zuzong_original_resource_info'):
        data._zuzong_original_resource_info=data.get_multi_package_info_by_res_id
    if not hasattr(data,'_zuzong_original_resource_id') and hasattr(data,'get_multi_package_id_by_res_id'):
        data._zuzong_original_resource_id=data.get_multi_package_id_by_res_id
    original=data._zuzong_original_resource_info
    original_id=getattr(data,'_zuzong_original_resource_id',None)
    try:
        from System.SubPackageData import ERROR_PACKAGE_ID as _ERR_PKG
    except Exception:
        _ERR_PKG=-1
    # None is the stock client's signal for an asset that needs no download.
    # Suppress both mounted assets and stock client's empty 0.00KB ERROR_PACKAGE_ID stub
    # returned when no online CDN manifest exists.
    def _resource_info(key):
        if not key or key in available:return None
        info=original(key)
        if info is None:return None
        try:
            if getattr(info,'total_size',0)<=0 or getattr(info,'multi_id',None)==_ERR_PKG:return None
        except Exception:pass
        return info
    data.get_multi_package_info_by_res_id=_resource_info
    if original_id is not None:
        def _resource_pkg_id(key):
            if not key or key in available:return 0
            pid=original_id(key)
            return 0 if pid==_ERR_PKG else pid
        data.get_multi_package_id_by_res_id=_resource_pkg_id
    data._zuzong_mounted_resource_ids=available
    path=os.path.join(directory(),'zuzong_mounted_resources.json')
    with open(path,'w',encoding='utf8') as out:json.dump(sorted(available),out)
    log('mounted native preview resources verified='+str(len(available)))

def refresh_weapon_preview(view):
    import gg
    def finish(delta):
        if gg.ui.canvas.get_canvas_list().get('weapon.WeaponMain4') is not view:return False
        builder=view.weapon_stage_builder
        if builder is None:return False
        attempt('native weapon light preset',builder.switch_stage_lights,view.weapon_id,1,view.desired_skin_id)
        attempt('native weapon camera preset',builder.switch_weapon_camera,'Weapon_Skin',view.weapon_id)
        log('native weapon preview presets restored')
        return False
    schedule_ticker(finish,0.5)

def install_weapon_preview():
    from ue_ui.ui_base.UISimpleCtrl import UISimpleCtrl
    if not hasattr(UISimpleCtrl,'_zuzong_native_exception'):
        UISimpleCtrl._zuzong_native_exception=UISimpleCtrl._back_to_first_ui_when_exception
        def ui_error(view,error):
            log('native UI exception '+str(getattr(view,'_name',''))+' '+traceback.format_exc())
            return UISimpleCtrl._zuzong_native_exception(view,error)
        UISimpleCtrl._back_to_first_ui_when_exception=ui_error
    from ue_ui.ui_system.weapon.WeaponMain4 import Canvas
    if not hasattr(Canvas,'_zuzong_original_create'):
        Canvas._zuzong_original_create=Canvas.on_create
        Canvas._zuzong_original_show=Canvas.on_show
    def create(view):
        Canvas._zuzong_original_create(view)
        Canvas._zuzong_original_show(view)
        refresh_weapon_preview(view)
    def show(view):
        Canvas._zuzong_original_show(view)
        refresh_weapon_preview(view)
    Canvas.on_create=create;Canvas.on_show=show

_local_draw_last={}

def local_draw(manager,activity_id,callback,draw_num,change_flag=0,cost_flag=0):
    import gg
    if activity_id!=manager.activity_id or draw_num not in (1,10):return
    now_t=time.time()
    if getattr(manager,'draw_lock',False) or (now_t-_local_draw_last.get(activity_id,0.0))<0.25:
        return
    manager.draw_lock=True
    _local_draw_last[activity_id]=now_t
    import zuzong_progression_ui as progression
    from zuzong_progression import ProgressError
    try:rewards=progression.service().spin_draw(activity_id,draw_num,auto_buy=bool(change_flag))
    except ProgressError as error:
        manager.draw_lock=False
        _local_draw_last[activity_id]=0.0
        gg.WaitTips.close();gg.ui.show_tips(str(error));return
    except Exception:
        manager.draw_lock=False
        _local_draw_last[activity_id]=0.0
        gg.WaitTips.close();raise
    progression.publish_inventory()
    progression.publish_lotteries()
    s=progression.service()
    count=s.profile.get('lottery_counts',{}).get(str(activity_id),0)
    today=s.spin_today_count(activity_id)
    log('V22.1 original-table spin draw committed activity=%s count=%s'%(activity_id,draw_num))
    called={'done':False}
    def _once_cb(*a,**kw):
        if called['done']:return
        called['done']=True
        manager.draw_lock=False
        if callback is not None:return callback(*a,**kw)
    manager.draw_call_back=_once_cb
    try:
        if hasattr(manager,'had_itemid_list') and isinstance(manager.had_itemid_list,list):
            manager.had_itemid_list.clear()
        manager.res_draw_data({'err_code':0,'orange_draw_info_list':[{'activity_id':activity_id,'all_draw_time':count,'today_draw_time':today,'basic_draw_list':s.spin_basic_draw_list(activity_id),'had_itemid_list':s.spin_had_prob_keys(activity_id)}]})
        manager.res_draw_result({'err_code':0,'activity_id':activity_id,'item_list':rewards})
    finally:
        manager.draw_lock=False
        gg.WaitTips.close()
    from common.Event import Event
    attempt('refresh local balance',gg.event.do_event,Event.UIEvent,Event.Avatar_wealth_changed,{})

def install_lobby_banners(enabled):
    import gg
    from tables import Banner_Path_Table
    if not hasattr(gg,'bannerData') or gg.bannerData is None:return
    if not ue.is_package_exist('/Game/Blueprints/Activity/Common/WBP_TemplateBanner'):return
    preferred=(8201,8202,8302,7004,2013,2015,4108)
    config=[]
    for idx,bid in enumerate(preferred,1):
        if bid not in enabled:continue
        path=Banner_Path_Table.get_var(bid,'Default')
        if not isinstance(path,str) or not ue.is_package_exist(path.split('.')[0]):continue
        config.append({'ID':bid,'LevelLimit':1,'Enable':1,'StartTimeStamp':0,'EndTimeStamp':4102444800,
                       'Priority':idx,'SkipSysType':66,'SkipSysParameter':str(bid)})
    if config:
        gg.bannerData.init_data(json.dumps(config))
        log('V21 lobby native banners activated='+str([c['ID'] for c in config]))

def install_lotteries():
    import gg
    from System.LotteryManager import LotteryManager,LotteryConfig
    from tables import Spin_Basic_Table,Activity_Information_Table
    from ue_ui.ui_system.Activity.ParticleEngine.ActivityDataMgr import ParticleEngineDataMgr
    manager=LotteryManager()
    enabled={key for key in LotteryConfig.ActivityPathMap if manager.is_activity_resouce_exist(key)}
    tokens=load_profile().setdefault('lottery_tokens',{})
    for tok in (31000040,31000041):
        tokens.setdefault(str(tok),0)
        gg.avatarData.money[tok]=tokens[str(tok)]
    for key in enabled:
        row=gg.activityData.activityMap.get(key) or Activity_Information_Table.get_data(key)
        if row:
            copied=dict(row);copied.update(Activity_Start_Time_TimeStamp=0,Activity_End_Time_TimeStamp=4102444800)
            gg.activityData.activityMap[key]=copied
        else:
            gg.activityData.activityMap[key]={'Activity_ID':key,'Activity_Start_Time_TimeStamp':0,'Activity_End_Time_TimeStamp':4102444800}
        coin=Spin_Basic_Table.get_var(key,'Spin_Coin')
        if coin:
            tokens.setdefault(str(coin),0)
            gg.avatarData.money[coin]=load_profile().get('local_wallet',{}).get(str(coin),tokens[str(coin)])
    save_profile()
    original=type(gg.activityData).check_is_in_activity_time
    gg.activityData.check_is_in_activity_time=lambda key:True if key in enabled else original(gg.activityData,key)
    original_timestamp=type(gg.activityData).get_activity_timestamp
    gg.activityData.get_activity_timestamp=lambda key:(0,4102444800) if key in enabled else original_timestamp(gg.activityData,key)
    if hasattr(gg.activityData,'get_activity_time_format_str'):
        original_time_str=type(gg.activityData).get_activity_time_format_str
        gg.activityData.get_activity_time_format_str=lambda key:__import__('zuzong_vi').t('Vĩnh viễn','Permanent') if key in enabled else original_time_str(gg.activityData,key)
    from common.Enum import EActivity
    order_pref={8201:0,8202:1,8302:2,8402:3,7004:4,2013:5,2015:6,4108:7}
    manager.activity_ids=sorted([key for key in enabled if key in gg.activityData.activityMap],key=lambda key:(order_pref.get(key,99),key))
    manager.dirty=False
    ids=list(manager.activity_ids)
    manager.get_activity_ids=lambda:list(ids)
    attempt('lobby banner carousel',install_lobby_banners,enabled)
    ParticleEngineDataMgr.req_draw=local_draw
    ParticleEngineDataMgr.get_token_num=lambda m:__import__('zuzong_progression_ui').service().item_count(m.money_id)
    # Some retired CDN movie files are absent. Keep the native animation and
    # use its own completion path if no end event arrives within 15 seconds.
    from ue_ui.ui_system.Activity.EpicDraw.EpicDrawAnim import Canvas as DrawAnim
    if not hasattr(DrawAnim,'_zuzong_original_open'):
        DrawAnim._zuzong_original_open=DrawAnim.on_open
        DrawAnim._zuzong_original_end=DrawAnim.on_media_endreached
    def end_animation(view):
        if getattr(view,'_zuzong_finished',False):return
        view._zuzong_finished=True
        DrawAnim._zuzong_original_end(view)
    def open_animation(view):
        view._zuzong_finished=False
        # Zuzong authorized skipping the retired movie; finish via the original reward event.
        def timeout(delta):
            if not getattr(view,'_zuzong_finished',False):attempt('draw movie completion',end_animation,view)
            return False
        schedule_ticker(timeout,0.05)
    DrawAnim.on_open=open_animation
    DrawAnim.on_media_endreached=end_animation
    from ue_ui.ui_system.Lottery.LotteryCollectionV2 import Canvas
    from unreal_engine.classes import WidgetLayoutLibrary
    def select(canvas,activity_id):
        if activity_id not in enabled:
            gg.ui.show_tips('Vòng quay này hiện chưa có đủ tài nguyên cục bộ.')
            return
        try:
            import zuzong_progression_ui as progression
            progression.publish_lotteries()
        except Exception:pass
        if canvas._cur_panel_py is not None:
            attempt('deactivate lottery',canvas._cur_panel_py.on_deactivate)
        gg.activityData.request_incubator_lock=False
        gg.WaitTips.close()
        panel=canvas.activity_panels.get(activity_id)
        if panel is None:
            attempt('create native lottery '+str(activity_id),canvas._Canvas__init_activity_view,activity_id)
        else:
            canvas.uobject.ActivitySwitcher.SetActiveWidgetIndex(canvas.activity_index[activity_id])
            attempt('activate lottery',panel.on_activate)
            canvas._cur_panel_py=panel
        attempt('lottery coins',canvas.refresh_coin,activity_id)
        try:
            uslot=WidgetLayoutLibrary.SlotAsCanvasSlot(canvas.uobject.Black)
            if uslot is not None:
                uslot.call_function('SetZOrder',LotteryManager().get_activity_left_black_zorder(activity_id))
        except Exception:pass
        try:
            if canvas.uobject.has_property('Date'):
                canvas.uobject.Date.set_text(__import__('zuzong_vi').t('Sự kiện Vĩnh viễn','Permanent Event'))
        except Exception:pass
    Canvas.on_listview_selection_changed=select
    log('V21 local original lottery entries='+str(ids)+' particle='+str(EActivity.ParticleEngine))

def disable_local_ad_tracking():
    """Disable the original ad-attribution boundary, keeping gameplay/store events."""
    from sdks import AdsTrackSDK,UniSDK
    from common.Event import Event
    from common.EventCenter import EventCenter
    AdsTrackSDK.check_ads_track_enable=lambda:False
    UniSDK.track_custom_event=lambda *args,**kwargs:None
    if not hasattr(EventCenter,'_zuzong_native_ad_event_dispatch'):
        EventCenter._zuzong_native_ad_event_dispatch=EventCenter.do_event
        def dispatch(cls,maincmd,subcmd,*params):
            if maincmd==Event.UniSDKEvent and subcmd==Event.UniSDKEvent_Ads_Trace_Event:return
            return cls._zuzong_native_ad_event_dispatch(maincmd,subcmd,*params)
        EventCenter.do_event=classmethod(dispatch)
    log('V14 ad attribution disabled; original shop/lottery/activity events retained')



# ===== V3.2: Native Bomb AI Anti-Corner-Stuck Controller, Offline Shooting Practice, Native VI/EN Language =====

def _v32_vec_dist2d(a,b):
    dx=float(a[0])-float(b[0]);dy=float(a[1])-float(b[1])
    return (dx*dx+dy*dy)**0.5

def _v32_pick_bomb_nav_target(world,nav_cdo,loc,team_id,starts,planted_loc,human_loc):
    import random
    extent=ue.FVector(500.0,500.0,500.0) if hasattr(ue,'FVector') else None
    candidates=[]
    if planted_loc is not None:
        candidates.append(planted_loc)
    opp_starts=[s for s in starts if s.has_property('TeamIndex') and int(s.get_property('TeamIndex'))!=(int(team_id or 1)-1)]
    pool_starts=opp_starts or starts
    if pool_starts:
        random.shuffle(pool_starts)
        for sp in pool_starts[:3]:
            try:
                sl=sp.get_actor_location()
                candidates.append((float(sl.x),float(sl.y),float(sl.z)))
            except Exception:
                pass
    # Prefer a NavMesh-projected waypoint at least 450 uu away from the stuck corner
    for cand in candidates:
        try:
            if _v32_vec_dist2d(loc,cand)<450.0:continue
            pt=ue.FVector(float(cand[0]),float(cand[1]),float(cand[2]))
            res=nav_cdo.K2_ProjectPointToNavigation(WorldContextObject=world,Point=pt,QueryExtent=extent) if extent is not None else nav_cdo.K2_ProjectPointToNavigation(WorldContextObject=world,Point=pt)
            if isinstance(res,(tuple,list)) and len(res)>=2 and res[0] and res[1] is not None:
                return res[1]
        except Exception:
            continue
    # Fallback: random navigable point 700-1800 uu away
    origin=ue.FVector(float(loc[0]),float(loc[1]),float(loc[2]))
    for radius in (1400.0,900.0,550.0):
        try:
            if 'K2_GetRandomLocationInNavigableRadius' in nav_cdo.functions():
                res=nav_cdo.K2_GetRandomLocationInNavigableRadius(WorldContextObject=world,Origin=origin,Radius=radius)
                if isinstance(res,(tuple,list)) and len(res)>=2 and res[0] and res[1] is not None:
                    p=res[1]
                    if _v32_vec_dist2d(loc,(p.x,p.y,p.z))>=260.0:
                        return p
        except Exception:
            continue
    return None


_v37_bot_weapon_state={}
_v37_glow_state={}
_v37_setting_sync_state={}

def _v34_target_bot_profile(profile=None,room_mode=None):
    """V3.7 Bot Difficulty Curve:
    - Casual / Normal / Bot / Custom modes:
      * Easy (1): Native gentle bot (AILevel=3, strength_control=True, NO custom combat ticker).
      * Normal (2): 100% untouched original native bot (NO GameMode override, NO custom combat ticker).
      * Hard (3): Fixed upgraded custom bot (AILevel=24, strength_control=False, boost_enabled=True).
    - Ranked mode:
      * Bronze III..I (rank_id 98..100): Reduced to normal original native bot (NO custom combat ticker!).
      * Silver III..Eternal (rank_id 101..123): Smooth progressive scaling (AILevel 12..28) with fixed combat AI.
    """
    if profile is None:
        try:profile=load_profile()
        except Exception:profile={}
    is_custom=bool(profile.get('local_match_custom',False))
    if room_mode is None:
        try:
            import gg
            room_mode=int(getattr(gg.configData,'room_mode',0) or 0)
        except Exception:
            room_mode=0
    is_rank=(not is_custom) and (int(room_mode or 0)==5 or profile.get('selected_front_mode')==10006)
    if not is_rank:
        cdiff=int(profile.get('casual_bot_difficulty',2) or 2)
        if cdiff not in (1,2,3):cdiff=2
        if cdiff==1:
            return {
                'is_rank':False,'casual_diff':1,'boost_enabled':False,'apply_gamemode_level':True,
                'strength_control':True,'rank_id':0,'ai_level':3,
                'close_range_uu':0.0,'aim_range_uu':0.0,
                'hs_rate':0.0,'track_blend':0.0,'close_blend':0.0,
                'offset_angle':2.2,'aim_wait':0.35,'jitter_uu':20.0,'hesitate':True,
            }
        if cdiff==3:
            return {
                'is_rank':False,'casual_diff':3,'boost_enabled':True,'apply_gamemode_level':True,
                'strength_control':False,'rank_id':0,'ai_level':24,
                'close_range_uu':1350.0,'aim_range_uu':2900.0,
                'hs_rate':0.42,'track_blend':0.76,'close_blend':0.88,
                'offset_angle':0.42,'aim_wait':0.09,'jitter_uu':5.0,'hesitate':False,
            }
        return {
            'is_rank':False,'casual_diff':2,'boost_enabled':False,'apply_gamemode_level':False,
            'strength_control':True,'rank_id':0,'ai_level':0,
            'close_range_uu':0.0,'aim_range_uu':0.0,
            'hs_rate':0.0,'track_blend':0.0,'close_blend':0.0,
            'offset_angle':2.0,'aim_wait':0.30,'jitter_uu':18.0,'hesitate':True,
        }
    rank_id=max(98,min(123,int((profile.get('rank_v34') or {}).get('rank',98) or 98)))
    if rank_id<=100:
        # V3.7: Ranked Bronze III/II/I uses normal original native bot (no custom combat override!)
        return {
            'is_rank':True,'casual_diff':0,'boost_enabled':False,'apply_gamemode_level':False,
            'strength_control':True,'rank_id':rank_id,'ai_level':0,
            'close_range_uu':0.0,'aim_range_uu':0.0,
            'hs_rate':0.0,'track_blend':0.0,'close_blend':0.0,
            'offset_angle':2.0,'aim_wait':0.30,'jitter_uu':18.0,'hesitate':True,
        }
    t=(rank_id-101)/22.0
    ai_lvl=int(round(12+16*t))
    hs_rate=round(0.14+0.54*t,3)
    blend=round(0.36+0.50*t,3)
    c_blend=round(0.52+0.42*t,3)
    off_ang=round(1.40-1.18*t,3)
    await_t=round(0.22-0.17*t,3)
    jit=round(11.0-8.8*t,2)
    aim_r=round(1900.0+1500.0*t,1)
    close_r=round(950.0+550.0*t,1)
    return {
        'is_rank':True,'casual_diff':0,'boost_enabled':True,'apply_gamemode_level':True,
        'strength_control':False,'rank_id':rank_id,'ai_level':ai_lvl,
        'close_range_uu':close_r,'aim_range_uu':aim_r,
        'hs_rate':hs_rate,'track_blend':blend,'close_blend':c_blend,
        'offset_angle':off_ang,'aim_wait':await_t,'jitter_uu':jit,
        'hesitate':(rank_id<106),
    }


def _v34_configure_gamemode_ai_difficulty(mode,bot_prof):
    """V3.7: Apply GameMode AI difficulty for Easy (Lv.3), Hard (Lv.24), Ranked Silver+ (Lv.12..28); keep Normal & Bronze untouched."""
    if mode is None:return
    if not bot_prof.get('apply_gamemode_level'):
        log('V3.7 Normal/Bronze mode: keeping original native bot difficulty untouched rank=%s rank_id=%s casual_diff=%s'%(
            bot_prof.get('is_rank'),bot_prof.get('rank_id'),bot_prof.get('casual_diff',0)))
        return
    lvl=int(bot_prof['ai_level'])
    str_ctrl=bool(bot_prof.get('strength_control',False))
    touched=[]
    try:
        for comp in mode.get_actor_components():
            cname=comp.get_class().get_name()
            if comp.has_property('AILevel'):
                try:
                    comp.set_property('AILevel',lvl)
                    touched.append(cname+'.AILevel=%d'%lvl)
                except Exception:pass
            if comp.has_property('DefaultAITakeOverLevel'):
                try:
                    comp.set_property('DefaultAITakeOverLevel',lvl)
                    touched.append(cname+'.DefaultAITakeOverLevel=%d'%lvl)
                except Exception:pass
            if comp.has_property('bOpenAIStrengthControl'):
                try:
                    comp.set_property('bOpenAIStrengthControl',str_ctrl)
                    touched.append(cname+'.bOpenAIStrengthControl=%s'%str_ctrl)
                except Exception:pass
    except Exception:
        pass
    log('V3.7 GameMode AI difficulty applied rank=%s casual_diff=%s rank_id=%s level=%s str_ctrl=%s hs=%.2f touched=%s'%(
        bot_prof.get('is_rank'),bot_prof.get('casual_diff',0),bot_prof.get('rank_id'),lvl,str_ctrl,bot_prof.get('hs_rate',0.0),touched))


def _v37_enforce_easy_bot_level(lvl=3):
    """V3.7: Gently sync Common_AILevel on Casual Easy controllers without any custom combat ticker."""
    gen=_match_init_generation
    tries=[0]
    def _once(delta):
        if gen!=_match_init_generation or tries[0]>=3:return False
        tries[0]+=1
        try:
            import gg
            if not gg.configData.get_is_in_gameplay():return False
            world=gg.game.uobject.get_world()
            if world is None:return False
            for act in list(world.all_actors()):
                if 'AIController' not in act.get_class().get_name():continue
                bb=act.get_property('Blackboard') if act.has_property('Blackboard') else None
                if bb is not None and 'SetValueAsInt' in bb.functions():
                    try:bb.SetValueAsInt('Common_AILevel',int(lvl))
                    except Exception:pass
        except Exception:pass
        return tries[0]<3
    if hasattr(ue,'add_ticker'):
        schedule_ticker(_once,2.0)


def _v34_wrap_deg(deg):
    while deg>180.0:deg-=360.0
    while deg<-180.0:deg+=360.0
    return deg


def _v34_pawn_team_id(pawn):
    if pawn is None:return None
    try:
        ps=pawn.get_property('PlayerState') if pawn.has_property('PlayerState') else None
        if ps is not None:
            for comp in ps.get_actor_components():
                if comp.has_property('TeamInfo'):
                    ti=comp.get_property('TeamInfo')
                    if ti is not None and ti.has_property('PrivatedInfo'):
                        priv=ti.get_property('PrivatedInfo')
                        if priv is not None and priv.has_property('TeamID'):
                            tid=int(priv.get_property('TeamID'))
                            if tid>0:return tid
                if comp.has_property('TeamID'):
                    tid=int(comp.get_property('TeamID'))
                    if tid>0:return tid
            if ps.has_property('ServerTeamId'):
                return int(ps.get_property('ServerTeamId'))+1
    except Exception:
        pass
    return None


def _v34_target_aim_point(enemy,aim_head,jitter_uu):
    eloc=enemy.get_actor_location()
    tx,ty,tz=float(eloc.x),float(eloc.y),float(eloc.z)
    if aim_head:
        got_socket=False
        try:
            mesh=enemy.get_property('Mesh') if enemy.has_property('Mesh') else None
            if mesh is not None and 'GetSocketLocation' in mesh.functions():
                for sname in ('head','Bip001-Head','Head','head_socket'):
                    try:
                        if 'DoesSocketExist' not in mesh.functions() or mesh.DoesSocketExist(sname):
                            sl=mesh.GetSocketLocation(sname)
                            if sl is not None and abs(float(sl.z)-tz)<120.0:
                                tx,ty,tz=float(sl.x),float(sl.y),float(sl.z)+2.0
                                got_socket=True;break
                    except Exception:
                        continue
        except Exception:
            pass
        if not got_socket:
            tz+=62.0
    else:
        tz+=32.0
    if jitter_uu>0.0:
        tx+=random.uniform(-jitter_uu,jitter_uu)
        ty+=random.uniform(-jitter_uu,jitter_uu)
        tz+=random.uniform(-jitter_uu*0.5,jitter_uu*0.5)
    return tx,ty,tz


def _v37_is_firearm_id(inv_id):
    return 201000000<=int(inv_id or 0)<=206999999


def _v37_is_firearm_item(item):
    if item is None:return False
    try:
        if 'GetInvID' in item.functions():
            return _v37_is_firearm_id(int(item.GetInvID()))
    except Exception:pass
    return False


def _v37_item_has_ammo(item):
    if item is None:return False
    try:
        fns=item.functions()
        clip=int(item.GetClipAmmoCount()) if 'GetClipAmmoCount' in fns else 1
        spare=int(item.GetSpareAmmoCount()) if 'GetSpareAmmoCount' in fns else 0
        return (clip+spare)>0
    except Exception:
        return True


def _v37_pick_best_firearm(pawn,inv_mgr):
    """Select the bot's best firearm from PlayerState.CacheInventories (loaded rifles > LMG > SMG > SR > SG > pistol)."""
    candidates=[]
    try:
        ps=pawn.get_property('PlayerState') if pawn.has_property('PlayerState') else None
        if ps is not None:
            for sc in ps.get_actor_components():
                if not sc.has_property('CacheInventories'):continue
                for it in (sc.get_property('CacheInventories') or ()):
                    if it is None or not _v37_is_firearm_item(it):continue
                    inv_id=int(it.GetInvID())
                    cat=inv_id//1000000
                    base_score={201:60,203:55,205:50,202:45,204:40,206:30}.get(cat,20)
                    score=base_score+(100 if _v37_item_has_ammo(it) else 0)
                    candidates.append((score,inv_id,it))
    except Exception:pass
    if candidates:
        candidates.sort(key=lambda r:(r[0],r[1]),reverse=True)
        return candidates[0][2]
    if inv_mgr is not None:
        for fn in ('GetLastInventory','GetQuickSwitchWeapon'):
            if fn in inv_mgr.functions():
                try:
                    it=getattr(inv_mgr,fn)()
                    if it is not None and _v37_is_firearm_item(it):
                        return it
                except Exception:pass
    return None


def _v37_switch_bot_to_gun(inv_mgr,ability_sys,best_gun):
    """Cleanly switch a bot back to its firearm and clear any stuck hidden-weapon flag."""
    switched=False
    if inv_mgr is not None and best_gun is not None and 'SwitchToDestInventory' in inv_mgr.functions():
        try:
            inv_mgr.SwitchToDestInventory(best_gun,1.0)
            switched=True
        except Exception:
            try:
                inv_mgr.SwitchToDestInventory(DestInv=best_gun,Rate=1.0)
                switched=True
            except Exception:pass
    if not switched and inv_mgr is not None and 'ClientSwitchInventory' in inv_mgr.functions():
        for slot in (0,1):
            try:
                inv_mgr.ClientSwitchInventory(slot)
                switched=True;break
            except Exception:pass
    if ability_sys is not None and ability_sys.has_property('RepShowOrHideWeapon'):
        try:
            rsh=ability_sys.get_property('RepShowOrHideWeapon')
            plain=native_plain(rsh) if 'native_plain' in globals() else rsh
            if isinstance(plain,dict) and plain.get('bHideWeapon'):
                rsh2=rsh.clone();rsh2.set_field('bHideWeapon',False)
                ability_sys.set_property('RepShowOrHideWeapon',rsh2)
                if 'OnRep_RepShowOrHideWeapon' in ability_sys.functions():
                    ability_sys.OnRep_RepShowOrHideWeapon()
                switched=True
        except Exception:pass
    return switched


def _tick_v37_bot_weapon_guard():
    """V3.7: Rescue weaponless / skill-stuck bots across ALL modes & difficulties without interrupting real skill casts."""
    import gg
    from tables import GameplayMode_Table
    if not gg.configData.get_is_in_gameplay():return 0
    mode_id=gg.trainModeData.current_game_play_mode_id
    alias=GameplayMode_Table.get_var(mode_id,'GameplayModePath')
    if alias not in COMBAT_ALIASES or alias in ('TDMknife','DFknife','TDMskill'):return 0
    world=gg.game.uobject.get_world()
    if world is None or world.get_name() in ('Launch','Default','L_Frontend_Main'):return 0
    gs=world.get_property('GameState')
    if gs is None or not gs.has_property('GameFlowState'):return 0
    _hf2_tick_ai_montages(world,gs)
    if str(gs.get_property('GameFlowState'))!='InProgress':
        _v37_bot_weapon_state.pop('trackers',None)
        return 0
    now=time.time()
    pool_dead={}
    if gs.has_property('GSCharacterPoolStates'):
        for entry in (gs.get_property('GSCharacterPoolStates') or ()):
            ch=entry.get_field('Character')
            if ch is not None:
                pool_dead[ch.get_name()]=bool(entry.get_field('bIsDead'))
    trackers=_v37_bot_weapon_state.setdefault('trackers',{})
    recovered=0
    for act in _hf2_native_ai_controllers(world):
        try:
            if 'AIController' not in act.get_class().get_name():continue
            pawn=act.get_property('Pawn') if act.has_property('Pawn') else None
            if pawn is None:continue
            if 'IsInPool' in pawn.functions() and pawn.IsInPool():continue
            if pool_dead.get(pawn.get_name(),False):continue
            if pawn.has_property('bIsDead') and pawn.get_property('bIsDead'):continue
            inv_mgr=next((c for c in pawn.get_actor_components() if c.has_property('CurrentInventory')),None)
            if inv_mgr is None:continue
            cur_inv=inv_mgr.get_property('CurrentInventory')
            cur_id=int(cur_inv.GetInvID()) if (cur_inv is not None and 'GetInvID' in cur_inv.functions()) else 0
            ab=next((c for c in pawn.get_actor_components() if c.has_property('RepShowOrHideWeapon') or 'GetAllTagDebugString' in c.functions()),None)
            tags=str(ab.GetAllTagDebugString() or '').lower() if (ab is not None and 'GetAllTagDebugString' in ab.functions()) else ''
            bb=act.get_property('Blackboard') if act.has_property('Blackboard') else None
            beh_bm=0;has_enemy=False
            if bb is not None:
                try:
                    if 'GetValueAsEnum' in bb.functions():beh_bm=int(bb.GetValueAsEnum('BehaviorBM') or 0)
                    if 'GetValueAsObject' in bb.functions():
                        has_enemy=any(_v39_visible_enemy(act,bb.GetValueAsObject(_k)) for _k in ('Common_FindEnemy','Common_AttackTarget'))
                except Exception:pass
            cname=act.get_name()
            _round=int(gs.get_property('CurrentRound')) if gs.has_property('CurrentRound') else 0
            _owner=(world.get_name(),pawn.get_name(),_round)
            if trackers.get(cname,{}).get('owner')!=_owner:
                trackers[cname]={'owner':_owner,'bad_since':0.0,'hide_since':0.0,'last_fix':0.0}
            tr=trackers[cname]
            # Never interrupt active C4 planting / defusing!
            if beh_bm==1 and (cur_id in (208000001,209000001) or 'c4' in tags):
                tr['bad_since']=0.0;continue
            if 'skill.cast' in tags:
                _v39_cancel_stalled_cast(pawn,ab,tr,now,tags)
                tr['bad_since']=0.0;continue
            tr.pop('cast_watch',None)
            if any(_t in tags for _t in ('skill.active','ult.active','drone','mapcast','state.reload','state.disarm','c4.')):
                tr['bad_since']=0.0;tr['hide_since']=0.0;continue
            # Case 1: Holding a firearm with ammo -> check only stuck bHideWeapon
            if _v37_is_firearm_id(cur_id):
                if not _v37_item_has_ammo(cur_inv):
                    alt=_v37_pick_best_firearm(pawn,inv_mgr)
                    if alt is not None and alt!=cur_inv and _v37_item_has_ammo(alt) and (now-tr['last_fix'])>=2.0:
                        if _v37_switch_bot_to_gun(inv_mgr,ab,alt):
                            tr['last_fix']=now;tr['bad_since']=0.0;recovered+=1
                            continue
                tr['bad_since']=0.0
                if ab is not None and ab.has_property('RepShowOrHideWeapon') and 'skill.cast' not in tags:
                    try:
                        plain=native_plain(ab.get_property('RepShowOrHideWeapon')) if 'native_plain' in globals() else {}
                        if isinstance(plain,dict) and plain.get('bHideWeapon'):
                            if tr['hide_since']<=0.0:tr['hide_since']=now
                            elif (now-tr['hide_since'])>=2.0 and (now-tr['last_fix'])>=2.0:
                                _v37_switch_bot_to_gun(inv_mgr,ab,cur_inv)
                                tr['hide_since']=0.0;tr['last_fix']=now;recovered+=1
                        else:tr['hide_since']=0.0
                    except Exception:pass
                continue
            # Case 2: Empty hands (cur_inv is None), stuck skill item (50xxxxxx), or knife in active combat
            tr['hide_since']=0.0
            in_combat=(beh_bm==5 or has_enemy)
            is_knife=(207000000<=cur_id<=207999999)
            if cur_inv is None:
                thresh=1.5
            elif is_knife:
                thresh=1.5 if in_combat else 6.0
            else:
                # Holding skill item / utility: allow brief normal cast, rescue stuck skill-hold!
                thresh=2.0 if in_combat else 5.0
            if tr['bad_since']<=0.0:
                tr['bad_since']=now
                continue
            if (now-tr['bad_since'])<thresh or (now-tr['last_fix'])<2.0:
                continue
            best_gun=_v37_pick_best_firearm(pawn,inv_mgr)
            if best_gun is not None and _v37_switch_bot_to_gun(inv_mgr,ab,best_gun):
                tr['bad_since']=0.0;tr['last_fix']=now;recovered+=1
                _v37_bot_weapon_state['recoveries']=int(_v37_bot_weapon_state.get('recoveries',0))+1
                if _v37_bot_weapon_state['recoveries']<=12:
                    log('V3.7 bot weapon recovery ctrl=%s from=%s to=%s combat=%s'%(
                        cname[-6:],cur_id,int(best_gun.GetInvID()) if 'GetInvID' in best_gun.functions() else 0,in_combat))
        except Exception:
            continue
    return recovered


def _v34_tune_bot_blackboard(ctrl,bb,bot_prof,aim_head):
    """V3.7: Tune AI level & aiming params cleanly WITHOUT overwriting NextShootResult (prevents BT shooting conflicts!)."""
    lvl=int(bot_prof['ai_level'])
    if bb is not None:
        fns=bb.functions()
        if 'SetValueAsInt' in fns:
            try:bb.SetValueAsInt('Common_AILevel',lvl)
            except Exception:pass
        if 'SetValueAsBool' in fns:
            try:bb.SetValueAsBool('Fire_Is_Hesitate',bool(bot_prof.get('hesitate',False)))
            except Exception:pass
        if 'SetValueAsFloat' in fns:
            try:bb.SetValueAsFloat('Fire_Fire_Offset_angle',float(bot_prof['offset_angle']))
            except Exception:pass
        if 'SetValueAsName' in fns:
            try:bb.SetValueAsName('Fire_Fire_Aim_BoneName','head' if aim_head else 'spine_03')
            except Exception:pass
        if 'SetValueAsVector' in fns and hasattr(ue,'FVector'):
            try:bb.SetValueAsVector('Fire_Fire_Aim_Offset',ue.FVector(0.0,0.0,0.0))
            except Exception:pass
    cname=ctrl.get_name()
    if cname not in _v34_bot_state.get('tuned_ctrls',set()):
        _v34_bot_state.setdefault('tuned_ctrls',set()).add(cname)
        try:
            for comp in ctrl.get_actor_components():
                for pname in ('AILevel','CurrentAILevel','TakeOverAILevel'):
                    if comp.has_property(pname):
                        try:comp.set_property(pname,lvl)
                        except Exception:pass
                if comp.has_property('AimingParams') or comp.has_property('FireAimingParams'):
                    ap_name='AimingParams' if comp.has_property('AimingParams') else 'FireAimingParams'
                    try:
                        ap=comp.get_property(ap_name)
                        if ap is not None and hasattr(ap,'clone') and hasattr(ap,'set_field'):
                            ap2=ap.clone()
                            for fld,val in (('IgnoreHeadDamage',False),('AimWaitTime',float(bot_prof['aim_wait'])),
                                            ('FireAimWaitTime',float(bot_prof['aim_wait'])),
                                            ('XAxis_Offset_Angle',float(bot_prof['offset_angle'])),
                                            ('YAxis_Offset_Angle',float(bot_prof['offset_angle']))):
                                if fld in ap2.fields():ap2.set_field(fld,val)
                            comp.set_property(ap_name,ap2)
                    except Exception:pass
        except Exception:
            pass


def _tick_v34_bot_combat_upgrade():
    """V3.7: Fixed custom combat upgrade (ONLY runs on Casual Hard & Ranked Silver+).
    - Never overwrites NextShootResult or locks Gameplay Focus (K2_SetFocus/K2_SetFocalPoint).
    - Never hijacks rotation while casting a skill, reloading, holding non-firearm, or planting/defusing C4.
    - Equal upgrades for BOTH Team 1 teammates and Team 2 enemies.
    """
    import gg,math
    from tables import GameplayMode_Table
    if not gg.configData.get_is_in_gameplay():return False
    mode_id=gg.trainModeData.current_game_play_mode_id
    alias=GameplayMode_Table.get_var(mode_id,'GameplayModePath')
    if alias not in COMBAT_ALIASES:return False
    world=gg.game.uobject.get_world()
    if world is None or world.get_name() in ('Launch','Default','L_Frontend_Main'):return False
    gs=world.get_property('GameState')
    if gs is None or not gs.has_property('GameFlowState'):return True
    if str(gs.get_property('GameFlowState'))!='InProgress':
        return True
    bot_prof=_v34_target_bot_profile()
    if not bot_prof.get('boost_enabled'):return False
    now=time.time()
    pool_dead={}
    if gs.has_property('GSCharacterPoolStates'):
        for entry in (gs.get_property('GSCharacterPoolStates') or ()):
            ch=entry.get_field('Character')
            if ch is not None:
                pool_dead[ch.get_name()]=bool(entry.get_field('bIsDead'))
    controllers=[]
    alive_pawns=[]
    for act in _hf2_native_combat_actors(world,gs):
        try:
            cn=act.get_class().get_name()
            if 'AIController' in cn:
                controllers.append(act)
            elif cn.startswith('BP_Hero'):
                if 'IsInPool' in act.functions() and act.IsInPool():continue
                if pool_dead.get(act.get_name(),False):continue
                if act.has_property('bIsDead') and act.get_property('bIsDead'):continue
                tid=_v34_pawn_team_id(act)
                aloc=act.get_actor_location()
                alive_pawns.append((act,tid,float(aloc.x),float(aloc.y),float(aloc.z)))
        except Exception:
            continue
    if not controllers or len(alive_pawns)<2:
        return True
    ffa=len({t for _,t,_,_,_ in alive_pawns if t is not None})>2
    aim_r2=bot_prof['aim_range_uu']*bot_prof['aim_range_uu']
    close_r=bot_prof['close_range_uu']
    hs_windows=_v34_bot_state.setdefault('hs_windows',{})
    tracked_cnt=0;hs_cnt=0;active_bots=0
    has_frot=hasattr(ue,'FRotator')
    for ctrl in controllers:
        try:
            pawn=ctrl.get_property('Pawn') if ctrl.has_property('Pawn') else None
            if pawn is None:continue
            if 'IsInPool' in pawn.functions() and pawn.IsInPool():continue
            if pool_dead.get(pawn.get_name(),False):continue
            active_bots+=1
            cname=ctrl.get_name()
            # Clear stale focus pointing at a dead/pooled actor so BT navigation/skills never jam
            if 'GetFocusActor' in ctrl.functions() and 'K2_ClearFocus' in ctrl.functions():
                try:
                    fa=ctrl.GetFocusActor()
                    if fa is not None and (pool_dead.get(fa.get_name(),False) or ('IsInPool' in fa.functions() and fa.IsInPool())):
                        ctrl.K2_ClearFocus()
                except Exception:pass
            hw=hs_windows.get(cname)
            if hw is None or now>=hw[1]:
                aim_head=random.random()<bot_prof['hs_rate']
                hs_windows[cname]=(aim_head,now+random.uniform(0.50,0.85))
            else:
                aim_head=hw[0]
            if aim_head:hs_cnt+=1
            bb=ctrl.get_property('Blackboard') if ctrl.has_property('Blackboard') else None
            _v34_tune_bot_blackboard(ctrl,bb,bot_prof,aim_head)

            # V3.7: NEVER hijack aim while bot is planting/defusing C4, preparing, casting a skill, reloading, or without a firearm!
            beh_bm=0
            if bb is not None and 'GetValueAsEnum' in bb.functions():
                try:beh_bm=int(bb.GetValueAsEnum('BehaviorBM') or 0)
                except Exception:beh_bm=0
            if beh_bm in (1,8):
                continue
            inv_mgr=next((c for c in pawn.get_actor_components() if c.has_property('CurrentInventory')),None)
            cur_inv=inv_mgr.get_property('CurrentInventory') if inv_mgr is not None else None
            if not _v37_is_firearm_item(cur_inv):
                continue
            ab=next((c for c in pawn.get_actor_components() if 'GetAllTagDebugString' in c.functions()),None)
            if ab is not None:
                try:
                    tstr=str(ab.GetAllTagDebugString() or '').lower()
                    if any(tok in tstr for tok in ('skill.cast','state.disarm','state.reload','c4.')):
                        continue
                except Exception:pass

            my_tid=_v34_pawn_team_id(pawn)
            bloc=pawn.get_actor_location()
            bx,by,bz=float(bloc.x),float(bloc.y),float(bloc.z)
            best_enemy=None;best_d2=aim_r2
            has_los='LineOfSightTo' in ctrl.functions()
            if not has_los:continue
            for epawn,etid,ex,ey,ez in alive_pawns:
                if epawn==pawn:continue
                if (not ffa) and my_tid is not None and etid is not None and my_tid==etid:continue
                dx=ex-bx;dy=ey-by;dz=ez-bz
                d2=dx*dx+dy*dy+dz*dz
                if d2>=best_d2 or d2<9.0:continue
                if has_los:
                    try:
                        if not ctrl.LineOfSightTo(epawn):continue
                    except Exception:
                        continue
                best_d2=d2;best_enemy=epawn
            if best_enemy is None:
                continue
            tracked_cnt+=1
            dist=math.sqrt(best_d2)
            eff_jit=bot_prof['jitter_uu']*(0.45 if dist<close_r else 1.0)
            tx,ty,tz=_v34_target_aim_point(best_enemy,aim_head,eff_jit)
            ex0,ey0,ez0=bx,by,bz+60.0
            ddx=tx-ex0;ddy=ty-ey0;ddz=tz-ez0
            horiz=max(1.0,math.sqrt(ddx*ddx+ddy*ddy))
            want_yaw=math.degrees(math.atan2(ddy,ddx))
            want_pitch=max(-65.0,min(65.0,math.degrees(math.atan2(ddz,horiz))))
            if has_frot and 'GetControlRotation' in ctrl.functions() and 'SetControlRotation' in ctrl.functions():
                try:
                    cur=ctrl.GetControlRotation()
                    cyaw=float(cur.yaw);cpitch=float(cur.pitch)
                    blend=bot_prof['close_blend'] if dist<close_r else bot_prof['track_blend']
                    nyaw=_v34_wrap_deg(cyaw+_v34_wrap_deg(want_yaw-cyaw)*blend)
                    npitch=max(-65.0,min(65.0,cpitch+(want_pitch-cpitch)*blend))
                    ctrl.SetControlRotation(ue.FRotator(0.0,npitch,nyaw))
                except Exception:pass
        except Exception:
            continue
    last_log=_v34_bot_state.get('last_log',0.0)
    if now-last_log>=15.0:
        _v34_bot_state['last_log']=now
        log('V3.7 bot combat tick active=%d los_tracked=%d hs_windows=%d ai_level=%d rank=%s'%(
            active_bots,tracked_cnt,hs_cnt,bot_prof['ai_level'],bot_prof['is_rank']))
    return True


def _start_v34_bot_combat_ticker():
    gen=_match_init_generation
    if _v34_bot_state.get('ticker_gen')==gen:
        return
    _v34_bot_state['ticker_gen']=gen
    def _runner(delta):
        if gen!=_match_init_generation or _boot_target!='match':
            return False
        try:
            return bool(_tick_v34_bot_combat_upgrade())
        except Exception:
            return True
    schedule_ticker(_runner,0.10)


def _v39_resolve_map_pair(mode_id,map_id):
    """Civic City 10004 is the legacy RavenTown variant, replaced by 10018."""
    from tables import MapEntry_Table,SceneEntry_Table
    row=MapEntry_Table.get_data(map_id) or {}
    if row.get('SceneID')!=10004:return mode_id,map_id
    scene=SceneEntry_Table.get_data(10018) or {}
    path=scene.get('SceneMainPath')
    if not path or not ue.is_package_exist(path.split('.')[0]):return mode_id,map_id
    for candidate,data in MapEntry_Table.get_all().items():
        if data.get('SceneID')==10018 and data.get('GameplayModeID')==mode_id:
            return mode_id,candidate
    return mode_id,map_id

def _v39_cancel_stalled_cast(pawn,ability,tr,now,tags):
    # Let real casts finish. Only a stationary, unchanged targeting state that
    # outlives 20 seconds may receive the engine's normal target-cancel action.
    if any(t in tags for t in ('drone','mapcast','ult.active','skill.active','plant','defuse','disarm')):
        tr.pop('cast_watch',None);return False
    v=pawn.get_actor_location();loc=(float(v.x),float(v.y),float(v.z))
    cast_key=tuple(sorted(t.strip() for t in tags.split(',') if t.strip().startswith(('skill.','ult.'))))
    watch=tr.get('cast_watch')
    if watch is None or watch.get('cast_key')!=cast_key or _v32_vec_dist2d(watch['origin'],loc)>180.0:
        tr['cast_watch']={'origin':loc,'since':now,'cancel_at':0.0,'cast_key':cast_key};return False
    if now-watch['since']<20.0 or now-watch['cancel_at']<8.0:return False
    if _hf1_try_free_stalled_turret(pawn,ability,watch,now,tags):return True
    if _hf1_turret_can_walk(pawn,ability,tags):return False
    if ability is None:return False
    # Native AI can leave the input down after activating a deployable (observed
    # GA_Turret, InputID1, ActiveCount1, InputPressed=True for >20s). GetLastSkill
    # is None in that state, so target cancellation cannot finish the release.
    if getattr(ability,'has_property',lambda n:False)('ActivatableAbilities') and 'BP_AbilityLocalInputReleased' in ability.functions():
        container=ability.get_property('ActivatableAbilities')
        released=[]
        cancelled=[]
        snapshots=[]
        for spec in container.get_field('Items'):
            slot=int(spec.get_field('InputID'))
            if not 1<=slot<=3 or int(spec.get_field('ActiveCount'))<=0:continue
            cls=spec.get_field('Ability').get_class().get_name()
            identity=(slot,cls)
            instances=(list(spec.get_field('ReplicatedInstances'))+list(spec.get_field('NonReplicatedInstances'))) if identity in watch.get('released_specs',()) else []
            snapshots.append((identity,bool(spec.get_field('InputPressed')),instances))
        # A native release/cancel can grant/remove abilities and reallocate the
        # spec TArray. Never retain/read its UScriptStruct views across that call.
        for identity,pressed,instances in snapshots:
            slot,cls=identity
            if identity in watch.get('released_specs',()):
                for instance in instances:
                    if 'K2_IsActive' in instance.functions() and instance.K2_IsActive() and 'K2_CancelAbility' in instance.functions():
                        instance.K2_CancelAbility();cancelled.append(identity)
                continue
            if pressed:
                ability.BP_AbilityLocalInputReleased(InputID=slot);released.append(slot)
                watch.setdefault('released_specs',[]).append(identity)
        if cancelled:
            watch['cancel_at']=now
            log('V3.13 native cancel requested for still-stalled released skill '+str(cancelled))
            return True
        if released:
            watch['cancel_at']=now
            log('V3.13 native skill input-release requested slots='+str(released))
            return True
    if 'TargetCancel' not in ability.functions():return False
    # TargetCancel only cancels GAS target selection. The character input path
    # also releases a stuck equipped skill, just like the player's cancel button.
    components=getattr(pawn,'get_actor_components',None)
    if callable(components):
        control=next((c for c in components() if c.get_class().get_name()=='BFCharacterCompInputProcess' and 'CancelAbility' in c.functions()),None)
        if control is not None:control.CancelAbility()
    ability.TargetCancel()
    watch['cancel_at']=now
    log('V3.13 native target-cancel requested for stalled bot cast')
    return True

def _v39_visible_enemy(ctrl, enemy):
    # Missing visibility API must never grant sight through walls.
    if enemy is None or 'LineOfSightTo' not in ctrl.functions():return False
    try:
        if enemy.has_property('bIsDead') and enemy.get_property('bIsDead'):return False
        if 'IsInPool' in enemy.functions() and enemy.IsInPool():return False
        return bool(ctrl.LineOfSightTo(enemy))
    except Exception:return False


def _v39_complete_path(nav,world,ctrl,start,end):
    if 'FindPathToLocationSynchronously' not in nav.functions():return None
    try:
        args=dict(WorldContextObject=world,PathStart=start,PathEnd=end,PathfindingContext=ctrl)
        if ctrl.has_property('DefaultNavigationFilterClass'):
            args['FilterClass']=ctrl.get_property('DefaultNavigationFilterClass')
        path=nav.FindPathToLocationSynchronously(**args)
        if path is None:return None
        if 'IsValid' not in path.functions() or not path.IsValid():return None
        if 'IsPartial' not in path.functions() or path.IsPartial():return None
        points=path.get_property('PathPoints') if path.has_property('PathPoints') else ()
        return path if len(points)>=2 else None
    except Exception:return None


def _v39_reachable_escape(nav,world,ctrl,loc):
    # A projected point alone is not proof of a connected route. Query reachability
    # with the controller's own filter, then reject partial native paths.
    if 'K2_GetRandomReachablePointInRadius' not in nav.functions():return None
    origin=ue.FVector(*loc)
    for radius in (350.0,650.0,950.0):
        try:
            args=dict(WorldContextObject=world,Origin=origin,Radius=radius)
            if ctrl.has_property('DefaultNavigationFilterClass'):
                args['FilterClass']=ctrl.get_property('DefaultNavigationFilterClass')
            result=nav.K2_GetRandomReachablePointInRadius(**args)
            if not isinstance(result,(tuple,list)) or len(result)<2 or not result[0]:continue
            point=result[1]
            target=(float(point.x),float(point.y),float(point.z))
            if _v32_vec_dist2d(loc,target)<160.0 or abs(target[2]-loc[2])>180.0:continue
            if _v39_complete_path(nav,world,ctrl,origin,point) is not None:return point
        except Exception:continue
    return None


def _v39_release_navigation(tr,reason='finished'):
    pending=tr.pop('pending',None)
    if not pending:return
    ctrl=pending.get('ctrl');brain=pending.get('brain')
    if pending.get('route'):
        metric={'reason':reason,'moved':0.0,'points':len(pending['route']),'index':pending.get('index',0),'at':time.time()}
        try:
            p=ctrl.get_property('Pawn');v=p.get_actor_location()
            metric['moved']=_v32_vec_dist2d(pending['origin'],(v.x,v.y,v.z))
        except Exception:pass
        tr['last_physical_route']=metric
        history=_nav_recovery_state.setdefault('v312_route_results',[])
        history.append(metric)
        if len(history)>64:del history[:-64]
    try:
        if reason not in ('dead_or_pooled','new_round','round_end') and ctrl is not None and 'StopMovement' in ctrl.functions():ctrl.StopMovement()
    finally:
        if pending.get('resume') and brain is not None and not brain.IsComponentTickEnabled():
            brain.SetComponentTickEnabled(True)


def _v39_begin_navigation(ctrl,tr,target,loc,now):
    brain=ctrl.get_property('BrainComponent') if ctrl.has_property('BrainComponent') else None
    required=('IsRunning','IsComponentTickEnabled','SetComponentTickEnabled')
    if brain is None or any(n not in brain.functions() for n in required):return False
    if not brain.IsRunning() or not brain.IsComponentTickEnabled():return False
    tr['pending']={'ctrl':ctrl,'brain':brain,'resume':True,'origin':loc,'target':target,
                   'phase':'stopping','since':now,'deadline':now+5.0}
    try:
        # Preserve the live BT/task lifecycle. StopLogic/StartLogic would abort
        # and recreate tasks around asynchronous move/skill/C4 completion.
        brain.SetComponentTickEnabled(False)
        if 'StopMovement' in ctrl.functions():ctrl.StopMovement()
        return True
    except Exception:
        _v39_release_navigation(tr,'stop_failed');raise


def _v39_tick_navigation(tr,ctrl,loc,now):
    pending=tr.get('pending')
    if not pending:return False
    moved=_v32_vec_dist2d(pending['origin'],loc)
    if moved>=120.0 or now>=pending['deadline']:
        _v39_release_navigation(tr)
        if moved>=120.0:
            tr['recoveries']+=1
            if tr['recoveries']<=4:log('V3.13 owned navigation recovery verified moved=%.0f'%moved)
        tr['anchor']=loc;tr['since']=now
        return True
    if pending['phase']=='stopping':
        if pending['brain'].IsComponentTickEnabled():return True
        request=ctrl.MoveToLocation(Dest=pending['target'],AcceptanceRadius=45.0,bStopOnOverlap=True,
            bUsePathfinding=True,bProjectDestinationToNavigation=True,bCanStrafe=False,bAllowPartialPath=False)
        if int(request)!=2:
            _v39_release_navigation(tr,'request_failed')
            tr['anchor']=loc;tr['since']=now
            return True
        pending['phase']='moving';pending['move_since']=now
    elif now-pending['move_since']>=1.0 and int(ctrl.GetMoveStatus())==0:
        _v39_release_navigation(tr,'move_completed')
        tr['anchor']=loc;tr['since']=now
    return True


def _v39_civic_pathfinding(world):
    # RavenCity's narrow baked routes work with the native centre path. The
    # enhanced follower's 200uu lateral postprocessing pushes paths into corners.
    # Leave actual capsule collision, RVO, filters and all other maps untouched.
    if world.get_name()!='C_RavenCity':return 0
    changed=0
    for ctrl in _hf2_native_ai_controllers(world):
        if 'AIController' not in ctrl.get_class().get_name():continue
        for comp in ctrl.get_actor_components():
            if comp.get_class().get_name()!='BFOffsetPathFollowingComponent':continue
            if comp.has_property('PathPostprocessEnabled') and comp.get_property('PathPostprocessEnabled'):
                comp.set_property('PathPostprocessEnabled',False);changed+=1
            if comp.has_property('Radius') and float(comp.get_property('Radius'))!=0.0:
                comp.set_property('Radius',0.0)
    if changed:log('V3.13 Civic City native centre-path followers configured='+str(changed))
    return changed


def _tick_bomb_ai_unstuck():
    """Recover a failed movement request through native navigation, without teleports."""
    import gg
    from tables import GameplayMode_Table
    if not gg.configData.get_is_in_gameplay():return
    alias=GameplayMode_Table.get_var(gg.trainModeData.current_game_play_mode_id,'GameplayModePath')
    if alias not in COMBAT_ALIASES:return
    world=gg.game.uobject.get_world()
    if world is None:return
    _v39_civic_pathfinding(world)
    gs=world.get_property('GameState')
    if gs is None or not gs.has_property('GameFlowState'):return
    if str(gs.get_property('GameFlowState'))!='InProgress':
        for _tr in list(_bomb_ai_trackers.values()):
            if isinstance(_tr,dict) and _tr.get('pending'):
                try:_v39_release_navigation(_tr,'round_end')
                except Exception:pass
        _bomb_ai_trackers.clear();return
    from unreal_engine.classes import NavigationSystemV1
    nav=NavigationSystemV1.get_cdo()
    now=time.time()
    round_id=int(gs.get_property('CurrentRound')) if gs.has_property('CurrentRound') else 0
    world_key=(world.get_name(),gs.get_name(),round_id)
    actors=list(_hf2_native_ai_controllers(world))
    planted=bool(_hf2_native_planted_c4(world))
    dead={}
    if gs.has_property('GSCharacterPoolStates'):
        for entry in gs.get_property('GSCharacterPoolStates') or ():
            pawn=entry.get_field('Character')
            if pawn is not None:dead[pawn.get_name()]=bool(entry.get_field('bIsDead'))
    controllers=actors
    if world.get_name()=='C_RavenCity':
        controllers=[a for a in actors if 'AIController' in a.get_class().get_name()]
        scheduler=_nav_recovery_state.setdefault('v312_scheduler',{'cursor':0})
        offset=scheduler['cursor']%max(1,len(controllers));scheduler['cursor']+=1
        controllers=controllers[offset:]+controllers[:offset]
    for ctrl in controllers:
        try:
            if 'AIController' not in ctrl.get_class().get_name():continue
            pawn=ctrl.get_property('Pawn') if ctrl.has_property('Pawn') else None
            if pawn is None or dead.get(pawn.get_name(),False) or ('IsInPool' in pawn.functions() and pawn.IsInPool()) or (pawn.has_property('bIsDead') and pawn.get_property('bIsDead')):
                _tr=_bomb_ai_trackers.get(ctrl.get_name(),{})
                if _tr.get('pending'):_v39_release_navigation(_tr,'dead_or_pooled')
                continue
            v=pawn.get_actor_location();loc=(float(v.x),float(v.y),float(v.z))
            key=ctrl.get_name()
            tr=_bomb_ai_trackers.get(key)
            if tr is None or tr.get('world_key')!=world_key:
                if tr and tr.get('pending'):_v39_release_navigation(tr,'new_round')
                _bomb_ai_trackers[key]={'world_key':world_key,'anchor':loc,'since':now,'last_try':0.0,'attempts':0,'recoveries':0}
                continue
            bb=ctrl.get_property('Blackboard') if ctrl.has_property('Blackboard') else None
            ab=next((c for c in pawn.get_actor_components() if 'GetAllTagDebugString' in c.functions()),None)
            tags=str(ab.GetAllTagDebugString() or '').lower() if ab is not None else ''
            # Protect real shooting, casting, planting and defusing, rather than an
            # enum/remembered target that can stay stale after losing sight.
            active=_hf1_navigation_action_active(pawn,ab,tags)
            visible=False
            if bb is not None and 'GetValueAsObject' in bb.functions():
                visible=any(_v39_visible_enemy(ctrl,bb.GetValueAsObject(k)) for k in ('Common_FindEnemy','Common_AttackTarget'))
            if active or visible:
                if tr.get('pending'):_v39_release_navigation(tr,'native_action')
                tr.pop('physical_plan',None)
                tr['anchor']=loc;tr['since']=now;continue
            if _v312_tick_route(tr,ctrl,loc,now):continue
            if _v312_tick_plan(tr,ctrl,loc,now):continue
            if _v39_tick_navigation(tr,ctrl,loc,now):continue
            dist=_v32_vec_dist2d(tr['anchor'],loc)
            if dist>=90.0:
                tr['anchor']=loc;tr['since']=now;continue
            beh=bb.GetValueAsEnum('BehaviorBM') if bb is not None and 'GetValueAsEnum' in bb.functions() else 0
            move_status=int(ctrl.GetMoveStatus()) if 'GetMoveStatus' in ctrl.functions() else 0
            # Guarding an empty site or holding a planted bomb is a valid task.
            # A recovery needs native movement intent, a stranded moving task, or
            # a remembered/peek target; mere lack of displacement is insufficient.
            intent=move_status in (1,2,3) or int(beh) in (2,8,9)
            if int(beh)==3 and not planted:intent=False
            # C4 behavior also includes walking to a site. Protect the native
            # action tags above; a carrier with failed movement still needs help.
            if int(beh)==1:intent=world.get_name()=='C_RavenCity'
            if not intent:
                tr['anchor']=loc;tr['since']=now;continue
            civic=world.get_name()=='C_RavenCity'
            threshold=4.0 if civic else (10.0 if int(beh)!=9 else 15.0)
            if now-tr['since']<threshold or now-tr['last_try']<(5.0 if civic else 10.0):continue
            if civic:
                accepted=_v312_plan_civic(nav,world,ctrl,tr,loc,now)
                if accepted is not None:
                    tr['last_try']=now;tr['attempts']+=1
                continue
            tr['last_try']=now;tr['attempts']+=1
            target=_v39_reachable_escape(nav,world,ctrl,loc)
            if target is None:
                if tr['attempts']<=3:log('V3.13 navigation recovery deferred: no complete path ctrl='+key[-6:])
                continue
            if bb is not None and 'ClearValue' in bb.functions():
                for bkey in ('Common_HoldingPeekNode','Bbk_CrouchRoom','Bbk_DefendPeekPos','Common_TargetBarrier'):
                    try:bb.ClearValue(bkey)
                    except Exception:pass
            if 'MoveToLocation' not in ctrl.functions():continue
            if _v39_begin_navigation(ctrl,tr,target,loc,now) and tr['attempts']<=4:
                log('V3.13 bounded native reroute ctrl=%s state=%s'%(key[-6:],beh))
        except Exception as err:
            _tr=_bomb_ai_trackers.get(ctrl.get_name(),{})
            if _tr.get('pending'):
                try:_v39_release_navigation(_tr,'exception')
                except Exception:pass
            # Log bounded diagnostics instead of silently swallowing API failures.
            errors=_bomb_ai_trackers.setdefault('_v39_errors',{'count':0})
            if errors['count']<3:log('V3.13 navigation API error '+str(err))
            errors['count']+=1


def install_shooting_practice_offline():
    """V3.2: Deliver instant local ShootingPracticeData responses so C_Training score drills never hang offline."""
    import gg
    from System.ConfigHelper import ConfigHelper
    sp=getattr(gg,'shootingPracticeData',None)
    if sp is None:return
    def _send_net_valid():
        try:
            gg.configData.config_helper.send_data_to_battle(ConfigHelper.ON_GATE_SERVER_CONNECT_STATE_CHANGED,json.dumps({'NetValid':1}))
        except Exception:
            pass
    def _store():
        p=load_profile()
        return p.setdefault('shooting_practice',{'best':{},'history':{}})
    def _submit(mode,cost_seconds,hit_rate,headshot_rate,kill_cnt,reaction_time):
        m=int(mode or 0);cost=max(0,int(cost_seconds or 0))
        if m not in (1,2,3,4):return
        rec={'shooting_practice_mode':m,'cost_seconds':cost,
             'headshot_rate':int(headshot_rate or 0),'hit_rate':int(hit_rate or 0),
             'kill_cnt':int(kill_cnt or 0),'reaction_time':int(reaction_time or 0)}
        st=_store();mk=str(m);prev=st['best'].get(mk)
        is_best=0
        if prev is None:
            is_best=1
        elif m in (1,2):
            if rec['kill_cnt']>int(prev.get('kill_cnt',0)) or (rec['kill_cnt']==int(prev.get('kill_cnt',0)) and rec['hit_rate']>int(prev.get('hit_rate',0))):
                is_best=1
        else:
            prev_cost=int(prev.get('cost_seconds',999999))
            if (cost>0 and cost<prev_cost) or (cost==prev_cost and rec['kill_cnt']>int(prev.get('kill_cnt',0))):
                is_best=1
        if is_best:
            st['best'][mk]=rec
        h=st['history'].setdefault(mk,{'cnt':0,'cost':0,'hs':0,'hit':0,'kill':0,'react':0})
        h['cnt']+=1;h['cost']+=cost;h['hs']+=rec['headshot_rate'];h['hit']+=rec['hit_rate'];h['kill']+=rec['kill_cnt'];h['react']+=rec['reaction_time']
        save_profile()
        sp._ShootingPracticeData__cache_msg=None
        _send_net_valid()
        gg.configData.config_helper.send_data_to_battle(ConfigHelper.PROTO_RES_SUBMIT_RECORD,json.dumps({'is_best':is_best}))
        log('V3.2 local shooting practice saved mode=%s kills=%s cost=%s best=%s'%(m,rec['kill_cnt'],cost,is_best))
    def _query_best():
        st=_store()
        recs=[v for _,v in sorted(st.get('best',{}).items())]
        _send_net_valid()
        gg.configData.config_helper.send_data_to_battle(ConfigHelper.PROTO_RES_QUERY_BEST_RECORD,json.dumps({'records':recs}))
    def _query_avg(mode):
        st=_store();mk=str(int(mode or 0))
        h=st.get('history',{}).get(mk)
        avgs=[]
        if h and h.get('cnt',0)>0:
            c=max(1,int(h['cnt']))
            avgs.append({'shooting_practice_mode':int(mode or 0),'total_cnt':c,
                         'avg_cost_seconds':int(h['cost']//c),'avg_headshot_rate':int(h['hs']//c),
                         'avg_hit_rate':int(h['hit']//c),'avg_kill_cnt':int(h['kill']//c),
                         'avg_reaction_time':int(h['react']//c)})
        _send_net_valid()
        gg.configData.config_helper.send_data_to_battle(ConfigHelper.PROTO_RES_HISTORY_AVG_DATA,json.dumps({'avg_datas':avgs}))
    def _query_rank(mode):
        _send_net_valid()
        gg.configData.config_helper.send_data_to_battle(ConfigHelper.PROTO_RES_RANKING_DETAIL,json.dumps({
            'shooting_practice_mode':int(mode or 0),
            'world_top_percent':0,'rank_top_percent':0,'world_total_cnt':0,'rank_total_cnt':0
        }))
    sp.req_shooting_practice_submit_record=_submit
    sp.req_shooting_practice_query_best_record=_query_best
    sp.req_shooting_practice_query_history_avg_data=_query_avg
    sp.req_shooting_practice_query_ranking_detail=_query_rank
    log('V3.2 offline ShootingPracticeData callbacks installed')

def _install_bilingual_tips_and_dialogs():
    """V3.2: Route custom offline toasts and confirmation dialogs cleanly through zuzong_vi.t."""
    import gg,zuzong_vi as _zv
    if gg.ui is not None and hasattr(gg.ui,'show_tips') and not getattr(gg.ui,'_zuzong_v32_tips',False):
        _orig_tips=gg.ui.show_tips
        def _v32_tips(msg,*a,**kw):
            if isinstance(msg,str):msg=_zv.t(msg)
            return _orig_tips(msg,*a,**kw)
        gg.ui.show_tips=_v32_tips
        gg.ui._zuzong_v32_tips=True
    if hasattr(gg,'Dialog') and hasattr(gg.Dialog,'two_button') and not getattr(gg.Dialog,'_zuzong_v32_tb',False):
        _orig_tb=gg.Dialog.two_button
        def _v32_tb(content,*a,**kw):
            if isinstance(content,str):content=_zv.t(content)
            a=list(a)
            for idx in (3,4,5):
                if idx<len(a) and isinstance(a[idx],str):a[idx]=_zv.t(a[idx])
            return _orig_tb(content,*a,**kw)
        gg.Dialog.two_button=_v32_tb
        gg.Dialog._zuzong_v32_tb=True
    if hasattr(gg,'Dialog') and hasattr(gg.Dialog,'one_button') and not getattr(gg.Dialog,'_zuzong_v33_ob',False):
        _orig_ob=gg.Dialog.one_button
        def _v33_ob(content,*a,**kw):
            if isinstance(content,str):content=_zv.t(content)
            a=list(a)
            for idx in (2,3):
                if idx<len(a) and isinstance(a[idx],str):a[idx]=_zv.t(a[idx])
            return _orig_ob(content,*a,**kw)
        gg.Dialog.one_button=_v33_ob
        gg.Dialog._zuzong_v33_ob=True

def _nx_read_config_lang():
    try:
        if not os.path.isfile('/__nx_config_txt__'):
            return None
        with open('/__nx_config_txt__','r',encoding='utf-8',errors='replace') as f:
            for raw in f:
                s=raw.strip()
                if not s or s.startswith('#') or s.startswith(';') or '=' not in s:
                    continue
                k,v=s.split('=',1)
                if k.strip().lower()=='language':
                    lv=v.strip().lower().split()[0] if v.strip() else ''
                    if lv in ('en','eng','english'):return 'en'
                    if lv in ('vi','vn','vietnamese'):return 'vi'
                    return None
    except Exception:
        pass
    return None

def _nx_write_config_lang(lang):
    norm='en' if str(lang or '').lower().startswith('en') else 'vi'
    try:
        lines=[]
        if os.path.isfile('/__nx_config_txt__'):
            with open('/__nx_config_txt__','r',encoding='utf-8',errors='replace') as f:
                lines=f.readlines()
        out=[]
        replaced=False
        for raw in lines:
            s=raw.strip()
            if s and not s.startswith('#') and not s.startswith(';') and '=' in s:
                k,_=s.split('=',1)
                if k.strip().lower()=='language':
                    out.append('language='+norm+'\n')
                    replaced=True
                    continue
            out.append(raw)
        if not replaced:
            if out and not out[-1].endswith('\n'):
                out.append('\n')
            out.append('\n# Language: vi (Tieng Viet), en (English), leave empty to prompt on startup\n')
            out.append('language='+norm+'\n')
        with open('/__nx_config_txt__','w',encoding='utf-8') as f:
            f.writelines(out)
    except Exception as err:
        log('NX config.txt write language err: '+str(err))

def _nx_resolve_startup_language():
    cfg_lang=_nx_read_config_lang()
    if cfg_lang in ('vi','en'):
        try:
            prof=load_profile()
            if str(prof.get('language','') or '').lower()!=cfg_lang:
                prof['language']=cfg_lang
                save_profile()
        except Exception:
            pass
        return cfg_lang
    try:
        saved=str(load_profile().get('language','vi') or '').lower()
        return 'en' if saved.startswith('en') else 'vi'
    except Exception:
        return 'vi'

def apply_runtime_language(lang,refresh_ui=False):
    """V3.2: Apply VI or EN across UE4 culture, 60+ Python tables, custom offline modes/missions, and refresh UI."""
    import gg,zuzong_vi as _zv
    from tables import GameplayMode_Table
    from ue_ui.ui_system.setting.SettingEnum import ESettingID
    target='en' if str(lang or '').lower().startswith('en') else 'vi'
    culture='en' if target=='en' else 'zh-Hans'
    lan_idx=1 if target=='en' else 10
    try:
        if hasattr(ue,'set_save_culture'):ue.set_save_culture(culture)
        if hasattr(ue,'set_current_culture'):ue.set_current_culture(culture)
        if hasattr(ue,'refresh_current_culture'):ue.refresh_current_culture()
    except Exception as err:
        log('V3.2 culture switch err: '+str(err))
    try:
        gg.configData.setting_map[ESettingID.Language]=lan_idx
    except Exception:
        pass
    _zv.apply_language(target)
    # Re-localize base LOCAL_MODES + GameplayMode overrides + features + progression UI
    LOCAL_MODES[(1007,100071007)]=_zv.t('Sân tập','Training Range')
    LOCAL_MODES[(2020,100402020)]=_zv.t('Luyện đặt bom • Dust','Bomb Practice • Dust')
    LOCAL_MODES[(1027,200011027)]=_zv.t('Đấu đội tân thủ • Bản thử','Rookie TDM • Trial')
    LOCAL_MODES[(1031,200011031)]=_zv.t('Đấu đội bot • Hồng Diệp Xuyên','Bot TDM • Red Maple Valley')
    LOCAL_MODES[(1031,100111031)]=_zv.t('Đấu đội bot • Kho Năng Lượng','Bot TDM • Energy Station')
    LOCAL_MODES[(1031,200021031)]=_zv.t('Đấu đội bot • Chiến Hạm','Bot TDM • Starrail')
    LOCAL_MODES[(1031,200031031)]=_zv.t('Đấu đội bot • Vườn Gió','Bot TDM • Wind Garden')
    LOCAL_MODES[(1026,200011026)]=_zv.t('Luyện bản đồ • Hồng Diệp Xuyên','Map Practice • Red Maple Valley')
    for mid,vi_n,en_n in ((1027,'Đấu đội tân thủ (thử)','Rookie TDM (Trial)'),(1031,'Đấu đội bot','Bot TDM')):
        row=GameplayMode_Table.get_data(mid)
        if isinstance(row,dict):row['GameplayModeLocalName']=_zv.t(vi_n,en_n)
    if 'zuzong_features' in sys.modules and hasattr(sys.modules['zuzong_features'],'refresh_language'):
        attempt('V3.2 refresh features language',sys.modules['zuzong_features'].refresh_language)
    if 'zuzong_progression_ui' in sys.modules and hasattr(sys.modules['zuzong_progression_ui'],'refresh_language'):
        attempt('V3.3 refresh progression_ui language',sys.modules['zuzong_progression_ui'].refresh_language)
    log('V3.2 language applied lang=%s culture=%s refresh_ui=%s'%(target,culture,refresh_ui))
    if refresh_ui:
        def _reopen_lobby(delta):
            try:
                gg.ui.close_all_ui()
                gg.ui.clear_proload_ui()
                if gg.game.uobject.get_world().get_name()=='L_Frontend_Main':
                    open_native_lobby()
                gg.ui.show_tips(_zv.t('Đã chuyển sang Tiếng Việt.','Switched to English.'))
            except Exception as err:
                log('V3.2 refresh lobby after lang err: '+str(err))
            return False
        schedule_ticker(_reopen_lobby,0.2)

def install_language_settings():
    """V3.2: Enable native Settings Button_Language -> native WBP_SettingChangeLanguage (VI <-> EN)."""
    import gg,zuzong_vi as _zv
    from sdks import AppConfig
    from tables import Setting_Layer_Table
    from ue_ui import UIConst
    from ue_ui.ui_system.setting.SettingEnum import ESettingID
    from ue_ui.ui_system.setting.SettingMain import Canvas as SettingMainCanvas
    from ue_ui.ui_system.setting.SettingChangeLanguage import SettingChangeLanguage
    from common.ClientProgramCharacter import MsgTxtToIndexIdentify

    AppConfig.SupportedCultures=['vi','en']
    for row in Setting_Layer_Table.get_all().values():
        lb=str(row.get('Lobby_Buttons') or '')
        parts=[x for x in lb.split('|') if x]
        if '5' not in parts:
            parts.append('5')
            row['Lobby_Buttons']='|'.join(parts)

    if not hasattr(SettingMainCanvas,'_zuzong_v32_bottom_btns'):
        SettingMainCanvas._zuzong_v32_bottom_btns=SettingMainCanvas.set_bottom_btns_by_layerIdx
    def _v32_bottom_btns(view,layer_id,*a,**kw):
        res=SettingMainCanvas._zuzong_v32_bottom_btns(view,layer_id,*a,**kw)
        try:
            in_game=bool(gg.configData.get_is_in_gameplay())
            row=Setting_Layer_Table.get_data(layer_id) or {}
            btns=[x for x in str(row.get('Gameplay_Buttons' if in_game else 'Lobby_Buttons') or '').split('|') if x]
            tb=getattr(view,'toolbar',None)
            if tb is not None and hasattr(tb,'Button_Language'):
                vis=UIConst.UIVisibilityType.Visibility if ('5' in btns and not in_game) else UIConst.UIVisibilityType.Collapsed
                tb.Button_Language.set_visibility(vis)
        except Exception:
            pass
        return res
    SettingMainCanvas.set_bottom_btns_by_layerIdx=_v32_bottom_btns
    # Open SettingChangeLanguage with is_in_login=True so only the native Text tab (Tiếng Việt / English) shows
    SettingMainCanvas._Canvas__open_language=lambda view:gg.ui.open_ui('setting.SettingChangeLanguage',True)

    if not hasattr(SettingChangeLanguage,'_zuzong_v32_on_create'):
        SettingChangeLanguage._zuzong_v32_on_create=SettingChangeLanguage.on_create
    def _v32_lang_create(view,*a,**kw):
        cur_idx=1 if _zv.get_language()=='en' else 10
        gg.configData.setting_map[ESettingID.Language]=cur_idx
        res=SettingChangeLanguage._zuzong_v32_on_create(view,*a,**kw)
        view._cur_lan_index=cur_idx
        return res
    SettingChangeLanguage.on_create=_v32_lang_create

    def _v32_lang_sure(view,new_idx,data,callback):
        if view.cur_layer!=0:return
        cur_idx=1 if _zv.get_language()=='en' else 10
        if int(new_idx)==cur_idx:return
        if view.is_closed or view.dialog_is_open:return
        def on_confirm():
            if not view.is_closed:
                callback(data)
                view.save_setting()
                view.dialog_is_open=False
        def on_cancel():
            if not view.is_closed:
                from ue_ui.ui_system.setting import language_name as lan_name
                view._list_language.set_selected_key(lan_name.get_language_by_index(cur_idx))
                view.dialog_is_open=False
        prompt=_zv.t('Ngôn ngữ mới sẽ được áp dụng ngay. Xác nhận đổi ngôn ngữ?','The new language will apply immediately. Switch language now?')
        gg.Dialog.two_button(prompt,on_confirm,on_cancel,None,MsgTxtToIndexIdentify.ID_Enter,MsgTxtToIndexIdentify.ID_Cancel,show_close=True,close_listener=on_cancel)
        view.dialog_is_open=True
    SettingChangeLanguage._on_sure=_v32_lang_sure

    def _v32_lang_save(view):
        if view.cur_layer!=0:return
        lang='en' if int(view._cur_lan_index)==1 else 'vi'
        gg.configData.set_setting_by_key(ESettingID.Language,int(view._cur_lan_index))
        p=load_profile();p['language']=lang;save_profile()
        _nx_write_config_lang(lang)
        view.close_view()
        apply_runtime_language(lang,refresh_ui=True)
    SettingChangeLanguage.save_setting=_v32_lang_save
    SettingChangeLanguage.save_to_server_done=lambda view:None
    log('V3.2 native Settings Button_Language & WBP_SettingChangeLanguage installed')

def hydrate_advance_skins_and_pasters():
    """V3.3: Unlock WeaponSkinAwake_Table (advance skins) and WeaponSticker_Table (pasters) offline when full_collection is True."""
    import gg
    from ue_ui.ui_system.weapon.WeaponTypes import WeaponItemState
    profile=load_profile()
    full=bool(profile.get('full_collection',False))
    owned_adv=set(profile.setdefault('unlocked_advance_skins',[]))
    equipped_adv=profile.setdefault('equipped_advance_skins',{})
    adv_map=getattr(gg.weaponData,'advance_skins',None)
    if isinstance(adv_map,dict):
        for aid,adata in adv_map.items():
            if not isinstance(adata,dict):continue
            if full or aid in owned_adv:
                is_eq=(aid in equipped_adv.values())
                st=WeaponItemState.Equip if is_eq else WeaponItemState.UnEquip
                adata['src_state']=WeaponItemState.UnEquip
                adata['dst_state']=st
                adata['can_show']=True
    paster_map=getattr(gg.weaponData,'total_pasters',None)
    if isinstance(paster_map,dict) and full:
        for pid,pdata in paster_map.items():
            if isinstance(pdata,dict):
                pdata['isOwned']=True
                pdata['equip_num']=max(1,int(pdata.get('equip_max',1) or 1))
    def _unlock_adv(skin_id,awake_id,need_redpoint=False):
        aid=int(awake_id);sid=int(skin_id)
        p=load_profile()
        lst=p.setdefault('unlocked_advance_skins',[])
        if aid not in lst:lst.append(aid)
        save_profile()
        gg.weaponData.response_unlock_advance_skin({'err_code':0,'skin_id':sid,'awake_id':aid})
        attempt('close adv unlock wait',gg.WaitTips.close)
        return True
    def _attach_adv(skin_id,awake_id):
        aid=int(awake_id);sid=int(skin_id)
        p=load_profile()
        p.setdefault('equipped_advance_skins',{})[str(sid)]=aid
        save_profile()
        gg.weaponData.response_attach_advance_skin({'err_code':0,'skin_id':sid,'awake_id':aid})
        attempt('close adv attach wait',gg.WaitTips.close)
        return True
    def _detach_adv(skin_id,awake_id):
        aid=int(awake_id);sid=int(skin_id)
        p=load_profile()
        p.setdefault('equipped_advance_skins',{}).pop(str(sid),None)
        save_profile()
        gg.weaponData.response_detach_advance_skin({'err_code':0,'skin_id':sid,'awake_id':aid})
        attempt('close adv detach wait',gg.WaitTips.close)
        return True
    gg.weaponData.request_unlock_advance_skin=_unlock_adv
    gg.weaponData.request_attach_advance_skin=_attach_adv
    gg.weaponData.request_detach_advance_skin=_detach_adv

def install_native_cdk_offline():
    """V3.3: Unhide native Lobby Sidebar Gift Code (CDK) entry & wire WBP_Lobby_cdk_PopUp offline."""
    import gg,zuzong_vi as _zv
    try:
        from tables import SystemHide_Table
        r12=SystemHide_Table.get_data(12)
        if isinstance(r12,dict):r12['Swith']=False
    except Exception:
        pass
    try:
        sfs=getattr(gg,'systemFunSwitchData',None)
        if sfs is not None:
            sfs.system_fun_switch_data[4101001]=1
            if not hasattr(sfs,'_zuzong_v33_hide'):
                sfs._zuzong_v33_hide=sfs.check_system_fun_entry_hide
                def _v33_check_hide(fun_ids):
                    if fun_ids==4101001 or (isinstance(fun_ids,(list,tuple)) and 4101001 in fun_ids):
                        return False
                    return sfs._zuzong_v33_hide(fun_ids)
                sfs.check_system_fun_entry_hide=_v33_check_hide
    except Exception:
        pass
    # Ensure Sidebar CDKeyCanvasPanel stays Visible whenever Sidebar opens
    try:
        from ue_ui.ui_system.Labby.Sidebar import LobbySidebar
        from ue_ui import UIConst
        if not hasattr(LobbySidebar,'_zuzong_v33_show'):
            LobbySidebar._zuzong_v33_show=LobbySidebar.show
            def _v33_sidebar_show(view,*a,**kw):
                res=LobbySidebar._zuzong_v33_show(view,*a,**kw)
                try:
                    uo=getattr(view,'uobject',None)
                    if uo is not None and uo.has_property('CDKeyCanvasPanel'):
                        uo.get_property('CDKeyCanvasPanel').set_visibility(UIConst.UIVisibilityType.Visibility)
                except Exception:
                    pass
                return res
            LobbySidebar.show=_v33_sidebar_show
    except Exception:
        pass
    # Hook native Labby.CDK (WBP_Lobby_cdk_PopUp) offline!
    from ue_ui.ui_system.Labby.CDK import Canvas as CDKCanvas
    def _v33_check_click(view):
        view.send_cdk_input()
    def _v33_send_cdk(view):
        raw=''
        try:
            uo=getattr(view,'uobject',None)
            if uo is not None and uo.has_property('Input_Edit_Text'):
                ed=uo.get_property('Input_Edit_Text')
                if ed is not None and hasattr(ed,'get_text'):
                    raw=str(ed.get_text() or '').strip()
        except Exception:
            pass
        if not raw:
            raw=str(getattr(view,'cdk_input_text','') or '').strip()
        if not raw:
            try:
                inp=getattr(view,'cdk_input',None)
                if inp is not None and hasattr(inp,'get_text'):
                    raw=str(inp.get_text() or '').strip()
            except Exception:
                pass
        if not raw:
            gg.ui.show_tips(_zv.t('Vui lòng nhập mã quà tặng.'))
            return
        view.upload_http_cdkey(raw)
    def _v33_upload_cdk(view,sn):
        import zuzong_progression_ui as _zpui
        res=_zpui.redeem_cdk_code(sn)
        if res:
            try:
                view.close()
            except Exception:
                pass
    CDKCanvas.check_is_can_click=_v33_check_click
    CDKCanvas.send_cdk_input=_v33_send_cdk
    CDKCanvas.upload_http_cdkey=_v33_upload_cdk
    try:
        if getattr(gg,'activityData',None) is not None:
            gg.activityData.req_redemption_cdk=lambda data:import_local_module('zuzong_progression_ui').redeem_cdk_code(data)
    except Exception:
        pass
    log('V3.3 native Lobby Sidebar CDK & WBP_Lobby_cdk_PopUp offline hooks installed')


# ===== V3.5: Anti-Noclip Streaming Gravity Lock + Post-Skill Fire-Button Recovery Guard =====

_v35_noclip_state={
    'world':None,'suspended':False,'orig_gravity':1.0,
    'min_spawn_z':None,'spawns':[],'last_safe':None,
    'recoveries':0,'last_recover_at':0.0,'ticker_gen':0,
}

_v35_fire_guard={
    'world':None,'ticker_gen':0,'last_skill_at':0.0,
    'stuck_hide_ticks':0,'stuck_press_r':0,'stuck_press_l':0,
    'stuck_icon_ticks':0,'stuck_ignore_ticks':0,
    'last_recover_at':0.0,'recoveries':0,'last_reason':'',
}

def _v35_vec_xyz(v):
    if v is None:return None
    if isinstance(v,(tuple,list)) and len(v)>=3:
        return (float(v[0]),float(v[1]),float(v[2]))
    for attrs in (('x','y','z'),('X','Y','Z')):
        if all(hasattr(v,a) for a in attrs):
            return (float(getattr(v,attrs[0])),float(getattr(v,attrs[1])),float(getattr(v,attrs[2])))
    return None

def _v35_make_vec(x,y,z):
    if hasattr(ue,'FVector'):
        try:return ue.FVector(float(x),float(y),float(z))
        except Exception:pass
    return (float(x),float(y),float(z))

def _v35_get_char_movement(pawn):
    if pawn is None:return None
    try:
        if pawn.has_property('CharacterMovement'):
            cm=pawn.get_property('CharacterMovement')
            if cm is not None:return cm
    except Exception:pass
    try:
        for c in pawn.get_actor_components():
            if c.has_property('GravityScale'):return c
    except Exception:pass
    return None

def _v35_cache_world_spawns(world):
    if world is None:return []
    wname=world.get_name()
    if _v35_noclip_state['world']!=wname:
        _v35_noclip_state.update({
            'world':wname,'min_spawn_z':None,'spawns':[],'last_safe':None,
        })
    if _v35_noclip_state['spawns']:
        return _v35_noclip_state['spawns']
    spawns=[]
    try:
        for actor in list(world.all_actors()):
            try:
                cname=actor.get_class().get_name()
                if cname!='BFPlayerStart' and 'PlayerStart' not in cname:continue
                xyz=_v35_vec_xyz(actor.get_actor_location())
                if xyz is None:continue
                ti=None
                if actor.has_property('TeamIndex'):
                    try:ti=int(actor.get_property('TeamIndex'))
                    except Exception:ti=None
                spawns.append((ti,xyz))
            except Exception:continue
    except Exception:pass
    if spawns:
        _v35_noclip_state['spawns']=spawns
        _v35_noclip_state['min_spawn_z']=min(p[1][2] for p in spawns)
    return spawns

def _v35_pick_safe_spawn(world,team_index=None):
    spawns=_v35_cache_world_spawns(world)
    if not spawns:return None
    if team_index is not None:
        for ti,xyz in spawns:
            if ti==team_index:return xyz
    return spawns[0][1]

def _v35_teleport_pawn_safe(pawn,xyz,z_pad=95.0):
    if pawn is None or xyz is None:return False
    cm=_v35_get_char_movement(pawn)
    if cm is not None and 'StopMovementImmediately' in cm.functions():
        try:cm.StopMovementImmediately()
        except Exception:pass
    target=_v35_make_vec(xyz[0],xyz[1],xyz[2]+float(z_pad))
    for fn in ('set_actor_location','K2_SetActorLocation'):
        try:
            if fn=='set_actor_location' and hasattr(pawn,'set_actor_location'):
                pawn.set_actor_location(target)
                return True
            if fn=='K2_SetActorLocation' and fn in pawn.functions():
                pawn.K2_SetActorLocation(NewLocation=target,bSweep=False,bTeleport=True)
                return True
        except Exception:
            continue
    return False

def _v35_suspend_pawn_gravity(pawn,reason=''):
    """Freeze local pawn gravity during slow sublevel streaming / Global NavMesh reload to prevent falling under the map."""
    if pawn is None:return False
    cm=_v35_get_char_movement(pawn)
    if cm is None or not cm.has_property('GravityScale'):return False
    try:
        cur=float(cm.get_property('GravityScale'))
        if not _v35_noclip_state['suspended'] and cur>=0.5:
            _v35_noclip_state['orig_gravity']=cur
        if cur!=0.0:
            cm.set_property('GravityScale',0.0)
        if 'StopMovementImmediately' in cm.functions():
            cm.StopMovementImmediately()
        if not _v35_noclip_state['suspended']:
            _v35_noclip_state['suspended']=True
            log('V3.5 streaming gravity suspended reason=%s orig=%.2f'%(reason,_v35_noclip_state['orig_gravity']))
        return True
    except Exception:
        return False

def _v35_restore_pawn_gravity(pawn,world=None,team_index=None,reason=''):
    """Safely snap pawn above floor if needed and restore gravity once map streaming is ready."""
    if pawn is None:
        _v35_noclip_state['suspended']=False
        return False
    try:
        if world is not None:
            _v35_cache_world_spawns(world)
            min_z=_v35_noclip_state.get('min_spawn_z')
            xyz=_v35_vec_xyz(pawn.get_actor_location())
            if min_z is not None and xyz is not None and xyz[2]<(min_z-300.0):
                spot=_v35_pick_safe_spawn(world,team_index)
                if spot is not None:
                    _v35_teleport_pawn_safe(pawn,spot,z_pad=95.0)
                    log('V3.5 pre-restore floor snap from z=%.1f to z=%.1f reason=%s'%(xyz[2],spot[2]+95.0,reason))
        cm=_v35_get_char_movement(pawn)
        if cm is not None and cm.has_property('GravityScale'):
            target_g=max(1.0,float(_v35_noclip_state.get('orig_gravity',1.0) or 1.0))
            if float(cm.get_property('GravityScale'))!=target_g:
                cm.set_property('GravityScale',target_g)
        if _v35_noclip_state['suspended']:
            _v35_noclip_state['suspended']=False
            log('V3.5 streaming gravity restored reason=%s'%reason)
        return True
    except Exception:
        _v35_noclip_state['suspended']=False
        return False

def _v35_global_stream_visible(world,map_id):
    try:
        gs_lvl=_find_global_streaming_level(world,map_id)
        if gs_lvl is None:return True
        if 'IsLevelLoaded' in gs_lvl.functions() and not gs_lvl.IsLevelLoaded():return False
        if 'IsLevelVisible' in gs_lvl.functions() and not gs_lvl.IsLevelVisible():return False
        return True
    except Exception:
        return True

def _v35_streaming_levels_ready(world,map_id=None):
    """V3.5: Accurate all-maps streaming readiness check.
    - Skips unmounted *_Lite and inactive/optional Night sublevels (ShouldBeLoaded == False).
    - Requires the map's core Art floor/scene sublevel (L_Art_*_Scene) + Global/Gameplay/AI
      and every active ShouldBeLoaded sublevel to be BOTH IsLevelLoaded() and IsLevelVisible().
    """
    try:
        if world is None or not world.has_property('StreamingLevels'):
            return True
        levels=list(world.get_property('StreamingLevels') or ())
        loaded_names=set()
        has_scene_level=False
        scene_ready=False
        for lvl in levels:
            if lvl is None:continue
            pkg=''
            try:
                if lvl.has_property('PackageNameToLoad'):pkg=str(lvl.get_property('PackageNameToLoad') or '')
                elif lvl.has_property('WorldAsset'):pkg=str(lvl.get_property('WorldAsset') or '')
                if not pkg and 'GetLoadedLevel' in lvl.functions():
                    ll=lvl.GetLoadedLevel()
                    if ll is not None and ll.get_outer() is not None:pkg=str(ll.get_outer().get_name())
            except Exception:
                pkg=''
            low=pkg.lower()
            stem=low.rsplit('/',1)[-1].split('.')[0] if low else ''
            # Unmounted Android Lite sublevels never exist in standard APK -> always ignore
            if '_lite' in low:
                continue
            is_core_scene=('_scene' in stem and '_far' not in stem and '_night' not in stem and 'l_art_' in stem)
            should_load=True
            try:
                if 'ShouldBeLoaded' in lvl.functions():should_load=bool(lvl.ShouldBeLoaded())
                elif lvl.has_property('bShouldBeLoaded'):should_load=bool(lvl.get_property('bShouldBeLoaded'))
            except Exception:
                should_load=True
            if is_core_scene:
                has_scene_level=True
                if not should_load:
                    try:
                        if 'SetShouldBeLoaded' in lvl.functions():lvl.SetShouldBeLoaded(True)
                        if 'SetShouldBeVisible' in lvl.functions():lvl.SetShouldBeVisible(True)
                        should_load=True
                    except Exception:pass
            if not should_load:
                continue
            loaded=bool(lvl.IsLevelLoaded()) if 'IsLevelLoaded' in lvl.functions() else True
            visible=bool(lvl.IsLevelVisible()) if 'IsLevelVisible' in lvl.functions() else True
            if not (loaded and visible):
                return False
            if stem:
                loaded_names.add(stem)
            if is_core_scene:
                scene_ready=True
        if has_scene_level and not scene_ready:
            return False
        if map_id:
            try:
                from tables import MapEntry_Table
                mrow=MapEntry_Table.get_data(map_id) or {}
                for fld in ('GlobalLevelPath','GameplayLevelPath','AILevelPath'):
                    p=mrow.get(fld)
                    if isinstance(p,str) and p.strip():
                        st=p.strip().rsplit('/',1)[-1].split('.')[0].lower()
                        if loaded_names and st not in loaded_names:
                            return False
            except Exception:
                pass
        return True
    except Exception:
        return True

def _v35_floor_collision_ready(world,pawn=None,spawns=None,probe_xyz=None):
    """Verify solid floor collision exists beneath the spawn/pawn before releasing GravityScale."""
    if world is None:return True
    if probe_xyz is None and pawn is not None:
        probe_xyz=_v35_vec_xyz(pawn.get_actor_location())
    if probe_xyz is None and spawns:
        probe_xyz=spawns[0][1]
    if probe_xyz is None:
        return True
    px,py,pz=probe_xyz
    # Primary check: real PhysX downward LineTraceSingle beneath spawn/pawn
    try:
        from unreal_engine.classes import KismetSystemLibrary
        ksl=KismetSystemLibrary.get_cdo()
        if 'LineTraceSingle' in ksl.functions() and hasattr(ue,'FVector'):
            start=ue.FVector(px,py,pz+120.0)
            end=ue.FVector(px,py,pz-450.0)
            res=ksl.LineTraceSingle(WorldContextObject=world,Start=start,End=end,
                TraceChannel=0,bTraceComplex=False,ActorsToIgnore=([pawn] if pawn is not None else []),DrawDebugType=0,bIgnoreSelf=True)
            hit=res[0] if isinstance(res,(tuple,list)) and res else bool(res)
            if hit:
                return True
            return False
    except Exception:
        pass
    # Fallback check: NavigationSystemV1 projection with tight vertical extent
    try:
        from unreal_engine.classes import NavigationSystemV1
        nav_cdo=NavigationSystemV1.get_cdo()
        if 'K2_ProjectPointToNavigation' in nav_cdo.functions() and hasattr(ue,'FVector'):
            res=nav_cdo.K2_ProjectPointToNavigation(WorldContextObject=world,
                Point=ue.FVector(px,py,pz),QueryExtent=ue.FVector(200.0,200.0,220.0))
            return bool(res[0] if isinstance(res,(tuple,list)) and res else res)
    except Exception:
        pass
    return True


def _v35_suspend_all_pawns_gravity(world,local_pawn=None,reason=''):
    """Freeze gravity on local player AND all live bot pawns while map floor/Global sublevels stream."""
    count=0
    if local_pawn is not None and _v35_suspend_pawn_gravity(local_pawn,reason):
        count+=1
    if world is not None:
        try:
            for act in list(world.all_actors()):
                try:
                    if act==local_pawn:continue
                    if not act.get_class().get_name().startswith('BP_Hero'):continue
                    if 'IsInPool' in act.functions() and act.IsInPool():continue
                    cm=_v35_get_char_movement(act)
                    if cm is not None and cm.has_property('GravityScale'):
                        cur=float(cm.get_property('GravityScale'))
                        if cur!=0.0:
                            _v35_noclip_state.setdefault('bot_orig_g',{})[act.get_name()]=max(1.0,cur)
                            cm.set_property('GravityScale',0.0)
                            if 'StopMovementImmediately' in cm.functions():cm.StopMovementImmediately()
                            count+=1
                except Exception:continue
        except Exception:pass
    return count

def _v35_restore_all_pawns_gravity(world,local_pawn=None,team_index=None,reason=''):
    """Snap any pawn that drifted under the floor back to BFPlayerStart and restore gravity for player & all bots."""
    _v35_restore_pawn_gravity(local_pawn,world,team_index,reason)
    if world is None:return
    _v35_cache_world_spawns(world)
    min_z=_v35_noclip_state.get('min_spawn_z')
    bot_g=_v35_noclip_state.get('bot_orig_g',{})
    try:
        for act in list(world.all_actors()):
            try:
                if act==local_pawn:continue
                if not act.get_class().get_name().startswith('BP_Hero'):continue
                if 'IsInPool' in act.functions() and act.IsInPool():continue
                xyz=_v35_vec_xyz(act.get_actor_location())
                if min_z is not None and xyz is not None and xyz[2]<(min_z-200.0):
                    btid=_v34_pawn_team_id(act) if '_v34_pawn_team_id' in globals() else None
                    spot=_v35_pick_safe_spawn(world,(btid-1) if btid in (1,2) else None)
                    if spot is not None:
                        _v35_teleport_pawn_safe(act,spot,z_pad=95.0)
                cm=_v35_get_char_movement(act)
                if cm is not None and cm.has_property('GravityScale'):
                    tg=float(bot_g.get(act.get_name(),_v35_noclip_state.get('orig_gravity',2.0) or 2.0))
                    if float(cm.get_property('GravityScale'))!=tg:
                        cm.set_property('GravityScale',max(1.0,tg))
            except Exception:continue
    except Exception:pass
    bot_g.clear()

def _tick_v35_anti_noclip_guard(world=None,pc=None):
    """Continuous ALL-PAWNS (player + bots) under-map anti-noclip recovery watchdog across all 14 maps."""
    recovered_local=False
    try:
        if world is None or pc is None:
            import gg
            if not gg.configData.get_is_in_gameplay():return False
            world=gg.game.uobject.get_world()
            pc=gg.game.uobject.get_player_controller()
        if world is None or pc is None:return False
        wname=world.get_name()
        if wname in ('Launch','Default','L_Frontend_Main'):return False
        if _v35_noclip_state['suspended']:return False
        spawns=_v35_cache_world_spawns(world)
        min_z=_v35_noclip_state.get('min_spawn_z')
        if min_z is None or not spawns:return False
        now=time.time()

        # 1. Protect local player pawn (fast void detection + rapid-fall catch)
        pawn=pc.get_property('Pawn')
        if pawn is not None and not ('IsInPool' in pawn.functions() and pawn.IsInPool()) and not (pawn.has_property('bIsDead') and pawn.get_property('bIsDead')):
            xyz=_v35_vec_xyz(pawn.get_actor_location())
            if xyz is not None:
                cm=_v35_get_char_movement(pawn)
                vel_z=0.0
                if cm is not None and cm.has_property('Velocity'):
                    vxyz=_v35_vec_xyz(cm.get_property('Velocity'))
                    if vxyz is not None:vel_z=vxyz[2]
                if xyz[2]>=(min_z-350.0) and vel_z>-1200.0:
                    grounded=False
                    if cm is not None:
                        if 'IsMovingOnGround' in cm.functions():
                            try:grounded=bool(cm.IsMovingOnGround())
                            except Exception:grounded=False
                        elif cm.has_property('MovementMode'):
                            try:grounded=(int(cm.get_property('MovementMode'))==1)
                            except Exception:grounded=False
                    if grounded:
                        _v35_noclip_state['last_safe']=xyz
                elif (xyz[2]<(min_z-650.0) or (xyz[2]<(min_z-350.0) and vel_z<-1400.0)) and (now-_v35_noclip_state['last_recover_at'])>=0.30:
                    team_idx=None
                    try:
                        ps=pc.get_property('PlayerState')
                        if ps is not None and ps.has_property('ServerTeamId'):
                            team_idx=int(ps.get_property('ServerTeamId'))
                    except Exception:pass
                    dest=_v35_noclip_state.get('last_safe')
                    if dest is None or dest[2]<(min_z-350.0):
                        dest=_v35_pick_safe_spawn(world,team_idx)
                    if dest is not None and _v35_teleport_pawn_safe(pawn,dest,z_pad=95.0):
                        _v35_noclip_state['recoveries']+=1
                        _v35_noclip_state['last_recover_at']=now
                        log('V3.5 anti-noclip recovered local pawn world=%s from z=%.1f (vz=%.0f) to z=%.1f count=%d'%(
                            wname,xyz[2],vel_z,dest[2]+95.0,_v35_noclip_state['recoveries']))
                        recovered_local=True

        # 2. Protect ALL bot pawns so falling bots never accumulate infinite-fall physics lag or crash the match
        try:
            bot_rec=0
            for act in list(world.all_actors()):
                try:
                    if act==pawn:continue
                    if not act.get_class().get_name().startswith('BP_Hero'):continue
                    if 'IsInPool' in act.functions() and act.IsInPool():continue
                    if act.has_property('bIsDead') and act.get_property('bIsDead'):continue
                    bxyz=_v35_vec_xyz(act.get_actor_location())
                    if bxyz is None or bxyz[2]>=(min_z-750.0):continue
                    btid=_v34_pawn_team_id(act) if '_v34_pawn_team_id' in globals() else None
                    bdest=_v35_pick_safe_spawn(world,(btid-1) if btid in (1,2) else None)
                    if bdest is not None and _v35_teleport_pawn_safe(act,bdest,z_pad=95.0):
                        bot_rec+=1
                except Exception:continue
            if bot_rec>0:
                _v35_noclip_state['bot_recoveries']=int(_v35_noclip_state.get('bot_recoveries',0))+bot_rec
                log('V3.5 anti-noclip recovered %d falling bot(s) world=%s'%(bot_rec,wname))
        except Exception:
            pass
    except Exception:
        pass
    return recovered_local

def _v35_is_weapon_inventory(item):
    """Return True if inventory actor is a real gun/melee weapon (NOT a hero skill item)."""
    if item is None:return False
    try:
        if 'GetInvID' in item.functions():
            inv_id=int(item.GetInvID())
            try:
                from tables import Weapons_Table
                if Weapons_Table.get_data(inv_id) is not None:
                    return True
                # Shipped guns & melee live in 201xxxxxx..207xxxxxx; hero skills use separate IDs
                if 201000000<=inv_id<=207999999:
                    return True
                return False
            except Exception:
                if 201000000<=inv_id<=207999999:
                    return True
                return False
    except Exception:
        pass
    try:
        fns=item.functions()
        return ('GetClipAmmoCount' in fns) or ('SetSkinInfo' in fns)
    except Exception:
        return False

def _v35_widget_is_visible(w):
    if w is None:return False
    try:
        vis=w.get_visibility() if hasattr(w,'get_visibility') else (w.GetVisibility() if 'GetVisibility' in w.functions() else None)
        if vis is None:return False
        try:
            vi=int(vis)
            return vi in (0,3,4)
        except Exception:
            s=str(vis).lower()
            return ('visible' in s or 'hittest' in s) and ('hidden' not in s and 'collapsed' not in s)
    except Exception:
        return False

def _v35_widget_is_hidden(w):
    if w is None:return False
    try:
        vis=w.get_visibility() if hasattr(w,'get_visibility') else (w.GetVisibility() if 'GetVisibility' in w.functions() else None)
        if vis is None:return False
        try:
            vi=int(vis)
            return vi in (1,2)
        except Exception:
            s=str(vis).lower()
            return ('hidden' in s) or ('collapsed' in s)
    except Exception:
        return False

def _v35_find_rotation_fire_widget(pc):
    if pc is None:return None
    try:
        hud=pc.GetHUD() if 'GetHUD' in pc.functions() else None
        if hud is not None and 'GetWidgetByName' in hud.functions():
            w=hud.GetWidgetByName('BPRotationFire')
            if w is not None:return w
    except Exception:pass
    try:
        from unreal_engine.classes import WidgetBlueprintLibrary,Object
        cls=ue.load_object(Object,'/Game/Blueprints/UI/GameHUD/WeaponAndControl/BP_RotationFire.BP_RotationFire_C')
        if cls is not None:
            ws=WidgetBlueprintLibrary.get_cdo().GetAllWidgetsOfClass(WorldContextObject=pc,WidgetClass=cls,TopLevelOnly=False)
            if len(ws)==1 and isinstance(ws[0],(list,tuple)):ws=ws[0]
            if ws:return ws[0]
    except Exception:pass
    return None

def _v35_has_active_ability_overlay(pawn,rot_fire,ability_sys,char_hud):
    """Return True if a skill/ultimate/drone/mapcast/cancel overlay is genuinely active right now."""
    try:
        if rot_fire is not None:
            for attr in ('LeftCancelPanel','RightCancelPanel','Ability_Cancle'):
                if rot_fire.has_property(attr) and _v35_widget_is_visible(rot_fire.get_property(attr)):
                    return True
    except Exception:pass
    try:
        if char_hud is not None and char_hud.has_property('ProgressParams'):
            pp=char_hud.get_property('ProgressParams')
            plain=native_plain(pp) if 'native_plain' in globals() else pp
            items=plain.get('Items',[]) if isinstance(plain,dict) else (plain if isinstance(plain,(list,tuple)) else [])
            for it in items:
                if isinstance(it,dict):
                    st=float(it.get('StartTime',-1.0) or -1.0)
                    tt=float(it.get('TotalTime',0.0) or 0.0)
                    if st>0.0 and 0.0<tt<9999.0:
                        return True
                elif it:
                    return True
    except Exception:pass
    try:
        if ability_sys is not None and 'GetAllTagDebugString' in ability_sys.functions():
            tags=str(ability_sys.GetAllTagDebugString() or '').lower()
            for tok in ('ability.using','skill.using','skill.cast','skill.readypre','skill.active','drone','mapcast','invincible','hero14.skill3','hero21.skill3','hero21.skill1','stealth','bombardment','sandwall','ult.active'):
                if tok in tags:
                    return True
    except Exception:pass
    return False

def _v35_call_single_arg(obj,fn_name,val):
    if obj is None or fn_name not in obj.functions():return False
    try:
        getattr(obj,fn_name)(val)
        return True
    except Exception:
        try:
            fn=obj.find_function(fn_name)
            props=[p for p in fn.properties() if p!='ReturnValue']
            if len(props)==1:
                getattr(obj,fn_name)(**{props[0]:val})
                return True
        except Exception:
            pass
    return False

def _v35_call_hud_mode(hud_ctrl,fn_name,world,mode_val=0):
    if hud_ctrl is None or fn_name not in hud_ctrl.functions():return False
    for args in ((world,mode_val),(mode_val,)):
        try:
            getattr(hud_ctrl,fn_name)(*args)
            return True
        except Exception:
            pass
    try:
        getattr(hud_ctrl,fn_name)(WorldContextObject=world,NewMode=mode_val)
        return True
    except Exception:
        return False

def _tick_v35_skill_fire_guard(world=None,pc=None,top_ui=None):
    """Surgical post-skill Fire-Button & Input recovery guard (fixes Bug #2 without disturbing active skills/ults)."""
    try:
        if world is None or pc is None:
            import gg
            if not gg.configData.get_is_in_gameplay():return None
            world=gg.game.uobject.get_world()
            pc=gg.game.uobject.get_player_controller()
            if top_ui is None:
                try:top_ui=gg.ui.get_top_canvas_name()
                except Exception:top_ui=None
        if world is None or pc is None:return None
        wname=world.get_name()
        if wname in ('Launch','Default','L_Frontend_Main'):return None
        if top_ui:return None
        pawn=pc.get_property('Pawn')
        if pawn is None:return None
        if 'IsInPool' in pawn.functions() and pawn.IsInPool():return None
        if pawn.has_property('bIsDead') and pawn.get_property('bIsDead'):return None
        gs=world.get_property('GameState') if hasattr(world,'get_property') else None
        flow=str(gs.get_property('GameFlowState') or '') if (gs is not None and gs.has_property('GameFlowState')) else ''
        if flow and flow not in ('InProgress','Preparing','WarnUp','None',''):
            return None

        now=time.time()
        inv_mgr=next((c for c in pawn.get_actor_components() if c.has_property('CurrentInventory')),None)
        if inv_mgr is None:return None
        cur_inv=inv_mgr.get_property('CurrentInventory')
        if cur_inv is None or not _v35_is_weapon_inventory(cur_inv):
            # Player currently holds a skill item -> remember timestamp and never interfere!
            _v35_fire_guard['last_skill_at']=now
            _v35_fire_guard['stuck_hide_ticks']=0
            _v35_fire_guard['stuck_icon_ticks']=0
            _v35_fire_guard['stuck_ignore_ticks']=0
            return None

        input_comp=next((c for c in pc.get_actor_components() if 'SetIgnoreClientWeaponC4Input' in c.functions() or 'SetRightFireButtonPressState' in c.functions()),None)
        if input_comp is not None and 'GetShoppingType' in input_comp.functions():
            try:
                if int(input_comp.GetShoppingType() or 0)!=0:
                    return None
            except Exception:pass

        hud_ctrl=next((c for c in pc.get_actor_components() if 'SetFireButtonShow' in c.functions() or c.has_property('HUDMode')),None)
        ability_sys=next((c for c in pawn.get_actor_components() if c.has_property('RepShowOrHideWeapon') or 'GetAllTagDebugString' in c.functions()),None)
        char_hud=next((c for c in pawn.get_actor_components() if c.has_property('ProgressParams')),None)
        rot_fire=_v35_find_rotation_fire_widget(pc)

        if _v35_has_active_ability_overlay(pawn,rot_fire,ability_sys,char_hud):
            _v35_fire_guard['last_skill_at']=now
            _v35_fire_guard['stuck_hide_ticks']=0
            _v35_fire_guard['stuck_icon_ticks']=0
            _v35_fire_guard['stuck_ignore_ticks']=0
            return None

        recovered=[]
        recent_skill=(now-_v35_fire_guard['last_skill_at'])<=8.0

        # 1. Stuck fire-button press state desync (engine thinks Fire is held while UMG button is NOT pressed!)
        if input_comp is not None and rot_fire is not None:
            for side,get_fn,set_fn,btn_prop,ctr_k in (
                ('right','GetRightFireButtonPressState','SetRightFireButtonPressState','FireRight','stuck_press_r'),
                ('left','GetLeftFireButtonPressState','SetLeftFireButtonPressState','FireLeft','stuck_press_l'),
            ):
                if get_fn in input_comp.functions() and rot_fire.has_property(btn_prop):
                    try:
                        engine_pressed=bool(getattr(input_comp,get_fn)())
                        btn=rot_fire.get_property(btn_prop)
                        ui_pressed=bool(btn.IsPressed()) if (btn is not None and 'IsPressed' in btn.functions()) else False
                        if engine_pressed and not ui_pressed:
                            _v35_fire_guard[ctr_k]+=1
                            if _v35_fire_guard[ctr_k]>=2:
                                _v35_call_single_arg(input_comp,set_fn,False)
                                if 'FireRelease' in input_comp.functions():
                                    try:input_comp.FireRelease()
                                    except Exception:pass
                                _v35_fire_guard[ctr_k]=0
                                recovered.append('press_'+side)
                        else:
                            _v35_fire_guard[ctr_k]=0
                    except Exception:
                        _v35_fire_guard[ctr_k]=0

        # 2. Stuck hidden BPRotationFire / HUDMode != 0 / hidden FireRight while holding a real weapon
        hud_mode=None
        if hud_ctrl is not None and hud_ctrl.has_property('HUDMode'):
            try:hud_mode=hud_ctrl.get_property('HUDMode')
            except Exception:hud_mode=None
        rot_hidden=(rot_fire is not None and _v35_widget_is_hidden(rot_fire))
        rfire_hidden=(rot_fire is not None and rot_fire.has_property('FireRight') and _v35_widget_is_hidden(rot_fire.get_property('FireRight')))
        hud_mode_bad=(hud_mode is not None and str(hud_mode) not in ('0','Normal','EMode_Normal','Default','E_Normal'))
        if rot_hidden or rfire_hidden or hud_mode_bad:
            _v35_fire_guard['stuck_hide_ticks']+=1
            if _v35_fire_guard['stuck_hide_ticks']>=2:
                if hud_ctrl is not None:
                    _v35_call_single_arg(hud_ctrl,'SetFireButtonShow',0)
                    if 'OnRep_ShowFireButton' in hud_ctrl.functions():
                        try:hud_ctrl.OnRep_ShowFireButton()
                        except Exception:pass
                hud=pc.GetHUD() if 'GetHUD' in pc.functions() else None
                if hud is not None and 'ShowHUDWidget' in hud.functions():
                    try:hud.ShowHUDWidget('BPRotationFire')
                    except Exception:pass
                if rot_fire is not None and rfire_hidden:
                    # ESlateVisibility.Visible == 0 (NEVER pass True which equals 1 == Collapsed!)
                    if not _v35_call_single_arg(rot_fire,'SetRightFireVisibility',0):
                        try:rot_fire.get_property('FireRight').set_visibility(0)
                        except Exception:pass
                _v35_fire_guard['stuck_hide_ticks']=0
                recovered.append('show_fire_hud')
        else:
            _v35_fire_guard['stuck_hide_ticks']=0

        # 3. Stuck skill icon on SwitcherLeft / SwitcherRight after casting skill (confirmed live in BM 1018!)
        # In normal weapon mode SwitcherRight/SwitcherLeft are Collapsed (vis=1); when Visible (vis=0/3/4) while
        # holding a real gun with NO cancel panel, the fire button is stuck displaying a skill icon!
        if rot_fire is not None:
            bad_switchers=[]
            for sw_name in ('SwitcherRight','SwitcherLeft'):
                if rot_fire.has_property(sw_name):
                    sw=rot_fire.get_property(sw_name)
                    if sw is None:continue
                    sw_vis=_v35_widget_is_visible(sw)
                    sw_idx=0
                    if sw.has_property('SwitchIndex'):
                        try:sw_idx=int(sw.get_property('SwitchIndex'))
                        except Exception:sw_idx=0
                    if sw_vis or sw_idx!=0:
                        bad_switchers.append((sw_name,sw,sw_vis,sw_idx))
            if bad_switchers:
                _v35_fire_guard['stuck_icon_ticks']+=1
                if _v35_fire_guard['stuck_icon_ticks']>=2 and (now-_v35_fire_guard['last_recover_at'])>=1.2:
                    if hud_ctrl is not None:
                        _v35_call_hud_mode(hud_ctrl,'UpdateFireButtonMode_Right',world,0)
                        _v35_call_hud_mode(hud_ctrl,'UpdateFireButtonMode_Left',world,0)
                    for sw_name,sw,sw_vis,sw_idx in bad_switchers:
                        try:
                            if sw_idx!=0:
                                if 'SetSwitchIndex' in sw.functions():sw.SetSwitchIndex(0)
                                elif 'SwitchToIndex' in sw.functions():sw.SwitchToIndex(0)
                                elif sw.has_property('SwitchIndex'):sw.set_property('SwitchIndex',0)
                            if _v35_widget_is_visible(sw):
                                sw.set_visibility(1)
                        except Exception:pass
                    _v35_fire_guard['stuck_icon_ticks']=0
                    recovered.append('icon_'+'_'.join(s[0] for s in bad_switchers))
            else:
                _v35_fire_guard['stuck_icon_ticks']=0

        # 4. Stuck input-ignore flags after a skill ended (only when InProgress/Training, or right after skill)
        if input_comp is not None and (recent_skill or flow=='InProgress'):
            ignore_stuck=False
            for chk in ('IsMoveInputIgnored','IsLookInputIgnored'):
                if chk in input_comp.functions():
                    try:
                        if bool(getattr(input_comp,chk)()):ignore_stuck=True
                    except Exception:pass
            if recent_skill or ignore_stuck:
                _v35_fire_guard['stuck_ignore_ticks']+=1
                if _v35_fire_guard['stuck_ignore_ticks']>=2 and (now-_v35_fire_guard['last_recover_at'])>=1.5:
                    for clr in ('SetIgnoreClientInput','SetIgnoreClientInputExcludeMoveAndRotation','SetIgnoreClientWeaponC4Input'):
                        _v35_call_single_arg(input_comp,clr,False)
                    _v35_fire_guard['stuck_ignore_ticks']=0
                    if ignore_stuck:
                        recovered.append('clear_ignore_input')
                    elif recent_skill:
                        # Silent defensive unlock right after skill -> weapon return, consume recent_skill window
                        _v35_fire_guard['last_skill_at']=0.0
                        recovered.append('post_skill_unlock')
        else:
            _v35_fire_guard['stuck_ignore_ticks']=0

        # 5. Stuck hidden weapon via AbilitySystem.RepShowOrHideWeapon
        if ability_sys is not None and ability_sys.has_property('RepShowOrHideWeapon'):
            try:
                rsh=ability_sys.get_property('RepShowOrHideWeapon')
                # RepShowOrHideWeapon is typically a struct or int/bool where hiding weapon blocks fire
                plain=native_plain(rsh) if 'native_plain' in globals() else rsh
                if isinstance(plain,dict) and plain.get('bHideWeapon'):
                    rsh_clone=rsh.clone()
                    rsh_clone.set_field('bHideWeapon',False)
                    ability_sys.set_property('RepShowOrHideWeapon',rsh_clone)
                    if 'OnRep_RepShowOrHideWeapon' in ability_sys.functions():
                        ability_sys.OnRep_RepShowOrHideWeapon()
                    recovered.append('show_weapon')
            except Exception:pass

        if recovered:
            _v35_fire_guard['recoveries']+=1
            _v35_fire_guard['last_recover_at']=now
            _v35_fire_guard['last_reason']=','.join(recovered)
            log('V3.5 skill-fire guard recovered [%s] count=%d'%(','.join(recovered),_v35_fire_guard['recoveries']))
            return recovered
    except Exception:
        pass
    return None

def _start_v35_match_guards():
    """Start lightweight 0.25s post-skill fire guard & 0.4s anti-noclip watchdog for the active match."""
    gen=_match_init_generation
    if _v35_fire_guard.get('ticker_gen')==gen:return
    _hf2_tick_ai_montages(None,None)
    _v35_fire_guard['ticker_gen']=gen
    _v35_noclip_state['ticker_gen']=gen
    _v35_fire_guard.update({'stuck_hide_ticks':0,'stuck_press_r':0,'stuck_press_l':0,'stuck_icon_ticks':0,'stuck_ignore_ticks':0,'last_skill_at':0.0})
    step_ctr=[0]
    def _v35_guard_tick(delta):
        if gen!=_match_init_generation:return False
        import gg
        if not gg.configData.get_is_in_gameplay():
            _hf2_tick_ai_montages(None,None)
            return False
        world=gg.game.uobject.get_world()
        if world is None or world.get_name() in ('Launch','Default','L_Frontend_Main'):
            _hf2_tick_ai_montages(None,None)
            return False
        step_ctr[0]+=1
        attempt('V3.13 hotfix2 round detail HUD',_hf2_hide_round_stat_entry)
        attempt('V3.5 skill-fire guard',_tick_v35_skill_fire_guard)
        if step_ctr[0]%2==0:
            attempt('V3.5 anti-noclip guard',_tick_v35_anti_noclip_guard)
            attempt('V3.7 respawn glow guard',_tick_v37_respawn_glow_guard)
        if step_ctr[0]%4==0:
            attempt('V3.7 bot weapon guard',_tick_v37_bot_weapon_guard)
        return True
    if hasattr(ue,'add_ticker'):
        schedule_ticker(_v35_guard_tick,0.25)
        log('V3.5 match guards started (skill-fire 0.25s + anti-noclip 0.5s)')

def _inspect_v35_fire_state():
    """Diagnostic dump of live fire button, HUD control, input handle, inventory, and ability state."""
    import gg
    pc=gg.game.uobject.get_player_controller()
    world=gg.game.uobject.get_world()
    pawn=pc.get_property('Pawn') if pc else None
    out={'world':world.get_name() if world else None,'pawn':pawn.get_name() if pawn else None,
         'noclip_state':{k:v for k,v in _v35_noclip_state.items() if k!='spawns'},
         'fire_guard':dict(_v35_fire_guard)}
    if pawn is not None:
        out['pawn_loc']=_v35_vec_xyz(pawn.get_actor_location())
        cm=_v35_get_char_movement(pawn)
        if cm is not None and cm.has_property('GravityScale'):
            out['gravity_scale']=cm.get_property('GravityScale')
        inv_mgr=next((c for c in pawn.get_actor_components() if c.has_property('CurrentInventory')),None)
        if inv_mgr is not None:
            ci=inv_mgr.get_property('CurrentInventory')
            out['current_inv']=ci.get_name() if ci else None
            out['current_inv_id']=int(ci.GetInvID()) if (ci and 'GetInvID' in ci.functions()) else None
            out['is_weapon']=_v35_is_weapon_inventory(ci)
        ab=next((c for c in pawn.get_actor_components() if 'GetAllTagDebugString' in c.functions()),None)
        if ab is not None:
            try:out['ability_tags']=str(ab.GetAllTagDebugString())
            except Exception as e:out['ability_tags_err']=str(e)
            if ab.has_property('RepShowOrHideWeapon'):
                try:out['rep_hide_weapon']=native_plain(ab.get_property('RepShowOrHideWeapon'))
                except Exception:pass
        ch=next((c for c in pawn.get_actor_components() if c.has_property('ProgressParams')),None)
        if ch is not None:
            try:out['progress_params']=native_plain(ch.get_property('ProgressParams'))
            except Exception:pass
    if pc is not None:
        ic=next((c for c in pc.get_actor_components() if 'SetRightFireButtonPressState' in c.functions()),None)
        if ic is not None:
            ic_d={}
            for fn in ('GetRightFireButtonPressState','GetLeftFireButtonPressState','HaveFireButtonPressed','AbilityButtonIsPressed','IsMoveInputIgnored','IsLookInputIgnored','GetShoppingType'):
                if fn in ic.functions():
                    try:ic_d[fn]=native_plain(getattr(ic,fn)())
                    except Exception as e:ic_d[fn]=str(e)
            out['input_handle']=ic_d
        hc=next((c for c in pc.get_actor_components() if 'SetFireButtonShow' in c.functions() or c.has_property('HUDMode')),None)
        if hc is not None:
            hc_d={'name':hc.get_name()}
            if hc.has_property('HUDMode'):
                try:hc_d['HUDMode']=str(hc.get_property('HUDMode'))
                except Exception:pass
            for fn in ('SetFireButtonShow','UpdateFireButtonMode_Right','UpdateFireButtonMode_Left'):
                if fn in hc.functions():
                    try:hc_d[fn+'_params']=hc.find_function(fn).properties()
                    except Exception:pass
            out['hud_control']=hc_d
        rf=_v35_find_rotation_fire_widget(pc)
        if rf is not None:
            rf_d={'name':rf.get_name(),'vis':str(rf.get_visibility()) if hasattr(rf,'get_visibility') else None}
            for attr in ('FireRight','FireLeft','SwitcherRight','SwitcherLeft','LeftCancelPanel','RightCancelPanel','Ability_Cancle'):
                if rf.has_property(attr):
                    w=rf.get_property(attr)
                    if w is None:continue
                    info={'vis':str(w.get_visibility()) if hasattr(w,'get_visibility') else None}
                    if 'IsPressed' in w.functions():
                        try:info['pressed']=bool(w.IsPressed())
                        except Exception:pass
                    if w.has_property('SwitchIndex'):
                        try:info['SwitchIndex']=w.get_property('SwitchIndex')
                        except Exception:pass
                    rf_d[attr]=info
            for fn in ('SetRightFireVisibility','SetLeftFireVisibility','GetButtonMode'):
                if fn in rf.functions():
                    try:rf_d[fn+'_params']=rf.find_function(fn).properties()
                    except Exception:pass
            out['rotation_fire']=rf_d
    path=os.path.join(directory(),'zuzong_fire_state.json')
    with open(path,'w',encoding='utf8') as f:
        json.dump(out,f,ensure_ascii=False,indent=2,default=str)
    log('V3.5 fire state dumped to zuzong_fire_state.json')
    return out


# ===== V3.7: Complete Settings Persistence + In-Match Apply (Left-Handed/HUD/Crosshair) + Respawn Hand Glow Fix =====

_V37_GLOW_MAT_TOKENS=('invincible','invicible','eacp_1p','heal_hand','arreviv')

def _v37_is_glow_material(mat):
    if mat is None:return False
    try:
        mname=str(mat.get_name() or '').lower()
        if any(tok in mname for tok in _V37_GLOW_MAT_TOKENS):
            return True
        if 'materialinstancedynamic' in mname and mat.has_property('Parent'):
            par=mat.get_property('Parent')
            if par is not None:
                pname=str(par.get_name() or '').lower()
                if any(tok in pname for tok in _V37_GLOW_MAT_TOKENS):
                    return True
    except Exception:pass
    return False

def _v37_pawn_has_invincible_state(pawn):
    if pawn is None:return False
    try:
        ab=next((c for c in pawn.get_actor_components() if 'GetAllTagDebugString' in c.functions()),None)
        if ab is not None:
            tags=str(ab.GetAllTagDebugString() or '').lower()
            if any(tok in tags for tok in ('buff.invincible','invincible','resurrect','hero14.skill')):
                return True
    except Exception:pass
    try:
        for c in pawn.get_actor_components():
            if c.get_name()=='PawnMesh1P' and 'GetNumMaterials' in c.functions():
                for i in range(min(6,int(c.GetNumMaterials()))):
                    if _v37_is_glow_material(c.GetMaterial(i)):
                        return True
    except Exception:pass
    return False

def _tick_v37_respawn_glow_guard(world=None,pc=None):
    """V3.7 (LeonTKEN): Restore clean 1P hand material if respawn invincibility glow stays stuck after Buff.Invincible ends."""
    try:
        if world is None or pc is None:
            import gg
            if not gg.configData.get_is_in_gameplay():return False
            world=gg.game.uobject.get_world()
            pc=gg.game.uobject.get_player_controller()
        if world is None or pc is None:return False
        wname=world.get_name()
        if wname in ('Launch','Default','L_Frontend_Main'):return False
        pawn=pc.get_property('Pawn')
        if pawn is None:return False
        if 'IsInPool' in pawn.functions() and pawn.IsInPool():return False
        if pawn.has_property('bIsDead') and pawn.get_property('bIsDead'):return False

        ab=next((c for c in pawn.get_actor_components() if 'GetAllTagDebugString' in c.functions()),None)
        tags=str(ab.GetAllTagDebugString() or '').lower() if ab is not None else ''
        is_invincible=any(tok in tags for tok in ('buff.invincible','invincible','hero14.skill'))
        if is_invincible:
            _v37_glow_state['stuck_ticks']=0
            return False

        mesh1p=next((c for c in pawn.get_actor_components() if c.get_name()=='PawnMesh1P'),None)
        if mesh1p is None or 'GetNumMaterials' not in mesh1p.functions():return False
        num_m=min(8,int(mesh1p.GetNumMaterials()))
        if num_m<=0:return False
        cur_mats=[mesh1p.GetMaterial(i) for i in range(num_m)]
        has_glow=any(_v37_is_glow_material(m) for m in cur_mats)

        hero_id=pawn.get_property('HeroID') if pawn.has_property('HeroID') else 0
        skin_id=pawn.get_property('HeroSkinID') if pawn.has_property('HeroSkinID') else 0
        ckey=(wname,hero_id,skin_id)
        if not has_glow:
            if any(m is not None for m in cur_mats):
                _v37_glow_state.setdefault('clean_mats',{})[ckey]=list(cur_mats)
            _v37_glow_state['stuck_ticks']=0
            return False

        _v37_glow_state['stuck_ticks']=int(_v37_glow_state.get('stuck_ticks',0))+1
        if _v37_glow_state['stuck_ticks']<2:
            return False
        now=time.time()
        if (now-float(_v37_glow_state.get('last_fix',0.0)))<1.5:
            return False

        # 1. Clean up any lingering GC_Invicible_* cue actors referencing this pawn or its 1P mesh
        try:
            for act in list(world.all_actors()):
                an=act.get_name()
                if 'GC_Invicible' not in an and 'GC_Invincible' not in an:continue
                owned=False
                for prop in ('Owner','CachedTarget'):
                    if act.has_property(prop) and act.get_property(prop)==pawn:
                        owned=True;break
                if not owned and act.has_property('CurrentSkeletonMesh') and act.get_property('CurrentSkeletonMesh')==mesh1p:
                    owned=True
                if owned:
                    for fn in ('Hide1PEffect','ResetDefaultMat','RecoverFresnelCache'):
                        if fn in act.functions():
                            try:getattr(act,fn)()
                            except Exception:pass
        except Exception:pass

        # 2. Restore clean 1P materials on PawnMesh1P (and Dupe if present)
        cached=_v37_glow_state.get('clean_mats',{}).get(ckey)
        for mc in pawn.get_actor_components():
            if mc.get_name() not in ('PawnMesh1P','Dupe'):continue
            if 'EmptyOverrideMaterials' in mc.functions():
                try:mc.EmptyOverrideMaterials()
                except Exception:pass
            if cached and 'SetMaterial' in mc.functions():
                for i,cm in enumerate(cached):
                    if cm is not None:
                        try:mc.SetMaterial(i,cm)
                        except Exception:pass

        # 3. Verify glow cleared; if still present, trigger one clean skin rebuild
        still_glow=any(_v37_is_glow_material(mesh1p.GetMaterial(i)) for i in range(num_m))
        if still_glow and 'BP_HandledleCharacterSkin' in pawn.functions():
            try:pawn.BP_HandledleCharacterSkin()
            except Exception:pass

        _v37_glow_state['stuck_ticks']=0
        _v37_glow_state['last_fix']=now
        _v37_glow_state['recoveries']=int(_v37_glow_state.get('recoveries',0))+1
        log('V3.7 respawn glow guard restored normal 1P hand material count=%d still_glow=%s'%(_v37_glow_state['recoveries'],still_glow))
        return True
    except Exception:
        return False


def _v37_clean_gameplay_settings_dict(cd):
    """Return clean int->int setting map with hidden Skill Hand (157) synced to First-Person Hand (155)."""
    clean={}
    for k,v in (getattr(cd,'setting_map',None) or {}).items():
        if isinstance(k,int) and isinstance(v,int):
            clean[k]=v
    if 155 in clean:
        clean[157]=clean[155]
        try:cd.setting_map[157]=clean[155]
        except Exception:pass
    return clean


def _v37_apply_gameplay_settings(reason=''):
    """V3.7 (ItsDriiin): Push clean int settings, Left-Handed (155/157), Custom UI, & Crosshair to C++ gameplay."""
    try:
        import gg
        cd=getattr(gg,'configData',None)
        if cd is None:return False
        helper=getattr(cd,'config_helper',None)
        clean=_v37_clean_gameplay_settings_dict(cd)
        if helper is not None and clean:
            helper.get_setting_config(clean)
        if hasattr(cd,'send_custom_ui_to_gameplay'):
            try:cd.send_custom_ui_to_gameplay()
            except Exception:pass
        try:
            from common import EventType as Et
            if getattr(gg,'event',None) is not None and hasattr(Et.Event,'BF_GamePlay_SettingChanged'):
                gg.event.do_event(Et.Event.UIEvent,Et.Event.BF_GamePlay_SettingChanged)
        except Exception:pass
        try:
            pc=gg.game.uobject.get_player_controller() if getattr(gg,'game',None) and getattr(gg.game,'uobject',None) else None
            pawn=pc.get_property('Pawn') if pc is not None else None
            if pawn is not None and 'UpdateSettings' in pawn.functions():
                pawn.UpdateSettings()
        except Exception:pass
        log('V3.7 gameplay settings applied reason=%s keys=%d k155=%s k49=%s k3=%s'%(
            reason,len(clean),clean.get(155),clean.get(49),clean.get(3)))
        return True
    except Exception as e:
        log('V3.7 gameplay settings apply err=%s'%e)
        return False


_nx_ui_bridge_started=False
_nx_last_tidy_setting=[None]
_nx_v88_hooked=False

def _nx_is_widget_visible(w):
    if w is None:return False
    try:
        if hasattr(w,'get_visibility') or (hasattr(w,'functions') and 'GetVisibility' in w.functions()):
            return _v35_widget_is_visible(w)
        if hasattr(w,'IsVisible'):
            return bool(w.IsVisible())
    except Exception:pass
    return False

def _nx_get_pc():
    import gg
    pc=None
    try:
        if hasattr(gg,'game') and gg.game is not None:
            if hasattr(gg.game,'uobject') and gg.game.uobject is not None and hasattr(gg.game.uobject,'get_player_controller'):
                pc=gg.game.uobject.get_player_controller()
            if pc is None and hasattr(gg.game,'get_local_player_controller'):
                pc=gg.game.get_local_player_controller()
    except Exception:pass
    return pc

def _nx_get_open_canvases():
    import gg
    try:
        if hasattr(gg.ui,'canvas') and hasattr(gg.ui.canvas,'get_canvas_list'):
            cl=gg.ui.canvas.get_canvas_list()
            if isinstance(cl,dict):return cl
    except Exception:pass
    return {}

def _nx_get_top_canvas():
    import gg
    try:return gg.ui.get_top_canvas_name() or ''
    except Exception:return ''

def _nx_all_user_widgets(pc):
    if pc is None:return []
    try:
        from unreal_engine.classes import WidgetBlueprintLibrary,UserWidget
        ws=WidgetBlueprintLibrary.get_cdo().GetAllWidgetsOfClass(WorldContextObject=pc,WidgetClass=UserWidget,TopLevelOnly=False)
        if ws is None:return []
        if len(ws)==1 and isinstance(ws[0],(list,tuple)):ws=ws[0]
        return list(ws)
    except Exception as e:
        log('NX v88 GetAllWidgetsOfClass err=%s'%e)
        return []

def _nx_try_close_uwidget(w,tag,extra_fns=()):
    if w is None:return (False,None)
    # 1. Python proxy close methods
    try:
        if hasattr(w,'get_py_proxy'):
            py=w.get_py_proxy()
            if py is not None:
                for fn in ('close_setting','close_view','close_shop','close_ui','on_click_close','on_close_click','Close'):
                    if hasattr(py,fn) and callable(getattr(py,fn)):
                        try:
                            getattr(py,fn)()
                            return (True,'py.'+fn)
                        except Exception:pass
    except Exception:pass
    # 2. UObject Blueprint / native close functions
    try:
        fns=set(w.functions()) if hasattr(w,'functions') else set()
        for fn in tuple(extra_fns)+('CloseOnClicked','OnClickClose','OnClickedClose','OnBtnCloseClick','OnCloseClicked','OnCloseBtnClicked','CloseShop','CloseShopping','CloseShoppingUI','HideShop','CloseView','Close','BackOnClicked','OnClickBack','OnBtnBackClick'):
            if fn in fns:
                try:
                    getattr(w,fn)()
                    return (True,'fn.'+fn)
                except Exception:pass
    except Exception:pass
    # 3. Child close/back button OnClicked broadcast
    try:
        for p in ('Button_Close','Btn_Close','CloseBtn','CloseButton','BtnClose','Button_Back','Btn_Back','BtnBack','Button_Exit','WBP_CommonClose','Common_Close','Btn_Return'):
            if hasattr(w,'has_property') and w.has_property(p):
                btn=w.get_property(p)
                if btn is None:continue
                oc=getattr(btn,'OnClicked',None)
                if oc is not None and hasattr(oc,'Broadcast'):
                    try:
                        oc.Broadcast()
                        return (True,'btn.'+p)
                    except Exception:pass
    except Exception:pass
    return (False,None)

_nx_shop_btn_logged=set()

def _nx_classify_shop_widgets(all_ws):
    shop_panel_ws=[]
    shop_btn_ws=[]
    btn_cls_toks=('button','btn','entry','icon')
    btn_obj_toks=('shopicon','btn_shop','button_shop','shop_btn','open_shop','shopbtn','buy_btn','buybtn')
    for w in all_ws:
        if not _nx_is_widget_visible(w):continue
        try:
            cname=str(w.get_class().get_name())
            oname=str(w.get_name())
        except Exception:
            continue
        cl=cname.lower()
        ol=oname.lower()
        combo=cl+' '+ol
        if ('shop' not in combo) and ('buy' not in combo):continue
        if any(t in cl for t in btn_cls_toks) or any(t in ol for t in btn_obj_toks):
            shop_btn_ws.append((cname,oname,w))
        else:
            shop_panel_ws.append((cname,oname,w))
    return (shop_panel_ws,shop_btn_ws)

def _nx_try_close_shop():
    try:
        import gg
        top=_nx_get_top_canvas()
        canvases=_nx_get_open_canvases()
        # Pass 1: open gg.ui canvases matching shop/buy/mall/store
        for cname,v in list(canvases.items()):
            cl=str(cname).lower()
            if not any(k in cl for k in ('shop','buy','mall','store')):continue
            uobj=getattr(v,'uobject',None) if v is not None else None
            if uobj is None:continue
            if not (_nx_is_widget_visible(uobj) or top==cname):continue
            if hasattr(v,'close_view'):
                try:v.close_view()
                except Exception:pass
            if cname in _nx_get_open_canvases():
                try:gg.ui.close_ui_ex(cname)
                except Exception:pass
            log('NX v98 Plus: closed canvas %s'%cname)
            return True

        # Pass 2: pc actor components (GetShoppingType) + live UserWidget scan
        pc=_nx_get_pc()
        input_comp=None
        stype=0
        if pc is not None:
            try:
                comps=list(pc.get_actor_components())
                input_comp=next((c for c in comps if 'GetShoppingType' in c.functions()),None)
                if input_comp is not None:
                    stype=int(input_comp.GetShoppingType() or 0)
            except Exception:pass

        all_ws=_nx_all_user_widgets(pc)
        shop_panel_ws,shop_btn_ws=_nx_classify_shop_widgets(all_ws)

        log('NX v98 Plus: diag top=%s canvases=%s stype=%d panels=%s btns=%s'%(
            top,list(canvases.keys()),stype,
            [(c,o) for c,o,_ in shop_panel_ws],
            [(c,o) for c,o,_ in shop_btn_ws]))

        if not shop_panel_ws and stype==0:
            return False

        for cname,oname,w in shop_panel_ws:
            ok,how=_nx_try_close_uwidget(w,'Plus')
            if ok:
                if stype!=0 and input_comp is not None and 'SetShoppingType' in input_comp.functions():
                    try:input_comp.SetShoppingType(0)
                    except Exception:pass
                log('NX v98 Plus: closed %s (%s) via %s'%(cname,oname,how))
                return True

        did_close=False
        targets=[]
        if pc is not None:
            try:
                hud=pc.GetHUD() if 'GetHUD' in pc.functions() else None
                if hud is not None:targets.append(hud)
            except Exception:pass
            try:targets.extend(list(pc.get_actor_components()))
            except Exception:pass
        for obj in targets:
            try:
                fns=obj.functions()
                for fn in ('CloseShop','CloseShopping','CloseShoppingUI','HideShop','SetShoppingType'):
                    if fn not in fns:continue
                    try:
                        if fn=='SetShoppingType':
                            if stype!=0:
                                obj.SetShoppingType(0)
                                did_close=True
                                log('NX v98 Plus: called %s.SetShoppingType(0)'%obj.get_name())
                        else:
                            getattr(obj,fn)()
                            did_close=True
                            log('NX v98 Plus: called %s.%s()'%(obj.get_name(),fn))
                            break
                    except Exception:pass
            except Exception:pass
        if not did_close and stype!=0:
            for obj in targets:
                try:
                    if 'ToggleShopVisible' in obj.functions():
                        obj.ToggleShopVisible()
                        did_close=True
                        log('NX v98 Plus: called %s.ToggleShopVisible() (stype=%d)'%(obj.get_name(),stype))
                        break
                except Exception:pass
        for cname,oname,w in shop_panel_ws:
            if _nx_is_widget_visible(w):
                try:
                    rel=[f for f in w.functions() if any(k in f.lower() for k in ('close','hide','toggle','shop','buy','back','exit'))]
                    log('NX v98 Plus: still visible %s (%s) fns=%s'%(cname,oname,rel[:30]))
                except Exception:pass
        if did_close:
            return True
        return False
    except Exception as e:
        log('NX v98 close shop err=%s'%e)
        return False

def _nx_shop_is_open(pc,input_comp):
    try:
        if input_comp is not None and int(input_comp.GetShoppingType() or 0)!=0:
            return True
    except Exception:pass
    try:
        for cname in _nx_get_open_canvases().keys():
            if any(k in str(cname).lower() for k in ('shop','buy','mall','store')):
                return True
    except Exception:pass
    try:
        panels,_=_nx_classify_shop_widgets(_nx_all_user_widgets(pc))
        if panels:return True
    except Exception:pass
    return False

def _nx_try_open_shop():
    try:
        pc=_nx_get_pc()
        if pc is None:return False
        input_comp=None
        try:
            comps=list(pc.get_actor_components())
            input_comp=next((c for c in comps if 'GetShoppingType' in c.functions()),None)
        except Exception:pass
        _,shop_btn_ws=_nx_classify_shop_widgets(_nx_all_user_widgets(pc))
        for cname,oname,w in shop_btn_ws:
            child_btns=[]
            try:
                for ch in _iter_uobj_widgets(w,64):
                    if ch is w:continue
                    try:
                        ccls=str(ch.get_class().get_name())
                        cname_ch=str(ch.get_name())
                    except Exception:
                        continue
                    if 'button' not in ccls.lower():continue
                    child_btns.append(cname_ch)
                    oc=getattr(ch,'OnClicked',None)
                    if oc is not None and hasattr(oc,'Broadcast'):
                        try:
                            oc.Broadcast()
                            if _nx_shop_is_open(pc,input_comp):
                                log('NX v98 Plus: opened via %s.%s.OnClicked'%(cname,cname_ch))
                                return True
                        except Exception:pass
            except Exception:pass
            try:
                fns=set(w.functions()) if hasattr(w,'functions') else set()
            except Exception:
                fns=set()
            for fn in ('OnClickShop','OnBtnShopClick','OnShopBtnClicked','OnClickedShop','OpenShop','ShowShop','OpenShopping','OnClicked'):
                if fn not in fns:continue
                try:
                    getattr(w,fn)()
                    if _nx_shop_is_open(pc,input_comp):
                        log('NX v98 Plus: opened via %s.%s()'%(cname,fn))
                        return True
                except Exception:pass
            if cname not in _nx_shop_btn_logged:
                _nx_shop_btn_logged.add(cname)
                rel=[f for f in sorted(fns) if any(k in f.lower() for k in ('click','open','show','shop','buy','toggle','press','btn'))]
                log('NX v98 Plus: btn %s (%s) fns=%s child_btns=%s'%(cname,oname,rel[:30],child_btns[:16]))
        return False
    except Exception as e:
        log('NX v98 open shop err=%s'%e)
        return False

def _nx_try_close_settings():
    try:
        import gg
        top=_nx_get_top_canvas()
        canvases=_nx_get_open_canvases()
        # Pass 1: open gg.ui canvases, sub-panels before SettingMain
        prio=('custom_ui','language','brief','tidy','settingmain')
        def _rank(name):
            nl=str(name).lower()
            for i,tok in enumerate(prio):
                if tok in nl:return i
            return len(prio)
        cand_names=[]
        for cname in canvases.keys():
            cl=str(cname).lower()
            if ('setting' in cl) or ('customui' in cl) or ('custom_ui' in cl):
                cand_names.append(cname)
        cand_names.sort(key=_rank)
        for cname in cand_names:
            v=canvases.get(cname)
            uobj=getattr(v,'uobject',None) if v is not None else None
            if uobj is None:continue
            if not (_nx_is_widget_visible(uobj) or top==cname):continue
            if hasattr(v,'close_view'):
                try:v.close_view()
                except Exception:pass
            if cname in _nx_get_open_canvases():
                try:gg.ui.close_ui_ex(cname)
                except Exception:pass
            log('NX v88 Minus: closed canvas %s'%cname)
            return True

        # Pass 2: tracked TidySetting & ConfigData setting panels
        cd=getattr(gg,'configData',None)
        insts=[_nx_last_tidy_setting[0]]
        if cd is not None:
            insts.extend([getattr(cd,'tidy_setting',None),getattr(cd,'setting_view',None)])
        for inst in insts:
            if inst is None:continue
            uobj=getattr(inst,'uobject',None)
            if uobj is None or not _nx_is_widget_visible(uobj):continue
            for fn in ('close_setting','close_view','Close'):
                if hasattr(inst,fn) and callable(getattr(inst,fn)):
                    try:
                        getattr(inst,fn)()
                        log('NX v88 Minus: closed panel via %s'%fn)
                        return True
                    except Exception:pass

        # Pass 3: live visible UserWidget scan
        pc=_nx_get_pc()
        for w in _nx_all_user_widgets(pc):
            if not _nx_is_widget_visible(w):continue
            try:
                cname=str(w.get_class().get_name())
                oname=str(w.get_name())
            except Exception:
                continue
            cl=cname.lower()
            if any(tok in cl for tok in ('tidysetting','briefsetting','settingmain','pfsettingpanel','customui','settingchangelanguage')):
                ok,how=_nx_try_close_uwidget(w,'Minus',('close_setting',))
                if ok:
                    log('NX v88 Minus: closed %s (%s) via %s'%(cname,oname,how))
                    return True

        log('NX v88 Minus: diag top=%s canvases=%s'%(top,list(canvases.keys())))
        return False
    except Exception as e:
        log('NX v88 close settings err=%s'%e)
        return False

_nx_x_last_switch=[0,0.0]

def _nx_cycle_weapon():
    try:
        import gg
        if not gg.configData.get_is_in_gameplay():
            return True
        pc=_nx_get_pc()
        if pc is None:
            return False
        pawn=pc.get_property('Pawn')
        if pawn is None:
            return False
        if 'IsInPool' in pawn.functions() and pawn.IsInPool():
            return True
        if pawn.has_property('bIsDead') and pawn.get_property('bIsDead'):
            return True
        state=pc.get_property('PlayerState')
        if state is None:
            return False
        manager=next((c for c in pawn.get_actor_components() if c.has_property('CurrentInventory')),None)
        if manager is None or 'SwitchToDestInventory' not in manager.functions():
            return False
        items=_collect_local_inventories(pawn,state,manager)
        slot_primary=None;slot_secondary=None;slot_melee=None
        for it in items:
            if it is None or 'GetInvID' not in it.functions():
                continue
            try:
                inv_id=int(it.GetInvID())
            except Exception:
                continue
            cat=inv_id//1000000
            if cat in (201,202,203,204,205):
                if slot_primary is None:slot_primary=it
            elif cat==206:
                if slot_secondary is None:slot_secondary=it
            elif cat==207:
                if slot_melee is None:slot_melee=it
        slots=[it for it in (slot_primary,slot_secondary,slot_melee) if it is not None]
        if len(slots)<2:
            return True
        slot_ids=[int(it.GetInvID()) for it in slots]
        cur=manager.get_property('CurrentInventory')
        cur_id=0
        if cur is not None and 'GetInvID' in cur.functions():
            try:cur_id=int(cur.GetInvID())
            except Exception:cur_id=0
        now=time.time()
        cur_idx=-1
        if (now-_nx_x_last_switch[1])<0.25 and _nx_x_last_switch[0] in slot_ids:
            cur_idx=slot_ids.index(_nx_x_last_switch[0])
        else:
            for i,it in enumerate(slots):
                if it==cur or slot_ids[i]==cur_id:
                    cur_idx=i
                    break
        target=slots[(cur_idx+1)%len(slots)] if cur_idx>=0 else slots[0]
        target_id=int(target.GetInvID())
        try:
            manager.SwitchToDestInventory(target,1.0)
        except Exception:
            manager.SwitchToDestInventory(DestInv=target,Rate=1.0)
        _nx_x_last_switch[0]=target_id
        _nx_x_last_switch[1]=now
        log('NX X cycle -> inv=%d (slots=%s)'%(target_id,slot_ids))
        return True
    except Exception as e:
        log('NX X cycle err=%s'%e)
        return False

def _nx_ui_bridge_tick(delta):
    try:
        if os.path.exists('/__nx_ui_poll_x__'):
            if not _nx_cycle_weapon():
                import gg
                try:
                    if gg.configData.get_is_in_gameplay():
                        os.path.exists('/__nx_ui_tap_x__')
                except Exception:
                    pass
        if os.path.exists('/__nx_ui_poll_plus__'):
            if not _nx_try_close_shop():
                if not _nx_try_open_shop():
                    os.path.exists('/__nx_ui_tap_shop__')
                    log('NX v98 Plus: tap shop fallback (382,410)')
        if os.path.exists('/__nx_ui_poll_minus__'):
            if not _nx_try_close_settings():
                import gg
                in_gp=False
                try:in_gp=bool(gg.configData.get_is_in_gameplay())
                except Exception:pass
                if in_gp:
                    os.path.exists('/__nx_ui_tap_setting__')
                    log('NX v88 Minus: tap setting (229,36)')
                else:
                    try:
                        gg.ui.open_ui('setting.SettingMain',True)
                        log('NX v88 Minus: open SettingMain')
                    except Exception as e:
                        log('NX v88 Minus: open SettingMain err=%s'%e)
    except Exception as e:
        log('NX v88 ui bridge err=%s'%e)
    return True

def _start_nx_ui_button_bridge():
    global _nx_ui_bridge_started,_nx_v88_hooked
    if not _nx_v88_hooked:
        try:
            from ue_ui.ui_system.setting.TidySetting import TidySetting
            if hasattr(TidySetting,'show_tidy_setting') and not hasattr(TidySetting,'_nx_v88_orig_show_tidy'):
                TidySetting._nx_v88_orig_show_tidy=TidySetting.show_tidy_setting
                def _nx_v88_show_tidy(view,*a,**kw):
                    _nx_last_tidy_setting[0]=view
                    return TidySetting._nx_v88_orig_show_tidy(view,*a,**kw)
                TidySetting.show_tidy_setting=_nx_v88_show_tidy
                _nx_v88_hooked=True
        except Exception as e:
            log('NX v88 TidySetting hook skipped=%s'%e)
    if _nx_ui_bridge_started:return
    if not hasattr(ue,'add_ticker'):return
    _nx_ui_bridge_started=True
    schedule_ticker(_nx_ui_bridge_tick,0.02)
    log('NX v88 Plus/Minus/X UI bridge started (0.02s)')


def _start_v37_match_setting_sync():
    """V3.7: Re-sync gameplay settings & Custom UI after async HUD/Weapon initialization (+1.5s/+3.5s/+6.0s & InProgress)."""
    gen=_match_init_generation
    if _v37_setting_sync_state.get('ticker_gen')==gen:
        return
    _v37_setting_sync_state['ticker_gen']=gen
    _v37_setting_sync_state['inprogress_synced']=False
    started=time.time()
    milestones=[2.0]
    done_idx=[0]
    def _sync_tick(delta):
        if gen!=_match_init_generation:return False
        try:
            import gg
            if not gg.configData.get_is_in_gameplay():return False
            world=gg.game.uobject.get_world()
            if world is None or world.get_name() in ('Launch','Default','L_Frontend_Main'):
                return False
            elapsed=time.time()-started
            while done_idx[0]<len(milestones) and elapsed>=milestones[done_idx[0]]:
                m=milestones[done_idx[0]]
                done_idx[0]+=1
                _v37_apply_gameplay_settings('sync_%.1fs'%m)
            gs=world.get_property('GameState')
            flow=str(gs.get_property('GameFlowState') or '') if (gs is not None and gs.has_property('GameFlowState')) else ''
            if flow=='InProgress' and not _v37_setting_sync_state.get('inprogress_synced'):
                _v37_setting_sync_state['inprogress_synced']=True
                _v37_apply_gameplay_settings('inprogress_start')
            if done_idx[0]>=len(milestones) and (_v37_setting_sync_state.get('inprogress_synced') or elapsed>=28.0):
                return False
        except Exception:
            return False
        return True
    if hasattr(ue,'add_ticker'):
        schedule_ticker(_sync_tick,0.5)


def _v37_persist_all_settings(immediate=True):
    """V3.7: Persist ALL settings, Custom UI layouts (0..3), Scheme Info ('2'), and Custom User Data / Crosshair ('4')
    into BOTH native LocalArchive AND zuzong_profile_v4.json backup."""
    try:
        import gg
        cd=getattr(gg,'configData',None)
        if cd is None:return False
        now=time.time()
        if not immediate and (now-float(_v37_setting_sync_state.get('last_save',0.0)))<0.35:
            return False
        _v37_setting_sync_state['last_save']=now
        clean=_v37_clean_gameplay_settings_dict(cd)
        prof=load_profile()
        prof['saved_settings_v37']={str(k):int(v) for k,v in clean.items()}
        # Persist Custom UI layouts (slots 0..3)
        cui_src=getattr(cd,'custom_save_config',None) or {}
        if isinstance(cui_src,dict) and cui_src:
            cui_dump={}
            for idx,cfg in cui_src.items():
                if isinstance(cfg,dict) and cfg:
                    cui_dump[str(idx)]=dict(cfg)
            if cui_dump:
                prof['saved_custom_ui_v37']=cui_dump
        # Persist Custom UI Scheme Info ('2')
        csi=getattr(cd,'custom_scheme_info',None)
        if isinstance(csi,dict) and csi:
            prof['saved_custom_scheme_info_v37']=dict(csi)
            if isinstance(getattr(cd,'archive_configure_map',None),dict):
                cd.archive_configure_map['2']=dict(csi)
        # Persist Custom User Data / Crosshair ('4')
        cud=getattr(cd,'custom_user_data',None)
        if isinstance(cud,dict) and cud:
            prof['saved_custom_user_data_v37']=dict(cud)
            if isinstance(getattr(cd,'archive_configure_map',None),dict):
                cd.archive_configure_map['4']=dict(cud)
        save_profile()
        # Flush native LocalArchive & GameSaveData too
        if hasattr(cd,'update_local_setting') and getattr(cd,'setting_map',None):
            try:cd.update_local_setting(cd.setting_map)
            except Exception:pass
        if isinstance(getattr(cd,'archive_configure_map',None),dict) and isinstance(cui_src,dict):
            bucket=cd.archive_configure_map.setdefault('1',{})
            for idx,cfg in cui_src.items():
                if isinstance(cfg,dict) and cfg:
                    bucket['custom'+str(idx)]=dict(cfg)
        if hasattr(cd,'save_local_archive'):
            try:cd.save_local_archive()
            except Exception:pass
        gsd=getattr(gg,'gameSaveData',None)
        if gsd is not None and hasattr(gsd,'save_all'):
            try:gsd.save_all()
            except Exception:pass
        return True
    except Exception as e:
        log('V3.7 persist settings err=%s'%e)
        return False


def _v37_restore_all_settings():
    """V3.7: Reload LocalArchive AFTER hydrate() sets role_id, restore buckets 0/1/2/4 + profile backup."""
    try:
        import gg
        cd=getattr(gg,'configData',None)
        if cd is None:return False
        # 1. Re-run native load_save_data now that role_id is hydrated!
        if hasattr(cd,'_zuzong_v37_orig_load_save_data'):
            try:cd._zuzong_v37_orig_load_save_data()
            except Exception:pass
        elif hasattr(cd,'load_save_data'):
            try:cd.load_save_data()
            except Exception:pass
        prof=load_profile()
        arch=getattr(cd,'archive_configure_map',None)
        if not isinstance(arch,dict):arch={}
        # 2. Restore saved_settings_v37 (skipping V3.6 graphics keys & Language which own their own buckets)
        gfx_keys=set()
        for k in (prof.get('saved_graphics') or {}):
            try:gfx_keys.add(int(k))
            except Exception:pass
        for k in (prof.get('manual_resolution') or {}):
            try:gfx_keys.add(int(k))
            except Exception:pass
        try:
            from ue_ui.ui_system.setting.SettingEnum import ESettingID
            lang_key=int(ESettingID.Language)
        except Exception:
            lang_key=-999
        saved_s=prof.get('saved_settings_v37')
        if isinstance(saved_s,dict) and saved_s:
            for ks,val in saved_s.items():
                try:
                    ki=int(ks);vi=int(val)
                    if ki in gfx_keys or ki==lang_key:continue
                    cd.setting_map[ki]=vi
                except Exception:pass
        if 155 in (getattr(cd,'setting_map',None) or {}):
            cd.setting_map[157]=int(cd.setting_map[155])
        # 3. Restore Custom UI layouts (slots 0..3) if saved in profile
        saved_cui=prof.get('saved_custom_ui_v37')
        if isinstance(saved_cui,dict) and saved_cui and isinstance(getattr(cd,'custom_save_config',None),dict):
            for ks,cfg in saved_cui.items():
                try:
                    idx=int(ks)
                    if isinstance(cfg,dict) and cfg:
                        cd.custom_save_config[idx]=dict(cfg)
                except Exception:pass
        # 4. Restore CutomUISchemeInfo ('2') — native load_save_data NEVER loaded this!
        raw_scheme=arch.get('2') or prof.get('saved_custom_scheme_info_v37')
        if isinstance(raw_scheme,dict) and raw_scheme and isinstance(getattr(cd,'custom_scheme_info',None),dict):
            for k,info in raw_scheme.items():
                try:
                    cd.custom_scheme_info[str(k)]=json.loads(info) if isinstance(info,str) else dict(info)
                except Exception:
                    cd.custom_scheme_info[str(k)]=info
        # 5. Restore CustomUserData ('4') + Custom Crosshair — native load_save_data NEVER loaded this!
        raw_cud=arch.get('4') or prof.get('saved_custom_user_data_v37')
        if isinstance(raw_cud,dict) and raw_cud and isinstance(getattr(cd,'custom_user_data',None),dict):
            for k,val in raw_cud.items():
                try:
                    cd.custom_user_data[k]=json.loads(val) if isinstance(val,str) else val
                except Exception:
                    cd.custom_user_data[k]=val
            if hasattr(cd,'init_custom_cross_hair_data'):
                try:cd.init_custom_cross_hair_data()
                except Exception:pass
        # 6. Re-apply V3.6 saved_graphics & manual_resolution on top so they remain authoritative
        for k,v in (prof.get('saved_graphics') or {}).items():
            try:cd.setting_map[int(k)]=int(v)
            except Exception:pass
        for k,v in (prof.get('manual_resolution') or {}).items():
            if v is not None:
                try:cd.setting_map[int(k)]=int(v)
                except Exception:pass
        # 6b. One-time migration: default Bloom ("Hiệu ứng phát sáng", key 132) ON (0)
        if not prof.get('nx_bloom_on_default_v99'):
            prof.setdefault('saved_graphics',{})['132']=0
            prof.setdefault('saved_settings_v37',{})['132']=0
            cd.setting_map[132]=0
            prof['nx_bloom_on_default_v99']=True
            try:save_profile()
            except Exception:pass
            log('NX v99 set Bloom (key 132) ON by default')
        # 7. One-time restore of any virtual HUD buttons hidden (opacity=0) by Tests #82-#84
        if not prof.get('nx_restore_hud_v86'):
            restored_cnt=0
            def _restore_cui_dict(cdict):
                nonlocal restored_cnt
                if not isinstance(cdict,dict):return
                for _bk,row in cdict.items():
                    if isinstance(row,dict):
                        try:op=float(row.get('opacity',1.0))
                        except Exception:op=1.0
                        if op<0.05:
                            row['opacity']=1.0
                            row['disabled']=False
                            restored_cnt+=1
            cui_live=getattr(cd,'custom_save_config',None)
            if isinstance(cui_live,dict):
                for _sc,cfg in cui_live.items():_restore_cui_dict(cfg)
            if isinstance(saved_cui,dict):
                for _sc,cfg in saved_cui.items():_restore_cui_dict(cfg)
            arch_b1=arch.get('1')
            if isinstance(arch_b1,dict):
                for _ck in ('custom0','custom1','custom2','custom3'):
                    _restore_cui_dict(arch_b1.get(_ck))
            prof['nx_restore_hud_v86']=True
            try:save_profile()
            except Exception:pass
            if hasattr(cd,'save_local_archive'):
                try:cd.save_local_archive()
                except Exception:pass
            log('NX v86 restored virtual HUD buttons opacity=1.0 (count=%d)'%restored_cnt)
        # 8. One-time migration: hide ONLY the 9 circled virtual HUD buttons (touches stay 100% active)
        if not prof.get('nx_hide_circled_v99'):
            _hide_ids=('0','2','3','4','5','6','7','8','30','37')
            hidden_cnt=0
            def _load_cui_tbl(scheme_idx):
                try:
                    import tables
                    if scheme_idx==1 and hasattr(tables,'Setting_CustomUI2_Table'):return tables.Setting_CustomUI2_Table
                    if scheme_idx==2 and hasattr(tables,'Setting_CustomUI3_Table'):return tables.Setting_CustomUI3_Table
                    if hasattr(tables,'Setting_CustomUI1_Table'):return tables.Setting_CustomUI1_Table
                except Exception:pass
                return None
            def _hide_circled_cui_dict(cdict,tbl_mod):
                nonlocal hidden_cnt
                if not isinstance(cdict,dict):return
                for _wid in _hide_ids:
                    row=cdict.get(_wid)
                    if isinstance(row,dict):
                        row['opacity']=0.0
                        row['disabled']=False
                        hidden_cnt+=1
                    elif tbl_mod is not None:
                        try:
                            trow=tbl_mod.get_data(int(_wid))
                            if isinstance(trow,dict):
                                cdict[_wid]={
                                    'setting_type':int(_wid),
                                    'anchor_type':int(trow.get('Widget_Anchor',8)),
                                    'pos_x':float(trow.get('PositionX',0.0)),
                                    'pos_y':float(trow.get('PositionY',0.0)),
                                    'scale':float(trow.get('Scale',1.0) or 1.0),
                                    'opacity':0.0,
                                    'disabled':False,
                                }
                                hidden_cnt+=1
                        except Exception:pass
            cui_live=getattr(cd,'custom_save_config',None)
            if isinstance(cui_live,dict):
                for _sc in (0,1,2,3):
                    cfg=cui_live.get(_sc)
                    if not isinstance(cfg,dict):
                        cfg={};cui_live[_sc]=cfg
                    _hide_circled_cui_dict(cfg,_load_cui_tbl(_sc))
            if isinstance(saved_cui,dict):
                for _sc_k,cfg in saved_cui.items():
                    try:_sc_i=int(_sc_k)
                    except Exception:_sc_i=0
                    _hide_circled_cui_dict(cfg,_load_cui_tbl(_sc_i))
            arch_b1=arch.get('1')
            if isinstance(arch_b1,dict):
                for _sc_i,_ck in enumerate(('custom0','custom1','custom2','custom3')):
                    cfg=arch_b1.get(_ck)
                    if isinstance(cfg,dict):
                        _hide_circled_cui_dict(cfg,_load_cui_tbl(_sc_i))
            prof['nx_hide_circled_v99']=True
            try:save_profile()
            except Exception:pass
            if hasattr(cd,'save_local_archive'):
                try:cd.save_local_archive()
                except Exception:pass
            log('NX v99 hid circled virtual HUD buttons (count=%d)'%hidden_cnt)
        if hasattr(cd,'cache_setting'):
            try:cd.cache_setting()
            except Exception:pass
        log('V3.7 restored settings k155=%s k49=%s k3=%s schemes=%d cud=%d'%(
            cd.setting_map.get(155),cd.setting_map.get(49),cd.setting_map.get(3),
            len(getattr(cd,'custom_scheme_info',{}) or {}),len(getattr(cd,'custom_user_data',{}) or {})))
        return True
    except Exception as e:
        log('V3.7 restore settings err=%s'%e)
        return False


def _install_v37_settings_persistence():
    """V3.7: Hook ConfigData save/load paths so every control, HUD, scheme, and crosshair change persists reliably."""
    import gg
    cd=getattr(gg,'configData',None)
    if cd is None or getattr(cd,'_zuzong_v37_persist_installed',False):return
    cd._zuzong_v37_persist_installed=True

    if hasattr(cd,'load_save_data') and not hasattr(cd,'_zuzong_v37_orig_load_save_data'):
        cd._zuzong_v37_orig_load_save_data=cd.load_save_data
        def _v37_load_save_data():
            return _v37_restore_all_settings()
        cd.load_save_data=_v37_load_save_data

    # Wrap add_change (called by options, sliders, switches) so sliders/switches persist even without Close button
    if hasattr(cd,'add_change') and not hasattr(cd,'_zuzong_v37_orig_add_change'):
        cd._zuzong_v37_orig_add_change=cd.add_change
        def _v37_add_change(key,value,bitwise=0):
            r=cd._zuzong_v37_orig_add_change(key,value,bitwise)
            try:
                if int(key)==155:
                    cd._zuzong_v37_orig_add_change(157,value,0)
            except Exception:pass
            _v37_persist_all_settings(immediate=False)
            return r
        cd.add_change=_v37_add_change

    # Wrap immediate mutation methods for Custom UI, Scheme Info, Crosshair, set_setting_by_key, change_item
    for mname in ('set_setting_by_key','change_item','save_custom_data','save_custom_scheme_info',
                  'update_custom_scheme_info','send_custom_scheme_info_to_server',
                  'send_custom_user_data_to_server','send_custom_cross_hair_data_to_server',
                  'create_new_custom_ui_scheme','reset_custom_ui'):
        if hasattr(cd,mname) and not hasattr(cd,'_zuzong_v37_orig_'+mname):
            orig=getattr(cd,mname)
            setattr(cd,'_zuzong_v37_orig_'+mname,orig)
            def _make_wrap(_orig=orig,_mn=mname):
                def _wrapped(*a,**kw):
                    r=_orig(*a,**kw)
                    if _mn in ('set_setting_by_key','change_item') and len(a)>=2:
                        try:
                            if int(a[0])==155:
                                cd.setting_map[157]=int(a[1])
                        except Exception:pass
                    _v37_persist_all_settings(immediate=True)
                    return r
                return _wrapped
            setattr(cd,mname,_make_wrap())
    log('V3.7 ConfigData full settings/CustomUI/scheme/crosshair persistence hooks installed')

def install():
    global _installed
    if _installed:return
    import gg
    install_native_archive()
    attempt('V3.1 offline storage guard',install_offline_storage_guard)
    disable_local_ad_tracking()
    from sdks import UniSDK
    from ue_ui.ui_system.login.LoginSDK import LoginSDKView
    from ue_ui.ui_system.login.Login import LoginView
    from SceneManager.LabbyScene import LabbyScene
    from SceneManager.DefaultScene import DefaultScene
    from ue_ui.ui_system.Labby.Labby import LabbyView
    from ue_ui.ui_system import UISystem
    _installed=True
    UniSDK.login=lambda *a,**k:None
    LoginSDKView.on_open=login_open
    LoginSDKView._on_click_login_button=lambda *a,**k:enter_lobby()
    LoginSDKView._on_click_enter_role=lambda *a,**k:enter_lobby()
    LoginSDKView._next_state=lambda *a,**k:None
    LoginView.enter_role=lambda *a,**k:enter_lobby()
    LabbyScene.start_scene=lobby_scene_start
    LabbyScene.post_load_map=native_world_ready
    DefaultScene.post_load_map=native_world_ready
    LabbyView.on_create=lobby_create
    LabbyView.on_open=lobby_open
    LabbyView.on_click_goto_information=lambda *a:UISystem.open_playerinfo()
    LabbyView.on_show=lambda *a:None
    UISystem.start_match=start_match
    gg.rookie.guide_is_over=lambda *a:True
    gg.rookie.is_settlement_completed=lambda *a:True
    gg.rookie.is_entered_newbie_train=lambda *a:True
    gg.trainModeData.req_start_train_mode_battle=request_supported_mode
    def _v35_early_lang():
        _lang=_nx_resolve_startup_language()
        _cult='en' if _lang=='en' else 'zh-Hans'
        try:
            if hasattr(ue,'set_save_culture'):ue.set_save_culture(_cult)
            if hasattr(ue,'set_current_culture'):ue.set_current_culture(_cult)
            if hasattr(ue,'refresh_current_culture'):ue.refresh_current_culture()
        except Exception:pass
        _vp=os.path.join(directory(),'zuzong_vi.py')
        if os.path.isfile(_vp):_mod=_load_py_cached(_vp,'zuzong_vi')
        else:import zuzong_vi as _mod
        _mod.set_language(_lang)
        log('V3.5 early boot language initialized lang=%s culture=%s'%(_lang,_cult))
    attempt('V3.5 early boot language',_v35_early_lang)
    attempt('vietnamese tables',install_vietnamese)
    attempt('native mode selection',install_modes)
    attempt('graphics unlock',unlock_graphics)
    attempt('settings lifecycle',install_setting_lifecycle)
    attempt('local return lifecycle',install_local_returns)
    attempt('profile hydrate',hydrate)
    attempt('V3.7 settings persistence hooks',_install_v37_settings_persistence)
    attempt('V3.7 restore all saved settings post-hydrate',_v37_restore_all_settings)
    attempt('NX v86 Plus/Minus UI bridge',_start_nx_ui_button_bridge)
    attempt('mounted resource manifest',use_mounted_resources)
    attempt('weapon inventory',hydrate_weapons)
    attempt('weapon preview lifecycle',install_weapon_preview)
    attempt('lottery controllers',install_lotteries)
    attempt('local profile heroes pendants',install_features)
    attempt('V3.2 offline shooting practice',install_shooting_practice_offline)
    attempt('V3.2 bilingual tips/dialogs',_install_bilingual_tips_and_dialogs)
    attempt('V3.2 native settings language',install_language_settings)
    attempt('V3.3 advance skins & pasters',hydrate_advance_skins_and_pasters)
    attempt('V3.3 native Lobby CDK full-skin',install_native_cdk_offline)
    attempt('V3.2 restore saved language',lambda:apply_runtime_language(_nx_resolve_startup_language(),refresh_ui=False))
    attempt('world identity',lambda:log('world='+gg.game.uobject.get_world().get_name()))
    log('frontend hooks installed (V3.7 - Hyper Front)')

def process_command():
    global _command_mtime
    path=os.path.join(directory(),'zuzong_command.json')
    if not os.path.exists(path):return
    modified=os.stat(path).st_mtime
    if modified==_command_mtime:return
    _command_mtime=modified
    with open(path,encoding='utf8') as source:command=json.load(source)
    action=command.get('action')
    log('local command '+str(action))
    if action=='lobby':enter_lobby()
    elif action=='status':report_state()
    elif action=='inspect_fire_state':attempt('V3.5 inspect fire state',_inspect_v35_fire_state)
    elif action=='inspect_graphics':
        def _insp_gfx():
            import gg,json as _j
            cvars={}
            for cn in ('r.MobileContentScaleFactor','r.MobileContentScaleFactorInGame','r.MobileContentScaleFactorInLobby','r.ScreenPercentage','sg.ResolutionQuality','r.MobileMSAA','sg.ShadowQuality','sg.EffectsQuality','sg.TextureQuality','sg.ViewDistanceQuality','sg.PostProcessQuality','r.BloomQuality','r.MaterialQualityLevel','r.StaticMeshLODDistanceScale','r.SkeletalMeshLODBias','r.MipMapLODBias','r.DetailMode'):
                try:
                    v=ue.IConsoleManager.get_float(cn) if ('Scale' in cn or 'Percentage' in cn or 'Quality' in cn and 'Resolution' in cn) else ue.IConsoleManager.get_int(cn)
                    cvars[cn]=v
                except Exception:
                    try:cvars[cn]=ue.get_console_variable(cn)
                    except Exception:cvars[cn]=None
            prof=load_profile()
            payload={
                'in_gameplay':bool(gg.configData.get_is_in_gameplay()),
                'viewport_h':_viewport_height_px(),
                'config':{k:gg.configData.get_setting_by_key(k) for k in (167,20,138,156,143,134,132,136,137,159)},
                'saved_graphics':prof.get('saved_graphics',{}),
                'manual_resolution':prof.get('manual_resolution',{}),
                'casual_bot_difficulty':prof.get('casual_bot_difficulty',2),
                'cvars':cvars,
            }
            log('V3.6 INSPECT_GRAPHICS '+_j.dumps(payload,sort_keys=True))
        attempt('V3.6 inspect graphics',_insp_gfx)
    elif action=='controls_apply':
        import gg
        gg.configData.send_default_to_gameplay()
        gg.configData.config_helper.get_setting_config(dict(gg.configData.setting_map))
        gg.configData.send_custom_ui_to_gameplay()
        report_state()
    elif action=='controls_show_crouch':
        import gg
        scheme=gg.configData.get_setting_by_key(49)
        row=dict(gg.configData.custom_save_config.get(scheme,{}).get('7',{}))
        if row:
            row['opacity']=1.0
            gg.configData.config_helper.get_custom_ui_config({'7':row})
    elif action=='graphics':
        import gg
        value=int(command.get('quality',2))
        if value in range(5):
            gg.configData.set_all_graphic_settings(value)
            gg.configData.set_setting_by_key(167,value)
        if command.get('msaa') in (0,1,2):gg.configData.set_setting_by_key(134,int(command['msaa']))
        gg.configData.send_settings()
        if command.get('align_pso'):
            load_profile()['graphics_material_sync']=True;save_profile()
            quality=ue.IConsoleManager.get_int('r.MaterialQualityLevel')
            ue.set_console_variable('r.PSOMaterialQualityLevel',quality)
            log('V5 matched PSO material quality '+str(quality))
        report_state()
    elif action=='preview':
        import gg
        view=gg.ui.get_canvas('weapon.WeaponMain4')
        if view is not None:attempt('native preview refresh',view.on_show)
    elif action=='settings_close':
        import gg
        view=gg.ui.get_canvas('setting.SettingMain')
        if view is not None:view.close_view()
        report_state()
    elif action=='return_lobby':stage_native_transition('lobby')
    elif action=='room':
        from ue_ui.ui_system import UISystem
        UISystem.open_selfroom()
    elif action=='party':
        import zuzong_features
        zuzong_features.open_local_party(int(command.get('mode',1031)),int(command.get('map',200011031)))
    elif action=='queue':
        import zuzong_features
        zuzong_features.start_local_queue()
    elif action=='confirm_match':
        import zuzong_features
        zuzong_features.confirm_local_match()
    elif action=='confirm_hero':
        import zuzong_features
        zuzong_features.confirm_local_hero()
    elif action=='room_start':
        import gg
        view=gg.ui.get_canvas('selfroom.SelfCreateRoom')
        if view is not None:view._on_btn_ready_clicked()
    elif action=='catalog_choose':
        import gg
        view=gg.ui.get_canvas('casual.MatchMode.MatchMode')
        selected=int(command['id'])
        if view is not None and selected in __import__('zuzong_features')._local_front_modes:
            view.temp_select_mode_list=[selected]
            view.on_confirm_click()
        report_state()
    elif action=='room_leave':
        import gg
        gg.selfCreateRoomData.request_exit_room()
    elif action=='profile_entry':
        import gg
        view=gg.ui.get_canvas('Labby.Labby')
        if view is not None and view.uobject is not None:view.on_click_goto_information()
        report_state()
    elif action=='profile_weapon':
        import zuzong_features
        zuzong_features.change_exhibit_weapon(int(command['skin']),int(command.get('slot',1)))
        report_state()
    elif action=='profile_cosmetic':
        import zuzong_features
        zuzong_features.change_profile_cosmetic(command['field'],int(command['id']))
        report_state()
    elif action=='hero_equipment':
        import zuzong_features
        zuzong_features.equip_hero_part(int(command['kind']),int(command['id']),int(command.get('state',1)),int(command['hero']))
        report_state()
    elif action=='choose_hero':open_local_hero_choice(int(command['mode']),int(command['map']))
    elif action=='setup_local_match':setup_local_bot_match()
    elif action=='apply_skins':apply_local_weapon_skins()
    elif action=='apply_hero_skin':apply_local_hero_skin()
    elif action=='inspect_spawn':
        import gg
        mode=gg.game.uobject.get_world().get_property('AuthorityGameMode')
        fn=mode.find_function('GetDefaultPawnClassForController')
        log('V9 native spawn function owner=%s class=%s parameters=%s'%(fn.get_outer().get_name(),mode.get_class().get_name(),fn.properties()))
        pc=gg.game.uobject.get_player_controller()
        log('V9 native pawn defaults=%s actual=%s factory=%s'%(mode.get_property('DefaultPawnClass'),pc.get_property('Pawn').get_class(),mode.GetDefaultPawnClassForController(pc)))
    elif action=='test_native_equipment':
        import gg
        pc=gg.game.uobject.get_player_controller();ps=pc.get_property('PlayerState')
        if command.get('hero'):
            comp=next(c for c in pc.get_actor_components() if 'ChangeHero' in c.functions())
            if command.get('before'):
                ps.set_property('HeroID',0)
                comp.Server_ChangeHero(load_profile()['selected_hero'])
            else:comp.ChangeHero(load_profile()['selected_hero'])
            log('V9 diagnostic native ChangeHero requested')
        else:
            pawn=pc.get_property('Pawn')
            manager=next(c for c in pawn.get_actor_components() if c.has_property('CurrentInventory'))
            weapon=int(manager.get_property('CurrentInventory').GetInvID())
            skin=load_profile()['equipped_skins'][str(weapon)]
            comp=next(c for c in ps.get_actor_components() if 'ReplacementWeaponSkin' in c.functions())
            comp.ReplacementWeaponSkin(weapon,skin)
            if command.get('notify'):manager.ClientOnCurrentInventoryChange(manager.get_property('CurrentInventory'))
            log('V9 diagnostic native ReplacementWeaponSkin %s %s'%(weapon,skin))
    elif action=='replay_local_result':
        import zuzong_features
        with open(os.path.join(directory(),'zuzong_last_result_v9.json'),encoding='utf8') as source:
            zuzong_features._pending_result=json.load(source)
        zuzong_features.show_local_result()
    elif action=='test_short_tdm':
        import gg
        if gg.trainModeData.current_game_play_mode_id!=1031:raise ValueError('Short-match probe requires local TDM')
        world=gg.game.uobject.get_world();gs=world.get_property('GameState')
        gs.set_property('TargetKilling',10)
        log('V9 diagnostic TDM target=10; native combat determines result')
    elif action=='perf_sample':
        samples=[];started=time.perf_counter();last=[started]
        def frame_sample(delta):
            now=time.perf_counter();samples.append(now-last[0]);last[0]=now
            if now-started<8:return True
            import gg
            ordered=sorted(samples)
            data={'pid':os.getpid(),'frames':len(samples),'seconds':now-started,
                'fps':len(samples)/(now-started),'p95_ms':ordered[int(len(ordered)*.95)]*1000,
                'over50ms':sum(value>.05 for value in samples),'cvars':{},
                'settings':{str(k):gg.configData.get_setting_by_key(k) for k in (138,156,167,135)}}
            for key in ('r.MobileContentScaleFactor','r.ScreenPercentage','sg.ResolutionQuality','t.MaxFPS'):
                try:data['cvars'][key]=ue.IConsoleManager.get_float(key)
                except Exception:pass
            with open(os.path.join(directory(),'zuzong_perf_v10.json'),'w',encoding='utf8') as out:json.dump(data,out)
            log('V10 frame sample '+str(data));return False
        schedule_ticker(frame_sample,0.0)
    elif action=='resolution':
        import gg
        for key,value in ((138,command.get('height')),(156,command.get('scale'))):
            if value is not None:
                if key==138 and value not in range(5):raise ValueError('Invalid native resolution option (0..4 incl. 1440P)')
                if key==156 and value not in range(5):raise ValueError('Invalid native render scale option')
                load_profile().setdefault('manual_resolution',{})[str(key)]=int(value)
                gg.configData.set_setting_by_key(key,int(value))
        save_profile();gg.configData.send_settings()
    elif action=='cosmetics_probe':
        import gg
        data={'title_info':gg.avatarData.title_info,'sprays':list(gg.heroshowData.spray_dict.values()),
            'profile':{k:v for k,v in load_profile().items() if k in ('title_id','spray_slots','hero_spray_slots','hero_melee','manual_resolution')},
            'turn_list':gg.heroshowData.get_hero_turn_list(load_profile()['selected_hero']),'lan':{}}
        lan=sys.modules.get('zuzong_lan');client=lan._client if lan else None
        if client:data['lan']={'status':client.status,'uid':client.auth.get('uid') if client.auth else None,
            'friends':client.last_snapshot,'profiles':client.profiles}
        with open(os.path.join(directory(),'zuzong_cosmetics_v10.json'),'w',encoding='utf8') as out:json.dump(data,out,default=str)
    elif action=='equip_title':
        import gg
        gg.avatarData.request_set_title(int(command['id']))
    elif action=='equip_spray':
        import gg
        gg.heroshowData.equip_spray(int(command['id']),int(command.get('slot',1)))
    elif action=='lan_search':
        import zuzong_lan
        zuzong_lan._client.search(command.get('query',''))
    elif action=='lan_reply':
        import zuzong_lan
        zuzong_lan._client.mutate('reply',int(command['uid']),bool(command.get('accept',True)))
    elif action=='probe_inventory':
        import gg
        import unreal_engine.structs as structs
        pc=gg.game.uobject.get_player_controller();pawn=pc.get_property('Pawn')
        data={'objects':[]}
        for obj in list(pawn.get_actor_components())+list(pc.get_actor_components()):
            if not any(name in obj.functions() for name in ('GiveInventory','SwitchToDestInventory','ServerAddInventory')):continue
            row={'name':obj.get_name(),'methods':{},'structs':{},'values':{}}
            for name in obj.functions():
                if re.search('buy|giveinventory|createinventory|switchtodest|serveraddinventory',name,re.I):
                    function=obj.find_function(name);row['methods'][name]=function.properties()
                    for field in function.properties():
                        try:
                            native_struct=function.get_property_struct(field)
                            if native_struct:
                                kind=native_struct.get_name();value=getattr(structs,kind)()
                                row['structs'][name+'.'+field]={'name':kind,'fields':value.fields(),'default':native_plain(value)}
                        except Exception:pass
            for field in obj.properties():
                if re.search('inventory|bag|item',field,re.I):
                    try:row['values'][field]=native_plain(obj.get_property(field))
                    except Exception:pass
            data['objects'].append(row)
        with open(os.path.join(directory(),'zuzong_inventory_probe_v12.json'),'w',encoding='utf8') as out:json.dump(data,out,default=str)
    elif action=='probe_match':
        import gg
        world=gg.game.uobject.get_world();pc=gg.game.uobject.get_player_controller()
        mode=world.get_property('AuthorityGameMode');gs=world.get_property('GameState')
        data={'pid':os.getpid(),'world':world.get_name(),'mode_id':gg.trainModeData.current_game_play_mode_id,
              'map_id':gg.trainModeData.current_map_id,'time':time.time(),'ready':False}
        if pc and gs and gs.has_property('GSCharacterPoolStates'):
            pawn=pc.get_property('Pawn');state=pc.get_property('PlayerState')
            data.update(mode=mode.get_class().get_name() if mode else None,
                configured=bool(mode and mode.get_name() in getattr(ue,'_zuzong_configured_matches',set())),
                flow=str(gs.get_property('GameFlowState')),players=len(gs.get_property('PlayerArray')))
            data['ready']=data['configured'] and pawn is not None
            data['pool']=[{'hero':e.get_field('Character').get_property('HeroID') if e.get_field('Character') else None,
                          'dead':e.get_field('bIsDead'),'token':e.get_field('Token')} for e in gs.get_property('GSCharacterPoolStates')]
            if pawn:
                manager=next((c for c in pawn.get_actor_components() if c.has_property('CurrentInventory')),None)
                item=manager.get_property('CurrentInventory') if manager else None
                if item:
                    data['weapon']={'id':int(item.GetInvID()),'skin':native_plain(item.GetSkinInfo()),'meshes':[]}
                    for c in item.get_actor_components():
                        for field in ('MeshComp_1P','MeshComp_3P'):
                            if c.has_property(field):
                                mesh=c.get_property(field)
                                data['weapon']['meshes'].append({'field':field,'mesh':str(mesh.get_property('SkeletalMesh')) if mesh else None})
            data['inventory_skins']=[]
            if state:
                for comp in state.get_actor_components():
                    if not comp.has_property('CacheInventories'):continue
                    for inventory in comp.get_property('CacheInventories'):
                        if 'GetSkinInfo' not in inventory.functions():continue
                        row={'id':int(inventory.GetInvID()),'actor':inventory.get_name(),'skin':native_plain(inventory.GetSkinInfo())}
                        for asset in inventory.get_actor_components():
                            if asset.has_property('CacheSkinClass'):
                                cls=asset.get_property('CacheSkinClass')
                                row['native_class']=cls.get_path_name() if cls else None
                                row['asset_types']=[int(k) for k in asset.get_property('InvAssetInfos')]
                            if asset.has_property('SoundWeaponGunSkinCache'):
                                sound=asset.get_property('SoundWeaponGunSkinCache')
                                row['skin_sound']=sound.get_path_name() if sound else None
                        data['inventory_skins'].append(row)
            data['roster_sex']=[{'id':int(k),'sex':v.get('sex')} for k,v in gg.commonRoomData.all_player_info.items()]
        with open(os.path.join(directory(),'zuzong_match_probe_v12.json'),'w',encoding='utf8') as out:json.dump(data,out,default=str)
    elif action=='probe_shop':
        import gg
        view=gg.ui.get_canvas('weapon.WeaponShop3')
        data={'pid':os.getpid(),'top':gg.ui.get_top_canvas_name(),'slots':[]}
        if view:
            data.update(left=view.custom_left_weapon_id,right=view.custom_right_weapon_id,page=view.selected_page)
            for row in view.custom_left_entries.values():
                for widget in row.values():
                    py=widget.get_py_proxy()
                    data['slots'].append({'id':py.item_id,'name':str(widget.TextBlock_Name.get_text()),'price':str(widget.TextBlock_Coins.get_text())})
        with open(os.path.join(directory(),'zuzong_shop_probe_v12.json'),'w',encoding='utf8') as out:json.dump(data,out,default=str)
    elif action=='inspect_local_ui':
        import gg
        data={'pid':os.getpid(),'top':gg.ui.get_top_canvas_name(),'objects':[]}
        for obj in (gg.game.uobject,gg.configData.config_helper.uobject):
            row={'name':obj.get_name(),'methods':{}}
            for name in obj.functions():
                if re.search('custom|weapon|shop|mall|spectat',name,re.I):row['methods'][name]=obj.find_function(name).properties()
            data['objects'].append(row)
        with open(os.path.join(directory(),'zuzong_local_ui_v11.json'),'w',encoding='utf8') as out:json.dump(data,out,default=str)
    elif action=='inspect_spectator':
        import gg
        pc=gg.game.uobject.get_player_controller();world=pc.get_world();mode=world.get_property('AuthorityGameMode');gs=world.get_property('GameState')
        targets=[pc,mode,gs]+list(pc.get_actor_components())
        targets += [a for a in world.all_actors() if a.get_class().get_name().startswith('BP_PlayerState_')]
        data={'pid':os.getpid(),'time':time.time(),'world':world.get_name(),'mode_id':gg.trainModeData.current_game_play_mode_id,
              'view_target':str(pc.GetViewTarget()),'flow':str(gs.get_property('GameFlowState')),'objects':[]}
        own=pc.get_property('PlayerState');main=own.get_property('MainCharacter')
        data['own_main']=str(main)
        data['pool']=[dict(own=e.get_field('Character')==main,dead=e.get_field('bIsDead'),token=e.get_field('Token')) for e in gs.get_property('GSCharacterPoolStates')]
        comp=next((c for c in pc.get_actor_components() if 'GetSpectatedPlayerState' in c.functions()),None)
        target=comp.GetSpectatedPlayerState() if comp else None
        character=target.get_property('MainCharacter') if target else None
        data['spectated_character']=str(character)
        data['camera_matches_native_target']=character is not None and pc.GetViewTarget()==character
        from unreal_engine.classes import WidgetBlueprintLibrary,Object
        cls=ue.load_object(Object,'/Game/Blueprints/UI/GameHUD/System/OB/BP_HUD_ObserveBottomInfo.BP_HUD_ObserveBottomInfo_C')
        widgets=WidgetBlueprintLibrary.get_cdo().GetAllWidgetsOfClass(WorldContextObject=pc,WidgetClass=cls,TopLevelOnly=False)
        if len(widgets)==1 and isinstance(widgets[0],(list,tuple)):widgets=widgets[0]
        data['observer_hud']=[dict(name=w.get_name(),target=str(w.get_property('SpectatedPS')),
                                  matches_native_target=target is not None and w.get_property('SpectatedPS')==target) for w in widgets]
        for obj in targets:
            if obj is None:continue
            fields=[k for k in obj.properties() if re.search('spectat|playerarray|serverid|serverteam|heroID|isconnected|playername|isdead|statename',k,re.I)]
            row={'name':obj.get_name(),'fields':{},'methods':{}}
            for field in fields:
                try:row['fields'][field]=native_plain(obj.get_property(field))
                except Exception:pass
            for name in obj.functions():
                if re.search('spectat|viewnext|viewprev|viewtarget',name,re.I):row['methods'][name]=obj.find_function(name).properties()
            data['objects'].append(row)
        data['players']=[]
        for state in gs.get_property('PlayerArray'):
            row={'name':state.get_name(),'can_spectate':bool(mode.CanSpectate(pc,state)),'components':[]}
            row['pawn']=str(state.GetPawn()) if 'GetPawn' in state.functions() else None
            for target in [state]+list(state.get_actor_components()):
                item={'name':target.get_name(),'values':{},'methods':{}}
                for field in target.properties():
                    if re.search('team|camp|charact|dead|alive|pawn|serverid|playerid|life|health',field,re.I):
                        try:item['values'][field]=native_plain(target.get_property(field))
                        except Exception:pass
                for name in target.functions():
                    if re.search('team|spectat|dead|alive|pawn',name,re.I):item['methods'][name]=target.find_function(name).properties()
                row['components'].append(item)
            data['players'].append(row)
        with open(os.path.join(directory(),'zuzong_spectator_v11.json'),'w',encoding='utf8') as out:json.dump(data,out,default=str)
    elif action=='spectate_next':
        import gg
        pc=gg.game.uobject.get_player_controller()
        comp=next(c for c in pc.get_actor_components() if 'SwitchNextSpectator' in c.functions())
        log('V11 native spectator switch parameters '+str(comp.find_function('SwitchNextSpectator').properties()))
        comp.SwitchNextSpectator(NextOrPrev=int(command.get('next',1)))
    elif action=='test_bomb_death':
        import gg
        from tables import GameplayMode_Table
        if GameplayMode_Table.get_var(gg.trainModeData.current_game_play_mode_id,'GameplayModePath') not in ('BM','IM','Storm'):
            raise ValueError('Death probe requires a local bomb mode')
        pc=gg.game.uobject.get_player_controller();world=pc.get_world();own=pc.get_property('PlayerState')
        gs=world.get_property('GameState')
        if str(gs.get_property('GameFlowState'))!='InProgress':return
        pawn=pc.get_property('Pawn');candidates=[]
        for actor in world.all_actors():
            if actor==pawn or not actor.get_class().get_name().startswith('BP_Hero') or actor.IsInPool():continue
            state=actor.get_property('PlayerState')
            if state is None:continue
            entry=next((e for e in gs.get_property('GSCharacterPoolStates') if e.get_field('Character')==actor),None)
            if entry is None or entry.get_field('bIsDead'):continue
            own_team=sync_local_native_team(own)
            if sync_local_native_team(state)!=own_team:candidates.append(actor)
        if candidates and pawn:
            enemy=candidates[int(command.get('enemy',0))%len(candidates)]
            distance=max(150,min(600,int(command.get('distance',220))))
            pawn.set_actor_location(enemy.get_actor_location()+enemy.GetActorForwardVector()*distance)
            log('V11 death probe moved local player near enemy '+enemy.get_name())
    elif action=='inspect_skin':
        import gg
        pc=gg.game.uobject.get_player_controller();pawn=pc.get_property('Pawn')
        manager=next(c for c in pawn.get_actor_components() if c.has_property('CurrentInventory'))
        item=manager.get_property('CurrentInventory')
        data={'pid':os.getpid(),'pawn':pawn.get_name(),'item':item.get_name(),'skin':native_plain(item.GetSkinInfo()),'components':[]}
        skin_id=load_profile().get('equipped_skins',{}).get(str(int(item.GetInvID())))
        if skin_id:
            preload_native_weapon_skin(skin_id)
            cls=_preloaded_skin_classes.get(skin_id)
            if cls:
                defaults=cls.get_cdo()
                data['native_skin_class']={'name':cls.get_name(),'properties':defaults.properties(),'values':{}}
                for field in defaults.properties():
                    if re.search('asset|mesh|skin|anim|material',field,re.I):
                        try:data['native_skin_class']['values'][field]=native_plain(defaults.get_property(field))
                        except Exception:pass
        for target in [pawn,item]+list(pawn.get_actor_components())+list(item.get_actor_components()):
            row={'name':target.get_name(),'class':target.get_class().get_name(),'values':{},'functions':target.functions()}
            row['asset_functions']={name:target.find_function(name).properties() for name in target.functions()
                if re.search('asset|mesh|skin|fpp|tpp|owner',name,re.I)}
            for key in target.properties():
                if re.search('skin|mesh|material|arm|asset|resource',key,re.I):
                    try:row['values'][key]=native_plain(target.get_property(key))
                    except Exception:pass
            data['components'].append(row)
        mode=pawn.get_world().get_property('AuthorityGameMode')
        data['pool_manager']=[{name:c.find_function(name).properties() for name in c.functions()
            if re.search('pool|character|load',name,re.I)} for c in mode.get_actor_components() if 'PoolManager' in c.get_name()]
        with open(os.path.join(directory(),'zuzong_skin_probe_v9.json'),'w',encoding='utf8') as out:json.dump(data,out,default=str)
    elif action=='test_respawn':
        import gg
        if gg.trainModeData.current_game_play_mode_id!=1031:raise ValueError('Respawn test requires a local TDM match')
        world=gg.game.uobject.get_world();pc=gg.game.uobject.get_player_controller()
        own_team=pc.get_property('PlayerState').get_property('ServerTeamId')
        enemies=[]
        for actor in world.all_actors():
            if actor.get_class().get_name()!='BP_Hero06_C' or actor.IsInPool():continue
            other=actor.get_property('PlayerState')
            if other and other.get_property('ServerTeamId')!=own_team:enemies.append(actor)
        fields=pc.find_function('ServerTeleportTo').properties()
        log('V8 respawn test native teleport fields='+str(fields))
        if enemies and len(fields)==2:
            enemy=enemies[0]
            pc.ServerTeleportTo(enemy.get_actor_location()+ue.FVector(150,0,0),enemy.get_actor_rotation())
            log('V8 respawn test moved local player near enemy '+enemy.get_name())
    elif action=='native_test_bots':
        import gg
        world=gg.game.uobject.get_world()
        if world.get_name()!='C_Redmaple':raise ValueError('AI probe is restricted to the local Redmaple test')
        gg.ui.close_all_ui()
        from Utility import Utility
        Utility.OnOpen_WorldRendering(True)
        mode=world.get_property('AuthorityGameMode')
        for comp in mode.get_actor_components():
            if comp.get_name().startswith('BF_GameModeComp_AI_C_'):
                from unreal_engine.classes import Object
                tree=ue.load_object(Object,'/Game/Blueprints/AI/BehaviorTree/BT_TDM/BT_TDM_Rookie.BT_TDM_Rookie')
                pc=gg.game.uobject.get_player_controller()
                pawn=pc.get_property('Pawn')
                starts=[a for a in world.all_actors() if a.get_name().startswith('BFPlayerStart')]
                spot=starts[-1]
                log('V8 native AI spawn test tree=%s spot=%s'%(tree,spot))
                from unreal_engine.enums import ESpawnAIType
                spawned=comp.GameModeGenerateAI_Immediate(Location=spot.get_actor_location(),Rotator=spot.get_actor_rotation(),
                    BehaviorTreeTemplate=tree,DefaultCharacter=pawn.get_class(),AutoReborn=True,
                    TeamAlias=2,RebornTimeBase=3.0,HeroID=20000006,SpawnType=ESpawnAIType.From_Command,pStartSpot=spot)
                log('V8 native AI spawn result '+str(spawned))
    elif action=='inspect_native_mode':
        import gg
        world=gg.game.uobject.get_world()
        obj=world.get_property('AuthorityGameMode')
        data={'pid':os.getpid(),'world':world.get_name(),'mode':obj.get_name() if obj else None}
        if obj:
            data['api']=[name for name in dir(obj) if not name.startswith('_')]
            for name in ('functions','properties'):
                try:data[name]=[str(x) for x in getattr(obj,name)()]
                except Exception:data[name]=traceback.format_exc()
            targets=[obj]
            targets.append(gg.game.uobject)
            try:targets+=list(obj.get_actor_components())
            except Exception:pass
            try:targets.append(gg.game.uobject.get_player_controller())
            except Exception:pass
            try:targets+=list(gg.game.uobject.get_player_controller().get_actor_components())
            except Exception:pass
            try:
                game_state=world.get_property('GameState')
                targets.append(game_state);targets+=list(game_state.get_actor_components())
            except Exception:data['state_error']=traceback.format_exc()
            data['afk_console']=str(ue.IConsoleManager.get_objects_containing('AFK'))
            data['afk_api']=[name for name in dir(ue) if 'afk' in name.lower()]
            try:
                pool=game_state.get_property('GSCharacterPoolStates')
                data['pool']=[str(item) for item in pool]
                data['pool_api']=dir(pool[0]) if pool else []
                data['pool_values']=[item.as_dict() for item in pool]
                data['pool_fields']=pool[0].fields() if pool else []
            except Exception:data['pool_error']=traceback.format_exc()
            try:
                from unreal_engine.structs import BFWeaponSkinItem
                item=BFWeaponSkinItem()
                data['weapon_skin_fields']=item.fields();data['weapon_skin_default']=item.as_dict()
            except Exception:data['weapon_skin_error']=traceback.format_exc()
            data['skin_structs']={}
            import unreal_engine.structs as native_structs
            for name in ('SkinItem','WeaponSkinInfo','WeaponSkinItem','BFWeaponSkinItem'):
                try:
                    value=getattr(native_structs,name)()
                    data['skin_structs'][name]={'fields':value.fields(),'values':value.as_dict()}
                except Exception as error:data['skin_structs'][name]={'error':str(error)}
            data['skin_list_constructors']={}
            for kind in ('int','SkinItem','WeaponSkinItem','BFWeaponSkinItem','WeaponSkinInfo'):
                try:
                    value=native_structs.WeaponSkinListItem()
                    value.set_field('ItemID',206000001)
                    if kind=='int':item=11000188
                    elif kind=='WeaponSkinInfo':item=native_structs.WeaponSkinInfo()
                    else:item=getattr(native_structs,kind)(SkinID=11000188)
                    value.set_field('CurrentWeaponSkinList',[item])
                    data['skin_list_constructors'][kind]={'ok':True,'value':value.as_dict()}
                except Exception as error:data['skin_list_constructors'][kind]={'error':str(error)}
            try:
                from unreal_engine.classes import BFGameStatics
                data['skin_statics']=[name for name in BFGameStatics.get_cdo().functions() if re.search('skin|inventory|item',name,re.I)]
            except Exception:data['skin_statics_error']=traceback.format_exc()
            data['inventory_defaults']={}
            from tables import Weapons_Table
            from unreal_engine.classes import Object
            for weapon_id in (201000002,206000001):
                try:
                    path=Weapons_Table.get_var(weapon_id,'Weapon_Blueprint02_Path')
                    defaults=ue.load_object(Object,path).get_cdo()
                    data['inventory_defaults'][str(weapon_id)]={'path':path,'id':str(defaults.GetInvID())}
                except Exception:data['inventory_defaults'][str(weapon_id)]={'error':traceback.format_exc()}
            try:targets.append(gg.game.uobject.get_player_controller().get_property('CheatManager'))
            except Exception:pass
            targets += [actor for actor in world.all_actors() if re.search('AIStart|PlayerStart',actor.get_name())][:20]
            try:
                pc=gg.game.uobject.get_player_controller()
                hud=pc.GetHUD()
                if hud:targets.append(hud)
                for key in ('Pawn','PlayerState'):
                    child=pc.get_property(key)
                    if child:
                        targets.append(child);targets+=list(child.get_actor_components())
            except Exception:pass
            try:
                pawn=pc.get_property('Pawn') or pc.get_property('PlayerState').get_property('MainCharacter')
                inv=next(comp for comp in pawn.get_actor_components() if comp.has_property('CurrentInventory'))
                item=inv.get_property('CurrentInventory')
                if item:targets.append(item);targets+=list(item.get_actor_components())
            except Exception:data['inventory_error']=traceback.format_exc()
            data['objects']=[]
            for target in targets:
                if target is None:continue
                entry={'name':target.get_name(),'functions':target.functions(),'properties':target.properties()}
                entry['relevant_functions']={}
                for name in target.functions():
                    if re.search('bot|ai|guide|tutorial|train|hero|skin|item|inventory|reborn|revive|camp|team|ready|flow|state|match|afk',name,re.I) or 'AI' in target.get_name() and not name.startswith(('K2_','GetOwner')):
                        try:
                            function=target.find_function(name)
                            entry['relevant_functions'][name]=function.properties()
                            if name.startswith('GameModeGenerateAI'):
                                entry.setdefault('parameter_types',{})[name]={}
                                for key in function.properties():
                                    try:kind=str(function.get_property_struct(key))
                                    except Exception as error:kind=str(error)
                                    entry['parameter_types'][name][key]=kind
                        except Exception:pass
                entry['values']={}
                for key in ('NumPlayers','NumBots','MatchState','StateName','Pawn','PlayerState','CheatManager','RoomMode','bViewportUnveiled','Tags','StartTag','PlayerStartTag','TeamAlias','TeamIndex','DefaultCharacter','DefaultItemInfo','DefaultAIController','AIPlayerInfoArray','AiLabBehaviorTreeTemplate','RobotBehaviorTreeTemplateLevel','HeroID','HeroSkinID','MainCharacter','HeroItems','TeamID','TargetKilling','InProgressTime','GSCharacterPoolStates','GivingItemsEachLife','WeaponSkins','WeaponSkinList','KnifeSkinID','CurKnifeSkinID','ServerID','bIsConnected','InventoryID','GoodsID','WeaponID','ItemID','SkinID','WeaponSkinID','SkinInfo','MinAfkTime'):
                    if key in target.properties():
                        try:entry['values'][key]=str(target.get_property(key))
                        except Exception:pass
                data['objects'].append(entry)
                if target.has_property('WeaponSkinList'):
                    rows=target.get_property('WeaponSkinList')
                    data['skin_rows']=[row.as_dict() for row in rows[:3]]
                    data['skin_struct']=str(rows[0]) if rows else None
                if 'GetInvID' in target.functions():
                    data['current_inventory_id']=str(target.GetInvID())
                    data['current_skin_info']=target.GetSkinInfo().as_dict()
            data['ai_actors']=[{'name':a.get_name(),'class':a.get_class().get_name()} for a in world.all_actors() if re.search('AI|Bot|Hero|Spawn',a.get_name())][:100]
            data['characters']=[{'name':a.get_name(),'class':a.get_class().get_name()} for a in world.all_actors() if a.get_class().get_name().startswith(('BP_Hero','BP_BFCommonAIController'))]
        with open(os.path.join(directory(),'zuzong_native_mode.json'),'w',encoding='utf8') as out:json.dump(data,out,default=str)
    elif action=='inspect_stats':
        import gg
        from unreal_engine.classes import BFGameStatics
        world=gg.game.uobject.get_world();gs=world.get_property('GameState')
        data={'pid':os.getpid(),'world':world.get_name(),'objects':[]}
        targets=[gs,gg.configData.config_helper.uobject]
        for comp in gs.get_actor_components():
            if comp.has_property('TeamArray'):targets+=list(comp.get_property('TeamArray'))
        for team in list(targets):
            if team and team.has_property('PrivatedInfo'):
                value=team.get_property('PrivatedInfo')
                if hasattr(value,'properties'):targets.append(value)
        for actor in world.all_actors():
            if actor.get_class().get_name().startswith('BP_PlayerState_'):targets.append(actor)
        for target in targets:
            if target is None:continue
            row={'name':target.get_name(),'properties':target.properties(),'functions':target.functions(),'values':{}}
            if 'GetTeamPlayers' in target.functions():
                try:
                    members=target.GetTeamPlayers()
                    row['team_players']=native_plain(members)
                    row['team_players_type']=str(type(members))
                except Exception as error:row['team_players_error']=str(error)
            for field in target.properties():
                if re.search('player|team|stat|kill|dead|death|assist|score|round|result|data|info',field,re.I):
                    try:
                        value=target.get_property(field)
                        row['values'][field]=native_plain(value)
                    except Exception:pass
            data['objects'].append(row)
        data['statics']={name:BFGameStatics.get_cdo().find_function(name).properties() for name in BFGameStatics.get_cdo().functions() if re.search('stat|player|kill|score|data',name,re.I)}
        data['game_api']=[n for n in dir(gg.game.uobject) if re.search('stat|player|battle|score|kill|data',n,re.I)]
        data['controller_types']=[{'pawn':a.get_name(),'pooled':a.IsInPool(),
            'controller':str(a.get_property('Controller')),'state':str(a.get_property('PlayerState'))}
            for a in world.all_actors() if a.get_class().get_name().startswith('BP_Hero')]
        output=os.path.join(directory(),'zuzong_stats_probe.json')
        with open(output+'.tmp','w',encoding='utf8') as out:json.dump(native_plain(data),out,default=str)
        os.replace(output+'.tmp',output)
    elif action=='inspect_client':
        import importlib.util
        for name in ('ue_ui.ui_system.selfroom','ue_ui.ui_system.selfroom.SelfCreateRoom'):
            attempt('V6 module spec '+name,lambda:log(str(importlib.util.find_spec(name))))
        report_state()
    elif action=='check_lzma':
        import lzma
        log('V6 standard lzma decoder available='+str(hasattr(lzma,'decompress')))
    elif action=='export_asset_tables':
        import importlib
        data={name:dict(importlib.import_module('tables.'+name).get_all()) for name in ('HeroSkin_Table','Treasure_Table','Heros_Table')}
        with open(os.path.join(directory(),'zuzong_asset_tables.json'),'w',encoding='utf8') as target:json.dump(data,target,ensure_ascii=False)
    elif action=='mode':start_mode(int(command['mode']),int(command['map']))
    elif action=='ui':
        import gg
        allowed={'friend.FriendMain','setting.SettingMain','Labby.Labby','casual.MatchMode.MatchMode','Lottery.LotteryCollectionV2','weapon.WeaponEntrance','weapon.WeaponShop3','Train.TrainMainUI','inventory.Inventory','hero.V2.HeroInfo','playerinfo.PlayerInfo','playerinfo.PlayerRename'}
        if command.get('name') in allowed:
            gg.ui.close_ui_ex(command['name'])
            if command['name']=='Lottery.LotteryCollectionV2':
                gg.ui.open_stack_ui(command['name'],False,8201)
            elif command['name']=='setting.SettingMain':
                gg.configData.set_is_in_gameplay(_boot_target=='match')
                gg.ui.open_stack_ui(command['name'],False)
            elif command['name']=='hero.V2.HeroInfo':
                from ue_ui.ui_system import UISystem
                UISystem.open_hero()
            elif command['name']=='playerinfo.PlayerInfo':
                gg.ui.open_stack_ui(command['name'],False,load_profile()['uid'],0)
            else:gg.ui.open_stack_ui(command['name'],False)
            log('ui top='+str(gg.ui.get_top_canvas_name()))
    elif action=='reload':
        # Development loop for this separately installed copy, with a fixed local path.
        path=os.path.join(directory(),'zuzong_runtime.py')
        module=types.ModuleType('zuzong_runtime_next')
        sys.modules['zuzong_runtime_next']=module
        with open(path,encoding='utf8') as source:exec(compile(source.read(),path,'exec'),module.__dict__)
        _retained.append(module);module.start(resume=True)
        return False
    return True

def tick(delta):
    global _ready,_last_tick,_pending_mode
    try:
        if not _ready:
            if 'gg' not in sys.modules:return True
            import gg
            if not gg.game or not gg.configData or not gg.ui:return True
            install()
            if time.time()-_born<25:return True
            _ready=True
            if _pending_mode is not None:
                pair=_pending_mode;_pending_mode=None
                start_mode(*pair)
            elif _pending_frontend:
                enter_lobby()
            elif _boot_target=='lobby':
                from common.Enum import SceneType
                gg.game.change_ui_manager(SceneType.LabbyScene)
                open_native_lobby()
            elif _boot_target=='start':
                gg.ui.close_all_ui()
                gg.ui.open_stack_ui('login.LoginSDK',False)
                log('local start screen shown')
            else:log('native match world retained after bootstrap')
        if process_command() is False:return False
        import zuzong_features
        attempt('local original matchmaking flow',zuzong_features.tick_party)
        attempt('experimental LAN requests',_v313_lan_tick)
        if 'zuzong_lan' in sys.modules:attempt('LAN friend events',sys.modules['zuzong_lan'].tick)
        if _boot_target=='match':
            attempt('capture native local match result',zuzong_features.capture_local_result)
            attempt('native match lifecycle trace',trace_local_match)
            attempt('native bomb spectator handoff',resume_native_bomb_spectator)
            attempt('V3.2 bomb AI anti-stuck',_tick_bomb_ai_unstuck)
            attempt('native current hero skin',apply_local_hero_skin)
            attempt('native current weapon skin',apply_current_weapon_skin)
    except Exception:
        if time.time()-_last_tick>10:
            _last_tick=time.time();log(traceback.format_exc())
    return True

def start(resume=False):
    global _timer,_command_mtime,_ready,_boot_target,_pending_mode,_pending_frontend
    command=os.path.join(directory(),'zuzong_command.json')
    if os.path.exists(command):_command_mtime=os.stat(command).st_mtime
    path=os.path.join(directory(),'zuzong_session_v4.json')
    try:
        with open(path,encoding='utf8') as source:session=json.load(source)
        if session.get('pid')==os.getpid():_boot_target=session.get('destination','start')
    except FileNotFoundError:pass
    if not resume:
        next_path=os.path.join(directory(),'zuzong_next_start.json')
        try:
            with open(next_path,encoding='utf8') as source:pending=json.load(source)
            mode_id=int(pending.get('mode',0));map_id=int(pending.get('map',0))
            if pending.get('pending') and pending.get('destination')=='lobby':
                _pending_frontend=True
                with open(next_path,'w',encoding='utf8') as out:json.dump({'pending':False},out)
            elif pending.get('pending') and 1000<=mode_id<=6000 and map_id>0:
                _pending_mode=(mode_id,map_id)
                with open(next_path,'w',encoding='utf8') as out:json.dump({'pending':False},out)
                log('clean startup destination training')
        except FileNotFoundError:pass
    if resume:
        install();_ready=True
    attempt('V3.1 early storage guard',install_early_storage_guard)
    log('runtime lobby v4 starting (V3.7 - Hyper Front)')
    _timer=ue.add_ticker(tick,1.0)

"""Bounded local detours around static blockers on Civic; no position writes."""

def _v312_grid_route(origin,goal,point_at,edge_clear,limit=150,step=96.0,max_cells=10):
    import heapq,math
    def distance(a,b):return math.hypot(a[0]-b[0],a[1]-b[1])
    start=(0,0);points={start:origin};cost={start:0.0};parent={};closed=set()
    queue=[(distance(origin,goal),0,start)];serial=0
    while queue and len(closed)<limit:
        _,_,key=heapq.heappop(queue)
        if key in closed:continue
        closed.add(key);a=points[key]
        if distance(a,goal)<=step*1.45:
            clear=edge_clear(a,goal);yield None
            if clear:
                route=[goal];k=key
                while k!=start:route.append(points[k]);k=parent[k]
                route.reverse();return route
        for dx,dy in ((1,0),(-1,0),(0,1),(0,-1),(1,1),(-1,1),(1,-1),(-1,-1)):
            nxt=(key[0]+dx,key[1]+dy)
            if nxt in closed or abs(nxt[0])>max_cells or abs(nxt[1])>max_cells:continue
            if nxt not in points:
                points[nxt]=point_at(origin[0]+nxt[0]*step,origin[1]+nxt[1]*step,a[2]);yield None
            b=points[nxt]
            if b is None:continue
            value=cost[key]+distance(a,b)
            if value>=cost.get(nxt,float('inf')):continue
            clear=edge_clear(a,b);yield None
            if not clear:continue
            cost[nxt]=value;parent[nxt]=key;serial+=1
            heapq.heappush(queue,(value+1.05*distance(b,goal),serial,nxt))
    return None


def _v312_physical_queries(world,pawn,nav):
    from unreal_engine.classes import KismetSystemLibrary
    ks=KismetSystemLibrary.get_cdo();cap=pawn.get_property('RootComponent')
    # Contact tolerance only; the real pawn capsule is never resized. Inflating
    # the probe at a touching wall would reject every escape, including away.
    radius=max(1.0,float(cap.GetScaledCapsuleRadius())-0.5)
    half=float(cap.GetScaledCapsuleHalfHeight())
    movement=_v35_get_char_movement(pawn)
    step=float(movement.get_property('MaxStepHeight')) if movement is not None and movement.has_property('MaxStepHeight') else 45.0
    step=max(0.0,min(45.0,step))
    ignore=[pawn]
    def floor_at(x,y,reference):
        result=ks.LineTraceSingleForObjects(WorldContextObject=world,
            Start=ue.FVector(x,y,reference-half+step+6.0),End=ue.FVector(x,y,reference-half-step-10.0),
            ObjectTypes=[0],bTraceComplex=False,ActorsToIgnore=ignore,DrawDebugType=0,bIgnoreSelf=True)
        if not result or not result[0]:return None
        hit=result[-1]
        if float(hit.impact_normal.z)<0.7:return None
        z=float(hit.impact_point.z)+half+0.2
        return (float(x),float(y),z) if abs(z-reference)<=step+3.0 else None
    def point_at(x,y,reference):
        projected=nav.K2_ProjectPointToNavigation(WorldContextObject=world,Point=ue.FVector(x,y,reference-half),QueryExtent=ue.FVector(20,20,step*2+20))
        if not projected or not projected[0]:
            return floor_at(x,y,reference) if _v312_gap_authored_passage(world,(x,y,reference-half),(x,y,reference-half)) else None
        q=projected[1]
        if abs(float(q.x)-x)>22 or abs(float(q.y)-y)>22:
            return floor_at(x,y,reference) if _v312_gap_authored_passage(world,(x,y,reference-half),(x,y,reference-half)) else None
        p=floor_at(x,y,float(q.z)+half)
        return p if p is not None and abs(p[2]-reference)<=step*2+6 else None
    def edge_clear(a,b):
        # Check support in the middle too: a projected endpoint can straddle a gap.
        mid=floor_at((a[0]+b[0])*0.5,(a[1]+b[1])*0.5,(a[2]+b[2])*0.5)
        if mid is None or abs(mid[2]-a[2])>step+3 or abs(b[2]-mid[2])>step+3:return False
        # Reserve the motor's native step allowance below the body while keeping
        # the actual head height and radius. Floor checks bound climb/drop height.
        lift=step*0.5+2.0;h=max(radius,half-step*0.5)
        result=ks.CapsuleTraceSingleForObjects(WorldContextObject=world,
            Start=ue.FVector(a[0],a[1],a[2]+lift),End=ue.FVector(b[0],b[1],b[2]+lift),
            Radius=radius,HalfHeight=h,ObjectTypes=[0],bTraceComplex=False,ActorsToIgnore=ignore,DrawDebugType=0,bIgnoreSelf=True)
        if result is not None and not result[0]:return True
        # Only shallow initial wall contact at the real pawn's current position.
        if not result or float(result[-1].time)>0.001:return False
        current=pawn.get_actor_location()
        if _v32_vec_dist2d(a,(current.x,current.y,current.z))>2.0:return False
        import math
        dx,dy=b[0]-a[0],b[1]-a[1];length=math.hypot(dx,dy)
        if length<16:return False
        n=result[-1].impact_normal
        # A vehicle next to a wall can leave only a narrow oblique exit. The
        # old 0.8 cone rejected it despite clear full-body sweeps. Require actual
        # outward motion; the <=8uu clearance proof still bounds initial contact.
        if abs(float(n.z))>0.2 or (dx*float(n.x)+dy*float(n.y))/length<=0.1:return False
        t=8.0/length;escape=tuple(a[i]+(b[i]-a[i])*t for i in range(3))
        support=floor_at(*escape)
        if support is None or abs(support[2]-escape[2])>3:return False
        # Prove full probe clearance after <=8uu and for all remaining travel.
        retry=ks.CapsuleTraceSingleForObjects(WorldContextObject=world,
            Start=ue.FVector(escape[0],escape[1],escape[2]+lift),End=ue.FVector(b[0],b[1],b[2]+lift),
            Radius=radius,HalfHeight=h,ObjectTypes=[0],bTraceComplex=False,ActorsToIgnore=ignore,DrawDebugType=0,bIgnoreSelf=True)
        return bool(retry is not None and not retry[0])
    return point_at,edge_clear


def _v312_civic_goal(nav,world,ctrl,loc):
    target=_v312_gap_task_target(ctrl,loc)
    if target is None:return None
    path=_v39_complete_path(nav,world,ctrl,ue.FVector(*loc),target)
    if path is None:path=_v312_partial_prefix(nav,world,ctrl,loc,target)
    if path is None:return None
    points=list(path.get_property('PathPoints'))
    half=float(ctrl.get_property('Pawn').get_property('RootComponent').GetScaledCapsuleHalfHeight())
    # Projecting a capsule centre can select the floor above its feet. A short
    # prefix on that upper island is not a reachable prefix for this character.
    if not points or abs(float(points[0].z)-(loc[2]-half))>48:return None
    remaining=650.0;previous=(loc[0],loc[1],float(points[0].z));goal=None
    for p in points[1:]:
        xyz=(float(p.x),float(p.y),float(p.z));d=_v32_vec_dist2d(previous,xyz)
        if d>=remaining and d>0:
            t=remaining/d;goal=tuple(previous[i]+(xyz[i]-previous[i])*t for i in range(3));break
        remaining-=d;previous=xyz;goal=xyz
    if goal is None or _v32_vec_dist2d(loc,goal)<70:return None
    return goal




def _v312_partial_prefix(nav,world,ctrl,loc,target):
    # A partial path is not a complete route to the objective. Its reachable
    # prefix can still get a stranded bot to the near side of a later gap/ramp.
    args=dict(WorldContextObject=world,PathStart=ue.FVector(*loc),PathEnd=target,PathfindingContext=ctrl)
    if ctrl.has_property('DefaultNavigationFilterClass'):args['FilterClass']=ctrl.get_property('DefaultNavigationFilterClass')
    path=nav.FindPathToLocationSynchronously(**args)
    if path is None or not path.IsValid() or not path.IsPartial():return None
    points=list(path.get_property('PathPoints'))
    if len(points)<2:return None
    first,last=points[0],points[-1]
    if _v32_vec_dist2d(loc,(first.x,first.y,first.z))>80:return None
    if _v32_vec_dist2d(loc,(last.x,last.y,last.z))<120:return None
    return path


def _v312_plan_civic(nav,world,ctrl,tr,loc,now):
    if world.get_name()!='C_RavenCity':return False
    _v312_ensure_fast_navigation()
    state=_nav_recovery_state.setdefault('v312_plan_budget',{'last':0.0})
    # Deferred work is not a failed attempt: the caller must not apply cooldown.
    if now-state['last']<0.15:return None
    if sum(bool(t.get('physical_plan')) for t in _bomb_ai_trackers.values() if isinstance(t,dict))>=2:return None
    state['last']=now
    goal=_v312_civic_goal(nav,world,ctrl,loc)
    # A tiny reachable prefix can lead only sideways to the lip of a Nav gap.
    # Repeating that prefix made bots oscillate 140uu for a whole round. Prefer
    # the authored, body-checked crossing when that same native path is partial.
    candidate=_v312_gap_goal(nav,world,ctrl,loc) if goal is None or _v32_vec_dist2d(loc,goal)<180.0 else None
    if candidate is not None:
        end,passage=candidate
        tr['physical_plan']={'generator':_v312_passage_then_prefix(nav,world,ctrl,loc,end,goal),
            'origin':loc,'started':now,'deadline':now+5.0,'goal':end,'passage':passage,'kind':'authored_gap_crossing'}
        tr['plan_ctrl']=ctrl
        return True
    if goal is None:
        # Some authored room passages have supported walkable geometry but a
        # missing Nav strip. Bridge only short same-floor partial paths whose
        # whole standing capsule and floor are proven through an authored link.
        # A disconnected island may expose only a tiny partial path while
        # the native task still lies farther away. Prove one short physical
        # leg toward that task; do not pick enemies or random destinations.
        tr['physical_plan']={'generator':_v312_task_step_route(nav,world,ctrl,loc),
            'origin':loc,'started':now,'deadline':now+5.0,'goal':None,'kind':'native_task_step'}
        tr['plan_ctrl']=ctrl
        return True
    point_at,edge_clear=_v312_physical_queries(world,ctrl.get_property('Pawn'),nav)
    cap=ctrl.get_property('Pawn').get_property('RootComponent')
    end=point_at(goal[0],goal[1],goal[2]+float(cap.GetScaledCapsuleHalfHeight()))
    if end is None:return False
    tr['physical_plan']={'generator':_hf4_grid_route_adaptive(loc,end,point_at,edge_clear),
        'origin':loc,'started':now,'deadline':now+5.0,'goal':end}
    tr['plan_ctrl']=ctrl
    return True


def _v312_passage_then_prefix(nav,world,ctrl,origin,end,prefix):
    route=yield from _v312_gap_route(world,ctrl.get_property('Pawn'),nav,origin,end)
    if route:return route
    # A blocked crossing must not discard a still-safe native prefix. Both
    # searches share the caller's existing five-second deadline/frame budget.
    if prefix is None:return None
    point_at,edge_clear=_v312_physical_queries(world,ctrl.get_property('Pawn'),nav)
    cap=ctrl.get_property('Pawn').get_property('RootComponent')
    target=point_at(prefix[0],prefix[1],prefix[2]+float(cap.GetScaledCapsuleHalfHeight()))
    if target is None:return None
    return (yield from _hf4_grid_route_adaptive(origin,target,point_at,edge_clear))


def _v312_task_step_goal(nav,world,ctrl,loc,length=350.0,degrees=0.0):
    import math
    target=_v312_gap_task_target(ctrl,loc)
    if target is None:return None
    xyz=(float(target.x),float(target.y),float(target.z))
    if any(not math.isfinite(v) or abs(v)>100000 for v in xyz):return None
    distance=_v32_vec_dist2d(loc,xyz)
    if distance<=70 or not math.isfinite(length) or not math.isfinite(degrees) or not 120<=length<=500 or abs(degrees)>30:return None
    length=min(length,distance)
    angle=math.atan2(xyz[1]-loc[1],xyz[0]-loc[0])+math.radians(degrees)
    x=loc[0]+math.cos(angle)*length;y=loc[1]+math.sin(angle)*length
    reference=loc[2]+(xyz[2]-loc[2])*min(1.0,length/distance)
    point_at,_=_v312_physical_queries(world,ctrl.get_property('Pawn'),nav)
    end=point_at(x,y,reference)
    if end is None or any(not math.isfinite(v) for v in end) or abs(end[2]-loc[2])>180:return None
    if _v32_vec_dist2d((x,y,reference),end)>24:return None
    if not 70<=_v32_vec_dist2d(loc,end)<=650:return None
    if _v32_vec_dist2d(end,xyz)>distance-min(120.0,distance-10.0):return None
    return end




def _v312_ensure_fast_navigation():
    state=_nav_recovery_state.setdefault('v312_fast_navigation',{'active':False,'cursor':0})
    if state['active']:return
    state['active']=True
    def fast_tick(delta):
        import gg
        started=time.perf_counter();world=gg.game.uobject.get_world()
        if not gg.configData.get_is_in_gameplay() or world is None or world.get_name()!='C_RavenCity':
            state['active']=False;return False
        gs=world.get_property('GameState')
        # The old world name can survive while return-to-lobby installs a
        # generic GameState. Stop this world ticker before reading match fields.
        if gs is None or not gs.has_property('GameFlowState'):
            state['active']=False;return False
        flow=str(gs.get_property('GameFlowState'))
        trackers=[tr for tr in list(_bomb_ai_trackers.values()) if isinstance(tr,dict) and (tr.get('physical_plan') or tr.get('pending',{}).get('route'))]
        if not trackers:return True
        offset=state['cursor']%len(trackers);trackers=trackers[offset:]+trackers[:offset];state['cursor']+=1
        for tr in trackers:
            try:
                ctrl=tr.get('pending',{}).get('ctrl') or tr.get('plan_ctrl')
                pawn=ctrl.get_property('Pawn') if ctrl is not None else None
                dead=pawn is None or ('IsInPool' in pawn.functions() and pawn.IsInPool()) or (pawn.has_property('bIsDead') and pawn.get_property('bIsDead'))
                round_id=int(gs.get_property('CurrentRound'))
                superseded=bool(tr.get('world_key') and tr['world_key'][-1]!=round_id)
                if flow!='InProgress' or dead or superseded:
                    tr.pop('physical_plan',None)
                    if tr.get('pending'):_v39_release_navigation(tr,'dead_or_pooled' if dead else ('new_round' if superseded else 'round_end'))
                    continue
                ab=next((c for c in pawn.get_actor_components() if 'GetAllTagDebugString' in c.functions()),None)
                tags=str(ab.GetAllTagDebugString() or '').lower() if ab is not None else ''
                bb=ctrl.get_property('Blackboard')
                active=_hf1_navigation_action_active(pawn,ab,tags)
                visible=any(_v39_visible_enemy(ctrl,bb.GetValueAsObject(k)) for k in ('Common_FindEnemy','Common_AttackTarget'))
                if active or visible:
                    tr.pop('physical_plan',None)
                    if tr.get('pending'):_v39_release_navigation(tr,'native_action')
                    continue
                v=pawn.get_actor_location();loc=(float(v.x),float(v.y),float(v.z));now=time.time()
                if not _v312_tick_route(tr,ctrl,loc,now):_v312_tick_plan(tr,ctrl,loc,now)
            except Exception as err:
                tr.pop('physical_plan',None)
                if tr.get('pending'):
                    try:_v39_release_navigation(tr,'exception')
                    except Exception:pass
                errors=state.get('errors',0)
                if errors<3:log('V3.13 fast navigation failed '+str(err))
                state['errors']=errors+1
            if time.perf_counter()-started>=0.004:break
        return True
    state['handle']=schedule_ticker(fast_tick,0.1)


def _v312_tick_plan(tr,ctrl,loc,now):
    plan=tr.get('physical_plan')
    if not plan:return False
    if now>=plan['deadline'] or _v32_vec_dist2d(loc,plan['origin'])>90:
        tr.pop('physical_plan',None)
        if now>=plan['deadline']:tr['plan_failed']=tr.get('plan_failed',0)+1
        return False
    started=time.perf_counter()
    try:
        for _ in range(32):
            next(plan['generator'])
            if time.perf_counter()-started>=0.0025:break
    except StopIteration as done:
        tr.pop('physical_plan',None);route=done.value
        if route and _v39_begin_navigation(ctrl,tr,ue.FVector(*route[0]),loc,now):
            tr['pending'].update(route=route,index=0,deadline=now+12.0,last_loc=loc,last_progress=now,passage=plan.get('passage'))
            log('V3.13 Civic body-checked detour points=%s'%len(route))
        elif not route:tr['plan_failed']=tr.get('plan_failed',0)+1
    return True


def _v312_tick_route(tr,ctrl,loc,now):
    pending=tr.get('pending')
    if not pending or 'route' not in pending:return False
    if now>=pending['deadline']:
        _v39_release_navigation(tr,'route_timeout');tr['anchor']=loc;tr['since']=now;return True
    if _v32_vec_dist2d(pending['last_loc'],loc)>=25:
        pending['last_loc']=loc;pending['last_progress']=now
    route=pending['route'];i=pending['index']
    # A slow device may sample after the motor has already crossed a waypoint.
    # Confirm crossing in its corridor instead of driving back and forth forever.
    previous=pending['origin'] if i==0 else route[i-1]
    dx,dy=route[i][0]-previous[0],route[i][1]-previous[1]
    length2=dx*dx+dy*dy;crossed=False
    if length2>1:
        t=((loc[0]-previous[0])*dx+(loc[1]-previous[1])*dy)/length2
        lateral=abs((loc[0]-previous[0])*dy-(loc[1]-previous[1])*dx)/(length2**0.5)
        crossed=t>=1.0 and lateral<=25 and _v32_vec_dist2d(loc,route[i])<=180
    if pending['phase']=='already_at_goal' or crossed or _v32_vec_dist2d(loc,route[i])<=25:
        i+=1;pending['index']=i;pending['phase']='stopping'
        if i>=len(route):
            moved=_v32_vec_dist2d(pending['origin'],loc)
            _v39_release_navigation(tr,'route_complete')
            if moved>=120:tr['recoveries']+=1;log('V3.13 Civic detour complete moved=%.0f'%moved)
            tr['anchor']=loc;tr['since']=now;return True
    if pending['phase']=='stopping':
        if pending['brain'].IsComponentTickEnabled():return True
        request=ctrl.MoveToLocation(Dest=ue.FVector(*route[i]),AcceptanceRadius=10.0,bStopOnOverlap=False,
            bUsePathfinding=False,bProjectDestinationToNavigation=False,bCanStrafe=False,bAllowPartialPath=False)
        if int(request)==0:
            _v39_release_navigation(tr,'route_request_failed');tr['since']=now;return True
        pending['phase']='already_at_goal' if int(request)==1 else 'moving';pending['last_progress']=now
    elif now-pending['last_progress']>1.5:
        _v39_release_navigation(tr,'route_blocked');tr['anchor']=loc;tr['since']=now
    return True


def _v312_gap_task_target(ctrl,loc):
    import math
    def valid(v):return v is not None and all(math.isfinite(n) and abs(n)<100000 for n in (v.x,v.y,v.z)) and abs(v.x)+abs(v.y)>1
    bb=ctrl.get_property('Blackboard')
    keys=('Common_NearestC4PacingPoint',) if int(bb.GetValueAsEnum('BehaviorBM'))==1 else ('Patrol_PathNodePos','Patrol_DefendPeekPoint','Common_ChasePos')
    for name in keys:
        v=bb.GetValueAsVector(name)
        if valid(v) and _v32_vec_dist2d(loc,(v.x,v.y,v.z))>70:return v
    follower=next((c for c in ctrl.get_actor_components() if c.get_class().get_name()=='BFOffsetPathFollowingComponent'),None)
    target=follower.GetPathDestination() if follower is not None else None
    if valid(target) and _v32_vec_dist2d(loc,(target.x,target.y,target.z))>70:return target
    return None


def _v312_gap_authored_passage(world,start,end):
    cache=_nav_recovery_state.get('v312_gap_passages')
    if cache is None:
        cache=[]
        for a in world.all_actors():
            if 'AIPassVolume' not in a.get_class().get_name() or 'GetActorBounds' not in a.functions():continue
            if not a.has_property('RoomVolumeInfos') or len(a.get_property('RoomVolumeInfos'))<2:continue
            bounds=a.GetActorBounds(bOnlyCollidingComponents=False,bIncludeFromChildActors=False)
            o,e=bounds
            cache.append({'name':a.get_name(),'origin':(o.x,o.y,o.z),'extent':(e.x,e.y,e.z)})
        _nav_recovery_state['v312_gap_passages']=cache
    for entry in cache:
        o,e=entry['origin'],entry['extent']
        if not (o[2]-e[2]-24<=start[2]<=o[2]+e[2]+24 and o[2]-e[2]-24<=end[2]<=o[2]+e[2]+24):continue
        lo,hi=0.0,1.0
        for axis in (0,1):
            d=end[axis]-start[axis];minimum=o[axis]-e[axis]-24;maximum=o[axis]+e[axis]+24
            if abs(d)<0.001:
                if not minimum<=start[axis]<=maximum:lo,hi=1,0;break
            else:
                a=(minimum-start[axis])/d;b=(maximum-start[axis])/d
                lo=max(lo,min(a,b));hi=min(hi,max(a,b))
        if lo<=hi:return entry['name']
    return None

def _v312_gap_goal(nav,world,ctrl,loc):
    target=_v312_gap_task_target(ctrl,loc)
    if target is None:return None
    args=dict(WorldContextObject=world,Point=target,QueryExtent=ue.FVector(100,100,300))
    if ctrl.has_property('DefaultNavigationFilterClass'):args['FilterClass']=ctrl.get_property('DefaultNavigationFilterClass')
    projected=nav.K2_ProjectPointToNavigation(**args)
    if not projected or not projected[0]:return None
    q=projected[1];end=(float(q.x),float(q.y),float(q.z))
    if _v32_vec_dist2d((target.x,target.y,target.z),end)>100:return None
    distance=_v32_vec_dist2d(loc,end)
    if not 70<=distance<=650:return None
    args=dict(WorldContextObject=world,PathStart=ue.FVector(*loc),PathEnd=q,PathfindingContext=ctrl)
    if ctrl.has_property('DefaultNavigationFilterClass'):args['FilterClass']=ctrl.get_property('DefaultNavigationFilterClass')
    path=nav.FindPathToLocationSynchronously(**args)
    if path is None or not path.IsValid() or not path.IsPartial():return None
    points=list(path.get_property('PathPoints'))
    if not points:return None
    start=(float(points[0].x),float(points[0].y),float(points[0].z))
    if abs(start[2]-end[2])>24 or _v32_vec_dist2d(loc,start)>80:return None
    cap=ctrl.get_property('Pawn').get_property('RootComponent')
    if abs(loc[2]-(start[2]+float(cap.GetScaledCapsuleHalfHeight())))>48:return None
    passage=_v312_gap_authored_passage(world,start,end)
    return (end,passage) if passage is not None else None

def _v312_gap_floor_route(world,pawn,origin,goal):
    from unreal_engine.classes import KismetSystemLibrary
    import math
    cap=pawn.get_property('RootComponent');radius=float(cap.GetScaledCapsuleRadius());half=float(cap.GetScaledCapsuleHalfHeight())
    ks=KismetSystemLibrary.get_cdo();previous=origin;route=[]
    steps=max(1,int(math.ceil(_v32_vec_dist2d(origin,goal)/32.0)))
    for i in range(1,steps+1):
        t=i/float(steps);x=origin[0]+(goal[0]-origin[0])*t;y=origin[1]+(goal[1]-origin[1])*t
        f=ks.LineTraceSingleForObjects(WorldContextObject=world,Start=ue.FVector(x,y,previous[2]-half+48),End=ue.FVector(x,y,previous[2]-half-48),ObjectTypes=[0],bTraceComplex=False,ActorsToIgnore=[pawn],DrawDebugType=0,bIgnoreSelf=True)
        yield None
        if not f or not f[0] or float(f[-1].impact_normal.z)<0.7:return None
        point=(x,y,float(f[-1].impact_point.z)+half+2.5)
        if abs(point[2]-previous[2])>45:return None
        hit=ks.CapsuleTraceSingleForObjects(WorldContextObject=world,Start=ue.FVector(*previous),End=ue.FVector(*point),Radius=radius,HalfHeight=half,ObjectTypes=[0],bTraceComplex=False,ActorsToIgnore=[pawn],DrawDebugType=0,bIgnoreSelf=True)
        yield None
        if hit is None or hit[0]:return None
        route.append(point);previous=point
    if abs(previous[2]-(goal[2]+half))>24:return None
    return [route[-1]] if route else None


def _v312_gap_route(world,pawn,nav,origin,goal):
    route=yield from _v312_gap_floor_route(world,pawn,origin,goal)
    if route:return route
    # A full standing sweep can reject a curb the native motor can step over,
    # or a doorway can require a bend. Reuse the bounded body/floor grid, allowing
    # missing Nav only inside authored passage bounds. Keep the real end on Nav.
    point_at,edge_clear=_v312_physical_queries(world,pawn,nav)
    half=float(pawn.get_property('RootComponent').GetScaledCapsuleHalfHeight())
    end=point_at(goal[0],goal[1],goal[2]+half)
    if end is None:return None
    return (yield from _hf4_grid_route_adaptive(origin,end,point_at,edge_clear))



def _v312_task_step_route(nav,world,ctrl,origin):
    point_at,edge_clear=_v312_physical_queries(world,ctrl.get_property('Pawn'),nav)
    # Three finite legs, all toward the same native task. The existing global
    # 5-second planner deadline and time-sliced work budget bound the whole fan.
    for length,degrees in ((350.0,0.0),(500.0,-30.0),(500.0,30.0)):
        end=_v312_task_step_goal(nav,world,ctrl,origin,length,degrees)
        yield None
        if end is None:continue
        route=yield from _hf4_grid_route_adaptive(origin,end,point_at,edge_clear)
        if route:return route
    return None



"""Opt-in native listen/client travel; no shared-gameplay success claim."""
_v313_lan_state={}

def _v313_lan_validate(request,now):
    import math
    role=request.get('role');host=str(request.get('host',''));port=request.get('port');created=request.get('created')
    if role not in ('host','join') or isinstance(port,bool) or not isinstance(port,int) or not 1024<=port<=65535:raise ValueError('Invalid LAN role/port')
    if not isinstance(created,(int,float)) or not math.isfinite(created) or abs(now-created)>180:raise ValueError('Expired LAN request')
    if role=='join':
        parts=host.split('.')
        if len(parts)!=4 or any(not p.isdigit() or not 0<=int(p)<=255 for p in parts):raise ValueError('Use a private Wi-Fi IPv4 address')
        n=list(map(int,parts))
        if not (n[0]==10 or (n[0]==172 and 16<=n[1]<=31) or (n[0]==192 and n[1]==168)):raise ValueError('LAN addresses only')
        host='.'.join(map(str,n))
    return {'role':role,'host':host,'port':port,'phase':'prepare','started':now}

def _v313_lan_tick():
    import gg
    state=_v313_lan_state;now=time.time()
    if not state:
        path=os.path.join(directory(),'zuzong_lan_request_v1.json')
        if not os.path.isfile(path):return
        try:
            with open(path,encoding='utf8') as f:request=json.load(f)
            parsed=_v313_lan_validate(request,now)
        except Exception as err:
            log('LAN preview request rejected '+str(err));os.rename(path,path+'.rejected');return
        os.rename(path,path+'.consumed');state.update(parsed)
        # Preserve ordinary single-player logic; bypass authority/physics bot
        # mutations on a real network client only. Rewards are disabled for LAN.
        import zuzong_features as feat
        state['capture_result']=feat.capture_local_result
        saved_capture=feat.capture_local_result
        feat.capture_local_result=lambda *a,_capture=saved_capture,**k:None if _v313_lan_state else _capture(*a,**k)
        if state['role']=='join':
            from SceneManager.BattleScene import BattleScene
            from SceneManager.DefaultScene import DefaultScene
            state['battle_loaded']=BattleScene.post_load_map;state['default_loaded']=DefaultScene.post_load_map
            BattleScene.post_load_map=BattleScene._zuzong_native_post_load
            original_default=DefaultScene.post_load_map
            DefaultScene.post_load_map=lambda *a,**k:None if _v313_lan_state else original_default(*a,**k)
            for name in ('_tick_bomb_ai_unstuck','_tick_v37_bot_weapon_guard','_tick_v34_bot_combat_upgrade','setup_local_bot_match'):
                original=globals().get(name)
                if callable(original):
                    def guard(*a,_original=original,**k):
                        if _v313_lan_state.get('role')=='join':return
                        return _original(*a,**k)
                    globals()[name]=guard
        log('LAN PREVIEW requested role='+state['role']+'; shared gameplay unverified; rewards disabled')
    world=gg.game.uobject.get_world()
    if state.get('phase')=='prepare':
        if world.get_name() in ('Launch','Default'):
            if now-state.get('lobby_try',0)>5:state['lobby_try']=now;request_lobby()
            return
        if world.get_name()=='L_Frontend_Main':
            import zuzong_features as feat
            gg.ui.close_all_ui();feat.open_local_party(1018,100181018);feat.start_local_queue();state['phase']='queue'
    if state.get('phase')=='queue':
        import zuzong_features as feat
        if feat._party_stage=='confirm':feat.confirm_local_match()
        elif feat._party_stage=='hero':feat.confirm_local_hero();state['phase']='travel'
    if now-state.get('status_at',0)<2:return
    state['status_at']=now
    row={k:state[k] for k in ('role','host','port','phase','started')};row.update(time=now,world=world.get_name(),experimental=True,shared_gameplay_verified=False)
    driver=world.get_property('NetDriver') if world.has_property('NetDriver') else None
    row['net_driver']=str(driver)
    if driver is not None:
        if driver.has_property('ClientConnections'):row['clients']=len(driver.get_property('ClientConnections'))
        if driver.has_property('ServerConnection'):row['server_connection']=str(driver.get_property('ServerConnection'))
    gs=world.get_property('GameState') if world.has_property('GameState') else None
    if gs is not None and gs.has_property('GameFlowState'):row['flow']=str(gs.get_property('GameFlowState'));row['round']=int(gs.get_property('CurrentRound'))
    row['bots']=sum('AIController' in a.get_class().get_name() for a in world.all_actors())
    with open(os.path.join(directory(),'zuzong_lan_status_v1.json.part'),'w',encoding='utf8') as f:json.dump(row,f)
    os.replace(os.path.join(directory(),'zuzong_lan_status_v1.json.part'),os.path.join(directory(),'zuzong_lan_status_v1.json'))


"""Match initialization failures must not enable physics or expose an empty match."""

def _v39_abort_unready_match(reason,generation=None):
    global _v39_aborted_generation
    if generation is not None and generation!=_match_init_generation:return False
    if globals().get('_v39_aborted_generation')==_match_init_generation:return False
    _v39_aborted_generation=_match_init_generation
    import gg
    log('V3.13 match initialization aborted: '+str(reason))
    # No rewards/results: this never became a playable match. Travel performs the
    # existing generation reset and removes the unsafe world, not its save data.
    request_lobby()
    born=time.time()
    def notify(delta):
        if time.time()-born>45.0:return False
        world=gg.game.uobject.get_world()
        if world is None or world.get_name()!='L_Frontend_Main':return True
        import zuzong_vi
        gg.ui.show_tips(zuzong_vi.t('Không thể khởi tạo trận an toàn. Đã trở về sảnh; hãy thử lại.',
                                   'Match could not initialize safely. Returned to lobby; please retry.'))
        return False
    schedule_ticker(notify,1.0)
    return False


"""Recover a long-stalled turret preview using a native cancellable weapon switch.

Do not delete tags, end abilities forcibly, move actors, or replace objectives.
Only the existing bounded, body/floor-checked Civic route recovery may then run.
"""

def _hf1_turret_state(pawn,ability,tags):
    tags=tags.lower()
    if 'skill.cast' not in tags or 'skill.turret.turretalive' not in tags:return None
    if any(t in tags for t in ('skill.active','ult.active','drone','mapcast','skill.readypre','state.fire','state.reload','state.die','plant','defuse','disarm','c4.')):return None
    if pawn is None or ability is None:return None
    try:
        import gg
        world=gg.game.uobject.get_world();gs=world.get_property('GameState')
        if world.get_name()!='C_RavenCity' or str(gs.get_property('GameFlowState'))!='InProgress':return None
        if int(pawn.get_property('Role'))!=3 or ('IsInPool' in pawn.functions() and pawn.IsInPool()):return None
        ctrl=pawn.get_property('Controller')
        if ctrl is None or 'AIController' not in ctrl.get_class().get_name():return None
        tracker=_v37_bot_weapon_state.get('trackers',{}).get(ctrl.get_name(),{})
        owner=(world.get_name(),pawn.get_name(),int(gs.get_property('CurrentRound')))
        if tracker.get('owner')!=owner:return None
        watch=tracker.get('cast_watch')
        if not watch:return None
        # Copy scalar fields and UObject references before any native switch can
        # reallocate GAS's spec array; never retain a UScriptStruct view.
        candidates=[]
        for spec in ability.get_property('ActivatableAbilities').get_field('Items'):
            if int(spec.get_field('ActiveCount'))<=0:continue
            slot=int(spec.get_field('InputID'));name=spec.get_field('Ability').get_class().get_name()
            if name=='GA_Turret_C' and slot==1:
                if bool(spec.get_field('InputPressed')):return None
                candidates.extend(list(spec.get_field('ReplicatedInstances'))+list(spec.get_field('NonReplicatedInstances')))
            elif slot in (1,2,3):return None
        if len(candidates)!=1:return None
        instance=candidates[0]
        if 'CanBeCanceledFromSwitch' not in instance.functions() or not instance.CanBeCanceledFromSwitch():return None
        manager=next((c for c in pawn.get_actor_components() if c.has_property('CurrentInventory')),None)
        if manager is None:return None
        return ctrl,manager,instance,watch
    except Exception:
        return None


def _hf1_turret_can_walk(pawn,ability,tags):
    info=_hf1_turret_state(pawn,ability,tags)
    if info is None:return False
    ctrl,manager,instance,watch=info
    weapon=manager.get_property('CurrentInventory')
    if not _v37_is_firearm_item(weapon) or not _v37_item_has_ammo(weapon):return False
    tr=_bomb_ai_trackers.get(ctrl.get_name(),{})
    # Keep one accepted physical route until completion instead of revoking it
    # when displacement resets the weapon guard's stationary cast timer.
    if tr.get('pending',{}).get('route') and tr.get('_hf1_turret_instance')==instance.get_name():return True
    if time.time()-watch['since']<20.0:return False
    tr['_hf1_turret_instance']=instance.get_name()
    return True


def _hf1_try_free_stalled_turret(pawn,ability,watch,now,tags):
    if now-watch['since']<20.0 or watch.get('_hf1_switch_attempted'):return False
    info=_hf1_turret_state(pawn,ability,tags)
    if info is None:return False
    ctrl,manager,instance,current_watch=info
    if current_watch is not watch:return False
    bb=ctrl.get_property('Blackboard')
    if bb is None or 'GetValueAsObject' not in bb.functions():return False
    if any(_v39_visible_enemy(ctrl,bb.GetValueAsObject(k)) for k in ('Common_FindEnemy','Common_AttackTarget')):return False
    current=manager.get_property('CurrentInventory')
    if _v37_is_firearm_item(current):return False
    if current is None or current.get_class().get_name()!='BP_Skill_Turret_C':return False
    gun=_v37_pick_best_firearm(pawn,manager)
    if gun is None or not _v37_item_has_ammo(gun) or 'SwitchToDestInventory' not in manager.functions():return False
    watch['_hf1_switch_attempted']=True
    try:
        # Same native action as selecting a weapon. Its own cancellation checks
        # remain active; no hidden-weapon flag or GAS tag is edited.
        manager.SwitchToDestInventory(DestInv=gun,Rate=1.0)
        watch['cancel_at']=now
        log('V3.13 hotfix1 native weapon switch requested for stalled Civic turret preview')
        return True
    except Exception as err:
        log('V3.13 hotfix1 turret switch unavailable: '+str(err))
        return False


def _hf1_navigation_action_active(pawn,ability,tags):
    tags=tags.lower()
    if any(t in tags for t in ('skill.active','ult.active','drone','mapcast','state.fire','state.reload','plant','defuse','disarm','skill.readypre','c4.')):return True
    return 'skill.cast' in tags and not _hf1_turret_can_walk(pawn,ability,tags)


"""Query native actor classes without reflecting every map decoration in Python."""

def _hf2_native_ai_controllers(world):
    from unreal_engine.classes import GameplayStatics,AIController
    result=GameplayStatics.get_cdo().GetAllActorsOfClass(WorldContextObject=world,ActorClass=AIController)
    # This shipped UE binding returns one out-parameter in a tuple.
    actors=result[0] if isinstance(result,tuple) and len(result)==1 else result
    if not isinstance(actors,(list,tuple)):
        raise TypeError('Unexpected native AI actor query result')
    return actors


def _hf2_native_planted_c4(world):
    from unreal_engine.classes import GameplayStatics,BFPlantedC4
    result=GameplayStatics.get_cdo().GetAllActorsOfClass(WorldContextObject=world,ActorClass=BFPlantedC4)
    actors=result[0] if isinstance(result,tuple) and len(result)==1 else result
    if not isinstance(actors,(list,tuple)):raise TypeError('Unexpected native C4 actor query result')
    return actors


def _hf2_native_combat_actors(world,gs):
    actors=list(_hf2_native_ai_controllers(world))
    seen=set()
    # Native pool state is authoritative for both player and bot characters.
    for state in gs.get_property('GSCharacterPoolStates') or ():
        actor=state.get_field('Character')
        if actor is None:continue
        name=actor.get_name()
        if name not in seen:
            seen.add(name);actors.append(actor)
    return actors


"""Advance native AI ability montages on meshes disabled by the local view policy.

Standalone AI is locally controlled. Several shipped abilities consequently
wait for a first-person montage even though the AI view hides/disables that
mesh. Tick only a mesh actually playing an active native ability task; native
notifies, cost, cast, cancellation and completion remain authoritative.
"""

_hf2_ai_montage_ticks={}


def _hf2_waiting_ai_montages(pawn):
    montages=[]
    for component in pawn.get_actor_components():
        if not component.has_property('ActivatableAbilities'):continue
        for spec in component.get_property('ActivatableAbilities').get_field('Items'):
            if int(spec.get_field('ActiveCount'))<=0:continue
            instances=list(spec.get_field('ReplicatedInstances'))+list(spec.get_field('NonReplicatedInstances'))
            for instance in instances:
                if instance is None or not instance.has_property('ActiveTasks'):continue
                for task in instance.get_property('ActiveTasks') or ():
                    if task is None or not task.has_property('MontageToPlay'):continue
                    if not task.has_property('bIs1P') or not task.get_property('bIs1P'):continue
                    montage=task.get_property('MontageToPlay')
                    if montage is not None:montages.append(montage)
    return montages


def _hf2_restore_ai_montage_tick(entry):
    try:
        pawn,mesh=entry['pawn'],entry['mesh']
        # Native spectator/view ownership may have changed while the cast ran.
        import gg
        pc=gg.game.uobject.get_player_controller()
        if pc is not None and pc.GetViewTarget()==pawn:return
        if pawn.IsPlayerControlled():return
        mesh.SetComponentTickEnabled(bEnabled=entry['previous'])
    except Exception:
        pass # A world transition may already have destroyed the native mesh.


def _hf2_tick_ai_montages(world,gs):
    needed=set();enabled=0
    if world is not None and gs is not None and gs.has_property('GSCharacterPoolStates'):
        dead={}
        for row in gs.get_property('GSCharacterPoolStates') or ():
            pawn=row.get_field('Character')
            if pawn is not None:dead[pawn.get_name()]=bool(row.get_field('bIsDead'))
        for ctrl in _hf2_native_ai_controllers(world):
            try:
                pawn=ctrl.get_property('Pawn')
                if pawn is None or pawn.get_name() not in dead or dead[pawn.get_name()]:continue
                if pawn.IsPlayerControlled() or pawn.IsInPool():continue
                montages=_hf2_waiting_ai_montages(pawn)
                if not montages:continue
                for mesh in pawn.get_actor_components():
                    if mesh.get_name()!='PawnMesh1P':continue
                    anim=mesh.GetAnimInstance()
                    if anim is None or not any(anim.Montage_IsPlaying(Montage=m) for m in montages):continue
                    key=(world.get_name(),pawn.get_name(),mesh.get_name())
                    if key in _hf2_ai_montage_ticks:
                        needed.add(key)
                        if not mesh.IsComponentTickEnabled():mesh.SetComponentTickEnabled(bEnabled=True)
                    elif not mesh.IsComponentTickEnabled():
                        _hf2_ai_montage_ticks[key]={'pawn':pawn,'mesh':mesh,'previous':False}
                        needed.add(key)
                        mesh.SetComponentTickEnabled(bEnabled=True)
                        enabled+=1
                        log('V3.13 hotfix2 enabled waiting native AI 1P montage '+pawn.get_name())
            except Exception:
                continue
    for key in list(_hf2_ai_montage_ticks):
        if key not in needed:_hf2_restore_ai_montage_tick(_hf2_ai_montage_ticks.pop(key))
    return enabled


"""Remove the empty offline round-details entry and its touch capture region."""

def _hf2_hide_round_stat_entry():
    import gg
    pc=gg.game.uobject.get_player_controller()
    if pc is None:return False
    hud=pc.GetHUD()
    if hud is None or not hud.has_property('RegisteredWidgets'):return False
    container=dict(hud.get_property('RegisteredWidgets')).get('RoundStatContainer')
    if container is None or container.get_class().get_name()!='BP_HUD_RoundStatContainer_C':return False
    # The paper icon is RoundStatDetailFG (H_Overlay_Watch01_Icon_Xq_png),
    # inside this native open/close switcher. It opens an empty round report.
    # Keep the separate round tips, combat HUD and scoreboard intact.
    for name in ('OpenCloseSwitcher','CloseButtonPanel','CloseBtn','BP_HUD_RoundStatDetail'):
        if not container.has_property(name):continue
        widget=container.get_property(name)
        if widget is None:continue
        if int(widget.GetVisibility())!=1:widget.SetVisibility(InVisibility=1)
        if name=='CloseBtn' and widget.GetIsEnabled():widget.SetIsEnabled(bInIsEnabled=False)
    return True



def _hf4_grid_route_adaptive(origin,goal,point_at,edge_clear):
    route=yield from _v312_grid_route(origin,goal,point_at,edge_clear)
    if route:return route
    return (yield from _v312_grid_route(origin,goal,point_at,edge_clear,limit=200,step=52.0,max_cells=16))
