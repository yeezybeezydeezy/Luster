// Makes a cubemap out of what SFM shows, for the window
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <vector>
#include "interface.h"
#include "materialsystem/imaterialsystem.h"
#include "materialsystem/itexture.h"
#include "passes.h"
#include "icvar.h"
#include "tier1/convar.h"
#include "tier0/memdbgon.h"

struct Vec { float x, y, z; };
static Vec operator+(Vec a, Vec b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
static Vec operator*(Vec a, float k) { return { a.x * k, a.y * k, a.z * k }; }
static float Dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static Vec Cross(Vec a, Vec b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
static Vec Unit(Vec a) { return a * (1 / sqrtf(Dot(a, a))); }

static void *System()
{
	HMODULE module = GetModuleHandleA("materialsystem.dll");
	CreateInterfaceFn factory = module ? (CreateInterfaceFn)GetProcAddress(module, "CreateInterface") : NULL;
	return factory ? factory(MATERIAL_SYSTEM_INTERFACE_VERSION, NULL) : NULL;
}

void OnRelease(void (*work)(int))
{
	typedef void(__thiscall * AddReleaseFuncFn)(void *, void (*)(int));
	if (void *system = System())
		(*(AddReleaseFuncFn **)system)[47](system, work);
}

// What is in one of SFM's buffers, as pixels of a format from imageformat.h. Without a place to put it, it only tells the size
bool ReadBuffer(const char *name, int format, void *out, int *wide, int *high)
{
	void *system = System();
	if (!system)
		return false;
	// By their place, for the same reason as in material.cpp
	typedef ITexture *(__thiscall * FindTextureFn)(void *, const char *name, const char *group, bool complain, int flags);
	typedef void *(__thiscall * GetRenderContextFn)(void *);
	typedef void(__thiscall * PlainFn)(void *);
	typedef void(__thiscall * PushTargetFn)(void *, ITexture *);
	typedef void(__thiscall * ReadPixelsFn)(void *, int x, int y, int w, int h, void *data, int format);
	ITexture *frame = (*(FindTextureFn **)system)[83](system, name, "RenderTargets", false, 0);
	if (!frame || frame->IsError())
		return false;
	*wide = frame->GetActualWidth();
	*high = frame->GetActualHeight();
	if (!out)
		return true;
	void *context = (*(GetRenderContextFn **)system)[103](system);
	void **calls = *(void ***)context;
	((PlainFn)calls[2])(context); // begin
	((PushTargetFn)calls[107])(context, frame);
	((ReadPixelsFn)calls[13])(context, 0, 0, *wide, *high, out, format);
	((PlainFn)calls[109])(context); // pop
	((PlainFn)calls[3])(context);   // end
	((PlainFn)calls[1])(context);   // release
	return true;
}

// The last finished frame of the first viewport as blue, green, red and nothing
extern "C" __declspec(dllexport) bool Frame(BYTE *out, int *wide, int *high) { return ReadBuffer("_rt_SFM8888Result0", 12, out, wide, high); }

// The path of the map that is loaded
extern "C" __declspec(dllexport) void MapName(char *out, int size)
{
	HMODULE module = GetModuleHandleA("engine.dll");
	CreateInterfaceFn factory = module ? (CreateInterfaceFn)GetProcAddress(module, "CreateInterface") : NULL;
	void *engine = factory ? factory("VEngineClient013", NULL) : NULL;
	typedef const char *(__thiscall * GetLevelNameFn)(void *);
	*out = 0;
	if (engine)
		strcpy_s(out, size, (*(GetLevelNameFn **)engine)[51](engine));
}

// SFM leaves out what the camera doesn't see, but a mirror or light from there does. Models ask the engine whether their box is in view, and while rays need
// them all are. The world is in the rays anyway, but only the parts of it that are drawn say which models are near
static bool everything;
typedef bool(__thiscall *CullBoxFn)(void *, const Vector &, const Vector &);
typedef int(__thiscall *GetFrustumsFn)(void *, void **, int);
static CullBoxFn cullBox;
static GetFrustumsFn getFrustums;
static bool __fastcall CullBoxOrNot(void *engine, void *, const Vector &least, const Vector &most) { return !everything && cullBox(engine, least, most); }
static int __fastcall GetFrustumsOrNone(void *engine, void *, void **list, int size)
{
	__declspec(align(16)) static float open[128]; // planes without a direction have nothing behind them
	const int number = getFrustums(engine, list, size);
	for (int i = 0; everything && i < size; i++) list[i] = open;
	return number;
}

void DrawEverything(bool on)
{
	static bool tried;
	static ConVar *world;
	if (!tried && on)
	{
		tried = true;
		HMODULE module = GetModuleHandleA("engine.dll");
		CreateInterfaceFn factory = module ? (CreateInterfaceFn)GetProcAddress(module, "CreateInterface") : NULL;
		void ***engine = factory ? (void ***)factory("VEngineClient013", NULL) : NULL;
		void **calls = engine ? *engine : NULL;
		DWORD old;
		if (calls && VirtualProtect(&calls[33], 27 * sizeof(void *), PAGE_READWRITE, &old))
		{
			cullBox = (CullBoxFn)calls[33];
			getFrustums = (GetFrustumsFn)calls[59];
			calls[33] = (void *)CullBoxOrNot;
			calls[59] = (void *)GetFrustumsOrNone;
			VirtualProtect(&calls[33], 27 * sizeof(void *), old, &old);
		}
		world = g_pCVar ? g_pCVar->FindVar("r_frustumcullworld") : NULL;
	}
	if (on != everything && world) world->SetValue(on ? 0 : 1);
	everything = on;
}

struct Level
{
	int size;
	std::vector<Vec> c;
	Level(int n) : size(n), c(6 * n * n) {}
	Vec &At(int side, int x, int y) { return c[(side * size + y) * size + x]; }
};

// Where a pixel of the six sides looks, in the order and turn of Direct3D
static Vec Looks(int side, float u, float v)
{
	switch (side)
	{
	case 0: return Unit({ 1, -v, -u });
	case 1: return Unit({ -1, -v, u });
	case 2: return Unit({ u, 1, v });
	case 3: return Unit({ u, -1, -v });
	case 4: return Unit({ u, -v, 1 });
	}
	return Unit({ -u, -v, -1 });
}

static Vec Seen(Level &l, Vec d)
{
	float x = fabsf(d.x), y = fabsf(d.y), z = fabsf(d.z), u, v, m;
	int side;
	if (x >= y && x >= z) side = d.x > 0 ? 0 : 1, m = x, u = d.x > 0 ? -d.z : d.z, v = -d.y;
	else if (y >= z) side = d.y > 0 ? 2 : 3, m = y, u = d.x, v = d.y > 0 ? d.z : -d.z;
	else side = d.z > 0 ? 4 : 5, m = z, u = d.z > 0 ? d.x : -d.x, v = -d.y;
	int i = (int)((u / m + 1) / 2 * l.size), j = (int)((v / m + 1) / 2 * l.size), last = l.size - 1;
	return l.At(side, i < 0 ? 0 : i > last ? last : i, j < 0 ? 0 : j > last ? last : j);
}

static unsigned short Half(float f)
{
	if (!(f > 6.2e-5f)) return 0;
	if (f > 65000) f = 65000;
	int e;
	float m = frexpf(f, &e); // 0.5 to 1
	int bits = ((e + 14) << 10) + (int)((m * 2 - 1) * 1024 + 0.5f);
	return (unsigned short)bits;
}

// pictures: what a camera with 90 degrees up and down saw towards x, y, -x, -y, up and down, and then the same once more `darker` times as dark.
// Every level of the file is blurred the way a surface of that roughness sees it (GGX), as in tool/surroundings.py
extern "C" __declspec(dllexport) bool Surroundings(const char *path, const BYTE **pictures, int wide, int high, float darker)
{
	const int SIZE = 256;
	float linear[256];
	for (int i = 0; i < 256; i++)
	{
		float s = i / 255.0f;
		linear[i] = s <= 0.04045f ? s / 12.92f : powf((s + 0.055f) / 1.055f, 2.4f);
	}
	const Vec ahead[6] = { { 1, 0, 0 }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
	const Vec up[6] = { { 0, 0, 1 }, { 0, 0, 1 }, { 0, 0, 1 }, { 0, 0, 1 }, { -1, 0, 0 }, { 1, 0, 0 } };
	auto pixel = [&](int side, int x, int y)
	{
		x = clamp(x, 0, wide - 1), y = clamp(y, 0, high - 1);
		const BYTE *a = pictures[side] + (y * wide + x) * 4, *b = pictures[side + 6] + (y * wide + x) * 4;
		float k = clamp((max(max(a[0], a[1]), a[2]) - 200) / 45.0f, 0.0f, 1.0f); // the dark one where the other is too bright
		auto mix = [&](int c) { return linear[a[c]] * (1 - k) + linear[b[c]] * darker * k; };
		return Vec{ mix(2), mix(1), mix(0) };
	};
	std::vector<Level> chain;
	chain.emplace_back(SIZE);
	for (int side = 0; side < 6; side++)
		for (int y = 0; y < SIZE; y++)
			for (int x = 0; x < SIZE; x++)
			{
				Vec sum = { 0, 0, 0 };
				for (int s = 0; s < 4; s++) // four places in every pixel
				{
					Vec d = Looks(side, (x + 0.25f + 0.5f * (s & 1)) / SIZE * 2 - 1, (y + 0.25f + 0.5f * (s >> 1)) / SIZE * 2 - 1);
					int from = 0;
					for (int i = 1; i < 6; i++)
						if (Dot(d, ahead[i]) > Dot(d, ahead[from])) from = i;
					float deep = Dot(d, ahead[from]);
					sum = sum + pixel(from, (int)floorf(wide * 0.5f + Dot(d, Cross(ahead[from], up[from])) / deep * high * 0.5f), (int)floorf(high * 0.5f - Dot(d, up[from]) / deep * high * 0.5f));
				}
				chain[0].At(side, x, y) = sum * 0.25f;
			}
	while (chain.back().size > 1)
	{
		Level next(chain.back().size / 2);
		for (int side = 0; side < 6; side++)
			for (int y = 0; y < next.size; y++)
				for (int x = 0; x < next.size; x++)
					next.At(side, x, y) = (chain.back().At(side, x * 2, y * 2) + chain.back().At(side, x * 2 + 1, y * 2) + chain.back().At(side, x * 2, y * 2 + 1) + chain.back().At(side, x * 2 + 1, y * 2 + 1)) * 0.25f;
		chain.push_back(next);
	}
	int levels = (int)chain.size();
	std::vector<Level> mips(1, chain[0]);
	for (int k = 1; k < levels; k++)
	{
		// the shader takes level sqrt(rough) * (levels - 1.5) * 1.1 - 0.2
		float rough = (k + 0.2f) / (1.1f * (levels - 1.5f)), a2 = powf(min(rough * rough, 1.0f), 4);
		Level made(SIZE >> k);
		int count = min(512, 8192 / made.size);
		struct Way { float side, turn, up, weight; int level; };
		std::vector<Way> ways;
		for (int i = 0; i < count; i++)
		{
			float e = (i + 0.5f) / count, cos2 = (1 - e) / (1 + (a2 - 1) * e), h = cos2 * (a2 - 1) + 1, z = 2 * cos2 - 1;
			if (z <= 0) continue;
			float chance = a2 / (3.14159265f * h * h) / 4, level = 0.5f * log2f(max(1 / (count * chance) / (12.5663706f / (6 * SIZE * SIZE)), 1.0f)) + 1.5f;
			ways.push_back({ 2 * sqrtf(cos2 * (1 - cos2)), 6.2831853f * fmodf(i * 0.6180339887f, 1), z, z, min((int)level, levels - 1) });
		}
		for (int side = 0; side < 6; side++)
			for (int y = 0; y < made.size; y++)
				for (int x = 0; x < made.size; x++)
				{
					Vec n = Looks(side, (x + 0.5f) / made.size * 2 - 1, (y + 0.5f) / made.size * 2 - 1), t = Unit(Cross(fabsf(n.z) < 0.9f ? Vec{ 0, 0, 1 } : Vec{ 1, 0, 0 }, n)), b = Cross(n, t), sum = { 0, 0, 0 };
					float weight = 0;
					for (const Way &w : ways)
					{
						sum = sum + Seen(chain[w.level], t * (w.side * cosf(w.turn)) + b * (w.side * sinf(w.turn)) + n * w.up) * w.weight;
						weight += w.weight;
					}
					made.At(side, x, y) = sum * (1 / weight);
				}
		mips.push_back(made);
	}

	#pragma pack(push, 1)
	struct { char id[4]; int version[2], size; short wide, high; int flags; short frames, first; int none; float colour[3]; int none2; float bump; int format; BYTE mips; int low; BYTE lowWide, lowHigh; short depth; BYTE rest[15]; } head = {};
	#pragma pack(pop)
	memcpy(head.id, "VTF", 4);
	head.version[0] = 7, head.version[1] = 2, head.size = 80, head.wide = head.high = SIZE;
	head.flags = 0x4000 | 0x200 | 0xC | 2, head.frames = 1, head.first = -1, head.bump = 1, head.format = 24, head.mips = (BYTE)levels, head.low = -1, head.depth = 1;
	Vec mean = chain.back().At(0, 0, 0);
	head.colour[0] = mean.x, head.colour[1] = mean.y, head.colour[2] = mean.z;
	static_assert(sizeof(head) == 80, "the header of a VTF");
	FILE *file = fopen(path, "wb");
	if (!file)
		return false;
	fwrite(&head, sizeof(head), 1, file);
	for (int k = levels - 1; k >= 0; k--)
	{
		std::vector<unsigned short> data;
		for (const Vec &c : mips[k].c)
			data.insert(data.end(), { Half(c.x), Half(c.y), Half(c.z), 0x3C00 });
		fwrite(data.data(), 2, data.size(), file);
	}
	return fclose(file) == 0;
}
