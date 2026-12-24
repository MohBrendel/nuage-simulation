#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameFramework/DefaultPawn.h"
#include "GameFramework/GameModeBase.h"
#include "Nuages.generated.h"

class UAudioComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class USoundBase;
class UStaticMeshComponent;
class UTextureRenderTargetVolume;
class UVolumetricCloudComponent;
struct FNuageSimu;

/** Vol libre au clavier francais : ZQSD ou fleches, E ou Espace pour monter, A ou Ctrl pour descendre, Maj pour aller vite. */
UCLASS()
class NUAGES_API ANuagesJoueur : public ADefaultPawn
{
	GENERATED_BODY()

public:
	ANuagesJoueur();
	virtual void Tick(float Duree) override;
};

UCLASS()
class NUAGES_API ANuagesJeu : public AGameModeBase
{
	GENERATED_BODY()

public:
	ANuagesJeu();
};

/** Un eclair en cours. */
struct FNuageEclair
{
	FVector Lieu = FVector::ZeroVector;
	double Debut = -100.;
	float Force = 1.f;      // 1 : 30 000 amperes, un coup ordinaire
	FLinearColor Couleur = FLinearColor::White;
	TArray<FVector2f> Coups;      // instant (s), puissance
};

/** Un tonnerre qui n'est pas encore arrive jusqu'au joueur. */
struct FNuageTonnerre
{
	double Quand = 0.;
	float Volume = 1.f, Ton = 1.f;
	int32 Lequel = 0;
};

/** Le ciel vivant : calcule les nuages sur la carte graphique et les donne aux nuages volumetriques d'Unreal. */
UCLASS()
class NUAGES_API ANuages : public AActor
{
	GENERATED_BODY()

public:
	ANuages();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Raison) override;
	virtual void Tick(float Duree) override;

	/** Etat de depart, prepare par unreal/exporte.py : nuage, orage, tornade ou cyclone. */
	UPROPERTY(EditAnywhere, Category = "Nuages")
	FString Depart = TEXT("orage");

	/** Secondes de meteo par seconde reelle. */
	UPROPERTY(EditAnywhere, Category = "Nuages", meta = (ClampMin = "0"))
	float Vitesse = 20.f;

	/** Minutes de meteo calculees au plus vite au lancement, pour ne pas attendre devant un ciel vide. */
	UPROPERTY(EditAnywhere, Category = "Nuages", meta = (ClampMin = "0"))
	float Formation = 14.f;

	/** Vitesse de deplacement du joueur, en m/s. Maj la multiplie par 6. */
	UPROPERTY(EditAnywhere, Category = "Nuages")
	float VitesseVol = 120.f;

	/** Volume du vent, de la pluie, de la grele et du tonnerre. 0 = muet. */
	UPROPERTY(EditAnywhere, Category = "Nuages", meta = (ClampMin = "0", ClampMax = "2"))
	float Son = 1.f;

	/** Nombre d'eclairs, par rapport a ce que donne la simulation. 0 = aucun. */
	UPROPERTY(EditAnywhere, Category = "Nuages", meta = (ClampMin = "0"))
	float Eclairs = 1.f;

	/** Taille des bourgeons du nuage. */
	UPROPERTY(EditAnywhere, Category = "Nuages", meta = (ClampMin = "0.2", ClampMax = "4"))
	float Bourgeons = 1.f;

	UPROPERTY(EditAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UTextureRenderTargetVolume> Image;

	UPROPERTY(EditAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UTextureRenderTargetVolume> Glisse;

	UPROPERTY(EditAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UTextureRenderTargetVolume> Bruit;

	UPROPERTY(EditAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UMaterialInterface> Matiere;

	/** Nuage simplifie, invisible : il fait l'ombre au sol et assombrit le ciel. */
	UPROPERTY(EditAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UMaterialInterface> MatiereOmbre;

	UPROPERTY(EditAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UMaterialInterface> MatiereEclair;

	/** Boucles : vent, pluie, grele, tempete. */
	UPROPERTY(EditAnywhere, Category = "Nuages|Rendu")
	TArray<TObjectPtr<USoundBase>> Fonds;

	/** Tonnerres : trois proches, trois moyens, trois lointains. */
	UPROPERTY(EditAnywhere, Category = "Nuages|Rendu")
	TArray<TObjectPtr<USoundBase>> Tonnerres;

	UPROPERTY(VisibleAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UVolumetricCloudComponent> Ciel;

	/** Boite dans laquelle les nuages sont dessines. */
	UPROPERTY(VisibleAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UStaticMeshComponent> Boite;

	UPROPERTY(VisibleAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UInstancedStaticMeshComponent> Canal;

	UPROPERTY(VisibleAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UPointLightComponent> Lueur;

private:
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Vue;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> VueEclair;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UAudioComponent>> Voix;

	void Foudre(bool bVite);
	void Frappe(const FVector& Oeil, FVector2D Foyer);
	void Branche(FVector P, const FVector& Vise, float Force, int32 Niveau, const FVector& Oeil, TArray<FTransform>& Segments) const;
	void Ecoute(const FVector& Oeil, const FVector3f& Sonde, float Duree);

	TSharedPtr<FNuageSimu, ESPMode::ThreadSafe> Simu;
	double Horloge = 0., ChargeVue = 0.;
	float Reserve = 0.f;
	FNuageEclair Eclair;
	TArray<FNuageTonnerre> EnRoute;
};
