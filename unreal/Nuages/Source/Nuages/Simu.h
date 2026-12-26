// Le calcul et le dessin des nuages sur la carte graphique : les programmes, puis la simulation qui les enchaine.
#pragma once

#include "Nuages.h"

#include "Async/Async.h"
#include "Async/ParallelFor.h"
#include "GlobalShader.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "RHIGPUReadback.h"
#include "RHIStaticStates.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "RendererInterface.h"
#include "RenderingThread.h"
#include "ShaderParameterStruct.h"
#include "TextureResource.h"

DECLARE_LOG_CATEGORY_EXTERN(LogNuages, Log, All);

/** Le dossier des scenes et des sons. */
FString NuagesDonnees();

// Meme ordre que dans Nuage.usf ; traduit.py --test le verifie
enum class ENoyau : int32 { CONDENSE, ETAPE, DIVERGE, LISSE, DESCEND, MONTE, CORRIGE, ZERO, PLUIE, VITESSE, ECHANGES, FREINE, TOURNE, RENOUVELLE, DECALE, GLISSE, MOYENNE, AJOUTE, ZONES, BRASSE, MODELE, SAISON, FOND, MONTRE, BRUIT, SONDE, COUVRE, SUIT, DEPLACE, MELANGE, AXE, FIN, RECOLLE, PEAU, MESURE, RAFFINE, NOMBRE };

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
		SHADER_PARAMETER(FVector3f, p_vue)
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

/** Vue.usf : passe 3, les nuages dans le miroir de l'eau ; passe 0, un pixel sur quatre ; passe 2, l'horizon lointain derriere ; passe 1, l'image complete. */
class FNuageVueCS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FNuageVueCS);
	SHADER_USE_PARAMETER_STRUCT(FNuageVueCS, FGlobalShader);

	class FPasse : SHADER_PERMUTATION_INT("PASSE", 4);
	using FPermutationDomain = TShaderPermutationDomain<FPasse>;

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float4>, Reflet)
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
		SHADER_PARAMETER(float, Bourgeons)
		SHADER_PARAMETER(float, Vapeur)
		SHADER_PARAMETER(float, Voile)
		SHADER_PARAMETER(float, Etire)
		SHADER_PARAMETER(float, EtireZ)
		SHADER_PARAMETER(float, Fin)
		SHADER_PARAMETER(float, Temps)
		SHADER_PARAMETER(float, Trou)
		SHADER_PARAMETER(FVector4f, Saison)
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters) { return IsFeatureLevelSupported(Parameters.Platform, ERHIFeatureLevel::SM5); }
};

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
		SHADER_PARAMETER(FVector3f, Ici)
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters) { return IsFeatureLevelSupported(Parameters.Platform, ERHIFeatureLevel::SM5); }
};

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

/** Reglages d'une scene, dans l'ordre de FLOTTANTS dans exporte.py ; traduit.py --test le verifie. */
struct FNuageScene
{
	float Dx, T00, Force, Seuil, Echelle, Tmer, Corio, Vmax, Fx, Fy, Base, Tuiles, Epaisseur, Relief, Opacite, Flou, Seuil_Vue, Bourgeons, Vent, Formation, Vitesse, Cx, Cy, Cz, Cap, Site, Haut, Azimut, Eclairs, Couvert, Vapeur, Etire, Etire_Z, Creux, Frein, Suivi, Fin, Rayon_Haut, Rayon_Bas, Rappel, Voile, Heure, Pose;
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
	struct FHeures { double Avant = 0., Apres = 0., Debut = 0., Reste = 0.; int32 Cible = 0; bool bArret = false; FVector4f Sonde = FVector4f(0.f, 0.f, 0.f, 0.f); FVector3f Tombe = FVector3f::ZeroVector; float Autour[8] = {}; FVector3f Cap = FVector3f(0.f, 0.f, 0.f); double Charge = 0.; FVector2D Foyer = FVector2D::ZeroVector; FVector3f Mesure = FVector3f(15.f, 0.f, 0.f); FVector4f Bornes = FVector4f(0.f, 0.f, 0.f, 0.f); FVector3f Coeur = FVector3f::ZeroVector; FVector2f Etage = FVector2f(0.f, 0.f); FVector2f Repere = FVector2f(0.f, 0.f); };      // instants des deux images ; Cible : celle d'Apres ; Sonde : vent ici ; pluie, grele, neige au sol dessous (mm/h) ; Tombe : les memes la ou est la camera ; Charge : eclairs murs depuis le debut ; Foyer : ou (m) ; Mesure : temperature (C), pression (hPa) et humidite (%) a la camera ; Bornes : plus petite et plus grande valeur des coupes montrees ; Debut : jusqu'ou on peut revenir ; Reste : secondes reelles avant que le prochain etat soit pret ; Coeur, Etage : la ou le nuage est le plus dense, sa base et son sommet (m, vides sans nuage)

	int32 N = 0, Nz = 0, Mer = 0, Frotte = 0, Bords = 0, TaillePression = 0;
	bool bTerre = false;      // le sol a sa propre temperature et se faconne : le bac a sable
	float Dx = 0.f, Corio = 0.f, Vmax = 0.f;
	/** L'horizon lointain : le meme air sur des mailles de 600 m, tout autour, avance et dessine avec celui-ci. */
	TSharedPtr<FNuageSimu, ESPMode::ThreadSafe> Lointain;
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
		FMemory::Memzero(&Base, sizeof(Base)); Base.p_n = N; Base.p_nz = Nz; Base.p_o_sol = Niveaux[0].Sol; Base.p_vue = FVector3f(Scene.Seuil_Vue, Scene.Opacite / .15f, Scene.Voile > 0.f ? (Scene.Voile - Scene.Base) / Scene.Dx : 1e6f);      // shortcut: couches egales ; passer par couche() si une scene a etages les etire
		 Base.p_repere = Heures.Repere = FVector2f(Scene.Fx, Scene.Fy); Base.p_etire = Scene.Etire; Base.p_etire_z = Scene.Etire_Z; Base.p_frein = Scene.Frein; Base.p_rayon = FVector2f(Scene.Rayon_Haut, Scene.Rayon_Bas); Base.p_rappel = Scene.Rappel; Base.p_suivi = Scene.Suivi;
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
	double Altitude(double K) const { const double X = K / Nz, E = Scene.Etire_Z; return Scene.Base + (E > 0. ? FMath::Sinh(E * X) / E : X) * Nz * Dx; }
	double Relais(double Dt) const { return FMath::Max(Mer ? 240. : Scene.Etire_Z > 0.f ? 8. : 25., 8. * Dt); }      // s : les bourgeons suivent l'air, puis repartent avant d'etre trop etires ; bien plus vite dans une tornade, bien moins dans un cyclone, ou c'est en s'etirant quatre minutes qu'ils dessinent ses spirales ; a dix minutes, vus de pres, ils cassaient en eclats. Jamais moins de huit pas : voir relais() dans Montre.ush

	/** Meme nuage, autres mailles : l'etat, l'heure et les reglages d'une simulation en cours, au moment ou celle-ci prend la suite. */
	void Reprend(TSharedPtr<FNuageSimu, ESPMode::ThreadSafe> V) { Heures = V->Lis(); Lointain = V->Lointain; Scene.Formation = V->Scene.Formation; Vieux = V; }

	/** Le bac a sable a change : pris en compte entre deux pas de temps. */
	void Faconne(TSharedPtr<FNuageModele, ESPMode::ThreadSafe> M) { Modele = M; bVisuel = true; }
	FVector2f VentDonne() const { const int32 A = Nz + 2; return FVector2f(Prof0[7 * A + Nz], Prof0[8 * A + Nz]); }

	FHeures Lis() const { FScopeLock Verrou(&Acces); return Heures; }

	/** Une image du jeu : montre l'etat calcule si son heure est venue, puis avance le suivant juste assez pour qu'il soit pret a temps. */
	void Avance(FRHICommandListImmediate& RHICmdList, double Horloge, bool bVite, FIntVector Camera, FVector3f Soleil, const FNuageRegard& R)
	{
		EcartVoulu = R.Ecart; Base.p_sonde = Camera; Base.p_soleil = Soleil; Base.p_chauffe = FMath::Clamp(R.Jour / FMath::Max(FMath::Sin(FMath::DegreesToRadians(Scene.Haut)), .15f), 0.f, 2.5f); if (bTerre) { Base.p_chauffe = 1.f; Base.p_diffus = 1000.f * FMath::Pow(R.Jour, 1.1f); }      // le soleil du menu chauffe le sol autant qu'il l'eclaire ; la nuit, plus rien
		if (Lointain) { FNuageRegard L = R; L.Vers = L.VersLoin = L.Science.Vers = nullptr; const FHeures H = Lointain->Lis(); Lointain->Avance(RHICmdList, FMath::Min(Horloge, H.Apres), H.Apres < Lointain->Scene.Formation * 60., FIntVector(-1), Soleil, L); }
		FRDGBuilder G(RHICmdList);
		if (!Tampons[ETAT]) Prepare(G);
		if (bAttend && Lecture->IsReady())
		{
			const float* V = static_cast<const float*>(Lecture->Lock(25 * sizeof(float))); Vmax = V[0]; const FVector4f Sonde(V[1], V[2], V[3], V[23]); const FVector3f Tombe(V[20], V[21], V[22]); const FVector3f Mesure(V[5] - 200.f, V[6] - 2000.f, V[7]); float Autour[8]; for (int32 I = 0; I < 8; ++I) Autour[I] = V[8 + I]; const FVector3f Cap = V[16] > 0.f ? FVector3f(V[16] - 1000.f, V[17] - 1000.f, V[24] - 1000.f) : FVector3f::ZeroVector; uint32 Dense; FMemory::Memcpy(&Dense, V + 4, 4); uint32 Etages[2]; FMemory::Memcpy(Etages, V + 18, 8); Lecture->Unlock(); bAttend = false;
			FVector3f Coeur = FVector3f::ZeroVector; FVector2f Etage(0.f, 0.f); if (Etages[1] > 0u) { const int32 O = Dense & 0x7fffff; Coeur = FVector3f(Centre(O % N), -Centre(O / N % N), Altitude(O / (N * N) + .5)); Etage = FVector2f(Altitude(Nz - int32(Etages[0])), Altitude(Etages[1]));
				if (Mer && Scene.Creux > 0.f && Heure - HeureSuivi >= 120.) Suit(Orage + .3 * (FVector2D(Coeur.X, -Coeur.Y) - Orage), 1200.); }      // le domaine suit l'oeil, qui derive : les mailles fines sont au milieu
			{ FScopeLock Verrou(&Acces); Heures.Sonde = Sonde; Heures.Tombe = Tombe; Heures.Mesure = Mesure; Heures.Cap = Cap; Heures.Coeur = Coeur; Heures.Etage = Etage; Heures.Repere = Base.p_repere; for (int32 I = 0; I < 8; ++I) Heures.Autour[I] = Autour[I]; }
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
				FScopeLock Verrou(&Acces); Heures.Avant = Heures.Apres; Heures.Apres = Heure; Heures.Cible = 1 - Heures.Cible; if (!bVite) Retient();
			}
			if (Modele) Applique(G);
			// Vmax date de quelques images : marge de 20 % sous la limite de stabilite, 1,53 maille par pas
			NouveauPas(FMath::Min(1.2f * Dx / FMath::Max(Vmax, 1e-6f), 20.f));
		}
		const double Duree = Heures.Apres - Heures.Avant, Part = bVite || Duree <= 0. ? 1. : 1.2 * (Horloge - Heures.Avant) / Duree + .05;
		// Sous 20 images par seconde, le nuage ralentit plutot que l'image : on calcule moins a chaque fois, mais au moins un quarantieme de pas
		if (bVite) Budget = CoutTotal; else Budget = FMath::Clamp((Budget > 0. ? Budget : CoutTotal) * (R.Duree > .05f ? .9 : 1.03), CoutTotal / 40., CoutTotal);
		if (!Heures.bArret) Calcule(G, FMath::Min(Part * CoutTotal, CoutFait + Budget));
		{ FScopeLock Verrou(&Acces); Heures.Reste = Heures.bArret || Fait == Operations.Num() || Budget >= CoutTotal ? 0. : (CoutTotal - CoutFait) / Budget * R.Duree; }
		FSouvenir A{ Vues[1 - Heures.Cible], Chemins[1 - Heures.Cible], Peaux[1 - Heures.Cible], Heures.Avant }, B{ Vues[Heures.Cible], Chemins[Heures.Cible], Peaux[Heures.Cible], Heures.Apres };
		if (Horloge < Heures.Avant) for (int32 I = Souvenirs.Num() - 2; I >= 0; --I) if (Souvenirs[I].Heure <= Horloge || I == 0) { A = Souvenirs[I]; B = Souvenirs[I + 1]; break; }      // on est revenu en arriere
		const float Entre = B.Heure > A.Heure ? FMath::Clamp((Horloge - A.Heure) / (B.Heure - A.Heure), 0., 1.) : 1.f;
		const FRDGTextureRef Nuage = Melange(G, A.Vue, B.Vue, Entre, FIntVector(N, N, Nz), Image), Air = Melange(G, A.Chemin, B.Chemin, Entre, FIntVector(N / 2, N / 2, Nz / 2 * 3), ImageGlisse), Fine = Scene.Fin > 0.f ? Melange(G, A.Peau, B.Peau, Entre, FIntVector(2 * N, 2 * N, 2 * Nz), nullptr, PF_R16F) : Nuage;
		if (!Image) { Vu = G.ConvertToExternalTexture(Nuage); VuAir = G.ConvertToExternalTexture(Air); }      // un horizon lointain : c'est le domaine du milieu qui le dessine
		if (R.Vers && R.VersLoin && R.Ecran.X > 1 && R.Ecran.Y > 1) Peint(G, R, Nuage, Air, Fine);
		if (R.Science.Vers && R.Science.Ecran.X > 1 && R.Science.Ecran.Y > 1 && DerniereLoin) Coupe(G, R); else Mesures[0] = Mesures[1] = nullptr;
		G.Execute(); Vieux.Reset();
	}

private:
	FReglages Base;
	TSharedPtr<FNuageSimu, ESPMode::ThreadSafe> Vieux;      // la grille d'avant, jusqu'a ce que Prepare() l'ait reprise
	float Ecart = 0.f, EcartVoulu = 0.f;      // degres deja ajoutes a l'air par la saison, et ceux qu'il faut
	TRefCountPtr<FRDGPooledBuffer> Tampons[NB_TAMPONS];
	TRefCountPtr<IPooledRenderTarget> Vues[2], Chemins[2], Peaux[2], Mesures[2], TextureBruit, Derniere, DerniereLoin, Vu, VuAir;      // Derniere : l'image complete d'avant, vue depuis Ancien, et ses distances
	/** Les images deja montrees, pour pouvoir remonter le temps. */
	struct FSouvenir { TRefCountPtr<IPooledRenderTarget> Vue, Chemin, Peau; double Heure = 0.; };
	TArray<FSouvenir> Souvenirs;
	FNuageRegard Ancien;
	uint32 NumeroVue = 0;
	TUniquePtr<FRHIGPUBufferReadback> Lecture, LectureCharge, LectureBornes;
	TArray<float> ChargeAvant;
	TArray<FOperation> Operations;
	int32 Fait = 0;
	double CoutTotal = 0., CoutFait = 0., Budget = 0., Heure = 0.;
	float Pression = 0.f;
	double Tour = 0., PartTour = 0.;      // des bourgeons, a la fin du dernier pas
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

	/** Garde l'image qui vient d'etre faite. Au-dela de 1,2 Go, on eclaircit : la plus proche de ses voisines s'en va, d'abord parmi les plus vieilles. */
	void Retient()
	{
		Souvenirs.Add(FSouvenir{ Vues[Heures.Cible], Chemins[Heures.Cible], Peaux[Heures.Cible], Heures.Apres });
		const int32 Plein = FMath::Clamp(int32((Image ? 1.2e9 : .3e9) / ((Scene.Fin > 0.f ? 26. : 10.) * N * N * Nz)), 4, 200);
		if (Souvenirs.Num() > Plein)
		{
			int32 Pire = 1; double Moins = 1e30; for (int32 I = 1; I < Souvenirs.Num() - 1; ++I) { const double E = (Souvenirs[I + 1].Heure - Souvenirs[I - 1].Heure) / (Heures.Apres - Souvenirs[I].Heure + 60.); if (E < Moins) { Moins = E; Pire = I; } }
			Souvenirs.RemoveAt(Pire);
		}
		Heures.Debut = Souvenirs[0].Heure;
	}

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
		NbZones = V.NbZones; NbMarques = V.NbMarques; ReliefN = V.ReliefN; ReliefMax = V.ReliefMax; Vent = V.Vent; VentVoulu = V.VentVoulu; Vmax = V.Vmax; Heure = V.Heure; HeureSuivi = V.HeureSuivi; Orage = V.Orage; Saute = V.Saute; Ecart = V.Ecart; Tour = V.Tour; PartTour = V.PartTour; Base.p_repere = V.Base.p_repere; Base.p_Tmer = V.Base.p_Tmer;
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
		Suit(M > 0. ? FVector2D(X / M, Y / M) : FVector2D::ZeroVector, 400.);
	}
	/** Ici : ou est l'orage maintenant. Rappel : secondes pour le ramener au milieu. */
	void Suit(const FVector2D& Ici, double Rappel)
	{
		const double Duree = Heure - HeureSuivi, Raideur = Mer ? Rappel * Rappel : 40. * Scene.Suivi; auto Rattrape = [&](double Ou, double Avant) { return FMath::Clamp(Duree * (Ou / Raideur + 2. * FMath::Clamp((Ou - Avant) / Duree, -15., 15.) / Rappel), -.03 * Duree, .03 * Duree); };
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
		Cree(COMPTE, Compte0.Num(), &Compte0); Cree(VMAX, 25, nullptr); Cree(CHEMIN, 6 * (N / 2) * (N / 2) * (Nz / 2), nullptr); Cree(CHEMIN_B, 6 * (N / 2) * (N / 2) * (Nz / 2), nullptr); Cree(POSES, 10, nullptr); Cree(RELIEF, 4, nullptr); Cree(MARQUES, 8, nullptr); Vent = VentVoulu = VentDonne();
		Lecture = MakeUnique<FRHIGPUBufferReadback>(TEXT("NuagesVent")); LectureCharge = MakeUnique<FRHIGPUBufferReadback>(TEXT("NuagesCharge")); ChargeAvant.SetNumZeroed(N * N); LectureBornes = MakeUnique<FRHIGPUBufferReadback>(TEXT("NuagesBornes"));

		FRDGBufferRef B = G.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(float), Bruit0.Num()), TEXT("NuagesBruit"));
		G.QueueBufferUpload(B, Bruit0.GetData(), 4ull * Bruit0.Num());
		const FRDGTextureRef Bruit3D = Dessine(G, ENoyau::BRUIT, FIntVector(97), B); if (ImageBruit) Copie(G, Bruit3D, ImageBruit, FIntVector(97));
		TextureBruit = G.ConvertToExternalTexture(Dessine(G, ENoyau::BRUIT, FIntVector(97), B, PF_R8G8B8A8));      // le dessin des nuages le lit des centaines de fois par pixel : deux fois plus leger, il tient mieux dans le cache
		if (Vieux) Herite(G);
		if (Scene.Fin > 0.f)                                              // la peau part de la grille
		{
			Cree(FINE, 27 * N * N * Nz, nullptr); Cree(FINE_B, 27 * N * N * Nz, nullptr);
			Operations.Reset(); Ajoute(ENoyau::CONDENSE, ETAT); Peau(ETAT, true); for (const FOperation& O : Operations) Passe(G, O);
			Swap(Tampons[FINE], Tampons[FINE_B]); Operations.Reset(); CoutTotal = 0.;
		}
		Montre(G, 0); Montre(G, 1); { FScopeLock Verrou(&Acces); if (Vieux || Scene.Formation <= 0.f) Retient(); }
		for (TArray<float>* A : { &Etat0, &Prof0, &Surf0, &Bruit0 }) A->Empty();
	}

	/** Garde l'etat qui vient d'etre calcule sous forme d'images 3D : nuage et lumiere, puis chemin de l'air. */
	void Montre(FRDGBuilder& G, int32 Laquelle)
	{
		Vues[Laquelle] = G.ConvertToExternalTexture(Dessine(G, ENoyau::MONTRE, FIntVector(N, N, Nz), G.RegisterExternalBuffer(Tampons[ETAT])));
		Chemins[Laquelle] = G.ConvertToExternalTexture(Dessine(G, ENoyau::DEPLACE, FIntVector(N / 2, N / 2, Nz / 2 * 3), G.RegisterExternalBuffer(Tampons[CHEMIN])));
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
		P->b_eau = G.CreateUAV(G.RegisterExternalBuffer(Tampons[EAU])); P->b_prof = G.CreateUAV(G.RegisterExternalBuffer(Tampons[PROF])); P->b_rhs = G.CreateUAV(G.RegisterExternalBuffer(Tampons[RHS])); P->b_niv = G.CreateUAV(G.RegisterExternalBuffer(Tampons[NIV]));
		if (Noyau == ENoyau::MONTRE) { FReglages* Avant = G.AllocParameters<FReglages>(); *Avant = *P; Lance(G, ENoyau::COUVRE, Avant, ParQuatre(Taille)); }
		if (Noyau == ENoyau::DEPLACE) { P->p_a0 = Tour; P->p_h_ = PartTour; }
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

	FRDGTextureRef Melange(FRDGBuilder& G, const TRefCountPtr<IPooledRenderTarget>& Avant, const TRefCountPtr<IPooledRenderTarget>& Apres, float Entre, FIntVector Taille, FTextureResource* Vers, EPixelFormat Format = PF_FloatRGBA)
	{
		const FIntVector Bord(Taille.X + 1, Taille.Y + 1, Taille.Z);      // la premiere maille est recopiee au bout : le domaine se repete sans couture
		FRDGTextureRef T = Vierge(G, Bord, Format);
		FReglages* P = G.AllocParameters<FReglages>(); *P = Base; P->p_m = Taille.X; P->p_h_ = Entre; P->ima = G.RegisterExternalTexture(Avant); P->imb = G.RegisterExternalTexture(Apres); P->image = G.CreateUAV(T);
		Lance(G, ENoyau::MELANGE, P, ParQuatre(Bord)); if (Vers) Copie(G, T, Vers, Bord); return T;
	}

	/** Les nuages vus par la camera : un pixel sur quatre est neuf, les autres viennent de l'image d'avant. */
	void Peint(FRDGBuilder& G, const FNuageRegard& R, FRDGTextureRef Nuage, FRDGTextureRef Air, FRDGTextureRef Fine)
	{
		auto Toile = [&G](FIntPoint T) { return G.CreateTexture(FRDGTextureDesc::Create2D(T, PF_FloatRGBA, FClearValueBinding::None, TexCreate_UAV | TexCreate_ShaderResource), TEXT("NuagesVue")); };
		static const FIntPoint Ordre[4] = { FIntPoint(0, 0), FIntPoint(1, 1), FIntPoint(1, 0), FIntPoint(0, 1) };
		const FIntPoint Demi(R.Ecran.X / 2, R.Ecran.Y / 2);
		const bool bLoin = Lointain && Lointain->Vu && R.bNuage; const FRDGTextureRef Devant = Toile(Demi), DevantLoin = Toile(Demi), Neuf = bLoin ? Toile(Demi) : Devant, NeufLoin = bLoin ? Toile(Demi) : DevantLoin, Plein = Toile(R.Ecran), PleinLoin = Toile(R.Ecran); const FIntPoint Quart(R.Ecran.X / 4, R.Ecran.Y / 4); const FRDGTextureRef Miroir = Toile(Quart); const bool bEau = R.bEau && R.bNuage && R.VersReflet; if (!bEau) AddClearUAVPass(G, G.CreateUAV(Miroir), FVector4f(0.f, 0.f, 0.f, 0.f));
		const bool bReprend = Derniere && Ancien.Ecran == R.Ecran;
		for (int32 Passe_ : { 3, 0, 2, 1 })
		{
			if ((Passe_ == 2 && !bLoin) || (Passe_ == 3 && !bEau)) continue;
			FNuageVueCS::FParameters* P = G.AllocParameters<FNuageVueCS::FParameters>(); FMemory::Memzero(P, sizeof(*P));
			P->Lisse = TStaticSamplerState<SF_Bilinear, AM_Clamp, AM_Clamp, AM_Clamp>::GetRHI(); P->Ecran = R.Ecran; P->Decal = Ordre[NumeroVue % 4];
			P->Oeil = R.Oeil; P->Avant = R.Avant; P->Droite = R.Droite; P->Haut = R.Haut; P->Champ = R.Champ;
			if (Passe_ != 1)
			{
				const FNuageSimu& S = Passe_ == 2 ? *Lointain : *this; const FNuageScene& Q = S.Scene;
				P->Im = Nuage; P->Gl = Air; P->Br = G.RegisterExternalTexture(TextureBruit); P->Fi = Fine; P->Relief = G.CreateSRV(FRDGBufferSRVDesc(G.RegisterExternalBuffer(Tampons[RELIEF]))); P->ReliefN = ReliefN; P->ReliefMax = ReliefMax; P->Marques = G.CreateSRV(FRDGBufferSRVDesc(G.RegisterExternalBuffer(Tampons[MARQUES]))); P->MarquesN = R.bMarques ? NbMarques : 0; P->Cache = R.bNuage ? 0 : 1; P->Fin = Q.Fin; P->Sortie = G.CreateUAV(Passe_ == 3 ? Miroir : Passe_ == 2 ? Neuf : Devant); if (Passe_ != 3) P->SortieLoin = G.CreateUAV(Passe_ == 2 ? NeufLoin : DevantLoin); if (Passe_ == 0) P->Reflet = Miroir;
				P->Taille = FVector3f(S.Cote(), S.Cote(), S.Hauteur()); P->Mailles = FVector3f(S.N, S.N, S.Nz); P->Derive = R.Derive; P->Forme = FVector3f(Q.Base, Q.Tuiles, Q.Epaisseur); P->Aspect = FVector3f(R.Aspect.X, R.Aspect.Y, R.Aspect.Z);
				P->Soleil = R.Soleil; P->CoulSoleil = R.CoulSoleil; P->CoulHaut = R.CoulHaut; P->CoulCiel = R.CoulCiel;
				P->EclairLieu = R.EclairLieu; P->EclairBout = R.EclairBout; P->EclairCouleur = R.EclairCouleur; P->Bourgeons = R.Bourgeons; P->Vapeur = R.Aspect.W; P->Voile = Q.Voile; P->Etire = Q.Etire; P->EtireZ = Q.Etire_Z; P->Temps = R.Temps; P->Saison = R.Sol;
				if (Passe_ == 2) { P->Im = P->Fi = G.RegisterExternalTexture(Lointain->Vu); P->Gl = G.RegisterExternalTexture(Lointain->VuAir); P->Neuf = Devant; P->NeufLoin = DevantLoin; P->Trou = Cote(); P->Derive = R.Glisse; P->Aspect = FVector3f(Q.Relief, Q.Opacite, Q.Flou); P->Bourgeons = Q.Bourgeons; P->Vapeur = Q.Vapeur; P->EclairCouleur = FVector3f::ZeroVector; }
			}
			else
			{
				P->Neuf = Neuf; P->NeufLoin = NeufLoin; P->Vieux = bReprend ? G.RegisterExternalTexture(Derniere) : Neuf; P->Reprend = bReprend ? 1 : 0; P->Sortie = G.CreateUAV(Plein); P->SortieLoin = G.CreateUAV(PleinLoin);
				P->VieilOeil = Ancien.Oeil; P->VieilAvant = Ancien.Avant; P->VieilDroite = Ancien.Droite; P->VieilHaut = Ancien.Haut; P->VieuxChamp = Ancien.Champ;
			}
			FNuageVueCS::FPermutationDomain Choix; Choix.Set<FNuageVueCS::FPasse>(Passe_);
			TShaderMapRef<FNuageVueCS> Shader(GetGlobalShaderMap(GMaxRHIFeatureLevel), Choix); const FIntPoint T = Passe_ == 3 ? Quart : Passe_ != 1 ? Demi : R.Ecran;
			FComputeShaderUtils::AddPass(G, RDG_EVENT_NAME("NuagesDessin %d", Passe_), Shader, P, FIntVector(FMath::DivideAndRoundUp(T.X, 8), FMath::DivideAndRoundUp(T.Y, 8), 1));
		}
		Derniere = G.ConvertToExternalTexture(Plein); DerniereLoin = G.ConvertToExternalTexture(PleinLoin); Ancien = R; ++NumeroVue;
		if (R.VersReflet) Copie(G, Miroir, R.VersReflet, FIntVector(Quart.X, Quart.Y, 1));
		Copie(G, R.bNuage ? Pleut(G, R, Nuage, Air, Fine, Plein, PleinLoin) : Plein, R.Vers, FIntVector(R.Ecran.X, R.Ecran.Y, 1)); Copie(G, PleinLoin, R.VersLoin, FIntVector(R.Ecran.X, R.Ecran.Y, 1));
	}

	/** Les gouttes devant la camera. Elles filent trop vite pour etre reprises d'une image a l'autre : posees a la fin, a part. */
	FRDGTextureRef Pleut(FRDGBuilder& G, const FNuageRegard& R, FRDGTextureRef Nuage, FRDGTextureRef Air, FRDGTextureRef Fine, FRDGTextureRef Plein, FRDGTextureRef PleinLoin)
	{
		FRDGBufferRef Traits = G.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(uint32), 3 * R.Ecran.X * R.Ecran.Y), TEXT("NuagesGouttes")); AddClearUAVPass(G, G.CreateUAV(Traits), 0u);
		FRDGTextureRef T = G.CreateTexture(FRDGTextureDesc::Create2D(R.Ecran, PF_FloatRGBA, FClearValueBinding::None, TexCreate_UAV | TexCreate_ShaderResource), TEXT("NuagesPluie"));
		for (int32 Passe_ = 0; Passe_ < 2; ++Passe_)
		{
			FNuagePluieCS::FParameters* P = G.AllocParameters<FNuagePluieCS::FParameters>(); FMemory::Memzero(P, sizeof(*P));
			P->Im = Nuage; P->Gl = Air; P->Br = G.RegisterExternalTexture(TextureBruit); P->Fi = Fine; P->Plein = Plein; P->PleinLoin = PleinLoin; P->Traits = G.CreateUAV(Traits); P->Lisse = TStaticSamplerState<SF_Bilinear, AM_Clamp, AM_Clamp, AM_Clamp>::GetRHI();
			if (Passe_ == 0) { P->Relief = G.CreateSRV(FRDGBufferSRVDesc(G.RegisterExternalBuffer(Tampons[RELIEF]))); P->ReliefN = ReliefN; } else P->Sortie = G.CreateUAV(T);
			P->Oeil = R.Oeil; P->Avant = R.Avant; P->Droite = R.Droite; P->Haut = R.Haut; P->Champ = R.Champ; P->Ecran = R.Ecran; P->Taille = FVector3f(Cote(), Cote(), Hauteur()); P->Mailles = FVector3f(N, N, Nz); P->Derive = R.Derive; P->Forme = FVector3f(Scene.Base, Scene.Tuiles, Scene.Epaisseur); P->Etire = Scene.Etire; P->EtireZ = Scene.Etire_Z; P->Fin = Scene.Fin; P->Temps = R.Temps;
			P->Soleil = R.Soleil; P->CoulSoleil = R.CoulSoleil; P->CoulCiel = R.CoulCiel; P->EclairCouleur = R.EclairCouleur; P->Vent = R.Vent; P->Chemin = R.Chemin; P->OeilPres = R.OeilPres; P->Bouge = R.Bouge; P->Phase = R.Phase; P->Froid = R.Froid; P->Ici = R.Ici;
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
		if (O.Noyau == ENoyau::VITESSE && !bAttend) { AddEnqueueCopyPass(G, Lecture.Get(), G.RegisterExternalBuffer(Tampons[VMAX]), 25 * sizeof(float)); bAttend = true; }
		if (O.Noyau == ENoyau::VITESSE && !bAttendCharge) { AddEnqueueCopyPass(G, LectureCharge.Get(), G.RegisterExternalBuffer(Tampons[COMPTE]), NbComptes() * sizeof(float)); bAttendCharge = true; }
	}

	// ------------ Le pas de temps, comme Carte.pas dans carte.py ------------
	FReglages& Ajoute(ENoyau Noyau, int32 Lu, int32 Ecrit = ETAT_B) { return Ajoute(Noyau, Lu, FIntVector(N, N, Nz), Ecrit); }
	FReglages& Ajoute(ENoyau Noyau, int32 Lu, FIntVector Taille, int32 Ecrit = ETAT_B)
	{
		const bool bColonne = Noyau == ENoyau::PLUIE || Noyau == ENoyau::ECHANGES || Noyau == ENoyau::FREINE || Noyau == ENoyau::RENOUVELLE;
		FOperation& O = Operations.AddDefaulted_GetRef(); O.Noyau = Noyau; O.Lu = Lu; O.Ecrit = Ecrit; O.P = Base; if ((Noyau == ENoyau::CONDENSE || Noyau == ENoyau::ECHANGES || Noyau == ENoyau::FREINE) && Scene.Creux > 0.f && Pression > 0.f) O.P.p_creux = 1.f / Pression;      // la baisse de pression du vent refroidit l'air : l'entonnoir d'une tornade, le moteur d'un cyclone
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
		if (Mer && Scene.Creux > 0.f) for (int32 C = 0; C < 3; ++C) Ajoute(ENoyau::BRASSE, C < 2 ? ETAT : ETAT_A, C < 2 ? ETAT_A : ETAT).p_couleur = C;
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
		PartTour = Dt / Relais(Dt); Tour = FMath::Frac(Tour + PartTour); { FReglages& P = Ajoute(ENoyau::SUIT, ETAT_A, FIntVector(N, N, Nz / 2)); P.p_a0 = Tour; P.p_h_ = PartTour; }
		Peau(ETAT_A, false);
	}
};
