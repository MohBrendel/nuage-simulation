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

/** Ce qu'un eclair demande de calcul, fait a part pour ne pas figer l'image : sa forme (Foudre.h) et son tonnerre (Son.h). Chemins : quand chaque bout apparait, de 0 a 1. */
struct FNuageClaque { TArray<FTransform> Bouts[3]; TArray<float> Chemins[3]; NuagesFoudre::FPhenomene P; std::vector<float> Son; double Debut = 0.; };

static NuagesFoudre::FPoint Point(const FVector& V) { return { float(V.X), float(V.Y), float(V.Z) }; }
static FLinearColor Peinture(NuagesFoudre::FCouleur C) { return FLinearColor(C.R, C.V, C.B); }

/** Prepare un eclair. Genre : NuagesFoudre::EGenre ; -1, ce qu'un orage ordinaire ferait. */
void ANuages::Frappe(const FVector& Oeil, FVector2D Foyer, int32 Genre)
{
	using namespace NuagesFoudre;
	if (Genre < 0) { const float De = FMath::FRand(); Genre = De < .36f ? SOL : De < .40f ? POSITIF : De < .77f ? DEDANS : De < .89f ? NAPPE : De < .95f ? AIR : ARAIGNEE; }
	const bool bPositif = Genre == POSITIF; const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0); const FRotator Tete = Camera ? Camera->GetCameraRotation() : FRotator::ZeroRotator;
	// Courant : 30 000 amperes en general, beaucoup plus parfois
	const float Gauss = FMath::Sqrt(-2.f * FMath::Loge(FMath::Max(FMath::FRand(), 1e-6f))) * FMath::Cos(2.f * UE_PI * FMath::FRand());
	const float Courant = FMath::Clamp(30.f * FMath::Exp(.65f * Gauss) * (bPositif ? 2.5f : 1.f), 5.f, 300.f);
	const float Bas = Etage.Y > 0.f ? Etage.X : 1500.f, Dessus = Etage.Y > 0.f ? FMath::Max(Etage.Y, Bas + 1500.f) : 9000.f;
	FVector Origine(Foyer.X, Foyer.Y, FMath::Lerp(Bas, Dessus, FMath::FRandRange(.4f, .7f))); if (Genre == BOULE) { const FVector Devant = FRotator(0., Tete.Yaw, 0.).Vector(); Origine = Oeil / 100. + Devant * 11. - FVector(0., 0., .6); }
	// Dans le nuage le canal court surtout a plat, sur des kilometres ; vers le sol, il descend jusqu'a la base
	const FVector Vise(FMath::FRandRange(-5000.f, 5000.f), FMath::FRandRange(-5000.f, 5000.f), FMath::FRandRange(-1200.f, 2000.f)); const bool bTombe = Genre >= SOL && Genre <= CIEL_BLEU;
	Prochain = FNuageEclair(); Prochain.Genre = Genre; Prochain.Bout = (bTombe ? FVector(Origine.X + Vise.X * .3, Origine.Y + Vise.Y * .3, Bas) : Origine + Vise) * 100.; Prochain.Lieu = Origine * 100.; Prochain.Force = FMath::Pow(Courant / 30.f, .8f);

	// Couleur : un courant faible donne un blanc dore, un courant fort un bleu violet, celui de l'azote ionise. L'air mange ensuite le bleu : un orage lointain est orange
	const float Chaud = FMath::Clamp(FMath::Loge(Courant / 8.f) / FMath::Loge(150.f / 8.f), 0.f, 1.f), Km = (Origine - Oeil / 100.).Size() / 1000.;
	const FLinearColor Teinte = Chaud < .4f ? FMath::Lerp(FLinearColor(1.f, .74f, .56f), FLinearColor(.80f, .72f, 1.f), Chaud / .4f) : FMath::Lerp(FLinearColor(.80f, .72f, 1.f), FLinearColor(.38f, .42f, 1.f), (Chaud - .4f) / .6f);
	const FLinearColor Air_(FMath::Exp(-.016f * Km), FMath::Exp(-.024f * Km), FMath::Exp(-.043f * Km)); Prochain.Couleur = Teinte * Air_; Prochain.Froid = FLinearColor(1.f, .34f, .30f) * Air_;
	// Au-dessus d'un gros eclair positif, la nuit, le haut de l'atmosphere s'allume parfois
	if (bPositif && HautSoleil < -8.f && Courant > 60.f && FMath::FRand() < .6f) Suite = Courant > 150.f ? ELFE : FMath::FRand() < .25f ? HALO : FARFADET;

	const uint32 Graine = uint32(FMath::Rand()) + 1u;
	Prepare = Async(EAsyncExecution::ThreadPool, [Origine, Vise, Genre, Bas, Dessus, Graine, Oreille = Oeil / 100., Regarde = FMath::DegreesToRadians(float(Tete.Yaw)), Force = Prochain.Force, Sons = Tonnerres]() -> TSharedPtr<FNuageClaque, ESPMode::ThreadSafe>
	{
		TSharedPtr<FNuageClaque, ESPMode::ThreadSafe> R = MakeShared<FNuageClaque, ESPMode::ThreadSafe>(); R->P = Compose(EGenre(Genre), Point(Origine), Bas, Dessus, Graine); std::vector<FBout> Bouts = R->P.Bouts;
		for (const FBout& B : Bouts)
		{
			const FVector P(B.A.X, B.A.Y, B.A.Z), Q(B.B.X, B.B.Y, B.B.Z); const double L = (Q - P).Size(); if (L < .01) continue;
			const int32 Rang = B.bTronc ? 0 : B.Eclat > .19f ? 1 : 2; const double Rayon = FMath::Max(Genre == BOULE ? .07 : .25, .0006 * ((P + Q) * .5 - Oreille).Size()) * (Rang == 0 ? 1. : Rang == 1 ? .62 : .40);      // un vrai canal fait quelques centimetres : il doit rester visible de loin
			R->Bouts[Rang].Emplace(FRotationMatrix::MakeFromZ(Q - P).ToQuat(), (P + Q) * 50., FVector(Rayon * 2., Rayon * 2., L * 1.04)); R->Chemins[Rang].Add(B.Chemin);
		}
		if (R->P.bMuet) return R;
		// Le tonnerre roule surtout le long du canal cache dans le nuage, bien plus long que celui qu'on voit
		const std::vector<FBout> Cache = NuagesFoudre::Claque(Point(Origine), Point(Vise), false, 5.f, Graine + 9u, 500); Bouts.insert(Bouts.end(), Cache.begin(), Cache.end());
		double Pres = 1e9; for (const FBout& B : Bouts) Pres = FMath::Min(Pres, (FVector(B.B.X, B.B.Y, B.B.Z) - Oreille).Size());
		FHasard H(Graine + 3u); std::vector<std::pair<float, float>> Coups; float Quand = 0.f; for (int I = R->P.Coups > 0 ? R->P.Coups : 2 + int(H.Un() * 4.f); I > 0; --I) { Coups.push_back({ Quand, Coups.empty() ? 1.f : H.Entre(.45f, .9f) }); Quand += H.Entre(.04f, .11f); }
		if (Pres < NuagesSon::PORTEE && Sons) R->Son = NuagesSon::Tonnerre(Bouts, Point(Oreille), Regarde, Coups, Force * R->P.Force, *Sons, Graine, R->Debut);
		return R;
	});
}

void ANuages::Foudre(bool bVite)
{
	using namespace NuagesFoudre; const double Ici = GetWorld()->GetTimeSeconds();
	if (Prepare.IsValid() && Prepare.IsReady())
	{
		Claque = Prepare.Get(); Prepare.Reset(); const FPhenomene& P = Claque->P; Eclair = Prochain; Eclair.Debut = Ici; Eclair.Montee = P.Montee; Eclair.Tenue = P.Tenue; Eclair.Rayon = P.Rayon; Eclair.Epais = P.Epais; Eclair.bPropre = P.bPropre; Eclair.Force = P.bPropre ? P.Force : Eclair.Force * P.Force;
		if (P.bPropre) { Eclair.Couleur = Eclair.Froid = Peinture(P.Haut); Eclair.Bas = Peinture(P.Bas); }
		float Quand = 0.f; for (int32 I = P.Coups > 0 ? P.Coups : FMath::RandRange(2, 5); I > 0; --I) { Eclair.Coups.Add(FVector2f(Quand, Eclair.Coups.Num() ? FMath::FRandRange(.45f, .9f) : 1.f)); Quand += FMath::FRandRange(.04f, .11f); }
		for (int32 I = 0; I < 3; ++I) { Canal[I]->ClearInstances(); Poses[I] = 0; }
		if (!bVite && Moteur && !Claque->Son.empty()) Moteur->Ajoute(MoveTemp(Claque->Son), Claque->Debut);
	}
	const float Age = Ici - Eclair.Debut, Pousse = Eclair.Montee > 0.f ? FMath::Clamp(Age / Eclair.Montee, 0.f, 1.f) : 1.f;
	if (Claque) for (int32 I = 0; I < 3; ++I)                          // le canal pousse : ses bouts sont ranges dans l'ordre
	{
		const int32 De = Poses[I]; while (Poses[I] < Claque->Chemins[I].Num() && Claque->Chemins[I][Poses[I]] <= Pousse) ++Poses[I];
		if (Poses[I] > De) { TArray<FTransform> Neufs(Claque->Bouts[I].GetData() + De, Poses[I] - De); Canal[I]->AddInstances(Neufs, false); }
	}
	// Chaque decharge rallume le tronc, puis il s'eteint et rougit en se refroidissant : l'azote ionise laisse place a l'hydrogene de la vapeur. Les branches ne brillent qu'a la premiere
	float Eclat = 0.f, Autres = 0.f, Chaleur = 0.f;
	for (int32 I = 0; I < Eclair.Coups.Num(); ++I)
	{
		const float T = Age - Eclair.Coups[I].X, P = Eclair.Coups[I].Y, U = FMath::Max(T - Eclair.Montee, 0.f); if (T < 0.f) continue;
		const float E = P * (Eclair.Tenue > 0.f ? FMath::Exp(-U / Eclair.Tenue) : .8f * FMath::Exp(-U / .045f) + .2f * FMath::Exp(-U / .16f)); Eclat += E; Chaleur = FMath::Max(Chaleur, FMath::Exp(-U / FMath::Max(.07f, .6f * Eclair.Tenue))); if (I == 0) Autres = Eclair.bPropre || Eclair.Genre == ARAIGNEE ? E : P * FMath::Exp(-U / .05f);
	}
	Eclat = Eclat < .01f ? 0.f : Eclat * Eclair.Force; Autres = Autres < .01f ? 0.f : Autres * Eclair.Force; const FLinearColor Teinte = FMath::Lerp(Eclair.Froid, Eclair.Couleur, FMath::SmoothStep(.05f, .65f, Chaleur));
	const bool bBoule = Eclair.Genre == BOULE, bHaut = Eclair.Genre >= FARFADET; const FVector M = Eclair.Lieu / 100., B = Eclair.Bout / 100., Marche = bBoule ? FVector::CrossProduct(FVector::UpVector, (M - OeilAvant / 100.).GetSafeNormal()) * 50. * Age : FVector::ZeroVector;
	const FLinearColor Lumiere = Teinte * (bBoule || bHaut ? 0.f : 120.f * Eclat);
	Regard.EclairBout = FVector3f(B.X, B.Y, B.Z); Regard.EclairLieu = FVector3f(M.X, M.Y, M.Z); Regard.EclairCouleur = FVector3f(Lumiere.R, Lumiere.G, Lumiere.B);
	const float Forces[3] = { 400.f * Eclat, 130.f * Autres, 38.f * Autres };
	for (int32 I = 0; I < 3; ++I) { if (VueEclair[I]) VueEclair[I]->SetVectorParameterValue(TEXT("Couleur"), (Eclair.bPropre && I > 0 ? Eclair.Bas : Teinte) * Forces[I]); Canal[I]->SetWorldLocation(Marche); Canal[I]->SetVisibility(Forces[I] > 0.f && Regard.bNuage); }
	Lueur->SetWorldLocation(bBoule ? Eclair.Lieu + Marche : FVector(Eclair.Lieu.X, Eclair.Lieu.Y, Eclair.Lieu.Z * .5)); Lueur->SetLightColor(Teinte); Lueur->SetIntensity(bHaut ? 0.f : (bBoule ? 3e3f : 4e7f) * Eclat);
	if (VueNuit)                                                      // halo et elfe : une nappe d'air qui s'allume a 85 km, dessinee par Ciel.ush
	{
		const FVector Vers = (M - OeilAvant / 100.) / 1000.; const FLinearColor L = Eclair.Couleur * (.25f * Eclat);
		VueNuit->SetVectorParameterValue(TEXT("NappeOu"), FLinearColor(Vers.X, Vers.Y, 85.f - OeilAvant.Z * 1e-5f)); VueNuit->SetVectorParameterValue(TEXT("NappeTeinte"), L);
		VueNuit->SetScalarParameterValue(TEXT("NappeRayon"), Eclat > 0.f ? Eclair.Rayon * .001f * (Eclair.Epais > 0.f ? FMath::Min(Age / .3f, 1.f) : 1.f) : 0.f); VueNuit->SetScalarParameterValue(TEXT("NappeEpais"), Eclair.Epais * .001f);
	}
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
void ANuages::Ecoute(const FVector& Oeil, const FVector4f& Sonde, const FVector3f& Tombe, const float* Autour, const FVector2f& Cap)
{
	if (!Moteur || !Simu) return;
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0); float Eau = 0.f; const float Bas = bTerre ? Terrain(Oeil.X / 100., Oeil.Y / 100., Eau) : 0.f, Haut = FMath::Max(float(Oeil.Z / 100.) - Bas, 0.f), Sol = 1.f / (1.f + FMath::Square(Haut / 250.f));      // on entend la pluie depuis le sol
	NuagesSon::FReglages R; R.Ici = Sonde.X + FMath::Min(Simu->Scene.Vent, 10.f); R.Cap = FMath::Atan2(Cap.Y, Cap.X); for (int32 I = 0; I < 8; ++I) R.Autour[I] = Autour[I];
	R.Regard = Camera ? FMath::DegreesToRadians(float(Camera->GetCameraRotation().Yaw)) : 0.f; R.Hauteur = Haut; R.Terre = Simu->Mer || Eau > .5f ? 0.f : 1.f;
	// L'averse s'entend du sol qu'elle frappe, et en vol quand on est dedans. La neige, elle, ne fait pas de bruit : elle etouffe celui des autres
	auto Fort = [Sol](float Dessous, float Ici, float Puissance) { return FMath::Min(FMath::Pow(FMath::Max(Dessous * Sol, .6f * Ici) / 20.f, Puissance), 1.6f) * .4f; };
	R.Pluie = Fort(Sonde.Y, Tombe.X, .55f); R.Grele = Fort(Sonde.Z, Tombe.Y, .6f); R.Neige = Simu->Mer ? 0.f : 1.f - FMath::SmoothStep(-350.f, 150.f, Regard.Sol.X); R.Volume = Son; Moteur->Regle(R);      // boucles enregistrees a 20 mm/h
}
