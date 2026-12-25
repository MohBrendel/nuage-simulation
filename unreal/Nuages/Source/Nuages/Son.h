#pragma once
// Tout ce qu'on entend, calcule en direct : le vent, qui vient de partout, et le tonnerre, fait a partir de la vraie forme de l'eclair. C++ seul, sans Unreal : unreal/ecoute.py le compile aussi.
// Vent : bruit d'air turbulent, sifflement des obstacles a la frequence de Strouhal f = 0,2 V/d (Selfridge et al. 2018), feuillage. Tonnerre : chaque bout de canal envoie une onde en N (Ribner et Roy 1982).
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
		float Pluie = 0.f, Grele = 0.f, Volume = 1.f;       // volumes des deux boucles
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
		void Ajoute(std::vector<float>&& X, double Delai) { std::lock_guard<std::mutex> V(Verrou); Arrivent.push_back({ std::move(X), int64_t(std::max(Delai, 0.) * TAUX), 0 }); }
		void Tait() { std::lock_guard<std::mutex> V(Verrou); Arrivent.clear(); bVide = true; }

		/** Combien d'images stereo : appele par le fil du son. */
		void Rend(float* Sortie, int Combien)
		{
			{
				std::unique_lock<std::mutex> V(Verrou, std::try_to_lock);
				if (V.owns_lock()) { But = Voulu; if (bVide) { Joue.clear(); bVide = false; } for (FVoix& A : Arrivent) Joue.push_back(std::move(A)); Arrivent.clear(); }
			}
			for (int I = 0; I < Combien; I += BLOC) Bloc(Sortie + 2 * I, std::min(BLOC, Combien - I));
		}

	private:
		static constexpr int BLOC = 32, RETARD = 64;
		struct FSource
		{
			FHasard G{ 1 }; float Fil = .01f, Fin = .003f, Decale = 0.f, V = 0.f, Loin = 0.f, Rose = 0.f, OmbreG = 0.f, OmbreD = 0.f, Ligne[RETARD] = {}, Gains[6] = {};
			FFiltre Souffle, Grave, Hurle, Siffle, Feuille, Gronde, Gronde2;
		};
		struct FVoix { std::vector<float> X; int64_t Attend = 0; size_t Ou = 0; };

		FHasard H; FSource Src[SOURCES]; float Table[1024]; int Tete = 0; double Temps = 0., Porte = 0.;
		std::mutex Verrou; FReglages Voulu, But, Est; std::vector<FVoix> Arrivent, Joue; bool bVide = false; float Frappe = 0.f; size_t OuPluie = 0, OuGrele = 0;

		/** Bruit lisse a deux dimensions : ce que les rafales font d'un endroit a l'autre. */
		float Lisse(double X, double Y) const
		{
			const double A = std::floor(X), B = std::floor(Y); const float U = float(X - A), W = float(Y - B); auto T = [&](int I, int J) { return Table[((unsigned(int64_t(A)) + unsigned(I)) * 73u + (unsigned(int64_t(B)) + unsigned(J)) * 179u) & 1023u]; };
			const float P = U * U * (3.f - 2.f * U), Q = W * W * (3.f - 2.f * W); return Melange(Melange(T(0, 0), T(1, 0), P), Melange(T(0, 1), T(1, 1), P), Q);
		}

		void Bloc(float* Sortie, int N)
		{
			const float Dt = float(N) / float(TAUX), Suit = 1.f - std::exp(-Dt / .35f); auto Va = [&](float& X, float Y) { X += (Y - X) * Suit; };
			Va(Est.Ici, But.Ici); Est.Cap = But.Cap; Va(Est.Hauteur, But.Hauteur); Va(Est.Terre, But.Terre); Va(Est.Pluie, But.Pluie); Va(Est.Grele, But.Grele); Est.Volume += (But.Volume - Est.Volume) * std::min(1.f, Dt / .05f);
			{ float D = But.Regard - Est.Regard; D -= TOUR * std::floor(D / TOUR + .5f); Est.Regard += D * std::min(1.f, Dt / .04f); }
			Temps += Dt; Porte += double(Dt) * Est.Ici;      // le chemin de l'air : les rafales voyagent avec lui et passent d'une source a l'autre
			const float PresDuSol = 1.f / (1.f + (Est.Hauteur / 60.f) * (Est.Hauteur / 60.f)), Creux = 1.f / (1.f + 2.5f * Frappe);
			float Ambiance[2 * BLOC] = {};
			for (int I = 0; I < SOURCES; ++I)
			{
				FSource& S = Src[I]; const float Angle = TOUR * float(I) / float(SOURCES), X = 14.f * std::cos(Angle - Est.Cap), Y = 14.f * std::sin(Angle - Est.Cap); Va(S.Loin, But.Autour[I]);
				// Rafales : de grands paquets d'air, et d'autres plus petits portes par eux. Les pointes sont plus marquees que les creux
				const double L = Porte - double(X); const float R = 1.05f * Lisse(L / 90. + Temps * .03, Y / 40.) + .65f * Lisse(L / 28. + 71.3, Y / 16. + Temps * .05) + .35f * Lisse(L / 9. + 13.7, Y / 6. + S.Decale);
				const float V = std::max(Est.Ici * (1.f + .34f * R + .12f * R * std::fabs(R)), 0.f); S.V += (V - S.V) * std::min(1.f, Dt / .06f); const float U = S.V;
				S.Souffle.Regle(70.f + 30.f * U, .6f); S.Grave.Regle(28.f + 2.6f * U, .8f); S.Hurle.Regle(.2f * std::max(U, 2.f) / S.Fil, 5.f + 3.f * Lisse(Temps * .23, S.Decale)); S.Siffle.Regle(.2f * std::max(U, 2.f) / S.Fin, 16.f); S.Feuille.Regle(1500.f + 90.f * U, .55f);
				S.Gronde.Regle(105.f, .7f); S.Gronde2.Regle(240.f + 4.f * S.Loin, .9f);
				// Le bruit croit comme une puissance du vent : 33 dB de 5 a 50 m/s, un peu moins que la physique (50 a 60), sinon la brise serait muette
				const float Force = std::pow(U / 60.f, 1.65f), Obstacle = Melange(.30f, 1.f, PresDuSol), Tourbillon = std::pow(Borne((S.Loin - 12.f) / 45.f, 0.f, 1.4f), 1.3f), Bat = 1.f + .45f * Lisse(Temps * 5.1, S.Decale + 3.) + .3f * Lisse(Temps * 1.7, S.Decale);
				const float Buts[6] = { 1.15f * Force, 1.0f * std::pow(U / 60.f, 1.9f), 7.f * Force * Doux(4.f, 18.f, U) * Obstacle * (.65f + .55f * Lisse(Temps * .41, S.Decale + 40.)), 3.5f * Force * Doux(13.f, 34.f, U) * Obstacle * std::max(0.f, .5f + .8f * Lisse(Temps * .62, S.Decale + 9.)),
					.065f * Est.Terre * PresDuSol * std::pow(Borne(U / 12.f, 0.f, 4.f), .9f), 3.2f * Tourbillon * Bat };
				// Ou cette source se tient autour de la tete : retard et ombre de l'oreille cachee, aigus perdus derriere
				const float Vu = Angle - Est.Regard, Cote = std::sin(Vu), Derriere = std::max(0.f, -std::cos(Vu)); const float RetG = 1.f + 15.f * (1.f + Cote), RetD = 1.f + 15.f * (1.f - Cote);
				auto Coupure = [](float Cache) { return 1.f - std::exp(-TOUR * std::min(16000.f * std::pow(.11f, Cache), 20000.f) / float(TAUX)); }; const float FG = Coupure(std::max(Cote, 0.f) + .45f * Derriere), FD = Coupure(std::max(-Cote, 0.f) + .45f * Derriere), GG = 1.f - .32f * std::max(Cote, 0.f), GD = 1.f - .32f * std::max(-Cote, 0.f);
				for (int K = 0; K < N; ++K)
				{
					for (int A = 0; A < 6; ++A) S.Gains[A] += (Buts[A] - S.Gains[A]) * .004f;
					const float B = S.G.Entre(-1.f, 1.f); S.Rose += .06f * (B - S.Rose); const float Rose = 1.6f * S.Rose + .25f * B;
					float M = S.Gains[0] * S.Souffle.Bas(Rose) + S.Gains[1] * S.Grave.Bas(3.f * S.Rose) + S.Gains[2] * S.Hurle.Milieu(B) + S.Gains[3] * S.Siffle.Milieu(B) + S.Gains[4] * S.Feuille.Milieu(B);
					if (S.Gains[5] > 1e-4f) M += S.Gains[5] * (S.Gronde.Bas(3.f * S.Rose) + .5f * S.Gronde2.Milieu(Rose));
					const int T = (Tete + K) & (RETARD - 1); S.Ligne[T] = M; auto Lit = [&](float D) { const int E = int(D); const float F = D - float(E); return S.Ligne[(T - E) & (RETARD - 1)] * (1.f - F) + S.Ligne[(T - E - 1) & (RETARD - 1)] * F; };
					S.OmbreG += FG * (Lit(RetG) - S.OmbreG); S.OmbreD += FD * (Lit(RetD) - S.OmbreD); Ambiance[2 * K] += GG * S.OmbreG; Ambiance[2 * K + 1] += GD * S.OmbreD;
				}
			}
			Tete = (Tete + N) & (RETARD - 1);
			auto Boucle = [&](const std::shared_ptr<const FEnregistrement>& E, size_t& Ou, float Gain) { if (!E || E->X.size() < 4) return; if (Gain > 1e-4f) for (int K = 0; K < N; ++K) { Ambiance[2 * K] += Gain * E->X[Ou]; Ambiance[2 * K + 1] += Gain * E->X[Ou + 1]; Ou += 2; if (Ou + 1 >= E->X.size()) Ou = 0; } };
			Boucle(Pluie, OuPluie, Est.Pluie); Boucle(Grele, OuGrele, Est.Grele);
			float Tonne[2 * BLOC] = {};
			for (size_t A = 0; A < Joue.size();)
			{
				FVoix& T = Joue[A]; int K = 0; if (T.Attend > 0) { K = int(std::min<int64_t>(T.Attend, N)); T.Attend -= K; }
				for (; K < N && T.Ou + 1 < T.X.size(); ++K, T.Ou += 2) { Tonne[2 * K] += T.X[T.Ou]; Tonne[2 * K + 1] += T.X[T.Ou + 1]; }
				if (T.Ou + 1 >= T.X.size()) { if (A + 1 < Joue.size()) std::swap(Joue[A], Joue.back()); Joue.pop_back(); } else ++A;
			}
			// Apres un coup tout proche, l'oreille n'entend plus le vent un moment : le tonnerre parait d'autant plus fort
			for (int K = 0; K < N; ++K)
			{
				Frappe = std::max(Frappe * .999985f, std::min(std::fabs(Tonne[2 * K]) + std::fabs(Tonne[2 * K + 1]), 3.f));
				for (int O = 0; O < 2; ++O) Sortie[2 * K + O] = std::tanh((Ambiance[2 * K + O] * Creux + Tonne[2 * K + O]) * Est.Volume);
			}
		}
	};

	/** Le tonnerre d'un eclair, entendu depuis Oreille en regardant vers Regard (radians). Coups : instant et puissance de chaque decharge, qui repassent par le meme tronc. Rend du stereo et l'instant ou il commence (s).
	 *  Vrai : un enregistrement deja choisi pour cette distance, qui donne la matiere ; la forme du canal donne les claquements et leur ordre. */
	inline std::vector<float> Tonnerre(const std::vector<FBout>& Canal, FPoint Oreille, float Regard, const std::vector<std::pair<float, float>>& Coups, float Force, const FEnregistrement* Vrai, uint32_t Graine, double& Debut)
	{
		FHasard H(Graine); float Pres = 1e9f, Loin = 0.f; for (const FBout& B : Canal) { const float D = Longueur((B.A + B.B) * .5f - Oreille); Pres = std::min(Pres, D); Loin = std::max(Loin, D); }
		Pres = std::max(Pres, 25.f); Loin = std::min(std::max(Loin, Pres), Pres + 6500.f); Debut = double(Pres / SONV); const int Queue = int(4.5f * TAUX), N = int((Loin - Pres) / SONV * TAUX) + int(1.2f * TAUX) + Queue; std::vector<float> X(size_t(N) * 2, 0.f);
		// Des ondes en N toutes faites, selon la distance. De pres, leurs deux fronts claquent ; puis l'onde s'allonge en chemin, et l'air mange ses aigus, donc le claquement sec devient un grondement
		constexpr int CASES = 20, TAILLES = 3; std::vector<float> Onde[CASES][TAILLES];
		for (int C = 0; C < CASES; ++C) for (int T = 0; T < TAILLES; ++T)
		{
			const float D = 25.f * std::pow(800.f, float(C) / float(CASES - 1)), Duree = (T == 0 ? .0055f : T == 1 ? .0028f : .0013f) * std::pow(std::max(D, 50.f) / 300.f, .22f) * std::pow(std::max(Force, .2f), .25f), Coupe = Borne(2400.f * std::pow(D / 1000.f, -.85f), 90.f, 19000.f);
			const int M = std::max(int(Duree * TAUX), 6), Total = M + int(1.6f * TAUX / Coupe); const float A = 1.f - std::exp(-TOUR * Coupe / TAUX); float U = 0.f, W = 0.f; std::vector<float>& O = Onde[C][T]; O.resize(size_t(Total));
			for (int K = 0; K < Total; ++K) { const float E = (K < M ? 1.f - 2.f * float(K) / float(M) : 0.f) + (K == 0 || K == M ? 80.f * std::exp(-D / 380.f) : 0.f); U += A * (E - U); W += A * (U - W); O[size_t(K)] = W; }
		}
		auto Seme = [&](float Decale, float Gain, bool bTronc)
		{
			for (const FBout& B : Canal)
			{
				if (bTronc && !B.bTronc) continue;
				const float L = Longueur(B.B - B.A); const int Part = std::max(int(L / 7.f + .5f), 1);
				for (int P = 0; P < Part; ++P)
				{
					const FPoint V = B.A + (B.B - B.A) * ((float(P) + H.Un()) / float(Part)) - Oreille; const float D = std::max(Longueur(V), 25.f); const int C = int(Borne(std::log(D / 25.f) / std::log(800.f) * float(CASES - 1) + .5f, 0.f, float(CASES - 1))), T = B.Eclat > .9f ? 0 : B.Eclat > .3f ? 1 : 2;
					const float Vu = std::atan2(V.Y, V.X) - Regard, Cote = std::sin(Vu) * std::sqrt(V.X * V.X + V.Y * V.Y) / D, G = Gain * B.Eclat * (L / float(Part)) / 7.f * Pres / D; const std::vector<float>& O = Onde[C][T];
					for (int Oeil = 0; Oeil < 2; ++Oeil)
					{
						const float S = Oeil ? Cote : -Cote; int64_t Ou = int64_t(((D - Pres) / SONV + Decale - .00032f * S + .0004f) * TAUX); const float E = G * (1.f + .35f * S); if (Ou < 0) Ou = 0;
						for (size_t K = 0; K < O.size() && Ou + int64_t(K) < N; ++K) X[size_t(Ou + int64_t(K)) * 2 + size_t(Oeil)] += E * O[K];
					}
				}
			}
		};
		for (size_t C = 0; C < Coups.size(); ++C) Seme(Coups[C].first, Coups[C].second, C > 0);
		// Les echos du sol, des nuages et du relief : de plus en plus presents, et sourds, quand on s'eloigne
		{
			const float Salle = .10f + .30f * Borne(Pres / 5000.f, 0.f, 1.f); constexpr int LIGNES = 6; const int Longs[LIGNES] = { 3491, 5279, 7681, 10607, 14431, 19013 }; std::vector<float> L[LIGNES]; float Bas[LIGNES] = {}; for (int I = 0; I < LIGNES; ++I) L[I].assign(size_t(Longs[I]), 0.f);
			for (int K = 0; K < N; ++K)
			{
				float S[LIGNES], Tous = 0.f; for (int I = 0; I < LIGNES; ++I) { float& E = L[I][size_t(K % Longs[I])]; Bas[I] += .075f * (E - Bas[I]); S[I] = Bas[I]; Tous += S[I]; }
				const float G = X[size_t(K) * 2], D = X[size_t(K) * 2 + 1]; for (int I = 0; I < LIGNES; ++I) L[I][size_t(K % Longs[I])] = (I & 1 ? G : D) + .86f * (S[I] - Tous / 3.f);
				X[size_t(K) * 2] += Salle * (S[0] + S[2] - S[4]); X[size_t(K) * 2 + 1] += Salle * (S[1] - S[3] + S[5]);
			}
		}
		float Haut = 1e-9f; for (float V : X) Haut = std::max(Haut, std::fabs(V)); const float Part = Melange(1.f, .55f, Doux(300.f, 5000.f, Pres)); const float Serre = Melange(4.f, 1.f, Doux(200.f, 3000.f, Pres)) / Haut; for (float& V : X) V = Part * std::tanh(Serre * V);      // de pres, le claquement sature
		if (Vrai && Vrai->X.size() > 2)
		{
			const float Ton = H.Entre(.92f, 1.08f), G = Melange(.55f, .85f, Doux(300.f, 4000.f, Pres));
			const size_t M = Vrai->X.size() / 2 - 1;
			size_t D0 = 0; if (Pres < 2000.f) { float Fort = 0.f; for (float V : Vrai->X) Fort = std::max(Fort, std::fabs(V)); while (D0 < M && std::fabs(Vrai->X[2 * D0]) < .35f * Fort) ++D0; }      // de pres, pas de montee : le coup arrive d'un bloc
			for (size_t K = 0; K < size_t(N); ++K) { const float U = float(D0) + float(K) * Ton; const size_t A = size_t(U); if (A >= M) break; for (size_t O = 0; O < 2; ++O) X[K * 2 + O] += G * Melange(Vrai->X[A * 2 + O], Vrai->X[A * 2 + 2 + O], U - float(A)); }
		}
		// Tout pres, il ecrase tout ; a 1 km il reste deux fois plus fort qu'une averse ; au-dela de 25 km on ne l'entend plus
		const float Gain = std::min(.5f * std::pow(Pres / 1000.f, Pres < 1000.f ? -1.25f : -.7f), 9.f) * std::pow(Force, .4f) * Borne((25000.f - Pres) / 10000.f, 0.f, 1.f); const size_t Fin = size_t(2 * TAUX);
		for (size_t K = 0; K < size_t(N); ++K) { const float F = Gain * std::min(1.f, float(size_t(N) - K) / float(Fin)); X[K * 2] *= F; X[K * 2 + 1] *= F; }
		return X;
	}
}
