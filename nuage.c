// Boucles de calcul du nuage, compilees et appelees par nuage.py.
// Grille decalee : u, v, w sur les faces ; temperature et eau au centre. 2 cellules de bord.
#include <math.h>
#include <string.h>
#include "simd.h"
#define H 2
#define I(k,j,i) (((long)(k)+H)*sy*sx + ((j)+H)*sx + (i)+H)
#define TAILLES long sx=nx+2*H, sy=ny+2*H, X=1, Y=sx, Z=sx*sy; (void)X; (void)Y; (void)Z
#define KJ(k0,k1) _Pragma("omp parallel for") for(int k=k0;k<k1;k++) for(int j=0;j<ny;j++)
#define SIMD _Pragma("omp simd")
static const float G=9.81f, CP=1005.f, LV=2.5e6f, LF=3.34e5f;   // chaleurs de condensation et de gel

// Flux a travers la face entre c[-s] et c[0], decentre amont, limiteur de Koren (ordre 3, sans oscillation)
static inline V lim(V d,V e){
  V a=vabs(d), b=vabs(e), m=vmin(vmin(a+a,b+b),(a+b+b)*tous(1/3.f))*tous(.5f);
  return pos(d*e,signe(m,d),tous(0));
}
static inline V flux(V vel,const float*c,long s){
  V a=lit(c-2*s), b=lit(c-s), m=lit(c), p=lit(c+s), g=m-b;
  return vel*pos(vel,b+lim(b-a,g),m-lim(p-m,g));
}
// Le vent, lui, n'a pas besoin de limiteur : centre d'ordre 4, avec un quart de la diffusion de l'ordre 3 (Skamarock et Gassmann 2011).
// Les tourbillons gardent ainsi leur force.
static inline V flux_vent(V vel,const float*c,long s){
  V a=lit(c-2*s), b=lit(c-s), m=lit(c), p=lit(c+s);
  return (vel*(tous(7)*(b+m)-(a+p))+vabs(vel)*tous(.25f)*(p-a-tous(3)*(m-b)))*tous(1/12.f);
}
#define FLUX(vent,vel,c,s) ((vent)?flux_vent(vel,c,s):flux(vel,c,s))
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
  #pragma omp parallel for schedule(dynamic,2)
  for(int k=0;k<nz;k++){
    V P=tous(p[k]), E=tous(ex[k]), t0=tous(t00), un=tous(1);
    for(int j=0;j<ny;j++){
      long o=I(k,j,0); V froid_=tous(-1e9), humide=tous(0);
      for(int i=0;i<nx;i+=W){ froid_=vmax(froid_,tous(0)-lit(th+o+i)); humide=vmax(humide,lit(q+o+i)); }
      float T=(t00-vmaxi(froid_))*ex[k], f=liquide(T);               // le point le plus froid avec l'air le plus humide :
      if(vmaxi(humide)<=f*qsat(T,p[k])+(1-f)*qsat_glace(T,p[k])){   // s'il n'est pas sature, toute la rangee est claire
        memset(ql+o,0,nx*sizeof(float)); memset(dth+o,0,nx*sizeof(float)); continue; }
      for(int i=0;i<nx;i+=W){
        V a=lit(q+o+i), T0=(lit(th+o+i)+t0)*E, x=tous(0), L=tous(LV);
        for(int n=0;n<6;n++){
          V T=T0+L*x*tous(1/CP), f=vmin(vmax((T-tous(238.15f))*tous(1/30.f),tous(0)),un), d=T-tous(30.11f), e=T+tous(.7f), D=T-tous(273.15f);
          V ew=tous(610.94f)*vexp(tous(17.625f)*D/d), eg=tous(611.21f)*vexp(tous(22.587f)*D/e);
          V w=tous(.622f)*ew/(P-tous(.378f)*ew)*f, g=tous(.622f)*eg/(P-tous(.378f)*eg)*(un-f), exces=a-w-g-x;
          if(!n&&rien(exces)) break;
          L=tous(LV)+(un-f)*tous(LF);
          x=vmax(x+exces/(un+L*tous(1/CP)*(w*tous(4283.7f)/(d*d)+g*tous(6185.3f)/(e*e))),tous(0));
        }
        ecrit(ql+o+i,x); ecrit(dth+o+i,L*x/(tous(CP)*E));
      }
    }
  }
}

// Bilan d'une rangee : sortie = c + a0*(avant-c) - K*transport, forme sans derive d'arrondi. fy, fz : flux deja connus sur les faces du bas.
static inline __attribute__((always_inline)) void rangee(const int vent,int nx,const float*c,const float*avant,float*sortie,const float*vx,const float*vy,const float*vz,
                          long Y,long Z,float ir,float hdt,float a0,float*fx,float*fy,float*fz){
  for(int i=0;i<=nx;i+=W) ecrit(fx+i,FLUX(vent,lit(vx+i),c+i,1));
  V R=tous(ir), K=tous(hdt), A=tous(a0);
  for(int i=0;i<nx;i+=W){
    V y=FLUX(vent,lit(vy+i),c+i+Y,Y), z=FLUX(vent,lit(vz+i),c+i+Z,Z), d=lit(fx+i+1)-lit(fx+i)+y-lit(fy+i)+(z-lit(fz+i))*R;
    V a=lit(c+i); ecrit(sortie+i,a+(A*(lit(avant+i)-a)-K*d)); ecrit(fy+i,y); ecrit(fz+i,z);
  }
}

// Vitesse en y, puis debit de masse en z, sur les faces du volume de controle de chaque champ (m : 0 u, 1 v, 2 w, 3 scalaires)
static inline V vit_y(int m,const float*v,long X,long Y,long Z,V rw,V rb){
  V a=lit(v); if(m==3) return a;
  return m==2 ? rw*a+rb*lit(v-Z) : (a+lit(v-(m?Y:X)))*tous(.5f);
}
static inline V vit_z(int m,const float*w,long X,long Y,long Z,const float*rf){
  V a=lit(w)*tous(rf[0]); if(m==3) return a;
  return (a+(m==2?lit(w-Z)*tous(rf[-1]):lit(w-(m?Y:X))*tous(rf[0])))*tous(.5f);
}

// Une etape de Runge-Kutta en un seul passage : transport des 7 champs, flottabilite, apports du sol, amortissement.
// Champs : 0 u, 1 v, 2 w, 3 th, 4 q, 5 qr, 6 qg. eponge peut etre NULL.
// sol : nombre de cellules de roche sous l'air, ksol : le plus grand. chaleur (W/m2) et vapeur (kg/m2/s) entrent juste au-dessus.
void etape(int nx,int ny,int nz,float dx,float dt,float a0,const float**s,const float**avant,float**out,
           const float*ql,const float*dth,const float*r,const float*rf,const float*tv0,float t00,
           const float*ex,const int*sol,int ksol,const float*chaleur,const float*vapeur,const float*eponge){
  TAILLES; float a1=(1-a0)*dt; const float*u=s[0],*v=s[1],*w=s[2]; long L=nx+2*W;
  #pragma omp parallel
  {
    // Memoire de travail du fil : vitesses sur les faces, flux deja calcules
    float*t=_mm_malloc(sizeof(float)*L*(15+7*ny),64), *fx=t,*vz=t+L,*fy=t+8*L,*fz=t+15*L, *vx[3]={t+2*L,t+3*L,t+4*L}, *vy[3]={t+5*L,t+6*L,t+7*L};
    V demi=tous(.5f); int kprec=-9;
    #pragma omp for schedule(static)
    for(int k=0;k<nz;k++){
      V RW=tous(.5f*r[k]/rf[k]), RB=tous(k?.5f*r[k-1]/rf[k]:0);
      for(int f=0;f<7;f++){
        int m=f<3?f:3; if(f==2&&!k) continue;
        if(kprec!=k-1||(f==2&&k==1)) for(int j=0;j<ny;j++) for(int i=0;i<nx;i+=W){
          long o=I(k,j,i); ecrit(fz+(f*ny+j)*L+i,FLUX(f<3,vit_z(m,w+o,X,Y,Z,rf+k),s[f]+o,Z)); }
        for(int i=0;i<nx;i+=W){ long o=I(k,0,i); ecrit(fy+f*L+i,FLUX(f<3,vit_y(m,v+o,X,Y,Z,RW,RB),s[f]+o,Y)); }
      }
      kprec=k;
      for(int j=0;j<ny;j++){
        long o=I(k,j,0);
        for(int i=0;i<=nx;i+=W){ V a=lit(u+o+i); ecrit(vx[0]+i,demi*(a+lit(u+o+i-X))); ecrit(vx[1]+i,demi*(a+lit(u+o+i-Y)));
                                 if(k) ecrit(vx[2]+i,RW*a+RB*lit(u+o+i-Z)); }
        for(int m=0;m<3;m++) if(m<2||k) for(int i=0;i<nx;i+=W) ecrit(vy[m]+i,vit_y(m,v+o+Y+i,X,Y,Z,RW,RB));
        for(int f=0;f<7;f++){
          int m=f<3?f:3; if(f==2&&!k) continue;
          if(f<=3) for(int i=0;i<nx;i+=W) ecrit(vz+i,vit_z(m,w+o+Z+i,X,Y,Z,rf+k+1));
          rangee(f<3,nx,s[f]+o,avant[f]+o,out[f]+o,m==3?u+o:vx[m],m==3?v+o+Y:vy[m],vz,Y,Z,1/(f==2?rf[k]:r[k]),a1/dx,a0,
                 fx,fy+f*L,fz+(f*ny+j)*L);
        }
        if(k){                                                       // flottabilite : l'air chaud et humide monte, l'eau pese
          #define FLOTTE(o,k) ((lit(s[3]+(o))+tous(t00)+lit(dth+(o)))*(tous(1)+tous(.61f)*(lit(s[4]+(o))-lit(ql+(o))) \
                               -lit(ql+(o))-lit(s[5]+(o))-lit(s[6]+(o)))*tous(1/tv0[k])-tous(1))
          V F=tous(.5f*G*a1), S=tous(eponge?1-dt*eponge[k]:1);
          for(int i=0;i<nx;i+=W) ecrit(out[2]+o+i,S*(lit(out[2]+o+i)+F*(FLOTTE(o+i,k)+FLOTTE(o+i-Z,k-1))));
        }
        if(k<=ksol){ float e=a1/(r[k]*dx); for(int i=0;i<nx;i++) if(sol[j*nx+i]==k){
          out[3][o+i]+=e*chaleur[j*nx+i]/(CP*ex[k]); out[4][o+i]+=e*vapeur[j*nx+i]; } }
      }
    }
    _mm_free(t);
  }
}

// Bilan d'energie du sol : soleil (deja incline sur la pente, W/m2) attenue par les nuages, rayonnement perdu, chaleur et vapeur
// cedees a l'air, chaleur gardee par la terre. Ts : temperature du sol (K). mouille : 0 roche seche, 1 eau. Remplit chaleur et vapeur.
void surface(int nx,int ny,int nz,float dx,float dt,const int*sol,const float*u,const float*v,const float*th,const float*dth,
             const float*q,const float*ql,const float*ex,const float*p,const float*r,float t00,const float*soleil,float diffus,const float*profond,
             const float*mouille,const float*capacite,float*Ts,float*chaleur,float*vapeur){
  TAILLES;
  #pragma omp parallel for
  for(int j=0;j<ny;j++) for(int i=0;i<nx;i++){
    long m=(long)j*nx+i; int k=sol[m]; long o=I(k,j,i); float eau=0; for(int a=k;a<nz;a++) eau+=ql[I(a,j,i)]*r[a];
    float tau=150*eau*dx, passe=1/(1+.11f*tau), couvert=1-expf(-.5f*tau);                    // gouttes de 10 microns
    float Ta=(th[o]+dth[o]+t00)*ex[k]+G/CP*.5f*dx, qa=q[o]-ql[o], T=Ts[m], a=.5f*(u[o]+u[o+X]), b=.5f*(v[o]+v[o+Y]);
    float V=sqrtf(a*a+b*b+(T>Ta?2.2f:.6f)), C=T>Ta?.006f:.003f, qs=qsat(T,p[k]);           // l'air stable de la nuit se melange mal
    float H_=1.2f*CP*C*V*(T-Ta), E=1.2f*C*V*(qs-qa); if(E>0) E*=mouille[m]; else E=fmaxf(E,-.02f*qa*r[k]*dx/dt);   // E < 0 : rosee
    float net=(soleil[m]+diffus)*.8f*passe-80+65*couvert-4.5f*(T-Ta);
    Ts[m]=T+dt/capacite[m]*(net-H_-LV*E-6*(T-profond[m])); chaleur[m]=H_+4.5f*(T-Ta); vapeur[m]=E;                 // l'air du bas echange aussi de la chaleur par rayonnement avec le sol
  }
}

// Frottement : le sol freine l'air qui le touche, la foret bien plus que l'eau
void frottement(int nx,int ny,float dx,float dt,const int*sol,const float*mouille,float*u,float*v){
  TAILLES;
  #pragma omp parallel for
  for(int j=0;j<ny;j++) for(int i=0;i<nx;i++){
    long m=(long)j*nx+i, o=I(sol[m],j,i); float V=sqrtf(u[o]*u[o]+v[o]*v[o])+.3f, f=1/(1+dt*(mouille[m]==1?.0015f:.02f)*V/dx); u[o]*=f; v[o]*=f;
  }
}

// Relief : aucun vent ne traverse une face qui touche la roche.
void masque(int nx,int ny,const int*sol,int ksol,float*u,float*v,float*w){
  TAILLES;
  #pragma omp parallel for
  for(int k=0;k<=ksol;k++) for(int j=0;j<ny;j++){
    const int*s=sol+j*nx,*a=sol+(j+ny-1)%ny*nx; long o=I(k,j,0);
    for(int i=0;i<nx;i++){ int h=s[i], g=s[i?i-1:nx-1];
      if(k<h||k<g) u[o+i]=0; if(k<h||k<a[i]) v[o+i]=0; if(k<=h) w[o+i]=0; }
  }
}

// Vitesse la plus forte qui traverse encore la roche apres la pression : mesure la qualite du relief
float fuite(int nx,int ny,const int*sol,int ksol,const float*w){
  TAILLES; float m=0;
  for(int k=0;k<=ksol;k++) for(int j=0;j<ny;j++) for(int i=0;i<nx;i++) if(k<=sol[j*nx+i]) m=fmaxf(m,fabsf(w[I(k,j,i)]));
  return m;
}

void bords(int nx,int ny,int nz,float*a,int est_w);
// Rotation de la Terre (f, en 1/s). Le vent de base u0, v0 est deja en equilibre avec la pression a grande echelle : seul l'ecart tourne.
void coriolis(int nx,int ny,int nz,float fdt,float*u,float*v,const float*u0,const float*v0){
  TAILLES;
  #pragma omp parallel for
  for(int k=0;k<nz;k++) for(int j=0;j<ny;j++) SIMD for(int i=0;i<nx;i++){ long o=I(k,j,i); u[o]+=fdt*(.25f*(v[o]+v[o-X]+v[o+Y]+v[o+Y-X])-v0[k]); }
  bords(nx,ny,nz,u,0);
  #pragma omp parallel for
  for(int k=0;k<nz;k++) for(int j=0;j<ny;j++) SIMD for(int i=0;i<nx;i++){ long o=I(k,j,i); v[o]-=fdt*(.25f*(u[o]+u[o-Y]+u[o+X]+u[o+X-Y])-u0[k]); }
  bords(nx,ny,nz,v,0);
}

// Mer a Ts (K) : plus le vent souffle, plus elle donne chaleur et vapeur, et plus elle freine. accel : voir ECHELLE dans nuage.py.
void mer(int nx,int ny,float dx,float dt,float accel,float Ts,float t00,float ex,float p,float r,float*u,float*v,const float*th,const float*dth,const float*q,const float*ql,
         float*chaleur,float*vapeur){
  TAILLES; float qs=.98f*qsat(Ts,p+r*G*.5f*dx);
  #pragma omp parallel for
  for(int j=0;j<ny;j++) for(int i=0;i<nx;i++){
    long m=(long)j*nx+i, o=I(0,j,i); float a=.5f*(u[o]+u[o+X]), b=.5f*(v[o]+v[o+Y]), V=sqrtf(a*a+b*b+4), C=1.3e-3f*V*r*accel;
    chaleur[m]=C*CP*(Ts-(th[o]+dth[o]+t00)*ex-G/CP*.5f*dx); vapeur[m]=C*(qs-q[o]+ql[o]);
  }
  #pragma omp parallel for
  for(int j=0;j<ny;j++) for(int i=0;i<nx;i++){
    long o=I(0,j,i); float V=sqrtf(u[o]*u[o]+v[o]*v[o]), C=1e-3f*fminf(.8f+.065f*V,1.9f), f=1/(1+dt*accel*C*V/dx); u[o]*=f; v[o]*=f;
  }
}

// Avec un vent venu d'ailleurs, l'air des bords gauche et droit (et des quatre cotes si quatre) est ramene peu a peu a son etat d'origine : c'est de l'air
// neuf qui arrive, pas celui qui vient de franchir la montagne. Renvoie l'eau apportee, en kg par maille au sol.
double renouvelle(int nx,int ny,int nz,float dx,float dt,float**s,const float*r,const float*u0,const float*v0,const float*th0,const float*q0,int quatre){
  TAILLES; int bande=nx/12; double eau=0;
  #pragma omp parallel for reduction(+:eau)
  for(int k=0;k<nz;k++) for(int j=0;j<ny;j++) for(int i=0;i<nx;i++){
    int e=i<nx-1-i?i:nx-1-i; if(quatre){ int g=j<ny-1-j?j:ny-1-j; if(g<e) e=g; } if(e>=bande) continue;
    long o=I(k,j,i); float x=(e+.5f)/bande, a=dt/90*(1-x*x); if(a>1) a=1;
    float cible[7]={u0[k],v0[k],0,th0[k],q0[k],0,0}, avant=s[4][o]+s[5][o]+s[6][o];
    for(int f=0;f<7;f++) s[f][o]+=a*(cible[f]-s[f][o]);
    eau+=(s[4][o]+s[5][o]+s[6][o]-avant)*r[k]*dx;
  }
  return eau;
}

// Erosion : des gouttes devalent les pentes, creusent quand elles accelerent, deposent quand elles ralentissent.
// h : altitudes en unites de maille, carte n x n qui se repete.
void erosion(int n,float*h,int gouttes,unsigned graine){
  unsigned x=graine*2654435761u+1; const int M=n-1;                                       // n : puissance de 2
  #define ALEA ((x^=x<<13,x^=x>>17,x^=x<<5)*2.3283064e-10f)
  #define HH(j,i) h[(long)((j)&M)*n+((i)&M)]
  for(int g=0;g<gouttes;g++){
    float px=ALEA*n,py=ALEA*n,dx=0,dy=0,v=1,eau=1,terre=0;
    for(int t=0;t<70;t++){
      int X=floorf(px),Y=floorf(py); float a=px-X,b=py-Y;
      float A=HH(Y,X),B=HH(Y,X+1),C=HH(Y+1,X),D=HH(Y+1,X+1);
      float gx=(B-A)*(1-b)+(D-C)*b, gy=(C-A)*(1-a)+(D-B)*a, z=A*(1-a)*(1-b)+B*a*(1-b)+C*(1-a)*b+D*a*b;
      dx=dx*.25f-gx*.75f; dy=dy*.25f-gy*.75f; float l=sqrtf(dx*dx+dy*dy); if(l<1e-5f||z<=0) break; dx/=l; dy/=l;
      px+=dx; py+=dy; int X2=floorf(px),Y2=floorf(py); float a2=px-X2,b2=py-Y2;
      float z2=HH(Y2,X2)*(1-a2)*(1-b2)+HH(Y2,X2+1)*a2*(1-b2)+HH(Y2+1,X2)*(1-a2)*b2+HH(Y2+1,X2+1)*a2*b2, dz=z2-z;
      float porte=fmaxf(-dz,.01f)*v*eau*3, q;
      if(terre>porte||dz>0){ q=dz>0?fminf(dz,terre):(terre-porte)*.3f; terre-=q;
        HH(Y,X)+=q*(1-a)*(1-b); HH(Y,X+1)+=q*a*(1-b); HH(Y+1,X)+=q*(1-a)*b; HH(Y+1,X+1)+=q*a*b; }
      else { q=fminf((porte-terre)*.25f,-dz); terre+=q;                                   // creuse sur un petit disque, pour des vallons doux
        for(int e=-1;e<3;e++) for(int f=-1;f<3;f++) HH(Y+e,X+f)-=q*((e==0||e==1)&&(f==0||f==1)?.16f:.03f); }
      v=sqrtf(fmaxf(v*v-dz*4,.01f)); eau*=.985f;
    }
  }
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

// Vitesse de chute (m/s) de m kg/m3 de pluie, ou de glace : des flocons (Lin et al. 1983, un metre par seconde) la ou elle est rare et l'air sous zero, du gresil au coeur des averses, de vrais grelons a 12 m/s la ou elle est tres dense, et dans l'air doux ou les petits ont deja fondu
static inline float doux(float a,float b,float x){ x=fminf(fmaxf((x-a)/(b-a),0),1); return x*x*(3-2*x); }
static inline float tombe(int glace,float m,float T){
  if(!glace) return 14.16f*powf(m,.1364f);
  float n=(1-doux(5e-4f,2e-3f,m))*(1-doux(273.15f,275.15f,T)), v=10*powf(m,.125f), a=2e-3f-1.6e-3f*doux(273.15f,278.15f,T); v+=doux(a,2.5f*a,m)*(12-v); return n>0?v+n*(1.83f*powf(m,.0625f)-v):v;
}

// Chute d'un type de precipitation pendant dt. Renvoie ce qui touche le sol
static double chute(int nx,int ny,int nz,float dx,float dt,float*restrict a,const float*r,const int*relief,int glace,const float*th,const float*dth,const float*ex,float t00){
  TAILLES; double sol=0; int sous=(int)(12*dt/dx)+1; float h=dt/(sous*dx);
  #pragma omp parallel for reduction(+:sol)
  for(int j=0;j<ny;j++) for(int s=0;s<sous;s++){
    float bas[nx]; memset(bas,0,sizeof bas);
    for(int k=0;k<nz;k++) for(int i=0;i<nx;i++){
      long o=I(k,j,i); float haut=0;
      if(k<relief[j*nx+i]) continue;
      if(k==relief[j*nx+i]){ float m=r[k]*a[o]; bas[i]=m>0?m*fminf(tombe(glace,m,(th[o]+t00+dth[o])*ex[k])*sqrtf(r[0]/r[k]),12):0; sol+=bas[i]*dt/sous; }
      if(k<nz-1){ float m=r[k+1]*a[o+Z]; if(m>1e-9f) haut=m*fminf(tombe(glace,m,(th[o+Z]+t00+dth[o+Z])*ex[k+1])*sqrtf(r[0]/r[k+1]),12); }
      a[o]+=h*(haut-bas[i])/r[k]; bas[i]=haut;
    }
  }
  return sol;
}

// Pluie et glace qui tombe (neige, gresil). q : vapeur + nuage, qr : pluie, qg : glace qui tombe.
// Chaque echange garde l'energie CP*T + LV*vapeur - LF*glace : d'ou la regle unique appliquee a th a la fin.
// charge : electricite separee par les chocs gresil-cristaux en presence d'eau surfondue (unites arbitraires, par m2).
double pluie(int nx,int ny,int nz,float dx,float dt,float*restrict th,float*restrict q,const float*restrict ql,const float*restrict dth,
             float*restrict qr,float*restrict qg,const float*ex,const float*p,const float*r,float t00,float force,float seuil,float accel,const float*froid,const int*relief,double*charge){
  TAILLES; double Q=0;
  #pragma omp parallel for reduction(+:Q)
  for(int k=0;k<nz;k++) for(int j=0;j<ny;j++) for(int i=0;i<nx;i++){
    long o=I(k,j,i); float R=fmaxf(qr[o],0), g0=fmaxf(qg[o],0), g=g0, x=ql[o];
    if(x<=0&&R<1e-9f&&g<1e-9f){ q[o]+=qr[o]-R+qg[o]-g; qr[o]=R; qg[o]=g; th[o]-=dt*froid[k]; continue; }
    float T=(th[o]+t00+dth[o])*ex[k], dq=0, Tc=T-273.15f;
    if(x>0){
      float f=liquide(T), l=f*x, c=x-l, G8=powf(g,.875f);
      float P=force*(1e-3f*fmaxf(l-seuil,0)+2.2f*l*powf(R,.875f))*dt;                 // gouttelettes -> pluie
      float A=force*(2.2f*l*G8+.3f*c*G8                                                // givrage, capture de cristaux
              +1e-3f*expf(.025f*fminf(Tc,0))*fmaxf(c-8e-5f/r[k],0)                    // cristaux agglomeres en neige au-dela de 0,08 g/m3 (Hong 2004)
              +accel*2.5e-4f*c)*dt;                                                    // les autres tombent de leur voile en une heure environ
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
    if(Tc>0&&g>0){ float e=fminf(g,fminf(CP*Tc/LF*(1-expf(-dt/60)),g*dt/(100*powf(1e4f*r[k]*g,.35f)+dt))); g-=e; R+=e; }   // la glace fond ; plus il y en a, plus les grelons sont gros et resistent
    dq+=qr[o]+qg[o]-(R+g)-dq;                                                          // bilan d'eau exact
    qr[o]=R; q[o]+=dq; th[o]+=(-LV*dq+LF*(g-qg[o]))/(CP*ex[k])-dt*froid[k]; qg[o]=g;
  }
  *charge+=Q*dx*dx;
  return chute(nx,ny,nz,dx,dt,qr,r,relief,0,th,dth,ex,t00)+chute(nx,ny,nz,dx,dt,qg,r,relief,1,th,dth,ex,t00);
}

// Humidite relative (0 a 1) de l'air : c'est elle qui fait gonfler les poussieres et epaissit la brume
void humidite(int nx,int ny,int nz,const float*th,const float*q,const float*ql,const float*dth,const float*p,const float*ex,float t00,float*restrict s){
  TAILLES;
  KJ(0,nz) SIMD for(int i=0;i<nx;i++){ long o=I(k,j,i); s[o]=fminf((q[o]-ql[o])/qsat((th[o]+dth[o]+t00)*ex[k],p[k]),1); }
}

// Garde un champ pour la visite : moyenne par blocs de m cellules, multipliee par f, en flottants de 16 bits.
void garde(int nx,int ny,int nz,int m,float f,const float*a,unsigned short*restrict s){
  TAILLES; int X2=nx/m, Y2=ny/m; f/=m*m*m;
  #pragma omp parallel for
  for(int k=0;k<nz/m;k++) for(int j=0;j<Y2;j++){
    float t[nx+16]; memset(t,0,sizeof t);
    for(int c=0;c<m;c++) for(int b=0;b<m;b++){ const float*l=a+I(k*m+c,j*m+b,0); SIMD for(int i=0;i<nx;i++) t[i]+=l[i]*f; }
    if(m>1) for(int i=0;i<X2;i++){ float x=0; for(int d=0;d<m;d++) x+=t[i*m+d]; t[i]=x; }
    unsigned short*o=s+((long)k*Y2+j)*X2; int i=0;
    for(;i+8<=X2;i+=8) _mm_storeu_si128((__m128i*)(o+i),_mm256_cvtps_ph(_mm256_loadu_ps(t+i),0));
    for(;i<X2;i++) o[i]=_cvtss_sh(t[i],0);
  }
}

// Soleil sur le relief : 1 eclaire, 0 dans l'ombre d'une montagne, avec une penombre. Carte n x n qui se repete, maille m.
void ombre_relief(int n,float m,const float*h,const float*s,float*restrict e){
  float l=sqrtf(s[0]*s[0]+s[1]*s[1])+1e-6f, dx=s[0]/l, dy=s[1]/l, pente=s[2]/l, haut=0; const int M=n-1;
  for(long i=0;i<(long)n*n;i++) haut=fmaxf(haut,h[i]);
  #pragma omp parallel for schedule(dynamic,16)
  for(int j=0;j<n;j++) for(int i=0;i<n;i++){
    float z=fmaxf(h[(long)j*n+i],0)+2, r=1;
    for(float t=1.5f;t<900&&r>0;t*=1.04f,t+=.6f){
      float y=z+t*m*pente; if(y>haut) break;
      int X=(int)floorf(i+t*dx+.5f)&M, Y=(int)floorf(j+t*dy+.5f)&M; r=fminf(r,.5f+(y-h[(long)Y*n+X])/(t*m*.03f+4));
    }
    e[(long)j*n+i]=fmaxf(r,0);
  }
}
