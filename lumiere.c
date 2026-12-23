// Lumiere dans le nuage, appelee par visite.py.
// 1. epaisseur optique vers le soleil ; 2. diffusion multiple : la lumiere entre, rebondit de goutte
// en goutte et ressort. Dans un milieu aussi dense, ce trajet obeit a une equation de diffusion.
#include <math.h>
#include <stdlib.h>
#define V(k,j,i) (((long)(k)*n+(j))*n+(i))

// tau : epaisseur optique entre chaque cellule et le soleil (direction s)
void ombre(int n,int nz,float dx,const float*restrict b,const float*s,int kbas,int khaut,float*restrict tau){
  #pragma omp parallel for collapse(2) schedule(dynamic,8)
  for(int k=0;k<nz;k++) for(int j=0;j<n;j++) for(int i=0;i<n;i++){
    float t=0, a=.5f, m=0;
    if(k<kbas-1 && s[2]>0) a=(kbas-1-k)/s[2];                  // rien avant la base des nuages
    for(;;a+=1){
      float x=i+a*s[0], y=j+a*s[1], z=k+a*s[2];
      if(z<0||z>khaut+1||x<0||y<0||x>=n-1||y>=n-1||z>=nz-1) break;
      int X=x,Y=y,Zz=z; float u=x-X,v=y-Y,w=z-Zz; const float*c=b+V(Zz,Y,X);
      m=(1-w)*((1-v)*((1-u)*c[0]+u*c[1])+v*((1-u)*c[n]+u*c[n+1]));
      c+=(long)n*n; m+=w*((1-v)*((1-u)*c[0]+u*c[1])+v*((1-u)*c[n]+u*c[n+1]));
      t+=m;
    }
    tau[V(k,j,i)]=t*dx;
  }
}

typedef struct { int o[6]; float g[6], a, src, inv; int c; } Cellule;   // voisins, conductances

// phi : lumiere diffuse (soleil d'eclairement 1). ciel : part de la lumiere ambiante venant d'en haut (0 a 1).
// sr = b*(1-g) : diffusion "reduite", car les gouttes devient peu la lumiere a chaque rebond.
// Si eclair n'est pas NULL, le soleil et le ciel sont remplaces par lui : energie deposee dans chaque cellule,
// plus np points lumineux a l'air libre (x, y, z en cellules, puissance) qui eclairent les faces du nuage.
int diffusion(int n,int nz,float dx,float g,const float*b,const float*tau,const float*eclair,const float*pts,int np,
              int tours,float*restrict phi,float*restrict ciel){
  long N=(long)n*n*nz, D[6]={-1,1,-n,n,-(long)n*n,(long)n*n}; float f=1-g, seuil=.02f/(dx*f);
  Cellule*L[2]; long nb[2]={0,0};
  for(long c=0;c<N;c++) if(b[c]>seuil) nb[(c/((long)n*n)+c/n%n+c%n)&1]++;
  for(int p=0;p<2;p++) L[p]=malloc((nb[p]+1)*sizeof(Cellule)), nb[p]=0;
  for(int k=0;k<nz;k++) for(int j=0;j<n;j++) for(int i=0;i<n;i++){
    long c=V(k,j,i); if(b[c]<=seuil){ phi[c]=ciel[c]=0; continue; }
    int p=(k+j+i)&1, ok[6]={i>0,i<n-1,j>0,j<n-1,k>0,k<nz-1}; Cellule*q=&L[p][nb[p]++];
    float s=b[c]*f, som=0; q->c=c; q->a=0;
    for(int d=0;d<6;d++){
      int dedans=ok[d]&&b[c+D[d]]>seuil;
      float r=1.5f*dx*s+(dedans?1.5f*dx*b[c+D[d]]*f+.3f:2.f);   // 2 : la lumiere s'echappe a la surface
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
    float td=s*dx, centre=tau[c]*f;
    q->src=expf(-fmaxf(centre-.5f*td,0))*(1-expf(-td)); q->inv=1/som;
  }
  for(int t=0;t<tours;t++) for(int p=0;p<2;p++){
    #pragma omp parallel for
    for(long m=0;m<nb[p];m++){
      Cellule*q=&L[p][m]; float x=q->src, y=q->a;
      for(int d=0;d<6;d++){ x+=q->g[d]*phi[q->o[d]]; y+=q->g[d]*ciel[q->o[d]]; }
      phi[q->c]+=1.88f*(x*q->inv-phi[q->c]); ciel[q->c]+=1.88f*(y*q->inv-ciel[q->c]);
    }
  }
  // Bilan : la lumiere qui sort doit egaler celle qui entre. Puis valeur a la surface plutot qu'au centre.
  double entre=0, sort=0;
  float*sp=malloc(N*sizeof(float)); for(long c=0;c<N;c++) sp[c]=phi[c];
  for(int p=0;p<2;p++) for(long m=0;m<nb[p];m++){
    Cellule*q=&L[p][m]; float som=0,r=1.5f*dx*b[q->c]*f; for(int d=0;d<6;d++) som+=q->g[d];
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
  for(int k=1;k<nz-1;k++) for(int j=1;j<n-1;j++) for(int i=1;i<n-1;i++){ long c=V(k,j,i); if(b[c]<=seuil) ciel[c]=sp[c]; }
  free(sp); free(L[0]); free(L[1]);
  return entre>0 ? (int)(1e6*fabs(sort/entre-1)) : 0;          // ecart en millioniemes
}
