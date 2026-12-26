// Le module, et l'inscription des programmes de la carte graphique.
#include "Simu.h"

#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "ShaderCore.h"

DEFINE_LOG_CATEGORY(LogNuages);

class FNuagesModule : public IModuleInterface
{
	virtual void StartupModule() override
	{
		AddShaderSourceDirectoryMapping(TEXT("/Plugin/Nuages"), FPaths::Combine(IPluginManager::Get().FindPlugin(TEXT("Nuages"))->GetBaseDir(), TEXT("Shaders")));
	}
};
IMPLEMENT_MODULE(FNuagesModule, Nuages)

IMPLEMENT_GLOBAL_SHADER(FNuageCS, "/Plugin/Nuages/Nuage.usf", "Calcule", SF_Compute);
IMPLEMENT_GLOBAL_SHADER(FNuageVueCS, "/Plugin/Nuages/Vue.usf", "Dessine", SF_Compute);
IMPLEMENT_GLOBAL_SHADER(FNuagePluieCS, "/Plugin/Nuages/Pluie.usf", "Dessine", SF_Compute);
IMPLEMENT_GLOBAL_SHADER(FNuageScienceCS, "/Plugin/Nuages/Science.usf", "Dessine", SF_Compute);

/** Les scenes : dans le plugin pour l'editeur, a cote du jeu une fois compile (installe.py --jeu les y copie). */
FString NuagesDonnees()
{
#if WITH_EDITOR
	return FPaths::Combine(IPluginManager::Get().FindPlugin(TEXT("Nuages"))->GetBaseDir(), TEXT("Donnees"));
#else
	return FPaths::Combine(FPaths::ProjectContentDir(), TEXT("NuagesDonnees"));
#endif
}
