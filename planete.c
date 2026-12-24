// Atmosphere de toute la planete, en grandes mailles. Volumes finis sur une sphere : ce qui sort d'une maille entre dans sa voisine,
// donc l'air et l'eau se conservent exactement. Le vent est un vecteur 3D tangent : aucun pole, aucune couture.
// Couches sigma (part de la pression au sol), k = 0 en bas. Q : 0 temperature potentielle, 1 vapeur, 2 a 4 vent x y z.
#include <math.h>
#include <stdlib.h>
#include <string.h>
#define PAR _Pragma("omp parallel for schedule(static)")
static const double RD=287, CP=1005, G=9.81, LV=2.5e6, P0=1e5, KAPPA=287./1005, SB=5.67e-8;

typedef struct { int C,E,K; const int*ab,*loin; const double*nl; const int*cote; const double*aire,*r,*phis,*sig; double omega; } Grille;
// ab : 2 mailles par arete ; loin : la suivante de chaque cote ; nl : normale de a vers b x longueur ; cote : 4 aretes par maille

static double qsat(double T,double p){ double e=610.94*exp(17.625*(T-273.15)/(T-30.11)); e=fmin(e,.5*p); return .622*e/(p-.378*e); }
static inline double pente(double a,double b){ return a*b>0?2*a*b/(a+b):0; }     // van Leer : ne cree ni maximum ni eau negative

// Une etape de Runge-Kutta : (ps*Q) = depart + dt * tendances(ici)
static void etape(const Grille*g,double dt,const double*ps0,const double*Q0,const double*ps,const double*Q,double*psn,double*Qn,double*F,double*fl,double*W){
  int C=g->C,E=g->E,K=g->K; const double*s=g->sig; long N=(long)C*K; const double*V=Q+2*N; double*T=W+C,*Phi=T+N,*lp=Phi+N, X[64],A[64],B[64];
  for(int k=0;k<K;k++){ double p=.5*(s[k]+s[k+1]); X[k]=pow(p,KAPPA); A[k]=RD*log(s[k]/p); B[k]=k<K-1?RD*log(s[k]/s[k+1]):0; }
  PAR for(int c=0;c<C;c++){ lp[c]=log(ps[c]); W[c]=exp(KAPPA*(lp[c]-log(P0))); }
  PAR for(int c=0;c<C;c++){ double h=g->phis[c]; for(int k=0;k<K;k++){ double t=Q[k*(long)C+c]*X[k]*W[c]; T[k*(long)C+c]=t; Phi[k*(long)C+c]=h+A[k]*t; h+=B[k]*t; } }
  PAR for(int k=0;k<K;k++){ long o=(long)k*C; double ds=s[k]-s[k+1];
    for(int e=0;e<E;e++){ int a=g->ab[2*e],b=g->ab[2*e+1]; const double*n=g->nl+3*e; double u=0,l=0; for(int d=0;d<3;d++){ u+=.5*(ps[a]*V[d*N+o+a]+ps[b]*V[d*N+o+b])*n[d]; l+=n[d]*n[d]; }
      double m=.5*(ps[a]+ps[b]), saut=ps[b]-ps[a]+m*(g->phis[b]-g->phis[a])/(RD*270);      // hors montagnes : evite le damier de pression
      double f=ds*(u-.04*300*sqrt(l)*saut); F[(long)k*E+e]=f;
      int am=g->loin[2*e], bm=g->loin[2*e+1];
      for(int q=0;q<5;q++){ const double*x=Q+q*N+o; fl[((long)q*K+k)*E+e]=f*(f>0?x[a]+.5*pente(x[a]-x[am],x[b]-x[a]):x[b]-.5*pente(x[bm]-x[b],x[b]-x[a])); } } }
  PAR for(int c=0;c<C;c++){ double D[64],tot=0,cumul=0; const int*q4=g->cote+4*c;
    for(int k=0;k<K;k++){ D[k]=0; for(int j=0;j<4;j++){ int e=q4[j]; D[k]+=(g->ab[2*e]==c?1:-1)*F[(long)k*E+e]; } D[k]/=g->aire[c]; tot+=D[k]; }
    psn[c]=ps0[c]-dt*tot; double w[65]; w[0]=0;                                         // w : air qui monte a travers le bas de la couche k
    for(int k=0;k<K;k++){ cumul+=D[k]; w[k+1]=-(cumul-(1-s[k+1])*tot); } w[K]=0;
    for(int q=0;q<5;q++) for(int k=0;k<K;k++){ double ds=s[k]-s[k+1],t=0,x=Q[q*N+(long)k*C+c]; for(int j=0;j<4;j++){ int e=q4[j]; t+=(g->ab[2*e]==c?1:-1)*fl[((long)q*K+k)*E+e]; }
      double bas=k?w[k]*(w[k]>0?Q[q*N+(long)(k-1)*C+c]:x):0, haut=k<K-1?w[k+1]*(w[k+1]>0?x:Q[q*N+(long)(k+1)*C+c]):0;
      Qn[q*N+(long)k*C+c]=ps0[c]*Q0[q*N+(long)k*C+c]-dt*(t/g->aire[c]+(haut-bas))/ds; }
    const double*r=g->r+3*c; double f=2*g->omega*r[2];
    for(int k=0;k<K;k++){ long o=(long)k*C+c; double P[3]={0,0,0};
      for(int j=0;j<4;j++){ int e=q4[j],a=g->ab[2*e],b=g->ab[2*e+1]; long i=(long)k*C; double x=Phi[i+b]-Phi[i+a]+RD*.5*(T[i+a]+T[i+b])*(lp[b]-lp[a]); for(int d=0;d<3;d++) P[d]+=.5*x*g->nl[3*e+d]; }
      double v[3]={V[o],V[N+o],V[2*N+o]}, rv[3]={r[1]*v[2]-r[2]*v[1],r[2]*v[0]-r[0]*v[2],r[0]*v[1]-r[1]*v[0]}, z=0, amorti=k>=K-2?dt/86400*3:0;
      for(int d=0;d<3;d++){ double*x=Qn+(2+d)*N+o; *x+=-dt*ps[c]*(P[d]/g->aire[c]+f*rv[d])-amorti*ps[c]*v[d]; }
      for(int d=0;d<3;d++) z+=Qn[(2+d)*N+o]*r[d]; for(int d=0;d<3;d++) Qn[(2+d)*N+o]=(Qn[(2+d)*N+o]-z*r[d])/psn[c]; Qn[o]/=psn[c]; Qn[N+o]/=psn[c]; } }
}

void avance(const Grille*g,double dt,int fois,double*ps,double*Q){
  int C=g->C,E=g->E,K=g->K; long N=(long)C*K; double*p1=malloc(sizeof(double)*(13*N+4L*C+6L*E*K)),*Q1=p1+C,*p0=Q1+5*N,*Q2=p0+C,*Z=Q2+5*N,*F=Z+3*N+2*C;
  for(int i=0;i<fois;i++){
    memcpy(p0,ps,C*sizeof(double)); memcpy(Q2,Q,5*N*sizeof(double));
    etape(g,dt/3,p0,Q2,p0,Q2,p1,Q1,F,F+(long)E*K,Z); etape(g,dt/2,p0,Q2,p1,Q1,ps,Q,F,F+(long)E*K,Z);
    memcpy(p1,ps,C*sizeof(double)); memcpy(Q1,Q,5*N*sizeof(double)); etape(g,dt,p0,Q2,p1,Q1,ps,Q,F,F+(long)E*K,Z);
  }
  free(p1);
}

// Ce qui se passe dans chaque colonne : soleil, rayonnement, echanges avec le sol, convection, pluie. L'eau ne fait que changer de place.
// terre : 1 ou 0. Ts : temperature du sol ou de la mer. sol : eau du sol (kg/m2) ; mer : gain de la mer (kg/m2). cosz : hauteur du soleil. couvert : part de nuages.
// pluie, evap : cumuls en kg/m2, remis a zero par l'appelant.
void colonnes(const Grille*g,double dt,double*ps,double*Q,const double*cosz,const double*terre,double*Ts,double*sol,double*mer,double*couvert,double*pluie,double*evap){
  int C=g->C,K=g->K; long N=(long)C*K; const double*s=g->sig; double ruisselle=0,mers=0;
  PAR for(int c=0;c<C;c++){
    double T[64],q[64],m[64],p[64],pi[64],z[64],h=0,bas=0,P=0;
    for(int k=0;k<K;k++){ long o=(long)k*C+c; p[k]=.5*(s[k]+s[k+1])*ps[c]; pi[k]=pow(p[k]/P0,KAPPA); T[k]=Q[o]*pi[k]; q[k]=Q[N+o]; m[k]=(s[k]-s[k+1])*ps[c]/G; z[k]=h+RD*T[k]/G*log(s[k]*ps[c]/p[k]); h+=k<K-1?RD*T[k]/G*log(s[k]/s[k+1]):0; }
    for(int k=0;k<K;k++) if(q[k]<0){ if(k<K-1) q[k+1]+=q[k]*m[k]/m[k+1]; else bas=q[k]*m[k]; q[k]=0; }             // un creux d'arrondi est comble par la couche du dessus, puis par le sol
    // Rayonnement : ciel gris, l'effet de serre vient surtout de la vapeur (Frierson 2006, epaisseur liee ici a la vapeur)
    double B[64],e_[64],mont,desc=0,D[65],U[65],nu=couvert[c],eau=0; for(int k=K-1;k>=0;k--){ eau+=q[k]*m[k]; e_[k]=1-exp(-(.10*(s[k]-s[k+1])*3+.085*q[k]*m[k]+(k>0&&k<K-3?.35*nu*(s[k]-s[k+1])*3:0))); B[k]=SB*T[k]*T[k]*T[k]*T[k]; }
    D[K]=0; for(int k=K-1;k>=0;k--) D[k]=D[k+1]*(1-e_[k])+B[k]*e_[k]; desc=D[0]; mont=SB*pow(Ts[c],4); U[0]=mont; for(int k=0;k<K;k++) U[k+1]=U[k]*(1-e_[k])+B[k]*e_[k];
    double S=1361*fmax(cosz[c],0), alb=terre[c]>.5?(Ts[c]<268?.5:.22):(Ts[c]<270?.45:.08), net=S*(1-.42*nu)*.76*(1-alb), chauffe=S*.18;
    for(int k=0;k<K;k++) T[k]+=dt/(m[k]*CP)*(U[k]-U[k+1]+D[k+1]-D[k]+chauffe*(s[k]-s[k+1]));
    // Echanges avec le sol
    double v2=0; for(int d=0;d<3;d++){ double v=Q[(2+d)*N+c]; v2+=v*v; } double V=sqrt(v2+9), Ta=T[0]+G/CP*z[0], ro=p[0]/(RD*T[0]), Ch=(Ts[c]>Ta?1.5e-3:.6e-3)*(terre[c]>.5?1.6:1);
    double H=ro*CP*Ch*V*(Ts[c]-Ta), dispo=terre[c]>.5?fmin(sol[c]/75,1):1, E=ro*Ch*V*(qsat(Ts[c],ps[c])*(terre[c]>.5?1:.98)-q[0]); if(E>0) E*=dispo; E=fmax(E,-.2*q[0]*m[0]/dt); if(terre[c]>.5) E=fmin(E,sol[c]/dt);
    T[0]+=H*dt/(m[0]*CP); q[0]+=E*dt/m[0]; evap[c]+=E*dt; if(terre[c]>.5) sol[c]-=E*dt; else mer[c]-=E*dt;
    double cap=terre[c]>.5?4e5:1.2e8; Ts[c]+=dt/cap*(net+desc-SB*pow(Ts[c],4)-H-LV*E)/(1+dt/cap*(4*SB*pow(Ts[c],3)+ro*CP*Ch*V));
    double fr=1/(1+dt*ro*(terre[c]>.5?4e-3:1.3e-3)*V/m[0]);
    // Melange pres du sol, puis partout ou l'air est instable
    for(int d=0;d<3;d++) Q[(2+d)*N+c]*=fr;
    for(int k=0;k<K-1;k++){ long o=(long)k*C+c; double dz=z[k+1]-z[k], a=T[k]+G/CP*z[k], b=T[k+1]+G/CP*z[k+1], kz=a>b?80:Ts[c]>Ta&&b<T[0]+G/CP*z[0]+1.2?50:z[k]<600?4:.5, M=fmin(ro*kz/dz*dt,.45*fmin(m[k],m[k+1]));
      double x=M*(a-b); T[k]-=x/m[k]; T[k+1]+=x/m[k+1]; x=M*(q[k]-q[k+1]); q[k]-=x/m[k]; q[k+1]+=x/m[k+1];
      for(int d=0;d<3;d++){ double*v=Q+(2+d)*N; x=M*(v[o]-v[o+C]); v[o]-=x/m[k]; v[o+C]+=x/m[k+1]; } }
    // Convection profonde : l'air du bas monte tant qu'il est plus chaud que son voisin sature, pleut en route, et l'air autour redescend
    double hb=.5*(CP*T[0]+G*z[0]+LV*q[0]+CP*T[1]+G*z[1]+LV*q[1]), qb=.5*(q[0]+q[1]), qu[64], actif=0; int top=0;
    for(int k=2;k<K-1;k++){ double hs=CP*T[k]+G*z[k]+LV*qsat(T[k],p[k]); if(hb>hs+300) top=k; else if(k>top+1&&k>3) break; }
    if(top>2){
      double M=(m[0]+m[1])*fmin(dt/7200,.2), qn[64],sn[64]; actif=1; qu[1]=qb;
      for(int k=2;k<=top;k++){ double t=T[k]; for(int n=0;n<5;n++){ double qs=qsat(t,p[k]); int f=qs<qu[k-1]; t-=(CP*t+G*z[k]+LV*(f?qs:qu[k-1])-hb)/(CP+(f?LV*qs*4283/((t-30)*(t-30)):0)); } qu[k]=fmin(qsat(t,p[k]),qu[k-1]); }
      for(int k=0;k<=top;k++){ qn[k]=q[k]; sn[k]=CP*T[k]+G*z[k]; }
      for(int k=0;k<2;k++){ q[k]+=.5*M*(qn[2]-qn[k])/m[k]; T[k]+=.5*M*(sn[2]-sn[k])/(CP*m[k]); }                      // l'air du bas part, celui du dessus prend sa place
      for(int k=2;k<=top;k++){ double x=k<top?qn[k+1]:qu[top], y=k<top?sn[k+1]:hb-LV*qu[top], c_=M*(qu[k-1]-qu[k]), r_=.15*c_;    // r_ : pluie evaporee en chemin
        q[k]+=(M*(x-qn[k])+r_)/m[k]; T[k]+=(M*(y-sn[k])-LV*r_)/(CP*m[k]); P+=c_-r_; }
    }
    // Nuages en nappe : l'air sature pleut. En altitude les cristaux tombent et assechent l'air avant qu'il soit sature partout
    double nua=0; for(int k=K-1;k>=0;k--){ double qs=qsat(T[k],p[k])*(.98-.33*fmin(fmax((258-T[k])/25,0),1)), rh=q[k]/qs, x=q[k]-qs; if(x>0){ x/=1+LV/CP*qs*4283/((T[k]-30)*(T[k]-30)); q[k]-=x; T[k]+=LV/CP*x; P+=x*m[k]; }
      else if(P>0&&rh<.8){ x=fmin(.10*P,.3*(.8*qs-q[k])*m[k]); q[k]+=x/m[k]; T[k]-=LV*x/(CP*m[k]); P-=x; }              // une partie de la pluie s'evapore dans l'air sec
      if(k>0&&k<K-2){ double f=fmin(fmax((rh-.72)/.28,0),1); f*=f; nua=1-(1-nua)*(1-f*(p[k]>45000?.6:.25)); } }
    couvert[c]+=(fmin(nua+.3*actif,1)-couvert[c])*fmin(dt/3600,1); P+=bas; pluie[c]+=P; if(terre[c]>.5) sol[c]+=P; else mer[c]+=P;
    for(int k=0;k<K;k++){ long o=(long)k*C+c; Q[o]=T[k]/pi[k]; Q[N+o]=q[k]; }
  }
  // Le sol sature deborde vers la mer. La pression au sol ne compte que l'air sec : l'eau en l'air est suivie a part
  for(int c=0;c<C;c++) if(terre[c]>.5){ if(sol[c]>150){ ruisselle+=(sol[c]-150)*g->aire[c]; sol[c]=150; } } else mers+=g->aire[c];
  if(mers>0) for(int c=0;c<C;c++) if(terre[c]<=.5) mer[c]+=ruisselle/mers;
}
