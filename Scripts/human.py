# Собирает тело сёрфера из MetaHuman без интернета: фигура → /Game/Human/Src. Запуск: Scripts/human.sh
import unreal
DIR = '/Game/Human/Src'
def log(*a): print('CREST', *a)
E = unreal.EditorAssetLibrary
if E.does_directory_exist(DIR): E.delete_directory(DIR)
ch = unreal.AssetToolsHelpers.get_asset_tools().create_asset('Surfer', DIR, unreal.MetaHumanCharacter, unreal.new_object(unreal.MetaHumanCharacterFactoryNew))
sub = unreal.get_editor_subsystem(unreal.MetaHumanCharacterEditorSubsystem)
log('edit', sub.try_add_object_to_edit(ch))
cons = list(sub.get_body_constraints(ch))
for c in cons: log('constraint', c.name, c.is_active, round(c.target_measurement, 2), round(c.min_measurement, 2), round(c.max_measurement, 2))
def put(name, share=None, value=None):
    for c in cons:
        if str(c.name).lower() == name:
            c.is_active = True
            c.target_measurement = value if value is not None else c.min_measurement + (c.max_measurement - c.min_measurement) * share
            log('set', name, c.target_measurement)
put('masculine/feminine', 0.0)
put('muscularity', 0.78); put('fat', 0.12); put('height', value=178.0); put('waist', value=81.0)
sub.set_body_constraints(ch, cons)
sub.commit_body_state(ch)
for c in sub.get_body_constraints(ch):
    if str(c.name) in ('Masculine/Feminine', 'Muscularity', 'Fat', 'Height', 'Across Shoulder', 'Chest', 'Waist', 'Hip'): log('now', c.name, c.is_active, round(c.target_measurement, 2))
p = unreal.MetaHumanGeometryExportParams()
p.project_path = DIR; p.head_skeletal_mesh = True; p.body_skeletal_mesh = True; p.full_body_skeletal_mesh = True
log('export', unreal.MetaHumanCharacterExportBlueprintLibrary.export_geometry(ch, p))
sub.remove_object_to_edit(ch)
E.save_directory(DIR, False, True)
o = unreal.GLTFExportOptions()
for k, v in dict(export_uniform_scale=0.01, export_vertex_colors=False, export_vertex_skin_weights=True, export_source_model=False, default_level_of_detail=0, export_preview_mesh=False,
                 bake_material_inputs=unreal.GLTFMaterialBakeMode.DISABLED, texture_image_format=unreal.GLTFTextureImageFormat.NONE, export_morph_targets=False, export_animation_sequences=False).items():
    try: o.set_editor_property(k, v)
    except Exception as e: log('no option', k, str(e)[:90])
out = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()) + 'Source_Assets/Human.glb'
log('glb', unreal.GLTFExporter.export_to_gltf(unreal.load_asset(DIR + '/Surfer_FullBody'), out, o, set()))
log('human done')
unreal.SystemLibrary.quit_editor()
