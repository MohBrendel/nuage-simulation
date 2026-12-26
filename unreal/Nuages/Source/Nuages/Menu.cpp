// Le menu en jeu : scenes, soleil, temps, son. Gris neutre, pour ne pas voler la vedette au ciel.
#include "Nuages.h"

#include "Brushes/SlateColorBrush.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	const FLinearColor Clair(.80f, .80f, .79f), Moyen(.36f, .37f, .38f), Accent(.86f, .55f, .20f);

	TSharedRef<STextBlock> Mot(const FString& Texte, int32 Taille, const FLinearColor& Couleur)
	{
		return SNew(STextBlock).Text(FText::FromString(Texte)).Font(FCoreStyle::GetDefaultFontStyle("Regular", Taille)).ColorAndOpacity(FSlateColor(Couleur)).AutoWrapText(true);
	}

	TSharedRef<STextBlock> Titre(const FString& Texte) { return Mot(Texte, 11, Clair); }

	FString Virgule(const FString& Nombre) { return Nombre.Replace(TEXT("."), TEXT(",")); }

	/** Nom, valeur ecrite, et curseur. Lit rend une position de 0 a 1, Regle la recoit. */
	TSharedRef<SWidget> Curseur(const FString& Nom, TFunction<FString()> Ecrit, TFunction<float()> Lit, TFunction<void(float)> Regle)
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 4.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f)[ Mot(Nom, 10, Clair) ]
				+ SHorizontalBox::Slot().AutoWidth()[ SNew(STextBlock).Text_Lambda([Ecrit] { return FText::FromString(Virgule(Ecrit())); }).Font(FCoreStyle::GetDefaultFontStyle("Mono", 9)).ColorAndOpacity(FSlateColor(Moyen)) ]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SSlider).IsFocusable(false).SliderBarColor(FLinearColor(.10f, .10f, .105f)).SliderHandleColor(Accent).Value_Lambda([Lit] { return Lit(); }).OnValueChanged_Lambda([Regle](float V) { Regle(V); })
			];
	}

	const FButtonStyle& Bouton()
	{
		static const FSlateRoundedBoxBrush Rien(FLinearColor::Transparent, 6.f), Survol(FLinearColor(.028f, .029f, .031f), 6.f), Appui(FLinearColor(.045f, .046f, .049f), 6.f);
		static const FButtonStyle Style = FButtonStyle().SetNormal(Rien).SetHovered(Survol).SetPressed(Appui).SetNormalPadding(FMargin(0.f)).SetPressedPadding(FMargin(0.f));
		return Style;
	}

	/** Une case a cocher et son nom. */
	TSharedRef<SWidget> Case(const FString& Nom, TFunction<bool()> Est, TFunction<void()> Clique)
	{
		static const FSlateRoundedBoxBrush Plein(Accent, 4.f), Bord(FLinearColor(.16f, .165f, .17f), 4.f), Fond(FLinearColor(.012f, .0125f, .0135f), 2.f);
		return SNew(SButton).ButtonStyle(&Bouton()).IsFocusable(false).ContentPadding(FMargin(0.f)).OnClicked_Lambda([Clique] { Clique(); return FReply::Handled(); })
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 8.f, 8.f, 8.f)
			[
				SNew(SBox).WidthOverride(16.f).HeightOverride(16.f)
				[
					SNew(SBorder).Padding(FMargin(2.f)).BorderImage_Lambda([Est]() -> const FSlateBrush* { return Est() ? &Plein : &Bord; })
					[ SNew(SBorder).BorderImage(&Fond).Visibility_Lambda([Est] { return Est() ? EVisibility::Hidden : EVisibility::HitTestInvisible; }) ]
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ SNew(STextBlock).Text(FText::FromString(Nom)).Font(FCoreStyle::GetDefaultFontStyle("Regular", 10)).ColorAndOpacity(FSlateColor(Clair)) ]
		];
	}

	/** Un titre, puis des boutons cote a cote : un seul choix a la fois. Est : allume ou non ; Clique : ce qu'il change ; Voit : lesquels proposer. */
	TSharedRef<SWidget> Boutons(const FString& Titre_, const TArray<FString>& Noms, TFunction<bool(int32)> Est, TFunction<void(int32)> Clique, TFunction<bool(int32)> Voit = [](int32) { return true; })
	{
		static const FSlateRoundedBoxBrush Choisi(FLinearColor(.075f, .076f, .080f), 6.f), Libre(FLinearColor(.022f, .0225f, .024f), 6.f);
		TSharedRef<SWrapBox> Rang = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.f, 4.f));
		for (int32 I = 0; I < Noms.Num(); ++I)
		{
			Rang->AddSlot()
			[
				SNew(SButton).ButtonStyle(&Bouton()).IsFocusable(false).ContentPadding(FMargin(0.f)).Visibility_Lambda([Voit, I] { return Voit(I) ? EVisibility::Visible : EVisibility::Collapsed; }).OnClicked_Lambda([Clique, I] { Clique(I); return FReply::Handled(); })
				[
					SNew(SBorder).Padding(FMargin(8.f, 4.f)).BorderImage_Lambda([Est, I]() -> const FSlateBrush* { return Est(I) ? &Choisi : &Libre; })
					[ SNew(STextBlock).Text(FText::FromString(Noms[I])).Font(FCoreStyle::GetDefaultFontStyle("Regular", 10)).ColorAndOpacity_Lambda([Est, I] { return FSlateColor(Est(I) ? Clair : Moyen); }) ]
				]
			];
		}
		return SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight().Padding(0.f, 16.f, 0.f, 8.f)[ Mot(Titre_, 9, Moyen) ] + SVerticalBox::Slot().AutoHeight()[ Rang ];
	}

	const TCHAR* Grandeurs[8] = { TEXT("Aucune"), TEXT("Température"), TEXT("Écart de température"), TEXT("Vent"), TEXT("Pression"), TEXT("Humidité"), TEXT("Montée de l'air"), TEXT("Eau et glace") };
	const TCHAR* Unites[8] = { TEXT(""), TEXT("°C"), TEXT("°C"), TEXT("m/s"), TEXT("hPa"), TEXT("%"), TEXT("m/s"), TEXT("g/m³") };

	/** Les reglages de la vue scientifique, a droite du menu. */
	TSharedRef<SWidget> PanneauDeScience(TWeakObjectPtr<ANuages> A)
	{
		auto Lit = [A](TFunction<float(const ANuages&)> F) { return TFunction<float()>([A, F] { return A.IsValid() ? F(*A) : 0.f; }); };
		auto Ecrit = [A](TFunction<FString(const ANuages&)> F) { return TFunction<FString()>([A, F] { return A.IsValid() ? F(*A) : FString(); }); };
		auto Regle = [A](TFunction<void(ANuages&, float)> F) { return TFunction<void(float)>([A, F](float V) { if (A.IsValid()) F(*A, V); }); };
		auto Bascule = [A](int32 FNuageScience::* Quoi) { return TFunction<void(int32)>([A, Quoi](int32 I) { if (A.IsValid()) A->Science.*Quoi ^= 1 << I; }); };
		auto Allume = [A](int32 FNuageScience::* Quoi) { return TFunction<bool(int32)>([A, Quoi](int32 I) { return A.IsValid() && ((A->Science.*Quoi >> I) & 1) != 0; }); };
		auto Prend = [A](int32 FNuageScience::* Quoi) { return TFunction<void(int32)>([A, Quoi](int32 I) { if (A.IsValid()) A->Science.*Quoi = I; }); };
		auto Pris = [A](int32 FNuageScience::* Quoi) { return TFunction<bool(int32)>([A, Quoi](int32 I) { return A.IsValid() && A->Science.*Quoi == I; }); };
		// Un reglage qui ne sert que dans le volume, ou que dans les coupes
		auto Si = [A](bool bVolume, TSharedRef<SWidget> Quoi) { return SNew(SBox).Visibility_Lambda([A, bVolume] { return A.IsValid() && ((A->Science.Coupes & 8) != 0) == bVolume ? EVisibility::Visible : EVisibility::Collapsed; })[ Quoi ]; };
		TArray<FString> Noms; for (const TCHAR* G : Grandeurs) Noms.Add(G);
		TSharedRef<SVerticalBox> Reglages = SNew(SVerticalBox).Visibility_Lambda([A] { return A.IsValid() && A->VoitScience() ? EVisibility::Visible : EVisibility::Collapsed; })
			+ SVerticalBox::Slot().AutoHeight()[ Boutons(TEXT("Montrer"), { TEXT("Tout le volume"), TEXT("Des coupes") }, [A](int32 I) { return A.IsValid() && ((A->Science.Coupes & 8) != 0) == (I == 0); }, [A](int32 I) { if (A.IsValid()) A->Science.Coupes = (A->Science.Coupes & 7) | (I == 0 ? 8 : 0); }) ]
			+ SVerticalBox::Slot().AutoHeight()[ Boutons(TEXT("Affichage"), { TEXT("Dans le ciel"), TEXT("En vue séparée") }, [A](int32 I) { return A.IsValid() && ((A->Science.Coupes >> 2) & 1) == I; }, [A](int32 I) { if (A.IsValid()) A->Science.Coupes = (A->Science.Coupes & 11) | (I << 2); }) ]
			+ SVerticalBox::Slot().AutoHeight()[ Si(false, SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ Case(TEXT("Coupe horizontale"), [Allume] { return Allume(&FNuageScience::Coupes)(0); }, [Bascule] { Bascule(&FNuageScience::Coupes)(0); }) ]
			+ SVerticalBox::Slot().AutoHeight()[ Case(TEXT("Coupe verticale"), [Allume] { return Allume(&FNuageScience::Coupes)(1); }, [Bascule] { Bascule(&FNuageScience::Coupes)(1); }) ]
			+ SVerticalBox::Slot().AutoHeight()[ Curseur(TEXT("Altitude"), Ecrit([](const ANuages& N) { return FString::Printf(TEXT("%.0f m"), N.Science.Altitude); }), Lit([](const ANuages& N) { return FMath::Sqrt(FMath::Max(N.Science.Altitude - N.Plancher, 0.f) / (N.Plafond - N.Plancher)); }), Regle([](ANuages& N, float V) { N.Science.Altitude = FMath::Lerp(N.Plancher, N.Plafond, V * V); })) ]
			+ SVerticalBox::Slot().AutoHeight()[ Curseur(TEXT("Position de la verticale"), Ecrit([](const ANuages& N) { return FString::Printf(TEXT("%+.1f km"), N.Science.Position * .001f); }), Lit([](const ANuages& N) { const float X = N.Science.Position / N.Demi; return .5f + .5f * FMath::Sign(X) * FMath::Sqrt(FMath::Abs(X)); }), Regle([](ANuages& N, float V) { const float X = 2.f * V - 1.f; N.Science.Position = X * FMath::Abs(X) * N.Demi; })) ]) ]
			+ SVerticalBox::Slot().AutoHeight()[ Curseur(TEXT("Zoom de la vue séparée"), Ecrit([](const ANuages& N) { return FString::Printf(TEXT("× %.1f"), N.Science.Zoom); }), Lit([](const ANuages& N) { return FMath::Loge(N.Science.Zoom) / FMath::Loge(20.f); }), Regle([](ANuages& N, float V) { N.Science.Zoom = FMath::Pow(20.f, V); })) ]
			+ SVerticalBox::Slot().AutoHeight()[ Case(TEXT("Garder le nuage"), [A] { return A.IsValid() && A->Science.bNuage; }, [A] { if (A.IsValid()) A->Science.bNuage = !A->Science.bNuage; }) ]
			+ SVerticalBox::Slot().AutoHeight()[ Boutons(TEXT("Couleur de l'air"), Noms, Pris(&FNuageScience::Grandeur), Prend(&FNuageScience::Grandeur)) ]
			+ SVerticalBox::Slot().AutoHeight()[ Si(false, Boutons(TEXT("Vent"), { TEXT("Rien"), TEXT("Flèches"), TEXT("Lignes de courant") }, Pris(&FNuageScience::Vecteurs), Prend(&FNuageScience::Vecteurs))) ]
			+ SVerticalBox::Slot().AutoHeight()[ Si(true, Boutons(TEXT("Vent"), { TEXT("Rien"), TEXT("Lignes partout") }, [A](int32 I) { return A.IsValid() && (A->Science.Vecteurs > 0) == (I == 1); }, [A](int32 I) { if (A.IsValid()) A->Science.Vecteurs = 2 * I; })) ]
			+ SVerticalBox::Slot().AutoHeight()[ Si(true, Curseur(TEXT("Nombre de lignes"), Ecrit([](const ANuages& N) { return FString::Printf(TEXT("%.0f"), N.Science.Densite * 12544.f); }), Lit([](const ANuages& N) { return N.Science.Densite; }), Regle([](ANuages& N, float V) { N.Science.Densite = V; }))) ]
			+ SVerticalBox::Slot().AutoHeight()[ SNew(SBox).Padding(FMargin(0.f, 16.f, 0.f, 0.f))[ Mot(TEXT("Superposer"), 9, Moyen) ] ]
			+ SVerticalBox::Slot().AutoHeight()[ Case(TEXT("Pression"), [Allume] { return Allume(&FNuageScience::Couches)(0); }, [Bascule] { Bascule(&FNuageScience::Couches)(0); }) ]
			+ SVerticalBox::Slot().AutoHeight()[ Case(TEXT("Bord du nuage"), [Allume] { return Allume(&FNuageScience::Couches)(1); }, [Bascule] { Bascule(&FNuageScience::Couches)(1); }) ];
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ Case(TEXT("Vue scientifique (V)"), [A] { return A.IsValid() && A->VoitScience(); }, [A] { if (A.IsValid()) A->OuvreScience(); }) ]
			+ SVerticalBox::Slot().AutoHeight()[ Reglages ];
	}
}

namespace
{
	float Valeur(const ANuages& N, const TCHAR* Cle, float Sinon = 0.f) { const float* V = N.Atelier.Find(Cle); return V ? *V : Sinon; }

	/** Combien de mailles donneraient ces reglages, en millions, et leur taille au centre (m). Meme calcul que largeurs() et couches() de carte.py. */
	FVector2f Mailles(const ANuages& N)
	{
		auto Serre = [](float E) { return E > 0.f ? FMath::Sinh(E * .5f) / (E * .5f) : 1.f; }; const float Ez = Valeur(N, TEXT("ETIRE_Z")), C = FMath::RoundToFloat(Valeur(N, TEXT("RESOLUTION"), 96.f) / 16.f) * 16.f;
		const float Dx = Valeur(N, TEXT("LARGEUR"), 10.f) * 1000.f / C / Serre(Valeur(N, TEXT("ETIRE"))), Nz = Valeur(N, TEXT("HAUTEUR"), 10.f) * 1000.f / Dx / (Ez > 0.f ? FMath::Sinh(Ez) / Ez : 1.f);
		return FVector2f(C * C * Nz * 1e-6f, Dx);
	}

	TSharedRef<SWidget> Commande(const FString& Texte, TFunction<bool()> Voit, TFunction<void()> Fait)
	{
		static const FSlateRoundedBoxBrush Plein(FLinearColor(.075f, .076f, .080f), 6.f);
		return SNew(SButton).ButtonStyle(&Bouton()).IsFocusable(false).ContentPadding(FMargin(0.f)).Visibility_Lambda([Voit] { return Voit() ? EVisibility::Visible : EVisibility::Collapsed; }).OnClicked_Lambda([Fait] { Fait(); return FReply::Handled(); })
			[ SNew(SBorder).Padding(FMargin(12.f, 8.f)).BorderImage(&Plein)[ Mot(Texte, 10, Clair) ] ];
	}

	/** Le soleil a la main, ou l'heure, la date et le lieu qui le placent. */
	TSharedRef<SWidget> PanneauCiel(TWeakObjectPtr<ANuages> A)
	{
		auto Un = [A](bool bJournee, const FString& Nom, TFunction<FString(const ANuages&)> Ecrit, TFunction<float(const ANuages&)> Lit, TFunction<void(ANuages&, float)> Regle)
		{
			return SNew(SBox).Visibility_Lambda([A, bJournee] { return A.IsValid() && A->bJournee == bJournee ? EVisibility::Visible : EVisibility::Collapsed; })
				[ Curseur(Nom, [A, Ecrit] { return A.IsValid() ? Ecrit(*A) : FString(); }, [A, Lit] { return A.IsValid() ? FMath::Clamp(Lit(*A), 0.f, 1.f) : 0.f; }, [A, Regle](float V) { if (A.IsValid()) Regle(*A, V); }) ];
		};
		auto Date = [](const ANuages& N)
		{
			static const TCHAR* Mois[12] = { TEXT("janvier"), TEXT("février"), TEXT("mars"), TEXT("avril"), TEXT("mai"), TEXT("juin"), TEXT("juillet"), TEXT("août"), TEXT("septembre"), TEXT("octobre"), TEXT("novembre"), TEXT("décembre") }; static const int32 Longs[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
			int32 Jour = FMath::Clamp(int32(N.JourAnnee), 0, 364), M = 0; while (Jour >= Longs[M]) Jour -= Longs[M++]; return FString::Printf(TEXT("%d %s"), Jour + 1, Mois[M]);
		};
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ Boutons(TEXT("Aller"), { TEXT("Départ"), TEXT("Tout près"), TEXT("Dessous"), TEXT("Dedans"), TEXT("Au-dessus"), TEXT("Loin"), TEXT("Très loin") }, [](int32) { return false; }, [A](int32 I) { if (A.IsValid()) A->Va(I); }) ]
			+ SVerticalBox::Slot().AutoHeight()[ Boutons(TEXT("Lumière"), { TEXT("Midi"), TEXT("Matin"), TEXT("Contre-jour"), TEXT("Couchant"), TEXT("Crépuscule"), TEXT("Nuit") }, [](int32) { return false; }, [A](int32 I) { if (A.IsValid()) A->Lumiere(I); }) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)[ Case(TEXT("Heure et saisons"), [A] { return A.IsValid() && A->bJournee; }, [A] { if (A.IsValid()) A->bJournee = !A->bJournee; }) ]
			+ SVerticalBox::Slot().AutoHeight()[ Un(false, TEXT("Hauteur du soleil"), [](const ANuages& N) { return FString::Printf(TEXT("%.0f°"), N.HautSoleil); }, [](const ANuages& N) { return (N.HautSoleil + 20.f) / 100.f; }, [](ANuages& N, float V) { N.HautSoleil = V * 100.f - 20.f; }) ]
			+ SVerticalBox::Slot().AutoHeight()[ Un(false, TEXT("Direction du soleil"), [](const ANuages& N) { return FString::Printf(TEXT("%.0f°"), N.CapSoleil); }, [](const ANuages& N) { return N.CapSoleil / 360.f; }, [](ANuages& N, float V) { N.CapSoleil = V * 360.f; }) ]
			+ SVerticalBox::Slot().AutoHeight()[ Un(true, TEXT("Heure"), [](const ANuages& N) { const int32 T = int32(N.Heure * 60.f); return FString::Printf(TEXT("%d h %02d"), T / 60 % 24, T % 60); }, [](const ANuages& N) { return N.Heure / 24.f; }, [](ANuages& N, float V) { N.Heure = FMath::Min(V * 24.f, 23.99f); }) ]
			+ SVerticalBox::Slot().AutoHeight()[ Un(true, TEXT("Un jour dure"), [](const ANuages& N) { return N.DureeJour < 60.f ? FString::Printf(TEXT("%.0f min"), N.DureeJour) : FString(TEXT("l'heure du nuage")); }, [](const ANuages& N) { return FMath::Loge(N.DureeJour) / FMath::Loge(60.f); }, [](ANuages& N, float V) { N.DureeJour = V > .985f ? 60.f : FMath::Min(FMath::RoundToFloat(FMath::Pow(60.f, V)), 59.f); }) ]
			+ SVerticalBox::Slot().AutoHeight()[ Un(true, TEXT("Date"), Date, [](const ANuages& N) { return N.JourAnnee / 365.f; }, [](ANuages& N, float V) { N.JourAnnee = FMath::Min(V * 365.f, 364.9f); }) ]
			+ SVerticalBox::Slot().AutoHeight()[ Un(true, TEXT("Une saison dure"), [](const ANuages& N) { return N.DureeSaison < .5f ? FString(TEXT("date fixe")) : FString::Printf(TEXT("%.0f jours"), N.DureeSaison); }, [](const ANuages& N) { return N.DureeSaison / 30.f; }, [](ANuages& N, float V) { N.DureeSaison = FMath::RoundToFloat(V * 30.f); }) ]
			+ SVerticalBox::Slot().AutoHeight()[ Un(true, TEXT("Latitude"), [](const ANuages& N) { return FString::Printf(TEXT("%.0f° %s"), FMath::Abs(N.Latitude), N.Latitude < 0.f ? TEXT("sud") : TEXT("nord")); }, [](const ANuages& N) { return .5f + N.Latitude / 130.f; }, [](ANuages& N, float V) { N.Latitude = FMath::RoundToFloat(V * 130.f - 65.f); }) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 16.f, 0.f, 0.f)[ SNew(STextBlock).AutoWrapText(true).Font(FCoreStyle::GetDefaultFontStyle("Regular", 9)).ColorAndOpacity(FSlateColor(Moyen)).Visibility_Lambda([A] { return A.IsValid() && A->bJournee ? EVisibility::Visible : EVisibility::Collapsed; })
				.Text_Lambda([A] { return A.IsValid() ? FText::FromString(FString::Printf(TEXT("Air : %+.0f °C par rapport au plein été. L'air met quelques minutes à suivre la date."), A->Saison())) : FText::GetEmpty(); }) ]
			+ SVerticalBox::Slot().AutoHeight()[ Boutons(TEXT("Déclencher un éclair"), { TEXT("Dans le nuage"), TEXT("En nappe"), TEXT("Vers un autre nuage"), TEXT("Vers l'air"), TEXT("Vers le sol"), TEXT("Positif"), TEXT("Par ciel bleu"), TEXT("Ascendant"), TEXT("Araignée"), TEXT("En chapelet"), TEXT("En boule"), TEXT("Farfadets"), TEXT("Halo"), TEXT("Elfe"), TEXT("Jet bleu"), TEXT("Jet géant") }, [](int32) { return false; }, [A](int32 I) { if (A.IsValid()) A->EclairVoulu = I; }) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)[ Mot(TEXT("Les cinq derniers se passent au-dessus de l'orage : choisis « Nuit » et « Très loin »."), 9, Moyen) ];
	}

	/** Le bac a sable : on choisit quoi poser, on clique sur le sol, on regle. */
	TSharedRef<SWidget> PanneauBac(TWeakObjectPtr<ANuages> A)
	{
		// L'objet choisi, ou rien
		auto Pris = [A]() -> FNuageObjet* { return A.IsValid() && A->Bac.IsValidIndex(A->Choisi) ? &A->Bac[A->Choisi] : nullptr; };
		auto Un = [A, Pris](const FString& Nom, TFunction<FString(const FNuageObjet&)> Ecrit, TFunction<float(const FNuageObjet&)> Lit, TFunction<void(FNuageObjet&, float)> Regle, TFunction<bool(const FNuageObjet&)> Sert)
		{
			return SNew(SBox).Visibility_Lambda([Pris, Sert] { const FNuageObjet* O = Pris(); return O && Sert(*O) ? EVisibility::Visible : EVisibility::Collapsed; })
				[ Curseur(Nom, [Pris, Ecrit] { const FNuageObjet* O = Pris(); return O ? Ecrit(*O) : FString(); }, [Pris, Lit] { const FNuageObjet* O = Pris(); return O ? FMath::Clamp(Lit(*O), 0.f, 1.f) : 0.f; }, [A, Pris, Regle](float V) { if (FNuageObjet* O = Pris()) { Regle(*O, V); A->bBacChange = true; } }) ];
		};
		auto Toujours = [](const FNuageObjet&) { return true; }; auto Air = [](const FNuageObjet& O) { return O.Sorte < 3; };
		// Force la plus grande de chaque sorte : temperature, humidite, pression, relief
		auto Plus = [](const FNuageObjet& O) { static const float M[5] = { 15.f, 60.f, 6.f, 3500.f, 1.f }; return M[FMath::Clamp(O.Sorte, 0, 4)]; };
		auto Long = [](float M) { return FMath::Loge(M / 300.f) / FMath::Loge(30.f); }; auto Metres = [](float V) { return 300.f * FMath::Pow(30.f, V); };      // de 300 m a 9 km
		auto Dit = [](float M) { return FString::Printf(TEXT("%.1f km"), M * .001f); };
		TSharedRef<SVerticalBox> Corps = SNew(SVerticalBox).Visibility_Lambda([A] { return A.IsValid() && A->bTerre ? EVisibility::Visible : EVisibility::Collapsed; })
			+ SVerticalBox::Slot().AutoHeight()[ Boutons(TEXT("Choisis, puis clique sur le sol"), { TEXT("Chaleur"), TEXT("Froid"), TEXT("Air humide"), TEXT("Air sec"), TEXT("Dépression"), TEXT("Anticyclone"), TEXT("Montagne"), TEXT("Eau") }, [A](int32 I) { return A.IsValid() && A->Outil == I; }, [A](int32 I) { if (A.IsValid()) A->Outil = A->Outil == I ? -1 : I; }) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)[ Mot(TEXT("Clique sur un objet pour le régler, garde appuyé pour le déplacer. Clic droit : regarder."), 9, Moyen) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 16.f, 0.f, 0.f)[ Mot(TEXT("Vent"), 9, Moyen) ]
			+ SVerticalBox::Slot().AutoHeight()[ Curseur(TEXT("Force"), [A] { return A.IsValid() ? FString::Printf(TEXT("%.0f m/s"), A->VentForce) : FString(); }, [A] { return A.IsValid() ? A->VentForce / 30.f : 0.f; }, [A](float V) { if (A.IsValid()) { A->VentForce = V * 30.f; A->bBacChange = true; } }) ]
			+ SVerticalBox::Slot().AutoHeight()[ Curseur(TEXT("Direction"), [A] { return A.IsValid() ? FString::Printf(TEXT("%.0f°"), A->VentCap) : FString(); }, [A] { return A.IsValid() ? A->VentCap / 360.f : 0.f; }, [A](float V) { if (A.IsValid()) { A->VentCap = V * 360.f; A->bBacChange = true; } }) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 16.f, 0.f, 0.f)[ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 9)).ColorAndOpacity(FSlateColor(Moyen)).Text_Lambda([Pris]
			{
				static const TCHAR* Noms[5] = { TEXT("Zone de température"), TEXT("Zone d'humidité"), TEXT("Zone de pression"), TEXT("Montagne"), TEXT("Eau") }; const FNuageObjet* O = Pris();
				return FText::FromString(O ? FString(Noms[FMath::Clamp(O->Sorte, 0, 4)]) : FString(TEXT("Aucun objet choisi")));
			}) ]
			+ SVerticalBox::Slot().AutoHeight()[ Un(TEXT("Force"), [](const FNuageObjet& O) { return O.Sorte == 0 ? FString::Printf(TEXT("%+.1f °C"), O.Force) : O.Sorte == 1 ? FString::Printf(TEXT("%+.0f %%"), O.Force) : O.Sorte == 2 ? FString::Printf(TEXT("%+.1f hPa"), O.Force) : FString::Printf(TEXT("%.0f m"), O.Force); },
				[Plus](const FNuageObjet& O) { return O.Sorte == 3 ? O.Force / Plus(O) : .5f + .5f * O.Force / Plus(O); }, [Plus](FNuageObjet& O, float V) { O.Force = O.Sorte == 3 ? V * Plus(O) : (2.f * V - 1.f) * Plus(O); }, [](const FNuageObjet& O) { return O.Sorte != 4; }) ]
			+ SVerticalBox::Slot().AutoHeight()[ Un(TEXT("Longueur"), [Dit](const FNuageObjet& O) { return Dit(2.f * O.A); }, [Long](const FNuageObjet& O) { return Long(O.A); }, [Metres](FNuageObjet& O, float V) { O.A = Metres(V); }, Toujours) ]
			+ SVerticalBox::Slot().AutoHeight()[ Un(TEXT("Largeur"), [Dit](const FNuageObjet& O) { return Dit(2.f * O.B); }, [Long](const FNuageObjet& O) { return Long(O.B); }, [Metres](FNuageObjet& O, float V) { O.B = Metres(V); }, Toujours) ]
			+ SVerticalBox::Slot().AutoHeight()[ Un(TEXT("Orientation"), [](const FNuageObjet& O) { return FString::Printf(TEXT("%.0f°"), O.Angle); }, [](const FNuageObjet& O) { return O.Angle / 180.f; }, [](FNuageObjet& O, float V) { O.Angle = V * 180.f; }, Toujours) ]
			+ SVerticalBox::Slot().AutoHeight()[ Un(TEXT("Épaisseur d'air"), [](const FNuageObjet& O) { return FString::Printf(TEXT("%.0f m"), O.Haut); }, [](const FNuageObjet& O) { return (O.Haut - 200.f) / 5800.f; }, [](FNuageObjet& O, float V) { O.Haut = 200.f + 5800.f * V; }, Air) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 16.f, 0.f, 0.f)
			[
				SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.f, 4.f))
				+ SWrapBox::Slot()[ Commande(TEXT("Supprimer"), [Pris] { return Pris() != nullptr; }, [A] { if (A.IsValid()) A->Supprime(); }) ]
				+ SWrapBox::Slot()[ Commande(TEXT("Tout enlever"), [A] { return A.IsValid() && A->Bac.Num() > 0; }, [A] { if (A.IsValid()) A->Vide(); }) ]
				+ SWrapBox::Slot()[ Commande(TEXT("Remettre"), [A] { return A.IsValid() && A->Enleves.Num() > 0; }, [A] { if (A.IsValid()) A->Remet(); }) ]
				+ SWrapBox::Slot()[ Commande(TEXT("Recommencer l'air"), [] { return true; }, [A] { if (A.IsValid()) A->ChangeScene(FString(A->Depart)); }) ]
			];
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ SNew(SBox).Padding(FMargin(0.f, 8.f, 0.f, 0.f))[ Commande(TEXT("Ouvrir le bac à sable"), [A] { return A.IsValid() && !A->bTerre; }, [A] { if (A.IsValid()) A->ChangeScene(TEXT("bac")); }) ] ]
			+ SVerticalBox::Slot().AutoHeight()[ Corps ];
	}

	/** L'atelier : l'air de la scene ouverte, et le bouton qui calcule la scene qui en nait. */
	TSharedRef<SWidget> PanneauAtelier(TWeakObjectPtr<ANuages> A)
	{
		TSharedRef<SScrollBox> Liste = SNew(SScrollBox); FString Groupe;
		auto Sert = [A](const FString& Cle) { return A.IsValid() && A->Atelier.Contains(Cle); };
		for (const FNuageCurseur& R : A->Curseurs)
		{
			if (R.Groupe != Groupe) { Liste->AddSlot().Padding(0.f, Groupe.IsEmpty() ? 0.f : 24.f, 8.f, 0.f)[ Titre(R.Groupe) ]; Groupe = R.Groupe; }
			const bool bLog = R.Min > 0.f && R.Max / R.Min > 100.f;
			Liste->AddSlot().Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(SBox).Visibility_Lambda([Sert, Cle = R.Cle] { return Sert(Cle) ? EVisibility::Visible : EVisibility::Collapsed; })
				[
					Curseur(R.Nom,
						[A, R] { if (!A.IsValid()) return FString(); FString S = FString::SanitizeFloat(FMath::RoundToDouble(Valeur(*A, *R.Cle) * FMath::Pow(10., double(R.Decimales))) / FMath::Pow(10., double(R.Decimales)), 0); if (!R.Unite.IsEmpty()) S += TEXT(" ") + R.Unite; return S; },
						[A, R, bLog] { const float V = A.IsValid() ? FMath::Clamp(Valeur(*A, *R.Cle, R.Min), R.Min, R.Max) : R.Min; return bLog ? FMath::Loge(V / R.Min) / FMath::Loge(R.Max / R.Min) : (V - R.Min) / (R.Max - R.Min); },
						[A, R, bLog](float V) { if (A.IsValid()) { const float X = bLog ? R.Min * FMath::Pow(R.Max / R.Min, V) : FMath::Lerp(R.Min, R.Max, V), P = FMath::Pow(10.f, float(R.Decimales)); A->Atelier.Add(R.Cle, FMath::RoundToFloat(X * P) / P); } })
				]
			];
		}
		TSharedRef<SVerticalBox> Bas = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 16.f, 0.f, 4.f)[ SNew(STextBlock).AutoWrapText(true).Font(FCoreStyle::GetDefaultFontStyle("Mono", 9)).ColorAndOpacity_Lambda([A] { return FSlateColor(A.IsValid() && Mailles(*A).X > 12.f ? Accent : Moyen); }).Text_Lambda([A]
			{
				if (!A.IsValid()) return FText::GetEmpty();
				const FVector2f M = Mailles(*A); return FText::FromString(Virgule(FString::Printf(TEXT("Mailles de %.0f m au centre, %.1f millions, %.1f Go%s"), M.Y, M.X, M.X * .41f, M.X > 12.f ? TEXT(" : trop pour la carte") : TEXT(""))));
			}) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 8.f)[ SNew(SEditableTextBox).HintText(FText::FromString(TEXT("Nom de la scène"))).Text_Lambda([A] { return A.IsValid() ? FText::FromString(A->NomScene) : FText::GetEmpty(); }).OnTextChanged_Lambda([A](const FText& T) { if (A.IsValid()) A->NomScene = T.ToString().Left(40); }) ]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)[ Commande(TEXT("Générer"), [A] { return A.IsValid() && !A->Travaille(); }, [A] { if (A.IsValid() && Mailles(*A).X <= 12.f) A->Genere(); }) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)[ Commande(TEXT("Annuler"), [A] { return A.IsValid() && A->Travaille(); }, [A] { if (A.IsValid()) A->Annule(); }) ]
				+ SHorizontalBox::Slot().AutoWidth()[ Commande(TEXT("Remettre d'origine"), [] { return true; }, [A] { if (A.IsValid()) A->RemetAtelier(); }) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f, 0.f, 0.f)[ SNew(SProgressBar).Percent_Lambda([A] { return TOptional<float>(A.IsValid() ? FMath::Max(A->Progres, 0.f) : 0.f); }).FillColorAndOpacity(FSlateColor(Accent)).Visibility_Lambda([A] { return A.IsValid() && A->Travaille() ? EVisibility::Visible : EVisibility::Collapsed; }) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)[ SNew(STextBlock).AutoWrapText(true).Font(FCoreStyle::GetDefaultFontStyle("Regular", 9)).ColorAndOpacity_Lambda([A] { return FSlateColor(A.IsValid() && A->Progres < 0.f ? Accent : Moyen); }).Text_Lambda([A] { return A.IsValid() ? FText::FromString(A->Etat) : FText::GetEmpty(); }) ];
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 16.f)[ Mot(TEXT("Change l'air de la scène ouverte et génère la tienne."), 9, Moyen) ]
			+ SVerticalBox::Slot().AutoHeight()[ SNew(SBox).MaxDesiredHeight(560.f)[ Liste ] ]
			+ SVerticalBox::Slot().AutoHeight()[ Bas ];
	}
}

FLinearColor NuagesTeinte(float X)
{
	static const FLinearColor C[5] = { FLinearColor(.018f, .055f, .36f), FLinearColor(.075f, .36f, .68f), FLinearColor(.74f, .77f, .72f), FLinearColor(.90f, .36f, .07f), FLinearColor(.38f, .010f, .022f) };
	const float Y = FMath::Clamp(X, 0.f, 1.f) * 4.f; const int32 I = FMath::Min(int32(Y), 3); return FMath::Lerp(C[I], C[I + 1], Y - I);
}

/** Comme TeinteVent() dans Science.usf. */
FLinearColor NuagesTeinteVent(float X)
{
	const FLinearColor A(.08f, .46f, .50f), B(.20f, .75f, .22f), C(1.f, .92f, .25f); return X < .5f ? FMath::Lerp(A, B, X * 2.f) : FMath::Lerp(B, C, X * 2.f - 1.f);
}

/** Comme PasRond() dans Science.usf. */
static float PasRond(float Etendue)
{
	const float Gros = FMath::Max(Etendue, 1e-3f) / 9.f, Dix = FMath::Pow(10.f, FMath::FloorToFloat(FMath::LogX(10.f, Gros))); return Dix * (Gros > 5.f * Dix ? 10.f : Gros > 2.f * Dix ? 5.f : Gros > Dix ? 2.f : 1.f);
}

TSharedRef<SWidget> NuagesScience(ANuages* Nuages, UTextureRenderTarget2D* Toile)
{
	static const FSlateRoundedBoxBrush Fond(FLinearColor(.012f, .0125f, .0135f, .88f), 8.f);
	TWeakObjectPtr<ANuages> A = Nuages; TSharedRef<FSlateBrush> Image = MakeShared<FSlateBrush>(); Image->SetResourceObject(Toile); Image->ImageSize = FVector2D(1920.f, 1080.f);
	TSharedRef<SHorizontalBox> Echelle = SNew(SHorizontalBox);
	for (int32 I = 0; I < 40; ++I) Echelle->AddSlot().FillWidth(1.f)[ SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(NuagesTeinte((I + .5f) / 40.f))) ];
	TSharedRef<SHorizontalBox> EchelleVent = SNew(SHorizontalBox);
	for (int32 I = 0; I < 40; ++I) EchelleVent->AddSlot().FillWidth(1.f)[ SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(NuagesTeinteVent((I + .5f) / 40.f))) ];
	auto Borne = [A](float Part)
	{
		return SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Mono", 9)).ColorAndOpacity(FSlateColor(Clair)).Text_Lambda([A, Part]
		{
			if (!A.IsValid()) return FText::GetEmpty();
			const int32 G = A->Science.Grandeur; float Bas = A->Bornes.X, Haut = A->Bornes.Y;
			if (G == 2 || G == 4 || G == 6) { Haut = FMath::Max(FMath::Abs(Bas), FMath::Abs(Haut)); Bas = -Haut; }      // comme Science.usf : zero au milieu
			const float V = FMath::Lerp(Bas, Haut, Part); return FText::FromString(FMath::Abs(Haut - Bas) < 10.f ? Virgule(FString::Printf(TEXT("%.1f"), V)) : FString::Printf(TEXT("%.0f"), V));
		});
	};
	return SNew(SOverlay).Visibility(EVisibility::HitTestInvisible)
		+ SOverlay::Slot()[ SNew(SImage).Image_Lambda([Image]() -> const FSlateBrush* { return &Image.Get(); }) ]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0.f, 0.f, 0.f, 24.f)
		[
			SNew(SBorder).BorderImage(&Fond).Padding(FMargin(16.f, 12.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Mono", 10)).ColorAndOpacity(FSlateColor(Clair)).Text_Lambda([A] { return A.IsValid() ? FText::FromString(Virgule(A->MesureIci())) : FText::GetEmpty(); }) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f, 0.f, 0.f)
				[
					SNew(SVerticalBox).Visibility_Lambda([A] { return A.IsValid() && A->Science.Grandeur > 0 ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 9)).ColorAndOpacity(FSlateColor(Moyen)).Text_Lambda([A] { const int32 G = A.IsValid() ? A->Science.Grandeur : 0; return FText::FromString(FString::Printf(TEXT("%s, %s"), Grandeurs[G], Unites[G])); }) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)[ SNew(SBox).WidthOverride(400.f).HeightOverride(8.f)[ Echelle ] ]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Left)[ Borne(0.f) ]
						+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Center)[ Borne(.5f) ]
						+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right)[ Borne(1.f) ]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
				[
					SNew(SVerticalBox).Visibility_Lambda([A] { return A.IsValid() && (A->Science.Coupes & 8) != 0 && A->Science.Vecteurs > 0 ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 9)).ColorAndOpacity(FSlateColor(Moyen)).Text_Lambda([A] { return FText::FromString(FString::Printf(TEXT("Lignes de vent, de 0 à %.0f m/s"), A.IsValid() ? A->Bornes.W : 0.f)); }) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)[ SNew(SBox).WidthOverride(400.f).HeightOverride(8.f)[ EchelleVent ] ]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
				[
					SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 9)).ColorAndOpacity(FSlateColor(Moyen)).Visibility_Lambda([A] { return A.IsValid() && (A->Science.Couches & 1) != 0 ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					.Text_Lambda([A] { if (!A.IsValid()) return FText::GetEmpty(); const float Pas = PasRond(A->Bornes.Z); return FText::FromString(Virgule((A->Science.Coupes & 8) != 0 ? FString::Printf(TEXT("Pression : une surface tous les %g hPa, violette si elle est basse, blanche si elle est haute"), Pas) : FString::Printf(TEXT("Pression : une ligne tous les %g hPa"), Pas))); })
				]
			]
		];
}

TSharedRef<SWidget> NuagesMenu(ANuages* Nuages)
{
	static const FSlateColorBrush Fond(FLinearColor(.012f, .0125f, .0135f, .94f)), Filet(Accent), Vide(FLinearColor::Transparent);
	static const FSlateRoundedBoxBrush Choisi(FLinearColor(.055f, .056f, .060f), 6.f), Rien(FLinearColor::Transparent, 6.f);
	TWeakObjectPtr<ANuages> A = Nuages;

	auto Garde = [](const FGeometry&, const FPointerEvent&) { return FReply::Handled(); };      // un clic sur un panneau ne traverse pas jusqu'au sol du bac a sable
	TSharedRef<SScrollBox> Liste = SNew(SScrollBox);
	FString Groupe;
	for (const FNuageChoix& C : Nuages->Choix)
	{
		if (C.Cle == TEXT("bac")) continue;      // il a son onglet
		if (C.Groupe != Groupe) { Liste->AddSlot().Padding(12.f, Groupe.IsEmpty() ? 0.f : 24.f, 0.f, 8.f)[ Titre(C.Groupe) ]; Groupe = C.Groupe; }
		int32 Tiret = 0; const bool bVariante = C.Cle.FindChar(TEXT('-'), Tiret); const FString Mere = bVariante ? C.Cle.Left(Tiret) : C.Cle;      // cumulus-petits : une variante, montree sous la scene ouverte
		auto Ici = [A, Cle = C.Cle] { return A.IsValid() && A->Depart == Cle; };
		Liste->AddSlot().Padding(0.f, 0.f, 8.f, 2.f)
		[
			SNew(SButton).ButtonStyle(&Bouton()).IsFocusable(false).ContentPadding(FMargin(bVariante ? 16.f : 0.f, 0.f, 0.f, 0.f))
			.Visibility_Lambda([A, Mere, bVariante] { return !bVariante || (A.IsValid() && (A->Depart == Mere || A->Depart.StartsWith(Mere + TEXT("-")))) ? EVisibility::Visible : EVisibility::Collapsed; })
			.OnClicked_Lambda([A, Cle = C.Cle] { if (A.IsValid()) A->ChangeScene(Cle); return FReply::Handled(); })
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).WidthOverride(2.f)[ SNew(SBorder).BorderImage_Lambda([Ici]() -> const FSlateBrush* { return Ici() ? &Filet : &Vide; }) ] ]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[ SNew(SBorder).Padding(FMargin(12.f, 8.f)).BorderImage_Lambda([Ici]() -> const FSlateBrush* { return Ici() ? &Choisi : &Rien; })
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[ Mot(C.Titre, 11, Clair) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[ SNew(SBox).Visibility_Lambda([Ici] { return Ici() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })[ Mot(C.Phrase, 9, Moyen) ] ]
				] ]
			]
		];
	}

	auto Regle = [A](TFunction<void(ANuages&, float)> F) { return TFunction<void(float)>([A, F](float V) { if (A.IsValid()) F(*A, V); }); };
	auto Lit = [A](TFunction<float(const ANuages&)> F) { return TFunction<float()>([A, F] { return A.IsValid() ? F(*A) : 0.f; }); };
	auto Ecrit = [A](TFunction<FString(const ANuages&)> F) { return TFunction<FString()>([A, F] { return A.IsValid() ? F(*A) : FString(); }); };
	static const int32 Parts[4] = { 100, 125, 150, 200 };
	// A droite, un panneau a la fois ; recliquer sur son nom le ferme
	const TSharedRef<SWidget> Onglets = Boutons(TEXT("Réglages"), { TEXT("Ciel"), TEXT("Science"), TEXT("Atelier"), TEXT("Bac à sable") }, [A](int32 I) { return A.IsValid() && A->Onglet == I; }, [A](int32 I) { if (A.IsValid()) A->Onglet = A->Onglet == I ? -1 : I; });
	auto Page = [A](int32 I, TSharedRef<SWidget> Quoi) { return SNew(SBox).Visibility_Lambda([A, I] { return A.IsValid() && A->Onglet == I ? EVisibility::Visible : EVisibility::Collapsed; })[ Quoi ]; };
	return SNew(SHorizontalBox)
	+ SHorizontalBox::Slot().AutoWidth()
	[
		SNew(SBox).WidthOverride(320.f)
		[
			SNew(SBorder).BorderImage(&Fond).Padding(FMargin(16.f, 24.f)).OnMouseButtonDown_Lambda(Garde)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().FillHeight(1.f)[ Liste ]
				+ SVerticalBox::Slot().AutoHeight().Padding(12.f, 16.f, 12.f, 0.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[ Titre(TEXT("Lecture")) ]
					+ SVerticalBox::Slot().AutoHeight()[ Curseur(TEXT("Vitesse du temps"), Ecrit([](const ANuages& N) { if (N.Vitesse < .5f) return FString(TEXT("pause")); return !N.bRecule && N.Allure > 0.f && N.Allure < .7f * N.Vitesse ? FString::Printf(TEXT("× %.0f, la carte suit à × %.0f"), N.Vitesse, N.Allure) : FString::Printf(TEXT("× %.0f"), N.Vitesse); }), Lit([](const ANuages& N) { return FMath::Sqrt(N.Vitesse / 150.f); }), Regle([](ANuages& N, float V) { N.Vitesse = V < .06f ? 0.f : 150.f * V * V; })) ]
					+ SVerticalBox::Slot().AutoHeight()[ Case(TEXT("Revenir en arrière (R)"), [A] { return A.IsValid() && A->bRecule; }, [A] { if (A.IsValid()) A->bRecule = !A->bRecule; }) ]
					+ SVerticalBox::Slot().AutoHeight()[ Curseur(TEXT("Vitesse de vol"), Ecrit([](const ANuages& N) { return N.VitesseVol < 1000.f ? FString::Printf(TEXT("%.0f m/s"), N.VitesseVol) : FString::Printf(TEXT("%.1f km/s"), N.VitesseVol * .001f); }), Lit([](const ANuages& N) { return FMath::Loge(N.VitesseVol / 10.f) / FMath::Loge(2000.f); }), Regle([](ANuages& N, float V) { N.VitesseVol = 10.f * FMath::Pow(2000.f, V); })) ]
					+ SVerticalBox::Slot().AutoHeight()[ Case(TEXT("Emporté et secoué par le vent"), [A] { return A.IsValid() && A->bEmporte; }, [A] { if (A.IsValid()) A->bEmporte = !A->bEmporte; }) ]
					+ SVerticalBox::Slot().AutoHeight()[ Curseur(TEXT("Son"), Ecrit([](const ANuages& N) { return FString::Printf(TEXT("%.0f %%"), N.Son * 100.f); }), Lit([](const ANuages& N) { return N.Son / 1.5f; }), Regle([](ANuages& N, float V) { N.Son = V * 1.5f; })) ]
					+ SVerticalBox::Slot().AutoHeight()[ Curseur(TEXT("Tonnerre"), Ecrit([](const ANuages& N) { return FString::Printf(TEXT("%.0f %%"), N.SonTonnerre * 100.f); }), Lit([](const ANuages& N) { return N.SonTonnerre / 2.f; }), Regle([](ANuages& N, float V) { N.SonTonnerre = V * 2.f; })) ]
					+ SVerticalBox::Slot().AutoHeight()[ Curseur(TEXT("Vent"), Ecrit([](const ANuages& N) { return FString::Printf(TEXT("%.0f %%"), N.SonVent * 100.f); }), Lit([](const ANuages& N) { return N.SonVent / 2.f; }), Regle([](ANuages& N, float V) { N.SonVent = V * 2.f; })) ]
					+ SVerticalBox::Slot().AutoHeight()[ Curseur(TEXT("Netteté"), Ecrit([](const ANuages& N) { return FString::Printf(TEXT("%.0f %%"), N.Nettete * 100.f); }), Lit([](const ANuages& N) { return (N.Nettete - .3f) / .7f; }), Regle([](ANuages& N, float V) { N.RegleNettete(.3f + .7f * V); })) ]
					+ SVerticalBox::Slot().AutoHeight()[ Boutons(TEXT("Finesse du calcul, sans recommencer le nuage"), { TEXT("Scène"), TEXT("× 1,25"), TEXT("× 1,5"), TEXT("× 2") }, [A](int32 I) { return A.IsValid() && A->Finesse == Parts[I]; }, [A](int32 I) { if (A.IsValid()) A->Affine(Parts[I]); }, [A](int32 I) { return A.IsValid() && A->Finesses.Contains(Parts[I]); }) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 20.f, 0.f, 0.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f)[ Mot(TEXT("Tab : fermer et voler librement\nClic maintenu sur le ciel : regarder\nZQSD, E, A : voler   Maj : plus vite\nMolette : vitesse de vol   V : vue scientifique"), 9, Moyen) ]
						+ SHorizontalBox::Slot().AutoWidth()[ SNew(SButton).ButtonStyle(&Bouton()).IsFocusable(false).OnClicked_Lambda([A] { if (A.IsValid()) A->Quitte(); return FReply::Handled(); })[ Mot(TEXT("Quitter"), 10, Clair) ] ]
					]
				]
			]
		]
	]
	+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right).VAlign(VAlign_Top)
	[
		SNew(SBox).WidthOverride(328.f)
		[
			SNew(SBorder).BorderImage(&Fond).Padding(FMargin(16.f, 8.f, 16.f, 24.f)).OnMouseButtonDown_Lambda(Garde)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ Onglets ]
				+ SVerticalBox::Slot().AutoHeight()[ Page(0, PanneauCiel(A)) ]
				+ SVerticalBox::Slot().AutoHeight()[ Page(1, PanneauDeScience(A)) ]
				+ SVerticalBox::Slot().AutoHeight()[ Page(2, PanneauAtelier(A)) ]
				+ SVerticalBox::Slot().AutoHeight()[ Page(3, PanneauBac(A)) ]
			]
		]
	];
}
