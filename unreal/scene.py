"""Cree dans Unreal le materiau des nuages et la carte /Game/Nuages/Ciel. Lance par installe.py, dans l'editeur."""
import os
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


# Opacite (1/m) en un point. La quantite d'eau vient de la simulation ; le bruit la decoupe en bourgeons, a trois tailles. Le bord est net et le coeur plein :
# un cumulus est opaque en une dizaine de metres. Seule la pluie reste vaporeuse.
# shortcut: le bruit reste fixe dans l'air au lieu de suivre le vent ; a faire voyager si on le voit glisser sur les nuages
OPACITE = """
#define LIT(T, p) Texture3DSampleLevel(T, T##Sampler, (frac(p)*96. + .5)/97., 0)
float3 p = WP/100.; float3 taille = float3(Cote, -Cote, Haut), uv = p/taille + float3(.5, .5, 0.);
if (any(uv < 0.) || any(uv > 1.)) return 0.;
float3 d = (LIT(Bruit, p/(6400.*Bourgeons)).rgb - .5)*1500.*Bourgeons;
uv = clamp((p + d*float3(.5, .5, .3))/taille + float3(.5, .5, 0.), .003, .997);
float4 q = lerp(Texture3DSampleLevel(A, ASampler, uv, 0), Texture3DSampleLevel(B, BSampler, uv, 0), PartB);
if (q.r < .004) return q.g;
float gros = LIT(Bruit, p/(2300.*Bourgeons) + .37).a, fin = .5, pres = 1. - smoothstep(8000., 26000., length(WP - Oeil)/100.);
if (pres > 0.) fin = lerp(.5, LIT(Bruit, (p + d.yzx*.2)/(620.*Bourgeons)).a, pres);
float mou = 1. - .7*q.b, bord = (.013 + max(1. - .74*gros - .26*fin, 0.)*.07)*mou;
return .15*smoothstep(bord, bord + .012*mou, q.r)*(.3 + .7*smoothstep(bord, bord + .05, q.r))*(1. - .6*q.b) + q.g;
"""
# Un eclair dans le nuage : sa lumiere s'etale de proche en proche et faiblit
LUEUR = "float r = length(WP/100. - EclairLieu); return Opacite*EclairCouleur*pow(400./(400. + r), 2.)*exp(-r/2500.);"


def entree_params(noeud):
    e = {}
    for i, (nom, v) in enumerate((("PartB", 0.), ("Cote", 24000.), ("Haut", 12000.), ("Bourgeons", 1.))):
        x = e[nom] = noeud(unreal.MaterialExpressionScalarParameter, 600 + 100 * i); x.set_editor_property("parameter_name", nom); x.set_editor_property("default_value", v)
    return e


def calcule(noeud, code, sortie, y, entrees):
    c = noeud(unreal.MaterialExpressionCustom, y, -400); liste = []
    for nom in entrees: x = unreal.CustomInput(); x.set_editor_property("input_name", nom); liste.append(x)
    c.set_editor_property("inputs", liste); c.set_editor_property("code", code); c.set_editor_property("output_type", sortie)
    for nom, e in entrees.items():
        if not dessin.connect_material_expressions(e, "", c, nom): raise RuntimeError(f"entree {nom} non branchee")
    return c


def couleur(noeud, nom, y):
    e = noeud(unreal.MaterialExpressionVectorParameter, y); e.set_editor_property("parameter_name", nom); e.set_editor_property("default_value", unreal.LinearColor(0, 0, 0, 1)); return e


def cree_materiau():
    images = {}
    for nom in ("ImageA", "ImageB", "Bruit"):
        images[nom] = t = actif("T_" + nom, unreal.TextureRenderTargetVolume, unreal.TextureRenderTargetVolumeFactoryNew()); regle(t, size_x=4, size_y=4, size_z=4, hdr=True); actifs.save_loaded_asset(t)
    m = actif("M_Nuages", unreal.Material, unreal.MaterialFactoryNew()); dessin.delete_all_material_expressions(m)
    m.set_editor_property("material_domain", unreal.MaterialDomain.MD_VOLUME); m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE); regle(m, used_with_volumetric_cloud=True)
    noeud = lambda classe, y, x=-800: dessin.create_material_expression(m, classe, x, y)
    entrees = {"WP": noeud(unreal.MaterialExpressionWorldPosition, 0), "Oeil": noeud(unreal.MaterialExpressionCameraPositionWS, 80)}
    for i, (nom, image) in enumerate((("A", "ImageA"), ("B", "ImageB"), ("Bruit", "Bruit"))):
        e = entrees[nom] = noeud(unreal.MaterialExpressionTextureObject, 150 + 150 * i); e.set_editor_property("texture", images[image]); regle(e, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    entrees.update(entree_params(noeud))
    c = calcule(noeud, OPACITE, unreal.CustomMaterialOutputType.CMOT_FLOAT1, 300, entrees)
    l = calcule(noeud, LUEUR, unreal.CustomMaterialOutputType.CMOT_FLOAT3, 600, {"WP": entrees["WP"], "Opacite": c, "EclairLieu": couleur(noeud, "EclairLieu", 1100), "EclairCouleur": couleur(noeud, "EclairCouleur", 1300)})
    blanc = noeud(unreal.MaterialExpressionConstant3Vector, 0, -400); blanc.set_editor_property("constant", unreal.LinearColor(1, 1, 1, 1))
    for e, propriete in ((blanc, unreal.MaterialProperty.MP_BASE_COLOR), (c, unreal.MaterialProperty.MP_SUBSURFACE_COLOR), (l, unreal.MaterialProperty.MP_EMISSIVE_COLOR)): dessin.connect_material_property(e, "", propriete)      # dans un volume, l'opacite passe par « subsurface »
    # Lumiere : cretes eclatantes, cote ombre franc. Sans clamp a False, Unreal ramene les rebonds presque a rien et le nuage vire au gris
    regle(noeud(unreal.MaterialExpressionVolumetricAdvancedMaterialOutput, 700, -400), const_phase_g=.8, const_phase_g2=-.2, const_phase_blend=.3, const_multi_scattering_contribution=.5, const_multi_scattering_occlusion=.3,
          const_multi_scattering_eccentricity=.5, clamp_multi_scattering_contribution=False, multi_scattering_approximation_octave_count=2, ray_march_volume_shadow=True, ground_contribution=True)
    dessin.recompile_material(m); actifs.save_loaded_asset(m); return m, images


def cree_eclair():
    m = actif("M_Eclair", unreal.Material, unreal.MaterialFactoryNew()); dessin.delete_all_material_expressions(m); m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT); regle(m, used_with_instanced_static_meshes=True)
    dessin.connect_material_property(couleur(lambda classe, y: dessin.create_material_expression(m, classe, -300, y), "Couleur", 0), "", unreal.MaterialProperty.MP_EMISSIVE_COLOR); dessin.recompile_material(m); actifs.save_loaded_asset(m); return m


def importe_sons(noms, boucle):
    """Une scene muette vaut mieux que pas de scene : un son qui ne s'importe pas est seulement signale."""
    sons = []
    for nom in noms:
        t = unreal.AssetImportTask()
        for k, v in dict(filename=os.path.join(os.environ["NUAGES_ICI"], "Nuages/Donnees", f"son_{nom}.wav"), destination_path=DOSSIER, destination_name="S_" + nom, automated=True, replace_existing=True, save=True).items(): t.set_editor_property(k, v)
        outils.import_asset_tasks([t]); s = actifs.load_asset(f"{DOSSIER}/S_{nom}")
        if not s: unreal.log_warning(f"NUAGES son absent : {nom}")
        else:
            regle(s, looping=boucle)
            if boucle: regle(s, virtualization_mode=unreal.VirtualizationMode.PLAY_WHEN_SILENT)
            actifs.save_loaded_asset(s)
        sons.append(s)
    return sons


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
    n.set_editor_property("matiere_eclair", cree_eclair()); n.set_editor_property("fonds", importe_sons(("vent", "pluie", "grele", "tempete"), True)); n.set_editor_property("tonnerres", importe_sons([f"tonnerre{i}" for i in range(3)], False))
    soleil = pose(unreal.DirectionalLight, z=50000., pitch=-32., yaw=60.).get_component_by_class(unreal.DirectionalLightComponent)
    regle(soleil, mobility=unreal.ComponentMobility.MOVABLE, intensity=10., atmosphere_sun_light=True, cast_cloud_shadows=True, cloud_shadow_extent=20.)
    pose(unreal.SkyAtmosphere); regle(pose(unreal.SkyLight, z=50000.).get_component_by_class(unreal.SkyLightComponent), mobility=unreal.ComponentMobility.MOVABLE, real_time_capture=True, cloud_ambient_occlusion=True)
    sol = pose(unreal.StaticMeshActor); sol.static_mesh_component.set_static_mesh(actifs.load_asset("/Engine/BasicShapes/Plane")); sol.static_mesh_component.set_material(0, cree_sol()); sol.set_actor_scale3d(unreal.Vector(100000, 100000, 1))
    pose(unreal.PlayerStart, x=-1800000., z=150000., pitch=0., yaw=0.)      # a 18 km de l'orage, 1500 m d'altitude, face a lui
    regle(unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world().get_world_settings(), default_game_mode=unreal.NuagesJeu)
    if not niveaux.save_current_level(): raise RuntimeError("carte non enregistree")


cree_carte(*cree_materiau()); unreal.log("NUAGES scene prete")
