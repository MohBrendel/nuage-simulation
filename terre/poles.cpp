// ÉTAPE 1 bis : les pôles. Autour de chaque pôle, 12 000 km de côté : le socle de la planète, puis la glace qui s'accumule, coule, flotte et fond.
//   ./poles zone nord|sud cx cy   -> out/pole_zone.bin : même calcul à 2 km sur 1 200 km, centré en cx cy (km depuis le pôle)
//   ./poles  -> out/pole_nord.bin, out/pole_sud.bin : socle enfoncé, surface, épaisseur, flottante (1), vitesse (m/an), banquise (0 à 1)
// Projection à distances vraies depuis le pôle ; x vers la longitude 0, y vers 90° est.
#include "geo.hpp"
static const int PW=4320,PH=2160;static VF PZ;static const F RT=6371e3f;
static F lit(F la,F lo){F x=(lo+3.14159265f)/6.2831853f*PW-.5f,y=cl((1.5707963f-la)/3.14159265f*PH-.5f,0,PH-1.001f);int i=floorf(x),j=y;x-=i;y-=j;auto a=[&](int i,int j){return PZ[j*PW+((i%PW)+PW)%PW];};return(a(i,j)*(1-x)+a(i+1,j)*x)*(1-y)+(a(i,j+1)*(1-x)+a(i+1,j+1)*x)*y;}
static void flou(VF&v,int n,int R){VF t(v.size());for(int k=0;k<2;k++)for(int ax=0;ax<2;ax++){const int p=ax?n:1,q=ax?1:n;
 #pragma omp parallel for
 for(int j=0;j<n;j++){double s=0;auto at=[&](int i){return v[(size_t)j*q+(size_t)min(n-1,max(0,i))*p];};for(int i=-R;i<=R;i++)s+=at(i);for(int i=0;i<n;i++){t[(size_t)j*q+(size_t)i*p]=s/(2*R+1);s+=at(i+R+1)-at(i-R);}}v.swap(t);}}
// grille deux fois plus fine : interpolation entre centres de mailles
static F lire2(const VF&a,int m,int i,int j){F x=cl((i+.5f)/2-.5f,0,m-1.001f),y=cl((j+.5f)/2-.5f,0,m-1.001f);int p=x,q=y;x-=p;y-=q;const F*r=&a[q*(size_t)m+p];return(r[0]*(1-x)+r[1]*x)*(1-y)+(r[m]*(1-x)+r[m+1]*x)*y;}
int main(int ac,char**av){const bool zo=ac>4&&string(av[1])=="zone";PZ.resize(PW*PH);{FILE*f=fopen("out/terre.bin","rb");if(!f||fread(PZ.data(),4,PZ.size(),f)!=PZ.size()){puts("out/terre.bin illisible : lancer ./terre");return 1;}fclose(f);}
 const int NF=zo?600:1200;const F LC=zo?1200e3f:12000e3f,OX=zo?atof(av[3])*1e3f:0,OY=zo?atof(av[4])*1e3f:0,ri=917,re=1028; // densité de la glace et de l'eau de mer
 for(int sud=zo?string(av[2])=="sud":0;sud<(zo?string(av[2])=="sud"?2:1:2);sud++){VF H,B,S,V,FL,T0,cou;int nh=0;
  for(int niv=zo?2:0;niv<3;niv++){const int n=NF>>(2-niv);const F dx=LC/n;VF b0(n*n);T0.assign(n*n,0);VF ab(n*n),mou(n*n);
   #pragma omp parallel for
   for(int j=0;j<n;j++)for(int i=0;i<n;i++){size_t k=j*(size_t)n+i;F x=OX-LC/2+(i+.5f)*dx,y=OY-LC/2+(j+.5f)*dx,t=min(3.1f,hypotf(x,y)/RT),lo=atan2f(y,x),u=x/1e5f,v=y/1e5f; // u, v en centaines de km
     F la=(sud?-1:1)*(1.5707963f-t),z=lit(cl(la,-1.57f,1.57f),lo); // même côte que ./terre
     // relief et vallées plus fins que la planète : massifs, auges qui guideront les fleuves de glace
     F m=fb(u/2.6f,v/2.6f,920+sud,zo?9:6),r=1-fabsf(fb(u/3.1f,v/3.1f,930+sud,zo?6:4))*4,am=z>-300?(20+.12f*max(0.f,z))*sm(0,60,fabsf(z)):.03f*min(3000.f,-z);z+=am*1.5f*m-(z>-600?1:0)*sm(.55f,1,r)*(80+.26f*max(0.f,z))*sm(.60f,.80f,fabsf(la));if(zo&&z>-500){F r2=1-fabsf(fb(u/.62f,v/.62f,960+sud,4))*4;z-=sm(.45f,1,r2)*(90+.34f*max(0.f,z))-.60f*max(0.f,z)*fb(u/.40f,v/.40f,961+sud,6);} // auges des glaciers de côte
     b0[k]=z;mou[k]=.25f+3.5f*sm(.5f,1,r)+(z<0?1.2f:0);
     F s=sinf(1.5707963f-hypotf(x,y)/RT);T0[k]=27.5f-44*powf(max(0.f,s),3.2f)+1.6f*fb(u/9,v/9,940+sud,3);ab[k]=z>0;}
   flou(ab,n,max(1,int(260e3f/dx)));for(int j=0;j<n;j++)for(int i=0;i<n;i++){F u=(OX-LC/2+(i+.5f)*dx)/1e5f,v=(OY-LC/2+(j+.5f)*dx)/1e5f;ab[j*n+i]+=.20f*fb(u/1.1f,v/1.1f,970+sud,zo?7:4);} // front de barrière découpé : golfes et caps
   for(int i=0;i<n*n;i++)T0[i]+=6*sm(.45f,.95f,ab[i]); // au cœur des terres, l'été est chaud et la glace y fond
   for(int i=0;i<n*n;i++)if(ab[i]>.30f)b0[i]=mix(b0[i],max(b0[i],-700.f+.05f*b0[i]),sm(.30f,.45f,ab[i])); // cuvette fermée au milieu des terres : comblée de sédiments
   VF nH(n*n),nB(n*n);for(int j=0;j<n;j++)for(int i=0;i<n;i++)if(niv&&!zo)nH[j*n+i]=lire2(H,nh,i,j);H.swap(nH);B=b0;auto enfonce=[&]{VF q=H;flou(q,n,max(1,int(120e3f/dx)));for(int i=0;i<n*n;i++)B[i]=b0[i]-.27f*q[i];};if(niv&&!zo)enfonce();nh=n;
   if(zo){VF g;{const int m=1200;FILE*f=fopen(sud?"out/pole_sud.bin":"out/pole_nord.bin","rb");g.resize(m*(size_t)m*6);if(!f||fread(g.data(),4,g.size(),f)!=g.size()){puts("lancer d'abord ./poles");return 1;}fclose(f);
     auto q=[&](int c,F x,F y){F a=cl((x+6e6f)/1e4f-.5f,0,m-1.001f),b=cl((y+6e6f)/1e4f-.5f,0,m-1.001f);int i=a,j=b;a-=i;b-=j;const F*p=&g[(c*(size_t)m+j)*m+i];return(p[0]*(1-a)+p[1]*a)*(1-b)+(p[m]*(1-a)+p[m+1]*a)*b;};
     for(int j=0;j<n;j++)for(int i=0;i<n;i++){size_t k=j*(size_t)n+i;F x=OX-LC/2+(i+.5f)*dx,y=OY-LC/2+(j+.5f)*dx;H[k]=q(2,x,y);} // enfoncement repris du calcul large
     flou(H,n,60);for(int i=0;i<n*n;i++)B[i]=b0[i]-.27f*H[i];for(int j=0;j<n;j++)for(int i=0;i<n;i++){size_t k=j*(size_t)n+i;F x=OX-LC/2+(i+.5f)*dx,y=OY-LC/2+(j+.5f)*dx,h=q(2,x,y);H[k]=h<30?0:q(3,x,y)>.5f?h:max(0.f,q(1,x,y)-B[k]);}}}
   // courants marins : ils portent l'eau tiède vers le pôle sur la rive est des océans et ramènent l'eau froide sur la rive ouest
   cou.assign(n*n,0);
   #pragma omp parallel for schedule(dynamic,16)
   for(int j=0;j<n;j++)for(int i=0;i<n;i++){size_t k=j*(size_t)n+i;if(b0[k]>0)continue;F x=OX-LC/2+(i+.5f)*dx,y=OY-LC/2+(j+.5f)*dx,t=hypotf(x,y)/RT,lo=atan2f(y,x),d[2]={2.2f,2.2f};for(int e=0;e<2;e++)for(F a=.03f;a<2.2f;a+=.03f)if(lit((sud?-1:1)*(1.5707963f-t),remainderf(lo+(e?a:-a),6.2831853f))>0){d[e]=a;break;}cou[k]=5.5f*(d[0]-d[1])/(d[0]+d[1])*sm(.10f,.30f,t);} // d[0] : terre vers l'ouest
   flou(cou,n,max(1,int(150e3f/dx)));
   S.assign(n*n,0);V.assign(n*n,0);FL=V;VF D(n*n),FX(n*n),FY(n*n);const F duree=niv==0?60000:zo?260:niv==1?5000:700,Dm=niv==0?1.6e8f:zo?4e7f:niv==1?1.2e8f:9e7f,id=1/dx;F t=0;long it=0;
   while(t<duree){if(niv==0&&it%300==299)enfonce();F dm=1;
    #pragma omp parallel for
    for(int i=0;i<n*n;i++){bool f=H[i]*ri<-B[i]*re;FL[i]=f;S[i]=f?H[i]*(1-ri/re):B[i]+H[i];}
    #pragma omp parallel for reduction(max:dm)
    for(int j=1;j<n-1;j++)for(int i=j*n+1;i<j*n+n-1;i++){F h=H[i];if(h<1){D[i]=0;continue;}F sx=(S[i+1]-S[i-1])*.5f*id,sy=(S[i+n]-S[i-n])*.5f*id,q=min(1e-3f,sx*sx+sy*sy),h2=h*h;D[i]=min(Dm,FL[i]?6e4f*h:h2*h*q*(2.9e-5f*h2+260*mou[i]));dm=max(dm,D[i]);}
    const F dt=min(40.f,.21f*dx*dx/dm);
    #pragma omp parallel for
    for(int j=1;j<n-1;j++)for(int i=j*n+1;i<j*n+n-1;i++){F u=S[i]-S[i+1],v=S[i]-S[i+n],l=.2f*dx/dt;FX[i]=cl((u>0?D[i]:D[i+1])*u*id,-l*H[i+1],l*H[i]);FY[i]=cl((v>0?D[i]:D[i+n])*v*id,-l*H[i+n],l*H[i]);}
    #pragma omp parallel for
    for(int j=2;j<n-2;j++)for(int i=j*n+2;i<j*n+n-2;i++){F Tm=T0[i]-.0065f*max(0.f,S[i]),ete=Tm+6+10*sm(0,-25,T0[i]);bool f=FL[i],mer=B[i]<0&&(f||H[i]<1);
     // neige : l'air froid est sec ; fonte d'été ; sous une barrière, l'océan ronge la glace, peu dans une baie, beaucoup au large
     F m=.95f*expf(.052f*min(0.f,Tm))*sm(4,-5,Tm)-.55f*max(0.f,ete);if(mer)m=min(m,.5f)-mix(45,.30f,sm(.08f,.36f,ab[i]))-1.2f*max(0.f,T0[i]+cou[i]+8);
     H[i]=max(0.f,H[i]+dt*(m+(FX[i-1]-FX[i]+FY[i-n]-FY[i])*id));}
    t+=dt;it++;}
   for(int j=2;j<n-2;j++)for(int i=j*n+2;i<j*n+n-2;i++)V[i]=H[i]>20?hypotf(FX[i]+FX[i-1],FY[i]+FY[i-n])*.5f/H[i]:0;
   double a=0,c=0,vo=0,g=0;for(int i=0;i<n*n;i++)if(H[i]>30){(FL[i]?c:a)+=dx*dx/1e12;vo+=(double)H[i]*dx*dx/1e15;g=max(g,(double)H[i]);}printf("%s %2.0f km : %ld pas, calotte %.2f M km2, barrières flottantes %.2f M km2, volume %.2f M km3, épaisseur max %.0f m\n",sud?"sud ":"nord",dx/1e3f,it,a,c,vo,g);fflush(stdout);}
  const int n=NF;VF bq(n*n);for(int j=0;j<n;j++)for(int i=0;i<n;i++){size_t k=j*(size_t)n+i;if(H[k]<30)H[k]=0;bool f=FL[k]&&H[k]>0;FL[k]=f;S[k]=f?H[k]*(1-ri/re):B[k]+H[k];bq[k]=B[k]<0&&H[k]==0?sm(-8.f,-12.5f,T0[k]+cou[k]+3.2f*fb(i/38.f,j/38.f,950+sud,5)):0;}
  for(size_t i=0;i<S.size();i++)if(!isfinite(S[i])||(H[i]>0&&!FL[i]&&S[i]<B[i])){printf("glace incohérente en %zu\n",i);return 1;}
  FILE*f=fopen(zo?"out/pole_zone.bin":sud?"out/pole_sud.bin":"out/pole_nord.bin","wb");for(VF*q:{&B,&S,&H,&FL,&V,&bq})fwrite(q->data(),4,q->size(),f);fclose(f);}
}
