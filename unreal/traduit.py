#!/usr/bin/env python3
"""Traduit nuage.comp (OpenGL) en Nuage.usf (Unreal), pour n'avoir qu'une seule physique a entretenir.

  python3 unreal/traduit.py          ecrit Nuages/Shaders/Nuage.usf
  python3 unreal/traduit.py --test   retraduit le resultat vers OpenGL, l'execute et le compare au processeur (besoin de glslang-tools et spirv-cross)
"""
import os, re, sys
ICI = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.dirname(ICI))
import carte

SORTIE = os.path.join(ICI, "Nuages/Shaders/Nuage.usf")
TAMPONS = "s avant sortie eau prof phi rhs niv surf compte vmax".split()
NOYAUX = carte.NOYAUX + ["MONTRE", "BRUIT", "SONDE", "COUVRE", "SUIT", "DEPLACE", "MELANGE", "AXE", "FIN", "RECOLLE", "PEAU", "MESURE", "RAFFINE"]    # ceux-la, propres a Unreal, sont dans Montre.ush


def traduit():
    t = open(os.path.join(ICI, "../nuage.comp"), encoding="utf-8").read()
    t = re.sub(r"#if NOYAU == ETAPE\nlayout.*?#endif\n", "", t, count=1, flags=re.S); t = re.sub(r"layout\(std430.*\n", "", t)
    reglages = [(ty, nom.strip()) for ty, noms in re.findall(r"uniform (\w+) ([^;]+);", t) for nom in noms.split(",")]
    t = re.sub(r"uniform \w+ [^;]+;", "", t)
    # Unreal ne distingue pas m de M dans les noms de reglages : la grille grossiere devient gros_m
    noms = {n: "p_" + ("gros_" + n.lower() if n.isupper() else n) for _, n in reglages} | {n: "b_" + n for n in TAMPONS if n != "vmax"} | {"vmax": "b_vmax[0]"}
    types = {"vec2": "float2", "vec4": "float4", "ivec2": "int2", "ivec3": "int3", "gl_GlobalInvocationID": "fil", "gl_LocalInvocationIndex": "rang", "barrier": "GroupMemoryBarrierWithGroupSync",
             "atomicMax": "InterlockedMax", "floatBitsToUint": "asuint", "shared": "groupshared", "const": "static const"}
    t = t.replace("vec2(0)", "vec2(0., 0.)").replace("#ifdef MER", "#if MER")
    t = re.sub(r"#define TAILLE.*\n", "", t); t = re.sub(r"TAILLE(\([^)]*\)); ?", r"\n#define FILS [numthreads\1]\n", t)
    t = t.replace("void main()", "FILS void Calcule(uint3 fil : SV_DispatchThreadID, uint rang : SV_GroupIndex)")
    t = re.sub(r"= (?:float|int)\[\d\]\((.*?)\)(?=;|, \w+\[\d\] =)", r"= {\1}", t)
    t = re.sub(r"(?<![\w.])[A-Za-z_]\w*", lambda m: noms.get(m[0], types.get(m[0], m[0])), t)
    fin = t.rstrip(); assert fin.endswith("#endif")
    return "\n".join(["// Ecrit par unreal/traduit.py a partir de nuage.comp : ne pas modifier ici.", '#include "/Engine/Public/Platform.ush"',
        *(f"#define {n} {i}" for i, n in enumerate(NOYAUX)), *(f"RWStructuredBuffer<{'uint' if n == 'vmax' else 'float'}> b_{n};" for n in TAMPONS),
        *(f"{types.get(ty, ty)} {noms[n]};" for ty, n in reglages), fin[:-6] + '#elif NOYAU >= MONTRE\n#include "/Plugin/Nuages/Montre.ush"\n#endif', ""])


def verifie():
    """Le shader d'Unreal, compile et execute ici sans Unreal, trouve-t-il les memes vents que le processeur ?"""
    import subprocess, tempfile
    assert open(SORTIE, encoding="utf-8").read() == traduit(), "Nuage.usf n'est plus a jour : relance traduit.py"
    assert not re.search(r"^(static const|groupshared) [^;(]*,", traduit(), re.M), "Unreal ne garde que le premier nom d'une declaration globale multiple"
    cpp = open(os.path.join(ICI, "Nuages/Source/Nuages/Simu.h"), encoding="utf-8").read(); assert ", ".join(NOYAUX) in cpp, "la liste des noyaux de Simu.h a change"
    from exporte import FLOTTANTS; assert re.search(r"struct FNuageScene\s*\{\s*float ([^;]+);", cpp)[1].lower().replace("\n", " ").replace("\t", "").split(", ") == [k.lower() for k in FLOTTANTS], "les reglages de scene de Simu.h ne sont plus ceux de exporte.py"
    source = traduit().replace('#include "/Engine/Public/Platform.ush"', "")
    for i, n in enumerate(TAMPONS): source = source.replace(f"> b_{n};", f"> b_{n} : register(u{i});")
    source = source.replace('#include "/Plugin/Nuages/Montre.ush"', open(os.path.join(ICI, "Nuages/Shaders/Montre.ush"), encoding="utf-8").read())
    d = tempfile.mkdtemp()
    def glsl(noyau, mer):
        a, b = f"{d}/{noyau}{mer}.comp", f"{d}/{noyau}{mer}.spv"; open(a, "w").write(f"#define NOYAU {noyau}\n#define MER {int(mer)}\n" + source)
        r = subprocess.run(["glslangValidator", "-D", "-V", "-S", "comp", "-e", "Calcule", "--auto-map-bindings", "--auto-map-locations", "-o", b, a], capture_output=True, text=True); assert not r.returncode, noyau + r.stdout
        return subprocess.run(["spirv-cross", b, "--version", "430", "--no-es", "--glsl-emit-ubo-as-plain-uniforms"], capture_output=True, text=True, check=True).stdout
    for n in NOYAUX[NOYAUX.index("MONTRE"):]: glsl(n, False)
    class Programme:                                              # memes noms de reglages que nuage.comp, pour que carte.py s'en serve sans rien savoir
        def __init__(self, p): self.p, self.glo = p, p.glo; self.noms = {k.split(".")[-1]: k for k in p}
        def nom(self, k): return self.noms.get("p_" + ("gros_" + k.lower() if k.isupper() else k))
        def __contains__(self, k): return self.nom(k) is not None
        def __setitem__(self, k, v): self.p[self.nom(k)] = v
        def run(self, *a): self.p.run(*a)
    class Contexte:
        def __init__(self, c): self.c = c
        def __getattr__(self, k): return getattr(self.c, k)
        def compute_shader(self, code): return Programme(self.c.compute_shader(glsl(re.search(r"#define NOYAU (\w+)", code)[1], "#define MER\n" in code)))
    ouvre = carte.contexte; carte.contexte = lambda: Contexte(ouvre()); carte.compare(("tornade", "orage", "cyclone"))


if __name__ == "__main__":
    if "--test" in sys.argv: verifie(); print("Tout est bon.")
    else: open(SORTIE, "w", encoding="utf-8").write(traduit()); print("Ecrit :", os.path.relpath(SORTIE))
