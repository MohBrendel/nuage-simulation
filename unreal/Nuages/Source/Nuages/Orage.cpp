// Les eclairs, le tonnerre et le vent qu'on entend. Longueurs en metres jusqu'aux derniers appels.
#include "Simu.h"
#include "Son.h"

#include "Async/Async.h"
#include "Components/AudioComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "Camera/PlayerCameraManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundWaveProcedural.h"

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
	Moteur = std::make_shared<NuagesSon::FMoteur>(uint32(FMath::Rand()) + 1u); auto Lit = [](const FString& Nom) { return NuagesSon::Charge(TCHAR_TO_UTF8(*FPaths::ConvertRelativePathToFull(FPaths::Combine(NuagesDonnees(), TEXT("son_") + Nom + TEXT(".wav"))))); };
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
