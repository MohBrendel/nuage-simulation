#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Nuages.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UTextureRenderTargetVolume;
class UVolumetricCloudComponent;
struct FNuageSimu;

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
	float Formation = 45.f;

	/** Vitesse de deplacement du joueur, en m/s. */
	UPROPERTY(EditAnywhere, Category = "Nuages")
	float VitesseVol = 300.f;

	UPROPERTY(EditAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UTextureRenderTargetVolume> ImageA;

	UPROPERTY(EditAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UTextureRenderTargetVolume> ImageB;

	UPROPERTY(EditAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UTextureRenderTargetVolume> Bruit;

	UPROPERTY(EditAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UMaterialInterface> Matiere;

	UPROPERTY(VisibleAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UVolumetricCloudComponent> Ciel;

private:
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Vue;

	TSharedPtr<FNuageSimu, ESPMode::ThreadSafe> Simu;
	double Horloge = 0.;
};
