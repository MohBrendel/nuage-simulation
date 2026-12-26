// ÉTAPE 1 bis : la planète entière à 10 km, d'un seul tenant. Entre les plaques (45 km) et le niveau méso (5 km, une plaque à la fois).
//   ./terre  (après ./planete) -> out/terre.bin : 4320 x 2160 en latitude-longitude, 9 champs, voir la fin
// Mesures suivies : rugosité H = 0,46 au fond des mers, 0,66 sur les continents, 0,77 sur les marges (Gagnon, Lovejoy, Schertzer 2006) ;
// côte = ligne de niveau de ce relief, de dimension 2/(1+H) (Sasaki 2006) ; plateau continental de 88 km côté calme, 31 km côté fosse (Harris 2014) ;
// sommets bornés par la limite des neiges (Egholm 2009) ; fleuves et soulèvement joués ensemble (Cordonnier 2016, Salles 2023).
#include "geo.hpp"
#include <queue>
#include <chrono>
#include <unordered_set>
typedef double D;static const F RT=6371,PI_=3.14159265f;
struct V3{F x,y,z;V3 operator+(V3 b)const{return{x+b.x,y+b.y,z+b.z};}V3 operator-(V3 b)const{return{x-b.x,y-b.y,z-b.z};}V3 operator*(F k)const{return{x*k,y*k,z*k};}};
static F dot(V3 a,V3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}static V3 cr(V3 a,V3 b){return{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}static F len(V3 a){return sqrtf(dot(a,a));}static V3 nrm(V3 a){return a*(1/max(1e-12f,len(a)));}static V3 tang(V3 v,V3 p){return v-p*dot(v,p);}
// --- grille : cube projeté sur la sphère, à plusieurs finesses (K, K/2, K/4...)
const int K=1024,N=6*K*K;
static V3 dirc(int f,D i,D j,int k){D u=tan(((i+.5)/k*2-1)*M_PI/4),v=tan(((j+.5)/k*2-1)*M_PI/4),l=1/sqrt(1+u*u+v*v);F a=l,b=u*l,c=v*l;return f==0?V3{a,b,c}:f==1?V3{-a,b,c}:f==2?V3{b,a,c}:f==3?V3{b,-a,c}:f==4?V3{b,c,a}:V3{b,c,-a};}
static int cell(V3 p,int k=K){F ax=fabsf(p.x),ay=fabsf(p.y),az=fabsf(p.z),u,v,m;int f;if(ax>=ay&&ax>=az){f=p.x>0?0:1;m=ax;u=p.y;v=p.z;}else if(ay>=az){f=p.y>0?2:3;m=ay;u=p.x;v=p.z;}else{f=p.z>0?4:5;m=az;u=p.x;v=p.y;}
 const F q=4/PI_;int i=min(k-1,max(0,int((atanf(u/m)*q+1)*.5f*k))),j=min(k-1,max(0,int((atanf(v/m)*q+1)*.5f*k)));return(f*k+j)*k+i;}
static const int EX[8]={1,1,0,-1,-1,-1,0,1},EY[8]={0,1,1,1,0,-1,-1,-1}; // indices impairs : diagonales
struct Niv{int k,n;vector<int> v;};static vector<Niv> NV;static vector<V3> P;
static void grilles(){for(int k=K;k>=16;k/=2){Niv q{k,6*k*k,{}};q.v.resize(q.n*(size_t)8);
  #pragma omp parallel for
  for(int c=0;c<q.n;c++){int f=c/(k*k),j=c%(k*k)/k,i=c%k;bool in=i>0&&j>0&&i<k-1&&j<k-1;for(int e=0;e<8;e++)q.v[c*(size_t)8+e]=in?c+EX[e]+EY[e]*k:cell(dirc(f,i+EX[e],j+EY[e],k),k);}NV.push_back(move(q));}
 P.resize(N);
 #pragma omp parallel for
 for(int c=0;c<N;c++)P[c]=dirc(c/(K*K),c%K,c%(K*K)/K,K);}
static void lisse(VF&a,const Niv&g,int pas){VF t(a.size());for(int s=0;s<pas;s++){
 #pragma omp parallel for
 for(int c=0;c<g.n;c++){const int*o=&g.v[c*(size_t)8];t[c]=.25f*a[c]+.125f*(a[o[0]]+a[o[2]]+a[o[4]]+a[o[6]])+.0625f*(a[o[1]]+a[o[3]]+a[o[5]]+a[o[7]]);}a.swap(t);}}
static void flou(VF&a,F s){s/=9.8f;int L=0;while(s/(1<<L)>2.6f&&L+1<(int)NV.size())L++;F q=s/(1<<L);vector<VF> py;VF v=a;
 for(int l=0;l<L;l++){const int k=NV[l].k,h=k/2;VF w(6*h*h);
  #pragma omp parallel for
  for(int c=0;c<6*h*h;c++){int f=c/(h*h),j=c%(h*h)/h,i=c%h;size_t o=((size_t)f*k+2*j)*k+2*i;w[c]=.25f*(v[o]+v[o+1]+v[o+k]+v[o+k+1]);}v.swap(w);}
 lisse(v,NV[L],max(1,(int)lroundf(2*q*q)));
 for(int l=L-1;l>=0;l--){const int k=NV[l].k,h=k/2;VF w(6*k*k);
  #pragma omp parallel for
  for(int c=0;c<6*k*k;c++){int f=c/(k*k),j=c%(k*k)/k,i=c%k;w[c]=v[(f*h+j/2)*h+i/2];}v.swap(w);lisse(v,NV[l],2);}a.swap(v);}
static VF moyen(const VF&a,const VF&m,F s){VF u(N),w=m;for(int c=0;c<N;c++)u[c]=a[c]*m[c];flou(u,s);flou(w,s);for(int c=0;c<N;c++)u[c]=w[c]>1e-4f?u[c]/w[c]:a[c];return u;} // moyenne limitée aux mailles m
// --- bruit porté par la sphère, à gradient ; la rugosité H fixe l'amplitude de chaque longueur d'onde
static F gr(int h,F x,F y,F z){h&=15;F u=h<8?x:y,v=h<4?y:h==12||h==14?x:z;return((h&1)?-u:u)+((h&2)?-v:v);}
static int hh(int x,int y,int z,int s){uint32_t h=x*374761393u+y*668265263u+z*2246822519u+s*1274126177u;h=(h^h>>13)*1274126177u;return h^h>>16;}
static F per(V3 p,int s){int a=floorf(p.x),b=floorf(p.y),c=floorf(p.z);F x=p.x-a,y=p.y-b,z=p.z-c,u=x*x*x*(x*(x*6-15)+10),v=y*y*y*(y*(y*6-15)+10),w=z*z*z*(z*(z*6-15)+10);auto g=[&](int i,int j,int k){return gr(hh(a+i,b+j,c+k,s),x-i,y-j,z-k);};
 return mix(mix(mix(g(0,0,0),g(1,0,0),u),mix(g(0,1,0),g(1,1,0),u),v),mix(mix(g(0,0,1),g(1,0,1),u),mix(g(0,1,1),g(1,1,1),u),v),w);}
static F br(V3 p,F l,F H,int o,int s){F k=RT/l,a=1,t=0,q=powf(2,-H);for(int i=0;i<o;i++){t+=a*per(p*k+V3{7.3f*i,3.1f*i,5.7f*i},s+i);k*=2.03f;a*=q;}return t*1.8f;} // l : plus grande longueur d'onde, en km ; écart-type voisin de 0,5
static F alea(int c,int s){return(uint32_t)hh(c,c>>7,s,911)/4294967296.f;}
static F montre(){static auto t=chrono::steady_clock::now();return chrono::duration<F>(chrono::steady_clock::now()-t).count();}
int main(){montre();grilles();const int PW=1440,PH=720,NC=12;VF PL(PW*(size_t)PH*NC);{FILE*f=fopen("out/planete.bin","rb");if(!f||fread(PL.data(),4,PL.size(),f)!=PL.size()){puts("out/planete.bin illisible : lancer ./planete");return 1;}fclose(f);}
 const Niv&G=NV[0];auto vo=[&](int c,int e){return G.v[c*(size_t)8+e];};auto ou=[&](V3 p)->const F*{F la=asinf(cl(p.z,-1,1)),lo=atan2f(p.y,p.x);int x=min(PW-1,int((lo+PI_)/(2*PI_)*PW)),y=min(PH-1,int((PI_/2-la)/PI_*PH));return&PL[(y*(size_t)PW+max(0,x))*NC];};
 // ---- 1. Les champs de la planète, débarrassés de leurs cases de 45 km
 VF Z0(N),AG(N),TH(N),PI(N),OR(N),co(N);vector<uint8_t> pl(N),ro(N);vector<V3> A(N);
 #pragma omp parallel for
 for(int c=0;c<N;c++){V3 p=P[c],q=nrm(p+V3{br(p,620,.8f,6,1),br(p,620,.8f,6,11),br(p,620,.8f,6,21)}*(62/RT)),e=nrm(V3{-p.y,p.x,1e-9f}),n=cr(p,e);const F*r=ou(q);Z0[c]=r[0];AG[c]=max(0.f,r[1]);co[c]=r[1]<0;pl[c]=r[2];TH[c]=r[3];PI[c]=r[4];OR[c]=r[5];A[c]=e*r[7]+n*r[8];const F*s=ou(nrm(p+V3{br(p,160,.6f,5,31),br(p,160,.6f,5,41),br(p,160,.6f,5,51)}*(38/RT)));ro[c]=s[9];}
 // vitesse : une rotation par plaque, retrouvée par moindres carrés
 int id[128],np=0;vector<int> nom;for(int&i:id)i=-1;for(int c=0;c<N;c++)if(id[pl[c]]<0){id[pl[c]]=np++;nom.push_back(pl[c]);}vector<array<D,9>> S(np);vector<array<D,3>> B(np);for(auto&s:S)s.fill(0);for(auto&s:B)s.fill(0);
 for(int y=0;y<PH;y+=2)for(int x=0;x<PW;x+=2){const F*r=&PL[(y*(size_t)PW+x)*NC];int q=id[(int)r[2]];if(q<0)continue;F la=PI_/2-(y+.5f)/PH*PI_,lo=(x+.5f)/PW*2*PI_-PI_;V3 p{cosf(la)*cosf(lo),cosf(la)*sinf(lo),sinf(la)},e{-sinf(lo),cosf(lo),0},n=cr(p,e),v=e*r[10]+n*r[11],b=cr(p,v);D w=cosf(la);S[q][0]+=w*(1-p.x*p.x);S[q][1]-=w*p.x*p.y;S[q][2]-=w*p.x*p.z;S[q][4]+=w*(1-p.y*p.y);S[q][5]-=w*p.y*p.z;S[q][8]+=w*(1-p.z*p.z);B[q][0]+=w*b.x;B[q][1]+=w*b.y;B[q][2]+=w*b.z;}
 vector<V3> OM(np);for(int q=0;q<np;q++){auto&m=S[q];m[0]+=1e-6;m[4]+=1e-6;m[8]+=1e-6;auto&b=B[q];D a=m[0],d=m[4],f=m[8],u=m[1],v=m[2],w=m[5],t=a*(d*f-w*w)-u*(u*f-w*v)+v*(u*w-d*v);OM[q]={F((b[0]*(d*f-w*w)-u*(b[1]*f-w*b[2])+v*(b[1]*w-d*b[2]))/t),F((a*(b[1]*f-w*b[2])-b[0]*(u*f-w*v)+v*(u*b[2]-b[1]*v))/t),F((a*(d*b[2]-b[1]*w)-u*(u*b[2]-b[1]*v)+b[0]*(u*w-d*v))/t)};}
 // plaques et continents : contour lissé sur 40 km, puis redécoupé par un bruit fractal
 {VF m(N,-1);vector<uint8_t> w(N);for(int q=0;q<np;q++){VF t(N);for(int c=0;c<N;c++)t[c]=pl[c]==nom[q];flou(t,42);for(int c=0;c<N;c++)if(t[c]>m[c]){m[c]=t[c];w[c]=q;}}pl.swap(w);}
 VF C=co;flou(C,40);{
  #pragma omp parallel for
  for(int c=0;c<N;c++)co[c]=C[c]+.26f*br(P[c],420,.77f,6,61)>.5f;}
 // îlots de croûte trop petits pour compter
 auto taches=[&](auto dans,auto fin){vector<uint8_t> vu(N);vector<int> L;for(int s=0;s<N;s++){if(vu[s]||!dans(s))continue;L.assign(1,s);vu[s]=1;for(size_t q=0;q<L.size();q++)for(int e=0;e<8;e+=2){int o=vo(L[q],e);if(!vu[o]&&dans(o)){vu[o]=1;L.push_back(o);}}fin(L);}};
 {VF t=co;taches([&](int c){return t[c]>.5f;},[&](vector<int>&L){if(L.size()<260)for(int c:L)co[c]=0;});taches([&](int c){return t[c]<.5f;},[&](vector<int>&L){if(L.size()<1500)for(int c:L)co[c]=1;});}
 VF oc(N);for(int c=0;c<N;c++)oc[c]=1-co[c];
 {VF m(N);for(int c=0;c<N;c++)m[c]=ou(P[c])[1]>=0;VF a=moyen(AG,m,70);VF b=moyen(AG,m,28);for(int c=0;c<N;c++)AG[c]=min(180.f,a[c]<25?b[c]:a[c]);for(F&v:m)v=1-v;for(F&v:Z0)v=max(v,-1500.f);Z0=moyen(Z0,m,48);PI=moyen(PI,m,55);VF j(N);for(int c=0;c<N;c++)j[c]=m[c]>0&&OR[c]>=0?expf(-OR[c]/85):0;OR=moyen(j,m,55);for(F&v:TH)v=max(v,7.f);m.assign(N,0);for(int c=0;c<N;c++)m[c]=ou(P[c])[1]>=0;TH=moyen(TH,m,20);}
 {VF x(N),y(N),z(N);for(int c=0;c<N;c++){x[c]=A[c].x;y[c]=A[c].y;z[c]=A[c].z;}flou(x,75);flou(y,75);flou(z,75);
  #pragma omp parallel for
  for(int c=0;c<N;c++){V3 a=tang({x[c],y[c],z[c]},P[c]),b=tang({br(P[c],3000,1,2,71),br(P[c],3000,1,2,73),br(P[c],3000,1,2,75)},P[c]);F l=len(a);A[c]=nrm(a*(1/max(l,.05f))*sm(.02f,.15f,l)+nrm(b)*(1-sm(.02f,.15f,l)));}} // sans plissement connu, un vieux grain régional
 printf("champs lissés, %d plaques (%.0f s)\n",np,montre());fflush(stdout);
 // ---- 2. Limites de plaque : fosse, dorsale, coulissage. À chaque maille, la plus proche de chaque sorte.
 struct Bo{int c,q;V3 n;F cv,cs;bool cp,cq;F ap,aq;};vector<Bo> BO;VF Ap=AG;flou(Ap,160);
 {vector<VF> I(np);for(int q=0;q<np;q++){I[q].resize(N);for(int c=0;c<N;c++)I[q][c]=pl[c]==q;flou(I[q],75);}
  for(int c=0;c<N;c++){int p=pl[c],q=-1;for(int e=0;e<8&&q<0;e++)if(pl[vo(c,e)]!=p)q=pl[vo(c,e)];if(q<0)continue;V3 g{0,0,0};for(int e=0;e<8;e++){int o=vo(c,e);g=g+(P[o]-P[c])*((I[q][o]-I[p][o])-(I[q][c]-I[p][c]));}g=tang(g,P[c]);if(len(g)<1e-9f)continue;g=nrm(g);V3 v=cr(OM[p],P[c])-cr(OM[q],P[c]);int a=cell(nrm(P[c]-g*(75/RT))),b=cell(nrm(P[c]+g*(75/RT)));BO.push_back({c,q,g,dot(v,g),dot(v,cr(P[c],g)),co[a]>.5f,co[b]>.5f,Ap[cell(nrm(P[c]-g*(150/RT)))],Ap[cell(nrm(P[c]+g*(150/RT)))]});}}
 auto portee=[&](auto bon,F lim,vector<int>&sr,VF&d){sr.assign(N,-1);d.assign(N,1e9f);priority_queue<pair<F,int>,vector<pair<F,int>>,greater<>> T;for(size_t b=0;b<BO.size();b++)if(bon(BO[b])){d[BO[b].c]=0;sr[BO[b].c]=b;T.push({0,BO[b].c});}
  while(!T.empty()){auto[z,c]=T.top();T.pop();if(z>d[c]+1e-4f)continue;for(int e=0;e<8;e++){int o=vo(c,e);if(pl[o]!=pl[c])continue;F q=len(P[o]-P[BO[sr[c]].c])*RT;if(q<d[o]-.01f&&q<lim){d[o]=q;sr[o]=sr[c];T.push({q,o});}}}};
 vector<int> sF,sD,sC;VF dF,dD,dC;portee([](const Bo&b){return b.cv>.7f;},1500,sF,dF);portee([](const Bo&b){return b.cv<-.5f;},3500,sD,dD);portee([](const Bo&b){return fabsf(b.cs)>1.2f&&fabsf(b.cv)<fabsf(b.cs)*1.5f;},500,sC,dC);
 // distance signée au bord du continent (croûte), positive à l'intérieur
 VF BC(N,1e9f);{vector<int> s(N,-1);priority_queue<pair<F,int>,vector<pair<F,int>>,greater<>> T;for(int c=0;c<N;c++)for(int e=0;e<8;e+=2)if(co[vo(c,e)]!=co[c]){BC[c]=0;s[c]=c;T.push({0,c});break;}
  while(!T.empty()){auto[z,c]=T.top();T.pop();if(z>BC[c]+1e-4f)continue;for(int e=0;e<8;e++){int o=vo(c,e);F q=len(P[o]-P[s[c]])*RT;if(q<BC[o]-.01f&&q<1600){BC[o]=q;s[o]=s[c];T.push({q,o});}}}for(int c=0;c<N;c++){BC[c]=min(BC[c],1600.f);if(co[c]<.5f)BC[c]=-BC[c];}}
 printf("limites : %zu mailles (%.0f s)\n",BO.size(),montre());fflush(stdout);
 // ---- 3. Serrage : direction des plis, jeunesse et force
 VF FO(N),DE(N);vector<uint8_t> des(N);
 #pragma omp parallel for
 for(int c=0;c<N;c++){if(sF[c]>=0){const Bo&b=BO[sF[c]];F se=sm(.7f,4.5f,b.cv);bool dessus=co[c]>.5f?!b.cq:(!b.cq&&b.ap<b.aq);des[c]=dessus||(b.cp&&b.cq);F w=se*sm(620,220,dF[c]);FO[c]=se;V3 a=nrm(b.n*(max(b.cv,0.f)+hypotf(b.cv,b.cs))+cr(P[c],b.n)*b.cs);A[c]=nrm(A[c]*((dot(a,A[c])<0?-1:1)*(1-w))+tang(a,P[c])*w);}
  if(sC[c]>=0&&co[c]>.5f)DE[c]=sm(1.2f,4,fabsf(BO[sC[c]].cs))*sm(380,60,dC[c]);}
 // crêtes : un grain étiré en travers du serrage, sur 200 km de part et d'autre
 auto etire=[&](const VF&g,auto dir,F pas,int nb,auto bon){VF r=g;
  #pragma omp parallel for schedule(dynamic,4096)
  for(int c=0;c<N;c++){if(!bon(c))continue;F s=g[c],w=1;for(int k=-1;k<2;k+=2){V3 p=P[c],u=dir(c)*(F)k;for(int t=1;t<=nb;t++){p=nrm(p+u*(pas/RT));int o=cell(p);if(!bon(o))break;V3 v=dir(o);u=nrm(tang(dot(v,u)<0?v*-1:v,p));F q=1-.8f*t/nb;s+=q*g[o];w+=q;}}r[c]=s/powf(w,.60f);}return r;};
 VF G1(N),G2(N);
 #pragma omp parallel for
 for(int c=0;c<N;c++){G1[c]=br(P[c],78,.7f,3,101);G2[c]=br(P[c],38,.7f,2,111);}
 auto axe=[&](int c){return cr(P[c],A[c]);};auto terre=[&](int c){return co[c]>.5f;};VF R1=etire(G1,axe,11,16,terre),R2=etire(G2,axe,10,12,terre);
 VF FZ(N);{VF g(N);
  #pragma omp parallel for
  for(int c=0;c<N;c++)g[c]=br(P[c],420,.5f,4,121);auto dir=[&](int c){return sD[c]<0?A[c]:BO[sD[c]].n;};FZ=etire(g,dir,24,30,[&](int c){return co[c]<.5f&&sD[c]>=0;});for(F&v:FZ)v*=.45f;}
 VF AB(N);{
  #pragma omp parallel for
  for(int c=0;c<N;c++)AB[c]=br(P[c],60,.46f,3,131);AB=etire(AB,[&](int c){return sD[c]<0?A[c]:nrm(cr(P[c],BO[sD[c]].n));},10,8,[&](int c){return co[c]<.5f;});}
 printf("plis et cassures (%.0f s)\n",montre());fflush(stdout);
 // ---- 4. Relief de départ
 VF h(N),UP(N);
 #pragma omp parallel for
 for(int c=0;c<N;c++){const V3 p=P[c];const Bo*f=sF[c]<0?nullptr:&BO[sF[c]];const F d=dF[c],se=FO[c];F z;
  if(co[c]<.5f){ // FOND DES MERS : s'enfonce en vieillissant (Parsons et Sclater 1977), dorsale en tronçons décalés
   F a=AG[c];if(sD[c]>=0){const Bo&b=BO[sD[c]];a=mix(a,min(a,dD[c]/(5*max(1.f,fabsf(b.cv)))+.2f),sm(420,120,dD[c]));a=fabsf(a*(pl[c]<b.q?1:-1)+3.4f*roundf(1.5f*FZ[c])/1.5f*sm(3300,1200,dD[c]));}
   z=a<70?-2550-345*sqrtf(a):-(6050-3000*expf(-a/62.8f));F b=-BC[c],sed=expf(-b/420);z=mix(z,max(z,-4300.f),.75f*sed)+900*expf(-b/130);const F rug=(1-.8f*sed)*(.55f+a/110);
   z+=rug*(75*AB[c]+230*br(p,900,.46f,8,141))+210*br(p,3200,.8f,3,151)+190*sm(.8f,1.3f,fabsf(FZ[c]))*sm(3300,1500,dD[c])*(FZ[c]>0?1:-1);
   if(a<9)z-=450*expf(-a*a/.7f)*sm(.8f,.2f,fabsf(z+2600)/1500);                        // fossé au sommet de la dorsale
   F e=max(0.f,TH[c]-7.6f);z+=min(5200.f,560*e)*(.75f+.8f*br(p,110,.6f,4,161));           // points chauds, plateaux et arcs déjà bâtis
   F m=br(p,95,.5f,2,171);z+=2300*powf(max(0.f,m-1.22f)/.30f,1.4f)*sm(0,30,a);           // monts sous-marins
   if(f&&des[c]){z=mix(z,-3400.f,.5f*se*sm(600,150,d))+se*2500*expf(-powf((d-185)/52,2));}
  }else{ // CONTINENT : épaisseur de croûte, bombements lents, puis chaînes
   F m=Z0[c]/1000,j=OR[c];z=(m<0?210*m:430*m+300*m*m*(.45f+.55f*max(j,sm(0,3,m))))+130*sm(120,420,BC[c]);z+=290*br(p,3400,.9f,4,181);
   if(f){F w=se*(f->cq?0:1)*expf(-powf(max(0.f,fabsf(d-235)-55)/(110+60*se),2));z=max(z,z*.3f+3800*w);}
   F force=max({j*sm(.5f,6,PI[c]),f?se*sm(560,140,d)*(des[c]?1:.35f):0,.8f*DE[c],.30f*sm(1,10,PI[c])}),zz=max(0.f,z);
   z+=(70+.21f*zz)*force*(1.35f*R1[c]+.62f*R2[c])+230*force*max(0.f,R1[c]);               // rides parallèles
   z+=(190+.13f*zz)*br(p,1300,.62f,9,191)*(1+.8f*br(p,2100,.7f,2,201));                    // rugosité générale, inégale d'un pays à l'autre
   if(sD[c]>=0&&dD[c]<330){const Bo&b=BO[sD[c]];if(b.cp){F r=sm(-.5f,-2.2f,b.cv),t=dD[c]+22*br(p,150,.7f,4,211);z+=r*(1050*expf(-powf((t-85)/45,2))-(1100+.5f*zz)*sm(52,30,t));}}
   // marge : talus, plateau continental, puis le pays ; largeur selon que la bordure est calme ou au-dessus d'une fosse
   F s=BC[c]+42*br(p,520,.77f,7,221),act=f?sm(330,150,d)*sm(.7f,2,f->cv):0,W=mix(105.f,34.f,act)*(1+.9f*br(p,1500,.6f,3,231)),T=46;W=max(W,14.f);
   if(s<T+2.6f*W){F pf=s<T?mix(-2700.f,-150.f,sm(0,1,s/T)):mix(-150.f,-18.f,cl((s-T)/W,0,1)),t=sm(T+.35f*W,T+2.2f*W,s);z=mix(pf+cl(z,-150,1500)*.10f*sm(0,T,s),z,t)+190*t*(1-t)*4*br(p,420,.77f,8,241);}
  }
  if(f){F t=d;if(!des[c]){z-=se*3100*expf(-powf(t/42,2))*(co[c]<.5f?1:.35f);z+=se*330*expf(-powf((t-140)/55,2))*(co[c]<.5f);}else if(!(f->cp&&f->cq))z-=se*2300*expf(-powf(t/36,2));} // fosse et bombement qui la précède
  h[c]=z;}
 // volcans d'arc et de point chaud : alignés, un tous les 70 km environ ; un volcan de 10 km de rayon tient en une ou deux mailles
 {VF t(N);for(int c=0;c<N;c++){F w=0;if(sF[c]>=0&&des[c]&&!BO[sF[c]].cq)w=FO[c]*expf(-powf((dF[c]-190)/26,2))*(co[c]>.5f?.8f:1);if(co[c]<.5f&&TH[c]>8.6f)w=max(w,.55f*sm(8.6f,11,TH[c]));if(w>.1f&&alea(c,5)<.030f*w){F g=mix(1100,4300,powf(alea(c,6),1.3f))*(co[c]>.5f?.75f:1);t[c]=max(t[c],g);ro[c]=10;for(int e=0;e<8;e++){int o=vo(c,e);t[o]=max(t[o],g*(e&1?.48f:.60f));ro[o]=10;}}}lisse(t,G,1);for(int c=0;c<N;c++)h[c]+=t[c]*(co[c]>.5f?1:1.25f);}
 // bassins d'avant-pays : la plaque plie sous le poids de la chaîne
 {VF a(N);for(int c=0;c<N;c++)a[c]=max(0.f,h[c]-1000)*co[c];VF b=a;flou(b,170);flou(a,45);for(int c=0;c<N;c++)if(co[c]>.5f&&BC[c]>60)h[c]-=.55f*max(0.f,b[c]-a[c])*sm(1800,700,h[c]);}
 // niveau marin : sur Terre, 28 % de la croûte continentale est sous l'eau
 VF ar(N);double tot=0;for(int c=0;c<N;c++){int i=c%K,j=c%(K*K)/K;D u=tan(((i+.5)/K*2-1)*M_PI/4),v=tan(((j+.5)/K*2-1)*M_PI/4),r=1+u*u+v*v;ar[c]=(1+u*u)*(1+v*v)/pow(r,1.5)*pow(M_PI/2/K,2)*RT*RT;tot+=ar[c];}
 auto niveau=[&](F part){vector<pair<F,F>> q;double s=0,u=0;for(int c=0;c<N;c++)if(co[c]>.5f){q.push_back({h[c],ar[c]});s+=ar[c];}sort(q.begin(),q.end());F m=0;for(auto&e:q){m=e.first;u+=e.second;if(u>part*s)break;}for(F&v:h)v-=m;return m;};printf("mer relevée de %.0f m\n",niveau(.27f));
 // ---- 5. Climat : vents par ceintures, humidité prise à la mer, pluie sur les versants au vent, désert derrière
 const Niv&M=NV[2];const int km=M.k;VF hc(M.n),mo(M.n,.5f),ra(M.n),tp(M.n),bd(M.n);vector<int> am(M.n*(size_t)3);vector<V3> pc(M.n);VF mont(M.n);
 for(int c=0;c<M.n;c++){int f=c/(km*km),j=c%(km*km)/km,i=c%km;F s=0;for(int v=0;v<4;v++)for(int u=0;u<4;u++)s+=max(0.f,h[((size_t)f*K+4*j+v)*K+4*i+u]);hc[c]=s/16;pc[c]=dirc(f,i,j,km);}
 #pragma omp parallel for
 for(int c=0;c<M.n;c++){V3 p=pc[c],e=nrm(V3{-p.y,p.x,1e-9f}),n=cr(p,e);F la=fabsf(asinf(p.z))*57.3f+5*br(p,5000,.8f,2,251),sg=p.z<0?-1:1,ve=la<28?-1:la<62?1:-.7f,vn_=(la<28?-.45f:la<62?.35f:-.3f)*sg;V3 w=nrm(e*ve+n*vn_+(e*br(p,2500,.7f,3,261)+n*br(p,2500,.7f,3,271))*.5f);for(int k=0;k<3;k++)am[c*(size_t)3+k]=cell(nrm(p-w*((k+1)*(k>1?1.5f:1)*39/RT)),km);mont[c]=max(0.f,hc[c]-hc[am[c*(size_t)3]]);tp[c]=cl(27.5f-44*powf(fabsf(p.z),3.2f)-.0062f*hc[c],-50,29);bd[c]=.10f+1.1f*expf(-powf(la/12,2))+.70f*expf(-powf((la-52)/15,2));}
 {VF t(M.n);for(int it=0;it<320;it++){
  #pragma omp parallel for
  for(int c=0;c<M.n;c++){F m=.7f*mo[am[c*(size_t)3]]+.2f*mo[am[c*(size_t)3+1]]+.1f*mo[M.v[c*(size_t)8+(it*2)%8]],sat=expf(.045f*(tp[c]-20));if(hc[c]<1)m+=(sat-m)*.12f;F r=min(m*.6f,m*(.030f*bd[c]+.00055f*mont[c])+max(0.f,m-sat)*.5f);t[c]=m-r;ra[c]=r;}t.swap(mo);}lisse(ra,M,3);for(F&v:ra)v=cl(v*56,.012f,7);}
 VF PU(N),TP(N);for(int c=0;c<N;c++){int f=c/(K*K),j=c%(K*K)/K,i=c%K,o=(f*km+j/4)*km+i/4;PU[c]=ra[o];TP[c]=tp[o]+.0062f*hc[o];}lisse(PU,G,8);lisse(TP,G,8); // TP : ramenée au niveau de la mer
 {double a=0,b=0;for(int c=0;c<N;c++)if(h[c]>0){a+=ar[c];b+=ar[c]*PU[c];}printf("climat : %.2f m de pluie par an sur les terres (%.0f s)\n",b/a,montre());};fflush(stdout);
 // ---- 6. Fleuves et érosion, lente sur les vieux pays, cent fois plus rapide en montagne : la chaîne remonte à mesure qu'on l'allège ; les derniers pas se font mer basse (-120 m), puis la mer remonte dans les vallées
 VF h1=h,fi(N),Q(N);vector<int> rec(N),ord;const F KR[12]={.55f,.75f,1.9f,1.f,1.6f,1.5f,2.2f,1.5f,1.6f,.8f,.9f,.45f};
 auto coule=[&](int tour,F mer){ord.clear();vector<uint8_t> vu(N);priority_queue<pair<F,int>,vector<pair<F,int>>,greater<>> T;for(int c=0;c<N;c++)if(h[c]<=mer){vu[c]=1;fi[c]=h[c];rec[c]=c;bool b=false;for(int e=0;e<8;e++)b|=h[vo(c,e)]>mer;if(b)T.push({mer,c});}
  while(!T.empty()){auto[z,c]=T.top();T.pop();if(rec[c]!=c)ord.push_back(c);for(int e=0;e<8;e++){int o=vo(c,e);if(vu[o])continue;vu[o]=1;rec[o]=c;fi[o]=max(h[o],z+.02f);T.push({fi[o],o});}}
  #pragma omp parallel for
  for(size_t q=0;q<ord.size();q++){int c=ord[q],r=rec[c];F b=0;for(int e=0;e<8;e++){int o=vo(c,e);F s=(fi[c]-max(mer,fi[o]))/(e&1?1.414f:1)*(.70f+.60f*alea(c*8+e,tour));if(s>b&&fi[o]<fi[c]){b=s;r=o;}}rec[c]=r;}
  fill(Q.begin(),Q.end(),0.f);for(size_t q=ord.size();q--;){int c=ord[q];Q[c]+=PU[c]*ar[c]*1e6f*.5f;if(rec[c]!=c)Q[rec[c]]+=Q[c];}}; // la moitié de la pluie environ repart en vapeur
 const int TT=30;for(int t=0;t<TT;t++){const F mer=t>=TT-6?-120:0;coule(t,mer);for(int c:ord){int r=rec[c];F L=len(P[c]-P[r])*RT*1e3f+1,E=4.6e-6f*KR[min<int>(ro[c],11)]*2e5f*sqrtf(Q[c])/L*(mer<0?.45f:1)*mix(mer<0?.45f:.10f,1,sm(350,1700,h1[c])),hr=max(mer,h[r]);if(fi[c]>h[c])h[c]=mix(h[c],fi[c],.5f);h[c]=(h[c]+E*hr)/(1+E);h[c]=min(max(h[c],hr+.05f),hr+.11f*L);}
  {const VF o=h;
   #pragma omp parallel for
   for(int c=0;c<N;c++)if(o[c]>mer){F s=0;for(int e=0;e<8;e+=2)s+=max(mer,o[vo(c,e)]);h[c]+=.16f*(.25f*s-o[c]);}}
  if(t<TT-6){VF e(N);for(int c=0;c<N;c++)e[c]=h1[c]>0?max(0.f,h1[c]-h[c]):0;flou(e,60);for(int c=0;c<N;c++)if(h1[c]>150)h[c]=min(h[c]+.80f*e[c]*sm(150,800,h1[c]),h1[c]*1.12f+300);}}
 // glaciers des âges froids : ils surcreusent les vallées des côtes montagneuses (fjords) et rabotent les sommets loin au-dessus des neiges
 for(int c:ord){F fr=sm(9,1,TP[c]);if(fr<=0||h[c]>1400)continue;F raide=0;for(int e=0;e<8;e++)raide=max(raide,h[vo(c,e)]-h[c]);h[c]-=fr*sm(180,900,raide)*sm(4e9f,6e10f,Q[c])*620;}
 for(int c=0;c<N;c++){F nei=(TP[c]+4)/.0062f+1700;if(h[c]>nei)h[c]=nei+(h[c]-nei)*.38f;if(h[c]>6000)h[c]=6000+2600*tanhf((h[c]-6000)/3600);}
 niveau(.28f);
 // miettes : une île ou une lagune d'une maille ou deux n'a pas de sens à 10 km, sauf les volcans
 taches([&](int c){return h[c]>0;},[&](vector<int>&L){if(L.size()<9){bool v=false;for(int c:L)v|=ro[c]==10;if(!v)for(int c:L)h[c]=-15;}});taches([&](int c){return h[c]<=0;},[&](vector<int>&L){if(L.size()<14)for(int c:L)h[c]=5;});
 coule(99,0); // deltas : les grands fleuves avancent sur la mer peu profonde
 {VF a=h;for(int c:ord){int r=rec[c];if(h[r]>0||Q[c]<1.2e11f||h[r]<-500)continue;F R=min(150.f,17*powf(Q[c]/1.2e11f,.38f));vector<int> L{r};vector<uint8_t> vu;unordered_set<int> s{r};for(size_t q=0;q<L.size()&&L.size()<900;q++){int k=L[q];F d=len(P[k]-P[r])*RT/R*(1+.6f*br(P[k],110,.7f,3,281));if(d<1&&h[k]<=0&&h[k]>-500)a[k]=max(a[k],mix(8,-45,d*d*1.3f));if(d<1)for(int e=0;e<8;e+=2){int o=vo(k,e);if(s.insert(o).second)L.push_back(o);}}}h=a;}
 // lacs : cuvettes laissées par les glaces, fossés d'effondrement
 VF LA(N,-1e9f);for(int c=0;c<N;c++)if(h[c]>4){F g=sm(8,0,TP[c])*sm(1000,300,h[c]);h[c]=max(2.f,h[c]-g*260*max(0.f,br(P[c],150,.6f,4,291)-.52f));}coule(100,0);for(int c=0;c<N;c++)if(h[c]>0&&fi[c]-h[c]>9&&PU[c]>.18f)LA[c]=fi[c];
 for(F v:h)if(!isfinite(v)){puts("altitude invalide");return 1;}
 double te=0,al=0;F so=0,fo=0,fl=0;int nl=0;for(int c=0;c<N;c++){if(h[c]>0){te+=ar[c];al+=ar[c]*h[c];}so=max(so,h[c]);fo=min(fo,h[c]);fl=max(fl,Q[c]);nl+=LA[c]>-1e8f;}
 printf("terres %.1f %%, moyenne %.0f m, sommet %.0f m, fosse %.0f m, plus grand fleuve %.0f m3/s, lacs %.2f M km2 (%.0f s)\n",te/tot*100,al/te,so,fo,fl/3.156e7,nl*96e-6,montre());
 // sortie : latitude-longitude, 1/12 de degré (9 km). Altitude lue entre mailles ; le reste, maille la plus proche.
 const int H=2160,W=2*H;VF o(W*(size_t)H*9);
 #pragma omp parallel for
 for(int y=0;y<H;y++)for(int x=0;x<W;x++){F la=PI_/2-(y+.5f)/H*PI_,lo=(x+.5f)/W*2*PI_-PI_;V3 p{cosf(la)*cosf(lo),cosf(la)*sinf(lo),sinf(la)};int c=cell(p);F s=0,w=0;for(int e=-1;e<8;e++){int q=e<0?c:vo(c,e);F d=len(P[q]-p)*RT/9.8f,g=max(0.f,1.25f-d);g*=g;s+=g*h[q];w+=g;}size_t k=y*(size_t)W+x,n=W*(size_t)H;const bool eau=h[c]<=0;F z=s/w;z=eau?min(z,-1.f):max(z,1.f);
  F v[9]={z,LA[c],Q[c]/3.156e7f,PU[c],(F)ro[c],TP[c],(F)nom[pl[c]],co[c]>.5f?-1:AG[c],0};if(sF[c]>=0&&dF[c]<9)v[8]=1;else if(sD[c]>=0&&dD[c]<9)v[8]=2;else if(sC[c]>=0&&dC[c]<9)v[8]=3;for(int f=0;f<9;f++)o[f*n+k]=v[f];}
 FILE*f=fopen("out/terre.bin","wb");if(!f||fwrite(o.data(),4,o.size(),f)!=o.size()){puts("écriture impossible : out/terre.bin");return 1;}fclose(f); // altitude, lac, débit (m3/s), pluie (m/an), roche, température au niveau de la mer, plaque, âge du fond (-1 : continent), limite (1 fosse 2 dorsale 3 coulissage)
 printf("total %.0f s\n",montre());}
