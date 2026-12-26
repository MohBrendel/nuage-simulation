// L'acteur : ouvre une scene, regarde ce que voit la camera, et mene la simulation image par image.
#include "Simu.h"
#include "Son.h"

#include "Components/AudioComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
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
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "SceneView.h"
#include "Widgets/SWidget.h"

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
				Nuage->VitesseVol = FMath::Clamp(Nuage->VitesseVol * FMath::Pow(1.5f, Cran), 5.f, 20000.f);
				if (GEngine) GEngine->AddOnScreenDebugMessage(3, 1.5f, FColor::White, FString::Printf(TEXT("Vol : %.0f m/s"), Nuage->VitesseVol));
			}
			Vol->MaxSpeed = Nuage->VitesseVol * 100.f * (Appuie({ EKeys::LeftShift, EKeys::RightShift }) > 0.f ? 6.f : 1.f);
			Vol->Acceleration = Vol->Deceleration = Vol->MaxSpeed * 2.f;
		}
	const bool bPrend = C->WasInputKeyJustPressed(EKeys::R); if (bPrend || C->WasInputKeyJustReleased(EKeys::R)) for (TActorIterator<ANuages> Nuage(GetWorld()); Nuage; ++Nuage) Nuage->bRecule = bPrend;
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

void ANuages::RegleNettete(float Part)
{
	Nettete = FMath::Clamp(Part, .3f, 1.f);
	auto Pose = [](const TCHAR* Nom, float Valeur) { if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Nom)) V->Set(Valeur, ECVF_SetByCode); };
	Pose(TEXT("r.Editor.Viewport.OverridePIEScreenPercentage"), 0.f); Pose(TEXT("r.ScreenPercentage"), Nettete * 100.f);
}

void ANuages::Quitte() { UKismetSystemLibrary::QuitGame(this, UGameplayStatics::GetPlayerController(this, 0), EQuitPreference::Quit, false); }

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
	const bool bSuivait = Simu && Simu->Scene.Heure > 0.f; Arrete(); Depart = Cle;
	TSharedPtr<FNuageSimu, ESPMode::ThreadSafe> S = MakeShared<FNuageSimu, ESPMode::ThreadSafe>();
	if (!Image || !Glisse || !Bruit || !Nue || !NueLoin || !Reflet || !Matiere || !S->Charge(NuagesDonnees(), Cle))
	{
		UE_LOG(LogNuages, Error, TEXT("Scene incomplete ou illisible : %s. Lance : python3 unreal/exporte.py"), *Cle);
		if (GEngine) GEngine->AddOnScreenDebugMessage(1, 30.f, FColor::Red, FString::Printf(TEXT("Scène illisible : %s"), *Cle));
		return;
	}
	if (TSharedPtr<FNuageSimu, ESPMode::ThreadSafe> L = MakeShared<FNuageSimu, ESPMode::ThreadSafe>(); FPaths::FileExists(FPaths::Combine(NuagesDonnees(), Cle + TEXT(".loin.bin"))) && L->Charge(NuagesDonnees(), Cle + TEXT(".loin"))) S->Lointain = L;
	Simu = S; Regard = FNuageRegard(); Installe();
	const FNuageScene& R = S->Scene; Finesse = 100; Finesses = { 100 }; for (int32 Part : { 125, 150, 200 }) if (FPaths::FileExists(FPaths::Combine(NuagesDonnees(), FString::Printf(TEXT("%s.%d.bin"), *Cle, Part)))) Finesses.Add(Part);
	HautSoleil = R.Haut; CapSoleil = R.Azimut; Vitesse = Allure = R.Vitesse; bRecule = false; EclairVoulu = Suite = -1; Coeur = FVector3f::ZeroVector; Etage = FVector2f(0.f, 0.f); VitesseVol = FMath::Max(120.f, .04f * FMath::Sqrt(R.Cx * R.Cx + R.Cy * R.Cy)); bPlace = true; Science.Altitude = R.Base + .3f * S->Hauteur(); Science.Position = 0.f;
	if (R.Heure > 0.f) { bJournee = true; Heure = R.Heure; JourAnnee = 196.f; Latitude = 45.f; DureeJour = 60.f; DureeSaison = 0.f; } else if (bSuivait) bJournee = false;      // une scene qui suit sa journee : le soleil du 16 juillet, a l'heure du nuage
	RemetAtelier(); bTerre = S->bTerre; if (bTerre) LitBac(); if (UGameViewportClient* Ecran = GetWorld()->GetGameViewport()) Ecran->SetHideCursorDuringCapture(!bTerre);
	Horloge = ChargeVue = 0.; Trajet = Porte = PorteVu = VentSenti = FVector::ZeroVector; Elan = S->Scene.Pose > 0.f ? FVector(-S->Scene.Fx, S->Scene.Fy, 0.) : FVector::ZeroVector; Reserve = Mouille = SolBlanc = 0.f; Eclair = FNuageEclair(); Prepare.Reset(); if (Moteur) Moteur->Tait();
}

/** Continue le meme nuage sur des mailles plus fines ou plus larges. Part : une valeur de Finesses. */
void ANuages::Affine(int32 Part)
{
	if (!Simu || Part == Finesse || Simu->Lis().bArret) return;
	TSharedPtr<FNuageSimu, ESPMode::ThreadSafe> S = MakeShared<FNuageSimu, ESPMode::ThreadSafe>();
	if (!S->Charge(NuagesDonnees(), Part == 100 ? Depart : FString::Printf(TEXT("%s.%d"), *Depart, Part), true)) { UE_LOG(LogNuages, Error, TEXT("Mailles illisibles : %s, %d %%"), *Depart, Part); return; }
	S->Reprend(Simu); Simu = S; Finesse = Part; Installe(); bBacChange = bTerre; DernierBac = -1.;      // le relief se redessine sur les nouvelles mailles
}

/** Accorde les images, les materiaux et la boite aux mailles de Simu. */
void ANuages::Installe()
{
	const TSharedPtr<FNuageSimu, ESPMode::ThreadSafe> S = Simu; Image->Init(S->N + 1, S->N + 1, S->Nz, PF_FloatRGBA); Glisse->Init(S->N / 2 + 1, S->N / 2 + 1, S->Nz / 2 * 3, PF_FloatRGBA); Bruit->Init(97, 97, 97, PF_FloatRGBA);
	S->Image = Image->GetResource(); S->ImageGlisse = Glisse->GetResource(); S->ImageBruit = Bruit->GetResource();

	const FNuageScene& R = S->Scene;
	const float Cote = S->Cote(), Haut = S->Hauteur();
	auto Accorde = [&](UMaterialInstanceDynamic* V, const FNuageSimu& De)
	{
		const float Cote_ = De.Cote(); const FNuageScene& Q = De.Scene;
		V->SetVectorParameterValue(TEXT("Taille"), FLinearColor(Cote_, Cote_, De.Hauteur())); V->SetVectorParameterValue(TEXT("Mailles"), FLinearColor(De.N, De.N, De.Nz));
		V->SetScalarParameterValue(TEXT("Etire"), Q.Etire); V->SetScalarParameterValue(TEXT("EtireZ"), Q.Etire_Z); V->SetVectorParameterValue(TEXT("Forme"), FLinearColor(Q.Base, Q.Tuiles, Q.Epaisseur)); V->SetVectorParameterValue(TEXT("Aspect"), FLinearColor(Q.Relief, Q.Opacite, Q.Flou));
		return V;
	};
	const FNuageSimu& Large = S->Lointain ? *S->Lointain : *S;      // la boite ou l'image se pose va jusqu'a l'horizon
	Vue = Accorde(UMaterialInstanceDynamic::Create(Matiere, this), Large); Regard.Bourgeons = Bourgeons * R.Bourgeons; Vue->SetScalarParameterValue(TEXT("Vapeur"), R.Vapeur); VueOmbre = MatiereOmbre ? Accorde(UMaterialInstanceDynamic::Create(MatiereOmbre, this), *S) : nullptr;
	Boite->SetStaticMesh(Cube); Boite->SetMaterial(0, Vue);
	const float Bas = Large.Scene.Base < 3000.f ? 0.f : Large.Scene.Base, Sommet = Large.Scene.Base + Large.Hauteur(), Etendue = Large.Cote() * Large.Scene.Tuiles;      // comme NuageBas dans Rendu.ush
	Boite->SetWorldScale3D(FVector(Etendue, Etendue, Sommet - Bas)); Boite->SetWorldLocation(FVector(0., 0., (Bas + Sommet) * 50.));      // le cube d'Unreal fait 1 m
	if (VueSol) Accorde(VueSol, *S)->SetScalarParameterValue(TEXT("Mer"), S->Mer ? 1.f : 0.f);
	Plancher = R.Base; Plafond = R.Base + Haut; Demi = .5f * Cote;
}

/** Places toutes pretes autour du nuage : sa scene, pres, dessous, dedans, au-dessus, loin, tres loin (pour ce qui se passe au-dessus de l'orage). */
void ANuages::Va(int32 Ou)
{
	APawn* Joueur = UGameplayStatics::GetPlayerPawn(this, 0); AController* Tete = Joueur ? Joueur->GetController() : nullptr; if (!Simu || !Tete) return;
	if (Ou == 0 || Etage.Y <= 0.f) { bPlace = true; return; }      // sans nuage, rien a viser
	const FVector C(Coeur.X + Horloge * Simu->Scene.Vent, Coeur.Y, Coeur.Z); const double Bas = Etage.X, Dessus = Etage.Y, Mi = .5 * (Bas + Dessus), Gros = FMath::Clamp(1.3 * (Dessus - Bas), 700., 12000.);
	FVector De = Joueur->GetActorLocation() / 100. - C; De.Z = 0.; De = De.Size() > 1. ? De.GetSafeNormal() : FVector(-1., 0., 0.);
	const FVector P = Ou == 1 ? FVector(C.X, C.Y, Mi) + De * Gros : Ou == 2 ? FVector(C.X, C.Y, FMath::Max(.3 * Bas, 40.)) + De * 200. : Ou == 3 ? C : Ou == 4 ? FVector(C.X, C.Y, Dessus + .5 * Gros) + De * Gros : FVector(C.X, C.Y, Ou == 5 ? 400. : 3000.) + De * (Ou == 5 ? FMath::Max(5. * Gros, 12000.) : 170000.);
	const FVector Vers = Ou == 3 ? De * -1. : (FVector(C.X, C.Y, Ou == 2 ? P.Z + 900. : Ou == 4 ? Dessus : Ou == 6 ? 30000. : Mi) - P).GetSafeNormal(); FRotator A = Vers.Rotation(); A.Pitch = FMath::Clamp(A.Pitch, -80., 80.);
	if (Simu->Mer)                                                    // un cyclone : au bord de l'oeil, sous le mur, au fond de l'oeil, a la verticale, puis de loin
	{
		static const double Ecarts[7] = { 0., 17e3, 21e3, 0., 0., 9e4, 2.4e5 }, Hauts[7] = { 0., 18e3, 250., 1200., 1.2e5, 6e3, 1.4e5 }, Vises[7] = { 0., 6e3, 1500., 7e3, 0., 9e3, 0. };
		const FVector Q = FVector(C.X, C.Y, Hauts[Ou]) + De * Ecarts[Ou], D = FVector(C.X, C.Y, Vises[Ou]) + (Ou == 3 ? De * -15e3 : FVector::ZeroVector) - Q; FRotator B = D.Rotation(); B.Pitch = FMath::Clamp(B.Pitch, -89., 80.); Joueur->SetActorLocation(Q * 100.); Tete->SetControlRotation(B); return;
	}
	Joueur->SetActorLocation(P * 100.); Tete->SetControlRotation(A);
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

/** Ou regarde la camera. La toile suit la taille de l'ecran ; le materiau retrouve chaque pixel par sa direction, donc un ecart ne se verrait pas. */
void ANuages::Vise()
{
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0); UGameViewportClient* Fenetre = GetWorld()->GetGameViewport();
	if (!Camera || !Fenetre) return;
	FVector2D Taille(0., 0.); Fenetre->GetViewportSize(Taille); if (Taille.X < 16. || Taille.Y < 16.) return;
	const FIntPoint Ecran(FMath::RoundToInt32(Taille.X * Nettete / 2.) * 2, FMath::RoundToInt32(Taille.Y * Nettete / 2.) * 2);
	if (Ecran != Regard.Ecran || !Regard.Vers)
	{
		Nue->InitCustomFormat(Ecran.X, Ecran.Y, PF_FloatRGBA, true); NueLoin->InitCustomFormat(Ecran.X, Ecran.Y, PF_FloatRGBA, true); Reflet->InitCustomFormat(Ecran.X / 4, Ecran.Y / 4, PF_FloatRGBA, true);
		Regard.Ecran = Ecran; Regard.Vers = Nue->GameThread_GetRenderTargetResource(); Regard.VersLoin = NueLoin->GameThread_GetRenderTargetResource(); Regard.VersReflet = Reflet->GameThread_GetRenderTargetResource();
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
	auto Donne = [this](const TCHAR* Nom, const FVector3f& V) { for (UMaterialInstanceDynamic* M : { Vue.Get(), VueSol.Get() }) if (M) M->SetVectorParameterValue(Nom, FLinearColor(V.X, V.Y, V.Z)); };
	Regard.bEau = Simu->Mer || Mouille > .25f || (bTerre && Bac.ContainsByPredicate([](const FNuageObjet& B) { return B.Sorte == 4; }));
	Donne(TEXT("Avant"), Regard.Avant); Donne(TEXT("Droite"), Regard.Droite); Donne(TEXT("Haut"), Regard.Haut); Donne(TEXT("Champ"), FVector3f(Regard.Champ.X, Regard.Champ.Y, 0.f));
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
	const double Avant = Horloge; // Si la carte ne suit pas, le temps ralentit juste assez pour arriver au prochain etat quand il sera pret : jamais d'arret puis de saut
	float Voulue = bRecule ? -Vitesse : Vitesse; if (!bRecule && H.Reste > 0. && Horloge >= H.Avant) Voulue = FMath::Min(Voulue, float((H.Apres - Horloge) / H.Reste));
	Allure = FMath::Lerp(Allure, Voulue, FMath::Min(Duree * 6.f, 1.f)); Horloge = bVite ? H.Apres : FMath::Clamp(Horloge + Duree * Allure, FMath::Min(H.Debut, H.Apres), H.Apres);
	if (!bVite && Joueur)                                             // le domaine suit l'orage : le sol y recule d'autant, et qui reste pose dessus avec lui, sauf si le vent l'emporte
	{
		const FVector Sol = R.Pose > 0.f ? FVector(-H.Repere.X, H.Repere.Y, 0.) : FVector::ZeroVector; Trajet = Trajet + Sol * (Horloge - Avant);
		Porte = Emporte(Duree, Horloge - Avant, FVector(H.Cap.X + R.Vent, H.Cap.Y, H.Cap.Z), Sol, Joueur) * (Horloge - Avant); if (Porte.Size() > 0.) Joueur->SetActorLocation(Joueur->GetActorLocation() + Porte * 100.);
	}
	if (Simu->Lointain) { Regard.Glisse.X += (Simu->Lointain->Scene.Fx - H.Repere.X) * float(Horloge - Avant); Regard.Glisse.Y += (H.Repere.Y - Simu->Lointain->Scene.Fy) * float(Horloge - Avant); }
	Tourne(bRecule ? -Duree : Duree, Horloge - Avant); Regard.Duree = Duree;
	Vue->SetScalarParameterValue(TEXT("Temps"), FMath::Fmod(GetWorld()->GetTimeSeconds(), 3600.));
	Regard.Temps = FMath::Fmod(GetWorld()->GetTimeSeconds(), 3600.);
	if (VueSol) { VueSol->SetScalarParameterValue(TEXT("Temps"), FMath::Fmod(GetWorld()->GetTimeSeconds(), 3600.)); VueSol->SetVectorParameterValue(TEXT("Pas"), FLinearColor(Trajet.X, Trajet.Y, 0.f)); }
	if (GEngine && H.bArret) GEngine->AddOnScreenDebugMessage(1, 1.f, FColor::Red, TEXT("Le calcul s'est emballé, le nuage est figé. Rouvre la scène dans le menu."));
	else if (GEngine && bVite) GEngine->AddOnScreenDebugMessage(1, .5f, FColor::White, FString::Printf(TEXT("Le nuage se forme : %.0f min sur %.0f"), H.Apres / 60., R.Formation));

	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const FVector Oeil = Camera ? Camera->GetCameraLocation() : FVector::ZeroVector, Soleil = Eclaire(Oeil);
	if (H.Etage.Y > 0.f) { Coeur = H.Coeur; Etage = H.Etage; }
	const double Eclos = H.Charge - ChargeVue; ChargeVue = H.Charge;
	Reserve = bVite ? 0.f : FMath::Min(Reserve + float(Eclos) * Eclairs * R.Eclairs / FMath::Max(Vitesse, 1.f), 3.f);      // meme rythme qu'un vrai orage, meme quand le temps est accelere
	if (!Prepare.IsValid())
	{
		const double Depuis = GetWorld()->GetTimeSeconds() - Eclair.Debut; const FVector2D Ici = H.Charge > 0. ? H.Foyer : FVector2D(Coeur.X, Coeur.Y);
		if (EclairVoulu >= 0) { Frappe(Oeil, Ici, EclairVoulu); EclairVoulu = -1; }
		else if (Suite >= 0 && Depuis > .25) { Frappe(Oeil, Ici, Suite); Suite = -1; }
		else if (Reserve >= 1.f && !bRecule && Depuis > .8 + Eclair.Montee + 2.f * Eclair.Tenue) { Reserve -= 1.f; Frappe(Oeil, H.Foyer); }
	}
	Foudre(bVite);
	Ecoute(Oeil, H.Sonde, H.Tombe, H.Autour, H.Cap);
	Regard.Froid = H.Mesure.X; Goutte(Duree, Oeil, H.Sonde, H.Tombe, H.Cap);
	Releve = H.Mesure; VentIci = H.Sonde.X; Bornes = H.Bornes;

	const int32 N = Simu->N;
	FIntVector Maille(Simu->Trouve(Oeil.X / 100. - Horloge * R.Vent), Simu->Trouve(-Oeil.Y / 100.), Simu->TrouveZ(FMath::Max(Oeil.Z / 100. - R.Base, 0.)));
	if (R.Tuiles > 1.f) { Maille.X = (Maille.X % N + N) % N; Maille.Y = (Maille.Y % N + N) % N; }
	Vise(); EnvoieBac(); Regard.bMarques = bTerre && Menu.IsValid();
	ENQUEUE_RENDER_COMMAND(NuagesAvance)([S = Simu, Voit = Regard, Quand = Horloge, bVite, Maille, Vers = FVector3f(Soleil.X, -Soleil.Y, Soleil.Z)](FRHICommandListImmediate& RHICmdList) { S->Avance(RHICmdList, Quand, bVite, Maille, Vers, Voit); });
}
