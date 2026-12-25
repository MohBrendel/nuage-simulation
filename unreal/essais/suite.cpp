// Ce que le jeu fait de lui-meme : heure et saisons, mailles plus fines en route, bac a sable, calcul qui s'emballe
#define private public
#define protected public
#include "../Nuages/Source/Nuages/Nuages.cpp"
#include "../Nuages/Source/Nuages/Menu.cpp"
static void ici(const char*n){printf("ETAPE %s\n",n);fflush(stdout);}
static bool pres(double a,double b,double e=1.){if(std::abs(a-b)<=e)return true;fprintf(stderr,"%g au lieu de %g\n",a,b);return false;}
int main(){
 ANuages a;a.Depart="bac";UTextureRenderTargetVolume x,y,z;UMaterialInterface m;a.Image=&x;a.Glisse=&y;a.Bruit=&z;a.Matiere=&m;UTextureRenderTarget2D n1,n2;a.Nue=&n1;a.NueLoin=&n2;a.MatiereOmbre=&m;a.MatiereNuit=&m;a.MatiereEclair=&m;a.BeginPlay();
 auto tourne=[&](int n){for(int i=0;i<n;i++){a.Tick(.04f);gMonde->t+=.2;}};
 ici("scene");tourne(40);assert(a.Finesses.Contains(150));const double h=a.Horloge,H=a.Simu->Lis().Apres;const int N=a.Simu->N;const FVector2f rep=a.Simu->Base.p_repere;assert(H>0);
 ici("affine");a.Affine(150);assert(a.Simu->N==N*3/2&&a.Finesse==150&&a.Simu->Lis().Apres>=H);a.Tick(.04f);assert(!a.Simu->Vieux&&a.Horloge>=h&&a.Simu->ReliefN==200&&a.Simu->Base.p_repere.X==rep.X);
 ici("suite");tourne(30);assert(a.Simu->Lis().Apres>H);
 ici("vite");a.Affine(100);a.Affine(125);a.Tick(.04f);assert(a.Finesse==125&&!a.Simu->Vieux);tourne(5);a.Affine(100);tourne(5);assert(a.Simu->N==N);
 ici("saison");assert(a.Regard.Ecart==0);a.bJournee=true;a.DureeJour=59;a.Heure=12;a.JourAnnee=172;a.Latitude=45;a.Tick(0.f);assert(pres(a.HautSoleil,68.4)&&pres(a.CapSoleil,180));
 a.Heure=6;a.JourAnnee=80;a.Tick(0.f);assert(pres(a.HautSoleil,0)&&pres(a.CapSoleil,90));a.Heure=18;a.Tick(0.f);assert(pres(a.CapSoleil,270));
 a.JourAnnee=22;a.Tick(0.f);assert(pres(a.Regard.Ecart,-22.5)&&a.Regard.Sol.X<500&&a.Regard.Sol.Z>.9);a.Latitude=-45;a.Tick(0.f);assert(pres(a.Regard.Ecart,0));a.Heure=12;a.Tick(0.f);assert(pres(a.CapSoleil,0,2)||pres(a.CapSoleil,360,2));a.Latitude=45;tourne(200);assert(a.Simu->Ecart<-3);
 a.Heure=23.9f;a.DureeSaison=1;a.DureeJour=1;const float j=a.JourAnnee;a.Tick(1.f);assert(a.Heure<1&&a.JourAnnee>j);
 ici("bac");const int n=a.Bac.Num();a.Vide();assert(a.Bac.Num()==0);a.Remet();assert(a.Bac.Num()==n&&a.Enleves.Num()==0);a.Choisi=0;a.Supprime();assert(a.Bac.Num()==n-1);a.Remet();assert(a.Bac.Num()==n);a.Depart="autre";const FString F=a.FichierBac();a.Depart="bac";assert(!(F==a.FichierBac()));
 ici("emballe");tourne(3);a.Simu->Heures.bArret=true;const double fin=a.Simu->Heure;ici("fige");tourne(3);assert(a.Simu->Heure==fin);a.Affine(150);assert(a.Finesse==100);
 a.EndPlay(EEndPlayReason::Quit);puts("FIN");}
