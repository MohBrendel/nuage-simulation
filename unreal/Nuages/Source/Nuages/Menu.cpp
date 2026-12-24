// Le menu en jeu : scenes, soleil, temps, son. Gris neutre, pour ne pas voler la vedette au ciel.
#include "Nuages.h"

#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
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
}

TSharedRef<SWidget> NuagesMenu(ANuages* Nuages)
{
	static const FSlateColorBrush Fond(FLinearColor(.012f, .0125f, .0135f, .94f));
	static const FSlateRoundedBoxBrush Survol(FLinearColor(.028f, .029f, .031f), 6.f), Appui(FLinearColor(.045f, .046f, .049f), 6.f), Choisi(FLinearColor(.055f, .056f, .060f), 6.f), Rien(FLinearColor::Transparent, 6.f);
	static const FButtonStyle Bouton = FButtonStyle().SetNormal(Rien).SetHovered(Survol).SetPressed(Appui).SetNormalPadding(FMargin(0.f)).SetPressedPadding(FMargin(0.f));
	TWeakObjectPtr<ANuages> A = Nuages;

	TSharedRef<SScrollBox> Liste = SNew(SScrollBox);
	FString Groupe;
	for (const FNuageChoix& C : Nuages->Choix)
	{
		if (C.Groupe != Groupe) { Liste->AddSlot().Padding(12.f, Groupe.IsEmpty() ? 0.f : 20.f, 0.f, 8.f)[ Mot(C.Groupe, 9, Moyen) ]; Groupe = C.Groupe; }
		auto Ici = [A, Cle = C.Cle] { return A.IsValid() && A->Depart == Cle; };
		Liste->AddSlot().Padding(0.f, 0.f, 8.f, 2.f)
		[
			SNew(SButton).ButtonStyle(&Bouton).IsFocusable(false).ContentPadding(FMargin(0.f)).OnClicked_Lambda([A, Cle = C.Cle] { if (A.IsValid()) A->ChangeScene(Cle); return FReply::Handled(); })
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
	return SNew(SBox).HAlign(HAlign_Left)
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
						+ SHorizontalBox::Slot().FillWidth(1.f)[ Mot(TEXT("Tab : fermer et voler librement\nClic maintenu sur le ciel : regarder\nZQSD, E, A : voler   Maj : plus vite\nMolette : vitesse de vol"), 9, Moyen) ]
						+ SHorizontalBox::Slot().AutoWidth()[ SNew(SButton).ButtonStyle(&Bouton).IsFocusable(false).OnClicked_Lambda([A] { if (A.IsValid()) A->Quitte(); return FReply::Handled(); })[ Mot(TEXT("Quitter"), 10, Clair) ] ]
					]
				]
			]
		]
	];
}
