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



def compile_material(material):
    """Compile now if this editor can; otherwise the editor compiles it the first time it loads."""
    try:
        mel.recompile_material(material)
    except Exception as error:
        unreal.log_warning(f"Gridfall: compiling {material.get_name()} later ({error})")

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

    compile_material(material)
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
    compile_material(material)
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
    compile_material(material)
    eal.save_asset(full_path, only_if_is_dirty=False)
    unreal.log(f"Gridfall: created {full_path}")


def create_ground_material():
    """Lit ground that tiles a texture by world position, so it looks right on boxes of any size.
    Albedo/Normal textures, TileSize (units per tile), Tint. A second, much larger sample breaks up repeats."""
    full_path, material = new_material("M_GridfallGround")
    world = mel.create_material_expression(material, unreal.MaterialExpressionWorldPosition, -1400, 0)
    mask = mel.create_material_expression(material, unreal.MaterialExpressionComponentMask, -1200, 0)
    mask.set_editor_property("r", True)
    mask.set_editor_property("g", True)
    mask.set_editor_property("b", False)
    mask.set_editor_property("a", False)
    mel.connect_material_expressions(world, "", mask, "")
    tile = scalar_param(material, "TileSize", 800.0, -1200, 200)
    uv = mel.create_material_expression(material, unreal.MaterialExpressionDivide, -1000, 100)
    mel.connect_material_expressions(mask, "", uv, "A")
    mel.connect_material_expressions(tile, "", uv, "B")
    big_uv = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -1000, 300)
    big_uv.set_editor_property("const_b", 0.137)
    mel.connect_material_expressions(uv, "", big_uv, "A")

    default_color = unreal.load_asset("/Engine/EngineResources/DefaultTexture")
    default_normal = unreal.load_asset("/Engine/EngineMaterials/DefaultNormal")

    def sampler(name, uv_node, default, sampler_type, x, y):
        node = mel.create_material_expression(material, unreal.MaterialExpressionTextureSampleParameter2D, x, y)
        node.set_editor_property("parameter_name", name)
        if default:
            node.set_editor_property("texture", default)
        node.set_editor_property("sampler_type", sampler_type)
        mel.connect_material_expressions(uv_node, "", node, "UVs")
        return node

    albedo = sampler("Albedo", uv, default_color, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -700, -200)
    albedo_big = sampler("Albedo", big_uv, default_color, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -700, 100)
    normal = sampler("Normal", uv, default_normal, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, -700, 400)

    blend = mel.create_material_expression(material, unreal.MaterialExpressionLinearInterpolate, -400, -50)
    blend.set_editor_property("const_alpha", 0.35)
    mel.connect_material_expressions(albedo, "RGB", blend, "A")
    mel.connect_material_expressions(albedo_big, "RGB", blend, "B")
    tint = vector_param(material, "Tint", unreal.LinearColor(1.0, 1.0, 1.0, 1.0), -400, -250)
    tinted = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -200, -100)
    mel.connect_material_expressions(blend, "", tinted, "A")
    mel.connect_material_expressions(tint, "", tinted, "B")
    roughness = scalar_param(material, "Roughness", 0.9, -400, 250)

    mel.connect_material_property(tinted, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(normal, "RGB", unreal.MaterialProperty.MP_NORMAL)
    mel.connect_material_property(roughness, "", unreal.MaterialProperty.MP_ROUGHNESS)
    compile_material(material)
    eal.save_asset(full_path, only_if_is_dirty=False)
    unreal.log(f"Gridfall: created {full_path}")


def create_terrain_material():
    """The map's ground: five textured layers (Sand, Lane, Rock, Base, Mud) blended by the terrain
    mesh's vertex colors (R lane, G rock, B base, alpha 0 = mud). Textures tile by world position."""
    full_path, material = new_material("M_GridfallTerrain")
    world = mel.create_material_expression(material, unreal.MaterialExpressionWorldPosition, -2400, 0)
    mask = mel.create_material_expression(material, unreal.MaterialExpressionComponentMask, -2200, 0)
    mask.set_editor_property("r", True)
    mask.set_editor_property("g", True)
    mask.set_editor_property("b", False)
    mask.set_editor_property("a", False)
    mel.connect_material_expressions(world, "", mask, "")

    default_color = unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture")  # plain white: a missing layer shows as its Tint color
    default_normal = unreal.load_asset("/Engine/EngineMaterials/DefaultNormal")

    def layer(name, y):
        tile = scalar_param(material, name + "Tile", 800.0, -2000, y + 150)
        uv = mel.create_material_expression(material, unreal.MaterialExpressionDivide, -1800, y)
        mel.connect_material_expressions(mask, "", uv, "A")
        mel.connect_material_expressions(tile, "", uv, "B")
        big_uv = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -1800, y + 150)
        big_uv.set_editor_property("const_b", 0.137)
        mel.connect_material_expressions(uv, "", big_uv, "A")

        def sampler(param, uv_node, default, sampler_type, x, sy):
            node = mel.create_material_expression(material, unreal.MaterialExpressionTextureSampleParameter2D, x, sy)
            node.set_editor_property("parameter_name", param)
            node.set_editor_property("texture", default)
            node.set_editor_property("sampler_type", sampler_type)
            mel.connect_material_expressions(uv_node, "", node, "UVs")
            return node

        albedo = sampler(name + "Albedo", uv, default_color, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -1500, y)
        albedo_big = sampler(name + "Albedo", big_uv, default_color, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -1500, y + 250)
        normal = sampler(name + "Normal", uv, default_normal, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, -1500, y + 500)
        mix = mel.create_material_expression(material, unreal.MaterialExpressionLinearInterpolate, -1200, y)
        mix.set_editor_property("const_alpha", 0.35)
        mel.connect_material_expressions(albedo, "RGB", mix, "A")
        mel.connect_material_expressions(albedo_big, "RGB", mix, "B")
        tint = vector_param(material, name + "Tint", unreal.LinearColor(1.0, 1.0, 1.0, 1.0), -1200, y + 200)
        tinted = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -1000, y)
        mel.connect_material_expressions(mix, "", tinted, "A")
        mel.connect_material_expressions(tint, "", tinted, "B")
        return tinted, normal

    sand_color, sand_normal = layer("Sand", -1600)
    lane_color, lane_normal = layer("Lane", -600)
    rock_color, rock_normal = layer("Rock", 400)
    base_color, base_normal = layer("Base", 1400)
    mud_color, mud_normal = layer("Mud", 2900)

    vertex = mel.create_material_expression(material, unreal.MaterialExpressionVertexColor, -900, 2400)

    def blend(a, a_out, b, b_out, alpha_out, x, y):
        node = mel.create_material_expression(material, unreal.MaterialExpressionLinearInterpolate, x, y)
        mel.connect_material_expressions(a, a_out, node, "A")
        mel.connect_material_expressions(b, b_out, node, "B")
        mel.connect_material_expressions(vertex, alpha_out, node, "Alpha")
        return node

    color = blend(sand_color, "", lane_color, "", "R", -700, -1000)
    color = blend(color, "", rock_color, "", "G", -500, -600)
    color = blend(color, "", base_color, "", "B", -300, -200)
    normal = blend(sand_normal, "RGB", lane_normal, "RGB", "R", -700, 1800)
    normal = blend(normal, "", rock_normal, "RGB", "G", -500, 1900)
    normal = blend(normal, "", base_normal, "RGB", "B", -300, 2000)
    # Vertex alpha: 1 = normal ground, 0 = mud (wet, darker, shinier).
    color = blend(mud_color, "", color, "", "A", -100, -200)
    normal = blend(mud_normal, "RGB", normal, "", "A", -100, 2000)
    dry_roughness = scalar_param(material, "Roughness", 0.9, -500, 600)
    roughness = mel.create_material_expression(material, unreal.MaterialExpressionLinearInterpolate, -300, 600)
    roughness.set_editor_property("const_a", 0.3)
    mel.connect_material_expressions(dry_roughness, "", roughness, "B")
    mel.connect_material_expressions(vertex, "A", roughness, "Alpha")

    mel.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(normal, "", unreal.MaterialProperty.MP_NORMAL)
    mel.connect_material_property(roughness, "", unreal.MaterialProperty.MP_ROUGHNESS)
    compile_material(material)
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


failed = []
for step in (create_surface_material, create_glow_material, create_smoke_material,
             create_ground_material, create_terrain_material):
    try:
        step()
    except Exception as error:
        unreal.log_error(f"Gridfall: {step.__name__} failed: {error}")
        failed.append(step.__name__)

if failed:
    unreal.log_error("Gridfall: some materials were not created: " + ", ".join(failed))
else:
    write_version_marker()
