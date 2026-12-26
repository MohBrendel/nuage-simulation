// Ouvre une scene et ecrit chaque operation : essai <scene> <secondes de meteo par image> <images> [hauteur du soleil]
#define private public
#define protected public
#include "plugin.h"
int main(int c,char**v){ANuages a;a.Depart=v[1];UTextureRenderTargetVolume x,y,z;UMaterialInterface m;a.Image=&x;a.Glisse=&y;a.Bruit=&z;a.Matiere=&m;UTextureRenderTarget2D n1,n2,n3;a.Nue=&n1;a.NueLoin=&n2;a.Reflet=&n3;a.MatiereOmbre=&m;a.MatiereNuit=&m;struct B:ANuages{};((B&)a).BeginPlay();if(a.Simu)a.Simu->Lointain.Reset();
 if(c>4){a.HautSoleil=atof(v[4]);}a.Vitesse=a.Allure=atof(v[2])/.04;
 for(int i=0;i<atoi(v[3]);i++){a.Tick(.04f);gMonde->t+=1/60.;if(c>3)printf("IMAGE %d\n",i);}if(getenv("ATELIER")){a.NomScene="Essai d\"atelier";a.Atelier.Add("RESOLUTION",64);a.Atelier.Add("BULLE",3);a.Atelier.Add("formation",1);a.Atelier.Add("relief",.4f);a.Genere();gMonde->t+=1;a.Tick(.1f);printf("ETAT %s %g DEPART %s N %d\n",*a.Etat,a.Progres,*a.Depart,a.Choix.Num());return 0;}a.OuvreMenu();a.ChangeScene("cirrus");a.Tick(.1f);a.EndPlay(EEndPlayReason::Quit);puts("FIN");}
