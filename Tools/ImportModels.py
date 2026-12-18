"""
Imports the FBX files in the repo's Models folder into Unreal, so models can be
added by pushing FBX files instead of committing Unreal .uasset files.

Layout (see Models/README.md):
    Models/<Name>/<Name>.fbx      the model (rigged = animated, or a plain static mesh)
    Models/<Name>/<Anim>.fbx      every other FBX is an animation for that model's skeleton

Result, at fixed names that Data/Models.csv can point to:
    /Game/Gridfall/Models/<Name>/<Name>            the mesh (its materials and textures sit beside it)
    /Game/Gridfall/Models/<Name>/Anims/<Anim>      one animation per FBX

Only files that changed since the last run are imported (Saved/GridfallModels.json).
Run automatically by Update.bat through the editor's Python commandlet.
"""
import hashlib
import json
import os

import unreal

DEST_ROOT = "/Game/Gridfall/Models"

eal = unreal.EditorAssetLibrary
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()

project_dir = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
models_dir = os.path.join(project_dir, "Models")
manifest_path = os.path.join(project_dir, "Saved", "GridfallModels.json")


def log(text):
    unreal.log("Gridfall models: " + text)


def file_hash(path):
    digest = hashlib.sha1()
    with open(path, "rb") as handle:
        for block in iter(lambda: handle.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def assets_in(folder, class_names):
    """Asset paths directly in folder whose class is one of class_names."""
    found = []
    if not eal.does_directory_exist(folder):
        return found
    for path in eal.list_assets(folder, recursive=False, include_folder=False):
        data = eal.find_asset_data(path)
        if data and str(data.asset_class_path.asset_name) in class_names:
            found.append(path.split(".")[0])
    return found


def make_pipeline(skeleton=None):
    """Interchange (UE 5.x's importer) settings: a full model, or animations only onto skeleton."""
    pipeline = unreal.InterchangeGenericAssetsPipeline()
    common = pipeline.get_editor_property("common_skeletal_meshes_and_animations_properties")
    mesh = pipeline.get_editor_property("mesh_pipeline")
    animation = pipeline.get_editor_property("animation_pipeline")
    if skeleton:
        common.set_editor_property("import_only_animations", True)
        common.set_editor_property("skeleton", skeleton)
        mesh.set_editor_property("import_static_meshes", False)
        mesh.set_editor_property("import_skeletal_meshes", False)
        pipeline.get_editor_property("material_pipeline").set_editor_property("import_materials", False)
    else:
        mesh.set_editor_property("import_static_meshes", True)
        mesh.set_editor_property("import_skeletal_meshes", True)
    animation.set_editor_property("import_animations", True)
    stack = unreal.InterchangePipelineStackOverride()
    stack.add_pipeline(pipeline)
    return stack


def run_import(fbx_path, folder, skeleton=None):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", fbx_path)
    task.set_editor_property("destination_path", folder)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    try:
        task.set_editor_property("options", make_pipeline(skeleton))
    except Exception as error:  # older/newer API: fall back to the importer's defaults
        unreal.log_warning("Gridfall models: custom import settings unavailable (%s), using defaults" % error)
    asset_tools.import_asset_tasks([task])


def move_to(source, target):
    if source == target:
        return
    if eal.does_asset_exist(target):
        eal.delete_asset(target)
    eal.rename_asset(source, target)


def import_model(name, mesh_fbx, folder):
    """Imports the model and renames its mesh to <folder>/<name>."""
    target = "%s/%s" % (folder, name)
    if eal.does_asset_exist(target):
        eal.delete_asset(target)
    run_import(mesh_fbx, folder)
    meshes = assets_in(folder, ("SkeletalMesh", "StaticMesh"))
    if not meshes:
        unreal.log_error("Gridfall models: %s didn't produce a mesh" % mesh_fbx)
        return False
    move_to(meshes[0], target)
    log("imported %s" % target)
    return True


def find_skeleton(folder):
    skeletons = assets_in(folder, ("Skeleton",))
    return eal.load_asset(skeletons[0]) if skeletons else None


def import_animation(anim_name, fbx_path, folder, skeleton):
    """Imports into a scratch folder, then moves the animation to <folder>/Anims/<anim_name>."""
    scratch = "%s/Anims/_Import_%s" % (folder, anim_name)
    run_import(fbx_path, scratch, skeleton)
    animations = assets_in(scratch, ("AnimSequence",))
    if not animations:
        unreal.log_error("Gridfall models: %s didn't produce an animation" % fbx_path)
        return False
    target = "%s/Anims/%s" % (folder, anim_name)
    move_to(animations[0], target)
    eal.delete_directory(scratch)
    log("imported %s" % target)
    return True


failed_marker = os.path.join(project_dir, "Saved", "GridfallModels.failed")


def main():
    if os.path.exists(failed_marker):
        os.remove(failed_marker)
    if not os.path.isdir(models_dir):
        log("no Models folder, nothing to do")
        return
    try:
        with open(manifest_path) as handle:
            manifest = json.load(handle)
    except (IOError, ValueError):
        manifest = {}

    failures = 0
    for name in sorted(os.listdir(models_dir)):
        model_dir = os.path.join(models_dir, name)
        if not os.path.isdir(model_dir):
            continue
        fbx_files = sorted(f for f in os.listdir(model_dir) if f.lower().endswith(".fbx"))
        if not fbx_files:
            continue
        mesh_file = next((f for f in fbx_files if os.path.splitext(f)[0].lower() in (name.lower(), "mesh")), None)
        if mesh_file is None:
            unreal.log_error("Gridfall models: Models/%s needs a %s.fbx for the model itself" % (name, name))
            failures += 1
            continue

        folder = "%s/%s" % (DEST_ROOT, name)
        mesh_path = os.path.join(model_dir, mesh_file)
        mesh_key = "%s/%s" % (name, mesh_file)
        mesh_changed = manifest.get(mesh_key) != file_hash(mesh_path) or not eal.does_asset_exist("%s/%s" % (folder, name))
        if mesh_changed:
            if not import_model(name, mesh_path, folder):
                failures += 1
                continue
            manifest[mesh_key] = file_hash(mesh_path)

        skeleton = find_skeleton(folder)
        for anim_file in fbx_files:
            if anim_file == mesh_file:
                continue
            anim_name = os.path.splitext(anim_file)[0]
            anim_path = os.path.join(model_dir, anim_file)
            anim_key = "%s/%s" % (name, anim_file)
            exists = eal.does_asset_exist("%s/Anims/%s" % (folder, anim_name))
            # A re-imported skeleton means every animation must be re-imported onto it.
            if not mesh_changed and exists and manifest.get(anim_key) == file_hash(anim_path):
                continue
            if skeleton is None:
                unreal.log_error("Gridfall models: %s has no skeleton, so %s can't be imported" % (name, anim_file))
                failures += 1
                continue
            if import_animation(anim_name, anim_path, folder, skeleton):
                manifest[anim_key] = file_hash(anim_path)
            else:
                failures += 1

    os.makedirs(os.path.dirname(manifest_path), exist_ok=True)
    with open(manifest_path, "w") as handle:
        json.dump(manifest, handle, indent=1, sort_keys=True)
    if failures:
        with open(failed_marker, "w") as handle:
            handle.write("%d\n" % failures)
        raise RuntimeError("%d model file(s) failed to import, see the errors above" % failures)
    log("done")


main()
