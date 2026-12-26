#pragma once
// La forme d'un eclair, par le modele de claquage dielectrique (Niemeyer et al. 1984), resolu vite a la facon de Kim et al. 2007 : le canal porte des charges, le sol leur renvoie leurs images,
// et la decharge avance la ou le champ est le plus fort, au hasard, avec une probabilite champ^eta. C++ seul, sans Unreal : unreal/ecoute.py le compile aussi. Longueurs en metres.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_set>
#include <vector>

namespace NuagesFoudre
{
	struct FPoint { float X = 0.f, Y = 0.f, Z = 0.f; };
	inline FPoint operator+(FPoint A, FPoint B) { return { A.X + B.X, A.Y + B.Y, A.Z + B.Z }; }
	inline FPoint operator-(FPoint A, FPoint B) { return { A.X - B.X, A.Y - B.Y, A.Z - B.Z }; }
	inline FPoint operator*(FPoint A, float K) { return { A.X * K, A.Y * K, A.Z * K }; }
	inline float Longueur(FPoint A) { return std::sqrt(A.X * A.X + A.Y * A.Y + A.Z * A.Z); }

	struct FHasard
	{
		uint32_t E; explicit FHasard(uint32_t Graine) : E(Graine * 2654435761u | 1u) { for (int I = 0; I < 8; ++I) Un(); }
		float Un() { E ^= E << 13; E ^= E >> 17; E ^= E << 5; return float(E >> 8) / 16777216.f; }
		float Entre(float A, float B) { return A + (B - A) * Un(); }
		FPoint Boule() { FPoint P; do { P = { Entre(-1.f, 1.f), Entre(-1.f, 1.f), Entre(-1.f, 1.f) }; } while (Longueur(P) > 1.f); return P; }
	};

	/** Un bout de canal. Eclat : 1 pour le tronc, moins pour les branches. Chemin : distance parcourue par la decharge jusque-la, de 0 a 1. */
	struct FBout { FPoint A, B; float Eclat = 1.f, Chemin = 0.f; bool bTronc = false; };

	/** De Depart vers le sol (bSol) ou a travers le nuage, dans la direction Champ. Eta : 4 tres ramifie, 8 presque nu. */
	inline std::vector<FBout> Claque(FPoint Depart, FPoint Champ, bool bSol, float Eta, uint32_t Graine, int Combien = 1300)
	{
		FHasard H(Graine); const float Pas = bSol ? std::max(Depart.Z / 64.f, 20.f) : 130.f, Long = std::max(Longueur(Champ), 1e-3f); const FPoint Vers = Champ * (1.f / Long);
		struct FSite { int I, J, K, Parent; float Potentiel; };
		std::vector<FSite> Pris, Bord; std::unordered_set<uint64_t> Vus; Pris.reserve(Combien); Bord.reserve(Combien * 16);
		auto Cle = [](int I, int J, int K) { return (uint64_t(I + 1024) << 40) | (uint64_t(J + 1024) << 20) | uint64_t(K + 1024); };
		const float Sol = 2.f * Depart.Z / Pas;      // l'image d'un site a la cote k (en pas, depuis le depart) est a -Sol - k
		auto Charge = [&](const FSite& S, const FSite& C) { const float X = float(S.I - C.I), Y = float(S.J - C.J), Z = float(S.K - C.K), R = X * X + Y * Y; float V = -.5f / std::sqrt(R + Z * Z); if (bSol) { const float W = float(S.K + C.K) + Sol; V += .5f / std::sqrt(R + W * W + .25f); } return V; };
		// Le champ de l'orage : il tire la decharge vers le sol, un peu irregulier car l'air l'est aussi
		auto Dehors = [&](const FSite& S) { return .26f * (float(S.I) * Vers.X + float(S.J) * Vers.Y + float(S.K) * Vers.Z) + .10f * H.Un(); };
		auto Ajoute = [&](FSite S)
		{
			S.Parent = S.Parent < 0 ? -1 : S.Parent; const int Moi = int(Pris.size()); Pris.push_back(S); Vus.insert(Cle(S.I, S.J, S.K));
			for (FSite& B : Bord) B.Potentiel += Charge(B, S);
			for (int A = 0; A < 27; ++A)
			{
				FSite N{ S.I + A % 3 - 1, S.J + A / 3 % 3 - 1, S.K + A / 9 - 1, Moi, 0.f }; if (A == 13 || !Vus.insert(Cle(N.I, N.J, N.K)).second) continue;
				N.Potentiel = Dehors(N); for (const FSite& P : Pris) N.Potentiel += Charge(N, P); Bord.push_back(N);
			}
		};
		Ajoute({ 0, 0, 0, -1, 0.f }); int Fin = 0; std::vector<double> Somme;
		while (int(Pris.size()) < Combien)
		{
			float Bas = 1e9f, Haut = -1e9f; for (const FSite& B : Bord) { Bas = std::min(Bas, B.Potentiel); Haut = std::max(Haut, B.Potentiel); }
			Somme.resize(Bord.size()); double T = 0.; for (size_t N = 0; N < Bord.size(); ++N) { T += std::pow(double(Bord[N].Potentiel - Bas) / std::max(Haut - Bas, 1e-6f), double(Eta)); Somme[N] = T; }
			const size_t N = std::min(size_t(std::lower_bound(Somme.begin(), Somme.end(), T * double(H.Un())) - Somme.begin()), Bord.size() - 1);
			const FSite S = Bord[N]; Bord[N] = Bord.back(); Bord.pop_back(); Ajoute(S);
			const FPoint P{ float(S.I) * Pas, float(S.J) * Pas, float(S.K) * Pas }; Fin = int(Pris.size()) - 1;
			if (bSol ? Depart.Z + P.Z <= 0.f : P.X * Vers.X + P.Y * Vers.Y + P.Z * Vers.Z >= Long) break;
		}
		if (bSol && Depart.Z + float(Pris[Fin].K) * Pas > 0.f && Eta < 12.f) return Claque(Depart, Champ, bSol, Eta + 1.5f, Graine + 1u, Combien);      // trop ramifie pour atteindre le sol
		// Le tronc : ce qui relie le point touche au depart. Ailleurs, une branche brille selon ce qu'elle porte derriere elle
		const int Nb = int(Pris.size()); std::vector<char> Tronc(Nb, 0); for (int N = Fin; N >= 0; N = Pris[N].Parent) Tronc[N] = 1;
		std::vector<int> Porte(Nb, 1), Rang(Nb, 0); for (int N = Nb - 1; N > 0; --N) Porte[Pris[N].Parent] += Porte[N]; int Plus = 1; for (int N = 1; N < Nb; ++N) { Rang[N] = Rang[Pris[N].Parent] + 1; Plus = std::max(Plus, Rang[N]); }
		std::vector<FPoint> Lieux(Nb); for (int N = 0; N < Nb; ++N) { Lieux[N] = Depart + (FPoint{ float(Pris[N].I), float(Pris[N].J), float(Pris[N].K) } + H.Boule() * (N ? .62f : 0.f)) * Pas; if (bSol) Lieux[N].Z = std::max(Lieux[N].Z, 0.f); }      // le reseau ne doit pas se voir
		if (bSol) Lieux[Fin].Z = 0.f;
		// Entre deux sites, le canal zigzague encore : chaque milieu s'ecarte un peu, ce qui donne une vingtaine de degres d'un bout de 10 m a l'autre, comme sur les photos
		std::vector<FBout> Sortie; Sortie.reserve(Nb * 6);
		for (int N = 1; N < Nb; ++N)
		{
			if (!Tronc[N] && Porte[N] < 2) continue;      // les plus petites pousses ne se voient pas
			const int P = Pris[N].Parent, Coupe = Tronc[N] ? 8 : Porte[N] > 2 ? 4 : 2; std::vector<FPoint> L(Coupe + 1); L[0] = Lieux[P]; L[Coupe] = Lieux[N];
			for (int E = Coupe; E > 1; E /= 2) for (int I = 0; I < Coupe; I += E) { const float D = Longueur(L[I + E] - L[I]); L[I + E / 2] = (L[I] + L[I + E]) * .5f + H.Boule() * (.13f * D); if (bSol) L[I + E / 2].Z = std::max(L[I + E / 2].Z, 0.f); }
			const float Eclat = Tronc[N] ? 1.f : std::min(.10f + .55f * std::pow(float(Porte[N]) / float(Nb), .45f), .6f);
			for (int I = 0; I < Coupe; ++I) Sortie.push_back({ L[I], L[I + 1], Eclat, (float(Rang[P]) + float(I) / float(Coupe)) / float(Plus), Tronc[N] != 0 });
		}
		return Sortie;
	}

	/** Tout ce que l'orage sait faire. A partir de FARFADET, cela se passe au-dessus de lui. Meme ordre que le menu. */
	enum EGenre { DEDANS, NAPPE, AUTRE_NUAGE, AIR, SOL, POSITIF, CIEL_BLEU, ASCENDANT, ARAIGNEE, CHAPELET, BOULE, FARFADET, HALO, ELFE, JET_BLEU, JET_GEANT, NB_GENRES };

	struct FCouleur { float R, V, B; };

	/** Lumiere de l'azote qu'une decharge froide excite, selon l'altitude Z (m), donc la pression. Son rouge (premier systeme positif) est lent : dans l'air dense, un choc eteint la molecule avant qu'elle brille. La moitie y echappe vers 53 km, presque rien plus bas.
	 *  Il reste alors le violet de l'azote neutre et, plus haut, le bleu de l'azote ionise. Hauteur d'echelle de l'air : 7 km. Meme calcul que NuitAzote dans Ciel.ush, pour les canaux qui changent de couleur en montant. */
	inline FCouleur Azote(float Z)
	{
		auto Doux_ = [](float X) { X = std::min(std::max(X, 0.f), 1.f); return X * X * (3.f - 2.f * X); }; const float Bleu = Doux_((Z - 6000.f) / 16000.f), Rouge = std::pow(1.f / (1.f + std::exp((53000.f - Z) / 7000.f)), 1.3f);
		const float A[3] = { .55f, .30f, 1.f }, B[3] = { .22f, .40f, 1.f }, C[3] = { 1.f, .16f, .14f }; float R[3]; for (int I = 0; I < 3; ++I) { const float X = A[I] + (B[I] - A[I]) * Bleu; R[I] = X + (C[I] - X) * Rouge; }
		return { R[0], R[1], R[2] };
	}

	/** Un phenomene pret a jouer. Montee : duree (s) pendant laquelle le canal pousse. Tenue : temps qu'il met a s'eteindre (s) ; 0, celui d'un eclair ordinaire. Coups : 0, au hasard. */
	struct FPhenomene
	{
		std::vector<FBout> Bouts; float Montee = 0.f, Tenue = 0.f, Force = 1.f; int Coups = 0; bool bMuet = false, bPropre = false;
		FCouleur Couleur{ 1.f, 1.f, 1.f };                  // si bPropre : sa couleur a lui, au lieu de celle du courant
		bool bAzote = false;                                // decharge froide : chaque bout prend la couleur de l'azote a son altitude
		float Rayon = 0.f, Epais = 0.f;      // halo et elfe : une nappe ronde a 85 km. Epais 0 : disque ; sinon anneau qui s'elargit
	};

	/** Compose un phenomene. Foyer : ou les charges se separent ; Bas, Dessus : base et sommet du nuage (m). Tailles et altitudes : Farges et Blanc 2016, Soula 2010, van der Velde 2010. */
	inline FPhenomene Compose(EGenre Genre, FPoint Foyer, float Bas, float Dessus, uint32_t Graine)
	{
		FPhenomene P; FHasard H(Graine ^ 0x9e37u); uint32_t Rang_ = 0; const float Tour = H.Entre(0.f, 6.2832f);
		auto Vers = [&](float Angle, float Long, float Z) { return FPoint{ std::cos(Angle) * Long, std::sin(Angle) * Long, Z }; };
		auto Tire = [&](FPoint De, FPoint Champ, bool bSol, float Eta, int Combien) { const std::vector<FBout> B = Claque(De, Champ, bSol, Eta, Graine + 31u * ++Rang_, Combien); P.Bouts.insert(P.Bouts.end(), B.begin(), B.end()); };
		auto Fil = [&](FPoint De, FPoint A, float Tremble, int Combien, float Puissance, bool bTronc)      // un filament qui ondule de plus en plus, et tremble
		{
			const FPoint F1 = H.Boule() * 3.14f, F2 = H.Boule() * 3.14f; const float Onde = .07f * Longueur(A - De), W = H.Entre(3.f, 7.f); FPoint Avant = De; for (int I = 1; I <= Combien; ++I) { const float T = float(I) / float(Combien), U = std::pow(T, Puissance); FPoint Q{ De.X + (A.X - De.X) * U, De.Y + (A.Y - De.Y) * U, De.Z + (A.Z - De.Z) * T }; Q.X += Onde * T * (std::sin(W * T + F1.X) - std::sin(F1.X) * (1.f - T) + .4f * std::sin(2.7f * W * T + F2.X)); Q.Y += Onde * T * (std::sin(W * T + F1.Y) + .4f * std::sin(2.7f * W * T + F2.Y)); if (I < Combien) Q = Q + H.Boule() * Tremble; P.Bouts.push_back({ Avant, Q, bTronc ? 1.f : .3f, T, bTronc }); Avant = Q; }
		};
		switch (Genre)
		{
		case AUTRE_NUAGE: Tire(Foyer, Vers(Tour, H.Entre(7000.f, 14000.f), H.Entre(-600.f, 900.f)), false, 6.f, 900); break;
		case AIR: for (int I = 0; I < 3; ++I) Tire(Foyer, Vers(Tour + H.Entre(-.4f, .4f), H.Entre(4000.f, 7500.f), H.Entre(-1800.f, 300.f)), false, 5.f, 350); break;
		case SOL: Tire(Foyer, { 0.f, 0.f, -Foyer.Z }, true, H.Entre(4.3f, 6.5f), 1300); break;
		case POSITIF: { const FPoint De{ Foyer.X + std::cos(Tour) * 3500.f, Foyer.Y + std::sin(Tour) * 3500.f, Dessus * .85f }; Tire(De, { 0.f, 0.f, -De.Z }, true, 8.f, 1300); P.Coups = 1; P.Tenue = .16f; P.Force = 1.6f; break; }      // part de haut, presque nu, un seul coup qui dure
		case CIEL_BLEU: { const FPoint A = Vers(Tour, H.Entre(8000.f, 13000.f), -.15f * Foyer.Z); Tire(Foyer, A, false, 8.f, 500); const FPoint De = P.Bouts.empty() ? Foyer + A : P.Bouts.back().B; Tire(De, { 0.f, 0.f, -De.Z }, true, 6.f, 1200); break; }      // sort par le flanc, file loin, puis tombe
		case ASCENDANT: { const FPoint De{ Foyer.X, Foyer.Y, 60.f }; for (int I = 0; I < 3; ++I) Tire(De, Vers(H.Entre(0.f, 6.28f), .45f * Bas, Bas + 400.f), false, 5.f, 450); P.Montee = .12f; break; }
		case ARAIGNEE: { const FPoint De{ Foyer.X, Foyer.Y, Dessus > 7000.f ? .55f * Dessus : Bas - 60.f }; for (int I = 0; I < 7; ++I) Tire(De, Vers(Tour + .9f * float(I) + H.Entre(-.3f, .3f), H.Entre(5000.f, 10000.f), H.Entre(-150.f, 150.f)), false, 4.5f, 260); P.Montee = .45f; P.Tenue = .35f; P.Force = .55f; break; }      // rampe sous l'enclume, sur des kilometres
		case CHAPELET:
			Tire(Foyer, { 0.f, 0.f, -Foyer.Z }, true, 9.f, 1200); P.Coups = 1; P.Tenue = .55f; P.Force = 1.2f;
			for (size_t I = 0; I < P.Bouts.size(); ++I) if (std::sin(P.Bouts[I].Chemin * 260.f) < -.1f) P.Bouts[I].bTronc = false, P.Bouts[I].Eclat = .1f;      // les perles restent allumees, l'entre-deux s'eteint avec les branches
			break;
		case BOULE: for (int I = 0; I < 6; ++I) { const FPoint U = H.Boule(); P.Bouts.push_back({ Foyer + U * (-.11f), Foyer + U * .11f, 1.f, 0.f, true }); } P.Coups = 1; P.Tenue = 9.f; P.Force = .25f; P.bMuet = P.bPropre = true; P.Couleur = { 1.f, .55f, .20f }; break;      // 30 cm, au ras du sol, une dizaine de secondes
		case FARFADET:                                          // colonnes rouges, filaments violets vers le bas, panache vers le haut
			for (int N = 4 + int(H.Un() * 5.f); N > 0; --N)
			{
				const FPoint C{ Foyer.X + H.Entre(-20000.f, 20000.f), Foyer.Y + H.Entre(-20000.f, 20000.f), 73000.f }; const float Cime = H.Entre(82000.f, 90000.f), Pied = H.Entre(42000.f, 55000.f);
				for (int I = 0; I < 9; ++I)
				{
					const FPoint U = H.Boule(); const float Coude = H.Entre(57000.f, 66000.f); Fil(C, { C.X + U.X * 2600.f, C.Y + U.Y * 2600.f, Coude }, 90.f, 14, 1.8f, true); const FPoint Q = P.Bouts.back().B;
					for (int K = 0; K < 2; ++K) { const FPoint V = U * 2200.f + H.Boule() * 2600.f; Fil(Q, { Q.X + V.X, Q.Y + V.Y, Pied + H.Entre(0.f, .6f) * (Coude - Pied) }, 110.f, 18, 1.2f, false); }      // chaque filament se dedouble
					if (I < 5) Fil(C, { C.X + U.X * 4200.f, C.Y + U.Y * 4200.f, 73000.f + H.Entre(.4f, 1.f) * (Cime - 73000.f) }, 110.f, 12, .8f, true);      // le panache s'evase vers le haut
				}
			}
			P.bAzote = true; P.Coups = 1; P.Tenue = .14f; P.Force = .5f; P.bMuet = P.bPropre = true; break;
		case HALO: P.Rayon = 34000.f; P.Couleur = Azote(78000.f); P.Coups = 1; P.Tenue = .16f; P.Force = .5f; P.bMuet = P.bPropre = true; break;
		case ELFE: P.Rayon = 200000.f; P.Epais = 16000.f; P.Couleur = Azote(88000.f); P.Coups = 1; P.Tenue = .22f; P.Force = .5f; P.bMuet = P.bPropre = true; break;
		case JET_BLEU: case JET_GEANT:
		{
			const bool bGeant = Genre == JET_GEANT; const float Fin = bGeant ? H.Entre(78000.f, 90000.f) : H.Entre(38000.f, 46000.f); const FPoint De{ Foyer.X, Foyer.Y, Dessus };
			for (int I = bGeant ? 22 : 16; I > 0; --I) { const FPoint U = H.Boule(); const float Z = Dessus + (Fin - Dessus) * H.Entre(.7f, 1.f), L = (bGeant ? .16f : .20f) * (Z - Dessus), Mi = std::min(50000.f, Dessus + .6f * (Z - Dessus)), T = (Mi - Dessus) / (Z - Dessus); const FPoint M{ De.X + U.X * L * T, De.Y + U.Y * L * T, Mi }; Fil(De, M, 70.f, 20, 1.3f, false); Fil(P.Bouts.back().B, { De.X + U.X * L, De.Y + U.Y * L, Z }, 110.f, 20, 1.3f, true); }
			for (FBout& B : P.Bouts) B.Chemin = (B.B.Z - Dessus) / (Fin - Dessus);
			P.bAzote = true; P.Coups = 1; P.Montee = .5f; P.Tenue = .45f; P.Force = .4f; P.bMuet = P.bPropre = true; break;
		}
		default: break;      // DEDANS et NAPPE : le canal reste cache, seul le nuage s'illumine
		}
		std::stable_sort(P.Bouts.begin(), P.Bouts.end(), [](const FBout& A, const FBout& B) { return A.Chemin < B.Chemin; });      // pour qu'il pousse dans l'ordre
		return P;
	}
}
