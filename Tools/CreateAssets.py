"""
Creates the editor assets Gridfall needs that can't be written as text:
the shared surface material used by every robot and building, plus the
glow and smoke materials used by weapon effects and explosions.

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


def new_material(name):
    full_path = f"{PACKAGE_PATH}/{name}"
    if eal.does_asset_exist(full_path):
        eal.delete_asset(full_path)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    return full_path, tools.create_asset(name, PACKAGE_PATH, unreal.Material, unreal.MaterialFactoryNew())


def soft_edge(material, x, y):
    """1 - Fresnel: bright in the middle of a sphere, fading to nothing at its edges."""
    fresnel = mel.create_material_expression(material, unreal.MaterialExpressionFresnel, x, y)
    fresnel.set_editor_property("exponent", 2.0)
    one_minus = mel.create_material_expression(material, unreal.MaterialExpressionOneMinus, x + 200, y)
    mel.connect_material_expressions(fresnel, "", one_minus, "")
    return one_minus


def create_glow_material():
    """Unlit additive light for bolts, flashes and fireballs: Color * Strength, soft edges."""
    full_path, material = new_material("M_GridfallGlow")
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    color = vector_param(material, "Color", unreal.LinearColor(1.0, 1.0, 1.0, 1.0), -900, -100)
    strength = scalar_param(material, "Strength", 5.0, -900, 100)
    edge = soft_edge(material, -900, 300)
    first = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -500, 0)
    mel.connect_material_expressions(color, "", first, "A")
    mel.connect_material_expressions(strength, "", first, "B")
    second = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -300, 100)
    mel.connect_material_expressions(first, "", second, "A")
    mel.connect_material_expressions(edge, "", second, "B")
    mel.connect_material_property(second, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(material)
    eal.save_asset(full_path, only_if_is_dirty=False)
    unreal.log(f"Gridfall: created {full_path}")


def create_smoke_material():
    """Lit translucent smoke: Color, Opacity, soft edges."""
    full_path, material = new_material("M_GridfallSmoke")
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    color = vector_param(material, "Color", unreal.LinearColor(0.1, 0.1, 0.1, 1.0), -900, -100)
    opacity = scalar_param(material, "Opacity", 0.6, -900, 100)
    edge = soft_edge(material, -900, 300)
    multiply = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -400, 150)
    mel.connect_material_expressions(opacity, "", multiply, "A")
    mel.connect_material_expressions(edge, "", multiply, "B")
    mel.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(multiply, "", unreal.MaterialProperty.MP_OPACITY)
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
create_glow_material()
create_smoke_material()
write_version_marker()
