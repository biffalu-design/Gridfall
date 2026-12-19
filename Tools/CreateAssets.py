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
            # Shared samplers: this material uses more textures than the 16-sampler limit.
            node.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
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
    road_color, road_normal = layer("Road", 3900)
    shoulder_color, shoulder_normal = layer("Shoulder", 4900)

    # Road and shoulder weights come from the terrain mesh's second UV channel (U = road,
    # V = shoulder). A tiled noise mask (Meshy BlendMasks: R road edge, G wear, B gravel edge)
    # roughens their edges and wears holes in the asphalt so it reads as a broken old road.
    def op(cls, a, b, x, y, a_out="", b_out=""):
        node = mel.create_material_expression(material, cls, x, y)
        mel.connect_material_expressions(a, a_out, node, "A")
        if isinstance(b, float):
            node.set_editor_property("const_b", b)
        else:
            mel.connect_material_expressions(b, b_out, node, "B")
        return node

    def saturate(a, x, y):
        node = mel.create_material_expression(material, unreal.MaterialExpressionSaturate, x, y)
        mel.connect_material_expressions(a, "", node, "")
        return node

    weights = mel.create_material_expression(material, unreal.MaterialExpressionTextureCoordinate, -2400, 4000)
    weights.set_editor_property("coordinate_index", 1)

    def channel(source, r, g, x, y):
        node = mel.create_material_expression(material, unreal.MaterialExpressionComponentMask, x, y)
        node.set_editor_property("r", r)
        node.set_editor_property("g", g)
        node.set_editor_property("b", False)
        node.set_editor_property("a", False)
        mel.connect_material_expressions(source, "", node, "")
        return node

    road_weight = channel(weights, True, False, -2200, 3950)
    shoulder_weight = channel(weights, False, True, -2200, 4600)
    mask_tile = scalar_param(material, "BlendMaskTile", 1600.0, -2400, 4300)
    mask_uv = op(unreal.MaterialExpressionDivide, mask, mask_tile, -2200, 4300)
    blend_mask = mel.create_material_expression(material, unreal.MaterialExpressionTextureSampleParameter2D, -2000, 4300)
    blend_mask.set_editor_property("parameter_name", "BlendMask")
    blend_mask.set_editor_property("texture", art("FractureBasin/Masks/T_Fracture_Basin_BlendMasks_RGB") or default_color)
    blend_mask.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS if art("FractureBasin/Masks/T_Fracture_Basin_BlendMasks_RGB") else unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    blend_mask.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
    mel.connect_material_expressions(mask_uv, "", blend_mask, "UVs")

    # road = saturate((U + (R - 0.5) * 0.7 - 0.5) * 5 + 0.5) * saturate(1.6 - G * 1.2)
    edge_r = op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionSubtract, blend_mask, 0.5, -1800, 4100, a_out="R"), 0.7, -1650, 4100)
    road_raw = op(unreal.MaterialExpressionAdd, op(unreal.MaterialExpressionAdd, road_weight, edge_r, -1500, 4000), -0.5, -1350, 4000)
    road_edge = saturate(op(unreal.MaterialExpressionAdd, op(unreal.MaterialExpressionMultiply, road_raw, 5.0, -1200, 4000), 0.5, -1050, 4000), -900, 4000)
    wear = saturate(op(unreal.MaterialExpressionAdd, op(unreal.MaterialExpressionMultiply, blend_mask, -1.2, -1200, 4200, a_out="G"), 1.6, -1050, 4200), -900, 4200)
    road_alpha = op(unreal.MaterialExpressionMultiply, road_edge, wear, -750, 4100)
    # shoulder = saturate((V + (B - 0.5) * 0.8 - 0.5) * 4 + 0.5)
    edge_b = op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionSubtract, blend_mask, 0.5, -1800, 4500, a_out="B"), 0.8, -1650, 4500)
    shoulder_raw = op(unreal.MaterialExpressionAdd, op(unreal.MaterialExpressionAdd, shoulder_weight, edge_b, -1500, 4500), -0.5, -1350, 4500)
    shoulder_alpha = saturate(op(unreal.MaterialExpressionAdd, op(unreal.MaterialExpressionMultiply, shoulder_raw, 4.0, -1200, 4500), 0.5, -1050, 4500), -900, 4500)

    def blend_by(a, a_out, b, b_out, alpha, x, y):
        node = mel.create_material_expression(material, unreal.MaterialExpressionLinearInterpolate, x, y)
        mel.connect_material_expressions(a, a_out, node, "A")
        mel.connect_material_expressions(b, b_out, node, "B")
        mel.connect_material_expressions(alpha, "", node, "Alpha")
        return node

    vertex = mel.create_material_expression(material, unreal.MaterialExpressionVertexColor, -900, 2400)

    def blend(a, a_out, b, b_out, alpha_out, x, y):
        node = mel.create_material_expression(material, unreal.MaterialExpressionLinearInterpolate, x, y)
        mel.connect_material_expressions(a, a_out, node, "A")
        mel.connect_material_expressions(b, b_out, node, "B")
        mel.connect_material_expressions(vertex, alpha_out, node, "Alpha")
        return node

    color = blend(sand_color, "", lane_color, "", "R", -700, -1000)
    color = blend_by(color, "", shoulder_color, "", shoulder_alpha, -650, -900)
    color = blend_by(color, "", road_color, "", road_alpha, -600, -800)
    color = blend(color, "", rock_color, "", "G", -500, -600)
    color = blend(color, "", base_color, "", "B", -300, -200)
    normal = blend(sand_normal, "RGB", lane_normal, "RGB", "R", -700, 1800)
    normal = blend_by(normal, "", shoulder_normal, "RGB", shoulder_alpha, -650, 1850)
    normal = blend_by(normal, "", road_normal, "RGB", road_alpha, -600, 1880)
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


ART_SOURCE = "Art"                  # PNGs in the repo (Git LFS)
ART_PACKAGE = "/Game/Gridfall/Art"  # where they're imported (gitignored, rebuilt by Update.bat)


def import_art_textures():
    """Imports every PNG under Art/ as a texture with the right settings for what it is:
    *_NormalDX -> normal map; masks (BlendMasks, CoreHaloScatter) -> linear masks;
    decals and VFX -> clamped edges; the explosion flipbook -> no mipmaps (cells would bleed)."""
    project_dir = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
    source_root = os.path.join(project_dir, ART_SOURCE)
    if not os.path.isdir(source_root):
        unreal.log_warning("Gridfall: no Art folder, skipping texture import")
        return
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    tasks = []
    for folder, _dirs, files in os.walk(source_root):
        for file_name in sorted(files):
            if not file_name.lower().endswith(".png"):
                continue
            relative = os.path.relpath(folder, source_root).replace("\\", "/")
            task = unreal.AssetImportTask()
            task.set_editor_property("filename", os.path.join(folder, file_name))
            task.set_editor_property("destination_path", ART_PACKAGE if relative == "." else f"{ART_PACKAGE}/{relative}")
            task.set_editor_property("replace_existing", True)
            task.set_editor_property("automated", True)
            task.set_editor_property("save", False)
            tasks.append(task)
    tools.import_asset_tasks(tasks)

    for task in tasks:
        for path in task.get_editor_property("imported_object_paths"):
            texture = unreal.load_asset(path)
            if not isinstance(texture, unreal.Texture2D):
                continue
            name = texture.get_name()
            folder = task.get_editor_property("destination_path")
            if "NormalDX" in name:
                texture.set_editor_property("srgb", False)
                texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
            elif "BlendMasks" in name or "CoreHaloScatter" in name:
                texture.set_editor_property("srgb", False)
                texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
            if folder.endswith("/Decals") or folder.endswith("/VFX"):
                texture.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
                texture.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
            if "Explosion" in name:
                texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
            eal.save_asset(texture.get_path_name().split(".")[0], only_if_is_dirty=False)
            unreal.log(f"Gridfall: imported {texture.get_path_name()}")


SOUND_SOURCE = "Sounds"                  # WAVs in the repo (plain git; made by Tools/MakeSounds.py or swapped by hand)
SOUND_PACKAGE = "/Game/Gridfall/Sounds"  # where they're imported (gitignored, rebuilt by Update.bat)


def import_sounds():
    """Imports every WAV under Sounds/ as a sound wave (Data/Sounds.csv names them)."""
    project_dir = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
    source_root = os.path.join(project_dir, SOUND_SOURCE)
    if not os.path.isdir(source_root):
        unreal.log_warning("Gridfall: no Sounds folder, skipping sound import")
        return
    tasks = []
    for folder, _dirs, files in os.walk(source_root):
        for file_name in sorted(files):
            if not file_name.lower().endswith(".wav"):
                continue
            relative = os.path.relpath(folder, source_root).replace("\\", "/")
            task = unreal.AssetImportTask()
            task.set_editor_property("filename", os.path.join(folder, file_name))
            task.set_editor_property("destination_path", SOUND_PACKAGE if relative == "." else f"{SOUND_PACKAGE}/{relative}")
            task.set_editor_property("replace_existing", True)
            task.set_editor_property("automated", True)
            task.set_editor_property("save", True)
            tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    for task in tasks:
        for path in task.get_editor_property("imported_object_paths"):
            unreal.log(f"Gridfall: imported sound {path}")


def art(path):
    """An imported Art texture, or None if it isn't there."""
    full = f"{ART_PACKAGE}/{path}"
    return unreal.load_asset(full) if eal.does_asset_exist(full) else None


def texture_param(material, name, texture, sampler_type, x, y, uv=None):
    node = mel.create_material_expression(material, unreal.MaterialExpressionTextureSampleParameter2D, x, y)
    node.set_editor_property("parameter_name", name)
    if texture:
        node.set_editor_property("texture", texture)
    node.set_editor_property("sampler_type", sampler_type)
    if uv is not None:
        mel.connect_material_expressions(uv, "", node, "UVs")
    return node


def create_pulse_material():
    """Meshy pulse bolt / muzzle sprite (unlit additive). Mask channels: R hot core, G team halo,
    B soft scatter. Emissive = (R*CoreTint*CoreStrength + TeamColor*(G*Halo + B*Scatter)) * Fade."""
    full_path, material = new_material("M_GridfallPulse")
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)
    mask = texture_param(material, "Mask", art("FractureBasin/VFX/T_Pulse_Bolt_CoreHaloScatter_RGB"),
                         unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, -1400, 0)
    core_tint = vector_param(material, "CoreTint", unreal.LinearColor(1.0, 0.92, 0.8, 1.0), -1400, -300)
    team = vector_param(material, "TeamColor", unreal.LinearColor(0.0, 0.75, 1.0, 1.0), -1400, 300)
    core_strength = scalar_param(material, "CoreStrength", 8.0, -1100, -300)
    halo_strength = scalar_param(material, "HaloStrength", 5.0, -1100, 300)
    scatter_strength = scalar_param(material, "ScatterStrength", 1.5, -1100, 450)
    fade = scalar_param(material, "Fade", 1.0, -300, 300)

    def mul(a, a_out, b, b_out, x, y):
        node = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, x, y)
        mel.connect_material_expressions(a, a_out, node, "A")
        mel.connect_material_expressions(b, b_out, node, "B")
        return node

    def add(a, b, x, y):
        node = mel.create_material_expression(material, unreal.MaterialExpressionAdd, x, y)
        mel.connect_material_expressions(a, "", node, "A")
        mel.connect_material_expressions(b, "", node, "B")
        return node

    core = mul(mul(mask, "R", core_tint, "", -900, -200), "", core_strength, "", -700, -200)
    halo = mul(mask, "G", halo_strength, "", -900, 200)
    scatter = mul(mask, "B", scatter_strength, "", -900, 400)
    team_part = mul(add(halo, scatter, -700, 300), "", team, "", -500, 300)
    total = mul(add(core, team_part, -400, 0), "", fade, "", -200, 0)
    mel.connect_material_property(total, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    compile_material(material)
    eal.save_asset(full_path, only_if_is_dirty=False)
    unreal.log(f"Gridfall: created {full_path}")


def create_flipbook_material():
    """Meshy explosion flipbook (8x8 cells, unlit translucent). Frame picks the cell, row-major.
    Emissive = RGB * Tint * Brightness; Opacity = A * Opacity."""
    full_path, material = new_material("M_GridfallFlipbook")
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)
    frame = scalar_param(material, "Frame", 0.0, -1800, 0)
    columns = 8.0
    col = mel.create_material_expression(material, unreal.MaterialExpressionFmod, -1600, -100)
    mel.connect_material_expressions(frame, "", col, "A")
    eight = mel.create_material_expression(material, unreal.MaterialExpressionConstant, -1800, 150)
    eight.set_editor_property("r", columns)
    mel.connect_material_expressions(eight, "", col, "B")
    row_div = mel.create_material_expression(material, unreal.MaterialExpressionDivide, -1600, 100)
    mel.connect_material_expressions(frame, "", row_div, "A")
    mel.connect_material_expressions(eight, "", row_div, "B")
    row = mel.create_material_expression(material, unreal.MaterialExpressionFloor, -1450, 100)
    mel.connect_material_expressions(row_div, "", row, "")
    cell = mel.create_material_expression(material, unreal.MaterialExpressionAppendVector, -1300, 0)
    mel.connect_material_expressions(col, "", cell, "A")
    mel.connect_material_expressions(row, "", cell, "B")
    coords = mel.create_material_expression(material, unreal.MaterialExpressionTextureCoordinate, -1300, -200)
    shifted = mel.create_material_expression(material, unreal.MaterialExpressionAdd, -1100, -100)
    mel.connect_material_expressions(coords, "", shifted, "A")
    mel.connect_material_expressions(cell, "", shifted, "B")
    uv = mel.create_material_expression(material, unreal.MaterialExpressionDivide, -950, -100)
    mel.connect_material_expressions(shifted, "", uv, "A")
    mel.connect_material_expressions(eight, "", uv, "B")
    sheet = texture_param(material, "Sheet", art("FractureBasin/VFX/Explosion_RGBA_8x8"),
                          unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -750, -100, uv)
    tint = vector_param(material, "Tint", unreal.LinearColor(1.0, 1.0, 1.0, 1.0), -750, 200)
    brightness = scalar_param(material, "Brightness", 2.0, -750, 350)
    opacity = scalar_param(material, "Opacity", 1.0, -750, 450)
    tinted = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -500, -100)
    mel.connect_material_expressions(sheet, "RGB", tinted, "A")
    mel.connect_material_expressions(tint, "", tinted, "B")
    bright = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -300, -100)
    mel.connect_material_expressions(tinted, "", bright, "A")
    mel.connect_material_expressions(brightness, "", bright, "B")
    alpha = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -300, 200)
    mel.connect_material_expressions(sheet, "A", alpha, "A")
    mel.connect_material_expressions(opacity, "", alpha, "B")
    mel.connect_material_property(bright, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.connect_material_property(alpha, "", unreal.MaterialProperty.MP_OPACITY)
    compile_material(material)
    eal.save_asset(full_path, only_if_is_dirty=False)
    unreal.log(f"Gridfall: created {full_path}")


def create_decal_material():
    """Deferred decal for road cracks, faded lane paint and dust: Decal texture RGB * Tint as color,
    A * Opacity as opacity."""
    full_path, material = new_material("M_GridfallDecal")
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    decal = texture_param(material, "Decal", art("FractureBasin/Decals/Road_Crack_RGBA"),
                          unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -900, 0)
    tint = vector_param(material, "Tint", unreal.LinearColor(1.0, 1.0, 1.0, 1.0), -900, 300)
    opacity = scalar_param(material, "Opacity", 1.0, -900, 450)
    color = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -500, 0)
    mel.connect_material_expressions(decal, "RGB", color, "A")
    mel.connect_material_expressions(tint, "", color, "B")
    alpha = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -500, 300)
    mel.connect_material_expressions(decal, "A", alpha, "A")
    mel.connect_material_expressions(opacity, "", alpha, "B")
    roughness = scalar_param(material, "Roughness", 0.85, -500, 500)
    mel.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(alpha, "", unreal.MaterialProperty.MP_OPACITY)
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
for step in (import_art_textures, import_sounds, create_surface_material, create_glow_material, create_smoke_material,
             create_ground_material, create_terrain_material, create_pulse_material,
             create_flipbook_material, create_decal_material):
    try:
        step()
    except Exception as error:
        unreal.log_error(f"Gridfall: {step.__name__} failed: {error}")
        failed.append(step.__name__)

if failed:
    unreal.log_error("Gridfall: some materials were not created: " + ", ".join(failed))
else:
    write_version_marker()
