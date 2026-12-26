#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "GameFramework/Actor.h"
#include "GameFramework/DefaultPawn.h"
#include "GameFramework/GameModeBase.h"
#include "HAL/PlatformProcess.h"
#include <memory>
#include <vector>
#include "Nuages.generated.h"

namespace NuagesSon { class FMoteur; struct FTonnerres; }
struct FNuageClaque;

class APlayerController;
class FTextureResource;
class UAudioComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class USoundWaveProcedural;
class UStaticMesh;
class UStaticMeshComponent;
class UTextureRenderTarget2D;
class UTextureRenderTargetVolume;
class SWidget;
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
	FVector Lieu = FVector::ZeroVector, Bout = FVector::ZeroVector;      // deux extremites du canal dans le nuage
	double Debut = -100.;
	float Force = 1.f;      // 1 : 30 000 amperes, un coup ordinaire
	FLinearColor Couleur = FLinearColor::White, Froid = FLinearColor::White;      // canal brulant, puis canal qui refroidit
	int32 Genre = 0;                                    // NuagesFoudre::EGenre
	float Montee = 0.f, Tenue = 0.f, Rayon = 0.f, Epais = 0.f;      // voir FPhenomene dans Foudre.h
	bool bPropre = false;
	TArray<FVector2f> Coups;      // instant (s), puissance
};

/** La vue scientifique : ce qu'elle montre, et ou. Memes nombres que dans Science.usf. */
struct FNuageScience
{
	int32 Grandeur = 1, Vecteurs = 2, Couches = 1, Coupes = 8 | 1;      // Couches : 1 isobares, 2 bord du nuage. Coupes : 1 horizontale, 2 verticale, 4 en vue separee, 8 tout le volume au lieu des coupes
	float Altitude = 1000.f, Position = 0.f, Zoom = 1.f, Densite = .25f;      // Densite : part des lignes de vent tracees
	bool bNuage = true;                                 // garder le nuage derriere
	FVector2f Champ = FVector2f(1.f, 1.f);
	FIntPoint Ecran = FIntPoint(0, 0);
	FTextureResource* Vers = nullptr;
};

/** Ce qu'on pose dans le bac a sable. Longueurs en metres, angle en degres. */
struct FNuageObjet
{
	int32 Sorte = 0;                                    // 0 temperature (C), 1 humidite (%), 2 pression (hPa), 3 relief (m), 4 eau
	float Force = 1.f, A = 2000.f, B = 2000.f, Haut = 1000.f, X = 0.f, Y = 0.f, Angle = 0.f;      // A, B : demi-axes ; Haut : epaisseur d'air concernee
};

/** Ce que la camera voit et ce qui l'eclaire, envoye a Vue.usf a chaque image. Longueurs en metres. */
struct FNuageRegard
{
	FVector3f Oeil = FVector3f::ZeroVector, Avant = FVector3f::ZeroVector, Droite = FVector3f::ZeroVector, Haut = FVector3f::ZeroVector, Derive = FVector3f::ZeroVector, Soleil = FVector3f::ZeroVector, CoulSoleil = FVector3f::ZeroVector, CoulHaut = FVector3f::ZeroVector, CoulCiel = FVector3f::ZeroVector, EclairLieu = FVector3f::ZeroVector, EclairBout = FVector3f::ZeroVector, EclairCouleur = FVector3f::ZeroVector;
	FVector3f Glisse = FVector3f::ZeroVector;           // chemin de l'horizon lointain dans le repere du domaine detaille, qui suit son orage (m)
	FVector2f Champ = FVector2f(1.f, 1.f);
	FIntPoint Ecran = FIntPoint(0, 0);
	float Bourgeons = 1.f, Temps = 0.f, Jour = 0.f;      // Jour : sinus de la hauteur du soleil
	FVector4f Aspect = FVector4f(1.f, .15f, 0.f, 0.f);      // relief, opacite, flou, vapeur
	FVector4f Sol = FVector4f(2350.f, 0.f, 0.f, 0.f);      // altitude ou la neige tient (m), automne, hiver, mouille : voir Sol.ush
	float Ecart = 0.f, Duree = 0.f;                     // degres que la saison ajoute a l'air ; duree de l'image (s)
	// Les gouttes autour de la camera, voir Pluie.usf
	FVector2f Vent = FVector2f(0.f, 0.f), Chemin = FVector2f(0.f, 0.f);
	FVector3f OeilPres = FVector3f::ZeroVector, Bouge = FVector3f::ZeroVector;
	FVector3f Ici = FVector3f::ZeroVector;              // pluie, grele et neige qui tombent ici, mm/h
	float Phase = 0.f, Froid = 15.f;
	bool bNuage = true;                                 // dessiner le nuage et son ombre
	bool bMarques = false;                              // montrer au sol ce qu'on a pose
	FTextureResource* Vers = nullptr;
	FTextureResource* VersLoin = nullptr;
	FTextureResource* VersReflet = nullptr;
	bool bEau = false;                                  // la mer, un lac ou des flaques : il faut le reflet des nuages
	FNuageScience Science;
};

/** Un reglage de l'atelier, decrit par unreal/atelier.py. */
struct FNuageCurseur
{
	FString Cle, Groupe, Nom, Unite;
	float Min = 0.f, Max = 1.f;
	int32 Decimales = 0;
};

/** Une ligne du menu, preparee par unreal/exporte.py. */
struct FNuageChoix
{
	FString Cle, Groupe, Titre, Phrase;
};

/** Le ciel vivant : calcule les nuages sur la carte graphique, les dessine, et regle soleil, lune et etoiles. */
UCLASS()
class NUAGES_API ANuages : public AActor
{
	GENERATED_BODY()

public:
	ANuages();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Raison) override;
	virtual void Tick(float Duree) override;

	/** Change de scene : une cle de unreal/catalogue.py. Regle aussi le soleil, la camera et la vitesse du temps. */
	void ChangeScene(const FString& Cle);

	/** Part de la resolution de l'ecran calculee, de .3 a 1 ; Unreal reconstruit le reste. */
	void RegleNettete(float Part);
	void Quitte();

	/** Ouvre ou ferme le menu. */
	void OuvreMenu();

	/** Montre ou cache la vue scientifique (touche V). Science : ses reglages. */
	void OuvreScience();
	bool VoitScience() const { return PanneauScience.IsValid(); }
	FString MesureIci() const;

	/** L'atelier : on change l'air de la scene ouverte, et atelier.py calcule la scene qui en nait. */
	TArray<FNuageCurseur> Curseurs;
	TMap<FString, TMap<FString, float>> Origines;      // par scene, ses reglages d'origine
	TMap<FString, float> Atelier;                       // ceux du panneau
	FString NomScene, Etat;
	float Progres = 0.f;                                // 0 a 1 ; -1 : echec, dit par Etat
	void Genere();
	void Annule();
	void RemetAtelier() { const TMap<FString, float>* O = Origines.Find(Depart); Atelier = O ? *O : TMap<FString, float>(); }
	/** Le bac a sable : on y pose de la chaleur, de l'humidite, des pressions, des montagnes et des lacs. Outil : celui du prochain clic, -1 aucun. */
	bool bTerre = false, bBacChange = false;
	TArray<FNuageObjet> Bac;
	int32 Outil = -1, Choisi = -1;
	float VentForce = 3.f, VentCap = 0.f;
	bool Modele(const APlayerController* C);
	TArray<FNuageObjet> Enleves;                        // ce qu'on vient d'enlever, pour pouvoir le remettre
	void Supprime();
	void Vide();
	void Remet();
	float Terrain(float X, float Y, float& Eau) const;

	/** Heure, date et lieu : le soleil et la lune en decoulent, et la saison change l'air et le sol. */
	bool bJournee = false;
	float Heure = 14.f, JourAnnee = 196.f, Latitude = 45.f, DureeJour = 10.f, DureeSaison = 0.f;      // DureeJour : minutes reelles, a partir de 60 l'heure du nuage ; DureeSaison : jours, 0 la date ne bouge pas

	/** Finesse du calcul, en % de celle de la scene. Affine() continue le meme nuage sur d'autres mailles. */
	int32 Finesse = 100;
	TArray<int32> Finesses;
	void Affine(int32 Part);
	float Allure = 0.f;                                 // secondes de meteo par seconde en ce moment : moins que Vitesse si la carte ne suit pas, negative si l'on revient en arriere
	bool bRecule = false;                               // touche R
	int32 EclairVoulu = -1;                                 // eclair a declencher, NuagesFoudre::EGenre

	/** Points de vue et lumieres tout prets, memes noms que le menu. */
	void Va(int32 Ou);
	void Lumiere(int32 Laquelle);
	int32 Onglet = 0;                                   // du menu, a droite ; -1 : ferme
	float Saison() const { return Regard.Ecart; }

	bool Travaille() const { return Travail.IsValid(); }
	FNuageScience Science;
	FVector4f Bornes = FVector4f(0.f, 0.f, 0.f, 0.f);      // valeurs extremes montrees, etendue de la pression, vent le plus fort
	float Plancher = 0.f, Plafond = 1000.f, Demi = 1000.f;      // du domaine calcule, en metres

	/** Scene de depart : une cle de unreal/catalogue.py, comme orage, cirrus ou cyclone. */
	UPROPERTY(EditAnywhere, Category = "Nuages")
	FString Depart = TEXT("orage");

	/** Reglages du menu, donnes par la scene. Vitesse : secondes de meteo par seconde reelle. Soleil en degres : hauteur, direction. */
	float Vitesse = 20.f, HautSoleil = 30.f, CapSoleil = 120.f, Nettete = .75f;

	TArray<FNuageChoix> Choix;

	/** Vitesse de deplacement du joueur, en m/s, donnee par la scene. Maj la multiplie par 6. */
	float VitesseVol = 120.f;

	/** Le vent calcule emporte la camera et la secoue. */
	UPROPERTY(EditAnywhere, Category = "Nuages")
	bool bEmporte = false;

	/** Volume du vent, de la pluie, de la grele et du tonnerre. 0 = muet. */
	UPROPERTY(EditAnywhere, Category = "Nuages", meta = (ClampMin = "0", ClampMax = "2"))
	float Son = 1.f;

	/** Part du vent et du tonnerre dans ce qu'on entend, de 0 a 2. */
	UPROPERTY(EditAnywhere, Category = "Nuages", meta = (ClampMin = "0", ClampMax = "2"))
	float SonVent = 1.f;

	UPROPERTY(EditAnywhere, Category = "Nuages", meta = (ClampMin = "0", ClampMax = "2"))
	float SonTonnerre = 1.f;

	/** Nombre d'eclairs, par rapport a ce que donne la simulation. 0 = aucun. */
	UPROPERTY(EditAnywhere, Category = "Nuages", meta = (ClampMin = "0"))
	float Eclairs = 1.f;

	/** Taille des bourgeons du nuage, par rapport a celle de la scene. */
	UPROPERTY(EditAnywhere, Category = "Nuages", meta = (ClampMin = "0.2", ClampMax = "4"))
	float Bourgeons = 1.f;

	UPROPERTY(EditAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UTextureRenderTargetVolume> Image;

	UPROPERTY(EditAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UTextureRenderTargetVolume> Glisse;

	UPROPERTY(EditAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UTextureRenderTargetVolume> Bruit;

	/** Les nuages vus par la camera, et leur distance. */
	UPROPERTY(EditAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UTextureRenderTarget2D> Nue;

	UPROPERTY(EditAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UTextureRenderTarget2D> NueLoin;

	/** Les nuages dans le miroir de l'eau, quatre fois plus petite. */
	UPROPERTY(EditAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UTextureRenderTarget2D> Reflet;

	UPROPERTY(EditAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UMaterialInterface> Matiere;

	/** Ombre des nuages au sol. */
	UPROPERTY(EditAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UMaterialInterface> MatiereOmbre;

	UPROPERTY(EditAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UMaterialInterface> MatiereEclair;

	/** Formes simples d'Unreal, citees ici pour qu'elles suivent dans le jeu compile. */
	UPROPERTY(EditAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UStaticMesh> Cube;

	UPROPERTY(EditAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UStaticMesh> Cylindre;

	UPROPERTY(EditAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UStaticMesh> Sphere;

	/** Etoiles, Voie lactee et lune. */
	UPROPERTY(EditAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UMaterialInterface> MatiereNuit;

	UPROPERTY(VisibleAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UStaticMeshComponent> Voute;

	/** Boite dans laquelle les nuages sont dessines. */
	UPROPERTY(VisibleAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UStaticMeshComponent> Boite;

	UPROPERTY(VisibleAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UInstancedStaticMeshComponent> Canal[3];      // le tronc, les grosses branches, les petites

	UPROPERTY(VisibleAnywhere, Category = "Nuages|Rendu")
	TObjectPtr<UPointLightComponent> Lueur;

private:
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Vue;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> VueEclair[3];

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> VueOmbre;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> VueNuit;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> VueSol;

	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> ToileScience;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Voix;

	UPROPERTY(Transient)
	TObjectPtr<USoundWaveProcedural> Onde;

	void Arrete();
	void Installe();
	void Tourne(float Duree, double Meteo);
	void Goutte(float Duree, const FVector& Oeil, const FVector4f& Sonde, const FVector3f& Tombe, const FVector3f& Cap);
	FVector Emporte(float Duree, double Pas, const FVector& Air, const FVector& Sol, APawn* Joueur);
	FString FichierBac() const;
	FString BacAvant;                                   // le bac a sable d'ou part la scene que l'atelier calcule
	float EcartBac = 0.f, Mouille = 0.f, SolBlanc = 0.f;      // sol mouille, sol couvert de neige ou de grelons
	FVector OeilAvant = FVector::ZeroVector;
	FVector2D Chemin = FVector2D::ZeroVector;
	void LitScenes();
	void Surveille();
	void LitBac();
	void EnvoieBac();
	bool bTientObjet = false;
	FVector2f Prise = FVector2f(0.f, 0.f);
	double DernierBac = -1.;
	FVector SoleilBac = FVector::ZeroVector;
	FString Python, Programme;
	FProcHandle Travail;
	double DernierRegard = -1.;
	FVector Eclaire(const FVector& Oeil);
	void Vise();
	void Foudre(bool bVite);
	void Frappe(const FVector& Oeil, FVector2D Foyer, int32 Genre = -1);
	int32 Suite = -1;                                   // ce qu'un gros eclair positif declenche au-dessus de l'orage
	FVector3f Coeur = FVector3f::ZeroVector;
	FVector2f Etage = FVector2f(0.f, 0.f);
	int32 Poses[3] = {};                                // bouts de canal deja montres
	TSharedPtr<FNuageClaque, ESPMode::ThreadSafe> Claque;
	void AllumeSon();
	void Ecoute(const FVector& Oeil, const FVector4f& Sonde, const FVector3f& Tombe, const float* Autour, const FVector3f& Cap);

	TSharedPtr<FNuageSimu, ESPMode::ThreadSafe> Simu;
	double Horloge = 0., ChargeVue = 0.;
	FVector Elan = FVector::ZeroVector, VentSenti = FVector::ZeroVector, Porte = FVector::ZeroVector, PorteVu = FVector::ZeroVector;      // camera emportee : sa vitesse et le vent qu'elle sent (m/s) ; chemin fait ainsi a cette image, et celui deja vu (m)
	FRotator Secousse = FRotator::ZeroRotator; float Bouffee = 0.f;
	FVector Trajet = FVector::ZeroVector;      // chemin de l'observateur pose au sol, dans le repere qui suit l'orage (m)
	float Reserve = 0.f;
	FNuageEclair Eclair, Prochain;      // Prochain : celui que Prepare calcule
	TFuture<TSharedPtr<FNuageClaque, ESPMode::ThreadSafe>> Prepare;
	std::shared_ptr<NuagesSon::FMoteur> Moteur;
	std::shared_ptr<const NuagesSon::FTonnerres> Tonnerres;
	TSharedPtr<SWidget> Menu, PanneauScience;
	FVector3f Releve = FVector3f::ZeroVector;
	float VentIci = 0.f;
	FNuageRegard Regard;
	bool bAccueil = false;    // le menu a deja ete montre
	bool bPlace = false;      // le joueur doit etre pose devant la scene
};

/** Le panneau du menu, dans Menu.cpp. */
TSharedRef<SWidget> NuagesMenu(ANuages* Nuages);

/** L'image des coupes et sa legende, dans Menu.cpp ; et la couleur d'une valeur, de 0 a 1. */
FLinearColor NuagesTeinteVent(float X);
FVector NuagesPousse(FVector Va, const FVector& Air, const FVector& Sol, bool bPose, double Pas);
TSharedRef<SWidget> NuagesScience(ANuages* Nuages, UTextureRenderTarget2D* Toile);
FLinearColor NuagesTeinte(float X);
