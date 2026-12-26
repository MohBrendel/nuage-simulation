"""Ecoute et regarde la foudre et le vent sans Unreal, avec exactement le code du plugin (Son.h et Foudre.h).

  python3 unreal/ecoute.py          sons et image dans unreal/apercu : vent qui monte, tornade qui passe, tonnerre de plus en plus loin, formes d'eclairs
  python3 unreal/ecoute.py --test   le vent monte, vient du bon cote ; le tonnerre est plus fort et plus sec de pres ; l'eclair touche le sol"""
import os, subprocess, sys, tempfile, wave
import numpy as np
ICI = os.path.dirname(os.path.abspath(__file__)); DOSSIER, DONNEES = os.path.join(ICI, "apercu"), os.path.join(ICI, "Nuages/Donnees"); T = 48000
# Une commande par ligne : « vent s v0 v1 cote neige » (un vent qui passe de v0 a v1 ; cote : secteur d'une tornade, -1 sans ; neige : 1 si le sol en est couvert), « tonnerre distance graine », « eclair graine eta », « salve n » (n coups de 25 s, un par seconde), « genre numero graine » (EGenre dans Foudre.h)
CODE = r"""
#include "Son.h"
#include <cstdlib>
#include <string>
using namespace NuagesSon;
int main(int Combien, char** A)
{
	const std::string Q = A[1]; const auto F = [&](int I) { return float(std::atof(A[I])); };
	const auto Eclair = [](uint32_t G, float Eta) { return NuagesFoudre::Claque({ 0.f, 0.f, 5200.f }, { 0.f, 0.f, -5200.f }, true, Eta, G); };
	const auto Ecrit = [](const float* X, size_t N) { std::fwrite(X, 4, N, stdout); };
	if (Q == "vent")
	{
		FMoteur M(3); const int N = 480, Tout = int(F(2) * TAUX / N); std::vector<float> X(2 * N);
		for (int I = 0; I < Tout; ++I) { FReglages R; const float P = float(I) / float(Tout), V = F(3) + (F(4) - F(3)) * P; R.Ici = V; R.Neige = Combien > 6 ? F(6) : 0.f; const int C = std::atoi(A[5]); if (C >= 0) for (int S = 0; S < SOURCES; ++S) { const int E = std::abs((S - C + 12) % 8 - 4); R.Autour[S] = 70.f * std::exp(-8.f * (P - .5f) * (P - .5f)) * (E == 0 ? 1.f : E == 1 ? .6f : .2f); } M.Regle(R); M.Rend(X.data(), N); Ecrit(X.data(), X.size()); }
	}
	else if (Q == "tonnerre")
	{
		const std::string Ou = std::string(A[4]) + "/son_tonnerre_"; const FTonnerres V{ Charge((Ou + "proche.wav").c_str()), Charge((Ou + "roulement.wav").c_str()), Charge((Ou + "sec.wav").c_str()) };
		const float D = F(2); const uint32_t G = uint32_t(std::atoi(A[3])); auto C = Eclair(G, 5.f); const auto Nuage = NuagesFoudre::Claque({ 0.f, 0.f, 5200.f }, { 4000.f, 1500.f, 300.f }, false, 5.f, G + 9u); C.insert(C.end(), Nuage.begin(), Nuage.end()); double Quand; float X0 = D; FPoint Pied; for (const FBout& B : C) if (B.bTronc && B.B.Z <= 0.f) Pied = B.B;
		for (float P = 0.f; P < D; X0 += 10.f) { P = 1e9f; for (const FBout& B : C) P = std::min(P, Longueur(B.B - FPoint{ Pied.X + X0, Pied.Y, 2.f })); }      // le canal penche : on recule jusqu'a etre vraiment a cette distance
		auto X = Tonnerre(C, { Pied.X + X0, Pied.Y, 2.f }, 1.57f, { { 0.f, 1.f }, { .07f, .6f }, { .16f, .7f } }, 1.f, V, G, Quand);
		FMoteur M(3); const size_t N = X.size() / 2; std::vector<float> Y(X.size()); M.Ajoute(std::move(X), 0.); M.Rend(Y.data(), int(N)); Ecrit(Y.data(), Y.size());
	}
	else if (Q == "orage")      // n eclairs a D m au meme instant, sous 60 mm/h et 12 m/s de vent ; n = 0 : l'averse seule
	{
		const std::string Ou = std::string(A[4]) + "/son_"; const FTonnerres V{ Charge((Ou + "tonnerre_proche.wav").c_str()), Charge((Ou + "tonnerre_roulement.wav").c_str()), Charge((Ou + "tonnerre_sec.wav").c_str()) };
		FMoteur M(3); M.Pluie = Charge((Ou + "pluie.wav").c_str()); FReglages R; R.Ici = 12.f; R.Pluie = .4f * std::min(std::pow(3.f, .55f), 1.6f); M.Regle(R); std::vector<float> Y(24 * size_t(TAUX)); M.Rend(Y.data(), 6 * TAUX);
		for (int I = 0; I < std::atoi(A[3]); ++I) { double Quand; M.Ajoute(Tonnerre(Eclair(uint32_t(4 + I), 5.f), { F(2), 0.f, 2.f }, 1.57f, { { 0.f, 1.f }, { .07f, .6f } }, 1.f, V, uint32_t(4 + I), Quand), 0.); }
		M.Rend(Y.data(), 12 * TAUX); Ecrit(Y.data(), Y.size());
	}
	else if (Q == "couvre")      // un son tenu a 440 Hz, puis un eclair a 150 m au bout de 3 s : le premier ne doit pas etre coupe
	{
		const std::string Ou = std::string(A[2]) + "/son_tonnerre_"; const FTonnerres V{ Charge((Ou + "proche.wav").c_str()), Charge((Ou + "roulement.wav").c_str()), Charge((Ou + "sec.wav").c_str()) };
		FMoteur M(3); std::vector<float> C(20 * size_t(TAUX)), Y(16 * size_t(TAUX)); for (size_t K = 0; K < C.size() / 2; ++K) C[2 * K] = C[2 * K + 1] = .06f * std::sin(6.2831853f * 440.f * float(K % 4800) / float(TAUX)); M.Ajoute(std::move(C), 0.); double Quand; M.Ajoute(Tonnerre(Eclair(4u, 5.f), { 150.f, 0.f, 2.f }, 1.57f, { { 0.f, 1.f } }, 1.f, V, 4u, Quand), 3.); M.Rend(Y.data(), 8 * TAUX); Ecrit(Y.data(), Y.size());
	}
	else if (Q == "salve")
	{
		FMoteur M(3); std::vector<float> X(2 * size_t(TAUX)); for (int I = 0; I < std::atoi(A[2]); ++I) { std::vector<float> C(50 * size_t(TAUX), 0.f); for (int K = 0; K < 4800; ++K) C[size_t(K)] = .5f * std::sin(.06f * float(K)); M.Ajoute(std::move(C), 0.); M.Rend(X.data(), TAUX); Ecrit(X.data(), X.size()); }
	}
	else if (Q == "genre") for (const FBout& B : NuagesFoudre::Compose(NuagesFoudre::EGenre(std::atoi(A[2])), { 0.f, 0.f, 5200.f }, 1200.f, 11000.f, uint32_t(std::atoi(A[3]))).Bouts) { const float V[8] = { B.A.X, B.A.Y, B.A.Z, B.B.X, B.B.Y, B.B.Z, B.Chemin, B.bTronc ? 1.f : 0.f }; Ecrit(V, 8); }
	else for (const FBout& B : Eclair(uint32_t(std::atoi(A[2])), F(3))) { const float V[8] = { B.A.X, B.A.Y, B.A.Z, B.B.X, B.B.Y, B.B.Z, B.Eclat, B.bTronc ? 1.f : 0.f }; Ecrit(V, 8); }
	return 0;
}
"""


def outil():
    d = tempfile.mkdtemp(); open(d + "/a.cpp", "w").write(CODE); subprocess.run(["g++", "-std=c++20", "-O2", "-Wall", "-Wextra", "-Wshadow", "-I" + os.path.join(ICI, "Nuages/Source/Nuages"), d + "/a.cpp", "-o", d + "/a"], check=True)
    return lambda *q, n=2: np.frombuffer(subprocess.run([d + "/a", *map(str, q)], capture_output=True, check=True).stdout, np.float32).reshape(-1, n)


niveau = lambda x: 20 * np.log10(np.sqrt((x**2).mean()) + 1e-9)
def aigus(x): f = np.abs(np.fft.rfft(x.mean(1)))**2; return float(100 * f[np.fft.rfftfreq(len(x), 1 / T) > 1000].sum() / f.sum())
def hauteur(x): f = np.abs(np.fft.rfft(x.mean(1) * np.hanning(len(x))))**2; return float((f * np.fft.rfftfreq(len(x), 1 / T)).sum() / f.sum())


def verifie(va):
    v = [va("vent", 12, a, a, -1)[2 * T:] for a in (3, 10, 25, 50)]; n, h = [niveau(x) for x in v], [hauteur(x) for x in v]; print("vent 3, 10, 25, 50 m/s :", *(f"{a:.0f} dB {b:.0f} Hz," for a, b in zip(n, h))); assert all(b > a + 5 for a, b in zip(n, n[1:]))
    # Regard vers +x : le secteur 2 (+y) est a droite, le 6 a gauche. Sans tornade, le vent entoure la tete
    d, g, r = va("vent", 12, 2, 2, 2)[5 * T:7 * T], va("vent", 12, 2, 2, 6)[5 * T:7 * T], v[2]; e = [niveau(x[:, 1]) - niveau(x[:, 0]) for x in (d, g, r)]; c = np.corrcoef(r.T)[0, 1]; print(f"droite moins gauche : tornade a droite {e[0]:+.1f} dB, a gauche {e[1]:+.1f} dB, vent seul {e[2]:+.1f} dB (ressemblance des deux oreilles {c:.2f})"); assert e[0] > 2 and e[1] < -2 and abs(e[2]) < 2 and c < .8
    t = [va("tonnerre", x, 4, DONNEES) for x in (100, 1000, 4000, 12000)]; m = [max(niveau(x[i:i + T // 2]) for i in range(0, 8 * T, T // 4)) for x in t]; h = [aigus(x[:T // 3]) for x in t]; print("tonnerre a 0,1, 1, 4, 12 km :", *(f"{a:.0f} dB {b:.2g} % d'aigus," for a, b in zip(m, h))); assert m[0] > m[1] + 1 and all(a > b + 3 for a, b in zip(m[1:], m[2:])) and h[0] > 4 * h[2]
    # De pres : la premiere demi-seconde domine, des aigus que les enregistrements n'ont pas, et deux oreilles qui n'entendent pas la meme chose. A 1 km le canal est a droite (vers -x, en regardant vers +y)
    x = t[0]; c, e = np.corrcoef(x[:3 * T].T)[0, 1], niveau(t[1][:T, 1]) - niveau(t[1][:T, 0]); print(f"a 100 m : {niveau(x[:T // 2]) - niveau(x[3 * T:5 * T]):.0f} dB de plus au debut que 3 s apres, ressemblance des oreilles {c:.2f}, a 1 km droite moins gauche {e:+.1f} dB"); assert niveau(x[:T // 2]) > niveau(x[3 * T:5 * T]) + 4 and h[0] > 5 and c < .6 and e > 1
    f = lambda x: max(niveau(x[i:i + T // 2]) for i in range(0, len(x) - T // 2, T // 4)); a = f(va("orage", 1000, 0, DONNEES)); o = [f(va("orage", d, k, DONNEES)) for d, k in ((1000, 1), (5000, 1), (5000, 4))]; print(f"averse seule {a:.0f} dB ; avec un eclair a 1 km {o[0]:.0f} dB, a 5 km {o[1]:.0f} dB, quatre a 5 km {o[2]:.0f} dB"); assert o[0] > a + 4 and o[1] > a + 1 and o[2] > o[1] + 1
    x = va("couvre", DONNEES).mean(1); k = np.arange(T // 2) * 2j * np.pi * 440 / T; ton = [20 * np.log10(abs((x[int(s * T):][:T // 2] * np.hanning(T // 2) * np.exp(k)).sum())) for s in np.arange(1, 7.4, .5)]; print(f"un son tenu, avant un eclair a 150 m puis dessous : {ton[0]:.0f} dB, au plus bas {min(ton):.0f} dB"); assert min(ton) > ton[0] - 5
    x = va("salve", 40); entendus = [abs(x[i * T:i * T + 2400]).max() for i in range(40)]; print(f"40 coups longs a une seconde d'ecart : le plus faible sort a {min(entendus):.2f}, le plus fort a {max(entendus):.2f}"); assert min(entendus) > .8 * max(entendus)
    s = [va("vent", 8, a, a, -1, k)[2 * T:] for a in (3, 16) for k in (0, 1)]; print("aigus du vent, sol nu puis enneige : a 3 m/s", *(f"{aigus(x):.2g} %" for x in s[:2]), ", a 16 m/s", *(f"{aigus(x):.2g} %" for x in s[2:])); assert niveau(s[1]) < niveau(s[0]) and aigus(s[1]) < .5 * aigus(s[0])      # la neige etouffe ; un vent fort la fait crisser
    for g in range(6): q = va("eclair", g + 1, 4.5 + .6 * g, n=8); assert q[:, 5].min() == 0 and (q[:, 7] > .5).sum() > 200 and np.isfinite(q).all()
    q = va("eclair", 3, 5, n=8); q = q[q[:, 7] > .5]; a = (q[:, 3:6] - q[:, :3]); a /= np.linalg.norm(a, axis=1)[:, None]; angle = np.degrees(np.arccos(np.clip((a[1:] * a[:-1]).sum(1), -1, 1))).mean(); print(f"eclair : il touche le sol, et tourne de {angle:.0f} degres d'un bout de canal a l'autre"); assert 8 < angle < 35
    z = {k: va("genre", k, 5, n=8) for k in range(16)}; haut, bas = {k: q[:, 5].max() / 1000 for k, q in z.items() if len(q)}, {k: q[:, 5].min() / 1000 for k, q in z.items() if len(q)}; print("phenomenes, bas et haut (km) :", *(f"{k}: {bas[k]:.1f}-{haut[k]:.0f}" for k in haut))
    assert not any(len(z[k]) for k in (0, 1, 12, 13)) and all(bas[k] == 0 for k in (4, 5, 6, 9)) and 40 < bas[11] and 80 < haut[11] < 91 and 11 <= bas[14] < haut[14] < 47 and 77 < haut[15] < 91 and haut[10] < 6 and all((np.diff(q[:, 6]) >= 0).all() for q in z.values())
    print("Tout est bon.")


def montre(va):
    import cv2; os.makedirs(DOSSIER, exist_ok=True)
    def ecrit(nom, x):
        with wave.open(f"{DOSSIER}/{nom}.wav", "wb") as f: f.setnchannels(2); f.setsampwidth(2); f.setframerate(T); f.writeframes((np.clip(x, -1, 1) * 32700).astype("<i2").tobytes())
        print(f"{DOSSIER}/{nom}.wav")
    ecrit("vent_qui_monte", va("vent", 40, 3, 50, -1)); ecrit("tornade_qui_passe", va("vent", 30, 8, 8, 2)); trou = np.zeros((T // 2, 2), np.float32); ecrit("tonnerre_100m_1km_4km_12km", np.concatenate([y for x in (100, 1000, 4000, 12000) for y in (va("tonnerre", x, 4, DONNEES)[:13 * T], trou)])); I = []
    for g in range(4):
        q = va("eclair", 11 * g + 2, 4.4 + .7 * g, n=8); im = np.zeros((700, 480), np.float32); p = lambda x, z: (int((x * .13 + 240) * 16), int((690 - z * .13) * 16))
        for a in q[np.argsort(q[:, 6])]: cv2.line(im, p(a[0], a[2]), p(a[3], a[5]), float(a[6])**1.2, 2 if a[7] else 1, cv2.LINE_AA, 4)
        h = .5 * cv2.GaussianBlur(im, (0, 0), 3) + cv2.GaussianBlur(im, (0, 0), 15); I.append((np.clip(im[..., None] + h[..., None] * [1., .52, .62], 0, 1)**(1 / 2.2) * 255).astype(np.uint8))
    G = []
    for k in (2, 3, 5, 6, 7, 8, 9, 11, 14, 15):
        q = va("genre", k, 5, n=8); large = max(np.abs(q[:, :6].reshape(-1, 2, 3)[..., 0]).max(), 8000 if k < 11 else 45000); im = np.zeros((420, 380), np.float32); e = min(180 / large, 400 / max(q[:, 5].max(), 1)); p = lambda x, z: (int((190 + x * e) * 16), int((410 - z * e) * 16))
        for a in q: cv2.line(im, p(a[0], a[2]), p(a[3], a[5]), 1. if a[7] else .45, 1, cv2.LINE_AA, 4)
        G.append((np.clip(im + 1.2 * cv2.GaussianBlur(im, (0, 0), 5), 0, 1)**(1 / 2.2) * 255).astype(np.uint8))
    cv2.imwrite(f"{DOSSIER}/phenomenes.png", np.concatenate([np.concatenate(G[:5], 1), np.concatenate(G[5:], 1)], 0))
    cv2.imwrite(f"{DOSSIER}/eclairs.png", np.concatenate(I, 1)); print(f"{DOSSIER}/eclairs.png")


if __name__ == "__main__": (verifie if "--test" in sys.argv else montre)(outil())
