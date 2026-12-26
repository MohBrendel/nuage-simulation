// Ce que le jeu fait de lui-meme : heure et saisons, mailles plus fines en route, bac a sable, calcul qui s'emballe
#define private public
#define protected public
#include "plugin.h"
static void ici(const char*n){printf("ETAPE %s\n",n);fflush(stdout);}
static bool pres(double a,double b,double e=1.){if(std::abs(a-b)<=e)return true;fprintf(stderr,"%g au lieu de %g\n",a,b);return false;}
int main(){
 ANuages a;a.Depart="bac";UTextureRenderTargetVolume x,y,z;UMaterialInterface m;a.Image=&x;a.Glisse=&y;a.Bruit=&z;a.Matiere=&m;UTextureRenderTarget2D n1,n2,n3;a.Nue=&n1;a.NueLoin=&n2;a.Reflet=&n3;a.MatiereOmbre=&m;a.MatiereNuit=&m;a.MatiereEclair=&m;a.BeginPlay();
 auto tourne=[&](int n){for(int i=0;i<n;i++){a.Tick(.04f);gMonde->t+=.2;}};
 ici("scene");tourne(40);assert(a.Finesses.Contains(150));const double h=a.Horloge,H=a.Simu->Lis().Apres;const int N=a.Simu->N;const FVector2f rep=a.Simu->Base.p_repere;assert(H>0);
 ici("affine");a.Affine(150);assert(a.Simu->N==N*3/2&&a.Finesse==150&&a.Simu->Lis().Apres>=H);a.Tick(.04f);assert(!a.Simu->Vieux&&a.Horloge>=h&&a.Simu->ReliefN==200&&a.Simu->Base.p_repere.X==rep.X);
 ici("suite");tourne(30);assert(a.Simu->Lis().Apres>H);
 ici("vite");a.Affine(100);a.Affine(125);a.Tick(.04f);assert(a.Finesse==125&&!a.Simu->Vieux);tourne(5);a.Affine(100);tourne(5);assert(a.Simu->N==N);
 ici("saison");assert(a.Regard.Ecart==0);a.bJournee=true;a.DureeJour=59;a.Heure=12;a.JourAnnee=172;a.Latitude=45;a.Tick(0.f);assert(pres(a.HautSoleil,68.4)&&pres(a.CapSoleil,180));
 a.Heure=6;a.JourAnnee=80;a.Tick(0.f);assert(pres(a.HautSoleil,0)&&pres(a.CapSoleil,90));a.Heure=18;a.Tick(0.f);assert(pres(a.CapSoleil,270));
 a.JourAnnee=22;a.Tick(0.f);assert(pres(a.Regard.Ecart,-22.5)&&a.Regard.Sol.X<500&&a.Regard.Sol.Z>.9);a.Latitude=-45;a.Tick(0.f);assert(pres(a.Regard.Ecart,0));a.Heure=12;a.Tick(0.f);assert(pres(a.CapSoleil,0,2)||pres(a.CapSoleil,360,2));a.Latitude=45;tourne(200);assert(a.Simu->Ecart<-3);
 a.Heure=23.9f;a.DureeSaison=1;a.DureeJour=1;const float j=a.JourAnnee;a.Tick(1.f);assert(a.Heure<1&&a.JourAnnee>j);
 a.Heure=12;a.DureeJour=59;a.DureeSaison=0;a.bJournee=false;
 ici("recule");tourne(40);{const auto Q=a.Simu->Lis();const double la=a.Horloge;assert(a.Simu->Souvenirs.Num()>2&&Q.Debut<Q.Avant);a.bRecule=true;tourne(6);assert(a.Horloge<la);for(int i=0;i<4000&&a.Horloge>Q.Debut+1e-6;i++)a.Tick(.04f);assert(pres(a.Horloge,Q.Debut,1e-3));a.bRecule=false;tourne(3);assert(a.Horloge>Q.Debut);
  a.Simu->Souvenirs.v.resize(1);const auto un=a.Simu->Souvenirs[0];for(int i=0;i<500;i++){a.Simu->Heures.Apres=1000+10*i;a.Simu->Retient();}const auto&S=a.Simu->Souvenirs;assert(S.Num()<=200&&S[0].Heure==un.Heure);for(int i=1;i<S.Num();i++)assert(S[i].Heure>S[i-1].Heure);printf("SOUVENIRS %d, trous %g puis %g s\n",S.Num(),S[2].Heure-S[1].Heure,S[S.Num()-1].Heure-S[S.Num()-2].Heure);}
 a.ChangeScene("bac");tourne(20);
 ici("tombe");a.SolBlanc=0;{const float nu=a.Regard.Sol.X;for(int i=0;i<200;i++)a.Tick(.1f);assert(pres(a.Regard.Ici.Y,4,.1)&&a.SolBlanc>0&&a.Regard.Sol.X<nu);}
 ici("reglages");printf("ETAGE %g %g\n",a.Etage.X,a.Etage.Y);assert(a.Etage.Y>a.Etage.X&&a.Etage.X>0);for(int k=0;k<7;k++){a.Va(k);a.Tick(.04f);}for(int k=0;k<6;k++){a.Lumiere(k);assert(a.CapSoleil>=0&&a.CapSoleil<360);a.Tick(.04f);}
 ici("azote");{using NuagesFoudre::Azote;const auto s=Azote(500),b=Azote(25000),r=Azote(75000);assert(s.B>s.R&&s.R>1.5*s.V&&b.B>b.V&&b.V>b.R&&r.R>4*r.B&&r.R>4*r.V&&Azote(45000).B>Azote(45000).R);}      // violet au sol, bleu au-dessus des nuages, rouge seulement tres haut
 ici("genres");a.Lumiere(0);a.Eclairs=0;for(int k=0;k<NuagesFoudre::NB_GENRES;k++){a.EclairVoulu=k;a.Tick(.04f);assert(a.EclairVoulu<0);for(int i=0;i<30;i++){a.Tick(.04f);gMonde->t+=.04;}assert(a.Eclair.Genre==k&&a.Eclair.Coups.Num()>0);if(k<=NuagesFoudre::NAPPE||k==NuagesFoudre::HALO||k==NuagesFoudre::ELFE)assert(a.Poses[0]==0);else assert(a.Poses[0]+a.Poses[1]+a.Poses[2]==a.Claque->Chemins[0].Num()+a.Claque->Chemins[1].Num()+a.Claque->Chemins[2].Num()&&a.Poses[0]>0);}
 ici("emporte");{const FVector O=FVector::ZeroVector,T(34,0,0),B(20,0,0);FVector v=O,w=O,s=O;for(int i=0;i<600;i++){v=NuagesPousse(v,T,O,false,.05);w=NuagesPousse(w,B,O,true,.05);s=NuagesPousse(s,T,O,true,.05);}assert(v.X>28&&v.X<34&&w.Size()==0&&s.X>1&&s.X<v.X);const FVector g=NuagesPousse(O,T,O,false,1e6);assert(pres(g.X,34,.01));      // en l'air on prend le vent ; pose, on tient a 72 km/h, pas a 122 ; un pas enorme ne depasse jamais
  tourne(1);assert(a.Secousse.Roll==0&&a.Porte.Size()==0);a.bEmporte=true;tourne(40);printf("EMPORTE elan %.2f roulis %.2f pas %.3f\n",a.Elan.Size(),a.Secousse.Roll,a.Porte.Size());assert(a.Secousse.Roll!=0&&std::abs(a.Secousse.Roll)<15&&a.Porte.Size()>0&&a.Elan.Size()>0&&a.Elan.Size()<12);a.bEmporte=false;a.Tick(.04f);assert(a.Secousse.Roll==0&&a.Elan.Size()==0);}
 ici("bac");const int n=a.Bac.Num();a.Vide();assert(a.Bac.Num()==0);a.Remet();assert(a.Bac.Num()==n&&a.Enleves.Num()==0);a.Choisi=0;a.Supprime();assert(a.Bac.Num()==n-1);a.Remet();assert(a.Bac.Num()==n);a.Depart="autre";const FString F=a.FichierBac();a.Depart="bac";assert(!(F==a.FichierBac()));
 ici("horizon");a.ChangeScene("averse");tourne(3);{FNuageSimu&L=*a.Simu->Lointain;assert(L.N==192&&!L.Image&&L.Vu&&L.VuAir&&L.Cote()>100000);tourne(200);assert(L.Lis().Apres>0);a.Simu->Heures.Repere=FVector2f(L.Scene.Fx-2.f,L.Scene.Fy+1.f);const double h0=a.Horloge;const float g0=a.Regard.Glisse.X,g1=a.Regard.Glisse.Y;a.Tick(.04f);assert(pres(a.Regard.Glisse.X-g0,2*(a.Horloge-h0),.01)&&pres(a.Regard.Glisse.Y-g1,a.Horloge-h0,.01));const FNuageSimu*avant=&L;a.Affine(125);a.Tick(.04f);assert(&*a.Simu->Lointain==avant);}a.ChangeScene("bac");assert(!a.Simu->Lointain);tourne(20);      // l'horizon lointain avance avec la scene, et son chemin suit le repere de l'orage
 ici("emballe");tourne(3);a.Simu->Heures.bArret=true;const double fin=a.Simu->Heure;ici("fige");tourne(3);assert(a.Simu->Heure==fin);a.Affine(150);assert(a.Finesse==100);
 a.EndPlay(EEndPlayReason::Quit);puts("FIN");}
