// Reflections and light from rays through the real scene, also through what the camera doesn't see. Direct3D 9 knows nothing of rays, so what they can hit
// is in textures. The map is read once from its file, characters are taken from SFM's own draws, posed as SFM poses them
#include <intrin.h>
#include <ppl.h>
#include <algorithm>
#include <windows.h>
#include <d3d9.h>
#include <math.h>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include "BaseVSShader.h"
#include "materialsystem/imaterial.h"
#include "passes.h"
#include "geometry.h"
#include "rays_code.h" // written by build.py
#include "settings.h"

extern "C" __declspec(dllexport) void MapName(char *out, int size);

const int WIDE = 2048, TILES = 512, TILE = 256, SIXES = 4096, MOST = 400000; // triangles that move
static IDirect3DPixelShader9 *steps[8];
static Picture looks;
// Rays start at places. Where they end is where the next ones start, so there are two of everything they find
struct Chain { Picture places, ways, later, hits, place[2], left[2], more, light; bool done; };
static Chain chains[2]; // reflections, light
static struct { Picture places, ways, hits, gives; } air; // for lights of our own in fog
static struct { IDirect3DTexture9 *t, *copy; int high, rows; } tree, about, light, sixes;
static IDirect3DBaseTexture9 *sky;
static IDirect3DCubeTexture9 *box; // the sky of the map
static float set[24][4];
static float asked_[2]; // of four pixels, the one that the light is found for: how far it is from their middle
static bool on, traced, lit;
static int bounces[2], firstPlace, firstTriangle, firstSix, start, mapStart;
static float bakedLight, skyLight, exposed;

// The map
static World level;
static std::string loaded;
static std::vector<int> tileOf;      // for its materials
static int tiles;
static std::set<std::tuple<int, int, int>> standing_; // where it has models

// What SFM draws
namespace
{
struct Point { V3 p, n, out; float u, v; float w[3]; BYTE b[4]; };
struct Model { std::vector<Point> points; std::vector<unsigned short> corners; std::vector<int> from; bool hair; }; // from: which points of a thinned one are left
struct Drawn { std::shared_ptr<Model> model; std::vector<float> bones; std::vector<V3> moved; float six[6][4]; int tile; bool holes; };
}
static std::map<std::tuple<int, int, int, int>, std::shared_ptr<Model>> models;
static bool full; // there was no memory for all models

// How many MB SFM can still take. It ends when there are none, so models are left out before that
static int Left()
{
	MEMORYSTATUSEX now = { sizeof(now) };
	GlobalMemoryStatusEx(&now);
	return (int)(now.ullAvailVirtual >> 20);
}
const int SPARE = 400;
static std::map<std::tuple<IDirect3DBaseTexture9 *, unsigned>, int> tileOfTexture; // and its colour, 1 << 24 when it shines
static std::vector<Drawn> drawn_, before;
static int mapTiles; // the first ones, of the map
static std::vector<Surface> moving;
static std::vector<int> order;
static std::vector<Step> walk;
static std::vector<float> packed;
static int ids;

static void DropMap()
{
	for (auto *t : { &tree, &about, &light, &sixes })
	{
		if (t->t) t->t->Release();
		if (t->copy) t->copy->Release();
		t->t = t->copy = NULL; t->rows = 0;
	}
	if (box) box->Release();
	box = NULL;
	loaded.clear(); tileOf.clear(); tileOfTexture.clear(); drawn_.clear(); before.clear(); models.clear();
	tiles = 0;
}

static void Empty(Chain &c)
{
	for (Picture *p : { &c.places, &c.ways, &c.later, &c.hits, &c.place[0], &c.place[1], &c.left[0], &c.left[1], &c.more, &c.light }) Drop(*p);
}

// Pictures for a chain, or none when w is 0
static bool Fit(IDirect3DDevice9 *device, Chain &c, int w, int h, bool again)
{
	if (c.light.t && c.light.w == w && c.light.h == h && (c.more.t || !again))
		return true;
	Empty(c);
	bool fine = true;
	for (Picture *p : { &c.places, &c.ways, &c.hits, &c.place[0], &c.place[1], &c.later })
		if (w && (again || p != &c.place[1] && p != &c.later)) fine = fine && Make(device, *p, w, h, D3DFMT_A32B32G32R32F);
	for (Picture *p : { &c.left[0], &c.light, &c.left[1], &c.more })
		if (w && (again || p == &c.left[0] || p == &c.light)) fine = fine && Make(device, *p, w, h);
	if (!fine) Empty(c);
	return fine;
}

static bool FitAir(IDirect3DDevice9 *device, int w, int h)
{
	if (air.gives.t && air.gives.w == w && air.gives.h == h)
		return true;
	bool fine = true;
	for (Picture *p : { &air.places, &air.ways, &air.hits, &air.gives }) { Drop(*p); fine = fine && Make(device, *p, w, h, p == &air.gives ? D3DFMT_A16B16G16R16F : D3DFMT_A32B32G32R32F); }
	return fine;
}

static void DropLamps();
static void Release(int)
{
	DropLamps();
	DropMap();
	Drop(looks);
	for (Chain &c : chains) Empty(c);
	for (Picture *p : { &air.places, &air.ways, &air.hits, &air.gives }) Drop(*p);
	for (auto &s : steps) { if (s) s->Release(); s = NULL; }
	if (sky) sky->Release();
	sky = NULL;
}

template <class T> static bool MakeData(IDirect3DDevice9 *device, T &to, int wide, int high)
{
	to.high = max(high, 1);
	return SUCCEEDED(device->CreateTexture(wide, to.high, 1, 0, D3DFMT_A32B32G32R32F, D3DPOOL_DEFAULT, &to.t, NULL));
}

template <class T> static void DropCopy(T &of)
{
	if (of.copy) of.copy->Release();
	of.copy = NULL; of.rows = 0;
}

// Texels from a row on. They go through a copy in memory that is no larger than it has to be, as SFM has 4 GB for everything
template <class T> static void Put(IDirect3DDevice9 *device, T &to, int wide, int row, const float *from, size_t texels)
{
	const int rows = min((int)((texels + wide - 1) / wide), to.high - row);
	if (rows <= 0) return;
	if (to.rows < rows)
	{
		DropCopy(to);
		const int more = min(rows + rows / 4, to.high);
		if (FAILED(device->CreateTexture(wide, more, 1, 0, D3DFMT_A32B32G32R32F, D3DPOOL_SYSTEMMEM, &to.copy, NULL))) { to.copy = NULL; return; }
		to.rows = more;
	}
	RECT part = { 0, 0, wide, rows };
	POINT at = { 0, row };
	D3DLOCKED_RECT lock;
	if (FAILED(to.copy->LockRect(0, &lock, &part, D3DLOCK_NO_DIRTY_UPDATE))) return;
	for (int y = 0; y < rows; y++)
		memcpy((BYTE *)lock.pBits + y * lock.Pitch, from + (size_t)y * wide * 4, min((size_t)wide, texels - (size_t)y * wide) * 16);
	to.copy->UnlockRect(0);
	IDirect3DSurface9 *a = NULL, *b = NULL;
	to.copy->GetSurfaceLevel(0, &a); to.t->GetSurfaceLevel(0, &b);
	device->UpdateSurface(a, &part, b, &at);
	a->Release(); b->Release();
}

static float Pack(V3 n)
{
	const float l = 1 / sqrtf(max(n.x * n.x + n.y * n.y + n.z * n.z, 1e-12f));
	return floorf(n.x * l * 127 + 128) + floorf(n.y * l * 127 + 128) * 256 + floorf(n.z * l * 127 + 128) * 65536;
}

static void Describe(const std::vector<Surface> &surfaces, const std::vector<int> &tile, std::vector<float> &out)
{
	const int number = (int)surfaces.size(), some = 4096;
	out.resize((size_t)number * 16);
	concurrency::parallel_for(0, number, some, [&](int first)
	{
		for (int i = first; i < min(first + some, number); i++)
		{
			const Surface &s = surfaces[i];
			const Corner *c = s.c;
			const int t = tile.empty() ? s.material : tile[s.material];
			const float all[16] = { c[0].u, c[0].v, c[1].u, c[1].v, c[2].u, c[2].v, c[0].s, c[0].t, c[1].s, c[1].t, c[2].s, c[2].t, Pack(c[0].n), Pack(c[1].n), Pack(c[2].n), (t >> 2) + (s.six ? 0.5f : 0) + (t & 3) / 8.0f };
			memcpy(&out[(size_t)i * 16], all, sizeof(all));
		}
	});
}

// The texture in the first sampler gets a tile. Even numbers, one more when it shines by itself
enum { SHINES = 1, UNEVEN = 2, MIRRORS = 3 }; // by itself; with bumps that hold their own shadows; as smooth as glass

static int Tile(IDirect3DDevice9 *device, const float *tint, int kind, float solid = 1)
{
	if (tiles >= TILES)
		return 0;
	const RECT where = { tiles % 32 * TILE, tiles / 32 * TILE, (tiles % 32 + 1) * TILE, (tiles / 32 + 1) * TILE };
	Aside aside(device);
	if (!aside.fine)
		return 0;
	IDirect3DSurface9 *whole = looks.s;
	const D3DVIEWPORT9 view = { (DWORD)where.left, (DWORD)where.top, (DWORD)TILE, (DWORD)TILE, 0, 1 };
	device->SetRenderTarget(0, whole);
	device->SetViewport(&view);
	device->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
	device->SetPixelShader(steps[5]);
	const float all[3][4] = { { tint[0], tint[1], tint[2], solid }, { 1, 0, 0, 1 }, { 1 } };
	device->SetPixelShaderConstantF(4, all[0], 3);
	Square(device, TILE, TILE);
	return tiles++ * 4 + kind;
}

static bool Ready(IDirect3DDevice9 *device)
{
	if (looks.t)
		return true;
	static bool told;
	if (!told) OnRelease(Release);
	told = true;
	bool fine = Make(device, looks, 32 * TILE, TILES / 32 * TILE, D3DFMT_A8R8G8B8);
	static const DWORD *const code[] = { rays_step0, rays_step1, rays_step2, rays_step3, rays_step4, rays_step5, rays_step6, rays_step7 };
	for (int i = 0; i < 8; i++) fine = fine && SUCCEEDED(device->CreatePixelShader(code[i], &steps[i]));
	if (!fine) Release(0);
	return fine;
}

static void *Materials()
{
	HMODULE module = GetModuleHandleA("materialsystem.dll");
	CreateInterfaceFn factory = module ? (CreateInterfaceFn)GetProcAddress(module, "CreateInterface") : NULL;
	return factory ? factory(MATERIAL_SYSTEM_INTERFACE_VERSION, NULL) : NULL;
}

static ITexture *FindPicture(const char *name)
{
	typedef ITexture *(__thiscall * FindTextureFn)(void *, const char *name, const char *group, bool complain, int flags);
	void *system = Materials();
	ITexture *texture = system ? (*(FindTextureFn **)system)[83](system, name, "SkyBox textures", false, 0) : NULL; // see around.cpp
	return texture && !texture->IsError() ? texture : NULL;
}

static IMaterial *Find(const char *name)
{
	void *system = Materials();
	typedef IMaterial *(__thiscall * FindMaterialFn)(void *, const char *name, const char *group, bool complain, const char *prefix);
	return system ? (*(FindMaterialFn **)system)[77](system, name, NULL, false, NULL) : NULL; // see material.cpp
}

// Materials may only be looked up between draws, so this waits for its turn in the window's own loop
struct Found { ITexture *texture; float tint[3]; int kind; bool holes; float solid; };
static std::vector<Found> found; // for each material of the map
static ITexture *skies[6];       // to +x, -x, +y, -y, +z, -z
static std::string wants, has;
static bool mirrorsInMap;
static UINT_PTR timer;

static void CALLBACK Look(HWND, UINT, UINT_PTR, DWORD)
{
	KillTimer(NULL, timer);
	timer = 0;
	found.clear();
	mirrorsInMap = false;
	if (!ReadWorld(wants.c_str(), level))
		level = World();
	for (const std::string &m : level.materials)
	{
		Found look = { NULL, { 1, 1, 1 }, 0, false, 1 };
		IMaterial *material = m.compare(0, 6, "tools/") ? Find(m.c_str()) : NULL;
		if (material && !material->GetMaterialVarFlag(MATERIAL_VAR_ADDITIVE))
		{
			auto get = [&](const char *name) { bool there = false; IMaterialVar *var = material->FindVar(name, &there, false); return there ? var : NULL; };
			IMaterialVar *base = get("$basetexture"), *self = get("$selfillum"), *detail = get("$detail"), *kind = get("$detailblendmode"), *much = get("$detailblendfactor"), *bump = get("$bumpmap"), *own = get("$ssbump");
			if (base && base->GetType() == MATERIAL_VAR_TYPE_TEXTURE)
				look.texture = base->GetTextureValue();
			const bool unlit = !_strnicmp(ReadShader(m).c_str(), "UnlitGeneric", 12), glows = material->GetMaterialVarFlag(MATERIAL_VAR_SELFILLUM) || self && self->GetIntValue();
			look.kind = unlit || glows ? SHINES : 0; // else its alpha says where
			look.holes = material->GetMaterialVarFlag(MATERIAL_VAR_TRANSLUCENT) || material->GetMaterialVarFlag(MATERIAL_VAR_ALPHATEST);
			if (IMaterialVar *alpha = look.holes ? get("$alpha") : NULL) look.solid = clamp(alpha->GetFloatValue(), 0.0f, 1.0f);
			if (look.holes) look.kind = 0; // its alpha is not free for that
			else if (unlit) look.solid = 1000;
			for (const char *name : { "$color", "$color2" })
				if (IMaterialVar *colour = get(name))
					if (colour->GetType() == MATERIAL_VAR_TYPE_VECTOR)
						for (int i = 0; i < 3; i++) look.tint[i] *= colour->GetVecValue()[i];
			// Details are small, so how bright they are together will do
			float average[3];
			if (detail && detail->GetType() == MATERIAL_VAR_TYPE_TEXTURE && (!kind || !kind->GetIntValue()) && ReadAverage(detail->GetTextureValue()->GetName(), average))
			{
				const float share = much ? much->GetFloatValue() : 1;
				for (int i = 0; i < 3; i++) look.tint[i] *= 1 + share * (2 * powf(average[i], 1 / 2.2f) - 1);
			}
			// These hold how much comes from three sides, each of them 55 degrees off
			if (own && own->GetIntValue() && bump && bump->GetType() == MATERIAL_VAR_TYPE_TEXTURE && ReadAverage(bump->GetTextureValue()->GetName(), average))
			{
				const float all = (powf(average[0], 1 / 2.2f) + powf(average[1], 1 / 2.2f) + powf(average[2], 1 / 2.2f)) * 0.577f;
				for (int i = 0; i < 3; i++) look.tint[i] *= all;
				if (!look.kind) look.kind = UNEVEN;
			}
			IMaterialVar *metal = get("$lustermetal"), *rough = get("$lusterroughness"), *map = get("$lusterarm");
			if (metal && rough && metal->GetFloatValue() > 0.9f && rough->GetFloatValue() < 0.15f && !(map && map->GetType() == MATERIAL_VAR_TYPE_TEXTURE)) look.kind = MIRRORS;
			mirrorsInMap |= look.kind == MIRRORS;
		}
		found.push_back(look);
	}
	for (int i = 0; i < 6; i++)
	{
		const char *ends[] = { "rt", "lf", "bk", "ft", "up", "dn" };
		const std::string name = "skybox/" + level.sky + ends[i];
		skies[i] = level.sky.size() ? FindPicture(name.c_str()) : NULL;
		if (skies[i] || !level.sky.size()) continue;
		// SFM only loads the picture with more than white in it, so the material has the name of the other
		bool there = false;
		IMaterial *material = Find(name.c_str());
		IMaterialVar *base = material ? material->FindVar("$basetexture", &there, false) : NULL;
		if (there) skies[i] = base->GetType() == MATERIAL_VAR_TYPE_TEXTURE ? base->GetTextureValue() : FindPicture(base->GetStringValue());
	}
	has = wants;
}

// An export draws its first picture before the window's loop gets a turn, so a map is read as soon as it is there
static void CALLBACK Watch(HWND, UINT, UINT_PTR, DWORD)
{
	char name[260] = "";
	MapName(name, sizeof(name));
	if (!*name || loaded == name || has == name)
		return;
	wants = name;
	Look(NULL, 0, 0, 0);
}

extern "C" __declspec(dllexport) void RaysSoon()
{
	static UINT_PTR watch;
	if (!watch) watch = SetTimer(NULL, 0, 200, Watch);
}

// Direct3D and Source each have their own way to put the sides of a cube
static void MakeBox(IDirect3DDevice9 *device, const std::function<void(ITexture *, int)> &bind)
{
	const float turned[6][4] = { { 0, 1, 1, 0 }, { 0, -1, -1, 0 }, { 1, 0, 0, -1 }, { -1, 0, 0, 1 }, { 0, 1, 1, 0 }, { 0, 1, 1, 0 } }, white[4] = { 1, 1, 1, 1 };
	const int size = 512;
	for (ITexture *t : skies) if (!t) return;
	if (FAILED(device->CreateCubeTexture(size, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &box, NULL)))
		return;
	for (int i = 0; i < 6; i++)
	{
		bind(skies[i], 0);
		Aside aside(device);
		IDirect3DSurface9 *side = NULL;
		if (!aside.fine || FAILED(box->GetCubeMapSurface((D3DCUBEMAP_FACES)i, 0, &side))) return;
		const float high[4] = { max((float)skies[i]->GetActualWidth() / max(skies[i]->GetActualHeight(), 1), 1.0f) };
		device->SetRenderTarget(0, side);
		device->SetPixelShader(steps[5]);
		device->SetPixelShaderConstantF(4, white, 1);
		device->SetPixelShaderConstantF(5, turned[i], 1);
		device->SetPixelShaderConstantF(6, high, 1);
		Square(device, size, size);
		side->Release();
	}
}

static void LoadMap(IDirect3DDevice9 *device, const std::string &name, const std::function<void(ITexture *, int)> &bind)
{
	DropMap();
	if (has != name)
	{
		wants = name;
		if (!timer) timer = SetTimer(NULL, 0, 1, Look);
		return;
	}
	has.clear();
	loaded = name;
	standing_.clear();
	for (const Standing &s : level.standing)
	{
		int at[3];
		for (int i = 0; i < 3; i++) at[i] = (int)floorf(-(s.in[0][i] * s.in[0][3] + s.in[1][i] * s.in[1][3] + s.in[2][i] * s.in[2][3]) + 0.5f);
		standing_.insert(std::make_tuple(at[0], at[1], at[2]));
	}
	for (const Found &look : found)
	{
		if (look.texture) bind(look.texture, 0);
		tileOf.push_back(look.texture ? Tile(device, look.tint, look.kind, look.solid) : -1);
	}
	mapTiles = min(tiles, TILES - 32);
	MakeBox(device, bind);
	std::vector<Surface> kept;
	kept.reserve(level.surfaces.size());
	for (Part &p : level.parts)
	{
		const int first = (int)kept.size();
		for (int i = p.first; i < p.first + p.number; i++)
		{
			const int tile = tileOf[level.surfaces[i].material];
			if (tile < 0) continue;
			kept.push_back(level.surfaces[i]);
			kept.back().holes = found[level.surfaces[i].material].holes ? 1 + (tile >> 2) : 0;
		}
		p.first = first;
		p.number = (int)kept.size() - first;
	}
	level.surfaces.swap(kept);
	std::vector<float> data, texels;
	std::vector<int> way;
	firstTriangle = ((int)level.surfaces.size() * 4 + WIDE - 1) / WIDE * WIDE / 4;
	// the trees of the models come first, then that of the map
	for (size_t i = 1; i < level.parts.size(); i++)
	{
		Part &p = level.parts[i];
		p.root = (int)data.size() / 4;
		Grow(level.surfaces, p.first, p.number, texels, way);
		Pack(texels, RETURN, 0, data);
	}
	start = mapStart = (int)data.size() / 4;
	Grow(level.surfaces, 0, level.parts.empty() ? 0 : level.parts[0].number, texels, way, &level.standing, &level.parts);
	Pack(texels, DONE, 0, data);
	firstPlace = ((int)data.size() / 4 + WIDE - 1) / WIDE; // the row after it
	Describe(level.surfaces, tileOf, texels);
	firstSix = min((int)level.sixes.size() / 24, SIXES - 1024);
	if (!level.light.size()) { level.light.resize(level.wide * 4); level.high = 1; }
	if (!MakeData(device, tree, WIDE, firstPlace + MOST * 5 / WIDE + 1) || !MakeData(device, about, WIDE, (firstTriangle + MOST) * 4 / WIDE + 1) || !MakeData(device, light, level.wide, level.high) || !MakeData(device, sixes, 8, SIXES))
	{
		DropMap();
		loaded = name; // no second try, each reads the whole map
		full = true;
		return;
	}
	Put(device, tree, WIDE, 0, data.data(), data.size() / 4);
	Put(device, about, WIDE, 0, texels.data(), texels.size() / 4);
	Put(device, light, level.wide, 0, level.light.data(), level.light.size() / 4);
	// six lights, and two rows of the matrix
	std::vector<float> lights(firstSix * 32);
	for (int i = 0; i < firstSix; i++) memcpy(&lights[i * 32], &level.sixes[i * 24], 96);
	for (const Standing &s : level.standing)
		if (s.six < firstSix) memcpy(&lights[s.six * 32 + 24], s.in, 32);
	Put(device, sixes, 8, 0, lights.data(), firstSix * 8);
	DropCopy(tree); DropCopy(about); DropCopy(light);
	World rest; rest.wide = level.wide; rest.high = level.high;
	level = rest; // the textures have the rest
}

bool Traces(const float *v) { return v && (v[S_BOUNCE] > 0 || v[S_BOUNCESHADE] > 0 || Reflects(v) || LightsOn()); }

// For the picture that comes. The map's cubemap is in the first sampler
void RaysAhead(IDirect3DDevice9 *device, const float *v, float exposure, const std::function<void(ITexture *, int)> &bind)
{
	on = traced = false;
	lit = LightsOn();
	if (sky) sky->Release();
	sky = NULL;
	if (device) device->GetTexture(0, &sky);
	if (sky && sky->GetType() != D3DRTYPE_CUBETEXTURE) { sky->Release(); sky = NULL; }
	DrawEverything(device && Traces(v));
	if (!device || !Traces(v) || !canvas.Width || !Ready(device))
		return;
	char name[260];
	MapName(name, sizeof(name));
	if (loaded != name)
	{
		try { LoadMap(device, name, bind); }
		catch (const std::bad_alloc &) { DropMap(); loaded = name; full = true; } // no rays on this map
	}
	const bool diffuse = v[S_BOUNCE] > 0 || v[S_BOUNCESHADE] > 0, fast = v[S_ENGINE] < 0.5f;
	bounces[1] = diffuse ? clamp((int)(v[S_BOUNCES] + 0.5f), 1, 3) : 0;
	bounces[0] = !Reflects(v) ? 0 : fast || v[S_BOUNCE] <= 0 ? 1 + mirrorsInMap : min(1 + bounces[1], 3); // what is seen in a mirror is lit by the rest of the scene as well
	const int w = canvas.Width, h = canvas.Height, size = 2; // the light on dull things is even enough for a quarter of the rays, and every sample asks other pixels
	on = tree.t && Fit(device, chains[0], bounces[0] || LightsOn() ? w : 0, h, bounces[0] > 1 || LightsOn()) && Fit(device, chains[1], bounces[1] ? w / size : 0, h / size, bounces[1] > 1 || LightsOn());
	exposed = exposure;
	bakedLight = exposure * 0.8f;
	skyLight = box || sky ? v[S_REFLECTAROUND] * exposure : 0;
	const float rest[4][4] = { { standing[0], standing[1], standing[2], 0 }, { 1.0f / max(tree.high, 1), 1.0f / max(about.high, 1), 1.0f / max(level.high, 1), 1.0f / SIXES }, {}, { 1e5f, max(v[S_BOUNCESHADESIZE], 0.1f), v[S_GLOWING] * exposure, 0 } };
	memcpy(set, camera, sizeof(camera));
	memcpy(set[4], rest, sizeof(rest));
}

bool RaysOn() { return on; }
// The first light after a cut comes when its sample has already begun without
bool LightsLate() { return LightsOn() && !lit; }

void RaysNew()
{
	drawn_.clear();
	DropLamps();
	traced = false;
}

// Buffers get a number, so that another one in the same place is not taken for them
static int Id(IDirect3DResource9 *buffer)
{
	static const GUID mark = { 0x6b1c8f52, 0x2d0e, 0x4d11, { 0x9a, 0x3f, 0x51, 0x7e, 0x0c, 0x44, 0xb2, 0x19 } };
	int id = 0;
	DWORD size = sizeof(id);
	if (SUCCEEDED(buffer->GetPrivateData(mark, &id, &size)))
		return id;
	id = ++ids;
	buffer->SetPrivateData(mark, &id, sizeof(id), 0);
	return id;
}

namespace
{
struct Stream
{
	IDirect3DVertexBuffer9 *buffer;
	UINT offset, stride;
	Stream(IDirect3DDevice9 *device, int n) : buffer(NULL), offset(0), stride(0) { device->GetStreamSource(n, &buffer, &offset, &stride); }
	~Stream() { if (buffer) buffer->Release(); }
};
}

// Something solid is about to be drawn, or has just been. tint: of Luster's materials, or nothing
// Hair of SFMHair has a ribbon for each hair, see hair.hlsl. There are far more than rays need, so a part of them stands for all and is wider
static void Thin(Model &model)
{
	const size_t most = 3000;
	const int each = (int)(model.corners.size() / 3 / most) + 1;
	std::vector<unsigned short> kept;
	for (size_t i = 0; i + 2 < model.corners.size(); i += 3)
	{
		const Point &p = model.points[model.corners[i]];
		if (p.v >= 1 && (int)(p.u / 2) % each == 0) kept.insert(kept.end(), &model.corners[i], &model.corners[i] + 3);
	}
	model.corners.swap(kept);
	for (Point &p : model.points)
	{
		const float number = floorf(p.u / 2), edge = fmodf(p.u, 2) >= 1 ? 1.0f : -1.0f, wide = floorf(p.v) / 20000;
		float flat[3] = { number * 0.1031f, number * 0.11369f, number * 0.13787f };
		for (float &f : flat) f = (f - floorf(f)) * 2 - 1;
		const V3 side = { p.n.y * flat[2] - p.n.z * flat[1], p.n.z * flat[0] - p.n.x * flat[2], p.n.x * flat[1] - p.n.y * flat[0] };
		const float more = wide * edge * (each * 1.3f - 1) / max(sqrtf(side.x * side.x + side.y * side.y + side.z * side.z), 1e-6f); // they lie in any direction, not to the eye
		p.p = { p.p.x + side.x * more, p.p.y + side.y * more, p.p.z + side.z * more };
		p.n = p.out;
		p.u = number * 0.6180340f; p.u = (floorf((p.u - floorf(p.u)) * 8) + 0.5f) / 8; p.v -= floorf(p.v);
	}
	std::vector<int> to(model.points.size(), -1);
	std::vector<Point> left;
	for (unsigned short &c : model.corners)
	{
		if (to[c] < 0)
		{
			to[c] = (int)left.size();
			left.push_back(model.points[c]);
			model.from.push_back(c);
		}
		c = (unsigned short)to[c];
	}
	left.shrink_to_fit();
	model.points.swap(left);
}

// A picture that goes from the colour of the roots to that of the tips, for eight kinds of hairs from darker to brighter
static int HairTile(IDirect3DDevice9 *device)
{
	float root[4], tip[4];
	device->GetPixelShaderConstantF(0, root, 1);
	device->GetPixelShaderConstantF(3, tip, 1);
	unsigned key = 0;
	for (int i = 0; i < 3; i++)
	{
		root[i] = expf(-5.887f * root[i] * 0.3f); tip[i] = expf(-5.887f * tip[i] * 0.3f); // brighter than one hair, as light goes from hair to hair. The root of it, as in all tiles
		key = key * 1009 + (unsigned)(root[i] * 100) * 101 + (unsigned)(tip[i] * 100);
	}
	auto known = tileOfTexture.find(std::make_tuple((IDirect3DBaseTexture9 *)NULL, key));
	if (known != tileOfTexture.end())
		return known->second;
	if (tiles >= TILES)
		return 0;
	const int bands = 16, kinds = 8;
	for (int i = 0; i < bands * kinds; i++)
	{
		const float t = (i / kinds + 0.5f) / bands, k = 0.72f + 0.07f * (i % kinds);
		const LONG x = tiles % 32 * TILE + i % kinds * TILE / kinds, y = tiles / 32 * TILE + i / kinds * TILE / bands;
		const RECT where = { x, y, x + TILE / kinds, y + TILE / bands };
		device->ColorFill(looks.s, &where, D3DCOLOR_COLORVALUE(min((root[0] + (tip[0] - root[0]) * t) * k, 1.0f), min((root[1] + (tip[1] - root[1]) * t) * k, 1.0f), min((root[2] + (tip[2] - root[2]) * t) * k, 1.0f), 0));
	}
	return tileOfTexture[std::make_tuple((IDirect3DBaseTexture9 *)NULL, key)] = tiles++ * 4;
}

// What the card has is read a hundred times slower than memory with memcpy, a large model would take seconds. These loads take 64 bytes at a time, and the
// cores don't wait for each other
static void FromCard(void *to, const void *from, size_t bytes)
{
	static const bool can = [] { int about[4]; __cpuid(about, 1); return (about[2] >> 19 & 1) != 0; }();
	if (!can) { memcpy(to, from, bytes); return; }
	const size_t some = 65536, skip = (size_t)from & 63;
	const BYTE *lines = (const BYTE *)from - skip;
	const size_t end = skip + bytes;
	_mm_mfence();
	concurrency::parallel_for((size_t)0, (end + some - 1) / some, [&](size_t part)
	{
		__declspec(align(64)) BYTE kept[4096];
		for (size_t at = part * some; at < min((part + 1) * some, end); at += sizeof(kept))
		{
			const size_t last = min(at + sizeof(kept), end), first = max(at, skip);
			for (size_t i = 0; i < last - at; i += 64)
				for (int k = 0; k < 64; k += 16)
					_mm_store_si128((__m128i *)&kept[i + k], _mm_stream_load_si128((__m128i *)(lines + at + i + k)));
			memcpy((BYTE *)to + first - skip, kept + first - at, last - first);
		}
	});
}

static void Read(IDirect3DDevice9 *device, INT base, UINT least, UINT count, UINT first, UINT triangles, const float *tint, bool older, bool unlit)
{
	if (!on || traced || triangles > 100000 || count > 65536)
		return;
	float bones[53 * 3][4], six[6][4];
	device->GetVertexShaderConstantF(58, bones[0], 53 * 3);
	if (standing_.count(std::make_tuple((int)floorf(bones[0][3] + 0.5f), (int)floorf(bones[1][3] + 0.5f), (int)floorf(bones[2][3] + 0.5f))))
		return; // it came with the map
	Stream main(device, 0);
	IDirect3DVertexDeclaration9 *form = NULL;
	IDirect3DIndexBuffer9 *index = NULL;
	D3DVERTEXELEMENT9 parts[MAXD3DDECLLENGTH + 1];
	UINT number = MAXD3DDECLLENGTH + 1;
	device->GetVertexDeclaration(&form);
	device->GetIndices(&index);
	bool fine = main.buffer && form && index && main.stride && SUCCEEDED(form->GetDeclaration(parts, &number));
	bool baked = false; // a place on the map's light
	int place = -1, normal = -1, where = -1, weight = -1, bone = -1, flex = -1, side = -1;
	for (UINT i = 0; fine && i + 1 < number; i++)
	{
		const D3DVERTEXELEMENT9 &e = parts[i];
		if (e.Usage == D3DDECLUSAGE_POSITION && e.UsageIndex == 1 && (e.Type == D3DDECLTYPE_FLOAT3 || e.Type == D3DDECLTYPE_FLOAT4)) flex = i;
		if (!e.Stream && e.Usage == D3DDECLUSAGE_TEXCOORD && e.UsageIndex == 1) baked = true;
		if (e.Stream || e.UsageIndex) continue;
		if (e.Usage == D3DDECLUSAGE_POSITION && e.Type == D3DDECLTYPE_FLOAT3) place = e.Offset;
		if (e.Usage == D3DDECLUSAGE_NORMAL && e.Type == D3DDECLTYPE_FLOAT3) normal = e.Offset;
		if (e.Usage == D3DDECLUSAGE_TEXCOORD && e.Type == D3DDECLTYPE_FLOAT2) where = e.Offset;
		if (e.Usage == D3DDECLUSAGE_BLENDWEIGHT && e.Type == D3DDECLTYPE_FLOAT2) weight = e.Offset;
		if (e.Usage == D3DDECLUSAGE_BLENDINDICES) bone = e.Offset;
		if (e.Usage == D3DDECLUSAGE_TANGENT && e.Type == D3DDECLTYPE_FLOAT4) side = e.Offset;
	}
	if (form) form->Release();
	std::shared_ptr<Model> model;
	if (baked && bone < 0) fine = false; // the map itself, in our material
	bool turned = false; // the map never is
	for (int i = 0; i < 3; i++) for (int j = 0; j < 4; j++) turned |= bones[i][j] != (i == j ? 1 : 0);
	if (older && bone < 0 && !turned) fine = false; // without a lamp models have shaders like those of the map
	if (fine && place >= 0)
	{
		const auto key = std::make_tuple(Id(main.buffer), Id(index), (int)first, base);
		auto is = models.find(key);
		if (is == models.end() && Left() < SPARE)
		{
			// what isn't in the scene any more goes first
			for (auto m = models.begin(); m != models.end();) if (m->second.use_count() == 1) m = models.erase(m); else ++m;
			full = Left() < SPARE;
		}
		std::shared_ptr<Model> known = is == models.end() ? NULL : is->second;
		if (!known && (Left() >= SPARE))
		{
			known = std::make_shared<Model>();
			BYTE *from = NULL;
			unsigned short *corner = NULL;
			D3DINDEXBUFFER_DESC like;
			index->GetDesc(&like);
			std::vector<BYTE> copy(like.Format == D3DFMT_INDEX16 ? count * main.stride : 0); // it is slow to read
			if (like.Format == D3DFMT_INDEX16 && SUCCEEDED(main.buffer->Lock(main.offset + (base + least) * main.stride, count * main.stride, (void **)&from, D3DLOCK_READONLY)))
			{
				FromCard(copy.data(), from, copy.size());
				main.buffer->Unlock();
				known->points.reserve(count);
				for (UINT i = 0; i < count; i++)
				{
					const BYTE *q = &copy[i * main.stride];
					Point p = {};
					memcpy(&p.p, q + place, 12);
					if (normal >= 0) memcpy(&p.n, q + normal, 12);
					if (where >= 0) memcpy(&p.u, q + where, 8);
					if (side >= 0) memcpy(&p.out, q + side, 12);
					p.w[0] = 1;
					if (weight >= 0 && bone >= 0)
					{
						memcpy(p.w, q + weight, 8);
						p.w[2] = 1 - p.w[0] - p.w[1];
						memcpy(p.b, q + bone, 4);
					}
					known->points.push_back(p);
				}
				if (SUCCEEDED(index->Lock(first * 2, triangles * 6, (void **)&corner, D3DLOCK_READONLY)))
				{
					known->corners.resize(triangles * 3);
					FromCard(known->corners.data(), corner, triangles * 6);
					index->Unlock();
					for (unsigned short &c : known->corners) c = c >= least && c - least < count ? c - least : 0;
				}
				size_t ribbons = 0;
				for (const Point &p : known->points) ribbons += p.v >= 40;
				known->hair = side >= 0 && ribbons * 2 > known->points.size();
				if (known->hair) Thin(*known);
			}
			models[key] = known;
		}
		model = known;
	}
	if (index) index->Release();
	if (!model || model->corners.empty())
		return;
	Drawn d;
	d.model = model;
	d.bones.assign(bones[0], bones[0] + 53 * 12);
	float much[4] = {};
	device->GetVertexShaderConstantF(225, much, 1);
	if (flex >= 0 && much[0] > 0)
	{
		Stream face(device, parts[flex].Stream);
		BYTE *from = NULL;
		d.moved.resize(model->points.size());
		if (face.buffer && face.stride && SUCCEEDED(face.buffer->Lock(face.offset + (base + least) * face.stride, count * face.stride, (void **)&from, D3DLOCK_READONLY | D3DLOCK_NOOVERWRITE)))
		{
			for (size_t i = 0; i < d.moved.size(); i++) memcpy(&d.moved[i], from + (model->from.size() ? model->from[i] : i) * face.stride + parts[flex].Offset, 12);
			face.buffer->Unlock();
		}
		else d.moved.clear();
	}
	device->GetVertexShaderConstantF(21, six[0], 6);
	// Up to four lights of the map are near enough to count one by one. Each has a colour (w: comes from everywhere alike), a direction (w: is a spot),
	// a place, a cone and how it fades
	float near_[4][5][4];
	BOOL shines[4] = {};
	device->GetVertexShaderConstantF(27, near_[0][0], 20);
	device->GetVertexShaderConstantB(0, shines, 4);
	for (int l = 0; l < 4; l++)
	{
		const float (&q)[5][4] = near_[l];
		if (!shines[l]) continue;
		float to[3], strength = 1, far_ = 0;
		for (int i = 0; i < 3; i++) { to[i] = q[2][i] - bones[i][3]; far_ += to[i] * to[i]; }
		far_ = sqrtf(max(far_, 1.0f));
		for (int i = 0; i < 3; i++) to[i] = q[0][3] > 0.5f ? -q[1][i] : to[i] / far_;
		if (q[0][3] <= 0.5f)
		{
			strength = 1 / max(q[4][0] + q[4][1] * far_ + q[4][2] * far_ * far_, 1e-4f);
			if (q[1][3] > 0.5f)
				strength *= min(powf(max((-to[0] * q[1][0] - to[1] * q[1][1] - to[2] * q[1][2] - q[3][2]) * q[3][3], 1e-4f), q[3][0]), 1.0f);
		}
		for (int side = 0; side < 6; side++)
			for (int i = 0; i < 3; i++)
				six[side][i] += q[0][i] * strength * max(side % 2 ? -to[side / 2] : to[side / 2], 0.0f);
	}
	memcpy(d.six, six, sizeof(six));
	if (tiles >= TILES)
	{
		// colours that change all the time have filled it
		tiles = mapTiles;
		tileOfTexture.clear();
	}
	if (model->hair)
	{
		d.tile = HairTile(device);
		d.holes = false;
		drawn_.push_back(std::move(d));
		return;
	}
	IDirect3DBaseTexture9 *texture = NULL;
	device->GetTexture(0, &texture);
	if (!texture) return;
	const float white[3] = { 1, 1, 1 }, *t = tint ? tint : white;
	const unsigned key = (unsigned)(clamp(t[0], 0.0f, 1.0f) * 255) | (unsigned)(clamp(t[1], 0.0f, 1.0f) * 255) << 8 | (unsigned)(clamp(t[2], 0.0f, 1.0f) * 255) << 16 | (unlit ? 1 << 24 : 0);
	DWORD test = 0;
	device->GetRenderState(D3DRS_ALPHATESTENABLE, &test);
	auto tile = tileOfTexture.find(std::make_tuple(texture, key));
	if (tile == tileOfTexture.end())
		tile = tileOfTexture.insert(std::make_pair(std::make_tuple(texture, key), Tile(device, t, unlit ? SHINES : 0, unlit && !test ? 1000.0f : 1.0f))).first;
	texture->Release();
	d.tile = tile->second;
	d.holes = test != 0;
	drawn_.push_back(std::move(d));
}

void RaysDrawn(IDirect3DDevice9 *device, INT base, UINT least, UINT count, UINT first, UINT triangles, const float *tint, bool older, bool unlit)
{
	try { Read(device, base, least, count, first, triangles, tint, older, unlit); }
	catch (const std::bad_alloc &) { full = true; }
}

static bool Same(const Drawn &a, const Drawn &b) { return a.model == b.model && a.tile == b.tile && a.holes == b.holes; }

static void Pose(IDirect3DDevice9 *device)
{
	// If it is too much, what has the most triangles is left out
	std::stable_sort(drawn_.begin(), drawn_.end(), [](const Drawn &a, const Drawn &b) { return a.model->corners.size() < b.model->corners.size(); });
	bool same = before.size() == drawn_.size(), still = same;
	for (size_t i = 0; i < drawn_.size() && same; i++)
	{
		same = Same(before[i], drawn_[i]);
		still = still && same && before[i].bones == drawn_[i].bones && before[i].moved.size() == drawn_[i].moved.size() && !memcmp(before[i].moved.data(), drawn_[i].moved.data(), drawn_[i].moved.size() * 12) && !memcmp(before[i].six, drawn_[i].six, sizeof(drawn_[i].six));
	}
	if (still)
		return;
	// 120 bytes for each here, 160 for what is sent, and as much again on its way
	size_t number = 0, most = (size_t)min((double)MOST, max(Left() - SPARE / 2, 0) * 1048576.0 / 600);
	for (const Drawn &d : drawn_)
		if (number + d.model->corners.size() / 3 <= most) number += d.model->corners.size() / 3;
	same = same && number == moving.size(); // the same ones are left out
	moving.resize(number);
	std::vector<float> lights;
	struct Part_ { const Drawn *d; size_t first; float s; };
	std::vector<Part_> parts;
	number = 0;
	for (const Drawn &d : drawn_)
	{
		if (number + d.model->corners.size() / 3 > most) { full = full || most < MOST; continue; }
		parts.push_back({ &d, number, (float)min(firstSix + (int)lights.size() / 32, SIXES - 1) });
		number += d.model->corners.size() / 3;
		lights.insert(lights.end(), d.six[0], d.six[0] + 24);
		lights.resize(lights.size() + 8);
	}
	concurrency::parallel_for_each(parts.begin(), parts.end(), [](const Part_ &part)
	{
		const Drawn &d = *part.d;
		std::vector<Corner> posed(d.model->points.size());
		const float s = part.s;
		for (size_t i = 0; i < posed.size(); i++)
		{
			const Point &q = d.model->points[i];
			V3 p = q.p;
			if (d.moved.size()) { p.x += d.moved[i].x; p.y += d.moved[i].y; p.z += d.moved[i].z; }
			float m[12] = {};
			for (int k = 0; k < 3; k++)
			{
				if (q.w[k] <= 0) continue;
				const float *from = &d.bones[min((int)q.b[k], 52) * 12];
				for (int j = 0; j < 12; j++) m[j] += from[j] * q.w[k];
			}
			Corner &c = posed[i];
			c.p = { m[0] * p.x + m[1] * p.y + m[2] * p.z + m[3], m[4] * p.x + m[5] * p.y + m[6] * p.z + m[7], m[8] * p.x + m[9] * p.y + m[10] * p.z + m[11] };
			c.n = { m[0] * q.n.x + m[1] * q.n.y + m[2] * q.n.z, m[4] * q.n.x + m[5] * q.n.y + m[6] * q.n.z, m[8] * q.n.x + m[9] * q.n.y + m[10] * q.n.z };
			c.u = q.u; c.v = q.v; c.s = s; c.t = 0;
		}
		for (size_t i = 0; i + 2 < d.model->corners.size(); i += 3)
		{
			Surface f = { { posed[d.model->corners[i]], posed[d.model->corners[i + 1]], posed[d.model->corners[i + 2]] }, d.tile, true, d.holes ? 1 + (d.tile >> 2) : 0 };
			moving[part.first + i / 3] = f;
		}
	});
	start = moving.size() ? firstPlace * WIDE : mapStart;
	if (moving.size())
	{
		static int refills;
		if (same && walk.size() && refills++ < 200)
			Refill(moving, order, walk, packed);
		else
		{
			std::vector<float> grown;
			Grow(moving, 0, (int)moving.size(), grown, order);
			refills = 0;
			for (size_t i = 0; i < order.size(); i++)
				if (order[i] >= 0) grown[i * ELEMENT + 3] -= firstTriangle;
			packed.clear(); walk.clear();
			Pack(grown, (float)mapStart, start, packed, &walk);
		}
		Put(device, tree, WIDE, firstPlace, packed.data(), packed.size() / 4);
		std::vector<float> texels;
		Describe(moving, std::vector<int>(), texels);
		Put(device, about, WIDE, firstTriangle * 4 / WIDE, texels.data(), texels.size() / 4);
		Put(device, sixes, 8, firstSix, lights.data(), lights.size() / 4);
	}
	before.swap(drawn_);
}

static void Pass(IDirect3DDevice9 *device, int step, const Picture &to, std::initializer_list<IDirect3DTexture9 *> in)
{
	int i = 0;
	for (IDirect3DTexture9 *t : in) device->SetTexture(i++, t);
	device->SetRenderTarget(0, to.s);
	device->SetPixelShader(steps[step]);
	device->SetPixelShaderConstantF(0, set[0], 9);
	Square(device, to.w, to.h);
}

static void Bind(IDirect3DDevice9 *device)
{
	IDirect3DBaseTexture9 *all[] = { tree.t, about.t, looks.t, light.t, sixes.t, box ? box : sky };
	for (int s = 0; s < 12; s++)
	{
		const DWORD soft = s == 8 || s == 9 || s == 11 ? D3DTEXF_LINEAR : D3DTEXF_POINT;
		if (s == 4 || s == 5) continue;
		const DWORD even[][2] = { { D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP }, { D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP }, { D3DSAMP_MINFILTER, soft }, { D3DSAMP_MAGFILTER, soft }, { D3DSAMP_MIPFILTER, D3DTEXF_NONE }, { D3DSAMP_SRGBTEXTURE, 0 } };
		for (auto &p : even) device->SetSamplerState(s, (D3DSAMPLERSTATETYPE)p[0], p[1]);
		if (s >= 6) device->SetTexture(s, all[s - 6]);
	}
}

// The shadows of all lamps are made before the scene is drawn and stay until its end
struct Shining { float about[15][4]; IDirect3DBaseTexture9 *shadow, *picture; };
static Shining lamps[64];
static int lampCount;

static void DropLamps()
{
	while (lampCount)
	{
		Shining &l = lamps[--lampCount];
		if (l.shadow) l.shadow->Release();
		if (l.picture) l.picture->Release();
	}
}

void RaysLamp(IDirect3DDevice9 *device, const FlashlightState_t &lamp, const VMatrix &to)
{
	if (!on || lampCount == ARRAYSIZE(lamps))
		return;
	Aside aside(device);
	if (!aside.fine || !LampReady(device, lamp, to, set))
		return;
	Shining &l = lamps[lampCount++];
	memcpy(l.about, set[9], sizeof(l.about));
	for (int i = 0; i < 3; i++) l.about[2][i] *= 0.55f; // measured next to SFM's own light
	device->GetTexture(4, &l.shadow);
	device->GetTexture(5, &l.picture);
}

// Light of our own on places, added to a picture: of one lamp, or of any one for each pixel. look: the colours there, and how they mirror
static void Shine(IDirect3DDevice9 *device, int lamp, Chain &c, const Picture &places, std::initializer_list<IDirect3DTexture9 *> look, const Picture &to)
{
	LightStep(device, lamp, places.t, look, c.later, c.more);
	const float far_ = set[7][0];
	set[7][0] = 1; // the ways end at the light
	Pass(device, 7, c.hits, { places.t, c.later.t });
	set[7][0] = far_;
	LightAdd(device, c.hits.t, c.more.t, to);
}

// When the scene is done
// Leaves the device plain, it is EachSample that puts back what SFM had
void RaysGo(IDirect3DDevice9 *device, const float *v, float time, IDirect3DTexture9 *scene)
{
	const int shining = LightsReady(device, standing, exposed, v);
	if (!on || traced)
		return;
	traced = true;
	try { Pose(device); }
	catch (const std::bad_alloc &)
	{
		// without what moves
		full = true;
		std::vector<Surface>().swap(moving); std::vector<float>().swap(packed);
		order.clear(); walk.clear(); before.clear();
		start = mapStart;
	}
	static bool told;
	if (full && !told) Warning("Luster: SFM is almost out of memory, so some models are missing in reflections and bounce light.\n");
	told = told || full;
	Bind(device);
	memcpy(set[4], standing, 12);
	set[4][3] = (float)start;
	static float dice[3]; // one step for each sample, so that together they are spread evenly
	dice[0] = fmodf(dice[0] + 0.7548777f, 1);
	dice[1] = fmodf(dice[1] + 0.5698403f, 1);
	dice[2] = fmodf(dice[2] + 0.8191725f, 1);
	static int turn;
	turn = (turn + 1) % 4;
	asked_[0] = (turn == 0 || turn == 3 ? -0.5f : 0.5f) / canvas.Width; asked_[1] = (turn % 2 ? 0.5f : -0.5f) / canvas.Height;
	auto adding = [&](bool is) { device->SetRenderState(D3DRS_ALPHABLENDENABLE, is); };
	for (int s = 4; s < 6; s++)
	{
		const DWORD even[][2] = { { D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP }, { D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP }, { D3DSAMP_MINFILTER, D3DTEXF_LINEAR }, { D3DSAMP_MAGFILTER, D3DTEXF_LINEAR }, { D3DSAMP_MIPFILTER, D3DTEXF_NONE }, { D3DSAMP_SRGBTEXTURE, 0 } };
		for (auto &p : even) device->SetSamplerState(s, (D3DSAMPLERSTATETYPE)p[0], p[1]);
	}
	set[8][1] = set[8][2] = 0;
	if (shining && chains[0].more.t)
	{
		Picture to = { scene, NULL, canvas.Width, canvas.Height };
		scene->GetSurfaceLevel(0, &to.s);
		Pass(device, 0, chains[0].places, { front });
		for (int l = 0; l < shining; l++)
			Shine(device, l, chains[0], chains[0].places, { ColoursSoFar(), Mirrors(), Coats() }, to);
		to.s->Release();
	}
	for (int k = 0; k < 2; k++)
	{
		Chain &c = chains[k];
		c.done = bounces[k] > 0;
		set[8][1] = k ? asked_[0] : 0; set[8][2] = k ? asked_[1] : 0;
		if (c.done)
			Pass(device, 0, c.places, { front });
		for (int i = 0; i < bounces[k]; i++)
		{
			const Picture &from = i ? c.place[(i - 1) % 2] : c.places, &place = c.place[i % 2], &left = c.left[i % 2], &ways = i ? c.later : c.ways;
			IDirect3DTexture9 *was = i ? c.left[(i - 1) % 2].t : NULL;
			set[6][0] = fmodf(dice[0] + (k * 3 + i) * 0.3819660f, 1);
			set[6][1] = fmodf(dice[1] + (k * 3 + i) * 0.6710436f, 1);
			set[6][2] = k || i ? 0 : bakedLight; // it has been everywhere already
			set[6][3] = k || i ? 0 : skyLight;
			set[7][3] = (float)i;
			set[8][0] = fmodf(dice[2] + (k * 3 + i) * 0.5497005f, 1);
			if (!k && !i)
			{
				ReflectWays(device, ways, v, time);
				Bind(device);
			}
			else
				Pass(device, 1, ways, { from.t, was });
			Pass(device, 2, c.hits, { from.t, ways.t });
			device->SetRenderTarget(1, left.s);
			device->SetRenderTarget(2, i ? c.more.s : c.light.s);
			Pass(device, 3, place, { c.hits.t, ways.t, was, from.t });
			device->SetRenderTarget(1, NULL);
			device->SetRenderTarget(2, NULL);
			adding(true);
			if (i)
				Pass(device, 6, c.light, { c.more.t });
			for (int l = 0; l < lampCount; l++)
			{
				device->SetTexture(4, lamps[l].shadow);
				device->SetTexture(5, lamps[l].picture);
				device->SetPixelShaderConstantF(9, lamps[l].about[0], 15);
				device->SetSamplerState(5, D3DSAMP_SRGBTEXTURE, 1); // only the lamp's picture. The others read numbers here
				Pass(device, 4, c.light, { place.t, left.t });
				device->SetSamplerState(5, D3DSAMP_SRGBTEXTURE, 0);
			}
			adding(false);
			if (shining && c.more.t)
				Shine(device, -1, c, place, { left.t }, c.light);
		}
	}
	if (shining && v[S_FOG] > 0 && FitAir(device, canvas.Width / 2, canvas.Height / 2))
		for (int l = 0; l < shining; l++)
			if (const Picture *to = FogLight(device, l, air.places, air.ways, air.gives))
			{
				set[7][0] = 1;
				Pass(device, 7, air.hits, { air.places.t, air.ways.t });
				LightAdd(device, air.hits.t, air.gives.t, *to);
			}
	device->SetTexture(4, NULL);
	device->SetTexture(5, NULL);
	Plain(device);
	DropLamps();
}

IDirect3DTexture9 *RaysReflection() { return on && traced && chains[0].done ? chains[0].light.t : NULL; }
IDirect3DTexture9 *RaysWays() { return chains[0].ways.t; }

// All the light that came by way of something else, in one picture
const float *RaysAsked() { return asked_; }
const Picture *RaysLight() { return on && traced && chains[1].done ? &chains[1].light : NULL; }
