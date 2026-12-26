// ÉTAPE 1 : la planète. Couches internes -> forces -> mouvement des plaques -> croûte et journal géologique de chaque point.
// Chaque plaque garde sa croûte dans son propre repère : elle tourne sans jamais se brouiller.
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <vector>
#include <algorithm>
#include <cstring>
#include <queue>
#include <cstdint>
#include <array>
using namespace std;typedef double D;
struct V{D x,y,z;V operator+(V b)const{return{x+b.x,y+b.y,z+b.z};}V operator-(V b)const{return{x-b.x,y-b.y,z-b.z};}V operator*(D k)const{return{x*k,y*k,z*k};}};
static D dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}static V cr(V a,V b){return{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}static D len(V a){return sqrt(dot(a,a));}static V nrm(V a){return a*(1/max(1e-12,len(a)));}
struct M{D a[9];V operator*(V v)const{return{a[0]*v.x+a[1]*v.y+a[2]*v.z,a[3]*v.x+a[4]*v.y+a[5]*v.z,a[6]*v.x+a[7]*v.y+a[8]*v.z};}V T(V v)const{return{a[0]*v.x+a[3]*v.y+a[6]*v.z,a[1]*v.x+a[4]*v.y+a[7]*v.z,a[2]*v.x+a[5]*v.y+a[8]*v.z};}
 M operator*(const M&b)const{M r;for(int i=0;i<3;i++)for(int j=0;j<3;j++){r.a[i*3+j]=0;for(int k=0;k<3;k++)r.a[i*3+j]+=a[i*3+k]*b.a[k*3+j];}return r;}};
static M rot(V w){D t=len(w);if(t<1e-15)return{{1,0,0,0,1,0,0,0,1}};V u=w*(1/t);D c=cos(t),s=sin(t),k=1-c;return{{c+u.x*u.x*k,u.x*u.y*k-u.z*s,u.x*u.z*k+u.y*s,u.y*u.x*k+u.z*s,c+u.y*u.y*k,u.y*u.z*k-u.x*s,u.z*u.x*k-u.y*s,u.z*u.y*k+u.x*s,c+u.z*u.z*k}};}
// --- Couches internes (profondeurs et densités moyennes, ordre de grandeur du modèle PREM). Servent aux forces et à l'isostasie.
struct Couche{const char*nom;D haut,bas,rho;const char*role;};
static const Couche TERRE[]={{"Croûte continentale",0,35,2.75,"flotte : son épaisseur fait l'altitude"},{"Croûte océanique",0,7,2.95,"naît aux dorsales, plonge en vieillissant"},{"Manteau lithosphérique",7,100,3.33,"partie rigide de la plaque, s'épaissit avec l'âge"},{"Asthénosphère",100,410,3.38,"ductile : freine la plaque, viscosité 1e20 Pa.s"},{"Zone de transition",410,660,3.9,"la plaque plongeante y ralentit"},{"Manteau inférieur",660,2700,5.0,"convection lente, racine des panaches"},{"Couche D''",2700,2891,5.5,"départ des points chauds"},{"Noyau externe",2891,5150,11.0,"fer liquide"},{"Noyau interne",5150,6371,12.9,"fer solide"}};
const D RT=6.371e6,RHOc=2.75,RHOm=3.33,G=9.81,MA=3.156e13;
// --- Grille : cube projeté sur la sphère
const int K=224,N=6*K*K;static vector<V> P(N);static vector<float> AIRE(N);
static int cell(V p){D ax=fabs(p.x),ay=fabs(p.y),az=fabs(p.z);int f;D u,v,m;if(ax>=ay&&ax>=az){f=p.x>0?0:1;m=ax;u=p.y;v=p.z;}else if(ay>=az){f=p.y>0?2:3;m=ay;u=p.x;v=p.z;}else{f=p.z>0?4:5;m=az;u=p.x;v=p.y;}
 u=atan(u/m)*4/M_PI;v=atan(v/m)*4/M_PI;int i=min(K-1,max(0,int((u+1)*.5*K))),j=min(K-1,max(0,int((v+1)*.5*K)));return f*K*K+j*K+i;}
static V centre(int c){int f=c/(K*K),j=c%(K*K)/K,i=c%K;D u=tan(((i+.5)/K*2-1)*M_PI/4),v=tan(((j+.5)/K*2-1)*M_PI/4);V p=f==0?V{1,u,v}:f==1?V{-1,u,v}:f==2?V{u,1,v}:f==3?V{u,-1,v}:f==4?V{u,v,1}:V{u,v,-1};return nrm(p);}
static vector<int> VOI(N*8);
static uint32_t rs=1;static D rnd(){rs^=rs<<13;rs^=rs>>17;rs^=rs<<5;return rs/4294967296.0;}static V rdir(){V p;do p={rnd()*2-1,rnd()*2-1,rnd()*2-1};while(len(p)>1||len(p)<.1);return nrm(p);}
static D h3(int x,int y,int z,int s){uint32_t h=x*374761393u^y*668265263u^z*2147483647u^s*1274126177u;h=(h^h>>13)*1274126177u;return (h^h>>16)/4294967296.0;}
static D vn(V p,int s){int a=floor(p.x),b=floor(p.y),c=floor(p.z);D u=p.x-a,v=p.y-b,w=p.z-c,r=0;u=u*u*(3-2*u);v=v*v*(3-2*v);w=w*w*(3-2*w);for(int k=0;k<8;k++)r+=h3(a+(k&1),b+(k>>1&1),c+(k>>2),s)*((k&1)?u:1-u)*((k>>1&1)?v:1-v)*((k>>2)?w:1-w);return r*2-1;}
static D fb(V p,int s,int o=5){D t=0,a=.5;for(int i=0;i<o;i++){t+=a*vn(p,s+i);p=p*2.03+V{3.1,1.7,5.3};a*=.5;}return t;}
// --- Croûte et journal : ce qui s'est déposé ou passé, du plus ancien au plus récent
enum Dep{SOCLE,CALC,MARNE,GRES,FLYSCH,MOLASSE,EVAP,HOUILLE,PELAG,BASALTE,ANDES,NB};
static const char*NDEP[]={"Socle","Calcaire de plateforme","Marne","Grès continental","Flysch","Molasse","Évaporites","Houille","Dépôt de mer profonde","Basalte","Andésite"};
struct Ev{uint8_t k,t0;float e;};const int NL=14; // t0 : pas de temps du début
struct Cr{float th=0,age=0,pli=0,cx=0,cy=0,cz=0;int16_t tp=-1;uint8_t cont=0,nl=0;Ev l[NL];bool vide()const{return th<=0;}
 void depot(int k,int t,float e){if(nl&&l[nl-1].k==k){l[nl-1].e+=e;return;}if(nl==NL){int m=1;for(int i=1;i<NL;i++)if(l[i].e<l[m].e)m=i;memmove(l+m,l+m+1,sizeof(Ev)*(NL-1-m));nl--;}l[nl++]={(uint8_t)k,(uint8_t)t,e};}};
struct Pl{vector<Cr> c;M R{{1,0,0,0,1,0,0,0,1}};V w{0,0,0};bool on=true;D aire=0;V vm{0,0,0};};
static vector<Pl> PL;static vector<int8_t> own(N);static vector<float> Z(N);
static float alt(const Cr&c){return c.cont?(c.th-35)*(1-RHOc/RHOm)*1000*.93f-650:-(2500+345*sqrt(max(0.f,c.age)));}
int main(int ac,char**av){rs=ac>1?atoi(av[1])*7919+17:17;int sd=rs&1023;const int T=150;const D dt=2; // 300 millions d'années par pas de 2
 for(int i=0;i<N;i++){P[i]=centre(i);}for(int i=0;i<N;i++){V a=P[i],e=nrm(cr(fabs(a.z)<.9?V{0,0,1}:V{1,0,0},a)),n=cr(a,e);D d=M_PI/2/K*.98;for(int k=0;k<8;k++){D t=k*M_PI/4;VOI[i*8+k]=cell(nrm(a+(e*cos(t)+n*sin(t))*(d*(k&1?1.4:1))));}int f=i%(K*K);D u=((f%K+.5)/K*2-1)*M_PI/4,v=((f/K+.5)/K*2-1)*M_PI/4;D X=tan(u),Y=tan(v),r=1+X*X+Y*Y;AIRE[i]=(1+X*X)*(1+Y*Y)/pow(r,1.5)*pow(M_PI/2/K,2)*RT*RT;}
 // Départ : 12 plaques et des continents anciens
 int np=12;vector<V> g(np);for(auto&p:g){int k=0;do{p=rdir();k++;}while(k<40&&[&]{for(auto&q:g){if(&q==&p)break;if(dot(q,p)>.70)return true;}return false;}());}
 vector<V> cc(7);vector<D> cr0(7);for(int i=0;i<7;i++){cc[i]=rdir();cr0[i]=.42+.28*rnd();}
 PL.resize(np);for(auto&p:PL)p.c.resize(N);
 for(int i=0;i<N;i++){V q=P[i]+V{fb(P[i]*3,sd),fb(P[i]*3,sd+9),fb(P[i]*3,sd+18)}*.3;int b=0;for(int k=1;k<np;k++)if(dot(q,g[k])>dot(q,g[b]))b=k;own[i]=b;Cr&c=PL[b].c[i];D m=-9;for(int k=0;k<7;k++)m=max(m,cr0[k]-acos(min(1.,max(-1.,dot(P[i],cc[k])))));m+=.16*fb(P[i]*4,sd+30);
  if(m>0){c.cont=1;c.th=min(38.,26+m*150)+2.5*fb(P[i]*7,sd+40);c.depot(SOCLE,0,0);}else{c.th=7;c.age=min(160.,60+90*fb(P[i]*2,sd+50)+40);}}
 vector<V> hs(11);for(auto&p:hs)p=rdir();vector<float> choc(64*64,0);vector<int8_t> no(N);vector<float> dgr(N);D vmoy=0;
 for(int t=0;t<T;t++){
  int n=PL.size();
  // --- 1. Bilan des forces de chaque plaque : traction des plaques plongeantes, poussée des dorsales, frein du manteau, collision
  vector<V> Tq(n);vector<array<D,9>> A(n);for(int p=0;p<n;p++){Tq[p]={0,0,0};A[p].fill(0);PL[p].aire=0;}
  const D FR=2.2e-2; // frein : Pa par (m/an) réduit, calé pour des vitesses de quelques cm/an
  D pas=sqrt(4*M_PI*RT*RT/N);
  for(int i=0;i<N;i++){int p=own[i];V r=P[i];D a=AIRE[i];const Cr&c=PL[p].c[cell(PL[p].R.T(r))];D k=FR*a*(c.cont?2.2:1)*1e9; // racine continentale : frein plus fort
   PL[p].aire+=a;A[p][0]+=k*(1-r.x*r.x);A[p][1]-=k*r.x*r.y;A[p][2]-=k*r.x*r.z;A[p][4]+=k*(1-r.y*r.y);A[p][5]-=k*r.y*r.z;A[p][8]+=k*(1-r.z*r.z);
   int q=-1;V dir{0,0,0};for(int e=0;e<8;e++){int j=VOI[i*8+e];if(own[j]!=p){q=own[j];dir=dir+(P[j]-r);}}if(q<0)continue;dir=nrm(dir-r*dot(dir,r));const Cr&o=PL[q].c[cell(PL[q].R.T(r+dir*(1.5*pas/RT)))];V vr=(cr(PL[p].w,r)-cr(PL[q].w,r));D conv=dot(vr,dir);
   if(c.vide()||o.vide())continue;
   if(conv<0&&!c.cont){Tq[p]=Tq[p]+cr(r,dir*-1)*(2.8e12*pas);} // dorsale : ~3e12 N par mètre
   else if(conv>=0||t==0){bool plonge=!c.cont&&(o.cont||c.age>o.age);if(plonge)Tq[p]=Tq[p]+cr(r,dir)*(min(3.4e12*sqrt(max(4.f,c.age)/25.)*2.2,2.2e13)*pas);else if(!o.cont)Tq[p]=Tq[p]+cr(r,dir)*(2.5e12*pas); // succion vers la fosse
    if(c.cont&&o.cont){D e=min(1.,(c.th-30)/30.);Tq[p]=Tq[p]-cr(r,dir)*(9e12*max(.1,e)*pas);} }}
  vmoy=0;D at=0;for(int p=0;p<n;p++){if(!PL[p].on||PL[p].aire<1){PL[p].w={0,0,0};continue;}auto&m=A[p];m[3]=m[1];m[6]=m[2];m[7]=m[5];D d=m[0]*(m[4]*m[8]-m[5]*m[7])-m[1]*(m[3]*m[8]-m[5]*m[6])+m[2]*(m[3]*m[7]-m[4]*m[6]);V b=Tq[p];
   V w={(b.x*(m[4]*m[8]-m[5]*m[7])-m[1]*(b.y*m[8]-m[5]*b.z)+m[2]*(b.y*m[7]-m[4]*b.z))/d,(m[0]*(b.y*m[8]-m[5]*b.z)-b.x*(m[3]*m[8]-m[5]*m[6])+m[2]*(m[3]*b.z-b.y*m[6]))/d,(m[0]*(m[4]*b.z-b.y*m[7])-m[1]*(m[3]*b.z-b.y*m[6])+b.x*(m[3]*m[7]-m[4]*m[6]))/d}; // m/an sur la sphère unité
   D v=len(w);if(v>.12)w=w*(.12/v);w=w*(1e6/RT); // radians par Ma
   PL[p].w=PL[p].w*.6+w*.4;D vv=len(PL[p].w)*RT/1e4;vmoy+=vv*PL[p].aire*.78;at+=PL[p].aire;}vmoy/=at;
  for(auto&p:PL)p.R=rot(p.w*dt)*p.R;
  // --- 2. Qui couvre quoi ? Un recouvrement = convergence, un vide = dorsale
  fill(no.begin(),no.end(),-1);
  for(int i=0;i<N;i++){int L[16],m=0;for(int p=0;p<n&&m<16;p++)if(PL[p].on&&!PL[p].c[cell(PL[p].R.T(P[i]))].vide())L[m++]=p;if(!m)continue;int b=L[0];
   for(int k=1;k<m;k++){Cr&x=PL[b].c[cell(PL[b].R.T(P[i]))],&y=PL[L[k]].c[cell(PL[L[k]].R.T(P[i]))];bool yh=y.cont!=x.cont?y.cont:y.cont?y.th+(L[k]==own[i]?3:0)>x.th+(b==own[i]?3:0):y.age-(L[k]==own[i]?30:0)<x.age-(b==own[i]?30:0);int hi=yh?L[k]:b,lo=yh?b:L[k];Cr&H=yh?y:x,&Lw=yh?x:y;V vr=cr(PL[lo].w,P[i])-cr(PL[hi].w,P[i]);D vc=len(vr)*RT/1e4;V dl=PL[hi].R.T(nrm(vr));
    if(H.cont&&Lw.cont){ // collision : la croûte du dessous épaissit une zone large de la plaque du dessus
     float vol=Lw.th*.8f;V d=nrm(vr);int c0=i;for(int e=0;e<26&&vol>0;e++){V q=nrm(P[i]+d*((e*.9-3)*pas/RT)+rdir()*(1.6*pas/RT));Cr&z=PL[hi].c[cell(PL[hi].R.T(q))];if(z.vide()||!z.cont)continue;float s=min(vol,max(0.f,(68-z.th)*.055f));z.th+=s;vol-=s;z.pli+=s;z.tp=t;z.cx=dl.x;z.cy=dl.y;z.cz=dl.z;}
     if(vol>Lw.th*.5f){H.th=min(72.f,H.th+vol*.12f);}int a=min(hi,lo),bb=max(hi,lo);if(a<64&&bb<64)choc[a*64+bb]+=1;}
    else if(H.cont){V d=nrm(vr);for(int e=0;e<3;e++){V q=nrm(P[i]+d*((180e3+rnd()*170e3)/RT));Cr&z=PL[hi].c[cell(PL[hi].R.T(q))];if(!z.vide()&&z.cont){z.th=min(62.f,z.th+.10f*(float)dt*(float)min(8.,vc)*.35f);z.pli+=.05;z.tp=t;z.cx=dl.x;z.cy=dl.y;z.cz=dl.z;z.depot(ANDES,t,.05f*dt);}}}
    else{V q=nrm(P[i]+nrm(vr)*(190e3/RT));Cr&z=PL[hi].c[cell(PL[hi].R.T(q))];if(!z.vide()&&!z.cont){z.th+=.22f*dt;z.depot(ANDES,t,.1f);if(z.th>21){z.cont=1;}}}
    Lw.th=0;b=hi;}
   no[i]=b;}
  // vides : comblés par la plaque voisine la plus proche ; croûte neuve, ou simple trou d'arrondi
  {int i0=0;while(no[i0]<0)i0++;vector<int> f,h;for(int i=0;i<N;i++)if(no[i]<0){for(int e=0;e<8;e++)if(no[VOI[i*8+e]]>=0){f.push_back(i);break;}}while(!f.empty()){h.clear();vector<int> pr(f.size());for(size_t q=0;q<f.size();q++){int cnt[2]={-1,0};for(int e=0;e<8;e++){int o=no[VOI[f[q]*8+e]];if(o<0)continue;int c=0;for(int e2=0;e2<8;e2++)c+=no[VOI[f[q]*8+e2]]==o;if(c>cnt[1]){cnt[0]=o;cnt[1]=c;}}if(cnt[0]<0||!PL[cnt[0]].on)cnt[0]=PL[own[f[q]]].on?own[f[q]]:no[i0];pr[q]=cnt[0]*16+cnt[1];}
    for(size_t q=0;q<f.size();q++){int i=f[q];if(no[i]>=0)continue;int o=pr[q]>>4,c=pr[q]&15;// un trou bordé de part et d'autre par la même plaque, ou par deux plaques qui ne s'écartent pas, est un arrondi de grille et non une dorsale
     bool ferme=c>=6;for(int e=0;e<4&&!ferme;e++){int a=VOI[i*8+e],b=VOI[i*8+e+4],pa=no[a],pb=no[b];if(pa<0||pb<0)continue;ferme=pa==pb||dot(cr(PL[pa].w,P[i])-cr(PL[pb].w,P[i]),P[a]-P[b])/len(P[a]-P[b])*RT/1e4<.4;}
     Cr nv;if(ferme){for(int e=0;e<8;e++){int j=VOI[i*8+e];if(no[j]==o){nv=PL[o].c[cell(PL[o].R.T(P[j]))];break;}}}if(nv.vide()){nv=Cr();nv.th=7;nv.age=0;}no[i]=o;PL[o].c[cell(PL[o].R.T(P[i]))]=nv;for(int e=0;e<8;e++)if(no[VOI[i*8+e]]<0)h.push_back(VOI[i*8+e]);}f.swap(h);}}
  own=no;
  // lambeau d'océan coincé dans un continent (six voisins sur huit) : il est soudé au continent, comme dans une vraie suture
  for(int i=0;i<N;i++){Cr&c=PL[own[i]].c[cell(PL[own[i]].R.T(P[i]))];if(c.cont)continue;int m=0;const Cr*b=nullptr;for(int e=0;e<8;e++){int j=VOI[i*8+e];const Cr&v=PL[own[j]].c[cell(PL[own[j]].R.T(P[j]))];if(v.cont&&!v.vide()){m++;if(!b||v.th<b->th)b=&v;}}if(m>=6){Cr q=*b;c=q;}}
  // --- 3. Altitude (isostasie), érosion, dépôts selon le milieu
  // niveau marin : sur Terre, la part noyée des continents reste proche de 28 % ; elle oscille ici de 16 à 40 % (transgressions, régressions)
  for(int i=0;i<N;i++)Z[i]=alt(PL[own[i]].c[cell(PL[own[i]].R.T(P[i]))]);
  D mer=0;{const D part=.28+.08*sin(t*dt/300*6.283*1.3+1)+.04*sin(t*dt/300*6.283*4);vector<pair<float,float>> q;D s=0,u=0;for(int i=0;i<N;i++)if(PL[own[i]].c[cell(PL[own[i]].R.T(P[i]))].cont){q.push_back({Z[i],AIRE[i]});s+=AIRE[i];}sort(q.begin(),q.end());for(auto&e:q){mer=e.first;u+=e.second;if(u>part*s)break;}}
  for(int i=0;i<N;i++)Z[i]-=mer;
  // distance grossière au relief : sert à savoir quel sédiment arrive
  for(int i=0;i<N;i++)dgr[i]=Z[i]>1800?0:99;for(int it=0;it<14;it++)for(int i=0;i<N;i++)for(int e=0;e<8;e+=2)dgr[i]=min(dgr[i],dgr[VOI[i*8+e]]+1);
  for(int i=0;i<N;i++){Cr&c=PL[own[i]].c[cell(PL[own[i]].R.T(P[i]))];if(c.vide())continue;c.age+=dt;float z=Z[i];D lat=fabs(asin(P[i].z))*57.3;
   if(c.cont){if(z>300)c.th-=min(.9,(z-300)/1000.*.030*dt/(1-RHOc/RHOm)*.42);c.th=max(c.th,22.f);
    bool relief=dgr[i]<12;float s=0;int k=-1;
    if(z<-1200){k=relief?FLYSCH:PELAG;s=relief?.09:.004;}else if(z<0){if(relief&&dgr[i]<6){k=FLYSCH;s=.07;}else if(lat<42&&!relief){k=CALC;s=.034;}else{k=MARNE;s=.028;}}
    else if(z<260){if(relief){k=MOLASSE;s=.06;}else if(lat>12&&lat<34){k=z<60?EVAP:GRES;s=z<60?.012:.016;}else if(z<90){k=(lat<12||lat>42)?HOUILLE:MARNE;s=.010;}else{k=GRES;s=.006;}}
    if(k>=0){c.depot(k,t,s*dt);c.th+=s*dt*.25;}
    else if(z>900){float e=(z-900)/1000.f*.03f*dt;while(e>0&&c.nl>1){Ev&u=c.l[c.nl-1];float q=min(e,u.e);u.e-=q;e-=q;if(u.e<=1e-4f)c.nl--;else break;}}} // le relief perd ses couches du haut
   else if(c.nl==0||t%4==0)c.depot(PELAG,t,.003*dt);
   for(auto&p:hs)if(dot(p,P[i])>cos(1.6*pas/RT)&&rnd()<.5){c.depot(BASALTE,t,.12*dt);if(!c.cont)c.th=min(16.,c.th+.5*dt);}}
  // --- 4. Soudure après une longue collision, et cassure des plaques trop grandes
  for(int a=0;a<n&&a<64;a++)for(int b=a+1;b<n&&b<64;b++)if(PL[a].on&&PL[b].on&&choc[a*64+b]>1500){for(int i=0;i<N;i++){V q=PL[a].R*P[i];int j=cell(PL[b].R.T(q));if(PL[a].c[i].vide()&&own[cell(q)]==b&&!PL[b].c[j].vide())PL[a].c[i]=PL[b].c[j];}PL[b].on=false;PL[b].c.clear();for(auto&o:own)if(o==b)o=a;for(int k=0;k<64;k++){choc[min(k,b)*64+max(k,b)]=0;}}
  int act=0,big=0;for(int p=0;p<n;p++)if(PL[p].on){act++;if(PL[p].aire>PL[big].aire||!PL[big].on)big=p;}
  // sept grandes plaques et une foule de petites (Bird 2003, Mallard 2016) : la cassure tombe rarement au milieu
  if(t<T-5&&((t%4==1&&PL[big].aire>.22*4*M_PI*RT*RT)||(t%4==3&&act<15))){int p=big;if(rnd()<.45){D u=0,q=rnd()*4*M_PI*RT*RT;for(int k=0;k<n;k++)if(PL[k].on){u+=PL[k].aire;if(u>q){p=k;break;}}}const D of=PL[p].aire>.2*4*M_PI*RT*RT?.12*rnd():.10+.34*rnd();V c0{0,0,0};for(int i=0;i<N;i++)if(own[i]==p){const Cr&c=PL[p].c[cell(PL[p].R.T(P[i]))];c0=c0+P[i]*(c.cont?3:1);}c0=nrm(c0);V ax=nrm(cr(c0,rdir()));int s2=rnd()*999;D prise=0;for(int i=0;i<N;i++)if(own[i]==p&&dot(P[i],ax)+.22*fb(P[i]*3,s2)>of)prise+=AIRE[i];if(prise>.004*4*M_PI*RT*RT&&PL.size()<120){PL.push_back(Pl());PL.back().c.resize(N);PL.back().R=PL[p].R;PL.back().w=PL[p].w+ax*.004;
   for(int i=0;i<N;i++){V q=PL[p].R*P[i];if(dot(q,ax)+.22*fb(q*3,s2)>of&&!PL[p].c[i].vide()){Cr c=PL[p].c[i];PL.back().c[i]=c;PL[p].c[i].th=0;}else if(!PL[p].c[i].vide()&&PL[p].c[i].cont&&dot(q,ax)+.22*fb(q*3,s2)>of-.05)PL[p].c[i].th*=.80;}
   for(int i=0;i<N;i++)if(own[i]==p&&dot(P[i],ax)+.22*fb(P[i]*3,s2)>of)own[i]=PL.size()-1;}}
  if(t%25==24){D l=0,s=0,ao=0,no2=0;for(int i=0;i<N;i++){l+=(Z[i]>0)*AIRE[i];s+=AIRE[i];const Cr&c=PL[own[i]].c[cell(PL[own[i]].R.T(P[i]))];if(!c.cont){ao+=c.age*AIRE[i];no2+=AIRE[i];}}printf("%3.0f Ma  plaques %d  vitesse %.1f cm/an  terres %.0f %%  âge moyen océan %.0f Ma  océan %.0f %%  sommet %.0f m  mer %.0f\n",(t+1)*dt,act,vmoy,l/s*100,ao/no2,no2/s*100,*max_element(Z.begin(),Z.end()),mer);fflush(stdout);}
 }
 // Sorties : cartes 1440 x 720 et journal
 int w=1440,h=720;FILE*f=fopen("out/planete.bin","wb");vector<float> o(w*h*12);for(int y=0;y<h;y++)for(int x=0;x<w;x++){D lo=(x+.5)/w*2*M_PI-M_PI,la=M_PI/2-(y+.5)/h*M_PI;V p{cos(la)*cos(lo),cos(la)*sin(lo),sin(la)};p=nrm(p+V{fb(p*40,sd+60,4),fb(p*40,sd+70,4),fb(p*40,sd+80,4)}*(1.6*M_PI/2/K));int i=cell(p);const Pl&q=PL[own[i]];const Cr&c=q.c[cell(q.R.T(p))];float*r=&o[(y*w+x)*12];r[0]=Z[i];r[1]=c.cont?-1:c.age;r[2]=own[i];r[3]=c.th;r[4]=c.pli;r[5]=c.tp<0?-1:(T-1-c.tp)*dt;r[6]=c.nl;V E=nrm(cr(V{0,0,1},p)),Nn=cr(p,E),d=q.R*V{c.cx,c.cy,c.cz},v=cr(q.w,p)*(RT/1e4);r[7]=dot(d,E);r[8]=dot(d,Nn);int k=c.nl-1;while(k>0&&c.l[k].e<.04f)k--;r[9]=c.nl?c.l[k].k:PELAG;r[10]=dot(v,E);r[11]=dot(v,Nn);}fwrite(o.data(),4,o.size(),f);fclose(f);
 f=fopen("out/journal.csv","w");fprintf(f,"lat,lon,alt,epaisseur,pli_km,age_orogenese,dir,vitesse,journal\n");for(int i=0;i<N;i++){const Pl&q=PL[own[i]];const Cr&c=q.c[cell(q.R.T(P[i]))];if(!c.cont)continue;V d=q.R*V{c.cx,c.cy,c.cz},r=P[i],E=nrm(cr(V{0,0,1},r)),Nn=cr(r,E);
  fprintf(f,"%.2f,%.2f,%.0f,%.1f,%.1f,%.0f,%.0f,%.2f,",asin(r.z)*57.2958,atan2(r.y,r.x)*57.2958,Z[i],c.th,c.pli,c.tp<0?-1.:(T-1-c.tp)*dt,atan2(dot(d,E),dot(d,Nn))*57.2958,len(cr(q.w,r))*RT/1e4);for(int k=0;k<c.nl;k++)fprintf(f,"%s%s:%.0f:%.0f",k?"|":"",NDEP[c.l[k].k],(T-c.l[k].t0)*dt,c.l[k].e*1000);fprintf(f,"\n");}fclose(f);}
