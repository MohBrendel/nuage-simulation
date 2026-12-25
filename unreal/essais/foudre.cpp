#define private public
#define protected public
#include "../Nuages/Source/Nuages/Nuages.cpp"
#include "../Nuages/Source/Nuages/Menu.cpp"
int main(){ANuages a;a.Depart="orage";UTextureRenderTargetVolume x,y,z;UMaterialInterface m;a.Image=&x;a.Glisse=&y;a.Bruit=&z;a.Matiere=&m;UTextureRenderTarget2D n1,n2;a.Nue=&n1;a.NueLoin=&n2;a.MatiereOmbre=&m;a.MatiereNuit=&m;a.MatiereEclair=&m;a.BeginPlay();
 puts("PRET");int nb=0;double fort=0,calme=0;
 for(int i=0;i<1500;i++){if(i%200==100&&!a.Prepare.IsValid()&&a.Simu){a.Frappe(FVector(300000.*(i/200),100000,20000),FVector2D(2000,0));nb++;}a.Tick(1/30.f);gMonde->t+=1/30.;gOnde->OnSoundWaveProceduralUnderflow.f(gOnde,3200);if(i<90)calme=std::max(calme,gOnde->e);else fort=std::max(fort,gOnde->e);
  if(i%200==105)printf("ECLAIR force %.2f coups %d couleur %.2f %.2f %.2f tronc visible, crete %.2f\n",a.Eclair.Force,a.Eclair.Coups.Num(),a.Eclair.Couleur.R,a.Eclair.Couleur.G,a.Eclair.Couleur.B,gOnde->e);}
 fprintf(stderr,"SON %.1f s, calme %.3f fort %.3f\n",gOnde->recu/4/48000.,calme,fort);assert(nb>3&&fort>.5&&calme>0&&calme<fort);a.EndPlay(EEndPlayReason::Quit);puts("FIN");}
