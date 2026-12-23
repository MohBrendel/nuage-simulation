#version 330
// Rendu du nuage par lancer de rayons dans le volume.
uniform sampler3D champ;      // r : extinction (1/m), g : epaisseur vers le soleil, b : diffusion du soleil, a : part du ciel
uniform sampler3D distance_;  // metres jusqu'au nuage le plus proche : permet de sauter le vide
uniform sampler3D bruit;      // rgb : deplacements, a : bourgeons
uniform sampler3D pluie;      // extinction de la pluie (1/m)
uniform sampler3D lueur;      // lumiere de l'eclair diffusee dans le nuage
uniform vec4 points[8];       // eclair a l'air libre : position, puissance
uniform vec3 c_eclair;
uniform sampler3D glisse_a, glisse_b;  // xyz : chemin parcouru par l'air (m), w : turbulence
uniform float poids_a;
uniform sampler2D ciel_lut;
uniform vec3 oeil, soleil, c_soleil, c_ciel, c_sol, boite;
uniform mat3 vue;
uniform vec2 ecran, decal;
uniform float focale, cellule, detail, epaissir, g, graine;
layout(location=0) out vec4 sortie;
layout(location=1) out float profondeur;
bool phase_a;                 // le bruit suit l'air pendant 4 minutes puis repart : deux jeux decales se relaient
const float PI = 3.14159265;

float hg(float c, float g) { return (1.-g*g) / (4.*PI*pow(1.+g*g-2.*g*c, 1.5)); }
vec3 uv(vec3 p) { return vec3(p.xy/boite.xy + .5, p.z/boite.z); }

vec3 ciel(vec3 d) {
  vec2 s = normalize(soleil.xy + 1e-6), h = normalize(d.xy + 1e-6);
  float az = acos(clamp(dot(s, h), -1., 1.)) / PI;
  return texture(ciel_lut, vec2(az, sqrt(clamp(d.z, 0., 1.)))).rgb;
}

// Extinction au point p. Le bruit ne fait que deplacer et ronger les bords : la quantite d'eau vient de la simulation.
vec4 nuage(vec3 p, bool fin) {
  vec4 G = phase_a ? texture(glisse_a, uv(p)) : texture(glisse_b, uv(p));
  vec3 o = (p - G.xyz)*67./cellule;                        // bruit emporte par le vent, a l'echelle de la grille
  float ampleur = detail*G.w;                              // plus fort la ou l'air se dechire
  vec4 a = texture(bruit, o/1100.), b = texture(bruit, o/290.+.37), c = fin ? texture(bruit, o/83.+.71) : vec4(.5);
  p += cellule*ampleur*((a.rgb-.5)*2.8 + (b.rgb-.5)*.95 + (c.rgb-.5)*.22);
  vec4 q = texture(champ, uv(p));
  float glace = smoothstep(6000., 8500., p.z);              // les cristaux donnent un voile lisse, pas des bourgeons
  float ronge = ampleur*(.55*b.a + .45*c.a)*(1. - .85*glace);
  q.r *= smoothstep(ronge*.045, ronge*.045 + mix(.02, .004, glace), q.r) * epaissir;
  return q;
}

// Eclairement direct par l'eclair, sur une surface de normale n (ou dans toutes les directions si n = 0)
vec3 flash(vec3 p, vec3 n) {
  float e = 0.; if (c_eclair.b <= 0.) return vec3(0);
  for (int i = 0; i < 8; i++) { vec3 v = points[i].xyz - p; float r2 = dot(v,v) + 900.;
    e += points[i].w/(4.*PI*r2)*(dot(n,n) > 0. ? max(dot(n,v)/sqrt(r2), 0.) : 1.); }
  return c_eclair*e;
}

vec3 eclaire(vec3 p, vec4 q, float cosinus) {
  float t = 0., s = 0., pas = 5.;                         // ombre fine : bosses et creux proches
  for (int i = 0; i < 5 && t < 90.; i++) { t += nuage(p + soleil*(s + pas*.5), false).r*pas; s += pas; pas *= 1.9; }
  vec3 loin = p + soleil*s;
  if (all(lessThan(abs(loin.xy), boite.xy*.5)) && loin.z < boite.z) t += texture(champ, uv(loin)).g*epaissir;
  float direct = 0., a = 1., b = 1., gg = g;              // rebonds successifs : de moins en moins diriges, de plus en plus profonds
  for (int i = 0; i < 4; i++) {
    direct += b*(.8*hg(cosinus, gg) + .2*hg(cosinus, -.25*gg))*exp(-t*a);
    a *= .35; b *= .6; gg *= .55;
  }
  return c_soleil*(direct + q.b/(4.*PI)*1.4) + mix(c_sol, c_ciel, q.a) + c_eclair*texture(lueur, uv(p)).r/(4.*PI)*1.4;
}

float alea(vec2 p) { return fract(52.9829189*fract(dot(p, vec2(.06711056, .00583715))) + graine*.61803399); }

vec3 fond(vec3 d, out float dist) {
  dist = 1e6;
  if (d.z < -1e-4) {
    dist = -oeil.z/d.z; vec3 p = oeil + d*dist;
    vec2 au_bord = smoothstep(vec2(.5), vec2(.42), abs(p.xy)/boite.xy);
    float ombre = mix(1., exp(-texture(champ, uv(vec3(p.xy, cellule))).g*(1.-g)*epaissir), au_bord.x*au_bord.y);
    float n = texture(bruit, vec3(p.xy/5200., .3)).a*.6 + texture(bruit, vec3(p.xy/900., .6)).a*.4*exp(-dist/2e4);
    vec3 sol = mix(vec3(.035,.055,.022), vec3(.11,.105,.055), n);
    vec3 c = sol*(c_soleil*max(soleil.z,0.)*ombre/PI + c_ciel*mix(.45, 1., ombre) + flash(p, vec3(0,0,1))/PI);
    vec3 brume = exp(-dist*vec3(1.6,2.2,3.6)*1e-5);
    return mix(ciel(normalize(vec3(d.xy, .015))), c, brume);
  }
  float c = dot(d, soleil);
  return ciel(d) + c_soleil*(smoothstep(.99998, .999985, c)*60. + .012*pow(max(c,0.), 900.));
}

void main() {
  vec2 e = (gl_FragCoord.xy + decal - .5*ecran)/ecran.y;
  vec3 d = normalize(vue*vec3(e.x, e.y, focale));
  float dist; vec3 loin = fond(d, dist);
  vec3 demi = vec3(boite.xy*.5, boite.z*.5), c0 = vec3(0,0,demi.z);
  vec3 a = (c0-demi-oeil)/d, b = (c0+demi-oeil)/d, mn = min(a,b), mx = max(a,b);
  float t = max(max(mn.x,mn.y), max(mn.z,0.)), fin = min(min(mx.x,mx.y), min(mx.z,dist));
  float T = 1., cosinus = dot(d, soleil), tm = 0., pm = 0.; vec3 L = vec3(0);
  float h = alea(gl_FragCoord.xy), pixel = 1./(ecran.y*focale);
  bool frais = true;
  phase_a = alea(gl_FragCoord.yx*1.37 + 11.) < poids_a;
  for (int i = 0; i < 700 && t < fin && T > .004; i++) {
    vec3 p = oeil + d*t;
    float vide = texture(distance_, uv(p)).r;
    if (vide > cellule*.5) { t += vide*.9; frais = true; continue; }
    float ds = max(3., t*pixel*.9);
    if (frais) { t += h*ds; p = oeil + d*t; frais = false; }
    vec4 q = nuage(p, t*pixel < 12.);
    float filets = texture(bruit, vec3(p.xy/700., p.z/6000.)).a*.7 + texture(bruit, vec3(p.xy/190., p.z/3500.)).a*.5;
    float R = texture(pluie, uv(p)).r*(.35 + filets);
    if (R > 1e-6) {                                       // rideau de pluie : gris, traverse par la lumiere
      float dr = q.r > 1e-4 ? min(ds, .6/q.r) : max(ds, 45.), op = 1. - exp(-R*dr);
      vec4 l = texture(champ, uv(p));
      vec3 J = c_soleil*(exp(-l.g*(1.-g)*2.)*hg(cosinus, .5)*.5 + l.b/(4.*PI)) + mix(c_sol, c_ciel, l.a)*.8
             + flash(p, vec3(0))/(4.*PI) + c_eclair*texture(lueur, uv(p)).r/(4.*PI);
      L += T*op*J; T *= 1. - op;
      if (q.r <= 1e-4) { t += dr; continue; }
    }
    if (q.r > 1e-4) {
      ds = max(ds*.5, min(ds*3., .6/q.r));                // pas court ou le nuage est dense
      float op = 1. - exp(-q.r*ds);
      L += T*op*eclaire(p, q, cosinus);
      tm += T*op*t; pm += T*op; T *= 1. - op;
    } else ds *= 2.5;
    t += ds;
  }
  if (pm > 0.) {                                          // voile bleute de l'air devant les nuages lointains
    vec3 brume = exp(-tm/pm*vec3(.7,1.2,2.4)*1e-5);
    L = L*brume + (1.-brume)*(1.-T)*ciel(normalize(vec3(d.xy, max(d.z,.03))));
  }
  sortie = vec4(L + T*loin, 1.);
  profondeur = pm > .15 ? tm/pm : min(dist, 1e5);
}
