// Lumiere dans le nuage, appelee par visite.py.
// 1. epaisseur optique vers le soleil ; 2. diffusion multiple : la lumiere entre, rebondit de goutte
// en goutte et ressort. Dans un milieu aussi dense, ce trajet obeit a une equation de diffusion.
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "simd.h"
#define V(k,j,i) (((long)(k)*n+(j))*n+(i))

// tau : epaisseur optique entre chaque cellule et le soleil (direction s). On avance tranche par tranche depuis
// le soleil : chaque cellule reprend la valeur de la tranche precedente, au point d'ou vient le rayon, et ajoute la sienne.
void ombre(int n,int nz,float dx,const float*restrict b,const float*s,float*restrict tau){
  int ax=fabsf(s[2])>=fabsf(s[0])&&fabsf(s[2])>=fabsf(s[1])?2:fabsf(s[1])>fabsf(s[0])?1:0;   // axe le plus proche du soleil
  int dim[3]={n,n,nz}, p=ax==0?1:0, q=ax==2?1:2;                                          // p, q : les deux autres
  long pas[3]={1,n,(long)n*n}, A=pas[ax], P=pas[p], Q=pas[q];
  int N=dim[ax], sens=s[ax]>0?1:-1, np=dim[p], nq=dim[q];
  float dp=s[p]/fabsf(s[ax]), dq=s[q]/fabsf(s[ax]), l=.5f*dx/fabsf(s[ax]);
  int ip=floorf(dp), iq=floorf(dq); float fp=dp-ip, fq=dq-iq;
  #pragma omp parallel
  for(int m=0;m<N;m++){
    long c=(sens>0?N-1-m:m)*A;
    #pragma omp for
    for(int y=0;y<nq;y++){
      float*t=tau+c+y*Q; const float*B=b+c+y*Q;
      if(!m||y+iq<-1||y+iq>=nq){ for(int x=0;x<np;x++) t[x*P]=B[x*P]*l; continue; }
      long o=sens*A+(iq*Q)+ip*P; int bas=y+iq>=0, haut=y+iq+1<nq;                          // hors du domaine : air clair
      #pragma omp simd
      for(int x=0;x<np;x++){
        float g=x+ip>=0&&x+ip<np?1-fp:0, d=x+ip+1>=0&&x+ip+1<np?fp:0, h=haut?fq:0, e=bas?1-fq:0, v=0;
        if(g>0&&e>0) v+=g*e*(t[x*P+o]+l*B[x*P+o]);
        if(d>0&&e>0) v+=d*e*(t[x*P+o+P]+l*B[x*P+o+P]);
        if(g>0&&h>0) v+=g*h*(t[x*P+o+Q]+l*B[x*P+o+Q]);
        if(d>0&&h>0) v+=d*h*(t[x*P+o+P+Q]+l*B[x*P+o+P+Q]);
        t[x*P]=v+l*B[x*P];
      }
    }
  }
}

// Distance (en cellules, bornee a R) entre chaque cellule et la matiere la plus proche : trois balayages, un par axe.
void ecarts(int n,int nz,int R,const float*restrict b,const float*restrict b2,float marge,float dx,unsigned short*restrict sortie){
  long N=(long)n*n*nz, Z=(long)n*n; float*d=malloc(N*sizeof(float)),*e=malloc(N*sizeof(float)), M=R*R;
  #pragma omp parallel
  {
    #pragma omp for
    for(int k=0;k<nz;k++) for(int j=0;j<n;j++){                                             // le long de x : aller, retour
      float*l=d+V(k,j,0),g=R; const float*B=b+V(k,j,0),*C=b2+V(k,j,0);
      for(int i=0;i<n;i++){ g=B[i]+C[i]>5e-5f?0:fminf(g+1,R); l[i]=g; } g=R;
      for(int i=n-1;i>=0;i--){ g=fminf(l[i],g+1); l[i]=g*g; }
    }
    #pragma omp for
    for(int k=0;k<nz;k++) for(int j=0;j<n;j++){
      float*restrict l=e+V(k,j,0); for(int i=0;i<n;i++) l[i]=M;
      for(int m=-R;m<=R;m++) if(j+m>=0&&j+m<n){ const float*o=d+V(k,j+m,0); float a=m*m;
        #pragma omp simd
        for(int i=0;i<n;i++) l[i]=fminf(l[i],o[i]+a); }
    }
    #pragma omp for
    for(int k=0;k<nz;k++) for(int j=0;j<n;j++){
      float l[n]; for(int i=0;i<n;i++) l[i]=M;
      for(int m=-R;m<=R;m++) if(k+m>=0&&k+m<nz){ const float*o=e+V(k+m,j,0); float a=m*m;
        #pragma omp simd
        for(int i=0;i<n;i++) l[i]=fminf(l[i],o[i]+a); }
      for(int i=0;i<n;i+=8) _mm_storeu_si128((__m128i*)(sortie+V(k,j,i)),_mm256_cvtps_ph(
        _mm256_mul_ps(_mm256_max_ps(_mm256_sub_ps(_mm256_sqrt_ps(_mm256_loadu_ps(l+i)),_mm256_set1_ps(marge)),_mm256_setzero_ps()),_mm256_set1_ps(dx)),0));
    }
  }
  free(d); free(e);
}

// Opacite (1/m) du nuage a partir de l'eau simulee. ql : eau en g/kg, 16 bits ; sx, sy : recentrage ; f : fondu des bords.
// La meme eau en gouttes plus nombreuses et plus petites arrete plus de lumiere : opacite = goutte * eau^(2/3).
// seuil (g/kg) : au-dessous, l'air est clair.
// En altitude, le nuage est fait de cristaux plus gros (35 microns) : l'enclume est plus translucide.
void opacite(int n,int nz,const unsigned short*ql,int sx,int sy,const float*f,const float*rho,const float*liquide,float goutte,float seuil,float*restrict b){
  #pragma omp parallel for
  for(int k=0;k<nz;k++) for(int j=0;j<n;j++){
    const unsigned short*l=ql+V(k,((j-sy)%n+n)%n,0); float t[2*n], F=f[j], R=1e-3f*rho[k], A=liquide[k], C=1.5f/(917*35e-6f)*(1-A);
    for(int i=0;i<n;i+=8) _mm256_storeu_ps(t+i,_mm256_cvtph_ps(_mm_loadu_si128((const __m128i*)(l+i))));
    memcpy(t+n,t,n*sizeof(float)); const float*o=t+((-sx)%n+n)%n; float*restrict s=b+V(k,j,0);
    #pragma omp simd
    for(int i=0;i<n;i++){ float x=o[i]*F*f[i], e=x*R; s[i]=x>seuil?goutte*powf(e*A+1e-20f,2/3.f)+C*e:0; }
  }
}

// Double la resolution d'un champ (copie de chaque cellule en 2 x 2 x 2)
void double_taille(int n,int nz,const float*a,float*restrict s){
  int m=n/2;
  #pragma omp parallel for
  for(int k=0;k<nz;k++) for(int j=0;j<n;j++){ const float*l=a+((long)(k/2)*m+j/2)*m; float*restrict o=s+V(k,j,0);
    for(int i=0;i<m;i++) o[2*i]=o[2*i+1]=l[i]; }
}

// Range 4 champs en couleurs (rgba) de 16 bits pour la carte graphique
void couleurs(long N,const float*r,const float*g,const float*b,const float*a,unsigned short*restrict s){
  #pragma omp parallel for
  for(long i=0;i<N;i+=4){
    __m128 R=_mm_loadu_ps(r+i),G=_mm_loadu_ps(g+i),B=_mm_loadu_ps(b+i),A=_mm_loadu_ps(a+i); _MM_TRANSPOSE4_PS(R,G,B,A);
    _mm256_storeu_si256((__m256i*)(s+4*i),_mm256_set_m128i(_mm256_cvtps_ph(_mm256_set_m128(A,B),0),_mm256_cvtps_ph(_mm256_set_m128(G,R),0)));
  }
}

// Fait glisser un pas de plus les reperes du bruit : D(x) = v*dt + D(x - v*dt). v, D : (3, nz, n, n), en cellules.
// Horizontalement periodique.
void derive(int n,int nz,const float*restrict v,const float*restrict D,float*restrict S){
  long N=(long)n*n*nz;
  #pragma omp parallel for
  for(int k=0;k<nz;k++) for(int j=0;j<n;j++) for(int i=0;i<n;i++){
    long c=V(k,j,i); float x=i-v[c], y=j-v[N+c], z=fminf(fmaxf(k-v[2*N+c],0),nz-1.001f);
    int X=floorf(x),Y=floorf(y),Zz=z; float fx=x-X,fy=y-Y,fz=z-Zz;
    int x0=(X%n+n)%n,x1=(x0+1)%n,y0=(Y%n+n)%n,y1=(y0+1)%n;
    for(int a=0;a<3;a++){ const float*d=D+a*N; float s=0;
      for(int h=0;h<2;h++) s+=(h?fz:1-fz)*((1-fy)*((1-fx)*d[V(Zz+h,y0,x0)]+fx*d[V(Zz+h,y0,x1)])+fy*((1-fx)*d[V(Zz+h,y1,x0)]+fx*d[V(Zz+h,y1,x1)]));
      S[a*N+c]=s+v[a*N+c]; }
  }
}

typedef struct { int o[6]; float g[6], a, src, inv; int c; } Cellule;   // voisins, conductances

// phi : lumiere diffuse (soleil d'eclairement 1). ciel : part de la lumiere ambiante venant d'en haut (0 a 1).
// b et tau sont "reduits" (multiplies par 1-g) : les gouttes devient peu la lumiere a chaque rebond, les cristaux davantage.
// Si eclair n'est pas NULL, le soleil et le ciel sont remplaces par lui : energie deposee dans chaque cellule,
// plus np points lumineux a l'air libre (x, y, z en cellules, puissance) qui eclairent les faces du nuage.
int diffusion(int n,int nz,float dx,const float*b,const float*tau,const float*eclair,const float*pts,int np,
              int tours,float*restrict phi,float*restrict ciel){
  long N=(long)n*n*nz, D[6]={-1,1,-n,n,-(long)n*n,(long)n*n}; float seuil=.02f/dx;
  // Cellules du nuage, en damier (chaque couleur ne depend que de l'autre). Places comptees par tranche pour remplir en parallele.
  Cellule*L[2]; long nb[2]={0,0}, place[nz+1][2];
  #pragma omp parallel for
  for(int k=0;k<nz;k++){ long m[2]={0,0}; for(int j=0;j<n;j++) for(int i=0;i<n;i++) if(b[V(k,j,i)]>seuil) m[(k+j+i)&1]++;
    place[k][0]=m[0]; place[k][1]=m[1]; }
  for(int k=0;k<nz;k++) for(int p=0;p<2;p++){ long m=place[k][p]; place[k][p]=nb[p]; nb[p]+=m; }
  for(int p=0;p<2;p++) L[p]=malloc((nb[p]+1)*sizeof(Cellule));
  #pragma omp parallel for schedule(dynamic,2)
  for(int k=0;k<nz;k++) for(int j=0;j<n;j++) for(int i=0;i<n;i++){
    long c=V(k,j,i); if(b[c]<=seuil){ phi[c]=ciel[c]=0; continue; }
    int p=(k+j+i)&1, ok[6]={i>0,i<n-1,j>0,j<n-1,k>0,k<nz-1}; Cellule*q=&L[p][place[k][p]++];
    float s=b[c], som=0; q->c=c; q->a=0;
    for(int d=0;d<6;d++){
      int dedans=ok[d]&&b[c+D[d]]>seuil;
      float r=1.5f*dx*s+(dedans?1.5f*dx*b[c+D[d]]+.3f:2.f);   // 2 : la lumiere s'echappe a la surface
      q->g[d]=dedans?1/r:0; q->o[d]=dedans?c+D[d]:c; som+=1/r;
      if(!dedans) q->a+=(d==5?1.f:d==4?0.f:.5f)/r;              // dessus : ciel, dessous : sol, cotes : moitie-moitie
    }
    if(eclair){
      float x=eclair[c]/(dx*dx);
      for(int d=0;d<6;d++) if(!q->g[d]) for(int m=0;m<np;m++){
        const float*P=pts+4*m; float v[3]={P[0]-i,P[1]-j,P[2]-k}, r2=v[0]*v[0]+v[1]*v[1]+v[2]*v[2]+1;
        float cs=(d&1?1:-1)*v[d>>1]/sqrtf(r2); if(cs>0) x+=P[3]*cs/(12.566f*r2*dx*dx);
      }
      q->src=x; q->a=0; q->inv=1/som; continue;
    }
    float td=s*dx, centre=tau[c];
    q->src=expf(-fmaxf(centre-.5f*td,0))*(1-expf(-td)); q->inv=1/som;
  }
  float ecart=1, haut=1;                                       // on s'arrete des que plus rien ne bouge
  for(int t=0;t<tours&&ecart>1e-4f*haut;t++) for(int p=0;p<2;p++){
    if(!p) ecart=haut=0;
    #pragma omp parallel for reduction(max:ecart,haut)
    for(long m=0;m<nb[p];m++){
      Cellule*q=&L[p][m]; float x=q->src, y=q->a;
      for(int d=0;d<6;d++){ x+=q->g[d]*phi[q->o[d]]; y+=q->g[d]*ciel[q->o[d]]; }
      x=1.88f*(x*q->inv-phi[q->c]); phi[q->c]+=x; ciel[q->c]+=1.88f*(y*q->inv-ciel[q->c]);
      ecart=fmaxf(ecart,fabsf(x)); haut=fmaxf(haut,phi[q->c]);
    }
  }
  // Bilan : la lumiere qui sort doit egaler celle qui entre. Puis valeur a la surface plutot qu'au centre.
  double entre=0, sort=0;
  float*sp=malloc(N*sizeof(float)); memcpy(sp,phi,N*sizeof(float));
  for(int p=0;p<2;p++)
  #pragma omp parallel for reduction(+:entre,sort)
  for(long m=0;m<nb[p];m++){
    Cellule*q=&L[p][m]; float som=0,r=1.5f*dx*b[q->c]; for(int d=0;d<6;d++) som+=q->g[d];
    float dehors=1/q->inv-som; entre+=q->src; sort+=dehors*phi[q->c];
    if(dehors>1e-6f) sp[q->c]=phi[q->c]*2/(r+2);
  }
  // L'air clair voisin recopie la surface, sinon l'interpolation assombrirait les bords
  #pragma omp parallel for
  for(int k=1;k<nz-1;k++) for(int j=1;j<n-1;j++) for(int i=1;i<n-1;i++){
    long c=V(k,j,i); if(b[c]>seuil){ phi[c]=sp[c]; continue; }
    float x=0,y=0; int m=0;
    for(int e=-1;e<2;e++) for(int g_=-1;g_<2;g_++) for(int h=-1;h<2;h++){ long o=V(k+e,j+g_,i+h);
      if(b[o]>seuil){ x+=sp[o]; y+=ciel[o]; m++; } }
    phi[c]=m?x/m:0; if(!m) y=1,m=1; sp[c]=y/m;
  }
  #pragma omp parallel for
  for(int k=1;k<nz-1;k++) for(int j=1;j<n-1;j++) for(int i=1;i<n-1;i++){ long c=V(k,j,i); if(b[c]<=seuil) ciel[c]=sp[c]; }
  free(sp); free(L[0]); free(L[1]);
  return entre>0 ? (int)(1e6*fabs(sort/entre-1)) : 0;          // ecart en millioniemes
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
