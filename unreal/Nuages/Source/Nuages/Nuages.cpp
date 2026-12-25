#include "Nuages.h"
#include "Son.h"

#include "Async/Async.h"
#include "Async/ParallelFor.h"
#include "Components/AudioComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/LightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/LocalPlayer.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/TextureRenderTargetVolume.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/FloatingPawnMovement.h"
#include "GameFramework/Pawn.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "GlobalShader.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "Interfaces/IPluginManager.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "Modules/ModuleManager.h"
#include "RHIGPUReadback.h"
#include "RHIStaticStates.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "RendererInterface.h"
#include "RenderingThread.h"
#include "SceneView.h"
#include "ShaderCore.h"
#include "ShaderParameterStruct.h"
#include "Sound/SoundWaveProcedural.h"
#include "TextureResource.h"
#include "Widgets/SWidget.h"

DEFINE_LOG_CATEGORY_STATIC(LogNuages, Log, All);

class FNuagesModule : public IModuleInterface
{
	virtual void StartupModule() override
	{
		AddShaderSourceDirectoryMapping(TEXT("/Plugin/Nuages"), FPaths::Combine(IPluginManager::Get().FindPlugin(TEXT("Nuages"))->GetBaseDir(), TEXT("Shaders")));
	}
};
IMPLEMENT_MODULE(FNuagesModule, Nuages)

// Meme ordre que dans Nuage.usf ; traduit.py --test le verifie
enum class ENoyau : int32 { CONDENSE, ETAPE, DIVERGE, LISSE, DESCEND, MONTE, CORRIGE, ZERO, PLUIE, VITESSE, ECHANGES, FREINE, TOURNE, RENOUVELLE, DECALE, GLISSE, MOYENNE, AJOUTE, ZONES, MODELE, SAISON, FOND, MONTRE, BRUIT, SONDE, COUVRE, SUIT, DEPLACE, MELANGE, AXE, FIN, RECOLLE, PEAU, MESURE, RAFFINE, NOMBRE };

class FNuageCS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FNuageCS);
	SHADER_USE_PARAMETER_STRUCT(FNuageCS, FGlobalShader);

	class FNoyau : SHADER_PERMUTATION_INT("NOYAU", static_cast<int32>(ENoyau::NOMBRE));
	class FMer : SHADER_PERMUTATION_BOOL("MER");
	using FPermutationDomain = TShaderPermutationDomain<FNoyau, FMer>;

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float>, b_s)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float>, b_avant)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float>, b_sortie)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float>, b_eau)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float>, b_prof)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float>, b_phi)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float>, b_rhs)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float>, b_niv)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float>, b_surf)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float>, b_compte)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<uint>, b_vmax)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D<float4>, image)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D<float4>, ima)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D<float4>, imb)
		SHADER_PARAMETER(int32, p_n)
		SHADER_PARAMETER(int32, p_nz)
		SHADER_PARAMETER(int32, p_couleur)
		SHADER_PARAMETER(int32, p_m)
		SHADER_PARAMETER(int32, p_mz)
		SHADER_PARAMETER(int32, p_o_ici)
		SHADER_PARAMETER(int32, p_o_bas)
		SHADER_PARAMETER(int32, p_o_prof)
		SHADER_PARAMETER(int32, p_o_sol)
		SHADER_PARAMETER(int32, p_gros_m)
		SHADER_PARAMETER(int32, p_gros_mz)
		SHADER_PARAMETER(int32, p_quatre)
		SHADER_PARAMETER(int32, p_combien)
		SHADER_PARAMETER(float, p_dx)
		SHADER_PARAMETER(float, p_dt)
		SHADER_PARAMETER(float, p_a0)
		SHADER_PARAMETER(float, p_t00)
		SHADER_PARAMETER(float, p_eponge)
		SHADER_PARAMETER(float, p_h_)
		SHADER_PARAMETER(float, p_echelle)
		SHADER_PARAMETER(float, p_force)
		SHADER_PARAMETER(float, p_seuil)
		SHADER_PARAMETER(float, p_diffus)
		SHADER_PARAMETER(float, p_Tmer)
		SHADER_PARAMETER(float, p_corio)
		SHADER_PARAMETER(float, p_h_max)
		SHADER_PARAMETER(FVector2f, p_vue)
		SHADER_PARAMETER(FVector2f, p_repere)
		SHADER_PARAMETER(FVector2f, p_saute)
		SHADER_PARAMETER(FIntPoint, p_pas)
		SHADER_PARAMETER(FIntVector, p_sonde)
		SHADER_PARAMETER(FVector3f, p_soleil)
		SHADER_PARAMETER(float, p_etire)
		SHADER_PARAMETER(float, p_etire_z)
		SHADER_PARAMETER(float, p_creux)
		SHADER_PARAMETER(float, p_frein)
		SHADER_PARAMETER(float, p_rappel)
		SHADER_PARAMETER(float, p_chauffe)
		SHADER_PARAMETER(FVector2f, p_rayon)
		SHADER_PARAMETER(float, p_suivi)
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
	{
		const FPermutationDomain Choix(Parameters.PermutationId);
		const ENoyau Noyau = static_cast<ENoyau>(Choix.Get<FNoyau>());
		return IsFeatureLevelSupported(Parameters.Platform, ERHIFeatureLevel::SM5) && (!Choix.Get<FMer>() || Noyau == ENoyau::ECHANGES || Noyau == ENoyau::FREINE);
	}
};
IMPLEMENT_GLOBAL_SHADER(FNuageCS, "/Plugin/Nuages/Nuage.usf", "Calcule", SF_Compute);

/** Vue.usf : passe 0, un pixel sur quatre ; passe 1, l'image complete. */
class FNuageVueCS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FNuageVueCS);
	SHADER_USE_PARAMETER_STRUCT(FNuageVueCS, FGlobalShader);

	class FPasse : SHADER_PERMUTATION_INT("PASSE", 2);
	using FPermutationDomain = TShaderPermutationDomain<FPasse>;

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Im)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Gl)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Br)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Fi)
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float>, Relief)
		SHADER_PARAMETER(int32, ReliefN)
		SHADER_PARAMETER(float, ReliefMax)
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float>, Marques)
		SHADER_PARAMETER(int32, MarquesN)
		SHADER_PARAMETER(int32, Cache)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float4>, Neuf)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float4>, NeufLoin)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float4>, Vieux)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, Sortie)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, SortieLoin)
		SHADER_PARAMETER_SAMPLER(SamplerState, Lisse)
		SHADER_PARAMETER(FVector3f, Oeil)
		SHADER_PARAMETER(FVector3f, Avant)
		SHADER_PARAMETER(FVector3f, Droite)
		SHADER_PARAMETER(FVector3f, Haut)
		SHADER_PARAMETER(FVector2f, Champ)
		SHADER_PARAMETER(FIntPoint, Ecran)
		SHADER_PARAMETER(FIntPoint, Decal)
		SHADER_PARAMETER(FVector3f, VieilOeil)
		SHADER_PARAMETER(FVector3f, VieilAvant)
		SHADER_PARAMETER(FVector3f, VieilDroite)
		SHADER_PARAMETER(FVector3f, VieilHaut)
		SHADER_PARAMETER(FVector2f, VieuxChamp)
		SHADER_PARAMETER(int32, Reprend)
		SHADER_PARAMETER(FVector3f, Taille)
		SHADER_PARAMETER(FVector3f, Mailles)
		SHADER_PARAMETER(FVector3f, Derive)
		SHADER_PARAMETER(FVector3f, Forme)
		SHADER_PARAMETER(FVector3f, Aspect)
		SHADER_PARAMETER(FVector3f, Soleil)
		SHADER_PARAMETER(FVector3f, CoulSoleil)
		SHADER_PARAMETER(FVector3f, CoulHaut)
		SHADER_PARAMETER(FVector3f, CoulCiel)
		SHADER_PARAMETER(FVector3f, EclairLieu)
		SHADER_PARAMETER(FVector3f, EclairBout)
		SHADER_PARAMETER(FVector3f, EclairCouleur)
		SHADER_PARAMETER(float, Relais)
		SHADER_PARAMETER(float, Bourgeons)
		SHADER_PARAMETER(float, Vapeur)
		SHADER_PARAMETER(float, Etire)
		SHADER_PARAMETER(float, EtireZ)
		SHADER_PARAMETER(float, Fin)
		SHADER_PARAMETER(float, Temps)
		SHADER_PARAMETER(FVector4f, Saison)
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters) { return IsFeatureLevelSupported(Parameters.Platform, ERHIFeatureLevel::SM5); }
};
IMPLEMENT_GLOBAL_SHADER(FNuageVueCS, "/Plugin/Nuages/Vue.usf", "Dessine", SF_Compute);

/** Pluie.usf : passe 0, les traits des gouttes, des flocons et des grelons ; passe 1, leur pose sur l'image. */
class FNuagePluieCS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FNuagePluieCS);
	SHADER_USE_PARAMETER_STRUCT(FNuagePluieCS, FGlobalShader);

	class FPasse : SHADER_PERMUTATION_INT("PASSE", 2);
	using FPermutationDomain = TShaderPermutationDomain<FPasse>;

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Im)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Gl)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Br)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Fi)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float4>, Plein)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float4>, PleinLoin)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, Sortie)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<uint>, Traits)
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float>, Relief)
		SHADER_PARAMETER_SAMPLER(SamplerState, Lisse)
		SHADER_PARAMETER(int32, ReliefN)
		SHADER_PARAMETER(FVector3f, Oeil)
		SHADER_PARAMETER(FVector3f, Avant)
		SHADER_PARAMETER(FVector3f, Droite)
		SHADER_PARAMETER(FVector3f, Haut)
		SHADER_PARAMETER(FVector2f, Champ)
		SHADER_PARAMETER(FIntPoint, Ecran)
		SHADER_PARAMETER(FVector3f, Taille)
		SHADER_PARAMETER(FVector3f, Mailles)
		SHADER_PARAMETER(FVector3f, Derive)
		SHADER_PARAMETER(FVector3f, Forme)
		SHADER_PARAMETER(float, Etire)
		SHADER_PARAMETER(float, EtireZ)
		SHADER_PARAMETER(float, Fin)
		SHADER_PARAMETER(float, Temps)
		SHADER_PARAMETER(FVector3f, Soleil)
		SHADER_PARAMETER(FVector3f, CoulSoleil)
		SHADER_PARAMETER(FVector3f, CoulCiel)
		SHADER_PARAMETER(FVector3f, EclairCouleur)
		SHADER_PARAMETER(FVector2f, Vent)
		SHADER_PARAMETER(FVector2f, Chemin)
		SHADER_PARAMETER(FVector3f, OeilPres)
		SHADER_PARAMETER(FVector3f, Bouge)
		SHADER_PARAMETER(float, Phase)
		SHADER_PARAMETER(float, Froid)
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters) { return IsFeatureLevelSupported(Parameters.Platform, ERHIFeatureLevel::SM5); }
};
IMPLEMENT_GLOBAL_SHADER(FNuagePluieCS, "/Plugin/Nuages/Pluie.usf", "Dessine", SF_Compute);

/** Science.usf : passe 0, l'etendue des valeurs ; passe 1, les lignes de vent du volume ; passe 2, l'image. */
class FNuageScienceCS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FNuageScienceCS);
	SHADER_USE_PARAMETER_STRUCT(FNuageScienceCS, FGlobalShader);

	class FPasse : SHADER_PERMUTATION_INT("PASSE", 3);
	using FPermutationDomain = TShaderPermutationDomain<FPasse>;

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, MesA)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, MesB)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float4>, Nue)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float4>, NueLoin)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, Sortie)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<uint>, Etendue)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<uint>, Traits)
		SHADER_PARAMETER_SAMPLER(SamplerState, Lisse)
		SHADER_PARAMETER(FVector3f, Oeil)
		SHADER_PARAMETER(FVector3f, Avant)
		SHADER_PARAMETER(FVector3f, Droite)
		SHADER_PARAMETER(FVector3f, Haut)
		SHADER_PARAMETER(FVector2f, Champ)
		SHADER_PARAMETER(FIntPoint, Ecran)
		SHADER_PARAMETER(FVector3f, Taille)
		SHADER_PARAMETER(FVector3f, Mailles)
		SHADER_PARAMETER(FVector3f, Derive)
		SHADER_PARAMETER(FVector3f, Forme)
		SHADER_PARAMETER(float, Etire)
		SHADER_PARAMETER(float, EtireZ)
		SHADER_PARAMETER(float, Temps)
		SHADER_PARAMETER(int32, Grandeur)
		SHADER_PARAMETER(int32, Vecteurs)
		SHADER_PARAMETER(int32, Couches)
		SHADER_PARAMETER(int32, Coupes)
		SHADER_PARAMETER(FVector2f, Ou)
		SHADER_PARAMETER(float, Zoom)
		SHADER_PARAMETER(float, Densite)
		SHADER_PARAMETER_ARRAY(FVector4f, Teintes, [5])
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters) { return IsFeatureLevelSupported(Parameters.Platform, ERHIFeatureLevel::SM5); }
};
IMPLEMENT_GLOBAL_SHADER(FNuageScienceCS, "/Plugin/Nuages/Science.usf", "Dessine", SF_Compute);

/** Reglages d'une scene, dans l'ordre de FLOTTANTS dans exporte.py ; traduit.py --test le verifie. */
struct FNuageScene
{
	float Dx, T00, Force, Seuil, Echelle, Tmer, Corio, Vmax, Fx, Fy, Base, Tuiles, Epaisseur, Relief, Opacite, Flou, Seuil_Vue, Bourgeons, Vent, Formation, Vitesse, Cx, Cy, Cz, Cap, Site, Haut, Azimut, Eclairs, Couvert, Vapeur, Etire, Etire_Z, Creux, Frein, Suivi, Fin, Rayon_Haut, Rayon_Bas, Rappel;
};

/** Le bac a sable, prepare par le jeu pour la carte. Tableaux de N x N dans le repere du calcul (y inverse), sauf Relief, dans celui d'Unreal, pour le dessin. */
struct FNuageModele
{
	TArray<float> Zones, Haut, Sol, Relief, Marques;      // Zones : 10 valeurs chacune ; Marques : 8 ; Haut : relief en mailles ; Sol : eau, soleil de la pente, temperature en profondeur
	int32 ReliefN = 0;
	float ReliefMax = 0.f;
	FVector2f Vent = FVector2f(0.f, 0.f);
};

/** La simulation. Charge() tourne sur le fil du jeu ; ensuite tout, sauf Lis(), appartient au fil de rendu. Memes etapes que carte.py. */
struct FNuageSimu
{
	using FReglages = FNuageCS::FParameters;
	enum { ETAT, ETAT_A, ETAT_B, EAU, PROF, PHI, RHS, NIV, SURF, COMPTE, VMAX, CHEMIN, CHEMIN_B, FINE, FINE_B, POSES, RELIEF, MARQUES, NB_TAMPONS };
	struct FNiveau { int32 M, Mz, Ici, Prof, Sol; float HMax; };
	struct FOperation { ENoyau Noyau; int32 Lu, Ecrit; FIntVector Groupes; double Cout; FReglages P; };
	struct FHeures { double Avant = 0., Apres = 0.; int32 Cible = 0; bool bArret = false; FVector4f Sonde = FVector4f(0.f, 0.f, 0.f, 0.f); float Autour[8] = {}; FVector2f Cap = FVector2f(1.f, 0.f); double Charge = 0.; FVector2D Foyer = FVector2D::ZeroVector; FVector3f Mesure = FVector3f(15.f, 0.f, 0.f); FVector4f Bornes = FVector4f(0.f, 0.f, 0.f, 0.f); };      // instants des deux images ; Cible : celle d'Apres ; Sonde : vent ici, pluie, grele ; Charge : eclairs murs depuis le debut ; Foyer : ou (m) ; Mesure : temperature (C), pression (hPa) et humidite (%) a la camera ; Bornes : plus petite et plus grande valeur des coupes montrees

	int32 N = 0, Nz = 0, Mer = 0, Frotte = 0, Bords = 0, TaillePression = 0;
	bool bTerre = false;      // le sol a sa propre temperature et se faconne : le bac a sable
	float Dx = 0.f, Corio = 0.f, Vmax = 0.f;
	FNuageScene Scene;
	TArray<FNiveau> Niveaux;
	TArray<float> Etat0, Prof0, Niv0, Surf0, Bruit0;
	FTextureResource* Image = nullptr;
	FTextureResource* ImageGlisse = nullptr;
	FTextureResource* ImageBruit = nullptr;

	/** bGabarit : seulement les mailles et leurs profils, sans l'etat ; il viendra d'une autre grille, par Reprend(). */
	bool Charge(const FString& Dossier, const FString& Nom, bool bGabarit = false)
	{
		TArray<uint8> Fichier, Octets, Grain;
		if (!FFileHelper::LoadFileToArray(Fichier, *FPaths::Combine(Dossier, Nom + TEXT(".bin"))) || Fichier.Num() < 12) return false;
		int32 Entete[3]; FMemory::Memcpy(Entete, Fichier.GetData(), sizeof(Entete));
		if (Entete[0] != 0x32415541 || Entete[1] < 1 || Entete[2] != Fichier.Num() - 12) return false;
		Octets.SetNumUninitialized(Entete[1]);
		if (!FCompression::UncompressMemory(NAME_Zlib, Octets.GetData(), Entete[1], Fichier.GetData() + 12, Entete[2])) return false;
		int64 Lieu = 0; bool bBon = true;
		auto Lit = [&](void* Vers, int64 Taille) { if (Taille < 0 || Lieu + Taille > Octets.Num()) { bBon = false; return; } FMemory::Memcpy(Vers, Octets.GetData() + Lieu, Taille); Lieu += Taille; };
		int32 Tete[8] = {}, Nombre = 0; Lit(Tete, sizeof(Tete)); Lit(&Scene, sizeof(Scene)); Lit(&Nombre, sizeof(Nombre));
		if (!bBon || Tete[1] < 1 || Tete[2] < 1 || Tete[7] < 1 || Tete[7] > 16 || Nombre != 5 * Tete[7] || Scene.Dx <= 0.f) return false;
		N = Tete[1]; Nz = Tete[2]; Mer = Tete[3] == 1; bTerre = Tete[3] == 2; Frotte = Tete[4]; Bords = Tete[5]; TaillePression = Tete[6]; Niveaux.SetNumZeroed(Tete[7]);
		for (FNiveau& A : Niveaux) Lit(&A, 5 * sizeof(int32));
		Lit(&Nombre, sizeof(Nombre)); for (FNiveau& A : Niveaux) Lit(&A.HMax, sizeof(float));
		for (TArray<float>* A : { &Etat0, &Prof0, &Niv0, &Surf0 })
		{
			Nombre = 0; Lit(&Nombre, sizeof(Nombre));
			if (!bBon || Nombre < 1 || Lieu + 4ll * Nombre > Octets.Num()) return false;
			A->SetNumUninitialized(Nombre); Lit(A->GetData(), 4ll * Nombre);
		}
		const int32 T = N * N * Nz;
		if (!FFileHelper::LoadFileToArray(Grain, *FPaths::Combine(Dossier, TEXT("bruit.raw"))) || Grain.Num() != 16 * 97 * 97 * 97) return false;
		Bruit0.SetNumUninitialized(4 * 97 * 97 * 97); FMemory::Memcpy(Bruit0.GetData(), Grain.GetData(), Grain.Num());
		FMemory::Memzero(&Base, sizeof(Base)); Base.p_n = N; Base.p_nz = Nz; Base.p_o_sol = Niveaux[0].Sol; Base.p_vue = FVector2f(Scene.Seuil_Vue, Scene.Opacite / .15f); Base.p_repere = FVector2f(Scene.Fx, Scene.Fy); Base.p_etire = Scene.Etire; Base.p_etire_z = Scene.Etire_Z; Base.p_frein = Scene.Frein; Base.p_rayon = FVector2f(Scene.Rayon_Haut, Scene.Rayon_Bas); Base.p_rappel = Scene.Rappel; Base.p_suivi = Scene.Suivi;
		Dx = Base.p_dx = Scene.Dx; Base.p_t00 = Scene.T00; Base.p_force = Scene.Force; Base.p_seuil = Scene.Seuil; Base.p_echelle = Scene.Echelle; Base.p_Tmer = Scene.Tmer; Corio = Scene.Corio; Vmax = Scene.Vmax;
		return bBon && (bGabarit || Etat0.Num() == 7 * T);
	}

	// Mailles plus larges vers les bords, comme largeurs() de carte.py. Position du centre de la maille I (m), largeur (en mailles du centre), et maille ou tombe une position
	double Centre(double I) const { const double X = (I + .5) / N - .5, E = Scene.Etire; return (E > 0. ? FMath::Sinh(E * X) / E : X) * N * Dx; }
	double Large(double I) const { return Scene.Etire > 0.f ? FMath::Cosh(Scene.Etire * ((I + .5) / N - .5)) : 1.; }
	double Cote() const { return 2. * Centre(N - .5); }
	int32 Trouve(double Metres) const { const double X = Metres / (N * Dx), E = Scene.Etire, Z = FMath::Abs(X) * E; return FMath::FloorToInt32(((E > 0. ? FMath::Sign(X) * FMath::Loge(Z + FMath::Sqrt(Z * Z + 1.)) / E : X) + .5) * N); }

	// Couches plus epaisses vers le haut, comme couches() de carte.py. Hauteur du domaine (m), et couche ou tombe une altitude
	double Hauteur() const { const double E = Scene.Etire_Z; return (E > 0. ? FMath::Sinh(E) / E : 1.) * Nz * Dx; }
	int32 TrouveZ(double Metres) const { const double X = Metres / (Nz * Dx), E = Scene.Etire_Z, Z = X * E; return FMath::Max(FMath::FloorToInt32((E > 0. ? FMath::Loge(Z + FMath::Sqrt(Z * Z + 1.)) / E : X) * Nz), 0); }
	double Relais() const { return Scene.Etire_Z > 0.f ? 8. : 25.; }      // s : les bourgeons suivent l'air, puis repartent avant d'etre trop etires ; bien plus vite dans une tornade. Deux jeux decales se relaient

	/** Meme nuage, autres mailles : l'etat, l'heure et les reglages d'une simulation en cours, au moment ou celle-ci prend la suite. */
	void Reprend(TSharedPtr<FNuageSimu, ESPMode::ThreadSafe> V) { Heures = V->Lis(); Scene.Formation = V->Scene.Formation; Vieux = V; }

	/** Le bac a sable a change : pris en compte entre deux pas de temps. */
	void Faconne(TSharedPtr<FNuageModele, ESPMode::ThreadSafe> M) { Modele = M; bVisuel = true; }
	FVector2f VentDonne() const { const int32 A = Nz + 2; return FVector2f(Prof0[7 * A + Nz], Prof0[8 * A + Nz]); }

	FHeures Lis() const { FScopeLock Verrou(&Acces); return Heures; }

	/** Une image du jeu : montre l'etat calcule si son heure est venue, puis avance le suivant juste assez pour qu'il soit pret a temps. */
	void Avance(FRHICommandListImmediate& RHICmdList, double Horloge, bool bVite, FIntVector Camera, FVector3f Soleil, const FNuageRegard& R)
	{
		EcartVoulu = R.Ecart; Base.p_sonde = Camera; Base.p_soleil = Soleil; Base.p_chauffe = FMath::Clamp(R.Jour / FMath::Max(FMath::Sin(FMath::DegreesToRadians(Scene.Haut)), .15f), 0.f, 2.5f); if (bTerre) { Base.p_chauffe = 1.f; Base.p_diffus = 1000.f * FMath::Pow(R.Jour, 1.1f); }      // le soleil du menu chauffe le sol autant qu'il l'eclaire ; la nuit, plus rien
		FRDGBuilder G(RHICmdList);
		if (!Tampons[ETAT]) Prepare(G);
		if (bAttend && Lecture->IsReady())
		{
			const float* V = static_cast<const float*>(Lecture->Lock(18 * sizeof(float))); Vmax = V[0]; const FVector4f Sonde(V[1], V[2], V[3], 0.f); const FVector3f Mesure(V[5] - 200.f, V[6] - 2000.f, V[7]); float Autour[8]; for (int32 I = 0; I < 8; ++I) Autour[I] = V[8 + I]; const FVector2f Cap(V[16] - 1000.f, V[17] - 1000.f); Lecture->Unlock(); bAttend = false;
			{ FScopeLock Verrou(&Acces); Heures.Sonde = Sonde; Heures.Mesure = Mesure; Heures.Cap = Cap; for (int32 I = 0; I < 8; ++I) Heures.Autour[I] = Autour[I]; }
			if (!FMath::IsFinite(Vmax)) { UE_LOG(LogNuages, Error, TEXT("Calcul instable a %.0f s : le nuage est fige."), Heure); FScopeLock Verrou(&Acces); Heures.bArret = true; }
		}
		if (bAttendCharge && LectureCharge->IsReady()) LitCharge();
		if (bVisuel && Modele)                                             // ce qu'on voit suit la souris tout de suite ; l'air, au pas suivant
		{
			Tampons[RELIEF] = G.ConvertToExternalBuffer(Envoie(G, TEXT("NuagesRelief"), Modele->Relief)); Tampons[MARQUES] = G.ConvertToExternalBuffer(Envoie(G, TEXT("NuagesMarques"), Modele->Marques));
			NbMarques = Modele->Marques.Num() / 8; ReliefN = Modele->ReliefN; ReliefMax = Modele->ReliefMax; bVisuel = false;
		}
		if (bAttendBornes && LectureBornes->IsReady())
		{
			const float* V = static_cast<const float*>(LectureBornes->Lock(5 * sizeof(float))); const FVector4f Bornes(5000.f - V[0], V[1] - 5000.f, V[2] + V[3] - 10000.f, V[4]); LectureBornes->Unlock(); bAttendBornes = false;
			FScopeLock Verrou(&Acces); Heures.Bornes = Bornes;
		}
		if (Fait == Operations.Num() && !Heures.bArret && (bVite || Horloge >= Heures.Apres))
		{
			if (Heure > Heures.Apres)
			{
				Montre(G, 1 - Heures.Cible);
				FScopeLock Verrou(&Acces); Heures.Avant = Heures.Apres; Heures.Apres = Heure; Heures.Cible = 1 - Heures.Cible;
			}
			if (Modele) Applique(G);
			// Vmax date de quelques images : marge de 20 % sous la limite de stabilite
			NouveauPas(FMath::Min(.8f * Dx / FMath::Max(Vmax, 1e-6f), 20.f));
		}
		const double Duree = Heures.Apres - Heures.Avant, Part = bVite || Duree <= 0. ? 1. : 1.2 * (Horloge - Heures.Avant) / Duree + .05;
		// Sous 20 images par seconde, le nuage ralentit plutot que l'image : on calcule moins a chaque fois, mais au moins un quarantieme de pas
		if (bVite) Budget = CoutTotal; else Budget = FMath::Clamp((Budget > 0. ? Budget : CoutTotal) * (R.Duree > .05f ? .9 : 1.03), CoutTotal / 40., CoutTotal);
		if (!Heures.bArret) Calcule(G, FMath::Min(Part * CoutTotal, CoutFait + Budget));
		const float Entre = Heures.Apres > Heures.Avant ? FMath::Clamp((Horloge - Heures.Avant) / (Heures.Apres - Heures.Avant), 0., 1.) : 1.f;
		const FRDGTextureRef Nuage = Melange(G, Vues, Entre, FIntVector(N, N, Nz), Image), Air = Melange(G, Chemins, Entre, FIntVector(N / 2, N / 2, Nz / 2 * 2), ImageGlisse), Fine = Scene.Fin > 0.f ? Melange(G, Peaux, Entre, FIntVector(2 * N, 2 * N, 2 * Nz), nullptr) : Nuage;
		if (R.Vers && R.VersLoin && R.Ecran.X > 1 && R.Ecran.Y > 1) Peint(G, R, Nuage, Air, Fine);
		if (R.Science.Vers && R.Science.Ecran.X > 1 && R.Science.Ecran.Y > 1 && DerniereLoin) Coupe(G, R); else Mesures[0] = Mesures[1] = nullptr;
		G.Execute(); Vieux.Reset();
	}

private:
	FReglages Base;
	TSharedPtr<FNuageSimu, ESPMode::ThreadSafe> Vieux;      // la grille d'avant, jusqu'a ce que Prepare() l'ait reprise
	float Ecart = 0.f, EcartVoulu = 0.f;      // degres deja ajoutes a l'air par la saison, et ceux qu'il faut
	TRefCountPtr<FRDGPooledBuffer> Tampons[NB_TAMPONS];
	TRefCountPtr<IPooledRenderTarget> Vues[2], Chemins[2], Peaux[2], Mesures[2], TextureBruit, Derniere, DerniereLoin;      // Derniere : l'image complete d'avant, vue depuis Ancien, et ses distances
	FNuageRegard Ancien;
	uint32 NumeroVue = 0;
	TUniquePtr<FRHIGPUBufferReadback> Lecture, LectureCharge, LectureBornes;
	TArray<float> ChargeAvant;
	TArray<FOperation> Operations;
	int32 Fait = 0;
	double CoutTotal = 0., CoutFait = 0., Budget = 0., Heure = 0.;
	float Pression = 0.f;
	TSharedPtr<FNuageModele, ESPMode::ThreadSafe> Modele;      // pas encore applique
	bool bVisuel = false;
	int32 NbZones = 0, NbMarques = 0, ReliefN = 0;
	float ReliefMax = 0.f;
	FVector2f Vent = FVector2f(0.f, 0.f), VentVoulu = FVector2f(0.f, 0.f);
	double HeureSuivi = 0.;
	FVector2D Orage = FVector2D::ZeroVector;
	FVector2f Saute = FVector2f(0.f, 0.f);
	bool bAttend = false, bAttendCharge = false, bAttendBornes = false;
	FHeures Heures;
	mutable FCriticalSection Acces;

	/** Avance le pas en cours jusqu'a ce cout ; au bout, le nouvel etat remplace l'ancien. */
	void Calcule(FRDGBuilder& G, double Jusque)
	{
		if (Fait == Operations.Num()) return;
		while (Fait < Operations.Num() && CoutFait < Jusque) { Passe(G, Operations[Fait]); CoutFait += Operations[Fait].Cout; ++Fait; }
		if (Fait == Operations.Num()) { Swap(Tampons[ETAT], Tampons[ETAT_A]); Swap(Tampons[CHEMIN], Tampons[CHEMIN_B]); Swap(Tampons[FINE], Tampons[FINE_B]); Heure += Base.p_dt; }
	}

	/** Prend la suite de Vieux : l'air de reference, le sol et l'air passent sur les nouvelles mailles, tout le reste se recopie. */
	void Herite(FRDGBuilder& G)
	{
		FNuageSimu& V = *Vieux; if (!V.Tampons[ETAT]) V.Prepare(G);
		V.Calcule(G, 1e300);
		for (int32 I : { POSES, RELIEF, MARQUES }) Tampons[I] = V.Tampons[I];
		NbZones = V.NbZones; NbMarques = V.NbMarques; ReliefN = V.ReliefN; ReliefMax = V.ReliefMax; Vent = V.Vent; VentVoulu = V.VentVoulu; Vmax = V.Vmax; Heure = V.Heure; HeureSuivi = V.HeureSuivi; Orage = V.Orage; Saute = V.Saute; Ecart = V.Ecart; Base.p_repere = V.Base.p_repere; Base.p_Tmer = V.Base.p_Tmer;
		{ FScopeLock Verrou(&Acces); const double Charge_ = V.Lis().Charge; Heures.Charge = Charge_; Heures.Avant = V.Heures.Apres; Heures.Apres = Heure; Heures.Cible = 0; }
		for (int32 Quoi = 2; Quoi >= 0; --Quoi)      // 2 : l'air de reference d'abord, les deux autres s'en servent
		{
			const int32 Lequel = Quoi == 2 ? PROF : Quoi == 1 ? SURF : ETAT; auto Ouvre = [&G](const TRefCountPtr<FRDGPooledBuffer>& B) { return G.CreateUAV(G.RegisterExternalBuffer(B)); };
			FReglages* P = G.AllocParameters<FReglages>(); *P = Base; P->p_couleur = Quoi; P->p_m = V.N; P->p_mz = V.Nz; P->p_a0 = V.Dx; P->p_saute = FVector2f(Ecart, FMath::Exp(.065f * Ecart));
			P->b_s = Ouvre(Tampons[Lequel]); P->b_prof = Quoi == 2 ? P->b_s : Ouvre(Tampons[PROF]); P->b_phi = Ouvre(V.Tampons[PROF]); P->b_avant = Quoi == 2 ? P->b_phi : Ouvre(V.Tampons[Lequel]);
			Lance(G, ENoyau::RAFFINE, P, FIntVector(FMath::DivideAndRoundUp(N, 8), FMath::DivideAndRoundUp(N, 8), FMath::DivideAndRoundUp(Nz, 4)));
		}
	}

	/** Chocs entre gresil et cristaux, colonne par colonne : combien d'eclairs sont murs, et d'ou part le prochain. */
	void LitCharge()
	{
		const float* Q = static_cast<const float*>(LectureCharge->Lock(NbComptes() * sizeof(float))) + N * N;
		if (Bords && Scene.Suivi > 0.f) Suit(Q - N * N);
		double Somme = 0.; TArray<float> Neuf; Neuf.SetNumZeroed(N * N);
		for (int32 I = 0; I < N * N; ++I) { Neuf[I] = FMath::Max(Q[I] - ChargeAvant[I], 0.f) * Large(I % N) * Large(I / N); ChargeAvant[I] = Q[I]; Somme += Neuf[I]; }
		LectureCharge->Unlock(); bAttendCharge = false;
		if (Somme <= 0.) return;
		double Tirage = FMath::FRand() * Somme; int32 I = 0; while (I < N * N - 1 && (Tirage -= Neuf[I]) > 0.) ++I;
		FScopeLock Verrou(&Acces); Heures.Charge += Somme * Dx * Dx / 3.5e4; Heures.Foyer = FVector2D(Centre(I % N), -Centre(I / N));      // CHARGE_PAR_ECLAIR de nuage.py ; y s'inverse dans Unreal
	}

	int32 NbComptes() const { return 2 * N * N; }

	/** Le domaine suit l'ascendance qui tourne le plus, pour que l'orage garde la place de grandir : suit() de nuage.py. Le changement de vitesse s'applique au pas suivant. */
	void Suit(const float* Poids)
	{
		const double Duree = Heure - HeureSuivi; if (Duree < 40.) return;
		double M = 0., X = 0., Y = 0.;
		if (Heure > .15 * Scene.Suivi || Scene.Formation <= 0.f) for (int32 I = 0; I < N * N; ++I)
		{
			const double x = Centre(I % N), y = Centre(I / N), P = FMath::Square(double(Poids[I])) * Large(I % N) * Large(I / N) * FMath::Exp(-(FMath::Square(x - Orage.X) + FMath::Square(y - Orage.Y)) / (3.1 * FMath::Square(double(Scene.Suivi))));
			M += P; X += P * x; Y += P * y;
		}
		const FVector2D Ici = M > 0. ? FVector2D(X / M, Y / M) : FVector2D::ZeroVector;
		auto Rattrape = [this, Duree](double Ou, double Avant) { return FMath::Clamp(Duree * (Ou / (40. * Scene.Suivi) + 2. * FMath::Clamp((Ou - Avant) / Duree, -15., 15.) / 400.), -.03 * Duree, .03 * Duree); };
		Saute = FVector2f(Rattrape(Ici.X, Orage.X), Rattrape(Ici.Y, Orage.Y)); Orage = Ici; HeureSuivi = Heure;
	}

	static FRDGBufferRef Envoie(FRDGBuilder& G, const TCHAR* Nom, const TArray<float>& V)
	{
		FRDGBufferRef B = G.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(float), FMath::Max(V.Num(), 4)), Nom);
		if (V.Num() >= 4) G.QueueBufferUpload(B, V.GetData(), 4ull * V.Num()); else AddClearUAVPass(G, G.CreateUAV(B), 0u);
		return B;
	}

	/** Le relief, l'eau et les zones du bac a sable, entre deux pas. */
	void Applique(FRDGBuilder& G)
	{
		const FNuageModele& M = *Modele; const int32 T = N * N;
		NbZones = M.Zones.Num() / 10; Tampons[POSES] = G.ConvertToExternalBuffer(Envoie(G, TEXT("NuagesPoses"), M.Zones)); VentVoulu = M.Vent;
		// La roche a chaque niveau de la multigrille, comme multigrille() dans carte.py : la moyenne de quatre mailles, en mailles deux fois plus grandes
		TArray<float> H = M.Haut; int32 Cote_ = N;
		for (FNiveau& A : Niveaux)
		{
			while (Cote_ > A.M) { const int32 K = Cote_ / 2; TArray<float> Gros; Gros.SetNumUninitialized(K * K); for (int32 J = 0; J < K; ++J) for (int32 I = 0; I < K; ++I) Gros[J * K + I] = .125f * (H[2 * J * Cote_ + 2 * I] + H[2 * J * Cote_ + 2 * I + 1] + H[(2 * J + 1) * Cote_ + 2 * I] + H[(2 * J + 1) * Cote_ + 2 * I + 1]); H = MoveTemp(Gros); Cote_ = K; }
			A.HMax = 0.f; for (int32 I = 0; I < A.M * A.M; ++I) { Niv0[A.Sol + I] = H[I]; A.HMax = FMath::Max(A.HMax, H[I]); }
		}
		Tampons[NIV] = G.ConvertToExternalBuffer(Envoie(G, TEXT("Nuages"), Niv0));
		FReglages* P = G.AllocParameters<FReglages>(); *P = Base; P->b_avant = G.CreateUAV(Envoie(G, TEXT("NuagesSol"), M.Sol)); P->b_surf = G.CreateUAV(G.RegisterExternalBuffer(Tampons[SURF])); P->b_niv = G.CreateUAV(G.RegisterExternalBuffer(Tampons[NIV]));
		check(M.Sol.Num() == 3 * T); Lance(G, ENoyau::MODELE, P, FIntVector(FMath::DivideAndRoundUp(N, 8), FMath::DivideAndRoundUp(N, 8), 1)); Modele.Reset();
	}

	void Prepare(FRDGBuilder& G)
	{
		auto Cree = [&](int32 Lequel, int32 Taille, const TArray<float>* Contenu)
		{
			FRDGBufferDesc Forme = FRDGBufferDesc::CreateStructuredDesc(sizeof(float), Taille); Forme.Usage |= EBufferUsageFlags::SourceCopy;
			FRDGBufferRef B = G.CreateBuffer(Forme, TEXT("Nuages"));
			if (Contenu) G.QueueBufferUpload(B, Contenu->GetData(), 4ull * Taille); else AddClearUAVPass(G, G.CreateUAV(B), 0u);
			Tampons[Lequel] = G.ConvertToExternalBuffer(B);
			return B;
		};
		const int32 T = 7 * N * N * Nz; Cree(ETAT, T, Vieux ? nullptr : &Etat0); Cree(ETAT_A, T, nullptr); Cree(ETAT_B, T, nullptr);
		Cree(PROF, Prof0.Num(), &Prof0); Cree(NIV, Niv0.Num(), &Niv0); Cree(SURF, Surf0.Num(), &Surf0);
		Cree(EAU, 2 * N * N * Nz, nullptr); Cree(PHI, TaillePression, nullptr); Cree(RHS, TaillePression, nullptr); TArray<float> Compte0; Compte0.SetNumZeroed(4 * N * N + (N / 8) * (N / 8)); for (int32 I = 4 * N * N; I < Compte0.Num(); ++I) Compte0[I] = 1e6f;      // au premier pas, on ne sait pas encore ou il pleut
		Cree(COMPTE, Compte0.Num(), &Compte0); Cree(VMAX, 18, nullptr); Cree(CHEMIN, 6 * (N / 2) * (N / 2) * (Nz / 2), nullptr); Cree(CHEMIN_B, 6 * (N / 2) * (N / 2) * (Nz / 2), nullptr); Cree(POSES, 10, nullptr); Cree(RELIEF, 4, nullptr); Cree(MARQUES, 8, nullptr); Vent = VentVoulu = VentDonne();
		Lecture = MakeUnique<FRHIGPUBufferReadback>(TEXT("NuagesVent")); LectureCharge = MakeUnique<FRHIGPUBufferReadback>(TEXT("NuagesCharge")); ChargeAvant.SetNumZeroed(N * N); LectureBornes = MakeUnique<FRHIGPUBufferReadback>(TEXT("NuagesBornes"));

		FRDGBufferRef B = G.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(float), Bruit0.Num()), TEXT("NuagesBruit"));
		G.QueueBufferUpload(B, Bruit0.GetData(), 4ull * Bruit0.Num());
		const FRDGTextureRef Bruit3D = Dessine(G, ENoyau::BRUIT, FIntVector(97), B); Copie(G, Bruit3D, ImageBruit, FIntVector(97)); TextureBruit = G.ConvertToExternalTexture(Bruit3D);
		if (Vieux) Herite(G);
		if (Scene.Fin > 0.f)                                              // la peau part de la grille
		{
			Cree(FINE, 27 * N * N * Nz, nullptr); Cree(FINE_B, 27 * N * N * Nz, nullptr);
			Operations.Reset(); Ajoute(ENoyau::CONDENSE, ETAT); Peau(ETAT, true); for (const FOperation& O : Operations) Passe(G, O);
			Swap(Tampons[FINE], Tampons[FINE_B]); Operations.Reset(); CoutTotal = 0.;
		}
		Montre(G, 0); Montre(G, 1);
		for (TArray<float>* A : { &Etat0, &Prof0, &Surf0, &Bruit0 }) A->Empty();
	}

	/** Garde l'etat qui vient d'etre calcule sous forme d'images 3D : nuage et lumiere, puis chemin de l'air. */
	void Montre(FRDGBuilder& G, int32 Laquelle)
	{
		Vues[Laquelle] = G.ConvertToExternalTexture(Dessine(G, ENoyau::MONTRE, FIntVector(N, N, Nz), G.RegisterExternalBuffer(Tampons[ETAT])));
		Chemins[Laquelle] = G.ConvertToExternalTexture(Dessine(G, ENoyau::DEPLACE, FIntVector(N / 2, N / 2, Nz / 2 * 2), G.RegisterExternalBuffer(Tampons[CHEMIN])));
		if (Scene.Fin > 0.f) Peaux[Laquelle] = G.ConvertToExternalTexture(Dessine(G, ENoyau::PEAU, FIntVector(2 * N, 2 * N, 2 * Nz), G.RegisterExternalBuffer(Tampons[FINE]), PF_R16F));      // apres MONTRE, qui vient de calculer la couverture
		if (Mesures[0]) MesureTout(G);
	}

	/** Temperature, vent, pression, humidite : ce que montre la vue scientifique. */
	void MesureTout(FRDGBuilder& G)
	{
		for (int32 I = 0; I < 2; ++I)
		{
			FRDGTextureRef T = Vierge(G, FIntVector(N + 1, N + 1, Nz)); auto Ouvre = [&](int32 Lequel) { return G.CreateUAV(G.RegisterExternalBuffer(Tampons[Lequel])); };
			FReglages* P = G.AllocParameters<FReglages>(); *P = Base; P->b_s = Ouvre(ETAT); P->b_eau = Ouvre(EAU); P->b_prof = Ouvre(PROF); P->b_phi = Ouvre(PHI); P->image = G.CreateUAV(T); P->p_couleur = I; P->p_creux = Pression > 0.f ? 1.f / Pression : 0.f;
			Lance(G, ENoyau::MESURE, P, ParQuatre(FIntVector(N + 1, N + 1, Nz))); Mesures[I] = G.ConvertToExternalTexture(T);
		}
	}

	/** La vue scientifique, dans une image que Menu.cpp pose sur l'ecran. */
	void Coupe(FRDGBuilder& G, const FNuageRegard& R)
	{
		if (!Mesures[0]) MesureTout(G);
		FRDGBufferDesc Forme = FRDGBufferDesc::CreateStructuredDesc(sizeof(uint32), 5); Forme.Usage |= EBufferUsageFlags::SourceCopy;
		FRDGBufferRef B = G.CreateBuffer(Forme, TEXT("NuagesBornes")); AddClearUAVPass(G, G.CreateUAV(B), 0u);
		FRDGTextureRef T = G.CreateTexture(FRDGTextureDesc::Create2D(R.Science.Ecran, PF_FloatRGBA, FClearValueBinding::None, TexCreate_UAV | TexCreate_ShaderResource), TEXT("NuagesScience"));
		const bool bVolume = (R.Science.Coupes & 8) != 0, bLignes = bVolume && R.Science.Vecteurs > 0;
		FRDGBufferRef Traits = G.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(uint32), bLignes ? R.Science.Ecran.X * R.Science.Ecran.Y : 4), TEXT("NuagesTraits")); AddClearUAVPass(G, G.CreateUAV(Traits), 0xffffffffu);
		for (int32 Passe_ = 0; Passe_ < 3; ++Passe_)
		{
			if (Passe_ == 1 && !bLignes) continue;
			FNuageScienceCS::FParameters* P = G.AllocParameters<FNuageScienceCS::FParameters>(); FMemory::Memzero(P, sizeof(*P)); const FNuageScience& S = R.Science;
			P->MesA = G.RegisterExternalTexture(Mesures[0]); P->MesB = G.RegisterExternalTexture(Mesures[1]); P->Etendue = G.CreateUAV(B); if (Passe_ > 0) P->Traits = G.CreateUAV(Traits); P->Lisse = TStaticSamplerState<SF_Bilinear, AM_Clamp, AM_Clamp, AM_Clamp>::GetRHI();
			if (Passe_ == 2) { P->Nue = G.RegisterExternalTexture(Derniere); P->NueLoin = G.RegisterExternalTexture(DerniereLoin); P->Sortie = G.CreateUAV(T); }
			P->Oeil = R.Oeil; P->Avant = R.Avant; P->Droite = R.Droite; P->Haut = R.Haut; P->Champ = S.Champ; P->Ecran = S.Ecran;
			P->Taille = FVector3f(Cote(), Cote(), Hauteur()); P->Mailles = FVector3f(N, N, Nz); P->Derive = R.Derive; P->Forme = FVector3f(Scene.Base, 0.f, 0.f); P->Etire = Scene.Etire; P->EtireZ = Scene.Etire_Z; P->Temps = R.Temps;
			P->Grandeur = S.Grandeur; P->Vecteurs = S.Vecteurs; P->Couches = S.Couches; P->Coupes = S.Coupes; P->Ou = FVector2f(S.Altitude, S.Position); P->Zoom = S.Zoom; P->Densite = S.Densite;
			for (int32 I = 0; I < 5; ++I) { const FLinearColor C = NuagesTeinte(I / 4.f); P->Teintes[I] = FVector4f(C.R, C.G, C.B, 1.f); }
			FNuageScienceCS::FPermutationDomain Choix; Choix.Set<FNuageScienceCS::FPasse>(Passe_); TShaderMapRef<FNuageScienceCS> Shader(GetGlobalShaderMap(GMaxRHIFeatureLevel), Choix);
			FComputeShaderUtils::AddPass(G, RDG_EVENT_NAME("NuagesScience %d", Passe_), Shader, P, Passe_ == 0 ? (bVolume ? FIntVector(8, 8, 32) : FIntVector(12, 12, 2)) : Passe_ == 1 ? FIntVector(196, 1, 1) : FIntVector(FMath::DivideAndRoundUp(S.Ecran.X, 8), FMath::DivideAndRoundUp(S.Ecran.Y, 8), 1));
		}
		if (!bAttendBornes) { AddEnqueueCopyPass(G, LectureBornes.Get(), B, 5 * sizeof(uint32)); bAttendBornes = true; }
		Copie(G, T, R.Science.Vers, FIntVector(R.Science.Ecran.X, R.Science.Ecran.Y, 1));
	}

	static FIntVector ParQuatre(FIntVector Taille) { return FIntVector(FMath::DivideAndRoundUp(Taille.X, 4), FMath::DivideAndRoundUp(Taille.Y, 4), FMath::DivideAndRoundUp(Taille.Z, 4)); }
	static FRDGTextureRef Vierge(FRDGBuilder& G, FIntVector Taille, EPixelFormat Format = PF_FloatRGBA) { return G.CreateTexture(FRDGTextureDesc::Create3D(Taille, Format, FClearValueBinding::None, TexCreate_UAV | TexCreate_ShaderResource), TEXT("NuagesImage")); }

	FRDGTextureRef Dessine(FRDGBuilder& G, ENoyau Noyau, FIntVector Taille, FRDGBufferRef Lu, EPixelFormat Format = PF_FloatRGBA)
	{
		FRDGTextureRef T = Vierge(G, Taille, Format);
		FReglages* P = G.AllocParameters<FReglages>(); *P = Base; P->b_s = G.CreateUAV(Lu);
		P->b_eau = G.CreateUAV(G.RegisterExternalBuffer(Tampons[EAU])); P->b_prof = G.CreateUAV(G.RegisterExternalBuffer(Tampons[PROF])); P->b_rhs = G.CreateUAV(G.RegisterExternalBuffer(Tampons[RHS]));
		if (Noyau == ENoyau::MONTRE) { FReglages* Avant = G.AllocParameters<FReglages>(); *Avant = *P; Lance(G, ENoyau::COUVRE, Avant, ParQuatre(Taille)); }
		if (Noyau == ENoyau::DEPLACE) P->b_avant = G.CreateUAV(G.RegisterExternalBuffer(Tampons[ETAT]));
		P->image = G.CreateUAV(T); Lance(G, Noyau, P, ParQuatre(Taille));
		return T;
	}

	// Par une texture intermediaire : celles que lit le materiau n'ont alors besoin d'aucune option particuliere
	static void Copie(FRDGBuilder& G, FRDGTextureRef De, FTextureResource* Vers, FIntVector Taille)
	{
		FRHICopyTextureInfo Info; Info.Size = Taille;
		AddCopyTexturePass(G, De, RegisterExternalTexture(G, Vers->TextureRHI, TEXT("NuagesVue")), Info);
	}

	FRDGTextureRef Melange(FRDGBuilder& G, const TRefCountPtr<IPooledRenderTarget>* Paire, float Entre, FIntVector Taille, FTextureResource* Vers)
	{
		const FIntVector Bord(Taille.X + 1, Taille.Y + 1, Taille.Z);      // la premiere maille est recopiee au bout : le domaine se repete sans couture
		FRDGTextureRef T = Vierge(G, Bord, Vers ? PF_FloatRGBA : PF_R16F);
		FReglages* P = G.AllocParameters<FReglages>(); *P = Base; P->p_m = Taille.X; P->p_h_ = Entre; P->ima = G.RegisterExternalTexture(Paire[1 - Heures.Cible]); P->imb = G.RegisterExternalTexture(Paire[Heures.Cible]); P->image = G.CreateUAV(T);
		Lance(G, ENoyau::MELANGE, P, ParQuatre(Bord)); if (Vers) Copie(G, T, Vers, Bord); return T;
	}

	/** Les nuages vus par la camera : un pixel sur quatre est neuf, les autres viennent de l'image d'avant. */
	void Peint(FRDGBuilder& G, const FNuageRegard& R, FRDGTextureRef Nuage, FRDGTextureRef Air, FRDGTextureRef Fine)
	{
		auto Toile = [&G](FIntPoint T) { return G.CreateTexture(FRDGTextureDesc::Create2D(T, PF_FloatRGBA, FClearValueBinding::None, TexCreate_UAV | TexCreate_ShaderResource), TEXT("NuagesVue")); };
		static const FIntPoint Ordre[4] = { FIntPoint(0, 0), FIntPoint(1, 1), FIntPoint(1, 0), FIntPoint(0, 1) };
		const FIntPoint Demi(R.Ecran.X / 2, R.Ecran.Y / 2);
		const FRDGTextureRef Neuf = Toile(Demi), NeufLoin = Toile(Demi), Plein = Toile(R.Ecran), PleinLoin = Toile(R.Ecran);
		const bool bReprend = Derniere && Ancien.Ecran == R.Ecran;
		for (int32 Passe_ = 0; Passe_ < 2; ++Passe_)
		{
			FNuageVueCS::FParameters* P = G.AllocParameters<FNuageVueCS::FParameters>(); FMemory::Memzero(P, sizeof(*P));
			P->Lisse = TStaticSamplerState<SF_Bilinear, AM_Clamp, AM_Clamp, AM_Clamp>::GetRHI(); P->Ecran = R.Ecran; P->Decal = Ordre[NumeroVue % 4];
			P->Oeil = R.Oeil; P->Avant = R.Avant; P->Droite = R.Droite; P->Haut = R.Haut; P->Champ = R.Champ;
			if (Passe_ == 0)
			{
				P->Im = Nuage; P->Gl = Air; P->Br = G.RegisterExternalTexture(TextureBruit); P->Fi = Fine; P->Relief = G.CreateSRV(FRDGBufferSRVDesc(G.RegisterExternalBuffer(Tampons[RELIEF]))); P->ReliefN = ReliefN; P->ReliefMax = ReliefMax; P->Marques = G.CreateSRV(FRDGBufferSRVDesc(G.RegisterExternalBuffer(Tampons[MARQUES]))); P->MarquesN = R.bMarques ? NbMarques : 0; P->Cache = R.bNuage ? 0 : 1; P->Fin = Scene.Fin; P->Sortie = G.CreateUAV(Neuf); P->SortieLoin = G.CreateUAV(NeufLoin);
				P->Taille = FVector3f(Cote(), Cote(), Hauteur()); P->Mailles = FVector3f(N, N, Nz); P->Derive = R.Derive; P->Forme = FVector3f(Scene.Base, Scene.Tuiles, Scene.Epaisseur); P->Aspect = FVector3f(R.Aspect.X, R.Aspect.Y, R.Aspect.Z);
				P->Soleil = R.Soleil; P->CoulSoleil = R.CoulSoleil; P->CoulHaut = R.CoulHaut; P->CoulCiel = R.CoulCiel;
				P->EclairLieu = R.EclairLieu; P->EclairBout = R.EclairBout; P->EclairCouleur = R.EclairCouleur; P->Relais = R.Relais; P->Bourgeons = R.Bourgeons; P->Vapeur = R.Aspect.W; P->Etire = Scene.Etire; P->EtireZ = Scene.Etire_Z; P->Temps = R.Temps; P->Saison = R.Sol;
			}
			else
			{
				P->Neuf = Neuf; P->NeufLoin = NeufLoin; P->Vieux = bReprend ? G.RegisterExternalTexture(Derniere) : Neuf; P->Reprend = bReprend ? 1 : 0; P->Sortie = G.CreateUAV(Plein); P->SortieLoin = G.CreateUAV(PleinLoin);
				P->VieilOeil = Ancien.Oeil; P->VieilAvant = Ancien.Avant; P->VieilDroite = Ancien.Droite; P->VieilHaut = Ancien.Haut; P->VieuxChamp = Ancien.Champ;
			}
			FNuageVueCS::FPermutationDomain Choix; Choix.Set<FNuageVueCS::FPasse>(Passe_);
			TShaderMapRef<FNuageVueCS> Shader(GetGlobalShaderMap(GMaxRHIFeatureLevel), Choix); const FIntPoint T = Passe_ == 0 ? Demi : R.Ecran;
			FComputeShaderUtils::AddPass(G, RDG_EVENT_NAME("NuagesDessin %d", Passe_), Shader, P, FIntVector(FMath::DivideAndRoundUp(T.X, 8), FMath::DivideAndRoundUp(T.Y, 8), 1));
		}
		Derniere = G.ConvertToExternalTexture(Plein); DerniereLoin = G.ConvertToExternalTexture(PleinLoin); Ancien = R; ++NumeroVue;
		Copie(G, R.bNuage ? Pleut(G, R, Nuage, Air, Fine, Plein, PleinLoin) : Plein, R.Vers, FIntVector(R.Ecran.X, R.Ecran.Y, 1)); Copie(G, PleinLoin, R.VersLoin, FIntVector(R.Ecran.X, R.Ecran.Y, 1));
	}

	/** Les gouttes devant la camera. Elles filent trop vite pour etre reprises d'une image a l'autre : posees a la fin, a part. */
	FRDGTextureRef Pleut(FRDGBuilder& G, const FNuageRegard& R, FRDGTextureRef Nuage, FRDGTextureRef Air, FRDGTextureRef Fine, FRDGTextureRef Plein, FRDGTextureRef PleinLoin)
	{
		FRDGBufferRef Traits = G.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(uint32), 2 * R.Ecran.X * R.Ecran.Y), TEXT("NuagesGouttes")); AddClearUAVPass(G, G.CreateUAV(Traits), 0u);
		FRDGTextureRef T = G.CreateTexture(FRDGTextureDesc::Create2D(R.Ecran, PF_FloatRGBA, FClearValueBinding::None, TexCreate_UAV | TexCreate_ShaderResource), TEXT("NuagesPluie"));
		for (int32 Passe_ = 0; Passe_ < 2; ++Passe_)
		{
			FNuagePluieCS::FParameters* P = G.AllocParameters<FNuagePluieCS::FParameters>(); FMemory::Memzero(P, sizeof(*P));
			P->Im = Nuage; P->Gl = Air; P->Br = G.RegisterExternalTexture(TextureBruit); P->Fi = Fine; P->Plein = Plein; P->PleinLoin = PleinLoin; P->Traits = G.CreateUAV(Traits); P->Lisse = TStaticSamplerState<SF_Bilinear, AM_Clamp, AM_Clamp, AM_Clamp>::GetRHI();
			if (Passe_ == 0) { P->Relief = G.CreateSRV(FRDGBufferSRVDesc(G.RegisterExternalBuffer(Tampons[RELIEF]))); P->ReliefN = ReliefN; } else P->Sortie = G.CreateUAV(T);
			P->Oeil = R.Oeil; P->Avant = R.Avant; P->Droite = R.Droite; P->Haut = R.Haut; P->Champ = R.Champ; P->Ecran = R.Ecran; P->Taille = FVector3f(Cote(), Cote(), Hauteur()); P->Mailles = FVector3f(N, N, Nz); P->Derive = R.Derive; P->Forme = FVector3f(Scene.Base, Scene.Tuiles, Scene.Epaisseur); P->Etire = Scene.Etire; P->EtireZ = Scene.Etire_Z; P->Fin = Scene.Fin; P->Temps = R.Temps;
			P->Soleil = R.Soleil; P->CoulSoleil = R.CoulSoleil; P->CoulCiel = R.CoulCiel; P->EclairCouleur = R.EclairCouleur; P->Vent = R.Vent; P->Chemin = R.Chemin; P->OeilPres = R.OeilPres; P->Bouge = R.Bouge; P->Phase = R.Phase; P->Froid = R.Froid;
			FNuagePluieCS::FPermutationDomain Choix; Choix.Set<FNuagePluieCS::FPasse>(Passe_); TShaderMapRef<FNuagePluieCS> Shader(GetGlobalShaderMap(GMaxRHIFeatureLevel), Choix);
			FComputeShaderUtils::AddPass(G, RDG_EVENT_NAME("NuagesPluie %d", Passe_), Shader, P, Passe_ == 0 ? FIntVector(3072, 1, 1) : FIntVector(FMath::DivideAndRoundUp(R.Ecran.X, 8), FMath::DivideAndRoundUp(R.Ecran.Y, 8), 1));      // 196 608 gouttes
		}
		return T;
	}

	void Lance(FRDGBuilder& G, ENoyau Noyau, FReglages* P, FIntVector Groupes)
	{
		FNuageCS::FPermutationDomain Choix; Choix.Set<FNuageCS::FNoyau>(static_cast<int32>(Noyau)); Choix.Set<FNuageCS::FMer>(Mer != 0 && (Noyau == ENoyau::ECHANGES || Noyau == ENoyau::FREINE));
		TShaderMapRef<FNuageCS> Shader(GetGlobalShaderMap(GMaxRHIFeatureLevel), Choix);
		FComputeShaderUtils::AddPass(G, RDG_EVENT_NAME("Nuages %d", static_cast<int32>(Noyau)), Shader, P, Groupes);      // oublie seul les tampons dont ce noyau ne se sert pas
	}

	void Passe(FRDGBuilder& G, const FOperation& O)
	{
		auto Ouvre = [&](int32 Lequel) { return G.CreateUAV(G.RegisterExternalBuffer(Tampons[Lequel])); };
		FReglages* P = G.AllocParameters<FReglages>(); *P = O.P;
		P->b_s = Ouvre(O.Lu); P->b_avant = O.Lu == ETAT ? P->b_s : Ouvre(ETAT); P->b_sortie = Ouvre(O.Ecrit);
		P->b_eau = Ouvre(EAU); P->b_prof = Ouvre(PROF); P->b_phi = Ouvre(PHI); P->b_rhs = Ouvre(RHS); P->b_niv = Ouvre(NIV); P->b_surf = Ouvre(SURF); P->b_compte = Ouvre(COMPTE); P->b_vmax = Ouvre(VMAX);
		if (O.Noyau == ENoyau::SUIT) { P->b_avant = Ouvre(CHEMIN); P->b_sortie = Ouvre(CHEMIN_B); }
		if (O.Noyau == ENoyau::ZONES) P->b_avant = Ouvre(POSES);
		if (O.Noyau == ENoyau::FIN) { P->b_avant = Ouvre(FINE); P->b_sortie = Ouvre(FINE_B); }
		if (O.Noyau == ENoyau::RECOLLE) { P->b_avant = P->b_s; P->b_s = Ouvre(FINE_B); }
		if (O.Noyau == ENoyau::SONDE) { AddClearUAVPass(G, P->b_vmax, 0u); P->p_sonde = Base.p_sonde; }
		Lance(G, O.Noyau, P, O.Groupes);
		if (O.Noyau == ENoyau::VITESSE && !bAttend) { AddEnqueueCopyPass(G, Lecture.Get(), G.RegisterExternalBuffer(Tampons[VMAX]), 18 * sizeof(float)); bAttend = true; }
		if (O.Noyau == ENoyau::VITESSE && !bAttendCharge) { AddEnqueueCopyPass(G, LectureCharge.Get(), G.RegisterExternalBuffer(Tampons[COMPTE]), NbComptes() * sizeof(float)); bAttendCharge = true; }
	}

	// ------------ Le pas de temps, comme Carte.pas dans carte.py ------------
	FReglages& Ajoute(ENoyau Noyau, int32 Lu, int32 Ecrit = ETAT_B) { return Ajoute(Noyau, Lu, FIntVector(N, N, Nz), Ecrit); }
	FReglages& Ajoute(ENoyau Noyau, int32 Lu, FIntVector Taille, int32 Ecrit = ETAT_B)
	{
		const bool bColonne = Noyau == ENoyau::PLUIE || Noyau == ENoyau::ECHANGES || Noyau == ENoyau::FREINE || Noyau == ENoyau::RENOUVELLE;
		FOperation& O = Operations.AddDefaulted_GetRef(); O.Noyau = Noyau; O.Lu = Lu; O.Ecrit = Ecrit; O.P = Base; if (Noyau == ENoyau::CONDENSE && Scene.Creux > 0.f && Pression > 0.f) O.P.p_creux = 1.f / Pression;      // la baisse de pression du vent refroidit l'air : l'entonnoir
		if (Noyau == ENoyau::SONDE) O.P.p_creux = 1.f / FMath::Max(Pression, 1e-6f);
		O.Groupes = FIntVector(FMath::DivideAndRoundUp(Taille.X, 8), FMath::DivideAndRoundUp(Taille.Y, 8), bColonne ? 1 : FMath::DivideAndRoundUp(Taille.Z, 4));
		O.Cout = double(Taille.X) * Taille.Y * Taille.Z * (Noyau == ENoyau::ETAPE ? 10. : 1.); CoutTotal += O.Cout;      // le transport prend les deux tiers du temps
		return O.P;
	}
	static void Place(FReglages& P, const FNiveau& A) { P.p_m = A.M; P.p_mz = A.Mz; P.p_o_ici = A.Ici; P.p_o_prof = A.Prof; P.p_o_sol = A.Sol; P.p_h_max = A.HMax; }

	void Lisse(const FNiveau& A, int32 Fois, float Poids = 1.f)
	{
		for (int32 I = 0; I < 2 * Fois; ++I) { FReglages& P = Ajoute(ENoyau::LISSE, ETAT, FIntVector((A.M + 1) / 2, A.M, A.Mz)); Place(P, A); P.p_couleur = I % 2; P.p_h_ = Poids; }
	}

	void Cycle(int32 I)
	{
		const FNiveau& A = Niveaux[I];
		if (I == Niveaux.Num() - 1)
		{
			if (A.M * A.M * A.Mz > 4096) { Lisse(A, 2 * FMath::Max(A.M, A.Mz), 1.6f); return; }
			FReglages& P = Ajoute(ENoyau::FOND, ETAT, FIntVector(1)); Place(P, A); P.p_couleur = 4 * FMath::Max(A.M, A.Mz); P.p_h_ = 1.6f; return;
		}
		const FNiveau& B = Niveaux[I + 1];
		auto Entre = [&](ENoyau Noyau, const FNiveau& Sur) { FReglages& P = Ajoute(Noyau, ETAT, FIntVector(Sur.M, Sur.M, Sur.Mz)); Place(P, A); P.p_gros_m = B.M; P.p_gros_mz = B.Mz; P.p_o_bas = B.Ici; };
		Lisse(A, 2); Entre(ENoyau::DESCEND, B); Cycle(I + 1); Entre(ENoyau::MONTE, A); Lisse(A, 2);
	}

	/** La peau du nuage, deux fois plus fine que la grille : Images.peau dans apercu.py. */
	void Peau(int32 Etat, bool bNeuve)
	{
		if (Scene.Fin <= 0.f) return;
		const FIntVector Taille(2 * N, 2 * N, Nz);      // Ajoute compte par 8 mailles, ces noyaux vont par 4
		Ajoute(ENoyau::COUVRE, Etat, Taille); Ajoute(ENoyau::FIN, Etat, Taille).p_couleur = bNeuve ? 1 : 0; FReglages& P = Ajoute(ENoyau::RECOLLE, Etat, Taille); if (Scene.Creux > 0.f && Pression > 0.f) P.p_creux = 1.f / Pression;
	}

	void NouveauPas(float Dt)
	{
		Operations.Reset(); Fait = 0; CoutTotal = CoutFait = 0.; Base.p_dt = Dt;
		if (Saute.X != 0.f || Saute.Y != 0.f) { Ajoute(ENoyau::DECALE, ETAT).p_saute = Saute; Base.p_repere = FVector2f(Base.p_repere.X + Saute.X, Base.p_repere.Y + Saute.Y); Saute = FVector2f(0.f, 0.f); }
		if (VentVoulu.X != Vent.X || VentVoulu.Y != Vent.Y) { Ajoute(ENoyau::DECALE, ETAT).p_saute = FVector2f(Vent.X - VentVoulu.X, Vent.Y - VentVoulu.Y); Vent = VentVoulu; }      // un autre vent : le repere, lui, ne bouge pas
		const float Pas = FMath::Clamp(EcartVoulu - Ecart, -.2f, .2f);      // d'un coup, l'air entier se mettrait a condenser
		if (FMath::Abs(Pas) > .001f) { Ajoute(ENoyau::CONDENSE, ETAT); Ajoute(ENoyau::SAISON, ETAT).p_saute = FVector2f(Pas, FMath::Exp(.065f * Pas)); Ecart += Pas; Base.p_Tmer = Scene.Tmer + Ecart; }
		if (Mer || bTerre) { Ajoute(ENoyau::CONDENSE, ETAT); Ajoute(ENoyau::ECHANGES, ETAT); }
		if (Bords) Ajoute(ENoyau::RENOUVELLE, ETAT).p_quatre = Bords - 1;      // avant le pas : sa projection remet aussi les bords d'accord
		if (Frotte) Ajoute(ENoyau::FREINE, ETAT);
		if (NbZones > 0) Ajoute(ENoyau::ZONES, ETAT).p_combien = NbZones;
		if (Corio != 0.f) for (int32 C = 0; C < 2; ++C) { FReglages& P = Ajoute(ENoyau::TOURNE, ETAT); P.p_couleur = C; P.p_corio = Corio * Dt; }
		const struct { int32 Depart, Sortie; float A0, Part; } Etapes[3] = { { ETAT, ETAT_A, 0.f, 1.f }, { ETAT_A, ETAT_B, .75f, .25f }, { ETAT_B, ETAT_A, 1.f / 3.f, 2.f / 3.f } };
		for (const auto& E : Etapes)
		{
			Ajoute(ENoyau::CONDENSE, E.Depart);
			{ FReglages& P = Ajoute(ENoyau::ETAPE, E.Depart, E.Sortie); P.p_a0 = E.A0; P.p_eponge = E.Depart == ETAT_B ? Dt : 0.f; }
			Ajoute(ENoyau::DIVERGE, E.Sortie);
			const int32 Cycles = Pression <= 0.f || (Corio != 0.f && E.Depart == ETAT_B) ? 2 : 1;      // en repartant de la pression precedente, un cycle suffit
			{ FReglages& P = Ajoute(ENoyau::ZERO, ETAT); Place(P, Niveaux[0]); P.p_h_ = Pression > 0.f ? E.Part * Dt / Pression : 0.f; } Pression = E.Part * Dt;      // repart de la pression precedente
			for (int32 C = 0; C < Cycles; ++C) Cycle(0);
			Place(Ajoute(ENoyau::CORRIGE, E.Sortie), Niveaux[0]);
		}
		// Le nouvel etat est dans ETAT_A : Avance() echange les deux quand tout est fait
		Ajoute(ENoyau::CONDENSE, ETAT_A); Ajoute(ENoyau::PLUIE, ETAT_A);
		Ajoute(ENoyau::CONDENSE, ETAT_A); if (Bords && Scene.Suivi > 0.f) Ajoute(ENoyau::AXE, ETAT_A, FIntVector(N, N, 1)); Ajoute(ENoyau::SONDE, ETAT_A); Ajoute(ENoyau::VITESSE, ETAT_A);
		int32 Zero = 0; for (int32 J = 0; J < 2; ++J) if (FMath::FloorToInt32((Heure + J * Relais() / 2.) / Relais()) != FMath::FloorToInt32((Heure + Dt + J * Relais() / 2.) / Relais())) Zero |= 1 << J;
		Ajoute(ENoyau::SUIT, ETAT_A, FIntVector(N, N, Nz / 2)).p_couleur = Zero;
		Peau(ETAT_A, false);
	}
};

ANuagesJeu::ANuagesJeu() { DefaultPawnClass = ANuagesJoueur::StaticClass(); }

ANuagesJoueur::ANuagesJoueur()
{
	PrimaryActorTick.bCanEverTick = true;
	bAddDefaultMovementBindings = false;      // celles d'Unreal sont faites pour un clavier QWERTY
}

void ANuagesJoueur::Tick(float Duree)
{
	Super::Tick(Duree);
	const APlayerController* C = Cast<APlayerController>(GetController());
	if (!C) return;
	auto Appuie = [C](std::initializer_list<FKey> Touches) { for (const FKey& T : Touches) if (C->IsInputKeyDown(T)) return 1.f; return 0.f; };
	AddMovementInput(GetControlRotation().Vector(), Appuie({ EKeys::Z, EKeys::Up }) - Appuie({ EKeys::S, EKeys::Down }));
	AddMovementInput(FRotationMatrix(GetControlRotation()).GetScaledAxis(EAxis::Y), Appuie({ EKeys::D, EKeys::Right }) - Appuie({ EKeys::Q, EKeys::Left }));
	AddMovementInput(FVector::UpVector, Appuie({ EKeys::E, EKeys::SpaceBar }) - Appuie({ EKeys::A, EKeys::LeftControl }));
	float X = 0.f, Y = 0.f; C->GetInputMouseDelta(X, Y);
	// Menu ouvert, la souris sert au menu : on tourne la tete en gardant un bouton appuye sur le ciel
	bool bTient = false; for (TActorIterator<ANuages> Nuage(GetWorld()); Nuage; ++Nuage) bTient |= Nuage->Modele(C);      // la souris deplace un objet du bac a sable : le regard ne bouge pas
	if (!C->ShouldShowMouseCursor() || (!bTient && Appuie({ EKeys::RightMouseButton, EKeys::LeftMouseButton }) > 0.f)) { AddControllerYawInput(X); AddControllerPitchInput(-Y); }

	for (TActorIterator<ANuages> Nuage(GetWorld()); Nuage; ++Nuage)
		if (UFloatingPawnMovement* Vol = FindComponentByClass<UFloatingPawnMovement>())
		{
			const float Cran = (C->WasInputKeyJustPressed(EKeys::MouseScrollUp) ? 1.f : 0.f) - (C->WasInputKeyJustPressed(EKeys::MouseScrollDown) ? 1.f : 0.f);
			if (Cran != 0.f)
			{
				Nuage->VitesseVol = FMath::Clamp(Nuage->VitesseVol * FMath::Pow(1.3f, Cran), 5.f, 3000.f);
				if (GEngine) GEngine->AddOnScreenDebugMessage(3, 1.5f, FColor::White, FString::Printf(TEXT("Vol : %.0f m/s"), Nuage->VitesseVol));
			}
			Vol->MaxSpeed = Nuage->VitesseVol * 100.f * (Appuie({ EKeys::LeftShift, EKeys::RightShift }) > 0.f ? 6.f : 1.f);
			Vol->Acceleration = Vol->Deceleration = Vol->MaxSpeed * 2.f;
		}
	if (C->WasInputKeyJustPressed(EKeys::V)) for (TActorIterator<ANuages> Nuage(GetWorld()); Nuage; ++Nuage) Nuage->OuvreScience();
	if (C->WasInputKeyJustPressed(EKeys::Tab) || C->WasInputKeyJustPressed(EKeys::M) || C->WasInputKeyJustPressed(EKeys::Escape))
	{
		TActorIterator<ANuages> Nuage(GetWorld());
		if (Nuage) Nuage->OuvreMenu();
	}
}

ANuages::ANuages()
{
	PrimaryActorTick.bCanEverTick = true; PrimaryActorTick.TickGroup = TG_PostUpdateWork;      // apres la camera : on dessine ce qu'elle voit vraiment
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Racine"));
	Boite = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Boite"));
	Boite->SetupAttachment(RootComponent); Boite->SetCollisionEnabled(ECollisionEnabled::NoCollision); Boite->SetCastShadow(false); Boite->SetMobility(EComponentMobility::Movable);
	Voute = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Voute"));
	Voute->SetupAttachment(RootComponent); Voute->SetCollisionEnabled(ECollisionEnabled::NoCollision); Voute->SetCastShadow(false); Voute->SetMobility(EComponentMobility::Movable); Voute->SetTranslucentSortPriority(-10);
	for (int32 I = 0; I < 3; ++I)
	{
		static const TCHAR* Noms[3] = { TEXT("Canal"), TEXT("Branches"), TEXT("Rameaux") }; Canal[I] = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Noms[I]);
		Canal[I]->SetupAttachment(RootComponent); Canal[I]->SetCollisionEnabled(ECollisionEnabled::NoCollision); Canal[I]->SetCastShadow(false); Canal[I]->SetMobility(EComponentMobility::Movable);
	}
	Lueur = CreateDefaultSubobject<UPointLightComponent>(TEXT("Lueur"));
	Lueur->SetupAttachment(RootComponent); Lueur->IntensityUnits = ELightUnits::Candelas; Lueur->Intensity = 0.f; Lueur->AttenuationRadius = 3000000.f; Lueur->CastShadows = false; Lueur->SetMobility(EComponentMobility::Movable);
}

/** Les scenes : dans le plugin pour l'editeur, a cote du jeu une fois compile (installe.py --jeu les y copie). */
static FString Donnees()
{
#if WITH_EDITOR
	return FPaths::Combine(IPluginManager::Get().FindPlugin(TEXT("Nuages"))->GetBaseDir(), TEXT("Donnees"));
#else
	return FPaths::Combine(FPaths::ProjectContentDir(), TEXT("NuagesDonnees"));
#endif
}

void ANuages::RegleNettete(float Part)
{
	Nettete = FMath::Clamp(Part, .3f, 1.f);
	auto Pose = [](const TCHAR* Nom, float Valeur) { if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Nom)) V->Set(Valeur, ECVF_SetByCode); };
	Pose(TEXT("r.Editor.Viewport.OverridePIEScreenPercentage"), 0.f); Pose(TEXT("r.ScreenPercentage"), Nettete * 100.f);
}

void ANuages::Quitte() { UKismetSystemLibrary::QuitGame(this, UGameplayStatics::GetPlayerController(this, 0), EQuitPreference::Quit, false); }

// ------------ Le bac a sable ------------
/** Un par scene : celles de l'atelier qui viennent du bac a sable ont le leur. */
FString ANuages::FichierBac() const { return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("nuages_") + Depart + TEXT(".txt")); }

/** Ce que donne chaque outil : sorte, force, demi-axes, epaisseur. */
static FNuageObjet NouvelObjet(int32 Outil)
{
	static const FNuageObjet Types[8] = { { 0, 4.f, 2000.f, 2000.f, 800.f }, { 0, -4.f, 2500.f, 2500.f, 800.f }, { 1, 15.f, 3000.f, 3000.f, 1200.f }, { 1, -30.f, 3000.f, 3000.f, 2500.f }, { 2, -2.f, 3500.f, 3500.f, 1500.f }, { 2, 2.f, 4000.f, 4000.f, 1500.f }, { 3, 1800.f, 2600.f, 1800.f, 0.f }, { 4, 1.f, 2200.f, 1500.f, 0.f } };
	return Types[FMath::Clamp(Outil, 0, 7)];
}

/** Position dans l'ellipse d'un objet : 0 au centre, 1 au bord. */
static float Dans(const FNuageObjet& O, float X, float Y)
{
	const float A = FMath::DegreesToRadians(O.Angle), C = FMath::Cos(A), S = FMath::Sin(A), U = ((X - O.X) * C + (Y - O.Y) * S) / O.A, V = ((Y - O.Y) * C - (X - O.X) * S) / O.B;
	return FMath::Sqrt(U * U + V * V);
}

/** Altitude du sol faconne (m) ; Eau : au-dela de .5, c'est un lac. */
float ANuages::Terrain(float X, float Y, float& Eau) const
{
	float H = 0.f; Eau = 0.f;
	for (const FNuageObjet& O : Bac) if (O.Sorte == 3)
	{
		const float R = Dans(O, X, Y); if (R > 2.2f) continue;
		// Des cretes et des ravins, au lieu d'une cloche lisse
		float Crete = 0.f, Poids = .5f, L = 2600.f; for (int32 K = 0; K < 5; ++K) { Crete += Poids * (1.f - 2.f * FMath::Abs(FMath::PerlinNoise2D(FVector2D(X / L + 17.3 * K, Y / L - 9.1 * K)))); Poids *= .5f; L *= .5f; }
		H += O.Force * FMath::Exp(-1.5f * R * R) * (1.f - FMath::SmoothStep(1.6f, 2.2f, R)) * (.62f + .52f * Crete);
	}
	for (const FNuageObjet& O : Bac) if (O.Sorte == 4) { const float R = Dans(O, X, Y) + .10f * FMath::PerlinNoise2D(FVector2D(X / 700., Y / 700.)); H *= FMath::SmoothStep(1.f, 1.35f, R); Eau = FMath::Max(Eau, FMath::Clamp(.5f + 4.f * (1.f - R), 0.f, 1.f)); }
	return FMath::Max(H, 0.f);
}

/** Pose, prend et deplace les objets du bac a sable. Vrai tant que la souris en tient un. */
bool ANuages::Modele(const APlayerController* C)
{
	if (!bTerre || !C->ShouldShowMouseCursor()) { bTientObjet = false; return false; }
	if (C->WasInputKeyJustPressed(EKeys::Delete)) Supprime();
	const bool bAppuie = C->IsInputKeyDown(EKeys::LeftMouseButton), bVient = C->WasInputKeyJustPressed(EKeys::LeftMouseButton); if (!bAppuie) { bTientObjet = false; return false; }
	FVector O, D; if ((!bVient && !bTientObjet) || !C->DeprojectMousePositionToWorld(O, D)) return bTientObjet;
	O /= 100.; double T = 0.; FVector P = O; float Eau; bool bSol = false;      // le long du regard, jusqu'au sol
	for (int32 I = 0; I < 600 && !bSol; ++I) { const double Pas = FMath::Max(30., .4 * (P.Z - Terrain(P.X, P.Y, Eau))); T += Pas; P = O + D * T; bSol = P.Z <= Terrain(P.X, P.Y, Eau) + 1.; if (T > 80000. || (D.Z >= 0. && P.Z > 6000.)) break; }
	if (!bSol) return bTientObjet;
	const float Bord = Demi * .98f, X = FMath::Clamp(float(P.X), -Bord, Bord), Y = FMath::Clamp(float(P.Y), -Bord, Bord);
	if (bVient)
	{
		if (Outil >= 0 && Bac.Num() < 32) { FNuageObjet N = NouvelObjet(Outil); N.X = X; N.Y = Y; Choisi = Bac.Add(N); Outil = -1; bTientObjet = true; }
		else
		{
			float Pres = 1.f; int32 Vise_ = -1; for (int32 I = 0; I < Bac.Num(); ++I) { const float R = Dans(Bac[I], P.X, P.Y); if (R < Pres) { Pres = R; Vise_ = I; } }
			if (Vise_ < 0) return false;
			Choisi = Vise_; bTientObjet = true;
		}
		Prise = FVector2f(Bac[Choisi].X - X, Bac[Choisi].Y - Y); bBacChange = true;
	}
	else if (Bac.IsValidIndex(Choisi)) { Bac[Choisi].X = FMath::Clamp(X + Prise.X, -Bord, Bord); Bac[Choisi].Y = FMath::Clamp(Y + Prise.Y, -Bord, Bord); bBacChange = true; }
	return bTientObjet;
}

void ANuages::Supprime() { if (Bac.IsValidIndex(Choisi)) { Enleves = { Bac[Choisi] }; Bac.RemoveAt(Choisi); Choisi = -1; bBacChange = true; } }
void ANuages::Vide() { Enleves = Bac; Bac.Reset(); Choisi = -1; bBacChange = true; }
void ANuages::Remet() { for (const FNuageObjet& O : Enleves) if (Bac.Num() < 32) Bac.Add(O); Enleves.Reset(); bBacChange = true; }

/** Le bac garde ce qu'on y a pose d'une fois sur l'autre. La premiere fois : une montagne, un lac, et de l'air humide au vent. */
void ANuages::LitBac()
{
	Bac.Reset(); Enleves.Reset(); Choisi = Outil = -1; bTientObjet = false; const FVector2f V = Simu->VentDonne(); VentForce = FMath::Sqrt(V.X * V.X + V.Y * V.Y); VentCap = 0.f;
	TArray<FString> Lignes, M; FFileHelper::LoadFileToStringArray(Lignes, *FichierBac());
	for (const FString& Ligne : Lignes)
	{
		const int32 Combien = Ligne.ParseIntoArray(M, TEXT(" ")); auto F = [&M](int32 I, float Min, float Max) { return FMath::Clamp(FCString::Atof(*M[I]), Min, Max); };
		if (Combien == 3 && M[0] == TEXT("vent")) { VentForce = F(1, 0.f, 40.f); VentCap = F(2, -360.f, 360.f); }
		else if (Combien == 8 && Bac.Num() < 32) { FNuageObjet O; O.Sorte = FMath::Clamp(FCString::Atoi(*M[0]), 0, 4); O.X = F(1, -1e5f, 1e5f); O.Y = F(2, -1e5f, 1e5f); O.A = F(3, 200.f, 20000.f); O.B = F(4, 200.f, 20000.f); O.Angle = F(5, -360.f, 360.f); O.Force = F(6, -5000.f, 5000.f); O.Haut = F(7, 0.f, 10000.f); Bac.Add(O); }
	}
	if (Lignes.Num() == 0)
	{
		FNuageObjet A = NouvelObjet(6), B = NouvelObjet(7), H = NouvelObjet(2); A.X = 1500.f; A.Y = 1000.f; A.Angle = 70.f; B.X = -3800.f; B.Y = -2200.f; B.Angle = 20.f; H.X = -2500.f; H.Y = 1500.f; Bac = { A, B, H };
	}
	bBacChange = true;
}

/** Envoie le bac a sable au calcul quand il a change, ou quand le soleil a tourne assez pour changer la chaleur des pentes. */
void ANuages::EnvoieBac()
{
	const FVector Soleil = FRotator(HautSoleil, CapSoleil, 0.).Vector();
	const double Ici = GetWorld()->GetTimeSeconds(); if (!bTerre || Ici - DernierBac < .12 || (!bBacChange && FVector::DotProduct(Soleil, SoleilBac) > .9986 && FMath::Abs(Regard.Ecart - EcartBac) < .5f)) return;
	const bool bSauve = bBacChange; DernierBac = Ici; SoleilBac = Soleil; EcartBac = Regard.Ecart; bBacChange = false;
	TSharedPtr<FNuageModele, ESPMode::ThreadSafe> M = MakeShared<FNuageModele, ESPMode::ThreadSafe>(); const int32 N = Simu->N, T = N * N, R = 200; const float Dx = Simu->Dx, Jour = FMath::Max(Soleil.Z, 0.);
	for (int32 I = 0; I < Bac.Num(); ++I)
	{
		const FNuageObjet& O = Bac[I]; const float C = FMath::Cos(FMath::DegreesToRadians(O.Angle)), S = FMath::Sin(FMath::DegreesToRadians(O.Angle));
		if (O.Sorte < 3) M->Zones.Append({ float(O.Sorte), O.X, -O.Y, O.A, O.B, C, -S, O.Force, FMath::Max(O.Haut, 100.f), 0.f });      // dans le calcul, y va dans l'autre sens
		M->Marques.Append({ O.X, O.Y, O.A, O.B, C, S, float(O.Sorte > 2 ? O.Sorte + 3 : 2 * O.Sorte + (O.Force * (O.Sorte == 2 ? -1.f : 1.f) < 0.f ? 1 : 0)), I == Choisi ? 1.f : 0.f });
	}
	M->Haut.SetNumUninitialized(T); M->Sol.SetNumUninitialized(3 * T);
	TArray<float> Alti, Lac; Alti.SetNumUninitialized(T); Lac.SetNumUninitialized(T);
	ParallelFor(N, [&](int32 J) { for (int32 I = 0; I < N; ++I) Alti[J * N + I] = Terrain(Simu->Centre(I), -Simu->Centre(J), Lac[J * N + I]); });
	for (int32 J = 0; J < N; ++J) for (int32 I = 0; I < N; ++I)
	{
		const int32 L = J * N + I; const float H = Alti[L]; const bool bLac = Lac[L] > .5f;
		const FVector Pente(Alti[J * N + FMath::Max(I - 1, 0)] - Alti[J * N + FMath::Min(I + 1, N - 1)], Alti[FMath::Min(J + 1, N - 1) * N + I] - Alti[FMath::Max(J - 1, 0) * N + I], 2. * Dx);
		M->Haut[L] = FMath::Clamp(FMath::RoundToFloat(H / Dx), 0.f, float(Simu->Nz - 8)); M->Sol[L] = bLac ? 1.f : 0.f;
		M->Sol[T + L] = bLac ? 0.f : 900.f * (FMath::Max(float(FVector::DotProduct(Pente.GetSafeNormal(), Soleil)), 0.f) - Jour) * FMath::Min(Jour * 6.f, 1.f);      // un versant face au soleil chauffe plus qu'une plaine
		M->Sol[2 * T + L] = Simu->Scene.T00 + EcartBac - .0065f * H - (bLac ? 3.f : 0.f);
	}
	M->ReliefN = R; const int32 K = (R + 1) * (R + 1); M->Relief.SetNumUninitialized(2 * K);
	ParallelFor(R + 1, [&](int32 J) { for (int32 I = 0; I <= R; ++I) M->Relief[J * (R + 1) + I] = Terrain((float(I) / R * 2.f - 1.f) * Demi, (float(J) / R * 2.f - 1.f) * Demi, M->Relief[K + J * (R + 1) + I]); });
	for (int32 I = 0; I < K; ++I) M->ReliefMax = FMath::Max(M->ReliefMax, M->Relief[I]);
	const float Cap = FMath::DegreesToRadians(VentCap); M->Vent = FVector2f(VentForce * FMath::Cos(Cap), -VentForce * FMath::Sin(Cap));
	ENQUEUE_RENDER_COMMAND(NuagesBac)([S = Simu, M](FRHICommandListImmediate&) { S->Faconne(M); });
	if (bSauve)
	{
		FString Texte = FString::Printf(TEXT("vent %.1f %.1f\n"), VentForce, VentCap); for (const FNuageObjet& O : Bac) Texte += FString::Printf(TEXT("%d %.0f %.0f %.0f %.0f %.1f %.2f %.0f\n"), O.Sorte, O.X, O.Y, O.A, O.B, O.Angle, O.Force, O.Haut);
		FFileHelper::SaveStringToFile(Texte, *FichierBac());
	}
}

/** La liste du menu et l'atelier, ecrits par exporte.py et atelier.py. */
void ANuages::LitScenes()
{
	TArray<FString> Lignes, Mots;
	FFileHelper::LoadFileToStringArray(Lignes, *FPaths::Combine(Donnees(), TEXT("scenes.txt")));
	Choix.Reset(); Curseurs.Reset(); Origines.Reset(); Python.Empty();
	for (const FString& Ligne : Lignes) if (Ligne.ParseIntoArray(Mots, TEXT("|")) == 4) Choix.Add(FNuageChoix{ Mots[0], Mots[1], Mots[2], Mots[3] });
	Lignes.Reset(); FFileHelper::LoadFileToStringArray(Lignes, *FPaths::Combine(Donnees(), TEXT("atelier.txt")));
	for (const FString& Ligne : Lignes)
	{
		const int32 Combien = Ligne.ParseIntoArray(Mots, TEXT("|"), false);
		if (Combien == 3 && Mots[0].EndsWith(TEXT("X"))) { Python = Mots[1]; Programme = Mots[2]; }      // EndsWith : le fichier commence par une marque d'encodage
		else if (Combien == 8 && Mots[0] == TEXT("P")) Curseurs.Add(FNuageCurseur{ Mots[1], Mots[2], Mots[3], Mots[4], FCString::Atof(*Mots[5]), FCString::Atof(*Mots[6]), FCString::Atoi(*Mots[7]) });
		else if (Combien == 4 && Mots[0] == TEXT("S")) Origines.FindOrAdd(Mots[1]).Add(Mots[2], FCString::Atof(*Mots[3]));
	}
}

/** Lance atelier.py avec les reglages du panneau : il calcule la scene pendant que celle-ci continue. Le point de vue et le soleil du moment deviennent ceux de la nouvelle scene. */
void ANuages::Genere()
{
	if (Travail.IsValid() || Python.IsEmpty() || !Origines.Contains(Depart)) return;
	auto Propre = [](const FString& S) { return S.Replace(TEXT("\\"), TEXT(" ")).Replace(TEXT("\""), TEXT(" ")); };
	FString Demande = FString::Printf(TEXT("{\"nom\": \"%s\", \"base\": \"%s\", \"valeurs\": {"), *Propre(NomScene), *Depart); bool bPremier = true;
	for (const TPair<FString, float>& V : Atelier) { Demande += FString::Printf(TEXT("%s\"%s\": %.6g"), bPremier ? TEXT("") : TEXT(", "), *V.Key, V.Value); bPremier = false; }
	Demande += TEXT("}, \"vue\": {");
	if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		const FVector O = Camera->GetCameraLocation() / 100.; const FRotator A = Camera->GetCameraRotation();
		Demande += FString::Printf(TEXT("\"camera\": [%.1f, %.1f, %.1f], \"regard\": [%.1f, %.1f], "), O.X, O.Y, O.Z, A.Yaw, FRotator::NormalizeAxis(A.Pitch));
	}
	Demande += FString::Printf(TEXT("\"soleil\": [%.1f, %.1f], \"vitesse\": %.2f}}"), HautSoleil, CapSoleil, FMath::Max(Vitesse, .5f));
	const FString Fichier = FPaths::ConvertRelativePathToFull(FPaths::Combine(Donnees(), TEXT("demande.json"))), Dossier = FPaths::ConvertRelativePathToFull(Donnees());
	BacAvant = bTerre ? FichierBac() : FString(); Progres = 0.f; Etat = TEXT("Lancement"); FFileHelper::SaveStringToFile(FString(TEXT("0|Lancement")), *FPaths::Combine(Donnees(), TEXT("progres.txt")));
	if (!FFileHelper::SaveStringToFile(Demande, *Fichier, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) { Etat = TEXT("Impossible d'écrire la demande"); Progres = -1.f; return; }
	Travail = FPlatformProcess::CreateProc(*Python, *FString::Printf(TEXT("\"%s\" \"%s\" \"%s\""), *Programme, *Fichier, *Dossier), true, true, true, nullptr, 0, nullptr, nullptr);
	if (!Travail.IsValid()) { Etat = TEXT("Python introuvable : relance unreal/installe.py"); Progres = -1.f; }
}

void ANuages::Annule()
{
	if (!Travail.IsValid()) return;
	FPlatformProcess::TerminateProc(Travail, true); FPlatformProcess::CloseProc(Travail); Travail.Reset(); Progres = 0.f; Etat = TEXT("Annulé");
}

/** Ou en est la scene demandee. Finie, elle s'ouvre. */
void ANuages::Surveille()
{
	const double Ici = GetWorld()->GetTimeSeconds(); if (!Travail.IsValid() || Ici - DernierRegard < .5) return;
	DernierRegard = Ici; const bool bCourt = FPlatformProcess::IsProcRunning(Travail);      // avant de lire : ce qui est ecrit au dernier moment n'est pas perdu
	FString Ligne, Part, Texte; if (FFileHelper::LoadFileToString(Ligne, *FPaths::Combine(Donnees(), TEXT("progres.txt"))) && Ligne.Split(TEXT("|"), &Part, &Texte)) { Progres = FCString::Atof(*Part); Etat = Texte; }
	if (bCourt) return;
	FPlatformProcess::CloseProc(Travail); Travail.Reset();
	if (Progres < 1.f) { Etat = Progres < 0.f ? FString::Printf(TEXT("Échec : %s"), *Etat) : FString(TEXT("Échec : le calcul s'est arrêté")); Progres = -1.f; return; }
	const FString Cle = Etat; Etat = TEXT("Scène prête"); LitScenes();
	FString Objets; if (!BacAvant.IsEmpty() && FFileHelper::LoadFileToString(Objets, *BacAvant)) { Depart = Cle; FFileHelper::SaveStringToFile(Objets, *FichierBac()); }      // les montagnes et les zones suivent
	ChangeScene(Cle);
	if (Menu) { OuvreMenu(); OuvreMenu(); }      // la liste a change
}

void ANuages::BeginPlay()
{
	Super::BeginPlay();
	LitScenes();
	RegleNettete(Nettete);
	for (int32 I = 0; I < 3; ++I) { Canal[I]->SetStaticMesh(Cylindre); if (MatiereEclair) { VueEclair[I] = UMaterialInstanceDynamic::Create(MatiereEclair, this); Canal[I]->SetMaterial(0, VueEclair[I]); } }
	if (MatiereNuit)
	{
		VueNuit = UMaterialInstanceDynamic::Create(MatiereNuit, this);
		Voute->SetStaticMesh(Sphere); Voute->SetMaterial(0, VueNuit); Voute->SetWorldScale3D(FVector(400000.));      // 200 km de rayon
	}
	for (TActorIterator<AStaticMeshActor> Sol(GetWorld()); Sol; ++Sol) if (Sol->ActorHasTag(TEXT("Sol"))) VueSol = Sol->GetStaticMeshComponent()->CreateDynamicMaterialInstance(0);
	AllumeSon();
	ChangeScene(Depart);
	if (GEngine) GEngine->AddOnScreenDebugMessage(2, 8.f, FColor::White, TEXT("Tab : ouvrir ou fermer le menu. Molette : vitesse de vol"));
}

void ANuages::ChangeScene(const FString& Cle)
{
	Arrete(); Depart = Cle;
	TSharedPtr<FNuageSimu, ESPMode::ThreadSafe> S = MakeShared<FNuageSimu, ESPMode::ThreadSafe>();
	if (!Image || !Glisse || !Bruit || !Nue || !NueLoin || !Matiere || !S->Charge(Donnees(), Cle))
	{
		UE_LOG(LogNuages, Error, TEXT("Scene incomplete ou illisible : %s. Lance : python3 unreal/exporte.py"), *Cle);
		if (GEngine) GEngine->AddOnScreenDebugMessage(1, 30.f, FColor::Red, FString::Printf(TEXT("Scène illisible : %s"), *Cle));
		return;
	}
	Simu = S; Regard = FNuageRegard(); Installe();
	const FNuageScene& R = S->Scene; Finesse = 100; Finesses = { 100 }; for (int32 Part : { 125, 150, 200 }) if (FPaths::FileExists(FPaths::Combine(Donnees(), FString::Printf(TEXT("%s.%d.bin"), *Cle, Part)))) Finesses.Add(Part);
	HautSoleil = R.Haut; CapSoleil = R.Azimut; Vitesse = R.Vitesse; bPlace = true; Science.Altitude = R.Base + .3f * S->Hauteur(); Science.Position = 0.f;
	RemetAtelier(); bTerre = S->bTerre; if (bTerre) LitBac(); if (UGameViewportClient* Ecran = GetWorld()->GetGameViewport()) Ecran->SetHideCursorDuringCapture(!bTerre);
	Horloge = ChargeVue = 0.; Reserve = Mouille = 0.f; Eclair = FNuageEclair(); Prepare.Reset(); if (Moteur) Moteur->Tait();
}

/** Continue le meme nuage sur des mailles plus fines ou plus larges. Part : une valeur de Finesses. */
void ANuages::Affine(int32 Part)
{
	if (!Simu || Part == Finesse || Simu->Lis().bArret) return;
	TSharedPtr<FNuageSimu, ESPMode::ThreadSafe> S = MakeShared<FNuageSimu, ESPMode::ThreadSafe>();
	if (!S->Charge(Donnees(), Part == 100 ? Depart : FString::Printf(TEXT("%s.%d"), *Depart, Part), true)) { UE_LOG(LogNuages, Error, TEXT("Mailles illisibles : %s, %d %%"), *Depart, Part); return; }
	S->Reprend(Simu); Simu = S; Finesse = Part; Installe(); bBacChange = bTerre; DernierBac = -1.;      // le relief se redessine sur les nouvelles mailles
}

/** Accorde les images, les materiaux et la boite aux mailles de Simu. */
void ANuages::Installe()
{
	const TSharedPtr<FNuageSimu, ESPMode::ThreadSafe> S = Simu; Image->Init(S->N + 1, S->N + 1, S->Nz, PF_FloatRGBA); Glisse->Init(S->N / 2 + 1, S->N / 2 + 1, S->Nz / 2 * 2, PF_FloatRGBA); Bruit->Init(97, 97, 97, PF_FloatRGBA);
	S->Image = Image->GetResource(); S->ImageGlisse = Glisse->GetResource(); S->ImageBruit = Bruit->GetResource();

	const FNuageScene& R = S->Scene;
	const float Cote = S->Cote(), Haut = S->Hauteur();
	auto Pose = [&](UMaterialInterface* M)
	{
		UMaterialInstanceDynamic* V = UMaterialInstanceDynamic::Create(M, this);
		V->SetVectorParameterValue(TEXT("Taille"), FLinearColor(Cote, Cote, Haut)); V->SetVectorParameterValue(TEXT("Mailles"), FLinearColor(S->N, S->N, S->Nz));
		V->SetScalarParameterValue(TEXT("Etire"), R.Etire); V->SetScalarParameterValue(TEXT("EtireZ"), R.Etire_Z); V->SetVectorParameterValue(TEXT("Forme"), FLinearColor(R.Base, R.Tuiles, R.Epaisseur)); V->SetVectorParameterValue(TEXT("Aspect"), FLinearColor(R.Relief, R.Opacite, R.Flou));
		return V;
	};
	Vue = Pose(Matiere); Regard.Bourgeons = Bourgeons * R.Bourgeons; Vue->SetScalarParameterValue(TEXT("Vapeur"), R.Vapeur); VueOmbre = MatiereOmbre ? Pose(MatiereOmbre) : nullptr;
	Boite->SetStaticMesh(Cube); Boite->SetMaterial(0, Vue);
	const float Bas = R.Base < 3000.f ? 0.f : R.Base, Dessus = R.Base + Haut;      // comme NuageBas dans Rendu.ush
	Boite->SetWorldScale3D(FVector(Cote * R.Tuiles, Cote * R.Tuiles, Dessus - Bas)); Boite->SetWorldLocation(FVector(0., 0., (Bas + Dessus) * 50.));      // le cube d'Unreal fait 1 m
	if (VueSol) VueSol->SetScalarParameterValue(TEXT("Mer"), S->Mer ? 1.f : 0.f);
	Plancher = R.Base; Plafond = Dessus; Demi = .5f * Cote;
}

void ANuages::OuvreMenu()
{
	UGameViewportClient* Ecran = GetWorld()->GetGameViewport(); APlayerController* C = UGameplayStatics::GetPlayerController(this, 0);
	if (!Ecran || !C) return;
	if (Menu) { Ecran->RemoveViewportWidgetContent(Menu.ToSharedRef()); Menu.Reset(); C->SetShowMouseCursor(false); C->SetInputMode(FInputModeGameOnly()); }
	else { Menu = NuagesMenu(this); Ecran->AddViewportWidgetContent(Menu.ToSharedRef(), 10); C->SetShowMouseCursor(true); C->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(!bTerre)); }      // cache, le curseur reste fige : on ne pourrait rien deplacer dans le bac a sable
}

/** Montre ou cache la vue scientifique : une image posee sur l'ecran, sous le menu. */
void ANuages::OuvreScience()
{
	UGameViewportClient* Ecran = GetWorld()->GetGameViewport(); if (!Ecran) return;
	if (PanneauScience) { Ecran->RemoveViewportWidgetContent(PanneauScience.ToSharedRef()); PanneauScience.Reset(); Regard.Science.Vers = nullptr; return; }
	if (!ToileScience) { ToileScience = NewObject<UTextureRenderTarget2D>(this); ToileScience->ClearColor = FLinearColor::Transparent; ToileScience->InitCustomFormat(16, 16, PF_FloatRGBA, true); }
	Regard.Science.Ecran = FIntPoint(0, 0); PanneauScience = NuagesScience(this, ToileScience); Ecran->AddViewportWidgetContent(PanneauScience.ToSharedRef(), 5);
}

FString ANuages::MesureIci() const
{
	const FVector3f M = Releve; return FString::Printf(TEXT("Ici : %.1f °C   vent %.0f m/s   pression %+.1f hPa   humidité %.0f %%"), M.X, VentIci, M.Y, M.Z);
}

void ANuages::Arrete()
{
	if (Simu) { ENQUEUE_RENDER_COMMAND(NuagesFin)([S = MoveTemp(Simu)](FRHICommandListImmediate&) {}); }      // la memoire de la carte se libere sur le fil de rendu
	Simu.Reset();
}

void ANuages::EndPlay(const EEndPlayReason::Type Raison)
{
	Annule();
	if (Menu) OuvreMenu();
	if (PanneauScience) OuvreScience();
	if (Voix) Voix->Stop();
	Voix = nullptr; Arrete();
	Super::EndPlay(Raison);
}

/** Ce qui reste du soleil apres l'air traverse jusqu'a l'altitude z (m) : l'air enleve le bleu, la brume un peu de tout, l'ozone le vert. h : hauteur du soleil en degres. */
static FLinearColor Traverse(float h, float z)
{
	const float Voit = h + .97f * FMath::Sqrt(FMath::Max(z, 0.f) / 1000.f);      // d'en haut, l'horizon est plus bas : les sommets restent eclaires apres le coucher
	const float x = FMath::Max(Voit, -.8f), Air = 1.f / (FMath::Sin(FMath::DegreesToRadians(x)) + .50572f * FMath::Pow(x + 6.07995f, -1.6364f));
	const float a = FMath::Exp(-z / 8000.f), b = .06f * FMath::Exp(-z / 1200.f), o = FMath::Min(Air, 12.f);
	return FLinearColor(FMath::Exp(-Air * (.046f * a + b) - .010f * o), FMath::Exp(-Air * (.108f * a + b) - .028f * o), FMath::Exp(-Air * (.265f * a + b) - .001f * o)) * FMath::Clamp((Voit + .8f) / .8f, 0.f, 1.f);
}

/** Soleil, lune, ciel et etoiles. Rend la direction de l'astre qui eclaire les nuages. */
FVector ANuages::Eclaire(const FVector& Oeil)
{
	const float h = HautSoleil, Nuit = 1.f - FMath::SmoothStep(-14.f, -5.f, h), Jour = FMath::SmoothStep(-9.f, 14.f, h);
	const FVector Soleil = FRotator(h, CapSoleil, 0.).Vector(), Lune = bJournee ? Soleil * -1. : FRotator(38., CapSoleil + 150., 0.).Vector(); const bool bLune = h < -6.f;      // a -6 degres le soleil n'eclaire plus aucun nuage
	for (TActorIterator<ADirectionalLight> L(GetWorld()); L; ++L)
	{
		const bool bElle = L->ActorHasTag(TEXT("Lune"));
		ULightComponent* Lampe = L->GetLightComponent(); if (!Lampe) continue;
		L->SetActorRotation(((bElle ? Lune : Soleil) * -1.).Rotation());
		if (bElle) { Lampe->SetVisibility(bLune); Lampe->SetIntensity(.06f * Nuit); }      // le soleil couche eclaire encore le crepuscule
		UMaterialInterface* const Voile = Regard.bNuage ? VueOmbre.Get() : nullptr; if (VueOmbre && bElle == bLune && Lampe->LightFunctionMaterial.Get() != Voile) Lampe->SetLightFunctionMaterial(Voile);
	}
	const FNuageScene& R = Simu->Scene;
	for (TActorIterator<ASkyLight> L(GetWorld()); L; ++L) if (USkyLightComponent* C = L->GetLightComponent()) C->SetIntensity(1.f - .55f * R.Couvert);
	// Deux teintes : les bases voient le soleil a travers plus d'air que les sommets
	auto Direct = [&](float z) { return bLune ? FLinearColor(.014f, .016f, .019f) * Nuit : Traverse(h, z) * 10.f; };      // 10 : l'eclat du soleil de scene.py, celui qui eclaire aussi le ciel et le sol
	const FLinearColor Voile = FMath::Lerp(FLinearColor(.0012f, .0017f, .0030f), FMath::Lerp(FLinearColor(.115f, .125f, .21f), FLinearColor(.23f, .28f, .37f), FMath::SmoothStep(2.f, 25.f, h)), Jour);
	const FVector Vers = bLune ? Lune : Soleil; Regard.Jour = FMath::Max(Soleil.Z, 0.);
	// L'exposition ne monte jamais au point de bruler un nuage blanc en plein soleil (il renvoie .25 de l'eclairement). 1.2 : la correction de scene.py, moins un tiers de cran
	const float Blanc = .25f * Direct(3000.f).GetLuminance() + .5f * Voile.GetLuminance();
	for (TActorIterator<APostProcessVolume> P(GetWorld()); P; ++P) P->Settings.AutoExposureMinBrightness = FMath::Max(FMath::Log2(FMath::Max(Blanc, 1e-4f)) + 1.2f, .6f);
	for (UMaterialInstanceDynamic* V : { Vue.Get(), VueOmbre.Get() }) if (V) { V->SetVectorParameterValue(TEXT("Soleil"), FLinearColor(Vers.X, Vers.Y, Vers.Z)); V->SetVectorParameterValue(TEXT("Derive"), FLinearColor(Horloge * R.Vent, 0.f, 0.f)); }
	const FLinearColor Bas = Direct(800.f), Dessus = Direct(11000.f); Vue->SetVectorParameterValue(TEXT("CoulSoleil"), Bas); Vue->SetVectorParameterValue(TEXT("CoulCiel"), Voile);
	Regard.Soleil = FVector3f(Vers.X, Vers.Y, Vers.Z); Regard.Derive = FVector3f(Horloge * R.Vent, 0.f, 0.f); Regard.CoulSoleil = FVector3f(Bas.R, Bas.G, Bas.B); Regard.CoulHaut = FVector3f(Dessus.R, Dessus.G, Dessus.B); Regard.CoulCiel = FVector3f(Voile.R, Voile.G, Voile.B);
	if (VueNuit) { Voute->SetVisibility(Nuit > 0.f); Voute->SetWorldLocation(Oeil); VueNuit->SetScalarParameterValue(TEXT("Nuit"), Nuit); VueNuit->SetVectorParameterValue(TEXT("Lune"), FLinearColor(Lune.X, Lune.Y, Lune.Z)); }
	return Vers;
}

/** Ou regarde la camera. La toile suit la taille de l'ecran ; le materiau retrouve chaque pixel par sa direction, donc un ecart ne se verrait pas. */
void ANuages::Vise()
{
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0); UGameViewportClient* Fenetre = GetWorld()->GetGameViewport();
	if (!Camera || !Fenetre) return;
	FVector2D Taille(0., 0.); Fenetre->GetViewportSize(Taille); if (Taille.X < 16. || Taille.Y < 16.) return;
	const FIntPoint Ecran(FMath::RoundToInt32(Taille.X * Nettete / 2.) * 2, FMath::RoundToInt32(Taille.Y * Nettete / 2.) * 2);
	if (Ecran != Regard.Ecran || !Regard.Vers)
	{
		Nue->InitCustomFormat(Ecran.X, Ecran.Y, PF_FloatRGBA, true); NueLoin->InitCustomFormat(Ecran.X, Ecran.Y, PF_FloatRGBA, true);
		Regard.Ecran = Ecran; Regard.Vers = Nue->GameThread_GetRenderTargetResource(); Regard.VersLoin = NueLoin->GameThread_GetRenderTargetResource();
	}
	if (PanneauScience)
	{
		const FIntPoint Plein(FMath::RoundToInt32(Taille.X), FMath::RoundToInt32(Taille.Y));
		if (Plein != Regard.Science.Ecran || !Regard.Science.Vers) { ToileScience->InitCustomFormat(Plein.X, Plein.Y, PF_FloatRGBA, true); Regard.Science.Ecran = Plein; }
		const FIntPoint Garde = Regard.Science.Ecran; Regard.Science = Science; Regard.Science.Ecran = Garde; Regard.Science.Vers = ToileScience->GameThread_GetRenderTargetResource();
	}
	const FRotationMatrix Axes(Camera->GetCameraRotation()); const FVector O = Camera->GetCameraLocation() / 100.;
	auto Vers3 = [](const FVector& V) { return FVector3f(V.X, V.Y, V.Z); };
	Regard.Oeil = Vers3(O); Regard.Avant = Vers3(Axes.GetScaledAxis(EAxis::X)); Regard.Droite = Vers3(Axes.GetScaledAxis(EAxis::Y)); Regard.Haut = Vers3(Axes.GetScaledAxis(EAxis::Z));
	// Le champ que l'ecran montre vraiment : selon ses proportions, Unreal elargit l'angle de la camera, et les nuages s'arretaient avant les bords
	const APlayerController* C = UGameplayStatics::GetPlayerController(this, 0); const ULocalPlayer* Qui = C ? C->GetLocalPlayer() : nullptr; FSceneViewProjectionData Vraie;
	const float Large = FMath::Tan(FMath::DegreesToRadians(Camera->GetFOVAngle() * .5f)); Regard.Champ = FVector2f(Large, Large * Ecran.Y / Ecran.X);
	if (Qui && Qui->ViewportClient && Qui->GetProjectionData(Qui->ViewportClient->Viewport, Vraie)) Regard.Champ = FVector2f(float(1. / Vraie.ProjectionMatrix.M[0][0]), float(1. / Vraie.ProjectionMatrix.M[1][1]));
	Regard.Science.Champ = Regard.Champ; Regard.Champ *= 1.05f;      // une petite marge autour de l'ecran
	auto Donne = [this](const TCHAR* Nom, const FVector3f& V) { Vue->SetVectorParameterValue(Nom, FLinearColor(V.X, V.Y, V.Z)); };
	Donne(TEXT("Avant"), Regard.Avant); Donne(TEXT("Droite"), Regard.Droite); Donne(TEXT("Haut"), Regard.Haut); Donne(TEXT("Champ"), FVector3f(Regard.Champ.X, Regard.Champ.Y, 0.f));
}

/** Fait passer les heures et les jours. X va vers le nord, Y vers l'est. Meteo : secondes que le nuage vient de vivre. */
void ANuages::Tourne(float Duree, double Meteo)
{
	Regard.Ecart = 0.f; Regard.Sol = FVector4f(2350.f, 0.f, 0.f, Mouille);
	if (bJournee)
	{
		const float Heures = Vitesse < .5f ? 0.f : DureeJour < 60.f ? Duree * 24.f / (60.f * DureeJour) : float(Meteo / 3600.);
		Heure = FMath::Fmod(Heure + Heures, 24.f); if (DureeSaison > 0.f) JourAnnee = FMath::Fmod(JourAnnee + Heures / 24.f * 91.3f / DureeSaison, 365.f);
		const float Lat = FMath::DegreesToRadians(Latitude), Decl = FMath::DegreesToRadians(-23.44f * FMath::Cos(2.f * UE_PI * (JourAnnee + 10.f) / 365.f)), Angle = FMath::DegreesToRadians(15.f * (Heure - 12.f));
		HautSoleil = FMath::RadiansToDegrees(FMath::Asin(FMath::Sin(Lat) * FMath::Sin(Decl) + FMath::Cos(Lat) * FMath::Cos(Decl) * FMath::Cos(Angle)));
		CapSoleil = FMath::RadiansToDegrees(FMath::Atan2(-FMath::Cos(Decl) * FMath::Sin(Angle), FMath::Sin(Decl) * FMath::Cos(Lat) - FMath::Cos(Decl) * FMath::Sin(Lat) * FMath::Cos(Angle))); if (CapSoleil < 0.f) CapSoleil += 360.f;
		// Chaque scene est prise au plus chaud de l'annee ; l'hiver enleve 22 degres a 45 degres de latitude, rien a l'equateur. Au sud, tout se decale de six mois
		const float Jour = FMath::Fmod(JourAnnee + (Latitude < 0.f ? 182.5f : 0.f), 365.f), Large = FMath::Abs(Latitude), Climat = FMath::SmoothStep(25.f, 38.f, Large);
		Regard.Ecart = .25f * Large * (FMath::Cos(2.f * UE_PI * (Jour - 205.f) / 365.f) - 1.f);
		const float Sol = Simu->Scene.T00 - .004f * Simu->Scene.Base - 273.15f + Regard.Ecart;      // C, au niveau de la mer
		Regard.Sol = FVector4f(Sol / .0065f - 900.f, Climat * FMath::Exp(-FMath::Square((Jour - 298.f) / 24.f)), Climat * FMath::Max(FMath::SmoothStep(318.f, 345.f, Jour), 1.f - FMath::SmoothStep(85.f, 115.f, Jour)), Mouille);      // la neige tient bien plus bas que l'altitude ou il gele
	}
	if (VueSol) { VueSol->SetScalarParameterValue(TEXT("Neige"), Regard.Sol.X); VueSol->SetScalarParameterValue(TEXT("Automne"), Regard.Sol.Y); VueSol->SetScalarParameterValue(TEXT("Hiver"), Regard.Sol.Z); VueSol->SetScalarParameterValue(TEXT("Mouille"), Mouille); }
}

/** Ce que Pluie.usf doit savoir de la camera et du vent, et le sol qui se mouille puis seche. La pluie tombe toujours en temps reel, meme si le nuage est accelere. */
void ANuages::Goutte(float Duree, const FVector& Oeil, const FVector4f& Sonde, const FVector2f& Cap)
{
	const double Ici = GetWorld()->GetTimeSeconds(); const FVector Pas = (Oeil - OeilAvant) / 100.; OeilAvant = Oeil;
	Regard.Bouge = Duree > 0.f && Pas.Size() < 3000. * Duree ? FVector3f(Pas.X / Duree, Pas.Y / Duree, Pas.Z / Duree) : FVector3f::ZeroVector;      // au-dela, on a change de scene
	const float Suit = FMath::Min(Duree, 1.f); Regard.Vent = FVector2f(FMath::Lerp(Regard.Vent.X, Cap.X + Simu->Scene.Vent, Suit), FMath::Lerp(Regard.Vent.Y, Cap.Y, Suit));
	auto Pres = [](double V) { return FMath::Fmod(V, 36.); }; Chemin = FVector2D(Pres(Chemin.X + Regard.Vent.X * Duree), Pres(Chemin.Y + Regard.Vent.Y * Duree));
	Regard.Chemin = FVector2f(Chemin.X, Chemin.Y); Regard.OeilPres = FVector3f(Pres(Oeil.X / 100.), Pres(Oeil.Y / 100.), Pres(Oeil.Z / 100.)); Regard.Phase = FMath::Fmod(Ici, 64.);
	Mouille = FMath::Clamp(Mouille + Duree * (Sonde.Y > .2f ? FMath::Min(Sonde.Y / 10.f, 1.f) / 25.f : -1.f / 90.f), 0.f, 1.f);
}

void ANuages::Tick(float Duree)
{
	Super::Tick(Duree);
	Surveille();
	if (!Simu) return;

	const FNuageScene& R = Simu->Scene;
	APawn* Joueur = UGameplayStatics::GetPlayerPawn(this, 0);
	if (bPlace && Joueur && Joueur->GetController()) { Joueur->SetActorLocation(FVector(R.Cx, R.Cy, R.Cz) * 100.); Joueur->GetController()->SetControlRotation(FRotator(R.Site, R.Cap, 0.)); bPlace = false; }
	if (bTerre && Joueur) { FVector Lieu = Joueur->GetActorLocation(); float Eau; const double Sol = 100. * (Terrain(Lieu.X * .01, Lieu.Y * .01, Eau) + 3.); if (Lieu.Z < Sol) { Lieu.Z = Sol; Joueur->SetActorLocation(Lieu); } }      // on ne traverse pas la montagne
	if (!bAccueil && Joueur) { bAccueil = true; if (!GIsEditor && !Menu) OuvreMenu(); }      // le jeu compile s'ouvre sur son menu
	// Les reglages d'aspect se voient tout de suite : le nuage calcule reste le meme
	auto Aspect = [&](const TCHAR* Quoi, float Sinon) { const float* V = Atelier.Find(Quoi); return V ? *V : Sinon; };
	Regard.Aspect = FVector4f(Aspect(TEXT("relief"), R.Relief), Aspect(TEXT("opacite"), R.Opacite), R.Flou, Aspect(TEXT("vapeur"), R.Vapeur));
	const TMap<FString, float>* O = Origines.Find(Depart); const float* Gros = O ? O->Find(TEXT("bourgeons")) : nullptr; Regard.Bourgeons = Bourgeons * R.Bourgeons * (Gros && *Gros > 0.f ? Aspect(TEXT("bourgeons"), *Gros) / *Gros : 1.f);
	Regard.bNuage = !VoitScience() || Science.bNuage;
	const FNuageSimu::FHeures H = Simu->Lis();
	const bool bVite = H.Apres < R.Formation * 60.;
	const double Avant = Horloge; Horloge = bVite ? H.Apres : FMath::Min(Horloge + Duree * Vitesse, H.Apres);
	if (Duree > 0.f) VitesseVraie = FMath::Lerp(VitesseVraie, float((Horloge - Avant) / Duree), FMath::Min(Duree * .5f, 1.f));      // une moyenne sur deux secondes
	Tourne(Duree, Horloge - Avant); Regard.Duree = Duree;
	const float Tour = FMath::Frac(Horloge / Simu->Relais());
	Vue->SetScalarParameterValue(TEXT("Temps"), FMath::Fmod(GetWorld()->GetTimeSeconds(), 3600.));
	Regard.Temps = FMath::Fmod(GetWorld()->GetTimeSeconds(), 3600.); Regard.Relais = FMath::Abs(2.f * Tour - 1.f);      // part du second jeu de bourgeons : nulle quand il repart de zero
	if (VueSol) VueSol->SetScalarParameterValue(TEXT("Temps"), FMath::Fmod(GetWorld()->GetTimeSeconds(), 3600.));
	if (GEngine && H.bArret) GEngine->AddOnScreenDebugMessage(1, 1.f, FColor::Red, TEXT("Le calcul s'est emballé, le nuage est figé. Rouvre la scène dans le menu."));
	else if (GEngine && bVite) GEngine->AddOnScreenDebugMessage(1, .5f, FColor::White, FString::Printf(TEXT("Le nuage se forme : %.0f min sur %.0f"), H.Apres / 60., R.Formation));

	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const FVector Oeil = Camera ? Camera->GetCameraLocation() : FVector::ZeroVector, Soleil = Eclaire(Oeil);
	const double Eclos = H.Charge - ChargeVue; ChargeVue = H.Charge;
	Reserve = bVite ? 0.f : FMath::Min(Reserve + float(Eclos) * Eclairs * R.Eclairs / FMath::Max(Vitesse, 1.f), 3.f);      // meme rythme qu'un vrai orage, meme quand le temps est accelere
	if (Reserve >= 1.f && GetWorld()->GetTimeSeconds() - Eclair.Debut > .8 && !Prepare.IsValid()) { Reserve -= 1.f; Frappe(Oeil, H.Foyer); }
	Foudre(bVite);
	Ecoute(Oeil, H.Sonde, H.Autour, H.Cap);
	Goutte(Duree, Oeil, H.Sonde, H.Cap); Regard.Froid = H.Mesure.X;
	Releve = H.Mesure; VentIci = H.Sonde.X; Bornes = H.Bornes;

	const int32 N = Simu->N;
	FIntVector Maille(Simu->Trouve(Oeil.X / 100. - Horloge * R.Vent), Simu->Trouve(-Oeil.Y / 100.), Simu->TrouveZ(FMath::Max(Oeil.Z / 100. - R.Base, 0.)));
	if (R.Tuiles > 1.f) { Maille.X = (Maille.X % N + N) % N; Maille.Y = (Maille.Y % N + N) % N; }
	Vise(); EnvoieBac(); Regard.bMarques = bTerre && Menu.IsValid();
	ENQUEUE_RENDER_COMMAND(NuagesAvance)([S = Simu, Voit = Regard, Quand = Horloge, bVite, Maille, Vers = FVector3f(Soleil.X, -Soleil.Y, Soleil.Z)](FRHICommandListImmediate& RHICmdList) { S->Avance(RHICmdList, Quand, bVite, Maille, Vers, Voit); });
}

// ------------ Eclairs et son. Longueurs en metres jusqu'aux derniers appels ------------
/** Ce qu'un eclair demande de calcul, fait a part pour ne pas figer l'image : sa forme (Foudre.h) et son tonnerre (Son.h). */
struct FNuageClaque { TArray<FTransform> Bouts[3]; std::vector<float> Son; double Debut = 0.; };

static FVector Hasard() { return FMath::VRand() * FMath::FRandRange(.5f, 2.2f); }
static NuagesFoudre::FPoint Point(const FVector& V) { return { float(V.X), float(V.Y), float(V.Z) }; }

void ANuages::Frappe(const FVector& Oeil, FVector2D Foyer)
{
	const bool bSol = FMath::FRand() < .4f, bPositif = bSol && FMath::FRand() < .1f;
	// Courant : 30 000 amperes en general, beaucoup plus parfois
	const float Gauss = FMath::Sqrt(-2.f * FMath::Loge(FMath::Max(FMath::FRand(), 1e-6f))) * FMath::Cos(2.f * UE_PI * FMath::FRand());
	const float Courant = FMath::Clamp(30.f * FMath::Exp(.65f * Gauss) * (bPositif ? 2.5f : 1.f), 5.f, 300.f);
	const FVector Origine(Foyer.X, Foyer.Y, FMath::FRandRange(4500.f, 7500.f));
	// Dans le nuage le canal court surtout a plat, sur des kilometres ; vers le sol, il descend jusqu'a la base
	const FVector Vise = Hasard().GetSafeNormal() * FMath::FRandRange(2500.f, 6500.f);
	Prochain = FNuageEclair(); Prochain.Bout = (bSol ? FVector(Origine.X + Vise.X * .3, Origine.Y + Vise.Y * .3, 1500.) : Origine + FVector(Vise.X, Vise.Y, FMath::Clamp(Vise.Z, -1500., 2500.))) * 100.;
	Prochain.Lieu = Origine * 100.; Prochain.Force = FMath::Pow(Courant / 30.f, .8f);

	// Couleur : un courant faible donne un blanc dore, un courant fort un bleu violet, celui de l'azote ionise. L'air mange ensuite le bleu : un orage lointain est orange
	const float Chaud = FMath::Clamp(FMath::Loge(Courant / 8.f) / FMath::Loge(150.f / 8.f), 0.f, 1.f), Km = (Origine - Oeil / 100.).Size() / 1000.;
	const FLinearColor Teinte = Chaud < .4f ? FMath::Lerp(FLinearColor(1.f, .74f, .56f), FLinearColor(.80f, .72f, 1.f), Chaud / .4f) : FMath::Lerp(FLinearColor(.80f, .72f, 1.f), FLinearColor(.38f, .42f, 1.f), (Chaud - .4f) / .6f);
	const FLinearColor Air(FMath::Exp(-.016f * Km), FMath::Exp(-.024f * Km), FMath::Exp(-.043f * Km)); Prochain.Couleur = Teinte * Air; Prochain.Froid = FLinearColor(1.f, .34f, .30f) * Air;

	float Quand = 0.f; std::vector<std::pair<float, float>> Coups;
	for (int32 I = bPositif ? 1 : FMath::RandRange(2, 5); I > 0; --I) { const float P = Coups.empty() ? 1.f : FMath::FRandRange(.45f, .9f); Prochain.Coups.Add(FVector2f(Quand, P)); Coups.push_back({ Quand, P }); Quand += FMath::FRandRange(.04f, .11f); }

	const float Regarde = FMath::DegreesToRadians(UGameplayStatics::GetPlayerCameraManager(this, 0) ? UGameplayStatics::GetPlayerCameraManager(this, 0)->GetCameraRotation().Yaw : 0.);
	const uint32 Graine = uint32(FMath::Rand()) + 1u; const float Eta = bPositif ? 8.f : FMath::FRandRange(4.3f, 6.5f);      // un eclair positif n'a presque pas de branches
	Prepare = Async(EAsyncExecution::ThreadPool, [Origine, Vise, bSol, Eta, Graine, Oreille = Oeil / 100., Regarde, Coups = MoveTemp(Coups), Force = Prochain.Force, Sons = Tonnerres]() -> TSharedPtr<FNuageClaque, ESPMode::ThreadSafe>
	{
		TSharedPtr<FNuageClaque, ESPMode::ThreadSafe> R = MakeShared<FNuageClaque, ESPMode::ThreadSafe>(); std::vector<NuagesFoudre::FBout> Bouts;
		if (bSol) Bouts = NuagesFoudre::Claque(Point(Origine), Point(FVector(0., 0., -Origine.Z)), true, Eta, Graine);
		for (const NuagesFoudre::FBout& B : Bouts)
		{
			const FVector P(B.A.X, B.A.Y, B.A.Z), Q(B.B.X, B.B.Y, B.B.Z); const double L = (Q - P).Size(); if (L < .01) continue;
			const int32 Rang = B.bTronc ? 0 : B.Eclat > .19f ? 1 : 2; const double Rayon = FMath::Max(.25, .0006 * ((P + Q) * .5 - Oreille).Size()) * (Rang == 0 ? 1. : Rang == 1 ? .62 : .40);      // un vrai canal fait quelques centimetres : il doit rester visible de loin
			R->Bouts[Rang].Emplace(FRotationMatrix::MakeFromZ(Q - P).ToQuat(), (P + Q) * 50., FVector(Rayon * 2., Rayon * 2., L * 1.04));
		}
		// Le tonnerre roule surtout le long du canal cache dans le nuage, bien plus long que celui qu'on voit
		const std::vector<NuagesFoudre::FBout> Cache = NuagesFoudre::Claque(Point(Origine), Point(FVector(Vise.X, Vise.Y, FMath::Clamp(Vise.Z, -1500., 2500.))), false, 5.f, Graine + 9u, 500); Bouts.insert(Bouts.end(), Cache.begin(), Cache.end());
		double Pres = 1e9; for (const NuagesFoudre::FBout& B : Bouts) Pres = FMath::Min(Pres, (FVector(B.B.X, B.B.Y, B.B.Z) - Oreille).Size());
		if (Pres < 25000. && Sons) R->Son = NuagesSon::Tonnerre(Bouts, Point(Oreille), Regarde, Coups, Force, *Sons, Graine, R->Debut);
		return R;
	});
}

void ANuages::Foudre(bool bVite)
{
	const double Ici = GetWorld()->GetTimeSeconds(); float Eclat = 0.f, Autres = 0.f, Chaleur = 0.f;
	if (Prepare.IsValid() && Prepare.IsReady())
	{
		const TSharedPtr<FNuageClaque, ESPMode::ThreadSafe> R = Prepare.Get(); Prepare.Reset(); Eclair = Prochain; Eclair.Debut = Ici;
		for (int32 I = 0; I < 3; ++I) { Canal[I]->ClearInstances(); if (R->Bouts[I].Num()) Canal[I]->AddInstances(R->Bouts[I], false); }
		if (!bVite && Moteur && !R->Son.empty()) Moteur->Ajoute(MoveTemp(R->Son), R->Debut);
	}
	// Chaque decharge rallume le tronc, puis il s'eteint et rougit en se refroidissant : l'azote ionise laisse place a l'hydrogene de la vapeur. Les branches ne brillent qu'a la premiere
	for (int32 I = 0; I < Eclair.Coups.Num(); ++I)
	{
		const float T = Ici - Eclair.Debut - Eclair.Coups[I].X, P = Eclair.Coups[I].Y; if (T < 0.f) continue;
		const float E = P * (.8f * FMath::Exp(-T / .045f) + .2f * FMath::Exp(-T / .16f)); Eclat += E; Chaleur = FMath::Max(Chaleur, FMath::Exp(-T / .07f)); if (I == 0) Autres = P * FMath::Exp(-T / .05f);
	}
	Eclat = Eclat < .01f ? 0.f : Eclat * Eclair.Force; Autres = Autres < .01f ? 0.f : Autres * Eclair.Force; const FLinearColor Teinte = FMath::Lerp(Eclair.Froid, Eclair.Couleur, FMath::SmoothStep(.05f, .65f, Chaleur));
	const FVector M = Eclair.Lieu / 100., B = Eclair.Bout / 100.;
	const FLinearColor Lumiere = Teinte * (120.f * Eclat);
	Regard.EclairBout = FVector3f(B.X, B.Y, B.Z); Regard.EclairLieu = FVector3f(M.X, M.Y, M.Z); Regard.EclairCouleur = FVector3f(Lumiere.R, Lumiere.G, Lumiere.B);
	const float Forces[3] = { 400.f * Eclat, 130.f * Autres, 38.f * Autres };
	for (int32 I = 0; I < 3; ++I) { if (VueEclair[I]) VueEclair[I]->SetVectorParameterValue(TEXT("Couleur"), Teinte * Forces[I]); Canal[I]->SetVisibility(Forces[I] > 0.f && Regard.bNuage); }
	Lueur->SetWorldLocation(FVector(Eclair.Lieu.X, Eclair.Lieu.Y, Eclair.Lieu.Z * .5)); Lueur->SetLightColor(Teinte); Lueur->SetIntensity(4e7f * Eclat);
}

/** Lance le moteur de Son.h dans une onde sans fin, et lit les enregistrements. */
void ANuages::AllumeSon()
{
	Moteur = std::make_shared<NuagesSon::FMoteur>(uint32(FMath::Rand()) + 1u); auto Lit = [](const FString& Nom) { return NuagesSon::Charge(TCHAR_TO_UTF8(*FPaths::ConvertRelativePathToFull(FPaths::Combine(Donnees(), TEXT("son_") + Nom + TEXT(".wav"))))); };
	Moteur->Pluie = Lit(TEXT("pluie")); Moteur->Grele = Lit(TEXT("grele")); Tonnerres = std::make_shared<NuagesSon::FTonnerres>(NuagesSon::FTonnerres{ Lit(TEXT("tonnerre_proche")), Lit(TEXT("tonnerre_roulement")), Lit(TEXT("tonnerre_sec")) });
	Onde = NewObject<USoundWaveProcedural>(this); Onde->SetSampleRate(NuagesSon::TAUX); Onde->NumChannels = 2; Onde->Duration = 10000.f;      // la valeur par laquelle Unreal entend « sans fin »
	Onde->OnSoundWaveProceduralUnderflow = FOnSoundWaveProceduralUnderflow::CreateLambda([M = Moteur](USoundWaveProcedural* W, int32 Voulus)      // appele par le fil du son
	{
		const int32 N = FMath::Clamp(Voulus / 2, 512, 16384); TArray<float> X; X.SetNumUninitialized(2 * N); M->Rend(X.GetData(), N);
		TArray<int16> Y; Y.SetNumUninitialized(2 * N); for (int32 I = 0; I < 2 * N; ++I) Y[I] = int16(FMath::Clamp(X[I], -1.f, 1.f) * 32700.f);
		W->QueueAudio(reinterpret_cast<const uint8*>(Y.GetData()), Y.Num() * int32(sizeof(int16)));
	});
	Voix = UGameplayStatics::SpawnSound2D(this, Onde);
}

/** Dit au moteur ce qu'il fait autour de la camera : le vent calcule, de chaque cote, jamais celui de nos deplacements. */
void ANuages::Ecoute(const FVector& Oeil, const FVector4f& Sonde, const float* Autour, const FVector2f& Cap)
{
	if (!Moteur || !Simu) return;
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0); float Eau = 0.f; const float Bas = bTerre ? Terrain(Oeil.X / 100., Oeil.Y / 100., Eau) : 0.f, Haut = FMath::Max(float(Oeil.Z / 100.) - Bas, 0.f), Sol = 1.f / (1.f + FMath::Square(Haut / 250.f));      // on entend la pluie depuis le sol
	NuagesSon::FReglages R; R.Ici = Sonde.X + FMath::Min(Simu->Scene.Vent, 10.f); R.Cap = FMath::Atan2(Cap.Y, Cap.X); for (int32 I = 0; I < 8; ++I) R.Autour[I] = Autour[I];
	R.Regard = Camera ? FMath::DegreesToRadians(float(Camera->GetCameraRotation().Yaw)) : 0.f; R.Hauteur = Haut; R.Terre = Simu->Mer || Eau > .5f ? 0.f : 1.f;
	R.Pluie = FMath::Min(FMath::Pow(Sonde.Y / 20.f, .55f), 1.6f) * Sol; R.Grele = FMath::Min(FMath::Pow(Sonde.Z / 20.f, .6f), 1.6f) * Sol; R.Volume = Son; Moteur->Regle(R);      // boucles enregistrees a 20 mm/h
}
