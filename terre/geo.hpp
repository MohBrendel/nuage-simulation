// ÉTAPE 2 : du journal de la planète au relief. 32 km à 64 m -> 16 km à 16 m -> 8 km à 4 m -> 8 km à 2 m.
// La structure (chevauchements et plis) est remontée dans le temps pour savoir quelle couche se trouve en (x,y,z).
#pragma once
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <vector>
#include <string>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <array>
using namespace std;typedef float F;typedef vector<F> VF;
static F cl(F x,F a,F b){return x<a?a:x>b?b:x;}static F sm(F a,F b,F x){x=cl((x-a)/(b-a),0,1);return x*x*(3-2*x);}static F mix(F a,F b,F t){return a+(b-a)*t;}
static inline F hs(int x,int y,int s){uint32_t h=x*374761393u^y*668265263u^s*1274126177u;h=(h^h>>13)*1274126177u;return(h^h>>16)*2.3283064e-10f;}
static F vn(F x,F y,int s){int a=floorf(x),b=floorf(y);F u=x-a,v=y-b;u=u*u*u*(u*(u*6-15)+10);v=v*v*v*(v*(v*6-15)+10);return(hs(a,b,s)*(1-u)+hs(a+1,b,s)*u)*(1-v)+(hs(a,b+1,s)*(1-u)+hs(a+1,b+1,s)*u)*v;}
static F fb(F x,F y,int s,int o){F t=0,a=.5f,q=0;for(int k=0;k<o;k++){t+=a*(vn(x,y,s+k*17)*2-1);q+=a;F X=1.6f*x+1.2f*y;y=-1.2f*x+1.6f*y+3.1f;x=X+1.7f;a*=.5f;}return t/q;}
static int SD=5;
// --- Pile de couches : force de 0 (marne) à 1 (calcaire massif), tous les 25 cm de profondeur
const F DZ=.25;static VF force_;static vector<uint8_t> unite;enum{GRES_,ANDE,CALC_,MARN,SOCL,RHYO,GRAN,TUFV,DOLO,CONG,SCHI,GNEI,QUAR,MARB,BASA,MICR,GRAB,CORN,GMAR,GDOL,CBLA,DLIT,VERT,LAVE,SCOR,CEND,NRO};static F HT;
// Table unique des roches. Banc et interbanc : épaisseur (m) et force. Puis la façon de s'éroder, de 0 à 1 :
// arr arêtes arrondies, taf tafoni, lap rigoles de dissolution, feu débit en feuillets. bloc : taille des blocs ; am : rugosité ; lit : litage visible (m)
struct Roche{const char*nom;F e0,e1,f0,f1,i0,i1,fi;int iu;bool dure;F bloc,am,arr,taf,lap,feu,lit,c[3];};
static const Roche RO[NRO]={
 {"Grès",       4, 22,.55f,.80f, 2, 8,.30f,-1,1, .8f,.9f,.35f,.7f,0,.15f,1.2f,{.40f,.27f,.17f}},
 {"Andésite",  10, 40,.70f,.90f, 0, 0,0,   -1,1, .8f,1.f,.10f,0,0,0,2.6f,{.20f,.165f,.15f}},
 {"Calcaire",  35,150,.86f,1.f,  4,26,.34f,-1,1,1.f,.8f,.08f,0,1,0,2.6f,{.40f,.38f,.335f}},
 {"Marne",      8, 34,.08f,.20f, 1, 7,.62f,-1,0, .5f,.5f,.3f,0,0,.6f,.6f,{.20f,.185f,.16f}},
 {"Socle",     30, 90,.80f,.92f, 0, 0,0,   -1,1,1.f,1.f,.3f,0,0,.2f,2.6f,{.33f,.315f,.29f}},
 {"Rhyolite",  55,170,.84f,.98f, 3,16,.42f,TUFV,1,1.05f,1.25f,.22f,.8f,0,0,0,{.205f,.150f,.122f}},
 {"Granite",   60,200,.86f,.97f, 0, 0,0,   -1,1,1.5f,.8f,.9f,1,0,0,0,{.37f,.34f,.31f}},
 {"Tuf",       12, 60,.50f,.66f, 2, 8,.38f,-1,1, .9f,.8f,.45f,.6f,0,.1f,1.7f,{.25f,.165f,.14f}},
 {"Dolomie",   20, 90,.80f,.95f, 2,10,.45f,-1,1, .8f,1.3f,.05f,.1f,.35f,0,1.8f,{.42f,.355f,.265f}},
 {"Conglomérat",10,40,.50f,.75f, 3, 9,.30f,-1,1,1.2f,.8f,.6f,.5f,0,0,2.f,{.34f,.25f,.19f}},
 {"Schiste",    6, 30,.36f,.52f, 1, 5,.28f,-1,1, .5f,.7f,.10f,0,0,1,.45f,{.145f,.147f,.155f}},
 {"Gneiss",    30, 90,.75f,.92f, 2, 8,.50f,-1,1,1.f,.9f,.35f,.2f,0,.45f,.5f,{.31f,.30f,.285f}},
 {"Quartzite",  8, 45,.92f,1.f,  1, 4,.50f,-1,1, .65f,1.1f,0,0,0,.1f,1.5f,{.47f,.43f,.375f}},
 {"Marbre",    30,110,.72f,.86f, 0, 0,0,   -1,1,1.2f,.7f,.55f,0,.9f,0,1.1f,{.54f,.53f,.50f}},
 {"Basalte",    9, 10,.46f,.47f, 0, 0,0,   -1,1, .45f,.7f,.15f,0,0,0,0,{.105f,.10f,.098f}},
 {"Microgranite",9,10,.98f,.99f, 0, 0,0,   -1,1, .7f,.8f,.2f,0,0,0,0,{.42f,.30f,.235f}},
 // couleurs mesurées sur les photos du Balaïtous, corrigées de la lumière du soleil
 {"Granite alpin",60,200,.88f,.98f,0,0,0,  -1,1,1.25f,1.35f,.10f,0,0,0,0,{.30f,.285f,.25f}},
 {"Cornéenne",  7, 34,.50f,.74f, 1, 6,.34f,-1,1, .6f,1.f,.05f,0,0,.7f,.9f,{.215f,.128f,.083f}},
 // Ordessa et Mont-Perdu, d'après les coupes publiées : grès calcaire jaune, grès dolomitique noirâtre, calcaire blanc, dolomie en bancs minces
 {"Grès de Marboré",12,44,.74f,.93f,1, 5,.36f,-1,1,1.f,.42f,.18f,.25f,0,.05f,1.9f,{.430f,.325f,.205f}},
 {"Grès dolomitique",18,50,.84f,.96f,1,3,.50f,-1,1,.9f,.6f,.12f,.1f,.1f,0,1.6f,{.185f,.170f,.150f}},
 {"Calcaire blanc",35,110,.88f,1.f,1,4,.48f,-1,1,1.1f,.8f,.12f,0,1,0,2.8f,{.47f,.475f,.46f}},
 {"Dolomie litée",2, 5,.50f,.62f, 1, 3,.30f,-1,1,.6f,.7f,.10f,0,.3f,.1f,.7f,{.36f,.345f,.31f}},
 {"Roche verte",14,70,.72f,.90f,1,5,.46f,-1,1,.8f,1.1f,.12f,0,0,.35f,.9f,{.128f,.138f,.124f}},
 {"Lave récente",5,24,.80f,.95f,1,3,.40f,SCOR,1,.9f,1.2f,.05f,0,0,0,0,{.046f,.043f,.043f}},
 {"Scories",4,14,.24f,.36f,0,0,0,-1,1,.4f,.6f,.3f,0,0,0,1.2f,{.150f,.074f,.055f}},
 {"Cendre",2,8,.16f,.24f,0,0,0,-1,1,.3f,.5f,.3f,0,0,0,.8f,{.140f,.122f,.106f}}};
static void pile(const vector<pair<int,F>>&J){for(auto&j:J){const Roche&R=RO[j.first];int n=j.second/DZ,i=0,m=0;while(i<n){m++;F r=hs(m,j.first,SD+force_.size()%97),q=hs(m,j.first,SD+7);bool in=R.i1>0&&m%2==0;F ep=in?mix(R.i0,R.i1,q*q):mix(R.e0,R.e1,r),f=in?R.fi:mix(R.f0,R.f1,q);int u=in&&R.iu>=0?R.iu:j.first;
   int e=min(n-i,max(2,int(ep/DZ))),b=0;while(b<e){int lb=max(2,int(mix(j.first==MARN?2:3,j.first==MARN?5:16,hs(b+i,m,SD+3))/(j.first==CALC_?1:1.5f)));F g=f-(hs(b+i,m,SD+4)<.5?.10f:0);for(int k=0;k<lb&&b<e;k++,b++){force_.push_back(k==0?f*.72f:g);unite.push_back(u);}}i+=e;}}
 HT=force_.size()*DZ;}
// --- Structure : chevauchements (rampes) puis plis de flambage, enlevés du plus récent au plus ancien
struct Ch{F s0,L,zb,H,D;};static vector<Ch> CH;static F ca,sa,ZTOP,CS=0;static int SITE=0; // 0 calcaire sur marne ; 1 type Cinto, rhyolite sur granite ; 2 type Néouvielle, cornéennes rouille, marbre et schistes au contact du granite ; 3 type Balaïtous, granite sous un toit de cornéennes et de marbre
// site 6 : un point pris sur la carte méso (point.py). Rien n'est réglé à la main : couches, plis, failles, altitude, rivières et climat viennent de la plaque.
struct Point{int type=0,sd=60;F ztop=0,axe=0,plis=0,craton=0,pluie=1,neiges=3000,ampl=0,M[81]={};vector<pair<int,F>> pile;struct Ri{F x,y,q;};vector<Ri> riv;};static Point PO;static bool PT=false;
struct Co{F c,s,d,rej,ep;};static vector<Co> FC; // failles coulissantes : normale, position, décalage horizontal (m), demi-largeur broyée
// VOLCAN. Un édifice ancien, éventré en fer à cheval ; dedans, un jeune cône et son cratère ; autour, des cônes de scories alignés sur la fissure.
// Les couches y sont parallèles aux pentes : la profondeur géologique se compte sous l'enveloppe du volcan, pas sous un plan.
struct Volcan{F zb=0,H0=0,R0=1,rc=1,br=0,x1=0,y1=0,H1=0,R1=1,r1=0,p1=0;struct Co_{F x,y,h;};vector<Co_> sc;};static Volcan VO;static bool VOL=false;
static F env0(F x,F y){F r=hypotf(x,y),a=atan2f(y,x);r*=1+.10f*fb(2.2f*cosf(a)+5,2.2f*sinf(a)+5,SD+500,3);return VO.zb+VO.H0*expf(-1.5f*r/VO.R0);}
static F ouvre(F x,F y){F d=remainderf(atan2f(y,x)-VO.br,6.2831853f);return expf(-powf(d/.62f,4));} // 1 dans la brèche
static F rcal(F x,F y){F a=atan2f(y,x);return VO.rc*(1+.16f*fb(1.7f*cosf(a)+9,1.7f*sinf(a)+9,SD+505,4));}
static F fond_(F x,F y){return VO.zb+VO.H0*expf(-1.5f*VO.rc/VO.R0)-540-.075f*(x*cosf(VO.br)+y*sinf(VO.br));}
static F env1(F x,F y){F r=hypotf(x-VO.x1,y-VO.y1);return fond_(x,y)+VO.H1*expf(-1.5f*r/VO.R1);}
static bool jeune(F x,F y){F r=hypotf(x,y),R=rcal(x,y);return (r<R||ouvre(x,y)>.12f)&&hypotf(x-VO.x1,y-VO.y1)<VO.R1*2.1f&&env1(x,y)>fond_(x,y)+.08f*VO.H1;}
static void litPoint(){FILE*f=fopen("out6/site.txt","r");int n=0;auto non=[]{puts("out6/site.txt illisible : lancer point.py");exit(1);};if(!f||fscanf(f,"%d %d %f %f %f %f %f %f %f",&PO.type,&PO.sd,&PO.ztop,&PO.axe,&PO.plis,&PO.craton,&PO.pluie,&PO.neiges,&PO.ampl)!=9||fscanf(f,"%d",&n)!=1)non();
 for(int i=0;i<n;i++){int k;F e;if(fscanf(f,"%d %f",&k,&e)!=2||k<0||k>=NRO)non();PO.pile.push_back({k,e});}if(fscanf(f,"%d",&n)!=1)non();FC.clear();for(int i=0;i<n;i++){F a,b,c,e;if(fscanf(f,"%f %f %f %f",&a,&b,&c,&e)!=4)non();FC.push_back({cosf(a),sinf(a),b,c,e});}
 for(F&m:PO.M)if(fscanf(f,"%f",&m)!=1)non();if(fscanf(f,"%d",&n)!=1)non();for(int i=0;i<n;i++){Point::Ri r;if(fscanf(f,"%f %f %f",&r.x,&r.y,&r.q)!=3)non();PO.riv.push_back(r);}
 if(PO.type==1){Volcan&v=VO;if(fscanf(f,"%f %f %f %f %f %f %f %f %f %f %f %d",&v.zb,&v.H0,&v.R0,&v.rc,&v.br,&v.x1,&v.y1,&v.H1,&v.R1,&v.r1,&v.p1,&n)!=12)non();VOL=true;for(int i=0;i<n;i++){Volcan::Co_ c;if(fscanf(f,"%f %f %f",&c.x,&c.y,&c.h)!=3)non();v.sc.push_back(c);}}fclose(f);}
// distance signée à une faille coulissante : tracé presque droit, à peine ondulé
static inline F dCo(const Co&f,F x,F y){return x*f.c+y*f.s-f.d+70*fb((-x*f.s+y*f.c)/2600,f.d/900,SD+340,3);}
// Failles : plan incliné, rejet vertical, crochon (les couches se tordent en arrivant au plan), zone broyée
struct Fa{F c,s,d,pen,rej,ep;};static vector<Fa> FA;static thread_local F dfaille=1e9; // distance à la faille la plus proche
static void failles_(F cx,F cy){FA.clear();int n=SITE?11:9;for(int k=0;k<n;k++){F a=(SITE?.9f:.25f)+(k%3)*1.05f+.35f*(hs(k,1,SD+300)*2-1);F ox=cx+2600*(hs(k,2,SD+300)*2-1),oy=cy+2600*(hs(k,3,SD+300)*2-1);bool fi=SITE&&k%2;FA.push_back({cosf(a),sinf(a),ox*cosf(a)+oy*sinf(a),(hs(k,4,SD+300)<.5f?-1:1)*mix(.16f,.48f,hs(k,5,SD+300)),fi?0:(hs(k,6,SD+300)<.5f?-1:1)*mix(18,85,hs(k,7,SD+300))*(PT?1-.8f*PO.craton:1),mix(2,9,hs(k,8,SD+300))});}}
// Plis superposés, défaits du plus récent au plus ancien. Chaque phase déforme les précédentes, d'où les plis replissés.
static inline void plis(F&s,F&w,F&z){
 // 3e phase, transversale : l'axe coupe celui des grands plis (dômes et cuvettes), avec ses propres petits plis
 F et=.35f+.65f*sm(-.3f,.35f,fb(s/1500,w/1500,SD+40,2)),a=w/58.f+1.3f*fb(s/1400,w/1400,SD+41,2)-z/700.f,sa_=sinf(a);z-=et*(56*sa_+6.f*(1.2f-fabsf(cosf(a)))*sinf(w/11.f+.8f*sa_+2*fb(s/210,w/210,SD+42,2)));
 // 2e phase, couchée : les plans axiaux ondulent avec l'altitude, les plis droits deviennent des crochets
 s+=42*(.4f+.6f*et)*sinf(z/52.f+1.6f*fb(w/600,s/900,SD+43,2));
 // 1re phase, longitudinale : plis moyens serrés, puis plis parasites, dissymétriques sur les flancs et droits aux charnières
 F el=.22f+.78f*sm(-.28f,.3f,fb(s/560,w/760,SD+44,2)),b=s/29.f+1.7f*fb(w/700,s/700,SD+45,2)-z/105.f,sb=sinf(b);z-=el*(36*sinf(b+.6f*sb)+4.6f*(.35f+.65f*fabsf(sb))*sinf(s/5.8f+1.3f*cosf(b)+2*fb(w/130,s/130,SD+46,2)));}
static bool ORD=false; // site 5 : type Ordessa et Mont-Perdu, mêmes règles que le massif calcaire (site 0), autre pile et autre structure
static F prof(F x,F y,F z){dfaille=1e9;
 if(VOL){for(const Fa&f:FA){F d=x*f.c+y*f.s-f.d+z*f.pen+38*fb((-x*f.s+y*f.c)/420,z/420,SD+310,3);dfaille=min(dfaille,max(0.f,fabsf(d)-f.ep));if(d>0)z+=.25f*f.rej;}
  F E=(jeune(x,y)?env1(x,y):env0(x,y))+16*fb(x/330,y/330,SD+510,3)+5*fb(x/70,y/70,SD+511,2),s0=VO.zb-160+120*fb(x/2600,y/2600,SD+512,3);return z<s0?2600+(s0-z):min(2599.f,E-z);} // sous le volcan, le vieux socle
 // coulissages, les plus récents : le bloc d'en face a glissé le long de la faille ; les couches sont entraînées près du plan
 for(const Co&f:FC){F d=dCo(f,x,y);dfaille=min(dfaille,max(0.f,fabsf(d)-f.ep));F g=f.rej*(.5f+.5f*(d>0?1-.35f*expf(-d/220):-1+.35f*expf(d/220)));x+=g*f.s;y-=g*f.c;}
 F s=x*ca+y*sa,w=-x*sa+y*ca;F o=(PT?300:700)*fb(w/7000,s/9000,SD+20,3);s+=o;
 // failles récentes d'abord : on remonte le temps
 for(const Fa&f:FA){F d=x*f.c+y*f.s-f.d+z*f.pen+38*fb((-x*f.s+y*f.c)/420,z/420,SD+310,3);F ad=fabsf(d);dfaille=min(dfaille,max(0.f,ad-f.ep));if(d>0)z+=f.rej;z-=(d>0?1:-1)*f.rej*.30f*expf(-ad/26);}
 // point de la plaque : le serrage règle l'ampleur ; grands plis, plis moyens dissymétriques, puis écailles là où il est fort
 if(PT&&ORD){const F f=PO.plis;z-=(.03f+.10f*f)*s;for(const Ch&c:CH){auto g=[&](F q){return c.zb+c.H*sm(0,1,(q-c.s0)/c.L);};F z0=g(s);if(z>z0){z-=z0-g(s-c.D);s-=c.D;}}
  F ph=s/mix(1500.f,640.f,f)+1.2f*fb(w/5200,s/9000,SD+21,2);z-=(20+190*f)*sinf(ph+.35f*f*sinf(ph));F q=s/mix(210.f,96.f,f)+1.5f*fb(w/1300,s/1300,SD+23,3)-z/260.f;z-=sm(-.10f,.45f,fb(s/1200,w/2000,SD+24,2)+.15f)*(6+62*f)*sinf(q+.7f*sinf(q));z-=.03f*w;return PO.ztop-z;}
 // Ordessa : couches presque plates, un peu penchées vers le sud ; en haut de la pile, écailles empilées et plis serrés, absents plus bas
 if(ORD){z-=.055f*s+38*sinf(s/1500.f+1.2f*fb(w/4000,s/5000,SD+21,2));for(const Ch&c:CH){auto f=[&](F q){return c.zb+c.H*sm(0,1,(q-c.s0)/c.L);};F z0=f(s);if(z>z0){z-=z0-f(s-c.D);s-=c.D;}}
  F q=s/62.f+1.5f*fb(w/1100,s/1100,SD+23,3)-z/230.f;z-=sm(ZTOP-900,ZTOP-480,z)*sm(-.05f,.45f,fb(s/900,w/1500,SD+24,2)+.1f)*30*sinf(q+.7f*sinf(q));return ZTOP-z;}
 plis(s,w,z);
 if(SITE){z-=(PT?.36f-.22f*PO.craton:.36f)*(s-CS)+.12f*w*0;z-=170*sinf(s/900.f+1.4f*fb(w/2600,s/3000,SD+21,3))+36*fb(s/260,w/260,SD+22,3);return ZTOP-z;}
 // plis : grands plis droits, plis serrés et déversés au front des chevauchements, plis d'entraînement dans la marne
 F ph=s/820.f+1.2f*fb(w/5200,s/9000,SD+21,2)+.6f;z-=120*sinf(ph);F q=s/118.f+1.6f*fb(w/1500,s/1500,SD+23,3)-z/260.f;F env=sm(.05f,.55f,fb(s/1300,w/2100,SD+24,2)+.22f);z-=env*46*sinf(q+.75f*sinf(q));z-=.03f*w;
 for(const Ch&c:CH){auto f=[&](F q){return c.zb+c.H*sm(0,1,(q-c.s0)/c.L);};F z0=f(s);if(z>z0){z-=z0-f(s-c.D);s-=c.D;}}
 F D=ZTOP-z;F m=sm(1072,1130,D);if(m>0)D+=m*7*sinf(s/19.f+2*fb(w/160,s/160,SD+25,2)+.6f*sinf(s/19.f)); // plis disharmoniques dans la marne
 return D;}
// Filons : lames de roche fondue injectées dans des fentes, après les plis, décalées par rien d'autre que leur propre ondulation.
struct Fi{F c,s,d,pen,w;int u;};static vector<Fi> FI;
static void filons_(F cx,F cy){FI.clear();if(!SITE)return;if(VOL){for(int k=0;k<26;k++){F a=6.2831853f*(k+hs(k,1,SD+320))/26;bool j=k%3==0;F ox=j?VO.x1:0,oy=j?VO.y1:0;FI.push_back({cosf(a),sinf(a),ox*cosf(a)+oy*sinf(a)+90*(hs(k,2,SD+320)-.5f),.12f*(hs(k,4,SD+320)*2-1),mix(.6f,3.2f,powf(hs(k,5,SD+320),1.5f)),hs(k,6,SD+320)<.5f?BASA:MICR});}return;} // filons rayonnants : les conduits des anciennes éruptions
 for(int k=0;k<16;k++){F a=(k%4==3?2.3f:.75f)+.4f*(hs(k,1,SD+320)*2-1),ox=cx+1700*(hs(k,2,SD+320)*2-1),oy=cy+1700*(hs(k,3,SD+320)*2-1);FI.push_back({cosf(a),sinf(a),ox*cosf(a)+oy*sinf(a),.35f*(hs(k,4,SD+320)*2-1),mix(.5f,3.4f,powf(hs(k,5,SD+320),1.6f)),hs(k,6,SD+320)<.6f?BASA:MICR});}}
static F filon(F x,F y,F z,int&u){F m=1e9;for(const Fi&f:FI){F d=x*f.c+y*f.s-f.d+z*f.pen;if(fabsf(d)>25+f.w)continue;{F t=-x*f.s+y*f.c;d+=22*fb(t/260,z/260,SD+330,2)+.8f*fb(t/9,z/9,SD+331,2);F e=fabsf(d)-f.w*(1+.5f*vn(t/70,z/70,SD+332));if(e<m){m=e;u=f.u;}}}return m;} // <0 : dedans
static inline int idx(F d){int i=d/DZ;return i<0?-1:i>=(int)force_.size()?(int)force_.size():i;}
static inline F dur(F d){int i=idx(d);return i<0?.2f:i>=(int)force_.size()?.92f:force_[i];}
// Fractures : couloirs de roche broyée. Rend 1 dans la fracture, 0 loin d'elle.
static F frac(F x,F y,F z,F dx){F m=0;const F an[2][3]={{.35f,1.75f,2.55f},{.2f,1.15f,2.2f}},es[2][3]={{150,235,390},{95,150,260}},pe[2][3]={{.10f,-.16f,.22f},{.34f,-.42f,.25f}};const int S=SITE>0;for(int k=0;k<3;k++){F a=an[S][k],e=es[S][k];F u=(x*cosf(a)+y*sinf(a)+z*pe[S][k]+75*fb(x/420,y/420,SD+70+k,4))/e;int i=floorf(u);for(int q=0;q<2;q++){F c=i+q+.36f*(hs(i+q,k,SD+80)*2-1),l=mix(2.5f,11,powf(hs(i+q,k,SD+81),2.2f)),dd=fabsf(u-c)*e,v=(1-sm(l*.35f,l+dx,dd))*mix(.12f,1,powf(hs(i+q,k,SD+82),SITE?.9f:1.6f));F cont=sm(-.25f,.15f,fb(x/330,y/330,SD+90+k*5,2));m=max(m,v*cont);}}return m;}
// Force de la roche dans une maille de côté dx : pile, zone broyée, fractures, filons
struct Col{F z,d,gz,k,ff,pf;};// colonne : profondeur et sa dérivée, affaiblissement, force et part du filon
static inline Col colonne(F x,F y,F z,F dx){Col c;c.z=z;c.d=prof(x,y,z);F br=1-sm(0,3+dx,dfaille);F e=max(1.f,.3f*dx);c.gz=cl((prof(x,y,z+e)-c.d)/e,-3,3);c.k=1-.55f*max(frac(x,y,z,dx),br);int u=0;F f=filon(x,y,z,u);c.pf=f<dx?cl((dx-f)/(2*dx),0,1):0;c.ff=c.pf>0?RO[u].f0:0;return c;}
static inline F tient(const Col&c,F z){F d=dur(c.d+c.gz*(z-c.z));d=mix(d,c.ff,c.pf);return d<.3f?d:d*c.k;}
static inline bool alpin(){return SITE>0;} // hauts massifs : parois qui reculent, crêtes en lame, tout en 3D
static inline bool dureU(int u){return RO[u].dure;}
static bool HAUT=false; // site 4 : roches du site 3, cadré sur un glacier
static void init(int site){HAUT=site==4;ORD=site==5;SITE=HAUT?3:ORD?0:site;if(site==6){PT=true;litPoint();SITE=PO.type;ORD=SITE==0;SD=PO.sd;ZTOP=PO.ztop;pile(PO.pile);ca=cosf(PO.axe);sa=sinf(PO.axe);if(ORD&&PO.plis>.45f)for(int k=0;k<5;k++)CH.push_back({-10500.f+k*4300.f+1200*hs(k,1,SD),1100+500*hs(k,2,SD),ZTOP-1500,900,PO.plis*(260+420*hs(k,4,SD))});return;}const pair<int,F> P0[]={{GRES_,45},{CONG,15},{ANDE,60},{CALC_,330},{DOLO,190},{CALC_,432},{MARN,2132},{SOCL,50}},P1[]={{RHYO,700},{TUFV,45},{RHYO,650},{ANDE,45},{RHYO,700},{GRAN,2500}},P3[]={{GRAB,330},{CORN,55},{GRAB,95},{CORN,55},{MARB,30},{CORN,45},{SCHI,15},{CORN,30},{GRAB,190},{CORN,38},{GRAB,210},{CORN,55},{GRAB,330},{CORN,30},{GRAB,2300}},P5[]={{MARN,85},{CALC_,70},{GRES_,18},{MARN,14},{CBLA,120},{DLIT,55},{GDOL,65},{GMAR,430},{MARN,24},{CALC_,330},{SOCL,2200}},P2[]={{SCHI,60},{CORN,120},{MARB,42},{CORN,90},{SCHI,45},{MARB,34},{CORN,70},{GRAB,260},{CORN,28},{GRAB,2900}};
 SD=ORD?57:site==0?5:site==1?11:site==2?23:41;if(ORD)pile({begin(P5),end(P5)});else if(site==0)pile({begin(P0),end(P0)});else if(site==1)pile({begin(P1),end(P1)});else if(site==2)pile({begin(P2),end(P2)});else pile({begin(P3),end(P3)});ZTOP=ORD?2560:site==0?2350:site==1?2500:site==2?2650:3040; // site 0 : journal de la planète, lat 35,27 lon 26,72 ; le faciès dolomitique est ajouté
 F A=(-93+90)*M_PI/180;if(ORD){A=1.4f;ca=cosf(A);sa=sinf(A);for(int k=0;k<7;k++)CH.push_back({-9000.f+k*2700.f+700*hs(k,1,SD),1250+500*hs(k,2,SD),ZTOP-1150,720,130+190*hs(k,4,SD)});return;}if(site)A=site==1?.6f:site==2?1.35f:2.2f;ca=cosf(A);sa=sinf(A);if(!site)for(int k=0;k<4;k++)CH.push_back({-9000.f+k*5200.f+900*(hs(k,1,SD)-.5f),2100+600*hs(k,2,SD),-900.f,900+300*hs(k,3,SD),700+500*hs(k,4,SD)});}
// Les failles sont placées autour du site étudié ; leur centre est gardé dans un petit fichier
static string dossier(){return PT?"out6/":ORD?"out5/":HAUT?"out4/":SITE==3?"out3/":SITE==2?"out2/":SITE?"out1/":"out/";}
static void litCadre(){FILE*f=fopen((dossier()+"cadre.txt").c_str(),"r");F a,b;if(f&&fscanf(f,"%f %f",&a,&b)==2){CS=SITE?a*ca+b*sa:0;failles_(a,b);filons_(a,b);}if(f)fclose(f);}
