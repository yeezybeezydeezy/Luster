// Loads this file a second time, as a shader library. SFM calls Load when it reads the .vdf in addons.
#include <windows.h>
#include "engine/iserverplugin.h"
#include "materialsystem/imaterialsystem.h"
#include "materialsystem/ishadersystem.h"

// The cast below finds SFM's own class by this name
class CShaderSystem : public IShaderSystemInternal
{
public:
	virtual bool LoadShaderDLL(const char *path, const char *pathID, bool mod) = 0;
};

static HMODULE module;

// SFM reads compiled shaders from its platform folder only. This adds the folder that holds addons/ and shaders/.
static void AddShaderFolder(const char *dll)
{
	char folder[MAX_PATH];
	strcpy_s(folder, dll);
	for (int i = 0; i < 2; i++)
		if (char *end = strrchr(folder, '\\'))
			*end = 0;
	HMODULE stdio = GetModuleHandleA("filesystem_stdio.dll");
	CreateInterfaceFn factory = stdio ? (CreateInterfaceFn)GetProcAddress(stdio, "CreateInterface") : NULL;
	void *files = factory ? factory("VFileSystem017", NULL) : NULL;
	typedef void(__thiscall * AddSearchPathFn)(void *, const char *path, const char *id, int toTail);
	if (files)
		(*(AddSearchPathFn **)files)[10](files, folder, "PLATFORM", 1);
}

static bool LoadShaders(CreateInterfaceFn factory)
{
	IMaterialSystem *system = (IMaterialSystem *)factory(MATERIAL_SYSTEM_INTERFACE_VERSION, NULL);
	if (!system)
		return false;
	CShaderSystem *loader = dynamic_cast<CShaderSystem *>(static_cast<IShaderSystem *>(system->QueryInterface(SHADERSYSTEM_INTERFACE_VERSION)));
	char path[MAX_PATH];
	GetModuleFileNameA(module, path, sizeof(path));
	AddShaderFolder(path);
	return loader && loader->LoadShaderDLL(path, "GAME", true);
}

// This is a copy, name_12345678.dll, that the script made of name.bin. SFM knows nothing of it and leaves it behind when the item is removed
static bool Installed()
{
	char path[MAX_PATH];
	GetModuleFileNameA(module, path, sizeof(path));
	char *end = strrchr(path, '_');
	if (!end || strchr(end, '\\'))
		return true;
	strcpy_s(end, path + sizeof(path) - end, ".bin");
	return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
}

class CPlugin : public IServerPluginCallbacks
{
public:
	bool Load(CreateInterfaceFn factory, CreateInterfaceFn) override { return Installed() && LoadShaders(factory); }
	void Unload() override {}
	void Pause() override {}
	void UnPause() override {}
	const char *GetPluginDescription() override { return "Shaders by Wellby"; }
	void LevelInit(const char *) override {}
	void ServerActivate(edict_t *, int, int) override {}
	void GameFrame(bool) override {}
	void LevelShutdown() override {}
	void ClientActive(edict_t *) override {}
	void ClientFullyConnect(edict_t *) override {}
	void ClientDisconnect(edict_t *) override {}
	void ClientPutInServer(edict_t *, const char *) override {}
	void SetCommandClient(int) override {}
	void ClientSettingsChanged(edict_t *) override {}
	PLUGIN_RESULT ClientConnect(bool *, edict_t *, const char *, const char *, char *, int) override { return PLUGIN_CONTINUE; }
	PLUGIN_RESULT ClientCommand(edict_t *, const CCommand &) override { return PLUGIN_CONTINUE; }
	PLUGIN_RESULT NetworkIDValidated(const char *, const char *) override { return PLUGIN_CONTINUE; }
	void OnQueryCvarValueFinished(QueryCvarCookie_t, edict_t *, EQueryCvarValueStatus, const char *, const char *) override {}
	void OnEdictAllocated(edict_t *) override {}
	void OnEdictFreed(const edict_t *) override {}
};
EXPOSE_SINGLE_INTERFACE(CPlugin, IServerPluginCallbacks, INTERFACEVERSION_ISERVERPLUGINCALLBACKS);

// The same from SFM's Python, for when no plugins are loaded: ctypes.CDLL(this).Start()
extern "C" __declspec(dllexport) bool Start()
{
	HMODULE system = GetModuleHandleA("materialsystem.dll");
	CreateInterfaceFn factory = system ? (CreateInterfaceFn)GetProcAddress(system, "CreateInterface") : NULL;
	return factory && LoadShaders(factory);
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID)
{
	if (reason == DLL_PROCESS_ATTACH)
		module = instance;
	return TRUE;
}
