// Boucles de calcul du nuage, compilees et appelees par nuage.py.
// Grille decalee : u, v, w sur les faces ; temperature et eau au centre. 2 cellules de bord.
#include <math.h>
#include <string.h>
#define H 2
#define I(k,j,i) (((long)(k)+H)*sy*sx + ((j)+H)*sx + (i)+H)
#define TAILLES long sx=nx+2*H, sy=ny+2*H, X=1, Y=sx, Z=sx*sy; (void)X; (void)Y; (void)Z
#define KJ(k0,k1) _Pragma("omp parallel for") for(int k=k0;k<k1;k++) for(int j=0;j<ny;j++)
#define SIMD _Pragma("omp simd")
static const float G=9.81f, CP=1005.f, LV=2.5e6f, LF=3.34e5f;   // chaleurs de condensation et de gel

// Flux a travers la face entre b et c, decentre amont, limiteur de Koren (ordre 3, sans oscillation)
static inline float lim(float d,float e){
  float a=fabsf(d), b=fabsf(e), m=fminf(fminf(2*a,2*b),(a+2*b)/3);
  return d*e>0 ? (d>0?.5f*m:-.5f*m) : 0.f;
}
static inline float flux(float vel,const float*c,long s){
  float l=c[-s]+lim(c[-s]-c[-2*s],c[0]-c[-s]), r=c[0]-lim(c[s]-c[0],c[0]-c[-s]);
  return vel*(vel>0?l:r);
}
// Part liquide du nuage : tout liquide au-dessus de -5 degres, tout en cristaux sous -35, melange entre les deux
static inline float liquide(float T){ return fminf(fmaxf((T-238.15f)/30,0),1); }
static inline float qsat(float T,float p){
  float e=610.94f*expf(17.625f*(T-273.15f)/(T-30.11f));
  return .622f*e/(p-.378f*e);
}
// Au-dessus de la glace, l'air est sature plus tot : les cristaux survivent la ou des gouttes s'evaporeraient
static inline float qsat_glace(float T,float p){
  float e=611.21f*expf(22.587f*(T-273.15f)/(T+.7f));
  return .622f*e/(p-.378f*e);
}

// Condensation : trouve l'eau condensee ql (gouttelettes + cristaux) pour que l'air soit juste sature,
// et dth, le rechauffement qui l'accompagne.
void condense(int nx,int ny,int nz,const float*th,const float*q,float*ql,float*dth,const float*p,const float*ex,float t00){
  TAILLES;
  KJ(0,nz){
    long o=I(k,j,0); const float*t=th+o,*a=q+o; float*l=ql+o,*D=dth+o, P=p[k], E=ex[k], exces=0;
    _Pragma("omp simd reduction(max:exces)")
    for(int i=0;i<nx;i++){ float T=(t[i]+t00)*E, f=liquide(T), e=a[i]-(f*qsat(T,P)+(1-f)*qsat_glace(T,P));
      l[i]=e; D[i]=0; exces=fmaxf(exces,e); }
    if(exces<=0){ memset(l,0,nx*sizeof(float)); continue; }   // rangee sans nuage : fini
    for(int i=0;i<nx;i++){
      if(l[i]<=0){ l[i]=0; continue; }
      float T0=(t[i]+t00)*E, x=0, L=LV;
      for(int n=0;n<6;n++){
        float T=T0+L/CP*x, f=liquide(T), w=qsat(T,P), g=qsat_glace(T,P);
        float qs=f*w+(1-f)*g, dq=f*w*4283.7f/((T-30.11f)*(T-30.11f))+(1-f)*g*6185.3f/((T+.7f)*(T+.7f));
        L=LV+(1-f)*LF; x+=(a[i]-qs-x)/(1+L/CP*dq); x=fmaxf(x,0);
      }
      l[i]=x; D[i]=L/(CP*E)*x;
    }
  }
}

// Variation par seconde de c due au transport. Chaque flux n'est calcule qu'une fois.
// VX, VY : vitesse sur la face basse de la cellule o. VZ : debit de masse. R : masse volumique.
#define TRANSPORT(c,dc,k0,VX,VY,VZ,R) \
  _Pragma("omp parallel") { \
    float fx[nx+1], fy[2][nx], fz[ny*nx]; int kprec=-9; \
    _Pragma("omp for schedule(static)") \
    for(int k=k0;k<nz;k++){ \
      if(kprec!=k-1) for(int j=0;j<ny;j++) SIMD for(int i=0;i<nx;i++){ long o=I(k,j,i); fz[(long)j*nx+i]=flux(VZ,c+o,Z); } \
      kprec=k; float ir=1/R; \
      SIMD for(int i=0;i<nx;i++){ long o=I(k,0,i); fy[0][i]=flux(VY,c+o,Y); } \
      for(int j=0;j<ny;j++){ \
        float*bas=fy[j&1],*haut=fy[1-(j&1)],*fb=fz+(long)j*nx; \
        SIMD for(int i=0;i<=nx;i++){ long o=I(k,j,i); fx[i]=flux(VX,c+o,X); } \
        SIMD for(int i=0;i<nx;i++){ long o=I(k,j+1,i); haut[i]=flux(VY,c+o,Y); } \
        { int K=k; int k=K+1; float fh[nx]; \
          SIMD for(int i=0;i<nx;i++){ long o=I(k,j,i); fh[i]=flux(VZ,c+o,Z); } \
          SIMD for(int i=0;i<nx;i++) dc[I(K,j,i)]=-h*(fx[i+1]-fx[i]+haut[i]-bas[i]+(fh[i]-fb[i])*ir); \
          memcpy(fb,fh,sizeof fh); } \
      } \
    } \
  }

void tend(int nx,int ny,int nz,float dx,const float*restrict u,const float*restrict v,const float*restrict w,
          const float*restrict th,const float*restrict q,const float*restrict qr,const float*restrict qg,const float*restrict ql,const float*restrict dth,const float*r,
          const float*rf,const float*tv0,float t00,
          float*restrict du,float*restrict dv,float*restrict dw,float*restrict dt,float*restrict dq,float*restrict dqr,float*restrict dqg){
  TAILLES; float h=1/dx;
  TRANSPORT(th,dt,0,u[o],v[o],rf[k]*w[o],r[k])
  TRANSPORT(q ,dq,0,u[o],v[o],rf[k]*w[o],r[k])
  TRANSPORT(qr,dqr,0,u[o],v[o],rf[k]*w[o],r[k])
  TRANSPORT(qg,dqg,0,u[o],v[o],rf[k]*w[o],r[k])
  TRANSPORT(u ,du,0,.5f*(u[o]+u[o-X]),.5f*(v[o]+v[o-X]),.5f*rf[k]*(w[o]+w[o-X]),r[k])
  TRANSPORT(v ,dv,0,.5f*(u[o]+u[o-Y]),.5f*(v[o]+v[o-Y]),.5f*rf[k]*(w[o]+w[o-Y]),r[k])
  TRANSPORT(w ,dw,1,.5f*(r[k]*u[o]+r[k-1]*u[o-Z])/rf[k],.5f*(r[k]*v[o]+r[k-1]*v[o-Z])/rf[k],
            .5f*(rf[k-1]*w[o-Z]+rf[k]*w[o]),rf[k])
  #define BUOY(o,k) (G*((th[o]+t00+dth[o])*(1+.61f*(q[o]-ql[o])-ql[o]-qr[o]-qg[o])/tv0[k]-1))
  KJ(1,nz) SIMD for(int i=0;i<nx;i++){ long o=I(k,j,i); dw[o]+=.5f*(BUOY(o,k)+BUOY(o-Z,k-1)); }
}

// Etape de Runge-Kutta : a = a0*avant + a1*(a + dt*da), sous une forme sans derive d'arrondi
void melange(int nx,int ny,int nz,float*restrict a,const float*restrict avant,const float*restrict da,float a0,float a1dt){
  TAILLES;
  KJ(0,nz) SIMD for(int i=0;i<nx;i++){ long o=I(k,j,i); a[o]+=a0*(avant[o]-a[o])+a1dt*da[o]; }
}

// Cotes periodiques ; sol et plafond fermes
void bords(int nx,int ny,int nz,float*a,int est_w){
  TAILLES;
  _Pragma("omp parallel for") for(int k=0;k<nz+1;k++){
    for(int j=0;j<ny;j++){ float*l=a+I(k,j,0); for(int m=1;m<=H;m++){ l[-m]=l[nx-m]; l[nx+m-1]=l[m-1]; } }
    for(int m=1;m<=H;m++){ memcpy(a+I(k,-m,-H),a+I(k,ny-m,-H),sx*sizeof(float));
                           memcpy(a+I(k,ny+m-1,-H),a+I(k,m-1,-H),sx*sizeof(float)); }
  }
  size_t plan=Z*sizeof(float); float*P=a+H*Z;                 // P = premier plan utile
  if(est_w){
    memset(P,0,plan); memset(P+nz*Z,0,plan);
    for(long o=0;o<Z;o++){ P[o-Z]=-P[o+Z]; P[o+(nz+1)*Z]=-P[o+(nz-1)*Z]; }
  } else for(int m=1;m<=H;m++){ memcpy(P-m*Z,P,plan); memcpy(P+(nz-1+m)*Z,P+(nz-1)*Z,plan); }
}

void divergence(int nx,int ny,int nz,float dx,const float*u,const float*v,const float*w,const float*r,const float*rf,float*restrict d){
  TAILLES; float h=1/dx;
  KJ(0,nz) SIMD for(int i=0;i<nx;i++){ long o=I(k,j,i);
    d[((long)k*ny+j)*nx+i]=h*(r[k]*(u[o+X]-u[o]+v[o+Y]-v[o])+rf[k+1]*w[o+Z]-rf[k]*w[o]); }
}

// Systeme tridiagonal vertical, pour chaque frequence horizontale (s : complexes, m = nb de reels par rangee)
void tridiag(int m,int ny,int nz,float*restrict s,const float*restrict den,const float*restrict cp,const float*bas){
  long P=(long)m*ny;
  _Pragma("omp parallel for") for(int j=0;j<ny;j++){
    long b=(long)j*m, d=(long)j*(m/2);
    for(int k=0;k<nz;k++){ float*l=s+k*P+b; const float*D=den+k*(P/2)+d; float B=k?bas[k]:0; const float*p=k?l-P:l;
      SIMD for(int i=0;i<m;i++) l[i]=(l[i]-B*p[i])*D[i>>1]; }
    for(int k=nz-2;k>=0;k--){ float*l=s+k*P+b; const float*C=cp+k*(P/2)+d;
      SIMD for(int i=0;i<m;i++) l[i]-=C[i>>1]*l[i+P]; }
  }
}

void corrige(int nx,int ny,int nz,float dx,const float*restrict f,float*restrict u,float*restrict v,float*restrict w){
  TAILLES; float h=1/dx; long N=(long)nx*ny;
  KJ(0,nz){ const float*a=f+k*N+(long)j*nx,*s=f+k*N+(long)((j+ny-1)%ny)*nx; long o=I(k,j,0);
    u[o]-=h*(a[0]-a[nx-1]);
    SIMD for(int i=1;i<nx;i++) u[o+i]-=h*(a[i]-a[i-1]);
    SIMD for(int i=0;i<nx;i++) v[o+i]-=h*(a[i]-s[i]);
    if(k) SIMD for(int i=0;i<nx;i++) w[o+i]-=h*(a[i]-a[i-N]); }
}

// Plus grande vitesse |u|+|v|+|w| dans une meme cellule : fixe le pas de temps
float vitesse(int nx,int ny,int nz,const float*u,const float*v,const float*w){
  TAILLES; float m=0;
  _Pragma("omp parallel for reduction(max:m)") for(int k=0;k<nz;k++) for(int j=0;j<ny;j++)
    _Pragma("omp simd reduction(max:m)") for(int i=0;i<nx;i++){ long o=I(k,j,i);
      m=fmaxf(m,fmaxf(fabsf(u[o]),fabsf(u[o+X]))+fmaxf(fabsf(v[o]),fabsf(v[o+Y]))+fmaxf(fabsf(w[o]),fabsf(w[o+Z]))); }
  return m;
}

// Chute d'un type de precipitation pendant dt. Renvoie ce qui touche le sol. c, e : vitesse = c*(masse par m3)^e
static double chute(int nx,int ny,int nz,float dx,float dt,float*restrict a,const float*r,float c,float e){
  TAILLES; double sol=0; int sous=(int)(12*dt/dx)+1; float h=dt/(sous*dx);
  #pragma omp parallel for reduction(+:sol)
  for(int j=0;j<ny;j++) for(int s=0;s<sous;s++){
    float bas[nx]; memset(bas,0,sizeof bas);
    for(int k=0;k<nz;k++) for(int i=0;i<nx;i++){
      long o=I(k,j,i); float haut=0;
      if(k==0){ float m=r[0]*a[o]; bas[i]=m>0?m*fminf(c*powf(m,e),12):0; sol+=bas[i]*dt/sous; }
      if(k<nz-1){ float m=r[k+1]*a[o+Z]; if(m>1e-9f) haut=m*fminf(c*powf(m,e)*sqrtf(r[0]/r[k+1]),12); }
      a[o]+=h*(haut-bas[i])/r[k]; bas[i]=haut;
    }
  }
  return sol;
}

// Pluie et glace qui tombe (neige, gresil). q : vapeur + nuage, qr : pluie, qg : glace qui tombe.
// Chaque echange garde l'energie CP*T + LV*vapeur - LF*glace : d'ou la regle unique appliquee a th a la fin.
// charge : electricite separee par les chocs gresil-cristaux en presence d'eau surfondue (unites arbitraires, par m2).
double pluie(int nx,int ny,int nz,float dx,float dt,float*restrict th,float*restrict q,const float*restrict ql,const float*restrict dth,
             float*restrict qr,float*restrict qg,const float*ex,const float*p,const float*r,float t00,float force,float seuil,double*charge){
  TAILLES; double Q=0;
  #pragma omp parallel for reduction(+:Q)
  for(int k=0;k<nz;k++) for(int j=0;j<ny;j++) for(int i=0;i<nx;i++){
    long o=I(k,j,i); float R=fmaxf(qr[o],0), g0=fmaxf(qg[o],0), g=g0, x=ql[o];
    if(x<=0&&R<1e-9f&&g<1e-9f){ q[o]+=qr[o]-R+qg[o]-g; qr[o]=R; qg[o]=g; continue; }
    float T=(th[o]+t00+dth[o])*ex[k], dq=0, Tc=T-273.15f;
    if(x>0){
      float f=liquide(T), l=f*x, c=x-l, G8=powf(g,.875f);
      float P=force*(1e-3f*fmaxf(l-seuil,0)+2.2f*l*powf(R,.875f))*dt;                 // gouttelettes -> pluie
      float A=force*(2.2f*l*G8+.3f*c*G8                                                // givrage, capture de cristaux
              +1e-3f*expf(.025f*fminf(Tc,0))*fmaxf(c-seuil,0))*dt;                     // cristaux agglomeres en neige
      float s=P+A>x?x/(P+A):1; R+=s*P; g+=s*A; dq-=s*(P+A);
      if(l>1e-5f) Q+=r[k]*r[k]*g0*c*dx*dt;
    } else {
      float w=qsat(T,p[k]), v=q[o];
      for(int n=0;n<2;n++){                                                            // evaporation de la pluie, puis de la glace
        float m0=n?g:R, qs=n?qsat_glace(T,p[k]):w; if(m0<1e-8f) continue;
        float m=1e-3f*r[k]*m0, sec=fmaxf(1-(v+dq)/qs,0);
        float e=sec*(1.6f+124.9f*powf(m,.2046f))*powf(m,.525f)/((5.4e5f+2.55e8f/(p[k]*qs))*1e-3f*r[k])*dt;
        e=fminf(fminf(n?.5f*e:e,m0),.3f*sec*qs); if(n) g-=e; else R-=e; dq+=e;
      }
    }
    if(Tc<-5&&R>0){ float e=R*(1-expf(-dt*(Tc<-20?.05f:.008f))); R-=e; g+=e; }          // la pluie gele
    if(Tc>0&&g>0){ float e=fminf(g,CP*Tc/LF*(1-expf(-dt/60))); g-=e; R+=e; }             // la glace fond
    dq+=qr[o]+qg[o]-(R+g)-dq;                                                          // bilan d'eau exact
    qr[o]=R; q[o]+=dq; th[o]+=(-LV*dq+LF*(g-qg[o]))/(CP*ex[k]); qg[o]=g;
  }
  *charge+=Q*dx*dx;
  return chute(nx,ny,nz,dx,dt,qr,r,14.16f,.1364f)+chute(nx,ny,nz,dx,dt,qg,r,10.f,.125f);
}
