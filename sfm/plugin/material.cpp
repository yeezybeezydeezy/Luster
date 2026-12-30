// Changes a material while SFM runs, for the window
#include <windows.h>
#include "interface.h"
#include "materialsystem/imaterial.h"
#include "materialsystem/imaterialsystem.h"
#include "tier1/KeyValues.h"
#include "tier0/memdbgon.h"

// vmt is the text of a .vmt file. False when there is no such material
extern "C" __declspec(dllexport) bool SetMaterial(const char *name, const char *vmt)
{
	HMODULE module = GetModuleHandleA("materialsystem.dll");
	CreateInterfaceFn factory = module ? (CreateInterfaceFn)GetProcAddress(module, "CreateInterface") : NULL;
	void *system = factory ? factory(MATERIAL_SYSTEM_INTERFACE_VERSION, NULL) : NULL;
	// SFM has more functions than the headers say before the two used here, so they go by their place
	typedef IMaterial *(__thiscall * FindMaterialFn)(void *, const char *name, const char *group, bool complain, const char *prefix);
	typedef void(__thiscall * SetShaderAndParamsFn)(IMaterial *, KeyValues *);
	IMaterial *material = system ? (*(FindMaterialFn **)system)[77](system, name, NULL, false, NULL) : NULL;
	if (!material || material->IsErrorMaterial())
		return false;
	KeyValues *values = new KeyValues("vmt");
	bool read = values->LoadFromBuffer(name, vmt);
	if (read)
		(*(SetShaderAndParamsFn **)material)[49](material, values);
	values->deleteThis();
	return read;
}
