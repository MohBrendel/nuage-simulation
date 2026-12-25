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
}
