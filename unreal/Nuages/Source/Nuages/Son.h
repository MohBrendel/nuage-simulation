#pragma once
// Tout ce qu'on entend, calcule en direct : le vent, qui vient de partout, et le tonnerre, de vrais enregistrements que l'eclair choisit et place. C++ seul, sans Unreal : unreal/ecoute.py le compile aussi.
// Vent : bruit d'air turbulent, sifflement des obstacles a la frequence de Strouhal f = 0,2 V/d (Selfridge et al. 2018), feuillage.
#include "Foudre.h"
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>

namespace NuagesSon
{
	using NuagesFoudre::FBout; using NuagesFoudre::FHasard; using NuagesFoudre::FPoint; using NuagesFoudre::Longueur;
	constexpr int TAUX = 48000, SOURCES = 8; constexpr float TOUR = 6.2831853f, SONV = 340.f;
	inline float Borne(float X, float A, float B) { return std::min(std::max(X, A), B); }
	inline float Doux(float A, float B, float X) { const float T = Borne((X - A) / (B - A), 0.f, 1.f); return T * T * (3.f - 2.f * T); }
	inline float Melange(float A, float B, float T) { return A + (B - A) * T; }

	/** Un son enregistre, en stereo entrelacee, au taux du calcul. */
	struct FEnregistrement { std::vector<float> X; };

	/** Un .wav ordinaire, 16 bits, mono ou stereo. Rien si le fichier manque ou n'en est pas un. */
	inline std::shared_ptr<const FEnregistrement> Charge(const char* Chemin)
	{
		std::FILE* F = std::fopen(Chemin, "rb"); if (!F) return nullptr;
		std::vector<unsigned char> O; unsigned char Lu[65536]; for (size_t N; (N = std::fread(Lu, 1, sizeof(Lu), F)) > 0;) O.insert(O.end(), Lu, Lu + N);
		std::fclose(F); auto Mot = [&O](size_t I) { return uint32_t(O[I]) | uint32_t(O[I + 1]) << 8 | uint32_t(O[I + 2]) << 16 | uint32_t(O[I + 3]) << 24; };
		if (O.size() < 44 || std::memcmp(O.data(), "RIFF", 4) != 0) return nullptr;
		uint32_t Voies = 0, Taux = 0, Bits = 0; auto E = std::make_shared<FEnregistrement>();
		for (size_t I = 12; I + 8 <= O.size();)
		{
			const size_t Taille = std::min(size_t(Mot(I + 4)), O.size() - I - 8);
			if (std::memcmp(&O[I], "fmt ", 4) == 0 && Taille >= 16) { Voies = Mot(I + 8) >> 16; Taux = Mot(I + 12); Bits = Mot(I + 20) >> 16; }
			else if (std::memcmp(&O[I], "data", 4) == 0 && (Voies == 1 || Voies == 2) && Taux > 0 && Bits == 16)
			{
				const size_t N = Taille / 2 / Voies; auto Un = [&](size_t K, size_t V) { int16_t S; std::memcpy(&S, &O[I + 8 + 2 * (K * Voies + (Voies == 2 ? V : 0))], 2); return float(S) / 32768.f; }; if (N < 2) return nullptr;
				const size_t M = size_t(double(N - 1) * TAUX / Taux); E->X.resize(2 * M); for (size_t K = 0; K < M; ++K) { const double U = double(K) * Taux / TAUX; const size_t A = std::min(size_t(U), N - 2); for (size_t V = 0; V < 2; ++V) E->X[2 * K + V] = Un(A, V) + (Un(A + 1, V) - Un(A, V)) * float(U - double(A)); }
				return E;
			}
			I += 8 + Taille + (Taille & 1);
		}
		return nullptr;
	}

	/** Filtre a variable d'etat : passe-bas et passe-bande, dont la frequence peut bouger a tout moment. */
	struct FFiltre
	{
		float G = .1f, K = 1.f, A = 0.f, B = 0.f;
		void Regle(float F, float Q) { G = std::tan(3.14159265f * Borne(F, 10.f, 20000.f) / float(TAUX)); K = 1.f / Q; }
		float Passe(float X, float& Bande) { const float H = (X - (G + K) * A - B) / (1.f + G * (G + K)); Bande = G * H + A; A = G * H + Bande; const float Bas = G * Bande + B; B = G * Bande + Bas; return Bas; }
		float Bas(float X) { float Bande; return Passe(X, Bande); }
		float Milieu(float X) { float Bande; Passe(X, Bande); return Bande * K; }
	};

	/** Ce que le jeu dit a chaque image. Vents en m/s. Les secteurs sont fixes au monde : le premier vers +x, puis tous les 45 degres vers +y. */
	struct FReglages
	{
		float Ici = 0.f, Cap = 0.f;                         // vent a la camera, et direction ou il va (radians)
		float Autour[SOURCES] = {};                         // le plus fort de chaque cote, deja affaibli par la distance
		float Regard = 0.f, Hauteur = 0.f, Terre = 1.f;     // ou regarde la camera (radians), sa hauteur au-dessus du sol (m), 0 au-dessus de la mer
		float Pluie = 0.f, Grele = 0.f, Volume = 1.f;       // volumes des deux boucles, et de l'ensemble
		float Vent = 1.f, Tonnerre = 1.f;                   // du menu : 0 muet, 2 deux fois plus fort
		float Neige = 0.f;                                  // sol couvert de neige, de 0 a 1 : elle absorbe les aigus, et le vent la fait crisser
	};

	class FMoteur
	{
	public:
		std::shared_ptr<const FEnregistrement> Pluie, Grele;

		explicit FMoteur(uint32_t Graine = 1) : H(Graine)
		{
			for (int I = 0; I < SOURCES; ++I) { FSource& S = Src[I]; S.Fil = H.Entre(.007f, .030f); S.Fin = H.Entre(.0016f, .0042f); S.Decale = H.Entre(0.f, 900.f); S.G = FHasard(Graine * 31u + unsigned(I)); }
			for (float& V : Table) V = H.Entre(-1.f, 1.f);
		}

		void Regle(const FReglages& R) { std::lock_guard<std::mutex> V(Verrou); Voulu = R; }

		/** Un tonnerre pret, en stereo, a jouer dans tant de secondes. */
		void Ajoute(std::vector<float>&& X, double Delai) { std::lock_guard<std::mutex> V(Verrou); if (Arrivent.size() < 12) Arrivent.push_back({ std::move(X), int64_t(std::max(Delai, 0.) * TAUX), 0 }); }
		void Tait() { std::lock_guard<std::mutex> V(Verrou); Arrivent.clear(); bVide = true; }

		/** Combien d'images stereo : appele par le fil du son. */
		void Rend(float* Sortie, int Combien)
		{
			{
				std::unique_lock<std::mutex> V(Verrou, std::try_to_lock);
				if (V.owns_lock()) { But = Voulu; if (bVide) { Joue.clear(); bVide = false; } // 5 a 10 Mo chacun : au-dela de trente-deux, celui qu'on entend le moins s'efface en deux secondes
				for (FVoix& A : Arrivent)
				{
					FVoix* Vieux = nullptr; size_t Vifs = 0; for (FVoix& T : Joue) if (!T.bMeurt) { ++Vifs; if (!Vieux || T.Reste_() < Vieux->Reste_()) Vieux = &T; }
					if (Vifs >= 32) Vieux->bMeurt = true;
					Joue.push_back(std::move(A));
				}
				Arrivent.clear(); }
			}
			for (int I = 0; I < Combien; I += BLOC) Bloc(Sortie + 2 * I, std::min(BLOC, Combien - I));
		}

	private:
		static constexpr int BLOC = 32, RETARD = 64;
		struct FSource
		{
			FHasard G{ 1 }; float Fil = .01f, Fin = .003f, Decale = 0.f, V = 0.f, Loin = 0.f, Rose = 0.f, Sourd = 0.f, OmbreG = 0.f, OmbreD = 0.f, Ligne[RETARD] = {}, Gains[6] = {};
			FFiltre Souffle, Grave, Hurle, Siffle, Feuille, Gronde, Gronde2;
		};
		struct FVoix { std::vector<float> X; int64_t Attend = 0; size_t Ou = 0; bool bMeurt = false; float Reste = 1.f, Niveau = 1.f; float Reste_() const { return Niveau * (1.f - float(Ou) / float(X.size() + 1)); } };

		FHasard H; FSource Src[SOURCES]; float Table[1024]; int Tete = 0; double Temps = 0., Porte = 0.;
		std::mutex Verrou; FReglages Voulu, But, Est; std::vector<FVoix> Arrivent, Joue; bool bVide = false; float Avance[192] = {}, Crete = 0.f, Tenu = 1.f; int OuAvance = 0; float Frappe = 0.f, TonneG = 0.f, TonneD = 0.f; size_t OuPluie = 0, OuGrele = 0;

		/** Bruit lisse a deux dimensions : ce que les rafales font d'un endroit a l'autre. */
		float Lisse(double X, double Y) const
		{
			const double A = std::floor(X), B = std::floor(Y); const float U = float(X - A), W = float(Y - B); auto T = [&](int I, int J) { return Table[((unsigned(int64_t(A)) + unsigned(I)) * 73u + (unsigned(int64_t(B)) + unsigned(J)) * 179u) & 1023u]; };
			const float P = U * U * (3.f - 2.f * U), Q = W * W * (3.f - 2.f * W); return Melange(Melange(T(0, 0), T(1, 0), P), Melange(T(0, 1), T(1, 1), P), Q);
		}

		void Bloc(float* Sortie, int N)
		{
			const float Dt = float(N) / float(TAUX), Suit = 1.f - std::exp(-Dt / .35f); auto Va = [&](float& X, float Y) { X += (Y - X) * Suit; };
			Va(Est.Ici, But.Ici); Est.Cap = But.Cap; Va(Est.Hauteur, But.Hauteur); Va(Est.Terre, But.Terre); Va(Est.Pluie, But.Pluie); Va(Est.Grele, But.Grele); Va(Est.Neige, But.Neige); for (auto V : { &FReglages::Volume, &FReglages::Vent, &FReglages::Tonnerre }) Est.*V += (But.*V - Est.*V) * std::min(1.f, Dt / .05f);
			{ float D = But.Regard - Est.Regard; D -= TOUR * std::floor(D / TOUR + .5f); Est.Regard += D * std::min(1.f, Dt / .04f); }
			Temps += Dt; Porte += double(Dt) * Est.Ici;      // le chemin de l'air : les rafales voyagent avec lui et passent d'une source a l'autre
			const float PresDuSol = 1.f / (1.f + (Est.Hauteur / 60.f) * (Est.Hauteur / 60.f)), Creux = 1.f / (1.f + 1.5f * Frappe), Averse = 1.f / (1.f + 1.f * Frappe), Etouffe = Est.Neige * PresDuSol;
			const float Feutre = 1.f - std::exp(-TOUR * 20000.f * std::pow(.10f, Etouffe) / float(TAUX));      // 20 kHz sans neige, 2 kHz sur un sol couvert
			float Ambiance[2 * BLOC] = {}, Eaux[2 * BLOC] = {};
			for (int I = 0; I < SOURCES; ++I)
			{
				FSource& S = Src[I]; const float Angle = TOUR * float(I) / float(SOURCES), X = 14.f * std::cos(Angle - Est.Cap), Y = 14.f * std::sin(Angle - Est.Cap); Va(S.Loin, But.Autour[I]);
				// Rafales : de grands paquets d'air, et d'autres plus petits portes par eux. Les pointes sont plus marquees que les creux
				const double L = Porte - double(X); const float R = 1.05f * Lisse(L / 90. + Temps * .03, Y / 40.) + .65f * Lisse(L / 28. + 71.3, Y / 16. + Temps * .05) + .35f * Lisse(L / 9. + 13.7, Y / 6. + S.Decale);
				const float V = std::max(Est.Ici * (1.f + .46f * R + .20f * R * std::fabs(R)), 0.f); S.V += (V - S.V) * std::min(1.f, Dt / .06f); const float U = S.V;
				S.Souffle.Regle(70.f + 30.f * U, .6f); S.Grave.Regle(28.f + 2.6f * U, .8f); S.Hurle.Regle(.2f * std::max(U, 2.f) / S.Fil, 5.f + 3.f * Lisse(Temps * .23, S.Decale)); S.Siffle.Regle(.2f * std::max(U, 2.f) / S.Fin, 16.f); S.Feuille.Regle(Melange(1500.f + 90.f * U, 3600.f + 70.f * U, Est.Neige), .55f);
				S.Gronde.Regle(105.f, .7f); S.Gronde2.Regle(240.f + 4.f * S.Loin, .9f);
				// Le bruit croit comme une puissance du vent : 20 dB de 5 a 50 m/s, bien moins que la physique (50 a 60), sinon la brise serait muette
				const float Force = (U + 2.5f) / 62.5f * Doux(0.f, 2.f, U), Obstacle = Melange(.60f, 1.f, PresDuSol), Tourbillon = std::pow(Borne((S.Loin - 12.f) / 45.f, 0.f, 1.4f), 1.3f), Bat = 1.f + .45f * Lisse(Temps * 5.1, S.Decale + 3.) + .3f * Lisse(Temps * 1.7, S.Decale);
				const float Buts[6] = { 1.15f * Force, 1.0f * std::pow(U / 60.f, 1.2f), 7.f * Force * Doux(4.f, 18.f, U) * Obstacle * (.65f + .55f * Lisse(Temps * .41, S.Decale + 40.)), 3.5f * Force * Doux(13.f, 34.f, U) * Obstacle * std::max(0.f, .5f + .8f * Lisse(Temps * .62, S.Decale + 9.)),
					Est.Terre * PresDuSol * Melange(.065f * std::pow(Borne(U / 12.f, 0.f, 4.f), .9f), .075f * Doux(6.f, 18.f, U) * std::max(.4f + .9f * R, .1f), Est.Neige), 3.2f * Tourbillon * Bat };
				// Ou cette source se tient autour de la tete : retard et ombre de l'oreille cachee, aigus perdus derriere
				const float Vu = Angle - Est.Regard, Cote = std::sin(Vu), Derriere = std::max(0.f, -std::cos(Vu)); const float RetG = 1.f + 15.f * (1.f + Cote), RetD = 1.f + 15.f * (1.f - Cote);
				auto Coupure = [](float Cache) { return 1.f - std::exp(-TOUR * std::min(16000.f * std::pow(.11f, Cache), 20000.f) / float(TAUX)); }; const float FG = Coupure(std::max(Cote, 0.f) + .45f * Derriere), FD = Coupure(std::max(-Cote, 0.f) + .45f * Derriere), GG = 1.f - .32f * std::max(Cote, 0.f), GD = 1.f - .32f * std::max(-Cote, 0.f);
				for (int K = 0; K < N; ++K)
				{
					for (int A = 0; A < 6; ++A) S.Gains[A] += (Buts[A] - S.Gains[A]) * .004f;
					const float B = S.G.Entre(-1.f, 1.f); S.Rose += .06f * (B - S.Rose); const float Rose = 1.6f * S.Rose + .25f * B;
					float M = S.Gains[0] * S.Souffle.Bas(Rose) + S.Gains[1] * S.Grave.Bas(3.f * S.Rose) + S.Gains[2] * S.Hurle.Milieu(B) + S.Gains[3] * S.Siffle.Milieu(B);
					if (S.Gains[5] > 1e-4f) M += S.Gains[5] * (S.Gronde.Bas(3.f * S.Rose) + .5f * S.Gronde2.Milieu(Rose));
					S.Sourd += Feutre * (M - S.Sourd); M = (Etouffe > .01f ? S.Sourd : M) + S.Gains[4] * S.Feuille.Milieu(B);      // les feuilles, ou les grains de neige qui filent au ras du sol
					const int T = (Tete + K) & (RETARD - 1); S.Ligne[T] = M; auto Lit = [&](float D) { const int E = int(D); const float F = D - float(E); return S.Ligne[(T - E) & (RETARD - 1)] * (1.f - F) + S.Ligne[(T - E - 1) & (RETARD - 1)] * F; };
					S.OmbreG += FG * (Lit(RetG) - S.OmbreG); S.OmbreD += FD * (Lit(RetD) - S.OmbreD); Ambiance[2 * K] += GG * S.OmbreG; Ambiance[2 * K + 1] += GD * S.OmbreD;
				}
			}
			Tete = (Tete + N) & (RETARD - 1);
			auto Boucle = [&](const std::shared_ptr<const FEnregistrement>& E, size_t& Ou, float Gain) { if (!E || E->X.size() < 4) return; if (Gain > 1e-4f) for (int K = 0; K < N; ++K) { Eaux[2 * K] += Gain * E->X[Ou]; Eaux[2 * K + 1] += Gain * E->X[Ou + 1]; Ou += 2; if (Ou + 1 >= E->X.size()) Ou = 0; } };
			Boucle(Pluie, OuPluie, Est.Pluie); Boucle(Grele, OuGrele, Est.Grele * (1.f - .6f * Etouffe));
			float Tonne[2 * BLOC] = {};
			for (size_t A = 0; A < Joue.size();)
			{
				FVoix& T = Joue[A]; int K = 0; if (T.Attend > 0) { K = int(std::min<int64_t>(T.Attend, N)); T.Attend -= K; }
				for (; K < N && T.Ou + 1 < T.X.size(); ++K, T.Ou += 2) { if (T.bMeurt) T.Reste = std::max(T.Reste - 1.f / (2.f * TAUX), 0.f); Tonne[2 * K] += T.Reste * T.X[T.Ou]; Tonne[2 * K + 1] += T.Reste * T.X[T.Ou + 1]; }
				if (T.Ou + 1 >= T.X.size() || T.Reste <= 0.f) { if (A + 1 < Joue.size()) std::swap(Joue[A], Joue.back()); Joue.pop_back(); } else ++A;
			}
			// Apres un coup tout proche, l'oreille n'entend plus le vent un moment : le tonnerre parait d'autant plus fort. L'averse, elle, reste : dans un orage violent les coups s'enchainent et on ne l'entendrait plus jamais
			for (int K = 0; K < N; ++K)
			{
				TonneG += Feutre * (Tonne[2 * K] - TonneG); TonneD += Feutre * (Tonne[2 * K + 1] - TonneD); if (Etouffe > .01f) { Tonne[2 * K] = TonneG; Tonne[2 * K + 1] = TonneD; }
				Tonne[2 * K] *= Est.Tonnerre; Tonne[2 * K + 1] *= Est.Tonnerre;      // les tonnerres s'ajoutent : chacun est arrive avec son niveau (Entendu)
				{ const float Fort = std::min(std::fabs(Tonne[2 * K]) + std::fabs(Tonne[2 * K + 1]), 2.f); Frappe += (Fort - Frappe) * (Fort > Frappe ? 4e-4f : 1.5e-5f); }      // en 50 ms, puis une seconde et demie : la pluie ne hache pas
// Rien n'est jamais ecrete : un limiteur baisse tout avant que la crete n'arrive (2 ms d'avance), puis remonte en un tiers de seconde. Une saturation deformait l'orage et le grand vent
				const float G = (.42f * Ambiance[2 * K] * Est.Vent * Creux + .5f * Eaux[2 * K] * Averse + Tonne[2 * K]) * Est.Volume, D = (.42f * Ambiance[2 * K + 1] * Est.Vent * Creux + .5f * Eaux[2 * K + 1] * Averse + Tonne[2 * K + 1]) * Est.Volume;
				Crete = std::max({ std::fabs(G), std::fabs(D), Crete * .99994f }); Tenu += (std::min(1.f, .95f / std::max(Crete, 1e-6f)) - Tenu) * (Crete * Tenu > .95f ? .06f : .002f);
				Sortie[2 * K] = Avance[2 * OuAvance] * Tenu; Sortie[2 * K + 1] = Avance[2 * OuAvance + 1] * Tenu; Avance[2 * OuAvance] = G; Avance[2 * OuAvance + 1] = D; OuAvance = (OuAvance + 1) % 96;
			}
		}
	};

	/** De vrais tonnerres, ranges selon la distance ou ils ont ete pris : l'eclair tombe tout pres, a quelques kilometres, au loin. Les deux premiers de Pres sont les plus proches, ceux qui ont garde leurs aigus. */
	struct FTonnerres
	{
		std::vector<std::shared_ptr<const FEnregistrement>> Pres, Milieu, Loin;
		/** Lit : ouvre un enregistrement par son nom. On en ajoute autant qu'on veut, numerotes a la suite. */
		template <class T> explicit FTonnerres(T Lit) { for (auto& [Ou, Nom] : { std::pair{ &Pres, "tonnerre_pres" }, std::pair{ &Milieu, "tonnerre_milieu" }, std::pair{ &Loin, "tonnerre_loin" } }) for (int I = 1; auto E = Lit(std::string(Nom) + std::to_string(I)); ++I) Ou->push_back(E); }
	};

	constexpr float PORTEE = 20000.f;      // m : au-dela de 15 a 20 km l'air courbe le son vers le haut et on n'entend plus rien (Organisation meteorologique mondiale, NOAA)
	/** Niveau d'un tonnerre a D metres, 1 a 1 km. La pression baisse de 20 dB par decade de distance (Rakov et Uman 2003) ; l'oreille en sent la racine (Stevens). Ferme en douceur a PORTEE par la fenetre (1 - (D/PORTEE)^4)^2 des moteurs de jeu (Karis 2013). */
	inline float Entendu(float D) { const float X = Borne(D / PORTEE, 0.f, 1.f), F = 1.f - X * X * X * X; return std::sqrt(1000.f / std::max(D, 400.f) * std::pow(10.f, -D / 20000.f)) * F * F; }

	/** Le tonnerre d'un eclair, entendu depuis Oreille en regardant vers Regard (radians). Rend du stereo et l'instant ou il commence (s).
	 *  Un vrai enregistrement, joue d'une traite : l'eclair dit seulement lequel, quand, de quel cote et avec quelle force. Ces prises sont en mono : deux autres, plus basses, repondent chacune dans une oreille, comme les echos qui reviennent de partout. */
	inline std::vector<float> Tonnerre(const std::vector<FBout>& Canal, FPoint Oreille, float Regard, float Force, const FTonnerres& Vrais, uint32_t Graine, double& Debut)
	{
		FHasard H(Graine); float Pres = 1e9f, Penche = 0.f, Tout = 1e-9f; const FPoint Droite{ -std::sin(Regard), std::cos(Regard), 0.f };
		for (const FBout& B : Canal) { const FPoint V = (B.A + B.B) * .5f - Oreille; const float D = std::max(Longueur(V), 25.f), E = B.Eclat * Longueur(B.B - B.A) / (D * D); Pres = std::min(Pres, D); Penche += E * (V.X * Droite.X + V.Y * Droite.Y) / D; Tout += E; }
		Debut = double(Pres / SONV); const float S = Borne(Penche / Tout, -1.f, 1.f), Rang = Pres * std::exp(H.Entre(-.3f, .3f));      // d'une prise a l'autre la limite n'est pas nette
		const auto& Prises = Rang < 1300.f && !Vrais.Pres.empty() ? Vrais.Pres : Rang < 5000.f && !Vrais.Milieu.empty() ? Vrais.Milieu : Vrais.Loin; if (Prises.empty()) return {};
		const size_t Nombre = Prises.size(), Choix = Pres < 250.f ? std::min(Nombre, size_t(2)) : Nombre, Un = size_t(H.Un() * float(Choix)) % Choix; const std::vector<float>& P0 = Prises[Un]->X; const float Ton = H.Entre(.92f, 1.06f); const int N = int(float(P0.size() / 2) / Ton) - 2; std::vector<float> X(size_t(std::max(N, 0)) * 2, 0.f);
		// Une prise a 50 m, entendue de plus loin : l'air a mange les aigus en chemin
		const float Aigu = &Prises == &Vrais.Pres ? 1.f - std::exp(-TOUR * Borne(20000.f * std::pow(Pres / 150.f, -.7f), 2500.f, 20000.f) / float(TAUX)) : 1.f, Gain = 1.35f * Entendu(Pres) * std::sqrt(Force);
		auto Pose = [&](const std::vector<float>& O, float Ou, float Monte, float Gauche, float Droit, float RetG, float RetD)
		{
			const float Gains[2] = { Gauche * Gain, Droit * Gain }, Ret[2] = { RetG * TAUX, RetD * TAUX };
			for (size_t Cote = 0; Cote < 2; ++Cote) { if (Gains[Cote] == 0.f) continue; float U = 0.f; for (int K = 0; K < N; ++K) { const float P = Ou * TAUX + (float(K) - Ret[Cote]) * Ton; if (P < 0.f) continue; const size_t I = size_t(P); if (2 * I + 3 >= O.size()) break; U += Aigu * (Melange(O[2 * I], O[2 * I + 2], P - float(I)) - U); X[size_t(K) * 2 + Cote] += Gains[Cote] * U * std::min(1.f, float(K) / Monte) * std::min(1.f, float(N - K) / 24000.f); } }
		};
		Pose(P0, 0.f, 1.f, 1.f - .55f * std::max(S, 0.f), 1.f + .55f * std::min(S, 0.f), .0006f * std::max(S, 0.f), .0006f * std::max(-S, 0.f));      // l'oreille la plus proche entend plus tot et plus fort
		if (Nombre > 1) for (size_t Cote = 0; Cote < 2; ++Cote) Pose(Prises[(Un + 1 + size_t(H.Un() * float(Nombre - 1)) % (Nombre - 1)) % Nombre]->X, H.Entre(.3f, .9f), .7f * TAUX, Cote ? 0.f : .55f, Cote ? .55f : 0.f, 0.f, 0.f);
		return X;
	}
}
