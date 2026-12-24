#include "Nuages.h"

#include "Components/AudioComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTargetVolume.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/FloatingPawnMovement.h"
#include "GameFramework/Pawn.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "GlobalShader.h"
#include "InputCoreTypes.h"
#include "Interfaces/IPluginManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "Modules/ModuleManager.h"
#include "RHIGPUReadback.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "RendererInterface.h"
#include "RenderingThread.h"
#include "ShaderCore.h"
#include "ShaderParameterStruct.h"
#include "Sound/SoundBase.h"
#include "TextureResource.h"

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
enum class ENoyau : int32 { CONDENSE, ETAPE, DIVERGE, LISSE, DESCEND, MONTE, CORRIGE, ZERO, PLUIE, VITESSE, ECHANGES, FREINE, TOURNE, RENOUVELLE, DECALE, GLISSE, MOYENNE, AJOUTE, MONTRE, BRUIT, SONDE, COUVRE, SUIT, DEPLACE, MELANGE, NOMBRE };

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
		SHADER_PARAMETER(FVector2f, p_repere)
		SHADER_PARAMETER(FVector2f, p_saute)
		SHADER_PARAMETER(FIntPoint, p_pas)
		SHADER_PARAMETER(FIntVector, p_sonde)
		SHADER_PARAMETER(FVector3f, p_soleil)
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
	{
		const FPermutationDomain Choix(Parameters.PermutationId);
		const ENoyau Noyau = static_cast<ENoyau>(Choix.Get<FNoyau>());
		return IsFeatureLevelSupported(Parameters.Platform, ERHIFeatureLevel::SM5) && (!Choix.Get<FMer>() || Noyau == ENoyau::ECHANGES || Noyau == ENoyau::FREINE);
	}
};
IMPLEMENT_GLOBAL_SHADER(FNuageCS, "/Plugin/Nuages/Nuage.usf", "Calcule", SF_Compute);

/** La simulation. Charge() tourne sur le fil du jeu ; ensuite tout, sauf Lis(), appartient au fil de rendu. Memes etapes que carte.py. */
struct FNuageSimu
{
	using FReglages = FNuageCS::FParameters;
	enum { ETAT, ETAT_A, ETAT_B, EAU, PROF, PHI, RHS, NIV, SURF, COMPTE, VMAX, CHEMIN, CHEMIN_B, NB_TAMPONS };
	static constexpr double Relais = 120.;      // s : les bourgeons suivent l'air, puis repartent avant d'etre trop etires. Deux jeux decales se relaient
	struct FNiveau { int32 M, Mz, Ici, Prof, Sol; float HMax; };
	struct FOperation { ENoyau Noyau; int32 Lu, Ecrit; FIntVector Groupes; double Cout; FReglages P; };
	struct FHeures { double Avant = 0., Apres = 0.; int32 Cible = 0; bool bArret = false; FVector3f Sonde = FVector3f::ZeroVector; double Charge = 0.; FVector2D Foyer = FVector2D::ZeroVector; };      // instants des deux images ; Cible : celle d'Apres ; Sonde : vent, pluie, grele ; Charge : eclairs murs depuis le debut ; Foyer : ou (m)

	int32 N = 0, Nz = 0, Mer = 0, Frotte = 0, TaillePression = 0;
	float Dx = 0.f, Corio = 0.f, Vmax = 0.f;
	TArray<FNiveau> Niveaux;
	TArray<float> Etat0, Prof0, Niv0, Surf0, Bruit0;
	FTextureResource* Image = nullptr;
	FTextureResource* ImageGlisse = nullptr;
	FTextureResource* ImageBruit = nullptr;

	bool Charge(const FString& Chemin)
	{
		TArray<uint8> Octets;
		if (!FFileHelper::LoadFileToArray(Octets, *Chemin)) return false;
		int64 Lieu = 0; bool bBon = true;
		auto Lit = [&](void* Vers, int64 Taille) { if (Taille < 0 || Lieu + Taille > Octets.Num()) { bBon = false; return; } FMemory::Memcpy(Vers, Octets.GetData() + Lieu, Taille); Lieu += Taille; };
		int32 Tete[7] = {}; Lit(Tete, sizeof(Tete));
		if (!bBon || Tete[0] != 0x4E554131 || Tete[6] < 1 || Tete[6] > 16) return false;
		N = Tete[1]; Nz = Tete[2]; Mer = Tete[3]; Frotte = Tete[4]; TaillePression = Tete[5]; Niveaux.SetNumZeroed(Tete[6]);
		for (FNiveau& A : Niveaux) Lit(&A, 5 * sizeof(int32));
		for (FNiveau& A : Niveaux) Lit(&A.HMax, sizeof(float));
		float R[8] = {}; Lit(R, sizeof(R));
		for (TArray<float>* A : { &Etat0, &Prof0, &Niv0, &Surf0, &Bruit0 })
		{
			int32 Nombre = 0; Lit(&Nombre, sizeof(Nombre));
			if (!bBon || Nombre < 1 || Lieu + 4ll * Nombre > Octets.Num()) return false;
			A->SetNumUninitialized(Nombre); Lit(A->GetData(), 4ll * Nombre);
		}
		FMemory::Memzero(&Base, sizeof(Base)); Base.p_n = N; Base.p_nz = Nz;
		Dx = Base.p_dx = R[0]; Base.p_t00 = R[1]; Base.p_force = R[2]; Base.p_seuil = R[3]; Base.p_echelle = R[4]; Base.p_Tmer = R[5]; Corio = R[6]; Vmax = R[7];
		return bBon && Etat0.Num() == 7 * N * N * Nz && Bruit0.Num() == 4 * 97 * 97 * 97;
	}

	FHeures Lis() const { FScopeLock Verrou(&Acces); return Heures; }

	/** Une image du jeu : montre l'etat calcule si son heure est venue, puis avance le suivant juste assez pour qu'il soit pret a temps. */
	void Avance(FRHICommandListImmediate& RHICmdList, double Horloge, bool bVite, FIntVector Camera, FVector3f Soleil)
	{
		if (Heures.bArret) return;
		Base.p_sonde = Camera; Base.p_soleil = Soleil;
		FRDGBuilder G(RHICmdList);
		if (!Tampons[ETAT]) Prepare(G);
		if (bAttend && Lecture->IsReady())
		{
			const float* V = static_cast<const float*>(Lecture->Lock(4 * sizeof(float))); Vmax = V[0]; const FVector3f Sonde(V[1], V[2], V[3]); Lecture->Unlock(); bAttend = false;
			{ FScopeLock Verrou(&Acces); Heures.Sonde = Sonde; }
			if (!FMath::IsFinite(Vmax)) { UE_LOG(LogNuages, Error, TEXT("Calcul instable a %.0f s : nuages figes."), Heure); FScopeLock Verrou(&Acces); Heures.bArret = true; }
		}
		if (bAttendCharge && LectureCharge->IsReady()) LitCharge();
		if (Fait == Operations.Num() && !Heures.bArret && (bVite || Horloge >= Heures.Apres))
		{
			if (Heure > Heures.Apres)
			{
				Montre(G, 1 - Heures.Cible);
				FScopeLock Verrou(&Acces); Heures.Avant = Heures.Apres; Heures.Apres = Heure; Heures.Cible = 1 - Heures.Cible;
			}
			// Vmax date de quelques images : marge de 20 % sous la limite de stabilite
			NouveauPas(FMath::Min(.8f * Dx / FMath::Max(Vmax, 1e-6f), 20.f));
		}
		const double Duree = Heures.Apres - Heures.Avant, Part = bVite || Duree <= 0. ? 1. : 1.2 * (Horloge - Heures.Avant) / Duree + .05;
		const bool bEnCours = Fait < Operations.Num();
		while (Fait < Operations.Num() && CoutFait < Part * CoutTotal) { Passe(G, Operations[Fait]); CoutFait += Operations[Fait].Cout; ++Fait; }
		if (bEnCours && Fait == Operations.Num()) { Swap(Tampons[ETAT], Tampons[ETAT_A]); Swap(Tampons[CHEMIN], Tampons[CHEMIN_B]); Heure += Base.p_dt; }
		const float Entre = Heures.Apres > Heures.Avant ? FMath::Clamp((Horloge - Heures.Avant) / (Heures.Apres - Heures.Avant), 0., 1.) : 1.f;
		Melange(G, Vues, Entre, FIntVector(N, N, Nz), Image); Melange(G, Chemins, Entre, FIntVector(N / 2, N / 2, Nz / 2 * 2), ImageGlisse);
		G.Execute();
	}

private:
	FReglages Base;
	TRefCountPtr<FRDGPooledBuffer> Tampons[NB_TAMPONS];
	TRefCountPtr<IPooledRenderTarget> Vues[2], Chemins[2];
	TUniquePtr<FRHIGPUBufferReadback> Lecture, LectureCharge;
	TArray<float> ChargeAvant;
	TArray<FOperation> Operations;
	int32 Fait = 0;
	double CoutTotal = 0., CoutFait = 0., Heure = 0.;
	float Pression = 0.f;
	bool bAttend = false, bAttendCharge = false;
	FHeures Heures;
	mutable FCriticalSection Acces;

	/** Chocs entre gresil et cristaux, colonne par colonne : combien d'eclairs sont murs, et d'ou part le prochain. */
	void LitCharge()
	{
		const float* Q = static_cast<const float*>(LectureCharge->Lock(2 * N * N * sizeof(float))) + N * N;
		double Somme = 0.; TArray<float> Neuf; Neuf.SetNumZeroed(N * N);
		for (int32 I = 0; I < N * N; ++I) { Neuf[I] = FMath::Max(Q[I] - ChargeAvant[I], 0.f); ChargeAvant[I] = Q[I]; Somme += Neuf[I]; }
		LectureCharge->Unlock(); bAttendCharge = false;
		if (Somme <= 0.) return;
		double Tirage = FMath::FRand() * Somme; int32 I = 0; while (I < N * N - 1 && (Tirage -= Neuf[I]) > 0.) ++I;
		FScopeLock Verrou(&Acces); Heures.Charge += Somme * Dx * Dx / 3.5e4; Heures.Foyer = FVector2D((I % N + .5 - N / 2) * Dx, (N / 2 - I / N - .5) * Dx);      // CHARGE_PAR_ECLAIR de nuage.py ; y s'inverse dans Unreal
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
		Cree(ETAT, Etat0.Num(), &Etat0); Cree(ETAT_A, Etat0.Num(), nullptr); Cree(ETAT_B, Etat0.Num(), nullptr);
		Cree(PROF, Prof0.Num(), &Prof0); Cree(NIV, Niv0.Num(), &Niv0); Cree(SURF, Surf0.Num(), &Surf0);
		Cree(EAU, 2 * N * N * Nz, nullptr); Cree(PHI, TaillePression, nullptr); Cree(RHS, TaillePression, nullptr); Cree(COMPTE, 4 * N * N, nullptr); Cree(VMAX, 4, nullptr); Cree(CHEMIN, 6 * (N / 2) * (N / 2) * (Nz / 2), nullptr); Cree(CHEMIN_B, 6 * (N / 2) * (N / 2) * (Nz / 2), nullptr);
		Lecture = MakeUnique<FRHIGPUBufferReadback>(TEXT("NuagesVent")); LectureCharge = MakeUnique<FRHIGPUBufferReadback>(TEXT("NuagesCharge")); ChargeAvant.SetNumZeroed(N * N);

		FRDGBufferRef B = G.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(float), Bruit0.Num()), TEXT("NuagesBruit"));
		G.QueueBufferUpload(B, Bruit0.GetData(), 4ull * Bruit0.Num());
		Copie(G, Dessine(G, ENoyau::BRUIT, FIntVector(97), B), ImageBruit, FIntVector(97));
		Montre(G, 0); Montre(G, 1);
		for (TArray<float>* A : { &Etat0, &Prof0, &Niv0, &Surf0, &Bruit0 }) A->Empty();
	}

	/** Garde l'etat qui vient d'etre calcule sous forme d'images 3D : nuage et lumiere, puis chemin de l'air. */
	void Montre(FRDGBuilder& G, int32 Laquelle)
	{
		Vues[Laquelle] = G.ConvertToExternalTexture(Dessine(G, ENoyau::MONTRE, FIntVector(N, N, Nz), G.RegisterExternalBuffer(Tampons[ETAT])));
		Chemins[Laquelle] = G.ConvertToExternalTexture(Dessine(G, ENoyau::DEPLACE, FIntVector(N / 2, N / 2, Nz / 2 * 2), G.RegisterExternalBuffer(Tampons[CHEMIN])));
	}

	static FIntVector ParQuatre(FIntVector Taille) { return FIntVector(FMath::DivideAndRoundUp(Taille.X, 4), FMath::DivideAndRoundUp(Taille.Y, 4), FMath::DivideAndRoundUp(Taille.Z, 4)); }
	static FRDGTextureRef Vierge(FRDGBuilder& G, FIntVector Taille) { return G.CreateTexture(FRDGTextureDesc::Create3D(Taille, PF_FloatRGBA, FClearValueBinding::None, TexCreate_UAV | TexCreate_ShaderResource), TEXT("NuagesImage")); }

	FRDGTextureRef Dessine(FRDGBuilder& G, ENoyau Noyau, FIntVector Taille, FRDGBufferRef Lu)
	{
		FRDGTextureRef T = Vierge(G, Taille);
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

	void Melange(FRDGBuilder& G, const TRefCountPtr<IPooledRenderTarget>* Paire, float Entre, FIntVector Taille, FTextureResource* Vers)
	{
		FRDGTextureRef T = Vierge(G, Taille);
		FReglages* P = G.AllocParameters<FReglages>(); *P = Base; P->p_h_ = Entre; P->ima = G.RegisterExternalTexture(Paire[1 - Heures.Cible]); P->imb = G.RegisterExternalTexture(Paire[Heures.Cible]); P->image = G.CreateUAV(T);
		Lance(G, ENoyau::MELANGE, P, ParQuatre(Taille)); Copie(G, T, Vers, Taille);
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
		if (O.Noyau == ENoyau::SONDE) { AddClearUAVPass(G, P->b_vmax, 0u); P->p_sonde = Base.p_sonde; }
		Lance(G, O.Noyau, P, O.Groupes);
		if (O.Noyau == ENoyau::VITESSE && !bAttend) { AddEnqueueCopyPass(G, Lecture.Get(), G.RegisterExternalBuffer(Tampons[VMAX]), 4 * sizeof(float)); bAttend = true; }
		if (O.Noyau == ENoyau::VITESSE && !bAttendCharge) { AddEnqueueCopyPass(G, LectureCharge.Get(), G.RegisterExternalBuffer(Tampons[COMPTE]), 2 * N * N * sizeof(float)); bAttendCharge = true; }
	}

	// ------------ Le pas de temps, comme Carte.pas dans carte.py ------------
	FReglages& Ajoute(ENoyau Noyau, int32 Lu, int32 Ecrit = ETAT_B) { return Ajoute(Noyau, Lu, FIntVector(N, N, Nz), Ecrit); }
	FReglages& Ajoute(ENoyau Noyau, int32 Lu, FIntVector Taille, int32 Ecrit = ETAT_B)
	{
		const bool bColonne = Noyau == ENoyau::PLUIE || Noyau == ENoyau::ECHANGES || Noyau == ENoyau::FREINE;
		FOperation& O = Operations.AddDefaulted_GetRef(); O.Noyau = Noyau; O.Lu = Lu; O.Ecrit = Ecrit; O.P = Base;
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
		if (I == Niveaux.Num() - 1) { Lisse(A, 2 * FMath::Max(A.M, A.Mz), 1.6f); return; }
		const FNiveau& B = Niveaux[I + 1];
		auto Entre = [&](ENoyau Noyau, const FNiveau& Sur) { FReglages& P = Ajoute(Noyau, ETAT, FIntVector(Sur.M, Sur.M, Sur.Mz)); Place(P, A); P.p_gros_m = B.M; P.p_gros_mz = B.Mz; P.p_o_bas = B.Ici; };
		Lisse(A, 2); Entre(ENoyau::DESCEND, B); Cycle(I + 1); Entre(ENoyau::MONTE, A); Lisse(A, 2);
	}

	void NouveauPas(float Dt)
	{
		Operations.Reset(); Fait = 0; CoutTotal = CoutFait = 0.; Base.p_dt = Dt;
		if (Mer) { Ajoute(ENoyau::CONDENSE, ETAT); Ajoute(ENoyau::ECHANGES, ETAT); }
		if (Frotte) Ajoute(ENoyau::FREINE, ETAT);
		if (Corio != 0.f) for (int32 C = 0; C < 2; ++C) { FReglages& P = Ajoute(ENoyau::TOURNE, ETAT); P.p_couleur = C; P.p_corio = Corio * Dt; }
		const struct { int32 Depart, Sortie; float A0, Part; int32 Cycles; } Etapes[3] = { { ETAT, ETAT_A, 0.f, 1.f, 1 }, { ETAT_A, ETAT_B, .75f, .25f, 1 }, { ETAT_B, ETAT_A, 1.f / 3.f, 2.f / 3.f, 2 } };
		for (const auto& E : Etapes)
		{
			Ajoute(ENoyau::CONDENSE, E.Depart);
			{ FReglages& P = Ajoute(ENoyau::ETAPE, E.Depart, E.Sortie); P.p_a0 = E.A0; P.p_eponge = E.Cycles == 2 ? Dt : 0.f; }
			Ajoute(ENoyau::DIVERGE, E.Sortie);
			{ FReglages& P = Ajoute(ENoyau::ZERO, ETAT); Place(P, Niveaux[0]); P.p_h_ = Pression > 0.f ? E.Part * Dt / Pression : 0.f; } Pression = E.Part * Dt;      // repart de la pression precedente
			for (int32 C = 0; C < E.Cycles; ++C) Cycle(0);
			Place(Ajoute(ENoyau::CORRIGE, E.Sortie), Niveaux[0]);
		}
		// Le nouvel etat est dans ETAT_A : Avance() echange les deux quand tout est fait
		Ajoute(ENoyau::CONDENSE, ETAT_A); Ajoute(ENoyau::PLUIE, ETAT_A); Ajoute(ENoyau::CONDENSE, ETAT_A); Ajoute(ENoyau::SONDE, ETAT_A, FIntVector(1, 1, 1)); Ajoute(ENoyau::VITESSE, ETAT_A);
		int32 Zero = 0; for (int32 J = 0; J < 2; ++J) if (FMath::FloorToInt32((Heure + J * Relais / 2.) / Relais) != FMath::FloorToInt32((Heure + Dt + J * Relais / 2.) / Relais)) Zero |= 1 << J;
		Ajoute(ENoyau::SUIT, ETAT_A, FIntVector(N, N, Nz / 2)).p_couleur = Zero;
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
	AddControllerYawInput(X); AddControllerPitchInput(-Y);

	for (TActorIterator<ANuages> Nuage(GetWorld()); Nuage; ++Nuage)
		if (UFloatingPawnMovement* Vol = FindComponentByClass<UFloatingPawnMovement>())
		{
			Vol->MaxSpeed = Nuage->VitesseVol * 100.f * (Appuie({ EKeys::LeftShift, EKeys::RightShift }) > 0.f ? 6.f : 1.f);
			Vol->Acceleration = Vol->Deceleration = Vol->MaxSpeed * 2.f;
		}
}

ANuages::ANuages()
{
	PrimaryActorTick.bCanEverTick = true;
	Ciel = CreateDefaultSubobject<UVolumetricCloudComponent>(TEXT("Ciel"));
	RootComponent = Ciel;
	Boite = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Boite"));
	Boite->SetupAttachment(RootComponent); Boite->SetCollisionEnabled(ECollisionEnabled::NoCollision); Boite->SetCastShadow(false); Boite->SetMobility(EComponentMobility::Movable);
	Canal = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Canal"));
	Canal->SetupAttachment(RootComponent); Canal->SetCollisionEnabled(ECollisionEnabled::NoCollision); Canal->SetCastShadow(false);
	Canal->SetMobility(EComponentMobility::Movable);
	Lueur = CreateDefaultSubobject<UPointLightComponent>(TEXT("Lueur"));
	Lueur->SetupAttachment(RootComponent); Lueur->IntensityUnits = ELightUnits::Candelas; Lueur->Intensity = 0.f; Lueur->AttenuationRadius = 3000000.f; Lueur->CastShadows = false; Lueur->SetMobility(EComponentMobility::Movable);
}

void ANuages::BeginPlay()
{
	Super::BeginPlay();
	const FString Chemin = FPaths::Combine(IPluginManager::Get().FindPlugin(TEXT("Nuages"))->GetBaseDir(), TEXT("Donnees"), Depart + TEXT(".bin"));
	TSharedPtr<FNuageSimu, ESPMode::ThreadSafe> S = MakeShared<FNuageSimu, ESPMode::ThreadSafe>();
	if (!Image || !Glisse || !Bruit || !Matiere || !S->Charge(Chemin))
	{
		UE_LOG(LogNuages, Error, TEXT("Scene incomplete ou depart illisible : %s. Lance : python3 unreal/exporte.py %s"), *Chemin, *Depart);
		if (GEngine) GEngine->AddOnScreenDebugMessage(1, 30.f, FColor::Red, FString::Printf(TEXT("Nuages : il manque %s"), *Chemin));
		return;
	}
	Image->Init(S->N, S->N, S->Nz, PF_FloatRGBA); Glisse->Init(S->N / 2, S->N / 2, S->Nz / 2 * 2, PF_FloatRGBA); Bruit->Init(97, 97, 97, PF_FloatRGBA);
	S->Image = Image->GetResource(); S->ImageGlisse = Glisse->GetResource(); S->ImageBruit = Bruit->GetResource();

	const float Cote = S->N * S->Dx, Haut = S->Nz * S->Dx;
	Vue = UMaterialInstanceDynamic::Create(Matiere, this);
	Vue->SetVectorParameterValue(TEXT("Taille"), FLinearColor(Cote, Cote, Haut)); Vue->SetScalarParameterValue(TEXT("Bourgeons"), Bourgeons);
	Boite->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"))); Boite->SetMaterial(0, Vue);
	Boite->SetWorldScale3D(FVector(Cote, Cote, Haut)); Boite->SetWorldLocation(FVector(0., 0., Haut * 50.));      // le cube d'Unreal fait 1 m
	Ciel->SetLayerBottomAltitude(0.f); Ciel->SetLayerHeight(Haut / 1000.f);
	if (MatiereOmbre) { UMaterialInstanceDynamic* Ombre = UMaterialInstanceDynamic::Create(MatiereOmbre, this); Ombre->SetVectorParameterValue(TEXT("Taille"), FLinearColor(Cote, Cote, Haut)); Ciel->SetMaterial(Ombre); }
	Canal->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
	if (MatiereEclair) { VueEclair = UMaterialInstanceDynamic::Create(MatiereEclair, this); Canal->SetMaterial(0, VueEclair); }
	for (USoundBase* Fond : Fonds) Voix.Add(Fond ? UGameplayStatics::SpawnSound2D(this, Fond, .001f) : nullptr);
	Simu = S; Horloge = ChargeVue = 0.; Reserve = 0.f; Eclair = FNuageEclair(); EnRoute.Reset();
}

void ANuages::EndPlay(const EEndPlayReason::Type Raison)
{
	for (UAudioComponent* V : Voix) if (V) V->Stop();
	Voix.Reset();
	if (Simu) { ENQUEUE_RENDER_COMMAND(NuagesFin)([S = MoveTemp(Simu)](FRHICommandListImmediate&) {}); }      // la memoire de la carte se libere sur le fil de rendu
	Simu.Reset();
	Super::EndPlay(Raison);
}

void ANuages::Tick(float Duree)
{
	Super::Tick(Duree);
	if (!Simu) return;

	const FNuageSimu::FHeures H = Simu->Lis();
	const bool bVite = H.Apres < Formation * 60.;
	Horloge = bVite ? H.Apres : FMath::Min(Horloge + Duree * Vitesse, H.Apres);
	const float Tour = FMath::Frac(Horloge / FNuageSimu::Relais);
	Vue->SetScalarParameterValue(TEXT("Temps"), FMath::Fmod(GetWorld()->GetTimeSeconds(), 3600.));
	Vue->SetScalarParameterValue(TEXT("Relais"), FMath::Abs(2.f * Tour - 1.f));      // part du second jeu de bourgeons : nulle quand il repart de zero

	// Le soleil de la scene. Bas sur l'horizon il rougit ; dessous, il s'eteint
	FVector Soleil(-.424, .734, .530);
	for (TActorIterator<ADirectionalLight> L(GetWorld()); L; ++L) { Soleil = L->GetActorForwardVector() * -1.; break; }
	const float Air = 1.f / FMath::Max(float(Soleil.Z), .04f) - 1.89f, Jour = FMath::Clamp((float(Soleil.Z) + .06f) / .25f, 0.f, 1.f);
	Vue->SetVectorParameterValue(TEXT("Soleil"), FLinearColor(Soleil.X, Soleil.Y, Soleil.Z));
	Vue->SetVectorParameterValue(TEXT("CoulSoleil"), FLinearColor(13.f * FMath::Exp(-.03f * Air), 12.2f * FMath::Exp(-.08f * Air), 11.f * FMath::Exp(-.17f * Air)) * FMath::Clamp(float(Soleil.Z) * 20.f + 1.f, 0.f, 1.f));
	Vue->SetVectorParameterValue(TEXT("CoulCiel"), FLinearColor(.20f, .27f, .40f) * (.02f + .98f * Jour));
	if (GEngine && H.bArret) GEngine->AddOnScreenDebugMessage(1, 1.f, FColor::Red, TEXT("Nuages : calcul instable, arrete"));
	else if (GEngine && bVite) GEngine->AddOnScreenDebugMessage(1, .5f, FColor::White, FString::Printf(TEXT("Le nuage se forme : %.0f min sur %.0f"), H.Apres / 60., Formation));

	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const FVector Oeil = Camera ? Camera->GetCameraLocation() : FVector::ZeroVector;
	const double Eclos = H.Charge - ChargeVue; ChargeVue = H.Charge;
	Reserve = bVite ? 0.f : FMath::Min(Reserve + float(Eclos) * Eclairs / FMath::Max(Vitesse, 1.f), 3.f);      // meme rythme qu'un vrai orage, meme quand le temps est accelere
	if (Reserve >= 1.f && GetWorld()->GetTimeSeconds() - Eclair.Debut > .8) { Reserve -= 1.f; Frappe(Oeil, H.Foyer); }
	Foudre(bVite);
	Ecoute(Oeil, H.Sonde, Duree);

	const double Dx = Simu->Dx * 100.; const int32 N = Simu->N;
	const FIntVector Maille(FMath::FloorToInt32(Oeil.X / Dx) + N / 2, FMath::FloorToInt32(-Oeil.Y / Dx) + N / 2, FMath::Max(FMath::FloorToInt32(Oeil.Z / Dx), 0));
	ENQUEUE_RENDER_COMMAND(NuagesAvance)([S = Simu, Heure = Horloge, bVite, Maille, Vers = FVector3f(Soleil.X, -Soleil.Y, Soleil.Z)](FRHICommandListImmediate& RHICmdList) { S->Avance(RHICmdList, Heure, bVite, Maille, Vers); });
}

// ------------ Eclairs, comme dans visite.py. Longueurs en metres jusqu'aux derniers appels ------------
static FVector Hasard() { return FMath::VRand() * FMath::FRandRange(.5f, 2.2f); }

void ANuages::Branche(FVector P, const FVector& Vise, float Force, int32 Niveau, const FVector& Oeil, TArray<FTransform>& Segments) const
{
	const double Long = (Vise - P).Size(), Pas = FMath::Max(35., Long / 90.);
	for (int32 I = 0; I < 3. * Long / Pas && Segments.Num() < 1500; ++I)
	{
		const FVector Reste = Vise - P; const double L = Reste.Size();
		if (P.Z <= 0. || L < 1.) return;
		FVector D = (Reste / L + Hasard() * .55).GetSafeNormal(); FVector Q = L < Pas ? Vise : P + D * Pas; Q.Z = FMath::Max(Q.Z, 0.);
		const double Rayon = FMath::Max(.5, .0006 * ((P + Q) * .5 - Oeil / 100.).Size()) * FMath::Sqrt(Force);      // un vrai canal fait quelques centimetres : il doit rester visible de loin
		Segments.Emplace(FRotationMatrix::MakeFromZ(Q - P).ToQuat(), (P + Q) * 50., FVector(Rayon * 2., Rayon * 2., (Q - P).Size() * 1.03));
		P = Q;
		if (Niveau < 3 && FMath::FRand() < (Niveau ? .05f : .075f)) Branche(P, P + (D + Hasard() * .6).GetSafeNormal() * L * FMath::FRandRange(.12f, .4f), Force * .4f, Niveau + 1, Oeil, Segments);
	}
}

void ANuages::Frappe(const FVector& Oeil, FVector2D Foyer)
{
	const double Ici = GetWorld()->GetTimeSeconds();
	const bool bSol = FMath::FRand() < .4f, bPositif = bSol && FMath::FRand() < .1f;
	// Courant : 30 000 amperes en general, beaucoup plus parfois
	const float Gauss = FMath::Sqrt(-2.f * FMath::Loge(FMath::Max(FMath::FRand(), 1e-6f))) * FMath::Cos(2.f * UE_PI * FMath::FRand());
	const float Courant = FMath::Clamp(30.f * FMath::Exp(.65f * Gauss) * (bPositif ? 2.5f : 1.f), 5.f, 300.f);
	const FVector Origine(Foyer.X, Foyer.Y, FMath::FRandRange(4500.f, 7500.f));
	Eclair.Lieu = Origine * 100.; Eclair.Debut = Ici; Eclair.Force = FMath::Pow(Courant / 30.f, .8f);

	// Couleur : plus le courant est fort, plus le canal est chaud, du blanc dore au bleu violet. L'air mange ensuite le bleu avec la distance
	const float Chaud = FMath::Clamp(FMath::Loge(Courant / 8.f) / FMath::Loge(150.f / 8.f), 0.f, 1.f), Km = (Origine - Oeil / 100.).Size() / 1000.;
	const FLinearColor Teinte = Chaud < .45f ? FMath::Lerp(FLinearColor(1.f, .68f, .38f), FLinearColor(1.f, .93f, .90f), Chaud / .45f) : FMath::Lerp(FLinearColor(1.f, .93f, .90f), FLinearColor(.42f, .46f, 1.f), (Chaud - .45f) / .55f);
	Eclair.Couleur = Teinte * FLinearColor(FMath::Exp(-.004f * Km), FMath::Exp(-.008f * Km), FMath::Exp(-.015f * Km));

	Eclair.Coups.Reset(); float Quand = 0.f;
	for (int32 I = bPositif ? 1 : FMath::RandRange(2, 5); I > 0; --I) { Eclair.Coups.Add(FVector2f(Quand, FMath::FRandRange(.45f, 1.f))); Quand += FMath::FRandRange(.05f, .13f); }
	Canal->ClearInstances();
	if (bSol) { TArray<FTransform> Segments; Branche(Origine, FVector(Origine.X + FMath::FRandRange(-1500.f, 1500.f), Origine.Y + FMath::FRandRange(-1500.f, 1500.f), 0.), 1.f, 0, Oeil, Segments); Canal->AddInstances(Segments, false); }

	// Le tonnerre part du point le plus proche du canal et court a 340 m/s
	const FVector Proche(Origine.X, Origine.Y, bSol ? FMath::Clamp(Oeil.Z / 100., 0., Origine.Z) : Origine.Z);
	const float Distance = (Proche - Oeil / 100.).Size();
	FNuageTonnerre& T = EnRoute.AddDefaulted_GetRef(); T.Quand = Ici + Distance / 340.f; T.Lequel = (Distance < 1500.f ? 0 : Distance < 6000.f ? 3 : 6) + FMath::RandRange(0, 2); T.Ton = FMath::FRandRange(.92f, 1.08f);
	T.Volume = FMath::Clamp(Eclair.Force * 2500.f / (Distance + 1000.f), 0.f, 1.5f) * FMath::Clamp((25000.f - Distance) / 10000.f, 0.f, 1.f);      // au-dela de 25 km on ne l'entend plus
}

void ANuages::Foudre(bool bVite)
{
	const double Ici = GetWorld()->GetTimeSeconds(); float Eclat = 0.f;
	for (const FVector2f& C : Eclair.Coups) { const float T = Ici - Eclair.Debut - C.X; if (T >= 0.f) Eclat += C.Y * FMath::Exp(-T / .06f); }
	Eclat = Eclat < .01f ? 0.f : Eclat * Eclair.Force;
	const FVector M = Eclair.Lieu / 100.;
	Vue->SetVectorParameterValue(TEXT("EclairLieu"), FLinearColor(M.X, M.Y, M.Z)); Vue->SetVectorParameterValue(TEXT("EclairCouleur"), Eclair.Couleur * (120.f * Eclat));
	if (VueEclair) VueEclair->SetVectorParameterValue(TEXT("Couleur"), Eclair.Couleur * (400.f * Eclat));
	Canal->SetVisibility(Eclat > 0.f);
	Lueur->SetWorldLocation(FVector(Eclair.Lieu.X, Eclair.Lieu.Y, Eclair.Lieu.Z * .5)); Lueur->SetLightColor(Eclair.Couleur); Lueur->SetIntensity(4e7f * Eclat);
	for (int32 I = EnRoute.Num() - 1; I >= 0; --I)
	{
		if (Ici < EnRoute[I].Quand) continue;
		if (!bVite && Son > 0.f && Tonnerres.IsValidIndex(EnRoute[I].Lequel) && EnRoute[I].Volume > .01f) UGameplayStatics::PlaySound2D(this, Tonnerres[EnRoute[I].Lequel], EnRoute[I].Volume * Son, EnRoute[I].Ton);
		EnRoute.RemoveAt(I);
	}
}

/** Les boucles ont ete enregistrees a 20 m/s et 20 mm/h : on ne fait que doser. */
void ANuages::Ecoute(const FVector& Oeil, const FVector3f& Sonde, float Duree)
{
	const APawn* Joueur = UGameplayStatics::GetPlayerPawn(this, 0);
	const float Haut = FMath::Max(Oeil.Z / 100., 0.), Sol = 1.f / (1.f + FMath::Square(Haut / 250.f));      // on entend la pluie depuis le sol
	const float Vent = Sonde.X + (Joueur ? FMath::Min(float(Joueur->GetVelocity().Size()) * .0003f, 12.f) : 0.f);
	const float Cibles[4] = { FMath::Min(FMath::Pow(Vent / 20.f, 1.5f), 1.4f), FMath::Min(FMath::Pow(Sonde.Y / 20.f, .55f), 1.6f) * Sol, FMath::Min(FMath::Pow(Sonde.Z / 20.f, .6f), 1.6f) * Sol, FMath::Clamp((Vent - 25.f) / 25.f, 0.f, 1.f) };
	for (int32 I = 0; I < Voix.Num() && I < 4; ++I)
		if (Voix[I]) Voix[I]->SetVolumeMultiplier(FMath::Max(FMath::FInterpTo(Voix[I]->VolumeMultiplier, Cibles[I] * Son, Duree, 1.5f), .001f));
}
