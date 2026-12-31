// The last picture SFM made, for what is reflected live. SFM draws every sample of a frame into the same buffer, so it has to be kept
// before the next one starts
#include <windows.h>
#include <d3d9.h>
#include "passes.h"

static IDirect3DTexture9 *last, *sample; // ours and SFM's
static bool finished;

static bool Peek(const void *at, void *out, SIZE_T size)
{
	SIZE_T got;
	return ReadProcessMemory(GetCurrentProcess(), at, out, size, &got) && got == size;
}

// The device of the shader API. It has no way to ask for it, so this looks through what it keeps for the one thing with the functions of
// a device. A few of them can be somebody else's: overlays put their own there
static IDirect3DDevice9 *Device()
{
	static IDirect3DDevice9 *found;
	static bool looked;
	if (looked)
		return found;
	looked = true;
	BYTE *api = (BYTE *)GetModuleHandleA("shaderapidx9.dll"), *d3d = (BYTE *)GetModuleHandleA("d3d9.dll");
	if (!api || !d3d)
		return NULL;
	IMAGE_NT_HEADERS *head = (IMAGE_NT_HEADERS *)(api + ((IMAGE_DOS_HEADER *)api)->e_lfanew);
	DWORD size = ((IMAGE_NT_HEADERS *)(d3d + ((IMAGE_DOS_HEADER *)d3d)->e_lfanew))->OptionalHeader.SizeOfImage;
	IMAGE_SECTION_HEADER *part = IMAGE_FIRST_SECTION(head);
	for (int i = 0; i < head->FileHeader.NumberOfSections; i++, part++)
	{
		if (!(part->Characteristics & IMAGE_SCN_MEM_WRITE))
			continue;
		void **at = (void **)(api + part->VirtualAddress), **end = at + part->Misc.VirtualSize / sizeof(void *);
		for (; at < end; at++)
		{
			BYTE *table, *calls[119];
			// everything else of Direct3D has its table inside d3d9.dll, and those run on into each other
			if (!*at || !Peek(*at, &table, sizeof(table)) || (table >= d3d && table < d3d + size) || !Peek(table, calls, sizeof(calls)))
				continue;
			int own = 0;
			for (BYTE *call : calls)
				own += call >= d3d && call < d3d + size;
			if (own > 80)
				return found = (IDirect3DDevice9 *)*at;
		}
	}
	return NULL;
}

// Direct3D can't start over, for another window size for example, while these are held
static void Release(int)
{
	if (last)
		last->Release();
	if (sample)
		sample->Release();
	last = sample = NULL;
}

// The sampler has SFM's buffer in it. This puts the last finished picture there instead
void UseLast(int sampler)
{
	IDirect3DDevice9 *device = Device();
	IDirect3DBaseTexture9 *now = NULL;
	if (!device || FAILED(device->GetTexture(sampler, &now)) || !now)
		return;
	if (now != last && now != sample)
	{
		static bool told;
		if (!told)
			OnRelease(Release);
		told = true;
		Release(0);
		D3DSURFACE_DESC size;
		if (SUCCEEDED(now->QueryInterface(IID_IDirect3DTexture9, (void **)&sample)) && SUCCEEDED(sample->GetLevelDesc(0, &size)))
			device->CreateTexture(size.Width, size.Height, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A16B16G16R16F, D3DPOOL_DEFAULT, &last, NULL);
	}
	now->Release();
	if (!last)
		return;
	IDirect3DSurface9 *from = NULL, *to = NULL, *target = NULL;
	sample->GetSurfaceLevel(0, &from);
	device->GetRenderTarget(0, &target);
	if (target == from)
		finished = false;
	else if (!finished && SUCCEEDED(last->GetSurfaceLevel(0, &to)))
	{
		// the depth and normals of the next sample are drawn now, so this one is done
		device->StretchRect(from, NULL, to, NULL, D3DTEXF_NONE);
		finished = true;
	}
	if (from) from->Release();
	if (to) to->Release();
	if (target) target->Release();
	device->SetTexture(sampler, last);
}
