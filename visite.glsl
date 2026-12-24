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
uniform sampler3D humidite;            // humidite relative de l'air
uniform float nuit;                    // 0 le jour, 1 la nuit noire : fait apparaitre les etoiles
uniform float trouble;                 // opacite (1/m) de l'air sec au sol, poussieres comprises
uniform sampler2D relief, relief_soleil; uniform float etendue, haut_relief;
uniform sampler2D ciel_lut;
uniform vec3 oeil, soleil, c_haut, c_soleil, c_ciel, c_sol, boite;
uniform mat3 vue;
uniform vec2 ecran, decal;
uniform float focale, cellule, detail, epaissir, g, g_glace, graine;
uniform vec4 mie;                      // gouttes : pic, lobe large et sa forme, poids du lobe large
uniform float assombri;                 // part de lumiere qui passe sous un ciel couvert (1 : ciel degage)
uniform float tuiles, finesse, irise, halo;   // repetitions du domaine jusqu'a l'horizon ; seuil des bords pour les voiles fins ; irisation
uniform vec3 teinte;                    // couleur propre de la matiere : fumee, acide nitrique...
uniform vec4 lueurs[32], lueurs2[32], anneau; uniform int nb_lueurs; uniform float eclat, age;   // lueurs electriques diffuses
uniform vec2 cristaux;                 // altitudes entre lesquelles les gouttes laissent place aux cristaux
layout(location=0) out vec4 sortie;
layout(location=1) out float profondeur;
bool phase_a;                 // le bruit suit l'air pendant 4 minutes puis repart : deux jeux decales se relaient
const float PI = 3.14159265;

uniform vec4 axe[12]; uniform float pas_axe, plafond, poudre, tourne;    // tourbillon : x, y, circulation/2pi tous les pas_axe metres ; base des nuages ; poussiere levee ; temps

float hg(float c, float g) { return (1.-g*g) / (4.*PI*pow(1.+g*g-2.*g*c, 1.5)); }
// Premier rebond. Gouttes : melange ajuste sur la theorie de Mie. Cristaux : la moitie de la lumiere passe tout droit, le reste s'etale sans halo.
float phase(float c, float glace) {
  float gouttes = mie.w*hg(c, mie.y)*(1. + mie.z*c*c)/(1. + mie.z*(1. + 2.*mie.y*mie.y)/3.);
  return mix((1. - mie.w)*hg(c, mie.x) + gouttes, .5*hg(c, mie.x) + .5*hg(c, 2.*g_glace - 1.), glace);
}
// Sous un ciel couvert, la lumiere qui a traverse tau de nuage. Ailleurs, la formule d'un nuage isole, eclaire aussi par les cotes, suffit.
float voile(float tau) { return tuiles > 1. ? 1./(1. + .75*(1. - g)*tau) : 1.; }
vec3 uv(vec3 p) { return vec3(p.xy/boite.xy + .5, p.z/boite.z); }

vec3 ciel(vec3 d) {
  vec2 s = normalize(soleil.xy + 1e-6), h = normalize(d.xy + 1e-6);
  float az = acos(clamp(dot(s, h), -1., 1.)) / PI;
  return texture(ciel_lut, vec2(az, sqrt(clamp(d.z, 0., 1.)))).rgb;
}

vec3 gris() { return vec3(dot(c_ciel + c_soleil*max(soleil.z, 0.)/PI, vec3(.33)))*assombri; }      // jour diffus sous les nuages
// Couleur de l'air au loin, grise et sombre sous une couche epaisse
vec3 lointain(vec3 d) { vec3 c = ciel(normalize(vec3(d.xy, max(d.z, .015)))); return tuiles > 1. ? mix(gris(), c, assombri) : c; }

// Entonnoir d'une tornade, trop fin pour la grille. Le tourbillon vient de la simulation : sa place, sa force. L'air s'y condense la ou
// la pression a autant baisse qu'a la base des nuages, d'ou ce rayon. Rend la distance a l'axe et ce rayon.
vec2 trompe(vec3 p) {
  float j = clamp(p.z/pas_axe, 0., 10.99); vec3 a = mix(axe[int(j)].xyz, axe[int(j)+1].xyz, fract(j));
  return vec2(length(p.xy - a.xy), min(a.z/sqrt(19.6*max(plafond - p.z, 1.)), 180.));
}
float entonnoir(vec3 p) {
  if (plafond <= 0. || p.z > plafond + 120.) return 0.;
  vec2 e = trompe(p); if (e.x > e.y*1.5 + 40.) return 0.;
  float j = clamp(p.z/pas_axe, 0., 10.99), w = -tourne*1.4 + p.z*.006; vec2 c = p.xy - mix(axe[int(j)].xy, axe[int(j)+1].xy, fract(j)); c = mat2(cos(w), sin(w), -sin(w), cos(w))*c;
  float b = texture(bruit, vec3(c/190., p.z/420.)).a*.7 + texture(bruit, vec3(c/60., p.z/150.)).a*.35, x = e.x/e.y + (b - .45)*.9;
  return .07*smoothstep(1.05, .7, x)*smoothstep(7., 16., e.y)*smoothstep(plafond + 120., plafond, p.z)*epaissir;
}

// Extinction au point p. Le bruit ne fait que deplacer et ronger les bords : la quantite d'eau vient de la simulation.
// saute : la ou le bruit ne mene a aucun nuage, saut dit a quelle distance est le plus proche.
float saut;
vec4 nuage(vec3 p, bool fin, bool saute) {
  vec3 lieu = p; vec4 G = phase_a ? texture(glisse_a, uv(p)) : texture(glisse_b, uv(p));
  vec3 o = (p - G.xyz)*67./cellule;                        // bruit emporte par le vent, a l'echelle de la grille
  float ampleur = detail*G.w;                              // plus fort la ou l'air se dechire
  vec4 a = texture(bruit, o/1100.), b = texture(bruit, o/290.+.37), c = fin ? texture(bruit, o/83.+.71) : vec4(.5);
  p += cellule*ampleur*((a.rgb-.5)*2.8 + (b.rgb-.5)*.95 + (c.rgb-.5)*.22);
  saut = 0.; if (saute) { saut = texture(distance_, uv(p)).r - cellule; if (saut > 0.) return vec4(entonnoir(lieu), plafond > 0. ? texture(champ, uv(lieu)).gba : vec3(0)); }
  vec4 q = texture(champ, uv(p));
  float glace = smoothstep(6000., 8500., p.z);              // les cristaux donnent un voile lisse, pas des bourgeons
  float ronge = ampleur*(.55*b.a + .45*c.a)*(1. - .85*glace)*finesse;
  q.r *= smoothstep(ronge*.045, ronge*.045 + mix(.02, .004, glace)*finesse, q.r) * epaissir; q.r = max(q.r, entonnoir(lieu));
  return q;
}

// Eclairement direct par l'eclair, sur une surface de normale n (ou dans toutes les directions si n = 0)
vec3 flash(vec3 p, vec3 n) {
  float e = 0.; if (c_eclair.b <= 0.) return vec3(0);
  for (int i = 0; i < 8; i++) { vec3 v = points[i].xyz - p; float r2 = dot(v,v) + 900.;
    e += points[i].w/(4.*PI*r2)*(dot(n,n) > 0. ? max(dot(n,v)/sqrt(r2), 0.) : 1.); }
  return c_eclair*e;
}

// net : false la ou l'ombre fine ne se voit plus, derriere du nuage deja epais ou au loin. La grille seule y suffit, sans bruit.
vec3 eclaire(vec3 p, vec4 q, float cosinus, bool net) {
  float t = 0., s = 0., pas = 7.;                         // ombre fine : bosses et creux proches
  if (net) for (int i = 0; i < 3 && t < 8.; i++) { t += nuage(p + soleil*(s + pas*.5), false, false).r*pas; s += pas; pas *= 2.7; }
  else { s = 77.; t = q.r*8. + texture(champ, uv(p + soleil*44.)).r*epaissir*45.; }
  vec3 loin = p + soleil*s; float reste = 0., glace = clamp((p.z - cristaux.x)/(cristaux.y - cristaux.x), 0., 1.), k = mix(1., (1. - g_glace)/(1. - g), glace);
  if (all(lessThan(abs(loin.xy), boite.xy*.5*tuiles)) && loin.z < boite.z) reste = texture(champ, uv(loin)).g*epaissir;     // en gouttes equivalentes
  float couvert = voile(reste), a22 = degrees(acos(clamp(cosinus, -1., 1.))) - 22.;     // halo : bord interieur net, dehors flou
  float direct = (phase(cosinus, glace) + halo*(a22 < 0. ? exp(-a22*a22*3.) : exp(-a22*.55)))*exp(-t - reste/k), a = .35, b = .6, gg = g*.55; t = t*k + reste;
  for (int i = 0; i < 3; i++) {                           // rebonds suivants : de moins en moins diriges, de plus en plus profonds
    direct += b*(.8*hg(cosinus, gg) + .2*hg(cosinus, -.25*gg))*exp(-t*a);
    a *= .35; b *= .6; gg *= .55;
  }
  vec3 couleur = teinte; if (irise > 0.) couleur *= .35 + 1.3*(.5 + .5*cos(6.28*(irise*(acos(clamp(cosinus, -1., 1.))*5. + q.r*900.) + vec3(0., .33, .67))));
  return couleur*(c_haut*(direct + q.b/(4.*PI)*1.4) + mix(c_sol*couvert, c_ciel, q.a) + c_eclair*texture(lueur, uv(p)).r/(4.*PI)*1.4);
}

float alea(vec2 p) { return fract(52.9829189*fract(dot(p, vec2(.06711056, .00583715))) + graine*.61803399); }

// --- Paysage. relief : r altitude (m), g creux (0) ou bosse (1), b sommet voisin. relief_soleil : 0 dans l'ombre d'une montagne ---
vec2 carte(vec2 p) { return p/etendue + .5; }
float altitude(vec2 p) { return max(texture(relief, carte(p)).r, 0.); }

// Avance le long du rayon jusqu'au sol : grands bonds au-dessus des sommets voisins, pas proportionnels a la hauteur
// au-dessus du terrain sinon, puis dichotomie.
float sol(vec3 o, vec3 d) {
  if (d.z >= 0. && o.z > haut_relief) return 1e6;
  float t = 0., avant = 0.;
  if (o.z > haut_relief) t = (o.z - haut_relief)/-d.z;
  for (int i = 0; i < 160; i++) {
    vec3 p = o + d*t; vec3 R = texture(relief, carte(p.xy)).rgb; float h = p.z - max(R.r, 0.);
    if (h < .4 + t*2e-4) {
      for (int k = 0; k < 6; k++) { float m = .5*(avant + t); p = o + d*m; if (p.z < altitude(p.xy)) t = m; else avant = m; }
      return t;
    }
    if (p.z > haut_relief && d.z >= 0. || t > 9e4) break;
    avant = t; t += p.z > max(R.b, 0.) + 1. ? max(min(etendue*.008, d.z < 0. ? max(p.z - max(R.b, 0.), 1.)/-d.z + 1. : 1e6), h*.55) : max(h*.55, 4. + t*2e-3);
  }
  return d.z < -1e-3 ? min(t, -o.z/d.z) : 1e6;
}

// Part du soleil qui atteint p, durete k. Hors du domaine, on remonte vers le soleil jusqu'a y entrer.
float ombre_nuage(vec3 p, float k) {
  vec3 demi = vec3(boite.xy*.5*tuiles, boite.z*.5) - cellule*.6, m = p - vec3(0,0,boite.z*.5), a = (-demi*sign(soleil) - m)/soleil, b = (demi*sign(soleil) - m)/soleil;
  float t = max(max(a.x, a.y), max(a.z, 0.)); if (t > min(min(b.x, b.y), b.z)) return 1.;
  return exp(-texture(champ, uv(p + soleil*t)).g*k*epaissir);
}

vec3 etoiles(vec3 d) {                                    // une etoile au hasard dans quelques cases de la voute
  if (nuit <= 0. || d.z < 0.) return vec3(0);
  vec3 p = d*190., c = floor(p), h = fract(sin(vec3(dot(c,vec3(127.1,311.7,74.7)), dot(c,vec3(269.5,183.3,246.1)), dot(c,vec3(113.5,271.9,124.6))))*43758.5453);
  float e = length(p - c - .25 - .5*h); return mix(vec3(1.,.82,.65), vec3(.7,.82,1.), h.x)*step(.965, h.y)*pow(h.z, 6.)*smoothstep(.16, .0, e)*2.2*nuit*smoothstep(0., .25, d.z);
}

vec3 ciel_soleil(vec3 d) {
  float c = dot(d, soleil);
  return ciel(d) + etoiles(d) + c_soleil*(smoothstep(.99998, .999985, c)*60. + .012*pow(max(c,0.), 900.));
}

// Nuages vus dans l'eau : peu de pas, sans detail fin, les vagues brouillent l'image de toute facon
vec3 reflet(vec3 o, vec3 d) {
  vec3 fond = ciel(d) + c_soleil*3.*pow(max(dot(d, soleil), 0.), 350.); float m = sol(o + vec3(0,0,1.), d);
  if (m < 8e4) { vec2 q = o.xy + d.xy*m;                                                 // la montagne se reflete aussi
    fond = mix(ciel(normalize(vec3(d.xy, .015))), vec3(.05,.06,.035)*(c_ciel + c_soleil*.25*max(soleil.z, .1)*texture(relief_soleil, carte(q)).r/PI), exp(-m*vec3(1.6,2.2,3.6)*1e-5)); }
  vec3 a = (vec3(-boite.xy*.5*tuiles, 0) - o)/d, b = (vec3(boite.xy*.5*tuiles, boite.z) - o)/d, mn = min(a,b), mx = max(a,b);
  float t = max(max(mn.x, mn.y), 0.), pas = (min(min(min(mx.x, mx.y), mx.z), m) - t)/40.; if (pas <= 0.) return fond;
  float T = 1.; vec3 L = vec3(0); t += pas*alea(gl_FragCoord.xy);
  for (int i = 0; i < 40 && T > .03; i++, t += pas) {
    vec3 p = o + d*t; vec4 q = texture(champ, uv(p)); float s = q.r*epaissir + texture(pluie, uv(p)).r; if (s < 1e-5) continue;
    float op = 1. - exp(-s*pas);
    L += T*op*(c_soleil*(.35*exp(-q.g*(1.-g)) + q.b*1.4)/(4.*PI) + mix(c_sol, c_ciel, q.a) + c_eclair*texture(lueur, uv(p)).r/(4.*PI)*1.4); T *= 1. - op;
  }
  return L + T*fond;
}

vec3 paysage(vec3 p, vec3 d, float dist) {
  float e = max(etendue/2048., dist*.0012);                                              // la pente se lisse avec la distance
  float z = altitude(p.xy), x = altitude(p.xy + vec2(e,0)) - altitude(p.xy - vec2(e,0)), y = altitude(p.xy + vec2(0,e)) - altitude(p.xy - vec2(0,e));
  vec3 n = normalize(vec3(-x, -y, 2.*e)), infos = texture(relief, carte(p.xy)).rgb; infos.b = texture(relief_soleil, carte(p.xy)).r;
  float nuages = ombre_nuage(p + vec3(0,0,cellule), 1.-g), traverse = tuiles > 1. ? max(1./(1. - .75*log(max(nuages, 1e-9))) - nuages, 0.) : 0., direct = infos.b*nuages, net = exp(-dist/5e3);
  vec3 lum; vec4 grand = texture(bruit, vec3(p.xy/2300., .2)), moyen = texture(bruit, vec3(p.xy/310., .5)), fin = texture(bruit, vec3(p.xy/47., .8));
  if (infos.r < 0.) {                                                                    // eau
    vec2 v = ((fin.rg - .5)*.05*net + (moyen.rg - .5)*.03)*(1. - .7*smoothstep(2e3, 2e4, dist));
    n = normalize(vec3(v, 1.)); vec3 m = reflect(d, n); m.z = max(m.z, .01); m = normalize(m);
    float f = .02 + .98*pow(1. - max(dot(-d, n), 0.), 5.); f = min(f, .75);
    lum = f*reflet(p, m) + (1.-f)*vec3(.012,.028,.032)*(c_soleil*max(soleil.z, 0.)*direct/PI + c_ciel)*2.;
    lum = mix(vec3(.11,.10,.07)*(c_soleil*max(soleil.z,0.)*direct/PI + c_ciel), lum, smoothstep(0., 4., -infos.r));   // rive
  } else {
    float raide = 1. - n.z, bois = smoothstep(.40, .62, grand.a*.3 + moyen.a*.25 + texture(bruit, vec3(p.xy/120., .1)).a*.18 + .31 - z*.00012)*(1. - smoothstep(.16, .26, raide));
    float roche = smoothstep(.13, .24, raide + (moyen.a - .4)*.08 + z*.00003);
    vec3 pre = mix(vec3(.040,.062,.020), vec3(.088,.090,.038), grand.b*.7 + moyen.a*.3), foret = vec3(.018,.034,.013)*(.6 + 1.*mix(.5, fin.a, net));
    vec3 pierre = mix(vec3(.105,.098,.088), vec3(.19,.18,.165), moyen.g)*(.75 + .5*mix(.5, fin.g, net));
    vec3 matiere = mix(mix(pre*(.85 + .3*mix(.5, fin.b, net)), foret, bois), pierre, roche);
    vec3 b = (fin.rgb - .5)*net*mix(.35, .9, max(bois, roche)); n = normalize(n + vec3(b.xy, 0));
    float cs = max(dot(n, soleil), 0.);
    lum = matiere*(c_soleil*(cs*direct + max(soleil.z, 0.)*traverse)/PI + c_ciel*(.35 + .65*infos.g)*mix(.45, 1., nuages)*(.6 + .4*n.z) + flash(p + n*3., n)/PI);
  }
  vec3 brume = exp(-dist*vec3(1.6,2.2,3.6)*1e-5*exp(-max(oeil.z, z)/6e3));
  return mix(lointain(d*vec3(1,1,0)), lum, brume);
}

vec3 fond(vec3 d, float dist) {
  return dist < 9.9e5 ? paysage(oeil + d*dist, d, dist) : assombri < 1. ? mix(lointain(d), ciel_soleil(d), smoothstep(.02, .15, d.z)) : ciel_soleil(d);
}

// Brume entre l'oeil et ce qu'il voit. Elle epaissit avec l'humidite, et chaque point est au soleil ou a l'ombre des
// nuages et des montagnes : ce sont les rayons. Rend la lumiere ajoutee et la part transmise, jusqu'a t1 et jusqu'a t2.
void brume(vec3 d, float t1, float t2, out vec4 a1, out vec4 a2) {
  float fin = min(t2, 6e4); if (d.z > 0.) fin = min(fin, max(6000. - oeil.z, 0.)/max(d.z, 1e-4));
  float c = dot(d, soleil), ph = .65*hg(c, .72) + .35*hg(c, .1), T = 1., h = alea(gl_FragCoord.xy + 57.), avant = 0.;
  vec3 L = vec3(0), amb = mix(gris(), mix(c_sol, c_ciel, .6), assombri); a1 = vec4(0,0,0,1); bool pris = false;
  for (int i = 0; i < 24; i++) {
    float x = (float(i) + 1.)/24., t = fin*x*x, m = mix(avant, t, h); vec3 p = oeil + d*m;
    if (!pris && t > t1) { a1 = vec4(L, T); pris = true; }
    float s = trouble*exp(-max(p.z, 0.)/1300.)/sqrt(1.03 - min(texture(humidite, uv(p)).r, 1.));
    vec4 r = texture(relief, carte(p.xy)); float ombre = ombre_nuage(p, .3);
    ombre *= mix(texture(relief_soleil, carte(p.xy)).r, 1., clamp((p.z - r.r)/500., 0., 1.));
    float op = 1. - exp(-s*(t - avant));
    L += T*op*(c_soleil*ph*ombre + amb*mix(.55, 1., ombre) + flash(p, vec3(0))/(4.*PI)); T *= 1. - op; avant = t;
  }
  a2 = vec4(L, T); if (!pris) a1 = a2;
}

// Lueurs diffuses : ellipsoides gaussiens, dont la somme le long du rayon est exacte ; et l'anneau des elfes, qui s'elargit.
vec3 electricite(vec3 o, vec3 d, float dist) {
  vec3 L = vec3(0); if (eclat <= 0.) return L;
  for (int i = 0; i < nb_lueurs; i++) {
    vec3 r = vec3(lueurs[i].w, lueurs[i].w, lueurs2[i].w), v = (o - lueurs[i].xyz)/r, w = d/r; float a = dot(w, w), b = dot(v, w), t = -b/a;
    if (t > 0. && t < dist) L += lueurs2[i].rgb*exp(b*b/a - dot(v, v))*sqrt(PI/a)/r.x;
  }
  if (anneau.w > 0. && d.z > .01) { float t = (anneau.z - o.z)/d.z, x = (length(o.xy + d.xy*t - anneau.xy) - anneau.w*min(age*4., 1.))/(anneau.w*.11);
    if (t < dist) L += vec3(.0085, .0016, .0020)*exp(-x*x)/max(d.z, .12); }
  return L*eclat*30.;
}

void main() {
  vec2 e = (gl_FragCoord.xy + decal - .5*ecran)/ecran.y;
  vec3 d = normalize(vue*vec3(e.x, e.y, focale));
  float dist = sol(oeil, d);
  vec3 demi = vec3(boite.xy*.5*tuiles, boite.z*.5), c0 = vec3(0,0,demi.z);
  vec3 a = (c0-demi-oeil)/d, b = (c0+demi-oeil)/d, mn = min(a,b), mx = max(a,b);
  float t = max(max(mn.x,mn.y), max(mn.z,0.)), fin = min(min(mx.x,mx.y), min(mx.z,dist));
  float T = 1., cosinus = dot(d, soleil), tm = 0., pm = 0.; vec3 L = vec3(0);
  float h = alea(gl_FragCoord.xy), pixel = 1./(ecran.y*focale);
  bool frais = true;
  phase_a = alea(gl_FragCoord.yx*1.37 + 11.) < poids_a;
  for (int i = 0; i < 700 && t < fin && T > .01; i++) {
    vec3 p = oeil + d*t;
    float vide = texture(distance_, uv(p)).r - 2.8*cellule;
    if (plafond > 0. && p.z < plafond + 300.) { vec2 e = trompe(p); vide = min(vide, max(min(e.x - e.y*1.5, max(e.x - 420., p.z - 260.)), p.z - plafond - 120.)*.6 + cellule*.3); }
    if (vide > cellule*.5) { t += vide*.9; frais = true; continue; }
    float ds = max(3., t*pixel*.9);
    if (frais) { t += h*ds; p = oeil + d*t; frais = false; }
    vec4 q = nuage(p, t*pixel < 12. && T > .15, true);
    if (poudre > 0. && p.z < 260.) {                       // poussiere arrachee au sol autour du pied
      vec2 e = trompe(vec3(p.xy, 0.)); float P = .02*poudre*exp(-p.z/55. - pow(e.x/(e.y*2. + 90.), 2.))*(.3 + 1.4*texture(bruit, vec3(p.xy/160. + tourne*.05, p.z/120.)).a);
      if (P > 2e-5) { float dr = min(ds, 12.), op = 1. - exp(-P*dr); L += T*op*vec3(.20,.155,.105)*(gris() + c_soleil*.08*exp(-texture(champ, uv(p)).g*(1.-g))); T *= 1. - op; if (q.r <= 1e-4) { t += dr; continue; } }
    }
    float R = texture(pluie, uv(p)).r;
    if (R > 1e-6) {                                       // rideau de pluie : gris, traverse par la lumiere
      R *= .35 + texture(bruit, vec3(p.xy/700., p.z/6000.)).a*.7 + texture(bruit, vec3(p.xy/190., p.z/3500.)).a*.5;
      float dr = q.r > 1e-4 ? min(ds, .6/q.r) : max(ds, 45.), op = 1. - exp(-R*dr);
      vec4 l = texture(champ, uv(p));
      vec3 J = c_soleil*(exp(-l.g*(1.-g)*2.)*hg(cosinus, .5)*.5 + l.b/(4.*PI)) + mix(gris(), mix(c_sol, c_ciel, max(l.a, .85)), assombri)      // un voile mince recoit aussi le ciel de cote
             + flash(p, vec3(0))/(4.*PI) + c_eclair*texture(lueur, uv(p)).r/(4.*PI);
      L += T*op*J; T *= 1. - op;
      if (q.r <= 1e-4) { t += dr; continue; }
    }
    if (q.r > 1e-4) {
      ds = max(ds*.5, min(ds*3., .6/q.r));                // pas court ou le nuage est dense
      float op = 1. - exp(-q.r*ds);
      vec3 J = eclaire(p, q, cosinus, T > .3 && t*pixel < 25.); if (plafond > 0. && entonnoir(p) >= q.r) J = mix(.75, .42, smoothstep(.4, 1., p.z/plafond))*vec3(1., .99, .96)*dot(J, vec3(.33));      // sous l'orage, pas de ciel bleu pour eclairer l'entonnoir
      L += T*op*J;
      tm += T*op*t; pm += T*op; T *= 1. - op;
    } else ds = max(ds*2.5, max(min(cellule*.13, t*.006), saut*.4));
    t += ds;
  }
  if (pm > 0.) {                                          // voile bleute de l'air devant les nuages lointains
    float haut = max(abs(tm/pm*d.z), 1.), air = tm/pm*8000./haut*(1. - exp(-haut/8000.));      // l'air se rarefie : loin mais haut, il voile peu
    vec3 brume = exp(-air*vec3(.7,1.2,2.4)*1e-5);
    L = L*brume + (1.-brume)*(1.-T)*lointain(vec3(d.xy, max(d.z,.03)));
  }
  T = max(T - .01, 0.)/.99;                               // le rayon s'arrete a 1 % : au-dela, le nuage est opaque
  L /= T > 0. ? 1. : .99;
  vec3 loin = T > 0. ? fond(d, dist) + electricite(oeil, d, dist) : vec3(0);        // le paysage cache ne se calcule pas
  vec4 b1, b2; brume(d, pm > 0. ? tm/pm : dist, dist, b1, b2);
  L = L*b1.a + b1.rgb*(1. - T);
  sortie = vec4(L + T*(loin*b2.a + b2.rgb), 1.);
  profondeur = pm > .15 ? tm/pm : min(dist, 1e5);
}
