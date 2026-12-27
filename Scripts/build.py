"""Импортирует модели, собирает материалы и уровень «Гигант». Запускается внутри редактора Unreal через Scripts/build.sh."""
import json, os, time, unreal

ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC = ROOT + 'Source_Assets/'
os.makedirs(ROOT + 'Saved/Shots', exist_ok=True)
S = json.load(open(SRC + 'scene.json'))
M = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
log = lambda *a: unreal.log('CREST ' + ' '.join(str(x) for x in a))
REIMPORT = os.environ.get('CREST_REIMPORT', '').split(',')  # какие модели и текстуры выгрузить заново


def ue(p):
    """Метры, Y вверх -> сантиметры, Z вверх"""
    return unreal.Vector(p[0] * 100, p[2] * 100, p[1] * 100)


def sp(o, **kw):
    for k, v in kw.items():
        try:
            o.set_editor_property(k, v)
        except Exception as e:
            unreal.log_warning('CREST prop %s.%s: %s' % (type(o).__name__, k, e))


# --- Импорт ---
def imp(file, dest):
    t = unreal.AssetImportTask()
    sp(t, filename=SRC + file, destination_path=dest, automated=True, replace_existing=True, save=False)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
    return [str(p) for p in t.get_editor_property('imported_object_paths')]


def mesh(name, nanite=False):
    dest = '/Game/Mesh/' + name
    fresh = name in REIMPORT or not any(isinstance(EAL.load_asset(p), unreal.StaticMesh) for p in EAL.list_assets(dest, True, False))
    if fresh:
        imp(name + '.glb', dest)
    found = [EAL.load_asset(p) for p in EAL.list_assets(dest, True, False)]
    m = [a for a in found if isinstance(a, unreal.StaticMesh)][0]
    if not fresh:
        return m
    sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    b = sub.get_lod_build_settings(m, 0)
    sp(b, recompute_normals=False, recompute_tangents=False, use_full_precision_u_vs=True, use_high_precision_tangent_basis=True, generate_lightmap_u_vs=False)
    sub.set_lod_build_settings(m, 0, b)
    n = sub.get_nanite_settings(m)
    sp(n, enabled=nanite)
    sub.set_nanite_settings(m, n, True)
    box = m.get_bounding_box()
    log(name, 'min', box.min, 'max', box.max, 'slots', [str(s.material_slot_name) for s in m.static_materials])
    EAL.save_directory(dest, False, True)
    return m


def rig(name, kind):
    """Модель для игры: всегда /Game/Play/<name>, чтобы C++ находил её по пути"""
    path = '/Game/Play/' + name
    if name in REIMPORT or not EAL.does_asset_exist(path):
        tmp = '/Game/Import/' + name
        imp(name + '.glb', tmp)
        found = [a for a in (EAL.load_asset(p) for p in EAL.list_assets(tmp, True, False)) if isinstance(a, kind)]
        log(name, 'imported', [type(EAL.load_asset(p)).__name__ + ' ' + p for p in EAL.list_assets(tmp, True, False)])
        if EAL.does_asset_exist(path):
            EAL.delete_asset(path)
        EAL.rename_asset(found[0].get_path_name(), path)
    a = EAL.load_asset(path)
    if kind is unreal.StaticMesh:
        sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
        b = sub.get_lod_build_settings(a, 0)
        sp(b, recompute_normals=False, recompute_tangents=False, use_full_precision_u_vs=True, generate_lightmap_u_vs=False, remove_degenerates=False)
        sub.set_lod_build_settings(a, 0, b)
        n = sub.get_nanite_settings(a)
        sp(n, enabled=False)  # форму меняет шейдер, упрощать сетку нельзя
        sub.set_nanite_settings(a, n, True)
        box = a.get_bounding_box()
        log(name, 'min', box.min, 'max', box.max, 'verts', sub.get_number_verts(a, 0))
    else:
        log(name, 'bounds', a.get_bounds().box_extent, 'slots', [str(m.material_slot_name) for m in a.materials])
    EAL.save_directory('/Game/Play', False, True)
    EAL.save_directory('/Game/Import', False, True)
    return a


def tex(name, kind=unreal.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP, srgb=False):
    if name in REIMPORT or not EAL.does_asset_exist('/Game/Tex/' + name):
        imp(name + '.png', '/Game/Tex')
    t = EAL.load_asset('/Game/Tex/' + name)
    sp(t, srgb=srgb, compression_settings=kind)
    return t


# --- Материалы ---
P = unreal.MaterialProperty
F1, F2, F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT1, unreal.CustomMaterialOutputType.CMOT_FLOAT2, unreal.CustomMaterialOutputType.CMOT_FLOAT3


def link(src, pin, dst, index):
    """Соединяет узлы по номеру входа; имя входа спрашиваем у движка и не молчим при ошибке"""
    names = [str(n) for n in M.get_material_expression_input_names(dst)]
    if not M.connect_material_expressions(src, pin, dst, names[index]):
        raise RuntimeError('нет соединения: %s %s' % (type(dst).__name__, names))
    log('link', type(dst).__name__, names, index)


class Mat:
    def __init__(self, name, **kw):
        path = '/Game/Mat/' + name
        if EAL.does_asset_exist(path):
            self.m = EAL.load_asset(path)
            M.delete_all_material_expressions(self.m)
        else:
            self.m = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, '/Game/Mat', unreal.Material, unreal.MaterialFactoryNew())
        sp(self.m, **kw)
        self.y = 0

    def node(self, cls, **kw):
        e = M.create_material_expression(self.m, cls, -900, self.y)
        self.y += 120
        sp(e, **kw)
        return e

    def uv(self, i):
        return self.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=i)

    def tex(self, t):
        return self.node(unreal.MaterialExpressionTextureObject, texture=t, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)

    def par(self, name, t):
        return self.node(unreal.MaterialExpressionTextureObjectParameter, parameter_name=name, texture=t, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)

    def pin(self, e, name):
        return (e, name)

    def custom(self, code, inputs, out, extra=(), include=()):
        e = M.create_material_expression(self.m, unreal.MaterialExpressionCustom, -300, 0)
        ins = []
        for n in inputs:
            i = unreal.CustomInput()
            sp(i, input_name=n)
            ins.append(i)
        outs = []
        for n, t in extra:
            o = unreal.CustomOutput()
            sp(o, output_name=n, output_type=t)
            outs.append(o)
        sp(e, code=code, output_type=out, inputs=ins, additional_outputs=outs, include_file_paths=['/Project/' + f for f in include])
        for n, src in inputs.items():
            src, pin = src if isinstance(src, tuple) else (src, '')
            if not M.connect_material_expressions(src, pin, e, n):
                raise RuntimeError('не соединён вход ' + n)
        return e

    def out(self, e, pin, prop):
        if not M.connect_material_property(e, pin, prop):
            raise RuntimeError('не соединён выход %s %s' % (pin, prop))

    def done(self):
        M.recompile_material(self.m)
        return self.m


def common(m):
    return dict(Wpos=m.node(unreal.MaterialExpressionWorldPosition), Vn=m.node(unreal.MaterialExpressionVertexNormalWS), Cam=m.node(unreal.MaterialExpressionCameraVectorWS), Dist=m.node(unreal.MaterialExpressionPixelDepth), Time=m.node(unreal.MaterialExpressionTime))


def water(w, f):
    m = Mat('M_Water', two_sided=True, tangent_space_normal=False, shading_model=unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    state, uz, step = m.par('State', w), m.uv(0), m.uv(1)
    i = dict(State=state, Waves=m.tex(w), Foam=m.tex(f), Wake=m.par('Wake', w), UZ=uz, StepUZ=step, Dist=m.node(unreal.MaterialExpressionPixelDepth))
    e = m.custom('return CrestWater(State, Waves, WavesSampler, Foam, FoamSampler, Wake, WakeSampler, UZ, StepUZ, Dist, Normal, Rough, Spec, Sss);', i, F3, [('Normal', F3), ('Rough', F1), ('Spec', F1), ('Sss', F3)], ['Water.ush'])
    m.out(e, 'return', P.MP_BASE_COLOR)
    m.out(e, 'Normal', P.MP_NORMAL)
    m.out(e, 'Rough', P.MP_ROUGHNESS)
    m.out(e, 'Spec', P.MP_SPECULAR)
    m.out(e, 'Sss', P.MP_SUBSURFACE_COLOR)
    # Форма волны: сдвиг вершин сейчас и в прошлом кадре
    at = dict(State=state, UZ=uz, StepUZ=step)
    now = m.custom('return CrestOffset(State, UZ, StepUZ, false);', at, F3, (), ['Wave.ush'])
    old = m.custom('return CrestOffset(State, UZ, StepUZ, true);', at, F3, (), ['Wave.ush'])
    pick = m.node(unreal.MaterialExpressionPreviousFrameSwitch)
    link(now, '', pick, 0)
    link(old, '', pick, 1)
    m.out(pick, '', P.MP_WORLD_POSITION_OFFSET)
    return m.done()


LAND = r'''
#define F(p) Texture2DSample(Foam, FoamSampler, p)
#define TRI(s) (F(p.yz * s).b * w.x + F(p.xz * s).b * w.y + F(p.xy * s).b * w.z)
float3 p = Wpos * 0.01, N = normalize(Vn), w = abs(N) / dot(abs(N), 1);
float large = TRI(0.0021), mid = TRI(0.0093), small = TRI(0.031), fine = TRI(0.11);
float relief = (mid - 0.5) * 0.6 + (small - 0.5) * 0.8 + (fine - 0.5) * 0.6;
float cliff = smoothstep(0.70, 0.52, N.z + relief * 0.22);
float gully = Data.x;
float3 c = lerp(float3(0.010, 0.026, 0.008), float3(0.050, 0.078, 0.018), saturate(0.45 + relief * 0.9 + (large - 0.5) * 1.2 + (0.5 - gully) * 0.8));
c = lerp(c, float3(0.17, 0.14, 0.10) * (0.55 + 0.9 * small), cliff * 0.9);
c = lerp(float3(0.56, 0.46, 0.31), c, smoothstep(3.0, 9.0, p.z + relief * 5.0));
float e = 0.012;
float3 g = float3(TRI(0.031 * 1.0) - F((p.yz + 1.2) * 0.031).b * w.x - F((p.xz + 1.2) * 0.031).b * w.y - F((p.xy + 1.2) * 0.031).b * w.z, fine - F((p.xy + 0.5) * 0.11).b, 0);
Normal = normalize(N + float3(g.x, g.y, 0) * 1.6 * smoothstep(3.0, 12.0, p.z));
return c;
'''


def land(f):
    m = Mat('M_Land', two_sided=False, tangent_space_normal=False)
    sp(m.m, used_with_nanite=True)
    i = common(m)
    i.update(Data=m.uv(1), Foam=m.tex(f))
    e = m.custom(LAND, i, F3, [('Normal', F3)])
    m.out(e, 'return', P.MP_BASE_COLOR)
    m.out(e, 'Normal', P.MP_NORMAL)
    r = m.node(unreal.MaterialExpressionConstant, r=0.9)
    m.out(r, '', P.MP_ROUGHNESS)
    s = m.node(unreal.MaterialExpressionConstant, r=0.2)
    m.out(s, '', P.MP_SPECULAR)
    return m.done()


# Шорты: красная ткань, белый кант по поясу и бокам, шнурок; координаты — место на теле в стойке
CLOTH = r'''
float3 p = float3(Cut, Cut2.x); float side = abs(p.x), h = 0.985 + p.z * 0.12 - p.y, px = max(fwidth(p.y), 0.0006);
#define IN(d) smoothstep(-px, px, d)
float3 red = float3(0.40, 0.006, 0.020), dark = float3(0.13, 0.002, 0.009), band = float3(0.78, 0.70, 0.60), c = red;
float back = p.z + 0.012 + (0.86 - p.y) * 0.05;
c = lerp(c, band, IN(0.017 - abs(back)) * IN(side - 0.13));
c = lerp(c, dark, IN(0.0022 - abs(abs(back) - 0.022)) * IN(side - 0.13));
c = lerp(c, dark, IN(0.036 - h));
c = lerp(c, band, IN(0.0028 - abs(h - 0.040)));
c = lerp(c, dark, IN(0.0016 - abs(p.y - 0.597)));
float lace = abs(side - 0.010 - 0.006 * sin(h * 60.0 + (p.x > 0 ? 0.0 : 1.3)));
c = lerp(c, band, IN(0.0026 - lace) * IN(h - 0.014) * IN((p.x > 0 ? 0.105 : 0.088) - h) * step(0.05, p.z));
c *= Shade.r * (0.94 + 0.12 * frac(sin(dot(floor(p * 900.0), float3(12.9, 78.2, 37.7))) * 43758.5));
return c * lerp(1.0, 0.28, Cut2.y);
'''

# Ткань полощется по нижнему краю
FLAP = r'''
float low = smoothstep(0.84, 0.575, Cut.y); float a = atan2(Cut2.x, abs(Cut.x) - 0.09);
float w = sin(a * 3.0 + Time * 17.0 + Cut.y * 22.0) + 0.6 * sin(a * 5.0 - Time * 27.0 + Cut.x * 30.0);
return Vn * w * 0.38 * low * low;
'''

SKIN = r'''
float3 a = Micro.xyz, b = Micro2.xyz;
float2 n = a.xy * 0.42 + b.xy * 0.30;
Normal = normalize(float3(n, 1));
// мокрая кожа: блеск пятнами, во впадинах вода держится дольше
float wet = saturate(0.55 + (Micro2.z < 0.97 ? 0.12 : 0) + (0.5 - Shade.r) * 0.8);
Rough = clamp(Tex.a * lerp(1.08, 0.84, wet), 0.26, 0.85);
float cave = saturate(0.52 + Shade.r * 0.96);
return Tex.rgb * lerp(float3(0.82, 0.70, 0.65), 1, cave);
'''


def flesh(name, texture, micro, tile):
    m = Mat(name, shading_model=MSM.MSM_PREINTEGRATED_SKIN, used_with_skeletal_mesh=True)
    def sample(t, kind, uv=None):
        e = m.node(unreal.MaterialExpressionTextureSample, texture=t, sampler_type=kind)
        if uv:
            link(uv, '', e, 0)
        return e
    ST = unreal.MaterialSamplerType
    c = sample(texture, ST.SAMPLERTYPE_COLOR)
    both = m.custom('return float4(C, A);', dict(C=c, A=m.pin(c, 'A')), unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    n1 = sample(micro, ST.SAMPLERTYPE_NORMAL, m.node(unreal.MaterialExpressionTextureCoordinate, u_tiling=tile, v_tiling=tile))
    n2 = sample(micro, ST.SAMPLERTYPE_NORMAL, m.node(unreal.MaterialExpressionTextureCoordinate, u_tiling=tile * 0.31, v_tiling=tile * 0.31))
    e = m.custom(SKIN, dict(Tex=both, Micro=n1, Micro2=n2, Shade=m.node(unreal.MaterialExpressionVertexColor)), F3, [('Normal', F3), ('Rough', F1)])
    m.out(e, 'return', P.MP_BASE_COLOR)
    m.out(e, 'Normal', P.MP_NORMAL)
    m.out(e, 'Rough', P.MP_ROUGHNESS)
    m.out(m.node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(0.16, 0.040, 0.020, 1)), '', P.MP_SUBSURFACE_COLOR)
    m.out(m.node(unreal.MaterialExpressionConstant, r=0.95), '', P.MP_OPACITY)
    return m.done()


def eyeball(texture):
    m = Mat('M_Eye', used_with_skeletal_mesh=True)
    c = m.node(unreal.MaterialExpressionTextureSample, texture=texture, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    m.out(m.custom('return C * smoothstep(0.24, 0.46, At.y) * smoothstep(0.98, 0.55, length(At - 0.5) * 2.0);', dict(C=c, At=m.uv(0)), F3), '', P.MP_BASE_COLOR)
    m.out(m.node(unreal.MaterialExpressionConstant, r=0.05), '', P.MP_ROUGHNESS)
    return m.done()


def painted(name, rough, code='', **kw):
    """Цвет из вершин: кожа, шорты, волосы, доска"""
    m = Mat(name, two_sided=True, **kw)
    v = m.node(unreal.MaterialExpressionVertexColor)
    if name == 'M_Cloth':
        v = m.custom(CLOTH, dict(Shade=v, Cut=m.uv(0), Cut2=m.uv(1)), F3)
    m.out(v, '', P.MP_BASE_COLOR)
    m.out(m.node(unreal.MaterialExpressionConstant, r=rough), '', P.MP_ROUGHNESS)
    if name == 'M_Cloth':
        flap = m.custom(FLAP, dict(Cut=m.uv(0), Cut2=m.uv(1), Time=m.node(unreal.MaterialExpressionTime), Vn=m.node(unreal.MaterialExpressionVertexNormalWS)), F3)
        m.out(flap, '', P.MP_WORLD_POSITION_OFFSET)
    if name == 'M_Board':
        m.out(m.node(unreal.MaterialExpressionConstant, r=0.9), '', P.MP_CUSTOM_DATA0)
        m.out(m.node(unreal.MaterialExpressionConstant, r=0.06), '', P.MP_CUSTOM_DATA1)
    return m.done()


def spray(name, f, kind):
    m = Mat(name, blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, two_sided=True, translucency_lighting_mode=unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL)
    data, corner, ident = m.par('Data', f), m.uv(0), m.uv(1)
    if kind:
        e = m.custom('return CrestMist(State, Data, Foam, FoamSampler, At, Id, Tint, Glow);', dict(State=m.par('State', f), Data=data, At=corner, Id=ident, Foam=m.tex(f)), F1, [('Tint', F3), ('Glow', F3)], ['Spray.ush'])
        fade = m.node(unreal.MaterialExpressionDepthFade, fade_distance_default=45.0)
        link(e, 'return', fade, 0)
        m.out(fade, '', P.MP_OPACITY)
        m.out(e, 'Tint', P.MP_BASE_COLOR)
        m.out(e, 'Glow', P.MP_EMISSIVE_COLOR)
        m.out(m.node(unreal.MaterialExpressionConstant, r=1.0), '', P.MP_ROUGHNESS)
    else:
        e = m.custom('return smoothstep(1.0, 0.4, length(At * 2.0 - 1.0)) * CrestSprayData(Data, Id, 1).x;', dict(Data=data, At=corner, Id=ident), F1, (), ['Spray.ush'])
        m.out(e, '', P.MP_OPACITY)
        m.out(m.node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(0.95, 0.95, 0.95, 1)), '', P.MP_BASE_COLOR)
    o = m.custom('return CrestSprayOffset(Data, At, Id, %d.0);' % kind, dict(Data=data, At=corner, Id=ident), F3, (), ['Spray.ush'])
    m.out(o, '', P.MP_WORLD_POSITION_OFFSET)
    return m.done()


def rain(f):
    m = Mat('M_Rain', blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, two_sided=True, shading_model=unreal.MaterialShadingModel.MSM_UNLIT)
    at = dict(State=m.par('State', f), At=m.uv(0), Id=m.uv(1))
    o = m.custom('return CrestRainOffset(State, At, Id, Fade);', at, F3, [('Fade', F1)], ['Weather.ush'])
    m.out(o, 'return', P.MP_WORLD_POSITION_OFFSET)
    soft = m.node(unreal.MaterialExpressionVertexInterpolator)
    link(o, 'Fade', soft, 0)
    e = m.custom('Glow = lerp(float3(0.34, 0.39, 0.44), float3(1.1, 1.2, 1.5), saturate(CrestState(State, 25, 0).w)); return Fade * 0.34 * saturate(1.0 - abs(At.x * 2.0 - 1.0)) * smoothstep(1.0, 0.5, abs(At.y * 2.0 - 1.0));', dict(State=at['State'], At=at['At'], Fade=soft), F1, [('Glow', F3)], ['Weather.ush'])
    m.out(e, 'return', P.MP_OPACITY)
    m.out(e, 'Glow', P.MP_EMISSIVE_COLOR)
    return m.done()


def bolt():
    m = Mat('M_Bolt', blend_mode=unreal.BlendMode.BLEND_ADDITIVE, two_sided=True, shading_model=unreal.MaterialShadingModel.MSM_UNLIT)
    sp(m.m, use_translucency_vertex_fog=False)
    seed, power = (m.node(unreal.MaterialExpressionScalarParameter, parameter_name=n, default_value=1.0) for n in ('Seed', 'Power'))
    m.out(m.custom('return CrestBolt(At, Seed, Power);', dict(At=m.uv(0), Seed=seed, Power=power), F3, (), ['Weather.ush']), '', P.MP_EMISSIVE_COLOR)
    return m.done()


# --- Только новые модели, уровень и материалы не трогаем: CREST_ONLY=Fish,Longboard Scripts/build.sh ---
if os.environ.get('CREST_ONLY'):
    REIMPORT = os.environ['CREST_ONLY'].split(',')
    for name in REIMPORT:
        rig(name, unreal.StaticMesh)
    log('models ready')
    unreal.SystemLibrary.quit_editor()
    raise SystemExit

# --- Сцена ---
log('assets')
waves, foam = tex('T_Waves'), tex('T_Foam')
ml = land(foam)
water(waves, foam), spray('M_Mist', foam, 1), spray('M_Drops', foam, 0), rain(foam), bolt()
MSM = unreal.MaterialShadingModel
TC = unreal.TextureCompressionSettings
micro = tex('T_SkinMicro', TC.TC_NORMALMAP)
flesh('M_Skin', tex('T_Skin', TC.TC_BC7, True), micro, 34.0), flesh('M_SkinBody', tex('T_SkinBody', TC.TC_BC7, True), micro, 46.0), eyeball(tex('T_Eye', TC.TC_BC7, True))
for name, rough in (('M_Cloth', 0.62), ('M_Hair', 0.5)):
    painted(name, rough, used_with_skeletal_mesh=True)
painted('M_Board', 0.35, shading_model=MSM.MSM_CLEAR_COAT), painted('M_Fins', 0.3)
coast = mesh('Land', True)
rig('Grid', unreal.StaticMesh), rig('Quads', unreal.StaticMesh), rig('Shortboard', unreal.StaticMesh), rig('Fish', unreal.StaticMesh), rig('Longboard', unreal.StaticMesh), rig('SurferRig', unreal.SkeletalMesh)

levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
if EAL.does_asset_exist('/Game/Maps/Giant'):
    levels.load_level('/Game/Maps/Giant')
    actors.destroy_actors([a for a in actors.get_all_level_actors() if not isinstance(a, (unreal.WorldSettings, unreal.Brush))])
else:
    levels.new_level('/Game/Maps/Giant')

a = actors.spawn_actor_from_object(coast, unreal.Vector(0, 0, 0))
a.set_actor_label('Land')
a.set_actor_rotation(unreal.Rotator(roll=0, pitch=0, yaw=27), False)  # мыс выходит вперёд, в кадр
a.static_mesh_component.set_material(0, ml)
a.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(0, 0, 500))  # сёрфера ставит C++: ACrestSurfer

sun_dir = ue(S['sun'])
sun = actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 3000), unreal.MathLibrary.conv_vector_to_rotator(unreal.Vector(-sun_dir.x, -sun_dir.y, -sun_dir.z)))
sc = sun.get_component_by_class(unreal.DirectionalLightComponent)
sp(sc, mobility=unreal.ComponentMobility.MOVABLE, intensity=12.0, atmosphere_sun_light=True, light_source_angle=0.7, cast_cloud_shadows=False, use_temperature=True, temperature=5900.0, dynamic_shadow_distance_movable_light=60000.0)
actors.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0, 0, 0))
cl = actors.spawn_actor_from_class(unreal.VolumetricCloud, unreal.Vector(0, 0, 0))
cc = cl.get_component_by_class(unreal.VolumetricCloudComponent)
base = cc.get_editor_property('material')
if EAL.does_asset_exist('/Game/Mat/MI_Clouds'):
    puffs = EAL.load_asset('/Game/Mat/MI_Clouds')
else:
    puffs = unreal.AssetToolsHelpers.get_asset_tools().create_asset('MI_Clouds', '/Game/Mat', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
M.set_material_instance_parent(puffs, base)
M.set_material_instance_scalar_parameter_value(puffs, 'Cloud_GlobalCoverage', -0.36)
M.set_material_instance_scalar_parameter_value(puffs, 'Cloud_GlobalDensity', 0.014)
M.update_material_instance(puffs)
sp(cc, material=puffs)
log('cloud params', [(str(n), M.get_material_instance_scalar_parameter_value(base, n)) for n in M.get_scalar_parameter_names(base)], [(str(n), str(M.get_material_instance_vector_parameter_value(base, n))) for n in M.get_vector_parameter_names(base)])
sp(cc, layer_bottom_altitude=1.6, layer_height=4.0, view_sample_count_scale=2.0, reflection_view_sample_count_scale_value=0.6)
sky = actors.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 3000))
sp(sky.get_component_by_class(unreal.SkyLightComponent), mobility=unreal.ComponentMobility.MOVABLE, real_time_capture=True, intensity=1.0)
fog = actors.spawn_actor_from_class(unreal.ExponentialHeightFog, unreal.Vector(0, 0, 0))
sp(fog.get_component_by_class(unreal.ExponentialHeightFogComponent), fog_density=0.0018, fog_height_falloff=0.02)

pp = actors.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 0))
sp(pp, unbound=True)
ps = pp.get_editor_property('settings')
sp(ps, override_bloom_intensity=True, bloom_intensity=0.45, override_vignette_intensity=True, vignette_intensity=0.35, override_film_grain_intensity=True, film_grain_intensity=0.08, override_motion_blur_amount=True, motion_blur_amount=0.15,
   override_lumen_reflection_quality=True, lumen_reflection_quality=1.0, override_auto_exposure_method=True, auto_exposure_method=unreal.AutoExposureMethod.AEM_MANUAL,
   override_auto_exposure_apply_physical_camera_exposure=True, auto_exposure_apply_physical_camera_exposure=False, override_auto_exposure_bias=True, auto_exposure_bias=0.7)
sp(pp, settings=ps)

levels.save_current_level()
EAL.save_directory('/Game', False, True)
log('scene ready')
unreal.SystemLibrary.quit_editor()
