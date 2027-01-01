// SFM spends more time on packing the PNGs of an export than on drawing them, as Qt packs as hard as it can. Packed less hard they hold
// the same picture, take a little more room and are written several times as fast
#include <windows.h>
#include <string.h>

typedef int(__cdecl *PackFn)(void *stream, int level, int method, int window, int memory, int strategy, const char *version, int size);
static PackFn pack;

static int __cdecl PackQuickly(void *stream, int, int method, int window, int memory, int strategy, const char *version, int size)
{
	return pack(stream, 1, method, window, memory, strategy, version, size);
}

// Puts the function above in the list of what QtGui4.dll uses of others
static bool TakePlace()
{
	BYTE *qt = (BYTE *)GetModuleHandleA("QtGui4.dll");
	if (!qt)
		return false;
	IMAGE_NT_HEADERS *head = (IMAGE_NT_HEADERS *)(qt + ((IMAGE_DOS_HEADER *)qt)->e_lfanew);
	IMAGE_DATA_DIRECTORY &list = head->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
	if (!list.VirtualAddress)
		return false;
	for (IMAGE_IMPORT_DESCRIPTOR *from = (IMAGE_IMPORT_DESCRIPTOR *)(qt + list.VirtualAddress); from->Name; from++)
	{
		if (!from->OriginalFirstThunk)
			continue;
		IMAGE_THUNK_DATA *name = (IMAGE_THUNK_DATA *)(qt + from->OriginalFirstThunk), *at = (IMAGE_THUNK_DATA *)(qt + from->FirstThunk);
		for (; name->u1.AddressOfData; name++, at++)
		{
			if (IMAGE_SNAP_BY_ORDINAL(name->u1.Ordinal) || strcmp((char *)((IMAGE_IMPORT_BY_NAME *)(qt + name->u1.AddressOfData))->Name, "deflateInit2_"))
				continue;
			DWORD old;
			if (!VirtualProtect(&at->u1.Function, sizeof(void *), PAGE_READWRITE, &old))
				return false;
			pack = (PackFn)at->u1.Function;
			at->u1.Function = (DWORD)PackQuickly;
			VirtualProtect(&at->u1.Function, sizeof(void *), old, &old);
			return true;
		}
	}
	return false;
}

// Only asked for by a shot with settings, so SFM is left as it is where nothing of this is used. QtGui4.dll would go on calling this file
// after SFM had unloaded it, so from then on it can't be
void QuickPictures()
{
	static bool done;
	HMODULE stays;
	if (!done && GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCSTR)PackQuickly, &stays))
		TakePlace();
	done = true;
}
