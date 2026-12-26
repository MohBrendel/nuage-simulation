// Le soleil, la lune, les saisons, et ce que la pluie doit savoir de la camera.
#include "Simu.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/LightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"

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
	for (UMaterialInstanceDynamic* V : { Vue.Get(), VueOmbre.Get(), VueSol.Get() }) if (V) { V->SetVectorParameterValue(TEXT("Soleil"), FLinearColor(Vers.X, Vers.Y, Vers.Z)); V->SetVectorParameterValue(TEXT("Derive"), FLinearColor(Horloge * R.Vent, 0.f, 0.f)); }
	const FLinearColor Bas = Direct(800.f), Dessus = Direct(11000.f); Vue->SetVectorParameterValue(TEXT("CoulSoleil"), Bas); Vue->SetVectorParameterValue(TEXT("CoulCiel"), Voile);
	Regard.Soleil = FVector3f(Vers.X, Vers.Y, Vers.Z); Regard.Derive = FVector3f(Horloge * R.Vent, 0.f, 0.f); Regard.CoulSoleil = FVector3f(Bas.R, Bas.G, Bas.B); Regard.CoulHaut = FVector3f(Dessus.R, Dessus.G, Dessus.B); Regard.CoulCiel = FVector3f(Voile.R, Voile.G, Voile.B);
	if (VueNuit) { Voute->SetVisibility(Nuit > 0.f); Voute->SetWorldLocation(Oeil); VueNuit->SetScalarParameterValue(TEXT("Nuit"), Nuit); VueNuit->SetVectorParameterValue(TEXT("Lune"), FLinearColor(Lune.X, Lune.Y, Lune.Z)); }
	return Vers;
}

/** Lumieres toutes pretes, reglees sur la direction du regard : midi, matin, contre-jour, couchant, crepuscule, nuit. */
void ANuages::Lumiere(int32 Laquelle)
{
	static const float Haut[6] = { 58.f, 14.f, 16.f, 3.5f, -4.5f, -25.f }, Cote[6] = { 150.f, 100.f, 12.f, 140.f, 20.f, 160.f }; const int32 I = FMath::Clamp(Laquelle, 0, 5);
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0); bJournee = false; HautSoleil = Haut[I]; CapSoleil = FMath::Fmod((Camera ? float(Camera->GetCameraRotation().Yaw) : 0.f) + Cote[I] + 720.f, 360.f);
}

/** Fait passer les heures et les jours. X va vers le nord, Y vers l'est. Meteo : secondes que le nuage vient de vivre. */
void ANuages::Tourne(float Duree, double Meteo)
{
	const float Degres = Simu->Scene.T00 - .004f * Simu->Scene.Base - 273.15f; auto Limite = [](float C) { return C / .0065f - 900.f; };      // C au niveau de la mer ; la neige tient bien plus bas que l'altitude ou il gele
	Regard.Ecart = 0.f; Regard.Sol = FVector4f(FMath::Min(Limite(Degres), 2350.f), 0.f, 0.f, Mouille);
	if (bJournee)
	{
		const float Heures = Vitesse < .5f ? 0.f : DureeJour < 60.f ? Duree * 24.f / (60.f * DureeJour) : float(Meteo / 3600.);
		Heure = FMath::Fmod(Heure + Heures + 24.f, 24.f); if (DureeSaison > 0.f) JourAnnee = FMath::Fmod(JourAnnee + Heures / 24.f * 91.3f / DureeSaison + 365.f, 365.f);
		const float Lat = FMath::DegreesToRadians(Latitude), Decl = FMath::DegreesToRadians(-23.44f * FMath::Cos(2.f * UE_PI * (JourAnnee + 10.f) / 365.f)), Angle = FMath::DegreesToRadians(15.f * (Heure - 12.f));
		HautSoleil = FMath::RadiansToDegrees(FMath::Asin(FMath::Sin(Lat) * FMath::Sin(Decl) + FMath::Cos(Lat) * FMath::Cos(Decl) * FMath::Cos(Angle)));
		CapSoleil = FMath::RadiansToDegrees(FMath::Atan2(-FMath::Cos(Decl) * FMath::Sin(Angle), FMath::Sin(Decl) * FMath::Cos(Lat) - FMath::Cos(Decl) * FMath::Sin(Lat) * FMath::Cos(Angle))); if (CapSoleil < 0.f) CapSoleil += 360.f;
		// Chaque scene est prise au plus chaud de l'annee ; l'hiver enleve 22 degres a 45 degres de latitude, rien a l'equateur. Au sud, tout se decale de six mois
		const float Jour = FMath::Fmod(JourAnnee + (Latitude < 0.f ? 182.5f : 0.f), 365.f), Large = FMath::Abs(Latitude), Climat = FMath::SmoothStep(25.f, 38.f, Large);
		Regard.Ecart = .25f * Large * (FMath::Cos(2.f * UE_PI * (Jour - 205.f) / 365.f) - 1.f);
		Regard.Sol = FVector4f(Limite(Degres + Regard.Ecart), Climat * FMath::Exp(-FMath::Square((Jour - 298.f) / 24.f)), Climat * FMath::Max(FMath::SmoothStep(318.f, 345.f, Jour), 1.f - FMath::SmoothStep(85.f, 115.f, Jour)), Mouille);
	}
	Regard.Sol.X = FMath::Lerp(SolBlanc > 0.f ? FMath::Min(Regard.Sol.X, 650.f) : Regard.Sol.X, FMath::Min(Regard.Sol.X, -500.f), SolBlanc);      // ce qui vient de tomber blanchit le sol, plaque par plaque
	if (VueSol) { VueSol->SetScalarParameterValue(TEXT("Neige"), Regard.Sol.X); VueSol->SetScalarParameterValue(TEXT("Automne"), Regard.Sol.Y); VueSol->SetScalarParameterValue(TEXT("Hiver"), Regard.Sol.Z); VueSol->SetScalarParameterValue(TEXT("Mouille"), Mouille); VueSol->SetScalarParameterValue(TEXT("Houle"), FMath::Clamp(VentIci, 7.f, 45.f)); }
}

/** Un corps que le vent pousse, d'equilibre neutre comme un drone : trainee en carre de la vitesse de l'air, reglee sur 40 m/s de chute libre. Il part doucement dans une brise et violemment dans une tornade. Va, Air, Sol : m/s ; bPose : il touche le sol, qui le retient de 4 m/s2, donc jusqu'a 90 km/h de vent. */
FVector NuagesPousse(FVector Va, const FVector& Air, const FVector& Sol, bool bPose, double Pas)
{
	const FVector Reste = Air - Va; const double K = 9.81 / 1600. * Reste.Size() * Pas; Va = Va + Reste * (K / (1. + K)); if (!bPose) return Va;
	const FVector Glisse_(Va.X - Sol.X, Va.Y - Sol.Y, 0.); const FVector Garde = Glisse_ * FMath::Max(1. - 4. * Pas / FMath::Max(Glisse_.Size(), 1e-6), 0.); return FVector(Sol.X + Garde.X, Sol.Y + Garde.Y, FMath::Max(Va.Z, 0.));
}

/** La camera dans le vent calcule la ou elle est. Les rafales plus petites que les mailles sont ajoutees ici, dans le meme rapport au vent. Rend sa vitesse (m/s) ; Pas : secondes de meteo. */
FVector ANuages::Emporte(float Duree, double Pas, const FVector& Air, const FVector& Sol, APawn* Joueur)
{
	const bool bVent = bEmporte && Pas > 0.; if (!bEmporte) Elan = Sol; FRotator Tremble = FRotator::ZeroRotator;
	if (bVent)
	{
		VentSenti = VentSenti + (Air - VentSenti) * FMath::Min(2.f * Duree, 1.f); const double V = VentSenti.Size(); Bouffee = FMath::Fmod(Bouffee + Duree * FMath::Clamp(float(V) / 25.f, .1f, 2.f), 4096.f);
		auto Bruit_ = [this](float Vite, float Ou) { return FMath::PerlinNoise1D(Bouffee * Vite + Ou); }; auto Coup = [&](float Ou) { return Bruit_(3.1f, Ou) + .5f * Bruit_(8.7f, Ou + 9.3f); };
		const FVector Ou = Joueur->GetActorLocation() / 100.; float Eau; const bool bPose = Ou.Z - (bTerre ? Terrain(Ou.X, Ou.Y, Eau) : 0.f) < 4.;
		Elan = NuagesPousse(Elan, VentSenti + FVector(Bruit_(1.f, 11.7f), Bruit_(1.f, 47.1f), bPose ? 0. : .6 * Bruit_(1.f, 83.9f)) * (.6 * V), Sol, bPose, Pas);
		const float Force = FMath::Min(float((FMath::Square((VentSenti - Elan).Size()) + .15 * V * V) / 1600.), 1.5f); Tremble = FRotator(3.f * Force * Coup(21.3f), 3.f * Force * Coup(35.9f), 7.f * Force * Coup(62.7f));      // la pression du vent : rien dans une brise, quelques degres dans une tempete
	}
	if (AController* C = Joueur->GetController(); C && (bVent || Secousse.Roll != 0.)) { const FRotator A = C->GetControlRotation(); C->SetControlRotation(FRotator(A.Pitch - Secousse.Pitch + Tremble.Pitch, A.Yaw - Secousse.Yaw + Tremble.Yaw, Tremble.Roll)); }
	Secousse = Tremble; return bVent ? Elan : Sol;
}

/** Ce que Pluie.usf doit savoir de la camera et du vent, et le sol qui se mouille puis seche. La pluie tombe toujours en temps reel, meme si le nuage est accelere. */
void ANuages::Goutte(float Duree, const FVector& Oeil, const FVector4f& Sonde, const FVector3f& Tombe, const FVector3f& Cap)
{
	const double Ici = GetWorld()->GetTimeSeconds(); const FVector Pas = (Oeil - OeilAvant) / 100. - PorteVu; OeilAvant = Oeil; PorteVu = Porte;
	const FVector Seul = Duree > 0.f && Pas.Size() < 3000. * Duree ? Pas / Duree + Elan : Elan; Regard.Bouge = FVector3f(Seul.X, Seul.Y, Seul.Z);      // les gouttes tombent en temps reel : Elan est en m/s, meme quand le temps est accelere
	const float Suit = FMath::Min(Duree, 1.f); Regard.Vent = FVector2f(FMath::Lerp(Regard.Vent.X, Cap.X + Simu->Scene.Vent, Suit), FMath::Lerp(Regard.Vent.Y, Cap.Y, Suit));
	auto Pres = [](double V) { return FMath::Fmod(V, 36.); }; Chemin = FVector2D(Pres(Chemin.X + Regard.Vent.X * Duree), Pres(Chemin.Y + Regard.Vent.Y * Duree));
	Regard.Chemin = FVector2f(Chemin.X, Chemin.Y); Regard.OeilPres = FVector3f(Pres(Oeil.X / 100.), Pres(Oeil.Y / 100.), Pres(Oeil.Z / 100.)); Regard.Phase = FMath::Fmod(Ici, 64.);
	Mouille = FMath::Clamp(Mouille + Duree * (Sonde.Y > .2f ? FMath::Min(Sonde.Y / 10.f, 1.f) / 25.f : -1.f / 90.f), 0.f, 1.f);
	const float Degres = Simu->Scene.T00 - .004f * Simu->Scene.Base - 273.15f + Regard.Ecart, Haut = FMath::Max(float(Oeil.Z / 100.), 0.f);
	SolBlanc = FMath::Clamp(SolBlanc + Duree * (FMath::Min((Sonde.W + .5f * Sonde.Z) / 4.f, 1.f) / 30.f - FMath::Max(Degres, 0.f) / 1200.f), 0.f, 1.f);
	// La sonde change par a-coups, l'averse non. Le vent souleve la neige du sol, dans les premiers metres
	const float Souffle = Regard.Sol.X < 0.f && Regard.Froid < -.5f ? 5.f * FMath::Square(FMath::Clamp((Regard.Vent.Size() - 7.f) / 12.f, 0.f, 1.5f)) * FMath::Exp(-Haut / 6.f) : 0.f;
	Regard.Ici = FMath::Lerp(Regard.Ici, FVector3f(Tombe.X, Tombe.Y, Tombe.Z + Souffle), FMath::Min(2.f * Duree, 1.f));
}
