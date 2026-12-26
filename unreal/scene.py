"""Cree dans Unreal le materiau des nuages et la carte /Game/Nuages/Ciel. Lance par installe.py, dans l'editeur."""
import unreal

DOSSIER = "/Game/Nuages"
actifs, dessin, outils = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.AssetToolsHelpers.get_asset_tools()
niveaux, acteurs = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem), unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def regle(objet, **valeurs):
    """Un reglage de confort absent de cette version ne doit pas empecher la scene d'exister."""
    for nom, valeur in valeurs.items():
        try: objet.set_editor_property(nom, valeur() if isinstance(valeur, type(lambda: 0)) else valeur)
        except Exception as e: unreal.log_warning(f"NUAGES reglage ignore : {type(objet).__name__}.{nom} ({e})")


def actif(nom, classe, fabrique=None):
    chemin = f"{DOSSIER}/{nom}"
    return actifs.load_asset(chemin) if actifs.does_asset_exist(chemin) else outils.create_asset(nom, DOSSIER, classe, fabrique)


# Le rendu est dans Nuages/Shaders/Rendu.ush ; ici on ne fait que lui donner ses textures et ses reglages. « Fond » : ce qu'il y a derriere, pour s'arreter au sol
VUE = """
FNuageVue v; v.Taille = Taille; v.Mailles = Mailles; v.Derive = Derive; v.Base = Forme.x; v.Tuiles = Forme.y; v.Epaisseur = Forme.z; v.Relief = Aspect.x; v.Opacite = Aspect.y; v.Flou = Aspect.z; v.Vapeur = 0.; v.Voile = 0.; v.Etire = Etire; v.EtireZ = EtireZ; v.Fin = 0.; v.Rond = 0.; v.Trou = 0.; v.Debut = 0.; v.Soleil = Soleil;
"""
# Vue.usf a deja dessine les nuages : on pose son image dans la direction de chaque pixel. Ce qui est devant le nuage le cache
RENDU = VUE + """
float3 d = (WP - Oeil)/100.; float l = length(d); d /= l;
if (l < NuageMilieu(v, Oeil/100., d)) return 0.;
float4 r = 0.; float z = dot(d, Avant); float2 u = float2(dot(d, Droite), -dot(d, Haut))/max(z, 1e-4)/Champ.xy;
if (z > 0. && all(abs(u) < 1.)) { u = u*.5 + .5; r = Texture2DSampleLevel(Nue, NueSampler, u, 0); r *= smoothstep(.8, .95, Fond/Prof*l/max(Texture2DSampleLevel(NueLoin, NueLoinSampler, u, 0).x*1000., 1.)); }
return r;
"""
OMBRE = VUE + "return NuageOmbre(Im, ImSampler, Im, ImSampler, Im, ImSampler, Im, ImSampler, v, WP/100.);"
VOUTE = VUE + "return NuageVoute(Im, ImSampler, Im, ImSampler, Im, ImSampler, Im, ImSampler, v, WP/100.);"
REGARD = dict(Avant=(1, 0, 0), Droite=(0, 1, 0), Haut=(0, 0, 1), Champ=(1, 1, 0))
EAU = """float eau = Mer > .5 ? 1. : smoothstep(.30, .12, Teinte.a); if (eau <= 0.) return float4(0., 0., 0., Penombre);      // hors de la mer, seules les flaques sont aussi lisses
float F; float4 c = SolReflet(Reflet, RefletSampler, normalize(WP - Oeil), Pente, pow(Teinte.a, 4.), Avant.xyz, Droite.xyz, Haut.xyz, Champ.xy, F); return float4((F + Teinte.rgb)*c.rgb*eau, lerp(Penombre, 1. - c.a, eau));"""
NUIT = "return NuitCiel(Br, BrSampler, normalize(WP - Oeil), normalize(Lune), Nuit, float4(NappeOu.xyz, NappeRayon), float4(NappeTeinte.xyz, NappeEpais));"
FORME = dict(Taille=(24000., 24000., 12000.), Mailles=(128, 128, 64), Derive=(0, 0, 0), Forme=(0, 1, 900), Aspect=(1, .15, 0), Soleil=(-.424, .734, .53))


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
    for nom in ("Nue", "NueLoin", "Reflet"): images[nom] = t = actif("T_" + nom, unreal.TextureRenderTarget2D, unreal.TextureRenderTargetFactoryNew()); regle(t, size_x=4, size_y=4, render_target_format=unreal.TextureRenderTargetFormat.RTF_RGBA16F); actifs.save_loaded_asset(t)
    m = actif("M_Rendu", unreal.Material, unreal.MaterialFactoryNew()); dessin.delete_all_material_expressions(m)
    for k, v in dict(blend_mode=unreal.BlendMode.BLEND_ALPHA_COMPOSITE, shading_model=unreal.MaterialShadingModel.MSM_UNLIT, two_sided=True, disable_depth_test=True).items(): m.set_editor_property(k, v)
    regle(m, use_translucency_vertex_fog=False)                    # l'air entre nous et le nuage est compte dans Rendu.ush
    noeud = lambda classe, y, x=-800: dessin.create_material_expression(m, classe, x, y)
    e = {"WP": noeud(unreal.MaterialExpressionWorldPosition, 0), "Oeil": noeud(unreal.MaterialExpressionCameraPositionWS, 80), "Fond": noeud(unreal.MaterialExpressionSceneDepth, 160), "Prof": noeud(unreal.MaterialExpressionPixelDepth, 240),
         "Nue": image(noeud, images["Nue"], 720), "NueLoin": image(noeud, images["NueLoin"], 800), "Etire": nombre(noeud, "Etire", 910, 0.), "EtireZ": nombre(noeud, "EtireZ", 915, 0.)}
    for i, (nom, v) in enumerate({**FORME, **REGARD}.items()): e[nom] = couleur(noeud, nom, 960 + 200 * i, v)
    c = calcule(noeud, RENDU, unreal.CustomMaterialOutputType.CMOT_FLOAT4, 300, e, ["/Plugin/Nuages/Rendu.ush"])
    for canaux, propriete, y in (("rgb", unreal.MaterialProperty.MP_EMISSIVE_COLOR, 250), ("a", unreal.MaterialProperty.MP_OPACITY, 400)):
        x = noeud(unreal.MaterialExpressionComponentMask, y, -200); [x.set_editor_property(k, k in canaux) for k in "rgba"]
        if not (dessin.connect_material_expressions(c, "", x, "") and dessin.connect_material_property(x, "", propriete)): raise RuntimeError("sortie du rendu non branchee")
    dessin.recompile_material(m); actifs.save_loaded_asset(m)

    actifs.delete_asset(DOSSIER + "/M_Ombre") if actifs.does_asset_exist(DOSSIER + "/M_Ombre") else None      # l'ancienne servait aux nuages d'Unreal
    o = actif("M_OmbreNuages", unreal.Material, unreal.MaterialFactoryNew()); dessin.delete_all_material_expressions(o); o.set_editor_property("material_domain", unreal.MaterialDomain.MD_LIGHT_FUNCTION)      # ce que les nuages laissent passer du soleil
    noeud = lambda classe, y, x=-800: dessin.create_material_expression(o, classe, x, y)
    c = calcule(noeud, OMBRE, unreal.CustomMaterialOutputType.CMOT_FLOAT1, 300, {"WP": noeud(unreal.MaterialExpressionWorldPosition, 0), "Im": image(noeud, images["Image"], 200), "Etire": nombre(noeud, "Etire", 300, 0.), "EtireZ": nombre(noeud, "EtireZ", 350, 0.), **{nom: couleur(noeud, nom, 400 + 200 * i, v) for i, (nom, v) in enumerate(FORME.items())}}, ["/Plugin/Nuages/Rendu.ush"])
    if not dessin.connect_material_property(c, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR): raise RuntimeError("ombre non branchee")
    dessin.recompile_material(o); actifs.save_loaded_asset(o)

    s = actif("M_Nuit", unreal.Material, unreal.MaterialFactoryNew()); dessin.delete_all_material_expressions(s)      # etoiles, Voie lactee, lune
    for k, v in dict(blend_mode=unreal.BlendMode.BLEND_ADDITIVE, shading_model=unreal.MaterialShadingModel.MSM_UNLIT, two_sided=True).items(): s.set_editor_property(k, v)
    regle(s, use_translucency_vertex_fog=False); noeud = lambda classe, y, x=-800: dessin.create_material_expression(s, classe, x, y)
    c = calcule(noeud, NUIT, unreal.CustomMaterialOutputType.CMOT_FLOAT3, 300, {"WP": noeud(unreal.MaterialExpressionWorldPosition, 0), "Oeil": noeud(unreal.MaterialExpressionCameraPositionWS, 80), "Br": image(noeud, images["Bruit"], 200), "Lune": couleur(noeud, "Lune", 400, (0, 0, 1)), "Nuit": nombre(noeud, "Nuit", 600, 0.), "NappeOu": couleur(noeud, "NappeOu", 680), "NappeRayon": nombre(noeud, "NappeRayon", 860, 0.), "NappeTeinte": couleur(noeud, "NappeTeinte", 940), "NappeEpais": nombre(noeud, "NappeEpais", 1120, 0.)}, ["/Plugin/Nuages/Ciel.ush"])
    if not dessin.connect_material_property(c, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR): raise RuntimeError("ciel de nuit non branche")
    dessin.recompile_material(s); actifs.save_loaded_asset(s)
    return m, o, s, images


def cree_eclair():
    m = actif("M_Eclair", unreal.Material, unreal.MaterialFactoryNew()); dessin.delete_all_material_expressions(m); m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT); regle(m, used_with_instanced_static_meshes=True)
    noeud = lambda classe, y, x=-800: dessin.create_material_expression(m, classe, x, y)
    c = calcule(noeud, "return Couleur.rgb*lerp(1., NuitAzote(WP.z/100.), Azote);", unreal.CustomMaterialOutputType.CMOT_FLOAT3, 0, {"WP": noeud(unreal.MaterialExpressionWorldPosition, 0), "Couleur": couleur(noeud, "Couleur", 150), "Azote": nombre(noeud, "Azote", 350, 0.)}, ["/Plugin/Nuages/Ciel.ush"])
    if not dessin.connect_material_property(c, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR): raise RuntimeError("couleur des eclairs non branchee")
    dessin.recompile_material(m); actifs.save_loaded_asset(m); return m


def cree_sol(images):
    m = actif("M_Sol", unreal.Material, unreal.MaterialFactoryNew()); dessin.delete_all_material_expressions(m); noeud = lambda classe, y, x=-800: dessin.create_material_expression(m, classe, x, y)
    code = "float d = length(WP - Oeil)/100., pixel = d*.0011/max(abs(WP.z - Oeil.z)/100./max(d, 1.), Mer > .5 ? .04 : .15); float4 saison = float4(Neige, Automne, Hiver, Mouille*exp(-d/4000.)); "
    entrees = {"WP": noeud(unreal.MaterialExpressionWorldPosition, 0), "Oeil": noeud(unreal.MaterialExpressionCameraPositionWS, 80), "Br": image(noeud, images["Bruit"], 160), "Mer": nombre(noeud, "Mer", 320, 0.), "Temps": nombre(noeud, "Temps", 400, 0.), "Neige": nombre(noeud, "Neige", 480, 9999.), "Automne": nombre(noeud, "Automne", 560, 0.), "Hiver": nombre(noeud, "Hiver", 640, 0.), "Mouille": nombre(noeud, "Mouille", 720, 0.), "Houle": nombre(noeud, "Houle", 800, 7.), "Pas": couleur(noeud, "Pas", 850)}
    c = calcule(noeud, code + "return SolCouleur(Br, BrSampler, WP.xy/100. - Pas.xy, pixel, Mer, Temps, saison, Houle);", unreal.CustomMaterialOutputType.CMOT_FLOAT4, 200, entrees, ["/Plugin/Nuages/Sol.ush"])
    o = calcule(noeud, VOUTE, unreal.CustomMaterialOutputType.CMOT_FLOAT1, 900, {"WP": entrees["WP"], "Im": image(noeud, images["Image"], 900), "Etire": nombre(noeud, "Etire", 1000, 0.), "EtireZ": nombre(noeud, "EtireZ", 1050, 0.), **{nom: couleur(noeud, nom, 1100 + 200 * i, v) for i, (nom, v) in enumerate(FORME.items())}}, ["/Plugin/Nuages/Rendu.ush"])
    regle(m, tangent_space_normal=False)      # la pente est donnee dans les axes du monde. Une vague ne renvoie jamais le dessous de l'horizon, qui est noir : la suivante la cache
    n = calcule(noeud, code + "float3 n = normalize(float3(-SolPente(Br, BrSampler, WP.xy/100. - Pas.xy, pixel, Mer, Temps, saison, Houle), 1.)), v = normalize(Oeil - WP), r = reflect(-v, n); if (Mer > .5 && v.z > 0. && r.z < .03) { r.z = .03; n = normalize(normalize(r) + v); } return n;", unreal.CustomMaterialOutputType.CMOT_FLOAT3, 500, entrees, ["/Plugin/Nuages/Sol.ush"])
    f0 = noeud(unreal.MaterialExpressionLinearInterpolate, 420, -200); f0.set_editor_property("const_a", .5); f0.set_editor_property("const_b", .255)      # l'eau reflete deux fois moins de face que la terre
    if not (dessin.connect_material_property(n, "", unreal.MaterialProperty.MP_NORMAL) and dessin.connect_material_expressions(entrees["Mer"], "", f0, "Alpha") and dessin.connect_material_property(f0, "", unreal.MaterialProperty.MP_SPECULAR)): raise RuntimeError("relief du sol non branche")
    for canaux, propriete, y in (("rgb", unreal.MaterialProperty.MP_BASE_COLOR, 150), ("a", unreal.MaterialProperty.MP_ROUGHNESS, 300)):
        x = noeud(unreal.MaterialExpressionComponentMask, y, -200); [x.set_editor_property(k, k in canaux) for k in "rgba"]
        if not (dessin.connect_material_expressions(c, "", x, "") and dessin.connect_material_property(x, "", propriete)): raise RuntimeError("sol non branche")
    # L'eau : le ciel et le soleil viennent d'Unreal, les nuages de notre reflet. Ils cachent la part de ciel qu'Unreal croit voir (occlusion), et un peu de leur lumiere ressort de l'eau
    e = calcule(noeud, EAU, unreal.CustomMaterialOutputType.CMOT_FLOAT4, 1600, {"WP": entrees["WP"], "Oeil": entrees["Oeil"], "Mer": entrees["Mer"], "Teinte": c, "Pente": n, "Penombre": o, "Reflet": image(noeud, images["Reflet"], 1600), **{nom: couleur(noeud, nom, 1700 + 200 * i, v) for i, (nom, v) in enumerate(REGARD.items())}}, ["/Plugin/Nuages/Sol.ush"])
    for canaux, propriete, y in (("rgb", unreal.MaterialProperty.MP_EMISSIVE_COLOR, 1500), ("a", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION, 1650)):
        x = noeud(unreal.MaterialExpressionComponentMask, y, -200); [x.set_editor_property(k, k in canaux) for k in "rgba"]
        if not (dessin.connect_material_expressions(e, "", x, "") and dessin.connect_material_property(x, "", propriete)): raise RuntimeError("reflet de l'eau non branche")
    dessin.recompile_material(m); actifs.save_loaded_asset(m); return m


def cree_carte(matiere, ombre, nuit, images):
    carte = DOSSIER + "/Ciel"
    if actifs.does_asset_exist(carte): niveaux.load_level(carte); [acteurs.destroy_actor(a) for a in acteurs.get_all_level_actors()]
    else: niveaux.new_level(carte)
    pose = lambda classe, x=0., y=0., z=0., **r: acteurs.spawn_actor_from_class(classe, unreal.Vector(x, y, z), unreal.Rotator(**r))
    n = pose(unreal.Nuages); n.set_editor_property("matiere", matiere); n.set_editor_property("matiere_ombre", ombre); n.set_editor_property("matiere_nuit", nuit); [n.set_editor_property(k, actifs.load_asset(f"/Engine/BasicShapes/{m}")) for k, m in (("cube", "Cube"), ("cylindre", "Cylinder"), ("sphere", "Sphere"))]; n.set_editor_property("image", images["Image"]); n.set_editor_property("glisse", images["Glisse"]); n.set_editor_property("bruit", images["Bruit"]); n.set_editor_property("nue", images["Nue"]); n.set_editor_property("nue_loin", images["NueLoin"]); n.set_editor_property("reflet", images["Reflet"])
    n.set_editor_property("matiere_eclair", cree_eclair())
    # Le ciel : l'air, l'ozone et la brume de la Terre, calcules par Unreal ; aucun nuage d'Unreal. Le menu tourne le soleil et la lune
    for nom, eclat, teinte, rang in (("Soleil", 10., (255, 255, 255), 0), ("Lune", .06, (205, 218, 255), 1)):
        a = pose(unreal.DirectionalLight, z=50000., pitch=-32., yaw=-60.); regle(a, tags=[nom]); a.set_actor_label(nom)
        regle(a.get_component_by_class(unreal.DirectionalLightComponent), mobility=unreal.ComponentMobility.MOVABLE, cast_shadows=False, intensity=eclat, light_color=unreal.Color(teinte[2], teinte[1], teinte[0], 255), atmosphere_sun_light=True, atmosphere_sun_light_index=rang, light_function_fade_distance=2e7, disabled_brightness=1., **({"atmosphere_sun_disk_color_scale": unreal.LinearColor(0, 0, 0, 1)} if rang else {}))      # le disque de la lune est dans Ciel.ush
    pose(unreal.SkyAtmosphere); regle(pose(unreal.SkyLight, z=50000.).get_component_by_class(unreal.SkyLightComponent), mobility=unreal.ComponentMobility.MOVABLE, real_time_capture=True)
    p = pose(unreal.PostProcessVolume); regle(p, unbound=True); image_ = p.get_editor_property("settings")
    for k, v in dict(auto_exposure_min_brightness=0., auto_exposure_low_percent=60., auto_exposure_high_percent=97., auto_exposure_bias=1.6, local_exposure_highlight_contrast_scale=.8, local_exposure_shadow_contrast_scale=.85, bloom_intensity=.5, vignette_intensity=.25, dynamic_global_illumination_method=lambda: unreal.DynamicGlobalIlluminationMethod.NONE, reflection_method=lambda: unreal.ReflectionMethod.NONE).items(): regle(image_, **{"override_" + k: True, k: v})      # mesuree sur les hautes lumieres ; Nuages.cpp fixe le minimum selon le soleil. La nuit reste la nuit : l'oeil ne l'eclaircit pas jusqu'au gris. Lumen coute cher et n'eclaire ici qu'un sol nu
    regle(p, settings=image_)
    sol = pose(unreal.StaticMeshActor); sol.static_mesh_component.set_static_mesh(actifs.load_asset("/Engine/BasicShapes/Plane")); sol.static_mesh_component.set_material(0, cree_sol(images)); regle(sol, tags=["Sol"]); sol.set_actor_scale3d(unreal.Vector(100000, 100000, 1))
    pose(unreal.PlayerStart, z=150000.)      # chaque scene place ensuite la camera
    regle(unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world().get_world_settings(), default_game_mode=unreal.NuagesJeu)
    if not niveaux.save_current_level(): raise RuntimeError("carte non enregistree")


cree_carte(*cree_materiau()); unreal.log("NUAGES scene prete")
