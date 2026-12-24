#include "Nuages.h"

#include "Components/VolumetricCloudComponent.h"
#include "Engine/Engine.h"
#include "Engine/TextureRenderTargetVolume.h"
#include "GameFramework/FloatingPawnMovement.h"
#include "GameFramework/Pawn.h"
#include "GlobalShader.h"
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
#include "RenderingThread.h"
#include "ShaderCore.h"
#include "ShaderParameterStruct.h"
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
enum class ENoyau : int32 { CONDENSE, ETAPE, DIVERGE, LISSE, DESCEND, MONTE, CORRIGE, ZERO, PLUIE, VITESSE, ECHANGES, FREINE, TOURNE, RENOUVELLE, DECALE, GLISSE, MOYENNE, AJOUTE, MONTRE, BRUIT, NOMBRE };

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
	enum { ETAT, ETAT_A, ETAT_B, EAU, PROF, PHI, RHS, NIV, SURF, COMPTE, VMAX, NB_TAMPONS };
	struct FNiveau { int32 M, Mz, Ici, Prof, Sol; float HMax; };
	struct FOperation { ENoyau Noyau; int32 Lu, Ecrit; FIntVector Groupes; double Cout; FReglages P; };
	struct FHeures { double Avant = 0., Apres = 0.; int32 Cible = 0; bool bArret = false; };      // instants des deux images ; Cible : celle d'Apres

	int32 N = 0, Nz = 0, Mer = 0, Frotte = 0, TaillePression = 0;
	float Dx = 0.f, Corio = 0.f, Vmax = 0.f;
	TArray<FNiveau> Niveaux;
	TArray<float> Etat0, Prof0, Niv0, Surf0, Bruit0;
	FTextureResource* Images[2] = {};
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
	void Avance(FRHICommandListImmediate& RHICmdList, double Horloge, bool bVite)
	{
		if (Heures.bArret) return;
		FRDGBuilder G(RHICmdList);
		if (!Tampons[ETAT]) Prepare(G);
		if (bAttend && Lecture->IsReady())
		{
			Vmax = *static_cast<const float*>(Lecture->Lock(sizeof(float))); Lecture->Unlock(); bAttend = false;
			if (!FMath::IsFinite(Vmax)) { UE_LOG(LogNuages, Error, TEXT("Calcul instable a %.0f s : nuages figes."), Heure); FScopeLock Verrou(&Acces); Heures.bArret = true; }
		}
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
		if (bEnCours && Fait == Operations.Num()) { Swap(Tampons[ETAT], Tampons[ETAT_A]); Heure += Base.p_dt; }
		G.Execute();
	}

private:
	FReglages Base;
	TRefCountPtr<FRDGPooledBuffer> Tampons[NB_TAMPONS];
	TUniquePtr<FRHIGPUBufferReadback> Lecture;
	TArray<FOperation> Operations;
	int32 Fait = 0;
	double CoutTotal = 0., CoutFait = 0., Heure = 0.;
	float Pression = 0.f;
	bool bAttend = false;
	FHeures Heures;
	mutable FCriticalSection Acces;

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
		Cree(EAU, 2 * N * N * Nz, nullptr); Cree(PHI, TaillePression, nullptr); Cree(RHS, TaillePression, nullptr); Cree(COMPTE, 4 * N * N, nullptr); Cree(VMAX, 1, nullptr);
		Lecture = MakeUnique<FRHIGPUBufferReadback>(TEXT("NuagesVent"));

		FRDGBufferRef B = G.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(float), Bruit0.Num()), TEXT("NuagesBruit"));
		G.QueueBufferUpload(B, Bruit0.GetData(), 4ull * Bruit0.Num());
		Dessine(G, ENoyau::BRUIT, FIntVector(97), ImageBruit, B);
		Montre(G, 0); Montre(G, 1);
		for (TArray<float>* A : { &Etat0, &Prof0, &Niv0, &Surf0, &Bruit0 }) A->Empty();
	}

	void Montre(FRDGBuilder& G, int32 Laquelle) { Dessine(G, ENoyau::MONTRE, FIntVector(N, N, Nz), Images[Laquelle], G.RegisterExternalBuffer(Tampons[ETAT])); }

	// Par une texture intermediaire : celles que lit le materiau n'ont alors besoin d'aucune option particuliere
	void Dessine(FRDGBuilder& G, ENoyau Noyau, FIntVector Taille, FTextureResource* Vers, FRDGBufferRef Lu)
	{
		FRDGTextureRef T = G.CreateTexture(FRDGTextureDesc::Create3D(Taille, PF_FloatRGBA, FClearValueBinding::None, TexCreate_UAV | TexCreate_ShaderResource), TEXT("NuagesImage"));
		FReglages* P = G.AllocParameters<FReglages>(); *P = Base; P->b_s = G.CreateUAV(Lu); P->image = G.CreateUAV(T);
		P->b_eau = G.CreateUAV(G.RegisterExternalBuffer(Tampons[EAU])); P->b_prof = G.CreateUAV(G.RegisterExternalBuffer(Tampons[PROF]));
		Lance(G, Noyau, P, FIntVector(FMath::DivideAndRoundUp(Taille.X, 4), FMath::DivideAndRoundUp(Taille.Y, 4), FMath::DivideAndRoundUp(Taille.Z, 4)));
		FRHICopyTextureInfo Copie; Copie.Size = Taille;
		AddCopyTexturePass(G, T, RegisterExternalTexture(G, Vers->TextureRHI, TEXT("NuagesVue")), Copie);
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
		if (O.Noyau == ENoyau::VITESSE) AddClearUAVPass(G, P->b_vmax, 0u);
		Lance(G, O.Noyau, P, O.Groupes);
		if (O.Noyau == ENoyau::VITESSE && !bAttend) { AddEnqueueCopyPass(G, Lecture.Get(), G.RegisterExternalBuffer(Tampons[VMAX]), sizeof(float)); bAttend = true; }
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
		Ajoute(ENoyau::CONDENSE, ETAT_A); Ajoute(ENoyau::PLUIE, ETAT_A); Ajoute(ENoyau::CONDENSE, ETAT_A); Ajoute(ENoyau::VITESSE, ETAT_A);
	}
};

ANuages::ANuages()
{
	PrimaryActorTick.bCanEverTick = true;
	Ciel = CreateDefaultSubobject<UVolumetricCloudComponent>(TEXT("Ciel"));
	RootComponent = Ciel;
}

void ANuages::BeginPlay()
{
	Super::BeginPlay();
	const FString Chemin = FPaths::Combine(IPluginManager::Get().FindPlugin(TEXT("Nuages"))->GetBaseDir(), TEXT("Donnees"), Depart + TEXT(".bin"));
	TSharedPtr<FNuageSimu, ESPMode::ThreadSafe> S = MakeShared<FNuageSimu, ESPMode::ThreadSafe>();
	if (!ImageA || !ImageB || !Bruit || !Matiere || !S->Charge(Chemin))
	{
		UE_LOG(LogNuages, Error, TEXT("Scene incomplete ou depart illisible : %s. Lance : python3 unreal/exporte.py %s"), *Chemin, *Depart);
		if (GEngine) GEngine->AddOnScreenDebugMessage(1, 30.f, FColor::Red, FString::Printf(TEXT("Nuages : il manque %s"), *Chemin));
		return;
	}
	ImageA->Init(S->N, S->N, S->Nz, PF_FloatRGBA); ImageB->Init(S->N, S->N, S->Nz, PF_FloatRGBA); Bruit->Init(97, 97, 97, PF_FloatRGBA);
	S->Images[0] = ImageA->GetResource(); S->Images[1] = ImageB->GetResource(); S->ImageBruit = Bruit->GetResource();

	const float Haut = S->Nz * S->Dx;
	Vue = UMaterialInstanceDynamic::Create(Matiere, this);
	Vue->SetScalarParameterValue(TEXT("Cote"), S->N * S->Dx); Vue->SetScalarParameterValue(TEXT("Haut"), Haut); Vue->SetScalarParameterValue(TEXT("Maille"), S->Dx);
	Ciel->SetLayerBottomAltitude(0.f); Ciel->SetLayerHeight(Haut / 1000.f); Ciel->SetTracingMaxDistance(60.f); Ciel->SetViewSampleCountScale(2.f); Ciel->SetShadowTracingDistance(5.f);
	Ciel->SetMaterial(Vue);
	Simu = S; Horloge = 0.;
}

void ANuages::EndPlay(const EEndPlayReason::Type Raison)
{
	if (Simu) { ENQUEUE_RENDER_COMMAND(NuagesFin)([S = MoveTemp(Simu)](FRHICommandListImmediate&) {}); }      // la memoire de la carte se libere sur le fil de rendu
	Simu.Reset();
	Super::EndPlay(Raison);
}

void ANuages::Tick(float Duree)
{
	Super::Tick(Duree);
	if (APawn* Joueur = UGameplayStatics::GetPlayerPawn(this, 0))
		if (UFloatingPawnMovement* Vol = Joueur->FindComponentByClass<UFloatingPawnMovement>()) { Vol->MaxSpeed = VitesseVol * 100.f; Vol->Acceleration = Vol->Deceleration = VitesseVol * 200.f; }
	if (!Simu) return;

	const FNuageSimu::FHeures H = Simu->Lis();
	const bool bVite = H.Apres < Formation * 60.;
	Horloge = bVite ? H.Apres : FMath::Min(Horloge + Duree * Vitesse, H.Apres);
	const float F = H.Apres > H.Avant ? FMath::Clamp((Horloge - H.Avant) / (H.Apres - H.Avant), 0., 1.) : 1.f;
	Vue->SetScalarParameterValue(TEXT("PartB"), H.Cible ? F : 1.f - F);
	if (GEngine && H.bArret) GEngine->AddOnScreenDebugMessage(1, 1.f, FColor::Red, TEXT("Nuages : calcul instable, arrete"));
	else if (GEngine && bVite) GEngine->AddOnScreenDebugMessage(1, .5f, FColor::White, FString::Printf(TEXT("Le nuage se forme : %.0f min sur %.0f"), H.Apres / 60., Formation));
	ENQUEUE_RENDER_COMMAND(NuagesAvance)([S = Simu, Heure = Horloge, bVite](FRHICommandListImmediate& RHICmdList) { S->Avance(RHICmdList, Heure, bVite); });
}
