// La liste des scenes, et l'atelier qui en calcule de nouvelles avec atelier.py.
#include "Simu.h"

#include "Engine/World.h"
#include "Camera/PlayerCameraManager.h"
#include "Kismet/GameplayStatics.h"

/** La liste du menu et l'atelier, ecrits par exporte.py et atelier.py. */
void ANuages::LitScenes()
{
	TArray<FString> Lignes, Mots;
	FFileHelper::LoadFileToStringArray(Lignes, *FPaths::Combine(NuagesDonnees(), TEXT("scenes.txt")));
	Choix.Reset(); Curseurs.Reset(); Origines.Reset(); Python.Empty();
	for (const FString& Ligne : Lignes) if (Ligne.ParseIntoArray(Mots, TEXT("|")) == 4) Choix.Add(FNuageChoix{ Mots[0], Mots[1], Mots[2], Mots[3] });
	Lignes.Reset(); FFileHelper::LoadFileToStringArray(Lignes, *FPaths::Combine(NuagesDonnees(), TEXT("atelier.txt")));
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
	const FString Fichier = FPaths::ConvertRelativePathToFull(FPaths::Combine(NuagesDonnees(), TEXT("demande.json"))), Dossier = FPaths::ConvertRelativePathToFull(NuagesDonnees());
	BacAvant = bTerre ? FichierBac() : FString(); Progres = 0.f; Etat = TEXT("Lancement"); FFileHelper::SaveStringToFile(FString(TEXT("0|Lancement")), *FPaths::Combine(NuagesDonnees(), TEXT("progres.txt")));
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
	FString Ligne, Part, Texte; if (FFileHelper::LoadFileToString(Ligne, *FPaths::Combine(NuagesDonnees(), TEXT("progres.txt"))) && Ligne.Split(TEXT("|"), &Part, &Texte)) { Progres = FCString::Atof(*Part); Etat = Texte; }
	if (bCourt) return;
	FPlatformProcess::CloseProc(Travail); Travail.Reset();
	if (Progres < 1.f) { Etat = Progres < 0.f ? FString::Printf(TEXT("Échec : %s"), *Etat) : FString(TEXT("Échec : le calcul s'est arrêté")); Progres = -1.f; return; }
	const FString Cle = Etat; Etat = TEXT("Scène prête"); LitScenes();
	FString Objets; if (!BacAvant.IsEmpty() && FFileHelper::LoadFileToString(Objets, *BacAvant)) { Depart = Cle; FFileHelper::SaveStringToFile(Objets, *FichierBac()); }      // les montagnes et les zones suivent
	ChangeScene(Cle);
	if (Menu) { OuvreMenu(); OuvreMenu(); }      // la liste a change
}
