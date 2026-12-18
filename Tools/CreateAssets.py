"""
Creates the editor assets Gridfall needs that can't be written as text:
for now, the shared surface material used by every robot and building.

Run automatically by Update.bat through the editor's Python commandlet.
Re-run whenever Tools/AssetsVersion.txt changes.
"""
import os
import unreal

PACKAGE_PATH = "/Game/Gridfall/Generated"
SURFACE_NAME = "M_GridfallSurface"

mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary


def scalar_param(material, name, default, x, y):
    node = mel.create_material_expression(material, unreal.MaterialExpressionScalarParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", default)
    return node


def vector_param(material, name, default, x, y):
    node = mel.create_material_expression(material, unreal.MaterialExpressionVectorParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", default)
    return node


def create_surface_material():
    """Opaque PBR material: Color, Metallic, Roughness, Emissive * EmissiveStrength."""
    full_path = f"{PACKAGE_PATH}/{SURFACE_NAME}"
    if eal.does_asset_exist(full_path):
        eal.delete_asset(full_path)

    tools = unreal.AssetToolsHelpers.get_asset_tools()
    material = tools.create_asset(SURFACE_NAME, PACKAGE_PATH, unreal.Material, unreal.MaterialFactoryNew())

    color = vector_param(material, "Color", unreal.LinearColor(0.5, 0.5, 0.5, 1.0), -700, -300)
    metallic = scalar_param(material, "Metallic", 0.8, -700, -100)
    roughness = scalar_param(material, "Roughness", 0.4, -700, 0)
    emissive = vector_param(material, "Emissive", unreal.LinearColor(0.0, 0.0, 0.0, 1.0), -900, 200)
    strength = scalar_param(material, "EmissiveStrength", 0.0, -900, 400)
    multiply = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -500, 250)

    mel.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(metallic, "", unreal.MaterialProperty.MP_METALLIC)
    mel.connect_material_property(roughness, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_expressions(emissive, "", multiply, "A")
    mel.connect_material_expressions(strength, "", multiply, "B")
    mel.connect_material_property(multiply, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    mel.recompile_material(material)
    eal.save_asset(full_path, only_if_is_dirty=False)
    unreal.log(f"Gridfall: created {full_path}")


def write_version_marker():
    project_dir = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
    with open(os.path.join(project_dir, "Tools", "AssetsVersion.txt"), "r") as source:
        version = source.read().strip()
    saved_dir = os.path.join(project_dir, "Saved")
    os.makedirs(saved_dir, exist_ok=True)
    with open(os.path.join(saved_dir, "GridfallAssets.version"), "w") as marker:
        marker.write(version)


create_surface_material()
write_version_marker()
