# Remove the two low hexagonal deck lamps (mesh parts + warm point lights) from L_Hill.
# Dry-run by default; set FC_APPLY=1 to delete and save. Backup of the map is made before saving.
import unreal, json, os, shutil
from pathlib import Path
HERE=Path(__file__).resolve().parent
APPLY=os.environ.get('FC_APPLY')=='1'
MAP='/Game/Maps/L_Hill'
TARGETS=[f'SM_Hill_Low_Deck_{p}_0{i}' for i in (1,2) for p in ('Lamp_Base','Lamp_Stem','Lamp','Diffuser')]+['L_Hill_Deck_Warm_01','L_Hill_Deck_Warm_02']
PROTECT=('IA_','ANCHOR_','Water','Fire','FC_Interaction','Telescope','TELESCOPE','Stair','Exit','Sign')
assert unreal.EditorLevelLibrary.load_level(MAP)
AS=unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
found={a.get_actor_label():a for a in AS.get_all_level_actors() if a.get_actor_label() in TARGETS}
report=dict(apply=APPLY,targets=TARGETS,found=sorted(found),missing=[t for t in TARGETS if t not in found])
bad=[n for n in found if any(k in n for k in PROTECT if k not in ('Lamp',))]
# make sure nothing protected/interactive is attached under the targets
for n,a in found.items():
    for c in a.get_attached_actors() if hasattr(a,'get_attached_actors') else []:
        bad.append(f'{n}->child {c.get_actor_label()}')
report['protected_overlap']=bad
if bad: raise RuntimeError('protected overlap: %s'%bad)
unreal.log('DECKLAMP targets=%s missing=%s'%(report['found'],report['missing']))
if APPLY and found:
    up=unreal.SystemLibrary.get_project_directory()
    src=Path(up)/'Content/Maps/L_Hill.umap'
    shutil.copy2(src,HERE/'backups/L_Hill_before_deck_lamp_removal.umap')
    with unreal.ScopedSlowTask(len(found),'Remove deck lamps') as t, unreal.ScopedEditorTransaction('Remove Hill deck lamps'):
        for n,a in found.items():
            t.enter_progress_frame(1)
            a.modify()
            AS.destroy_actor(a)
    report['saved']=unreal.EditorLoadingAndSavingUtils.save_current_level()
    left=[a.get_actor_label() for a in AS.get_all_level_actors() if a.get_actor_label() in TARGETS]
    report['left_after']=left
(HERE/('apply_report.json' if APPLY else 'dryrun_report.json')).write_text(json.dumps(report,indent=1))
unreal.log('DECKLAMP_DONE')
unreal.SystemLibrary.quit_editor()
