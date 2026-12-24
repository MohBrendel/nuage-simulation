#!/usr/bin/env python3
"""Combien gagne-t-on a calculer sur la carte graphique ? Le transport de l'air (etape, dans nuage.c), recopie en shader de calcul,
est compare au processeur : meme resultat, puis duree. Rien d'autre a installer que ce que visite.py utilise deja.

  python3 essai_gpu.py            grilles 128, 192 et 256
  python3 essai_gpu.py 64         une seule grille
"""
import ctypes, sys, time
import numpy as np
from nuage import H, ICI, FP, charge_c, ptr

SHADER = """#version 430
layout(local_size_x=8, local_size_y=8, local_size_z=4) in;
layout(std430, binding=0) readonly buffer A { float s[]; };
layout(std430, binding=1) readonly buffer B { float avant[]; };
layout(std430, binding=2) writeonly buffer C { float sortie[]; };
layout(std430, binding=3) readonly buffer D { float eau[]; };           // ql puis dth
layout(std430, binding=4) readonly buffer E { float profil[]; };        // r, rf, tv0 : nz+2 valeurs chacun, decalees d'une
uniform int n, nz; uniform float dx, dt, a0, t00;
int Y, Z, T;
float r(int k) { return profil[k+1]; }
float rf(int k) { return profil[nz+2 + k+1]; }
float tv0(int k) { return profil[2*(nz+2) + k+1]; }
float champ(int f, int o) { return s[f*T + o]; }
float lim(float a, float b) { return a*b > 0. ? sign(b)*min(min(2.*abs(a), abs(a + 2.*b)/3.), 2.*abs(b)) : 0.; }
// Memes flux que nuage.c : Koren pour les scalaires, ordre 4 peu diffusif pour le vent
float flux(int f, float v, int o, int p) {
  float a = champ(f, o-2*p), b = champ(f, o-p), m = champ(f, o), q = champ(f, o+p), g = m - b;
  if (f < 3) return (v*(7.*(b+m) - (a+q)) + abs(v)*.25*(q - a - 3.*g))/12.;
  return v*(v > 0. ? b + .5*lim(b-a, g) : m - .5*lim(q-m, g));
}
float vx(int m, int k, int o) { float a = champ(0, o); if (m == 3) return a; return m == 2 ? .5*(r(k)*a + r(k-1)*champ(0, o-Z))/rf(k) : .5*(a + champ(0, o - (m == 1 ? Y : 1))); }
float vy(int m, int k, int o) { float a = champ(1, o); if (m == 3) return a; return m == 2 ? .5*(r(k)*a + r(k-1)*champ(1, o-Z))/rf(k) : .5*(a + champ(1, o - (m == 1 ? Y : 1))); }
float vz(int m, int k, int o) { float a = champ(2, o)*rf(k); if (m == 3) return a; return .5*(a + (m == 2 ? champ(2, o-Z)*rf(k-1) : champ(2, o - (m == 1 ? Y : 1))*rf(k))); }
float flotte(int k, int o) { float l = eau[o]; return (champ(3,o) + t00 + eau[T+o])*(1. + .61*(champ(4,o) - l) - l - champ(5,o) - champ(6,o))/tv0(k) - 1.; }
void main() {
  ivec3 c = ivec3(gl_GlobalInvocationID); if (c.x >= n || c.y >= n || c.z >= nz) return;
  Y = n + 4; Z = Y*Y; T = Z*(nz + 4); int k = c.z, o = (k+2)*Z + (c.y+2)*Y + c.x + 2; float h = (1. - a0)*dt;
  for (int f = 0; f < 7; f++) {
    int m = min(f, 3); if (f == 2 && k == 0) { sortie[f*T + o] = 0.; continue; }
    float d = flux(f, vx(m,k,o+1), o+1, 1) - flux(f, vx(m,k,o), o, 1) + flux(f, vy(m,k,o+Y), o+Y, Y) - flux(f, vy(m,k,o), o, Y)
            + (flux(f, vz(m,k+1,o+Z), o+Z, Z) - flux(f, vz(m,k,o), o, Z))/(f == 2 ? rf(k) : r(k));
    float a = champ(f, o), x = a + a0*(avant[f*T + o] - a) - h/dx*d;
    if (f == 2) x += .5*9.81*h*(flotte(k, o) + flotte(k-1, o-Z));
    sortie[f*T + o] = x;
  }
}"""


def essai(ctx, n, tours=6):
    nz = n // 2; dx, dt, t00 = 100., .5, 300.; forme = (nz + 2 * H, n + 2 * H, n + 2 * H); z = (np.arange(nz + 2) - .5) * dx; f32 = lambda a: np.ascontiguousarray(a, np.float32)
    r, rf, tv0 = f32(1.2 * np.exp(-z / 9000)), f32(1.2 * np.exp(-(z - dx / 2) / 9000)), f32(300 + .003 * z)
    a = np.random.default_rng(0); onde = lambda p, q: np.sin(np.add.outer(np.add.outer(np.arange(forme[0]) * p, np.arange(n + 4) * q), np.arange(n + 4) * .37)).astype(np.float32)
    s = np.stack([g * onde(a.uniform(.1, .6), a.uniform(.1, .6)) + b for g, b in ((20, 0), (20, 0), (15, 0), (3, 1), (5e-3, .01), (1e-3, 1e-3), (1e-3, 1e-3))]); avant = s * np.float32(.99); eau = np.stack([1e-3 * abs(onde(.2, .3)), abs(onde(.3, .2))]).astype(np.float32)
    lib = charge_c(); sortie = np.zeros_like(s); liste = lambda e: (FP * 7)(*ptr(*e)); cf = ctypes.c_float; un = f32(np.ones(nz + 1)); zero = f32(np.zeros((n, n))); sol = np.full((n, n), -1, np.int32)
    def cpu(): lib.etape(n, n, nz, cf(dx), cf(dt), cf(.75), liste(s), liste(avant), liste(sortie), *ptr(*eau, r[1:], rf[1:], tv0[1:]), cf(t00), *ptr(un), sol.ctypes.data_as(ctypes.POINTER(ctypes.c_int)), -1, *ptr(zero, zero), None)
    cpu(); t = time.perf_counter(); [cpu() for _ in range(tours)]; tc = (time.perf_counter() - t) / tours
    prog = ctx.compute_shader(SHADER); tampons = [ctx.buffer(x) for x in (s, avant)] + [ctx.buffer(reserve=s.nbytes), ctx.buffer(eau), ctx.buffer(np.concatenate([r, rf, tv0]))]
    for i, b in enumerate(tampons): b.bind_to_storage_buffer(i)
    for nom, v in dict(n=n, nz=nz, dx=dx, dt=dt, a0=.75, t00=t00).items(): prog[nom] = v
    def gpu(): prog.run((n + 7) // 8, (n + 7) // 8, (nz + 3) // 4); ctx.memory_barrier()
    gpu(); ctx.finish(); t = time.perf_counter(); [gpu() for _ in range(tours)]; ctx.finish(); tg = (time.perf_counter() - t) / tours
    g = np.frombuffer(tampons[2].read(), np.float32).reshape(s.shape); d = (slice(H, -H),) * 3
    ecart = max(float(abs(g[f][d][1:] - sortie[f][d][1:]).max() / abs(sortie[f][d]).max()) for f in range(7))
    for b in tampons: b.release()
    print(f"{n:4} x {n} x {nz}   processeur {tc * 1000:7.1f} ms   carte {tg * 1000:7.1f} ms   {tc / tg:5.1f} fois   ecart {ecart:.0e}"); assert ecart < 1e-3, "La carte ne trouve pas le meme resultat"


if __name__ == "__main__":
    import moderngl
    try: ctx = moderngl.create_standalone_context(require=430, backend="egl")
    except Exception: ctx = moderngl.create_standalone_context(require=430)
    i = ctx.info; print("Carte :", i["GL_RENDERER"]); limite = i.get("GL_MAX_SHADER_STORAGE_BLOCK_SIZE", 0); print(f"Bloc de memoire maximal : {limite / 1e9:.1f} Go")
    for n in [int(a) for a in sys.argv[1:]] or (128, 192, 256):
        if 28 * (n + 4)**2 * (n // 2 + 4) > limite > 0: print(f"{n:4} : trop grand pour un bloc de cette carte")
        else: essai(ctx, n)
