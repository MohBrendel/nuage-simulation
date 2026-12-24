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


# Le rendu est dans Nuages/Shaders/Rendu.ush ; ici on ne fait que lui donner ses textures et ses reglages. « Fond » : ce qu'il y a derriere, pour s'arreter au sol
RENDU = """
FNuageVue v; v.Taille = Taille; v.Soleil = Soleil; v.CoulSoleil = CoulSoleil; v.CoulCiel = CoulCiel; v.EclairLieu = EclairLieu; v.EclairCouleur = EclairCouleur; v.Relais = Relais; v.Bourgeons = Bourgeons; v.Temps = Temps;
float3 d = (WP - Oeil)/100.; float l = length(d); d /= l;
if (l < NuageSortie(v, Oeil/100., d)*.999 - 2.) return 0.;
return NuageRend(Im, ImSampler, Gl, GlSampler, Br, BrSampler, v, Oeil/100., d, Fond/Prof*l);
"""
OMBRE = "float3 u = float3(WP.x/Taille.x, -WP.y/Taille.y, WP.z/Taille.z)/100. + float3(.5, .5, 0.); return any(u < 0.) || any(u > 1.) ? 0. : .03*smoothstep(.4, .6, Texture3DSampleLevel(Im, ImSampler, clamp(u, .004, .996), 0).a);"


def calcule(noeud, code, sortie, y, entrees, fichiers=()):
    c = noeud(unreal.MaterialExpressionCustom, y, -400); liste = []
    for nom in entrees: x = unreal.CustomInput(); x.set_editor_property("input_name", nom); liste.append(x)
    c.set_editor_property("inputs", liste); c.set_editor_property("code", code); c.set_editor_property("output_type", sortie)
    if fichiers: c.set_editor_property("include_file_paths", list(fichiers))
    for nom, e in entrees.items():
        if not dessin.connect_material_expressions(e, "", c, nom): raise RuntimeError(f"entree {nom} non branchee")
    return c


def couleur(noeud, nom, y, v=(0, 0, 0)):
    e = noeud(unreal.MaterialExpressionVectorParameter, y); e.set_editor_property("parameter_name", nom); e.set_editor_property("default_value", unreal.LinearColor(*v, 1)); return e


def nombre(noeud, nom, y, v): e = noeud(unreal.MaterialExpressionScalarParameter, y); e.set_editor_property("parameter_name", nom); e.set_editor_property("default_value", v); return e


def image(noeud, t, y): e = noeud(unreal.MaterialExpressionTextureObject, y); e.set_editor_property("texture", t); regle(e, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR); return e


def cree_materiau():
    images = {}
    for nom in ("Image", "Glisse", "Bruit"):
        images[nom] = t = actif("T_" + nom, unreal.TextureRenderTargetVolume, unreal.TextureRenderTargetVolumeFactoryNew()); regle(t, size_x=4, size_y=4, size_z=4, hdr=True); actifs.save_loaded_asset(t)
    m = actif("M_Rendu", unreal.Material, unreal.MaterialFactoryNew()); dessin.delete_all_material_expressions(m)
    for k, v in dict(blend_mode=unreal.BlendMode.BLEND_ALPHA_COMPOSITE, shading_model=unreal.MaterialShadingModel.MSM_UNLIT, two_sided=True, disable_depth_test=True).items(): m.set_editor_property(k, v)
    regle(m, use_translucency_vertex_fog=False)                    # l'air entre nous et le nuage est compte dans Rendu.ush
    noeud = lambda classe, y, x=-800: dessin.create_material_expression(m, classe, x, y); grand = (24000., 24000., 12000.)
    e = {"WP": noeud(unreal.MaterialExpressionWorldPosition, 0), "Oeil": noeud(unreal.MaterialExpressionCameraPositionWS, 80), "Fond": noeud(unreal.MaterialExpressionSceneDepth, 160), "Prof": noeud(unreal.MaterialExpressionPixelDepth, 240),
         "Im": image(noeud, images["Image"], 320), "Gl": image(noeud, images["Glisse"], 480), "Br": image(noeud, images["Bruit"], 640), "Relais": nombre(noeud, "Relais", 800, 0.), "Bourgeons": nombre(noeud, "Bourgeons", 880, 1.), "Temps": nombre(noeud, "Temps", 920, 0.)}
    for i, (nom, v) in enumerate((("Taille", grand), ("Soleil", (-.424, .734, .53)), ("CoulSoleil", (13., 12.2, 11.)), ("CoulCiel", (.2, .27, .4)), ("EclairLieu", (0, 0, 0)), ("EclairCouleur", (0, 0, 0)))): e[nom] = couleur(noeud, nom, 960 + 200 * i, v)
    c = calcule(noeud, RENDU, unreal.CustomMaterialOutputType.CMOT_FLOAT4, 300, e, ["/Plugin/Nuages/Rendu.ush"])
    for canaux, propriete, y in (("rgb", unreal.MaterialProperty.MP_EMISSIVE_COLOR, 250), ("a", unreal.MaterialProperty.MP_OPACITY, 400)):
        x = noeud(unreal.MaterialExpressionComponentMask, y, -200); [x.set_editor_property(k, k in canaux) for k in "rgba"]
        if not (dessin.connect_material_expressions(c, "", x, "") and dessin.connect_material_property(x, "", propriete)): raise RuntimeError("sortie du rendu non branchee")
    dessin.recompile_material(m); actifs.save_loaded_asset(m)

    o = actif("M_Ombre", unreal.Material, unreal.MaterialFactoryNew()); dessin.delete_all_material_expressions(o)      # nuage simplifie, pour l'ombre au sol et la lumiere du ciel
    o.set_editor_property("material_domain", unreal.MaterialDomain.MD_VOLUME); o.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE); regle(o, used_with_volumetric_cloud=True)
    noeud = lambda classe, y, x=-800: dessin.create_material_expression(o, classe, x, y)
    c = calcule(noeud, OMBRE, unreal.CustomMaterialOutputType.CMOT_FLOAT1, 300, {"WP": noeud(unreal.MaterialExpressionWorldPosition, 0), "Im": image(noeud, images["Image"], 200), "Taille": couleur(noeud, "Taille", 400, grand)})
    blanc = noeud(unreal.MaterialExpressionConstant3Vector, 0, -400); blanc.set_editor_property("constant", unreal.LinearColor(1, 1, 1, 1))
    dessin.connect_material_property(blanc, "", unreal.MaterialProperty.MP_BASE_COLOR); dessin.connect_material_property(c, "", unreal.MaterialProperty.MP_SUBSURFACE_COLOR); dessin.recompile_material(o); actifs.save_loaded_asset(o)
    return m, o, images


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


def cree_carte(matiere, ombre, images):
    carte = DOSSIER + "/Ciel"
    if actifs.does_asset_exist(carte): niveaux.load_level(carte); [acteurs.destroy_actor(a) for a in acteurs.get_all_level_actors()]
    else: niveaux.new_level(carte)
    pose = lambda classe, x=0., y=0., z=0., **r: acteurs.spawn_actor_from_class(classe, unreal.Vector(x, y, z), unreal.Rotator(**r))
    n = pose(unreal.Nuages); n.set_editor_property("matiere", matiere); n.set_editor_property("matiere_ombre", ombre); n.set_editor_property("image", images["Image"]); n.set_editor_property("glisse", images["Glisse"]); n.set_editor_property("bruit", images["Bruit"])
    n.set_editor_property("matiere_eclair", cree_eclair()); n.set_editor_property("fonds", importe_sons(("vent", "pluie", "grele", "tempete"), True)); n.set_editor_property("tonnerres", importe_sons([f"tonnerre{i}" for i in range(9)], False))
    regle(n.get_component_by_class(unreal.VolumetricCloudComponent), render_in_main_pass=False, material=ombre)      # il ne sert qu'aux ombres : c'est notre rendu qu'on voit
    soleil = pose(unreal.DirectionalLight, z=50000., pitch=-32., yaw=-60.).get_component_by_class(unreal.DirectionalLightComponent)
    regle(soleil, mobility=unreal.ComponentMobility.MOVABLE, intensity=10., atmosphere_sun_light=True, cast_cloud_shadows=True, cloud_shadow_extent=20.)
    pose(unreal.SkyAtmosphere); regle(pose(unreal.SkyLight, z=50000.).get_component_by_class(unreal.SkyLightComponent), mobility=unreal.ComponentMobility.MOVABLE, real_time_capture=True, cloud_ambient_occlusion=True)
    sol = pose(unreal.StaticMeshActor); sol.static_mesh_component.set_static_mesh(actifs.load_asset("/Engine/BasicShapes/Plane")); sol.static_mesh_component.set_material(0, cree_sol()); sol.set_actor_scale3d(unreal.Vector(100000, 100000, 1))
    pose(unreal.PlayerStart, x=-1800000., z=150000., pitch=0., yaw=0.)      # a 18 km de l'orage, 1500 m d'altitude, face a lui
    regle(unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world().get_world_settings(), default_game_mode=unreal.NuagesJeu)
    if not niveaux.save_current_level(): raise RuntimeError("carte non enregistree")


cree_carte(*cree_materiau()); unreal.log("NUAGES scene prete")
