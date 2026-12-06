"""Builds Delve's master materials the first time the editor opens the project (and again whenever
MATERIAL_VERSION changes). Unreal runs Content/Python/init_unreal.py automatically when the Python
Editor Script Plugin is on (Delve.uproject turns it on).

Makes, in /Game/Delve/Materials:
    M_DelveSurface   everything: stone, wood, metal, cloth, leather, hair, bone, plain
    M_DelveSkin      the same, with light scattering through it (skin, flesh)
    M_DelveWater     the sea, the well, puddles: two layers of ripples drifting across each other, shinier at a glancing angle
    T_DelveNeutral   default detail map (changes nothing)
    T_DelveFlat      default normal map (flat)

The game makes the real textures itself at runtime (DelveSurfaces.cpp) and hands them to these
materials, which project them from three sides (triplanar), so the generated models need no UVs.
If anything here fails, the game still runs with its old flat colours, and the log says what failed.
"""
import os
import struct
import tempfile
import zlib

import unreal

MATERIAL_VERSION = "4"   # 2: Glow (emissive) for fire and lit windows. 3: M_DelveWater. 4: baked model shading
FOLDER = "/Game/Delve/Materials"
VERSION_TAG = "DelveVersion"

# Triplanar sampling. P: position in tile units; N: the surface normal in the same space.
# Returns the detail map (colour multiplier, roughness multiplier in alpha), and the bumped normal
# in the same space as N. The detail map's colour is stored at half (x1 = 0.5) so it can brighten too.
TRIPLANAR_HLSL = r"""
float3 n = normalize(N);
float3 w = pow(abs(n), 4.0);
w /= (w.x + w.y + w.z);
float2 ux = P.yz;   // V runs up the sides, so hair and wood grain hang downwards
float2 uy = P.xz;
float2 uz = P.xy;
float4 d = Texture2DSample(Detail, DetailSampler, ux) * w.x
         + Texture2DSample(Detail, DetailSampler, uy) * w.y
         + Texture2DSample(Detail, DetailSampler, uz) * w.z;
float3 tx = Texture2DSample(Bumps, BumpsSampler, ux).rgb * 2.0 - 1.0;
float3 ty = Texture2DSample(Bumps, BumpsSampler, uy).rgb * 2.0 - 1.0;
float3 tz = Texture2DSample(Bumps, BumpsSampler, uz).rgb * 2.0 - 1.0;
tx.xy *= Strength;
ty.xy *= Strength;
tz.xy *= Strength;
// Whiteout blend: each projection's bump added onto the surface normal, swizzled to its axis.
tx = float3(tx.xy + n.yz, abs(tx.z) * n.x);
ty = float3(ty.xy + n.xz, abs(ty.z) * n.y);
tz = float3(tz.xy + n.xy, abs(tz.z) * n.z);
OutNormal = normalize(tx.zxy * w.x + ty.xzy * w.y + tz.xyz * w.z);
return d;
"""

# Baked shading on the generated models (Tools/ModelBuilder/bake.py), read from the vertex colour:
# R = how much sky a point sees, G = edge (0.5 flat, higher on raised edges, lower in grooves),
# B = slow colour variation. Purely visual. Off (Baked = 0) on everything else, whose vertex colour is white.
BAKED_HLSL = r"""
float sky = V.r, edge = V.g, vary = V.b;
float3 c = Base * (0.22 + 0.78 * pow(sky, 1.5));
c *= 1.0 + 0.26 * (vary - 0.5);
float rub = saturate((edge - 0.56) * 3.2);
float grime = saturate((0.44 - edge) * 3.2);
c += (min(Base * 1.5 + 0.03, 1.0) - c) * rub * Wear * 0.65;
c *= 1.0 - 0.35 * grime;
return lerp(Base, c, Baked);
"""

# Water: two layers of the ripple map drifting different ways at different sizes, their bumps added.
WATER_HLSL = r"""
float2 uv1 = P.xy / Scale + T * Flow * float2(0.011, 0.006);
float2 uv2 = P.xy / (Scale * 0.41) + T * Flow * float2(-0.008, 0.013);
float3 a = Texture2DSample(Bumps, BumpsSampler, uv1).rgb * 2.0 - 1.0;
float3 b = Texture2DSample(Bumps, BumpsSampler, uv2).rgb * 2.0 - 1.0;
float2 xy = (a.xy + b.xy) * Strength;
return normalize(float3(xy, 1.0));
"""

mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary


def log(message):
    unreal.log("[Delve materials] " + message)


# ---- Default textures ------------------------------------------------------------------------------

def png_bytes(rgba, size=4):
    """A tiny solid-colour PNG."""
    raw = b"".join(b"\x00" + bytes(rgba) * size for _ in range(size))

    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    header = struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b"")


def make_texture(name, rgba, srgb, compression):
    path = FOLDER + "/" + name
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    file_path = os.path.join(tempfile.gettempdir(), name + ".png")
    with open(file_path, "wb") as f:
        f.write(png_bytes(rgba))
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", file_path)
    task.set_editor_property("destination_path", FOLDER)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    texture = eal.load_asset(path)
    if not texture:
        raise RuntimeError("couldn't import " + name)
    texture.set_editor_property("srgb", srgb)
    texture.set_editor_property("compression_settings", compression)
    eal.save_loaded_asset(texture)
    return texture


# ---- Materials -------------------------------------------------------------------------------------

def node(material, cls, x, y, **props):
    expression = mel.create_material_expression(material, cls, x, y)
    for key, value in props.items():
        expression.set_editor_property(key, value)
    return expression


def scalar(material, name, value, x, y):
    return node(material, unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=value)


def link(a, b, pin, out=""):
    if not mel.connect_material_expressions(a, out, b, pin):
        raise RuntimeError("couldn't connect %s -> %s.%s" % (a.get_name(), b.get_name(), pin))


def binary(material, cls, a, b, x, y, a_out="", b_out=""):
    expression = node(material, cls, x, y)
    link(a, expression, "A", a_out)
    link(b, expression, "B", b_out)
    return expression


def lerp(material, a, b, alpha, x, y):
    expression = node(material, unreal.MaterialExpressionLinearInterpolate, x, y)
    link(a, expression, "A")
    link(b, expression, "B")
    link(alpha, expression, "Alpha")
    return expression


def transform(material, source, src_space, dst_space, x, y, out=""):
    expression = node(material, unreal.MaterialExpressionTransform, x, y,
                      transform_source_type=src_space, transform_type=dst_space)
    link(source, expression, "", out)   # single-input nodes: the pin has no name
    return expression


def build_material(name, skin, neutral, flat):
    path = FOLDER + "/" + name
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    if not material:
        raise RuntimeError("couldn't create " + name)
    material.set_editor_property("tangent_space_normal", False)       # the graph works out a world-space normal
    material.set_editor_property("used_with_instanced_static_meshes", True)   # room walls and props
    if skin:
        material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_SUBSURFACE)

    MP = unreal.MaterialProperty
    world_src = unreal.MaterialVectorCoordTransformSource
    world_dst = unreal.MaterialVectorCoordTransform

    color = node(material, unreal.MaterialExpressionVectorParameter, -400, -400,
                 parameter_name="Color", default_value=unreal.LinearColor(0.5, 0.5, 0.5, 1.0))
    roughness = scalar(material, "Roughness", 0.6, -400, -250)
    metallic = scalar(material, "Metallic", 0.0, -400, -150)
    scale = scalar(material, "Scale", 50.0, -1400, 0)
    use_world = scalar(material, "UseWorld", 1.0, -1400, 100)
    strength = scalar(material, "NormalStrength", 1.0, -1000, 450)
    glow = scalar(material, "Glow", 0.0, -100, -350)
    detail = node(material, unreal.MaterialExpressionTextureObjectParameter, -1000, 250,
                  parameter_name="DetailTex", texture=neutral, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    bumps = node(material, unreal.MaterialExpressionTextureObjectParameter, -1000, 350,
                 parameter_name="NormalTex", texture=flat, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)

    # Projection space: the object's own (models: the pattern moves with them) or the world's (scenery:
    # walls line up with each other however each slab is scaled).
    local_pos = node(material, unreal.MaterialExpressionLocalPosition, -1800, -100)
    world_pos = node(material, unreal.MaterialExpressionWorldPosition, -1800, 0)
    position = lerp(material, local_pos, world_pos, use_world, -1600, -50)
    tiled = binary(material, unreal.MaterialExpressionDivide, position, scale, -1200, -50)

    vertex_normal = node(material, unreal.MaterialExpressionVertexNormalWS, -1800, 200)
    local_normal = transform(material, vertex_normal, world_src.TRANSFORMSOURCE_WORLD, world_dst.TRANSFORM_LOCAL, -1600, 250)
    normal = lerp(material, local_normal, vertex_normal, use_world, -1200, 200)

    custom = node(material, unreal.MaterialExpressionCustom, -800, 100,
                  code=TRIPLANAR_HLSL, description="Triplanar", output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    inputs = []
    for pin in ("P", "N", "Detail", "Bumps", "Strength"):
        custom_input = unreal.CustomInput()
        custom_input.set_editor_property("input_name", pin)
        inputs.append(custom_input)
    custom.set_editor_property("inputs", inputs)
    extra = unreal.CustomOutput()
    extra.set_editor_property("output_name", "OutNormal")
    extra.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    custom.set_editor_property("additional_outputs", [extra])
    link(tiled, custom, "P")
    link(normal, custom, "N")
    link(detail, custom, "Detail")
    link(bumps, custom, "Bumps")
    link(strength, custom, "Strength")

    # Base colour = Color x detail x 2; roughness = Roughness x detail alpha x 2.
    rgb = node(material, unreal.MaterialExpressionComponentMask, -500, 0, r=True, g=True, b=True, a=False)
    link(custom, rgb, "")
    alpha = node(material, unreal.MaterialExpressionComponentMask, -500, 150, r=False, g=False, b=False, a=True)
    link(custom, alpha, "")
    two = node(material, unreal.MaterialExpressionConstant, -500, 300, r=2.0)
    tint = binary(material, unreal.MaterialExpressionMultiply, rgb, two, -300, 0)
    base_color = binary(material, unreal.MaterialExpressionMultiply, color, tint, -100, -200)
    rough_mult = binary(material, unreal.MaterialExpressionMultiply, alpha, two, -300, 150)
    rough = binary(material, unreal.MaterialExpressionMultiply, roughness, rough_mult, -100, -50)
    rough_clamped = node(material, unreal.MaterialExpressionSaturate, 50, -50)
    link(rough, rough_clamped, "")

    # The bumped normal back to world space (when it was worked out in the object's).
    normal_world = transform(material, custom, world_src.TRANSFORMSOURCE_LOCAL, world_dst.TRANSFORM_WORLD, -500, 450, out="OutNormal")
    final_normal = node(material, unreal.MaterialExpressionLinearInterpolate, -200, 450)
    link(normal_world, final_normal, "A")
    link(custom, final_normal, "B", "OutNormal")
    link(use_world, final_normal, "Alpha")

    # Light of its own (fire, embers, lit windows): the surface's colour times Glow.
    emissive = binary(material, unreal.MaterialExpressionMultiply, base_color, glow, 100, -300)

    baked_on = scalar(material, "Baked", 0.0, -300, -500)
    wear = scalar(material, "Wear", 0.35, -300, -600)
    vertex_color = node(material, unreal.MaterialExpressionVertexColor, -300, -700)
    shaded = node(material, unreal.MaterialExpressionCustom, 100, -550,
                  code=BAKED_HLSL, description="Baked shading", output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    baked_inputs = []
    for pin in ("Base", "V", "Wear", "Baked"):
        custom_input = unreal.CustomInput()
        custom_input.set_editor_property("input_name", pin)
        baked_inputs.append(custom_input)
    shaded.set_editor_property("inputs", baked_inputs)
    link(base_color, shaded, "Base")
    link(vertex_color, shaded, "V")
    link(wear, shaded, "Wear")
    link(baked_on, shaded, "Baked")
    if not mel.connect_material_property(emissive, "", MP.MP_EMISSIVE_COLOR):
        raise RuntimeError("couldn't connect emissive")

    for expression, prop in ((shaded, MP.MP_BASE_COLOR), (rough_clamped, MP.MP_ROUGHNESS),
                             (metallic, MP.MP_METALLIC), (final_normal, MP.MP_NORMAL)):
        if not mel.connect_material_property(expression, "", prop):
            raise RuntimeError("couldn't connect %s" % prop)

    if skin:
        # Light passing through: a warm red under the surface, about half as strong as the surface.
        subsurface = node(material, unreal.MaterialExpressionVectorParameter, -400, 600,
                          parameter_name="Subsurface", default_value=unreal.LinearColor(0.75, 0.22, 0.12, 1.0))
        under = binary(material, unreal.MaterialExpressionMultiply, subsurface, color, -100, 600)
        mel.connect_material_property(under, "", MP.MP_SUBSURFACE_COLOR)
        opacity = scalar(material, "Scatter", 0.5, -100, 750)
        mel.connect_material_property(opacity, "", MP.MP_OPACITY)

    mel.layout_material_expressions(material)
    mel.recompile_material(material)
    eal.set_metadata_tag(material, VERSION_TAG, MATERIAL_VERSION)
    eal.save_loaded_asset(material)
    return material


def build_water(flat):
    name = "M_DelveWater"
    path = FOLDER + "/" + name
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    if not material:
        raise RuntimeError("couldn't create " + name)
    material.set_editor_property("tangent_space_normal", False)
    material.set_editor_property("used_with_instanced_static_meshes", True)
    MP = unreal.MaterialProperty

    color = node(material, unreal.MaterialExpressionVectorParameter, -400, -400,
                 parameter_name="Color", default_value=unreal.LinearColor(0.04, 0.18, 0.32, 1.0))
    roughness = scalar(material, "Roughness", 0.05, -400, -250)
    scale = scalar(material, "Scale", 400.0, -1200, 0)
    strength = scalar(material, "NormalStrength", 0.8, -1200, 100)
    flow = scalar(material, "Flow", 1.0, -1200, 200)
    bumps = node(material, unreal.MaterialExpressionTextureObjectParameter, -1200, 300,
                 parameter_name="NormalTex", texture=flat, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    world_pos = node(material, unreal.MaterialExpressionWorldPosition, -1400, -100)
    time = node(material, unreal.MaterialExpressionTime, -1400, 400)

    custom = node(material, unreal.MaterialExpressionCustom, -800, 100,
                  code=WATER_HLSL, description="Ripples", output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    inputs = []
    for pin in ("P", "Scale", "Strength", "Flow", "Bumps", "T"):
        custom_input = unreal.CustomInput()
        custom_input.set_editor_property("input_name", pin)
        inputs.append(custom_input)
    custom.set_editor_property("inputs", inputs)
    link(world_pos, custom, "P")
    link(scale, custom, "Scale")
    link(strength, custom, "Strength")
    link(flow, custom, "Flow")
    link(bumps, custom, "Bumps")
    link(time, custom, "T")

    # Brighter and bluer at a glancing angle (where it reflects the sky).
    fresnel = node(material, unreal.MaterialExpressionFresnel, -500, -100, exponent=4.0)
    bright = node(material, unreal.MaterialExpressionConstant, -700, -300, r=2.4)
    lifted = binary(material, unreal.MaterialExpressionMultiply, color, bright, -500, -300)
    base_color = lerp(material, color, lifted, fresnel, -200, -300)
    specular = node(material, unreal.MaterialExpressionConstant, -200, -150, r=0.8)
    for expression, prop in ((base_color, MP.MP_BASE_COLOR), (roughness, MP.MP_ROUGHNESS), (specular, MP.MP_SPECULAR), (custom, MP.MP_NORMAL)):
        if not mel.connect_material_property(expression, "", prop):
            raise RuntimeError("couldn't connect %s" % prop)
    mel.layout_material_expressions(material)
    mel.recompile_material(material)
    eal.set_metadata_tag(material, VERSION_TAG, MATERIAL_VERSION)
    eal.save_loaded_asset(material)
    return material


def up_to_date():
    for name in ("M_DelveSurface", "M_DelveSkin", "M_DelveWater"):
        path = FOLDER + "/" + name
        if not eal.does_asset_exist(path):
            return False
        asset = eal.load_asset(path)
        if not asset or eal.get_metadata_tag(asset, VERSION_TAG) != MATERIAL_VERSION:
            return False
    return True


def build_all():
    if up_to_date():
        return
    log("building the master materials (version %s)..." % MATERIAL_VERSION)
    if not eal.does_directory_exist(FOLDER):
        eal.make_directory(FOLDER)
    neutral = make_texture("T_DelveNeutral", (188, 188, 188, 128), True, unreal.TextureCompressionSettings.TC_DEFAULT)
    flat = make_texture("T_DelveFlat", (128, 128, 255, 255), False, unreal.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP)
    build_material("M_DelveSurface", False, neutral, flat)
    build_material("M_DelveSkin", True, neutral, flat)
    build_water(flat)
    log("done. The game picks them up next time it starts.")


# Waits until the editor has finished loading (the asset registry in particular), then builds once.
_handle = None


def _tick(delta_seconds):
    global _handle
    if unreal.AssetRegistryHelpers.get_asset_registry().is_loading_assets():
        return
    unreal.unregister_slate_post_tick_callback(_handle)
    try:
        build_all()
    except Exception as error:   # never break the editor: the game falls back to flat colours
        unreal.log_error("[Delve materials] failed: %s" % error)


_handle = unreal.register_slate_post_tick_callback(_tick)
