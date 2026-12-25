// Le menu en jeu : scenes, soleil, temps, son. Gris neutre, pour ne pas voler la vedette au ciel.
#include "Nuages.h"

#include "Brushes/SlateColorBrush.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	const FLinearColor Clair(.80f, .80f, .79f), Moyen(.36f, .37f, .38f), Accent(.86f, .55f, .20f);

	TSharedRef<STextBlock> Mot(const FString& Texte, int32 Taille, const FLinearColor& Couleur)
	{
		return SNew(STextBlock).Text(FText::FromString(Texte)).Font(FCoreStyle::GetDefaultFontStyle("Regular", Taille)).ColorAndOpacity(FSlateColor(Couleur)).AutoWrapText(true);
	}

	/** Nom, valeur ecrite, et curseur. Lit rend une position de 0 a 1, Regle la recoit. */
	TSharedRef<SWidget> Curseur(const FString& Nom, TFunction<FString()> Ecrit, TFunction<float()> Lit, TFunction<void(float)> Regle)
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 4.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f)[ Mot(Nom, 10, Clair) ]
				+ SHorizontalBox::Slot().AutoWidth()[ SNew(STextBlock).Text_Lambda([Ecrit] { return FText::FromString(Ecrit()); }).Font(FCoreStyle::GetDefaultFontStyle("Mono", 9)).ColorAndOpacity(FSlateColor(Moyen)) ]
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

	/** Un titre, puis des boutons cote a cote. Est : allume ou non ; Clique : ce qu'il change. */
	TSharedRef<SWidget> Boutons(const FString& Titre, const TArray<FString>& Noms, TFunction<bool(int32)> Est, TFunction<void(int32)> Clique)
	{
		static const FSlateRoundedBoxBrush Choisi(FLinearColor(.075f, .076f, .080f), 6.f), Libre(FLinearColor(.022f, .0225f, .024f), 6.f);
		TSharedRef<SWrapBox> Rang = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.f, 4.f));
		for (int32 I = 0; I < Noms.Num(); ++I)
		{
			Rang->AddSlot()
			[
				SNew(SButton).ButtonStyle(&Bouton()).IsFocusable(false).ContentPadding(FMargin(0.f)).OnClicked_Lambda([Clique, I] { Clique(I); return FReply::Handled(); })
				[
					SNew(SBorder).Padding(FMargin(8.f, 4.f)).BorderImage_Lambda([Est, I]() -> const FSlateBrush* { return Est(I) ? &Choisi : &Libre; })
					[ SNew(STextBlock).Text(FText::FromString(Noms[I])).Font(FCoreStyle::GetDefaultFontStyle("Regular", 10)).ColorAndOpacity_Lambda([Est, I] { return FSlateColor(Est(I) ? Clair : Moyen); }) ]
				]
			];
		}
		return SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight().Padding(0.f, 16.f, 0.f, 8.f)[ Mot(Titre, 9, Moyen) ] + SVerticalBox::Slot().AutoHeight()[ Rang ];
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
		TArray<FString> Noms; for (const TCHAR* G : Grandeurs) Noms.Add(G);
		TSharedRef<SVerticalBox> Reglages = SNew(SVerticalBox).Visibility_Lambda([A] { return A.IsValid() && A->VoitScience() ? EVisibility::Visible : EVisibility::Collapsed; })
			+ SVerticalBox::Slot().AutoHeight()[ Boutons(TEXT("Affichage"), { TEXT("Dans le ciel"), TEXT("En vue séparée") }, [A](int32 I) { return A.IsValid() && (A->Science.Coupes >> 2) == I; }, [A](int32 I) { if (A.IsValid()) A->Science.Coupes = (A->Science.Coupes & 3) | (I << 2); }) ]
			+ SVerticalBox::Slot().AutoHeight()[ Boutons(TEXT("Coupes"), { TEXT("Horizontale"), TEXT("Verticale") }, Allume(&FNuageScience::Coupes), Bascule(&FNuageScience::Coupes)) ]
			+ SVerticalBox::Slot().AutoHeight()[ Curseur(TEXT("Altitude"), Ecrit([](const ANuages& N) { return FString::Printf(TEXT("%.0f m"), N.Science.Altitude); }), Lit([](const ANuages& N) { return FMath::Sqrt(FMath::Max(N.Science.Altitude - N.Plancher, 0.f) / (N.Plafond - N.Plancher)); }), Regle([](ANuages& N, float V) { N.Science.Altitude = FMath::Lerp(N.Plancher, N.Plafond, V * V); })) ]
			+ SVerticalBox::Slot().AutoHeight()[ Curseur(TEXT("Position de la verticale"), Ecrit([](const ANuages& N) { return FString::Printf(TEXT("%+.1f km"), N.Science.Position * .001f); }), Lit([](const ANuages& N) { const float X = N.Science.Position / N.Demi; return .5f + .5f * FMath::Sign(X) * FMath::Sqrt(FMath::Abs(X)); }), Regle([](ANuages& N, float V) { const float X = 2.f * V - 1.f; N.Science.Position = X * FMath::Abs(X) * N.Demi; })) ]
			+ SVerticalBox::Slot().AutoHeight()[ Curseur(TEXT("Zoom de la vue séparée"), Ecrit([](const ANuages& N) { return FString::Printf(TEXT("× %.1f"), N.Science.Zoom); }), Lit([](const ANuages& N) { return FMath::Loge(N.Science.Zoom) / FMath::Loge(20.f); }), Regle([](ANuages& N, float V) { N.Science.Zoom = FMath::Pow(20.f, V); })) ]
			+ SVerticalBox::Slot().AutoHeight()[ Boutons(TEXT("Couleurs"), Noms, Pris(&FNuageScience::Grandeur), Prend(&FNuageScience::Grandeur)) ]
			+ SVerticalBox::Slot().AutoHeight()[ Boutons(TEXT("Vent dans la coupe"), { TEXT("Aucun"), TEXT("Flèches"), TEXT("Lignes de courant") }, Pris(&FNuageScience::Vecteurs), Prend(&FNuageScience::Vecteurs)) ]
			+ SVerticalBox::Slot().AutoHeight()[ Boutons(TEXT("Couches en plus"), { TEXT("Isobares"), TEXT("Bord du nuage") }, Allume(&FNuageScience::Couches), Bascule(&FNuageScience::Couches)) ];
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ Boutons(TEXT("Vue scientifique (V)"), { TEXT("Cachée"), TEXT("Montrée") }, [A](int32 I) { return A.IsValid() && A->VoitScience() == (I == 1); }, [A](int32 I) { if (A.IsValid() && A->VoitScience() != (I == 1)) A->OuvreScience(); }) ]
			+ SVerticalBox::Slot().AutoHeight()[ Reglages ];
	}
}

FLinearColor NuagesTeinte(float X)
{
	static const FLinearColor C[5] = { FLinearColor(.018f, .055f, .36f), FLinearColor(.075f, .36f, .68f), FLinearColor(.74f, .77f, .72f), FLinearColor(.90f, .36f, .07f), FLinearColor(.38f, .010f, .022f) };
	const float Y = FMath::Clamp(X, 0.f, 1.f) * 4.f; const int32 I = FMath::Min(int32(Y), 3); return FMath::Lerp(C[I], C[I + 1], Y - I);
}

TSharedRef<SWidget> NuagesScience(ANuages* Nuages, UTextureRenderTarget2D* Toile)
{
	static const FSlateRoundedBoxBrush Fond(FLinearColor(.012f, .0125f, .0135f, .88f), 8.f);
	TWeakObjectPtr<ANuages> A = Nuages; TSharedRef<FSlateBrush> Image = MakeShared<FSlateBrush>(); Image->SetResourceObject(Toile); Image->ImageSize = FVector2D(1920.f, 1080.f);
	TSharedRef<SHorizontalBox> Echelle = SNew(SHorizontalBox);
	for (int32 I = 0; I < 40; ++I) Echelle->AddSlot().FillWidth(1.f)[ SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(NuagesTeinte((I + .5f) / 40.f))) ];
	auto Borne = [A](float Part)
	{
		return SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Mono", 9)).ColorAndOpacity(FSlateColor(Clair)).Text_Lambda([A, Part]
		{
			if (!A.IsValid()) return FText::GetEmpty();
			const int32 G = A->Science.Grandeur; float Bas = A->Bornes.X, Haut = A->Bornes.Y;
			if (G == 2 || G == 4 || G == 6) { Haut = FMath::Max(FMath::Abs(Bas), FMath::Abs(Haut)); Bas = -Haut; }      // comme Science.usf : zero au milieu
			const float V = FMath::Lerp(Bas, Haut, Part); return FText::FromString(FMath::Abs(Haut - Bas) < 10.f ? FString::Printf(TEXT("%.1f"), V) : FString::Printf(TEXT("%.0f"), V));
		});
	};
	return SNew(SOverlay).Visibility(EVisibility::HitTestInvisible)
		+ SOverlay::Slot()[ SNew(SImage).Image_Lambda([Image]() -> const FSlateBrush* { return &Image.Get(); }) ]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0.f, 0.f, 0.f, 24.f)
		[
			SNew(SBorder).BorderImage(&Fond).Padding(FMargin(16.f, 12.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Mono", 10)).ColorAndOpacity(FSlateColor(Clair)).Text_Lambda([A] { return A.IsValid() ? FText::FromString(A->MesureIci()) : FText::GetEmpty(); }) ]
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
			]
		];
}

TSharedRef<SWidget> NuagesMenu(ANuages* Nuages)
{
	static const FSlateColorBrush Fond(FLinearColor(.012f, .0125f, .0135f, .94f));
	static const FSlateRoundedBoxBrush Choisi(FLinearColor(.055f, .056f, .060f), 6.f), Rien(FLinearColor::Transparent, 6.f);
	TWeakObjectPtr<ANuages> A = Nuages;

	TSharedRef<SScrollBox> Liste = SNew(SScrollBox);
	FString Groupe;
	for (const FNuageChoix& C : Nuages->Choix)
	{
		if (C.Groupe != Groupe) { Liste->AddSlot().Padding(12.f, Groupe.IsEmpty() ? 0.f : 20.f, 0.f, 8.f)[ Mot(C.Groupe, 9, Moyen) ]; Groupe = C.Groupe; }
		auto Ici = [A, Cle = C.Cle] { return A.IsValid() && A->Depart == Cle; };
		Liste->AddSlot().Padding(0.f, 0.f, 8.f, 2.f)
		[
			SNew(SButton).ButtonStyle(&Bouton()).IsFocusable(false).ContentPadding(FMargin(0.f)).OnClicked_Lambda([A, Cle = C.Cle] { if (A.IsValid()) A->ChangeScene(Cle); return FReply::Handled(); })
			[
				SNew(SBorder).Padding(FMargin(12.f, 8.f)).BorderImage_Lambda([Ici]() -> const FSlateBrush* { return Ici() ? &Choisi : &Rien; })
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[ Mot(C.Titre, 11, Clair) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[ SNew(SBox).Visibility_Lambda([Ici] { return Ici() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })[ Mot(C.Phrase, 9, Moyen) ] ]
				]
			]
		];
	}

	auto Regle = [A](TFunction<void(ANuages&, float)> F) { return TFunction<void(float)>([A, F](float V) { if (A.IsValid()) F(*A, V); }); };
	auto Lit = [A](TFunction<float(const ANuages&)> F) { return TFunction<float()>([A, F] { return A.IsValid() ? F(*A) : 0.f; }); };
	auto Ecrit = [A](TFunction<FString(const ANuages&)> F) { return TFunction<FString()>([A, F] { return A.IsValid() ? F(*A) : FString(); }); };
	return SNew(SHorizontalBox)
	+ SHorizontalBox::Slot().AutoWidth()
	[
		SNew(SBox).WidthOverride(320.f)
		[
			SNew(SBorder).BorderImage(&Fond).Padding(FMargin(16.f, 24.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().FillHeight(1.f)[ Liste ]
				+ SVerticalBox::Slot().AutoHeight().Padding(12.f, 16.f, 12.f, 0.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[ Mot(TEXT("Soleil"), 9, Moyen) ]
					+ SVerticalBox::Slot().AutoHeight()[ Curseur(TEXT("Hauteur"), Ecrit([](const ANuages& N) { return FString::Printf(TEXT("%.0f°"), N.HautSoleil); }), Lit([](const ANuages& N) { return (N.HautSoleil + 20.f) / 100.f; }), Regle([](ANuages& N, float V) { N.HautSoleil = V * 100.f - 20.f; })) ]
					+ SVerticalBox::Slot().AutoHeight()[ Curseur(TEXT("Direction"), Ecrit([](const ANuages& N) { return FString::Printf(TEXT("%.0f°"), N.CapSoleil); }), Lit([](const ANuages& N) { return N.CapSoleil / 360.f; }), Regle([](ANuages& N, float V) { N.CapSoleil = V * 360.f; })) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 20.f, 0.f, 0.f)[ Mot(TEXT("Lecture"), 9, Moyen) ]
					+ SVerticalBox::Slot().AutoHeight()[ Curseur(TEXT("Vitesse du temps"), Ecrit([](const ANuages& N) { return N.Vitesse < .5f ? FString(TEXT("pause")) : FString::Printf(TEXT("× %.0f"), N.Vitesse); }), Lit([](const ANuages& N) { return FMath::Sqrt(N.Vitesse / 150.f); }), Regle([](ANuages& N, float V) { N.Vitesse = V < .06f ? 0.f : 150.f * V * V; })) ]
					+ SVerticalBox::Slot().AutoHeight()[ Curseur(TEXT("Son"), Ecrit([](const ANuages& N) { return FString::Printf(TEXT("%.0f %%"), N.Son * 100.f); }), Lit([](const ANuages& N) { return N.Son / 1.5f; }), Regle([](ANuages& N, float V) { N.Son = V * 1.5f; })) ]
					+ SVerticalBox::Slot().AutoHeight()[ Curseur(TEXT("Netteté"), Ecrit([](const ANuages& N) { return FString::Printf(TEXT("%.0f %%"), N.Nettete * 100.f); }), Lit([](const ANuages& N) { return (N.Nettete - .3f) / .7f; }), Regle([](ANuages& N, float V) { N.RegleNettete(.3f + .7f * V); })) ]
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
	+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(8.f, 0.f, 0.f, 0.f)
	[
		SNew(SBox).WidthOverride(300.f)[ SNew(SBorder).BorderImage(&Fond).Padding(FMargin(16.f, 8.f, 16.f, 24.f))[ PanneauDeScience(A) ] ]
	];
}
