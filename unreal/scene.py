"""Cree dans Unreal le materiau des nuages et la carte /Game/Nuages/Ciel. Lance par installe.py, dans l'editeur."""
import unreal

DOSSIER = "/Game/Nuages"
actifs, dessin, outils = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.AssetToolsHelpers.get_asset_tools()
niveaux, acteurs = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem), unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def regle(objet, **valeurs):
    """Un reglage de confort absent de cette version ne doit pas empecher la scene d'exister."""
    for nom, valeur in valeurs.items():
        try: objet.set_editor_property(nom, valeur)
        except Exception as e: unreal.log_warning(f"NUAGES reglage ignore : {type(objet).__name__}.{nom} ({e})")


def actif(nom, classe, fabrique=None):
    chemin = f"{DOSSIER}/{nom}"
    return actifs.load_asset(chemin) if actifs.does_asset_exist(chemin) else outils.create_asset(nom, DOSSIER, classe, fabrique)


# Opacite (1/m) en un point. La quantite d'eau vient de la simulation ; le bruit deplace et ronge les bords, comme dans visite.glsl.
# shortcut: le bruit reste fixe dans l'air au lieu de suivre le vent ; a faire voyager si on le voit glisser sur les nuages
OPACITE = """
float3 p = WP/100. - Centre; float3 uv = float3(p.x/Cote + .5, .5 - p.y/Cote, p.z/Haut);
if (any(uv < 0.) || any(uv > 1.)) return 0.;
float3 o = p*67./Maille, a = frac(o/1100.), b = frac(o/290. + .37);
float4 gros = Texture3DSampleLevel(Bruit, BruitSampler, (a*96. + .5)/97., 0), fin = Texture3DSampleLevel(Bruit, BruitSampler, (b*96. + .5)/97., 0);
float3 d = Maille*((gros.rgb - .5)*2.8 + (fin.rgb - .5)*.95), m = .5*Maille/float3(Cote, Cote, Haut);
uv = clamp(uv + float3(d.x/Cote, -d.y/Cote, d.z/Haut), m, 1. - m);
float4 q = lerp(Texture3DSampleLevel(A, ASampler, uv, 0), Texture3DSampleLevel(B, BSampler, uv, 0), PartB);
float ronge = (.55*fin.a + .225)*(1. - .85*q.b)*.045;
return q.r*smoothstep(ronge, ronge + lerp(.02, .004, q.b), q.r) + q.g;
"""


def cree_materiau():
    images = {}
    for nom in ("ImageA", "ImageB", "Bruit"):
        images[nom] = t = actif("T_" + nom, unreal.TextureRenderTargetVolume, unreal.TextureRenderTargetVolumeFactoryNew()); regle(t, size_x=4, size_y=4, size_z=4, hdr=True); actifs.save_loaded_asset(t)
    m = actif("M_Nuages", unreal.Material, unreal.MaterialFactoryNew()); dessin.delete_all_material_expressions(m)
    m.set_editor_property("material_domain", unreal.MaterialDomain.MD_VOLUME); m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE); regle(m, used_with_volumetric_cloud=True)
    noeud = lambda classe, y, x=-800: dessin.create_material_expression(m, classe, x, y)
    entrees = {"WP": noeud(unreal.MaterialExpressionWorldPosition, 0)}
    for i, (nom, image) in enumerate((("A", "ImageA"), ("B", "ImageB"), ("Bruit", "Bruit"))):
        e = entrees[nom] = noeud(unreal.MaterialExpressionTextureObject, 150 + 150 * i); e.set_editor_property("texture", images[image]); regle(e, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    for i, (nom, v) in enumerate((("PartB", 0.), ("Cote", 16000.), ("Haut", 12000.), ("Maille", 125.))):
        e = entrees[nom] = noeud(unreal.MaterialExpressionScalarParameter, 600 + 100 * i); e.set_editor_property("parameter_name", nom); e.set_editor_property("default_value", v)
    e = entrees["Centre"] = noeud(unreal.MaterialExpressionConstant3Vector, 1000); e.set_editor_property("constant", unreal.LinearColor(0, 0, 0, 1))
    c = noeud(unreal.MaterialExpressionCustom, 300, -400); liste = []
    for nom in entrees: x = unreal.CustomInput(); x.set_editor_property("input_name", nom); liste.append(x)
    c.set_editor_property("inputs", liste); c.set_editor_property("code", OPACITE); c.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    for nom, e in entrees.items():
        if not dessin.connect_material_expressions(e, "", c, nom): raise RuntimeError(f"entree {nom} non branchee")
    blanc = noeud(unreal.MaterialExpressionConstant3Vector, 0, -400); blanc.set_editor_property("constant", unreal.LinearColor(1, 1, 1, 1))
    dessin.connect_material_property(blanc, "", unreal.MaterialProperty.MP_BASE_COLOR); dessin.connect_material_property(c, "", unreal.MaterialProperty.MP_SUBSURFACE_COLOR)      # dans un volume, l'opacite passe par cette entree
    # Lumiere : pic vers le soleil, un peu vers l'arriere, et deux rebonds de plus en plus diffus
    regle(noeud(unreal.MaterialExpressionVolumetricAdvancedMaterialOutput, 700, -400), const_phase_g=.8, const_phase_g2=-.2, const_phase_blend=.3, const_multi_scattering_contribution=.6,
          const_multi_scattering_occlusion=.35, const_multi_scattering_eccentricity=.55, multi_scattering_approximation_octave_count=2, ray_march_volume_shadow=True, ground_contribution=True)
    dessin.recompile_material(m); actifs.save_loaded_asset(m); return m, images


def cree_sol():
    m = actif("M_Sol", unreal.Material, unreal.MaterialFactoryNew()); dessin.delete_all_material_expressions(m)
    for nom, propriete, v in (("couleur", unreal.MaterialProperty.MP_BASE_COLOR, (.05, .075, .03)), ("rugueux", unreal.MaterialProperty.MP_ROUGHNESS, (.95,) * 3)):
        e = dessin.create_material_expression(m, unreal.MaterialExpressionConstant3Vector, -300, 0); e.set_editor_property("constant", unreal.LinearColor(*v, 1)); dessin.connect_material_property(e, "", propriete)
    dessin.recompile_material(m); actifs.save_loaded_asset(m); return m


def cree_carte(matiere, images):
    carte = DOSSIER + "/Ciel"
    if actifs.does_asset_exist(carte): niveaux.load_level(carte); [acteurs.destroy_actor(a) for a in acteurs.get_all_level_actors()]
    else: niveaux.new_level(carte)
    pose = lambda classe, x=0., y=0., z=0., **r: acteurs.spawn_actor_from_class(classe, unreal.Vector(x, y, z), unreal.Rotator(**r))
    n = pose(unreal.Nuages); n.set_editor_property("matiere", matiere); n.set_editor_property("image_a", images["ImageA"]); n.set_editor_property("image_b", images["ImageB"]); n.set_editor_property("bruit", images["Bruit"])
    soleil = pose(unreal.DirectionalLight, z=50000., pitch=-32., yaw=60.).get_component_by_class(unreal.DirectionalLightComponent)
    regle(soleil, mobility=unreal.ComponentMobility.MOVABLE, intensity=10., atmosphere_sun_light=True, cast_cloud_shadows=True, cloud_shadow_extent=20.)
    pose(unreal.SkyAtmosphere); regle(pose(unreal.SkyLight, z=50000.).get_component_by_class(unreal.SkyLightComponent), mobility=unreal.ComponentMobility.MOVABLE, real_time_capture=True)
    sol = pose(unreal.StaticMeshActor); sol.static_mesh_component.set_static_mesh(actifs.load_asset("/Engine/BasicShapes/Plane")); sol.static_mesh_component.set_material(0, cree_sol()); sol.set_actor_scale3d(unreal.Vector(100000, 100000, 1))
    pose(unreal.PlayerStart, x=-1500000., z=150000., pitch=0., yaw=0.)      # a 15 km de l'orage, 1500 m d'altitude, face a lui
    regle(unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world().get_world_settings(), default_game_mode=unreal.GameModeBase)      # celui d'Unreal, ou l'on vole
    if not niveaux.save_current_level(): raise RuntimeError("carte non enregistree")


cree_carte(*cree_materiau()); unreal.log("NUAGES scene prete")
