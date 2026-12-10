"""Run inside UnrealEditor-Cmd: -run=pythonscript -script=<this file>
Imports the converted WAVs into /Game/ForestCamp/Audio and marks ambience as looping.
"""
import glob, os
import unreal

SOURCE = os.path.join(unreal.Paths.project_saved_dir(), "ForestCamp", "SoundImport")
DEST = "/Game/ForestCamp/Audio"
SKIP = {"A7_sky_ambience"}  # identical to A6 for now; wait for its own recording
LOOPS = ("A1_", "A2_", "A4_", "A5_", "A6_", "A7_")

files = sorted(glob.glob(os.path.join(SOURCE, "*.wav")))
tasks = []
for path in files:
    name = os.path.splitext(os.path.basename(path))[0]
    if name in SKIP:
        continue
    task = unreal.AssetImportTask()
    task.filename = path
    task.destination_path = DEST
    task.destination_name = name
    task.replace_existing = True
    task.automated = True
    task.save = False
    tasks.append(task)

unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)

ok = 0
for task in tasks:
    name = task.destination_name
    asset = unreal.load_asset(f"{DEST}/{name}.{name}")
    if not isinstance(asset, unreal.SoundWave):
        unreal.log_error(f"FC_SOUND_IMPORT_FAIL {name}")
        continue
    asset.set_editor_property("looping", name.startswith(LOOPS))
    unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False)
    ok += 1
    unreal.log(f"FC_SOUND_IMPORT_OK {name} duration={asset.get_editor_property('duration'):.1f} looping={asset.get_editor_property('looping')}")

unreal.log(f"FC_SOUND_IMPORT_DONE {ok}/{len(tasks)}")
