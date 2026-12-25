// Le bac a sable : ce qu'on pose a la souris, et ce que le calcul en recoit.
#include "Simu.h"

#include "Async/ParallelFor.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"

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
