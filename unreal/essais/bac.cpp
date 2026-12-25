#define private public
#define protected public
#include "../Nuages/Source/Nuages/Nuages.cpp"
#include "../Nuages/Source/Nuages/Menu.cpp"
template<class T>void ec(FILE*f,const char*n,const T&v){int k=v.Num();fprintf(f,"%-8s",n);fwrite(&k,4,1,f);fwrite(v.GetData(),4,k,f);}
int main(int c,char**v){ANuages a;a.Depart="bac";UTextureRenderTargetVolume x,y,z;UMaterialInterface m;a.Image=&x;a.Glisse=&y;a.Bruit=&z;a.Matiere=&m;UTextureRenderTarget2D n1,n2;a.Nue=&n1;a.NueLoin=&n2;a.MatiereOmbre=&m;a.MatiereNuit=&m;a.BeginPlay();
 for(int i=0;i<4;i++){a.Tick(1/60.f);gMonde->t+=.2;printf("IMAGE %d\n",i);}
 if(c>2)a.VentCap=atof(v[2]);if(c>3)a.VentForce=atof(v[3]);
 a.bBacChange=true;gMonde->t+=1;a.EnvoieBac();auto M=a.Simu->Modele;assert(M);FILE*f=fopen(v[1],"wb");ec(f,"zones",M->Zones);ec(f,"haut",M->Haut);ec(f,"sol",M->Sol);ec(f,"relief",M->Relief);ec(f,"marques",M->Marques);TArray<float>q{(float)M->ReliefN,M->ReliefMax,(float)M->Vent.X,(float)M->Vent.Y,(float)a.HautSoleil,(float)a.CapSoleil,a.Demi};ec(f,"divers",q);fclose(f);
 // saisir, poser, effacer, relire
 int n=a.Bac.Num();a.Choisi=0;a.Supprime();assert(a.Bac.Num()==n-1);a.Bac[0].X=1234;a.bBacChange=true;gMonde->t+=1;a.EnvoieBac();a.LitBac();printf("RELU %d objets, X %g, vent %g cap %g\n",a.Bac.Num(),a.Bac[0].X,a.VentForce,a.VentCap);assert(a.Bac.Num()==n-1&&a.Bac[0].X==1234);
 {APlayerController C;C.curseur=C.gauche=C.vient=true;a.Bac.Reset();a.Outil=0;bool t=a.Modele(&C);assert(t&&a.Bac.Num()==1&&a.Bac[0].Sorte==0&&a.Outil<0);printf("POSE %g %g\n",a.Bac[0].X,a.Bac[0].Y);
  float x=a.Bac[0].X;C.vient=false;a.Prise.X=500;a.Modele(&C);printf("GLISSE %g\n",a.Bac[0].X-x);C.gauche=false;assert(!a.Modele(&C));C.gauche=C.vient=true;a.Choisi=-1;a.Bac[0].X=x;a.Bac[0].Y+=300;assert(a.Modele(&C)&&a.Choisi==0);a.Bac[0].X=9000;a.Bac[0].Y=9000;C.gauche=false;a.Modele(&C);C.gauche=true;assert(!a.Modele(&C));
  a.Outil=7;a.Bac.Reset();C.curseur=false;assert(!a.Modele(&C)&&a.Bac.Num()==0);}
 puts("SCI");a.OuvreScience();for(int k:{9,1,13}){a.Science.Coupes=k;a.Tick(.1f);gMonde->t+=.1;}a.Science.Vecteurs=0;a.Science.Coupes=8;assert(a.Regard.bNuage);a.Science.bNuage=false;a.Tick(.1f);assert(!a.Regard.bNuage);a.OuvreScience();a.Tick(.1f);assert(a.Regard.bNuage);puts("SCIFIN");
 a.OuvreMenu();a.Tick(.1f);a.ChangeScene("cumulus");a.Tick(.1f);assert(!a.bTerre);a.ChangeScene("bac");a.Tick(.1f);assert(a.bTerre);a.EndPlay(EEndPlayReason::Quit);puts("FIN");}
