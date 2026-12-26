// Atmosphere de toute la planete, en grandes mailles. Volumes finis sur une sphere : ce qui sort d'une maille entre dans sa voisine,
// donc l'air et l'eau se conservent exactement. Le vent est un vecteur 3D tangent : aucun pole, aucune couture.
// Couches sigma (part de la pression au sol), k = 0 en bas. Q : 0 temperature potentielle, 1 vapeur, 2 a 4 vent x y z.
#include <math.h>
#include <stdlib.h>
#include <string.h>
#define PAR _Pragma("omp parallel for schedule(static)")
#define BL 256
#define VITE _Pragma("GCC ivdep")                                                        // les tableaux ecrits ne chevauchent pas les tableaux lus
static const double RD=287, CP=1005, G=9.81, LV=2.5e6, P0=1e5, KAPPA=287./1005, SB=5.67e-8;

// Nuages bas, moyens, hauts. ALBEDO : part du soleil qu'un ciel couvert renvoie. SEUIL : humidite ou les premiers apparaissent dans une grande maille. SATURE : humidite moyenne ou elle se met a pleuvoir
// SERRE : epaisseur, pour la chaleur, d'un nuage de toute la hauteur. Regles pour que la planete prenne et rende 240 W/m2 vers 14 degC, comme la Terre, sous 60 % de nuages
static const double ALBEDO[3]={.4,.3,.1}, SEUIL[3]={.7,.7,.6}, SATURE=.94, SERRE=5;

typedef struct { int C,E,K; const int*ab,*loin; const double*nl; const int*cote; const double*aire,*r,*phis,*sig; double omega; } Grille;
// ab : 2 mailles par arete ; loin : la suivante de chaque cote ; nl : normale de a vers b x longueur ; cote : 4 aretes par maille

static double qsat(double T,double p){ double e=610.94*exp(17.625*(T-273.15)/(T-30.11)); e=fmin(e,.5*p); return .622*e/(p-.378*e); }
static inline double pente(double a,double b){ return a*b>0?2*a*b/(a+b):0; }     // van Leer : ne cree ni maximum ni eau negative

// Une etape de Runge-Kutta : (ps*Q) = depart + dt * tendances(ici)
static void etape(const Grille*g,double dt,const double*ps0,const double*Q0,const double*ps,const double*Q,double*psn,double*Qn,double*F,double*fl,double*W,const double*sg,const double*lg){
  int C=g->C,E=g->E,K=g->K; const double*s=g->sig; long N=(long)C*K; const double*V=Q+2*N; double*T=W+C,*Phi=T+N,*lp=Phi+N, X[64],A[64],B[64];
  for(int k=0;k<K;k++){ double p=.5*(s[k]+s[k+1]); X[k]=pow(p,KAPPA); A[k]=RD*log(s[k]/p); B[k]=k<K-1?RD*log(s[k]/s[k+1]):0; }
  PAR for(int c=0;c<C;c++){ lp[c]=log(ps[c]); W[c]=exp(KAPPA*(lp[c]-log(P0))); }
  PAR for(int c=0;c<C;c++){ double h=g->phis[c]; for(int k=0;k<K;k++){ double t=Q[k*(long)C+c]*X[k]*W[c]; T[k*(long)C+c]=t; Phi[k*(long)C+c]=h+A[k]*t; h+=B[k]*t; } }
  // Boucles rangees par couche, et par paquets de mailles : le processeur en traite plusieurs a la fois
  PAR for(int k=0;k<K;k++){ long o=(long)k*C; double ds=s[k]-s[k+1],*f=F+(long)k*E; const double*x=V+o,*y=x+N,*z=y+N,*ph=g->phis;
    VITE for(int e=0;e<E;e++){ int a=g->ab[2*e],b=g->ab[2*e+1]; const double*n=g->nl+3*e; double u=.5*((ps[a]*x[a]+ps[b]*x[b])*n[0]+(ps[a]*y[a]+ps[b]*y[b])*n[1]+(ps[a]*z[a]+ps[b]*z[b])*n[2]);
      double m=.5*(ps[a]+ps[b]), saut=ps[b]-ps[a]+m*(ph[b]-ph[a])/(RD*270);              // hors montagnes : evite le damier de pression
      f[e]=ds*(u-.04*300*lg[e]*saut); }
    for(int q=0;q<5;q++){ const double*x=Q+q*N+o; double*r=fl+((long)q*K+k)*E;
      VITE for(int e=0;e<E;e++){ int a=g->ab[2*e],b=g->ab[2*e+1],am=g->loin[2*e],bm=g->loin[2*e+1]; double d=x[b]-x[a]; r[e]=f[e]*(f[e]>0?x[a]+.5*pente(x[a]-x[am],d):x[b]-.5*pente(x[bm]-x[b],d)); } } }
  PAR for(int c0=0;c0<C;c0+=BL){ int c1=c0+BL<C?c0+BL:C; double D[64][BL],w[65][BL],tot[BL]={0},cumul[BL]={0},P[3][BL]; const int*q4=g->cote;
    #define COTES(x) (sg[4*c]*(x)[q4[4*c]]+sg[4*c+1]*(x)[q4[4*c+1]]+sg[4*c+2]*(x)[q4[4*c+2]]+sg[4*c+3]*(x)[q4[4*c+3]])
    for(int k=0;k<K;k++){ const double*f=F+(long)k*E; VITE for(int c=c0;c<c1;c++){ D[k][c-c0]=COTES(f)/g->aire[c]; tot[c-c0]+=D[k][c-c0]; } }
    VITE for(int c=c0;c<c1;c++){ psn[c]=ps0[c]-dt*tot[c-c0]; w[0][c-c0]=0; }                   // w : air qui monte a travers le bas de la couche k
    for(int k=0;k<K;k++) VITE for(int i=0;i<c1-c0;i++){ cumul[i]+=D[k][i]; w[k+1][i]=k<K-1?-(cumul[i]-(1-s[k+1])*tot[i]):0; }
    for(int q=0;q<5;q++) for(int k=0;k<K;k++){ double ds=s[k]-s[k+1]; const double*x=Q+q*N+(long)k*C,*bas=k?x-C:x,*haut=k<K-1?x+C:x,*q0=Q0+q*N+(long)k*C,*f=fl+((long)q*K+k)*E; double*r=Qn+q*N+(long)k*C;
      VITE for(int c=c0;c<c1;c++){ double b=w[k][c-c0],h=w[k+1][c-c0]; r[c]=ps0[c]*q0[c]-dt*(COTES(f)/g->aire[c]+h*(h>0?x[c]:haut[c])-b*(b>0?bas[c]:x[c]))/ds; } }
    for(int k=0;k<K;k++){ long o=(long)k*C; double amorti=k>=K-2?dt/86400*3:0; const double*ph=Phi+o,*t=T+o,*vx=V+o,*vy=vx+N,*vz=vy+N; double*n0=Qn+o,*n1=n0+N,*nx=n1+N,*ny=nx+N,*nz=ny+N; memset(P,0,sizeof P);
      for(int c=c0;c<c1;c++) for(int j=0;j<4;j++){ int e=q4[4*c+j],a=g->ab[2*e],b=g->ab[2*e+1]; double x=.5*(ph[b]-ph[a]+RD*.5*(t[a]+t[b])*(lp[b]-lp[a])); P[0][c-c0]+=x*g->nl[3*e]; P[1][c-c0]+=x*g->nl[3*e+1]; P[2][c-c0]+=x*g->nl[3*e+2]; }
      VITE for(int c=c0;c<c1;c++){ int i=c-c0; const double*r=g->r+3*c; double f=2*g->omega*r[2],h=dt*ps[c],A=h/g->aire[c],a=amorti*ps[c];
        double x=nx[c]-A*P[0][i]-h*f*(r[1]*vz[c]-r[2]*vy[c])-a*vx[c], y=ny[c]-A*P[1][i]-h*f*(r[2]*vx[c]-r[0]*vz[c])-a*vy[c], z=nz[c]-A*P[2][i]-h*f*(r[0]*vy[c]-r[1]*vx[c])-a*vz[c], d=x*r[0]+y*r[1]+z*r[2], m=1/psn[c];
        nx[c]=(x-d*r[0])*m; ny[c]=(y-d*r[1])*m; nz[c]=(z-d*r[2])*m; n0[c]*=m; n1[c]*=m; } } }
}

void avance(const Grille*g,double dt,int fois,double*ps,double*Q){
  int C=g->C,E=g->E,K=g->K; long N=(long)C*K; double*p1=malloc(sizeof(double)*(13*N+4L*C+6L*E*K)),*Q1=p1+C,*p0=Q1+5*N,*Q2=p0+C,*Z=Q2+5*N,*F=Z+3*N+2*C;
  double*sg=malloc(sizeof(double)*(4L*C+E)),*lg=sg+4L*C; for(int c=0;c<C;c++) for(int j=0;j<4;j++) sg[4*c+j]=g->ab[2*g->cote[4*c+j]]==c?1:-1;      // sens de chaque arete vue de chaque maille, et sa longueur
  for(int e=0;e<E;e++){ const double*n=g->nl+3*e; lg[e]=sqrt(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]); }
  for(int i=0;i<fois;i++){
    memcpy(p0,ps,C*sizeof(double)); memcpy(Q2,Q,5*N*sizeof(double));
    etape(g,dt/3,p0,Q2,p0,Q2,p1,Q1,F,F+(long)E*K,Z,sg,lg); etape(g,dt/2,p0,Q2,p1,Q1,ps,Q,F,F+(long)E*K,Z,sg,lg);
    memcpy(p1,ps,C*sizeof(double)); memcpy(Q1,Q,5*N*sizeof(double)); etape(g,dt,p0,Q2,p1,Q1,ps,Q,F,F+(long)E*K,Z,sg,lg);
  }
  free(p1); free(sg);
}

// Ce qui se passe dans chaque colonne : soleil, rayonnement, echanges avec le sol, convection, pluie. L'eau ne fait que changer de place.
// terre : 1 ou 0. Ts : temperature du sol ou de la mer. sol : eau du sol (kg/m2) ; mer : gain de la mer (kg/m2). cosz : hauteur du soleil. couvert : part de nuages.
// etages, eaux : part du ciel couverte et eau (kg/m2) des nuages bas, moyens, hauts. espace : chaleur prise au soleil, puis rendue a l'espace (J/m2), cumulees.
// pluie, evap : cumuls en kg/m2, remis a zero par l'appelant.
void colonnes(const Grille*g,double dt,double*ps,double*Q,const double*cosz,const double*terre,double*Ts,double*sol,double*mer,double*couvert,double*pluie,double*evap,double*etages,double*eaux,double*espace){
  int C=g->C,K=g->K; long N=(long)C*K; const double*s=g->sig; double ruisselle=0,mers=0;
  PAR for(int c=0;c<C;c++){
    double T[64],q[64],m[64],p[64],pi[64],z[64],h=0,bas=0,P=0;
    for(int k=0;k<K;k++){ long o=(long)k*C+c; p[k]=.5*(s[k]+s[k+1])*ps[c]; pi[k]=pow(p[k]/P0,KAPPA); T[k]=Q[o]*pi[k]; q[k]=Q[N+o]; m[k]=(s[k]-s[k+1])*ps[c]/G; z[k]=h+RD*T[k]/G*log(s[k]*ps[c]/p[k]); h+=k<K-1?RD*T[k]/G*log(s[k]/s[k+1]):0; }
    for(int k=0;k<K;k++) if(q[k]<0){ if(k<K-1) q[k+1]+=q[k]*m[k]/m[k+1]; else bas=q[k]*m[k]; q[k]=0; }             // un creux d'arrondi est comble par la couche du dessus, puis par le sol
    // Rayonnement : ciel gris, l'effet de serre vient surtout de la vapeur (Frierson 2006, epaisseur liee ici a la vapeur)
    double B[64],e_[64],mont,desc=0,D[65],U[65],eau=0,clair=1; int et[64]; for(int k=0;k<K;k++) et[k]=p[k]>68000?0:p[k]>44000?1:2;
    for(int i=0;i<3;i++) clair*=1-ALBEDO[i]*etages[(long)i*C+c];                             // un nuage bas, epais, renvoie bien plus de soleil qu'un voile
    for(int k=K-1;k>=0;k--){ eau+=q[k]*m[k]; e_[k]=1-exp(-(.10*(s[k]-s[k+1])*3+.085*q[k]*m[k]+(k>0&&k<K-2?SERRE*etages[(long)et[k]*C+c]*(s[k]-s[k+1]):0))); B[k]=SB*T[k]*T[k]*T[k]*T[k]; }
    D[K]=0; for(int k=K-1;k>=0;k--) D[k]=D[k+1]*(1-e_[k])+B[k]*e_[k]; desc=D[0]; mont=SB*pow(Ts[c],4); U[0]=mont; for(int k=0;k<K;k++) U[k+1]=U[k]*(1-e_[k])+B[k]*e_[k];
    double S=1361*fmax(cosz[c],0), alb=terre[c]>.5?(Ts[c]<268?.5:.22):(Ts[c]<270?.45:.08), net=S*clair*.76*(1-alb), chauffe=S*.18; espace[c]+=dt*(net+chauffe); espace[C+c]+=dt*U[K];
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
    double part[3]={0},lwc[3]={0}; for(int k=K-1;k>=0;k--){ double qs=SATURE*qsat(T[k],p[k])*(1-.34*fmin(fmax((258-T[k])/25,0),1)), rh=q[k]/qs, x=q[k]-qs; if(x>0){ x/=1+LV/CP*qs*4283/((T[k]-30)*(T[k]-30)); q[k]-=x; T[k]+=LV/CP*x; P+=x*m[k]; }
      else if(P>0&&rh<.8){ x=fmin(.10*P,.3*(.8*qs-q[k])*m[k]); q[k]+=x/m[k]; T[k]-=LV*x/(CP*m[k]); P-=x; }              // une partie de la pluie s'evapore dans l'air sec
      if(k>0&&k<K-2){ int i=et[k]; double f=fmin(fmax((fmin(rh,1)*SATURE-SEUIL[i])/(1-SEUIL[i]),0),1), e=.02*qs*m[k]; f*=f; part[i]=fmax(part[i],f*(1-exp(-e*(i==2?50:150)))); lwc[i]+=f*e; } }   // un voile trop mince ne se voit pas : epaisseur optique 1,5 eau / rayon des gouttes (10 microns) ou des cristaux (30)
    double vide=1; for(int i=0;i<3;i++){ long o=(long)i*C+c; double tour=.12*actif, x=fmin(dt/3600,1); part[i]=1-(1-part[i])*(1-tour); lwc[i]+=tour*.6; etages[o]+=(part[i]-etages[o])*x; eaux[o]+=(lwc[i]-eaux[o])*x; vide*=1-etages[o]; }   // les etages se recouvrent au hasard ; une tour d'orage les traverse tous
    couvert[c]=1-vide; P+=bas; pluie[c]+=P; if(terre[c]>.5) sol[c]+=P; else mer[c]+=P;
    for(int k=0;k<K;k++){ long o=(long)k*C+c; Q[o]=T[k]/pi[k]; Q[N+o]=q[k]; }
  }
  // Le sol sature deborde vers la mer. La pression au sol ne compte que l'air sec : l'eau en l'air est suivie a part
  for(int c=0;c<C;c++) if(terre[c]>.5){ if(sol[c]>150){ ruisselle+=(sol[c]-150)*g->aire[c]; sol[c]=150; } } else mers+=g->aire[c];
  if(mers>0) for(int c=0;c<C;c++) if(terre[c]<=.5) mer[c]+=ruisselle/mers;
}
