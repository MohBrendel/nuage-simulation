#version 330
// Rendu du nuage par lancer de rayons dans le volume.
uniform sampler3D champ;      // r : extinction (1/m), g : epaisseur vers le soleil, b : diffusion du soleil, a : part du ciel
uniform sampler3D distance_;  // metres jusqu'au nuage le plus proche : permet de sauter le vide
uniform sampler3D bruit;      // rgb : deplacements, a : bourgeons
uniform sampler2D ciel_lut;
uniform vec3 oeil, soleil, c_soleil, c_ciel, c_sol, boite;
uniform mat3 vue;
uniform vec2 ecran, decal;
uniform float focale, cellule, detail, epaissir, g, graine;
out vec4 sortie;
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
  vec4 a = texture(bruit, p/1100.), b = texture(bruit, p/290.+.37), c = fin ? texture(bruit, p/83.+.71) : vec4(.5);
  p += cellule*detail*((a.rgb-.5)*2.8 + (b.rgb-.5)*.95 + (c.rgb-.5)*.22);
  vec4 q = texture(champ, uv(p));
  float ronge = detail*(.55*b.a + .45*c.a);
  q.r *= smoothstep(ronge*.045, ronge*.045 + .02, q.r) * epaissir;
  return q;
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
  return c_soleil*(direct + q.b/(4.*PI)*1.4) + mix(c_sol, c_ciel, q.a);
}

float alea(vec2 p) { return fract(52.9829189*fract(dot(p, vec2(.06711056, .00583715))) + graine*.61803399); }

vec3 fond(vec3 d, out float dist) {
  dist = 1e6;
  if (d.z < -1e-4) {
    dist = -oeil.z/d.z; vec3 p = oeil + d*dist;
    float ombre = all(lessThan(abs(p.xy), boite.xy*.5)) ? exp(-texture(champ, uv(vec3(p.xy, cellule))).g*(1.-g)*epaissir) : 1.;
    float n = texture(bruit, vec3(p.xy/5200., .3)).a*.6 + texture(bruit, vec3(p.xy/900., .6)).a*.4*exp(-dist/2e4);
    vec3 sol = mix(vec3(.035,.055,.022), vec3(.11,.105,.055), n);
    vec3 c = sol*(c_soleil*max(soleil.z,0.)*ombre/PI + c_ciel);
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
  for (int i = 0; i < 700 && t < fin && T > .004; i++) {
    vec3 p = oeil + d*t;
    float vide = texture(distance_, uv(p)).r;
    if (vide > cellule*.5) { t += vide*.9; frais = true; continue; }
    float ds = max(3., t*pixel*.9);
    if (frais) { t += h*ds; p = oeil + d*t; frais = false; }
    vec4 q = nuage(p, t*pixel < 12.);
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
}
