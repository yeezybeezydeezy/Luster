// Light from one surface to another. Where surfaces are and how they lie is in a buffer SFM fills for its contact shade. What colour they are
// is nowhere, so everything solid is drawn a second time, right after SFM did, with a shader that only shows its texture
#include <windows.h>
#include <d3d9.h>
#include <math.h>
#include <set>
#include <unordered_map>
#include "BaseVSShader.h"
#include "passes.h"
#include "bounce_code.h" // written by build.py
#include "bloom_code.h"
#include "settings.h"

IDirect3DTexture9 *front;
D3DSURFACE_DESC canvas;
float standing[4];
float camera[4][4];
static Picture colours, mirrors, coats, light[2], lit;
static IDirect3DPixelShader9 *steps[2], *plain2, *plain3, *own3, *special[3];
static std::unordered_map<IDirect3DVertexShader9 *, bool> modern, unlit; // which are of version 3, which take no light
enum Kind { ORDINARY, HAIR, EYES, LENS };
static std::unordered_map<IDirect3DPixelShader9 *, Kind> kinds;
static bool wanted, precise, bounces, foggy, begun, ownNew;
static float own[4][4];
static IDirect3DPixelShader9 *ownShader;

// Shadows of what is close. Every lamp that casts shadows is added in draws of its own, and nothing of SFM's uses the stencil there: each lamp gets
// a bit in it, which keeps its light away from what something close by hides
static IShaderDynamicAPI *asked;
static IDirect3DVertexShader9 *corners;
static IDirect3DPixelShader9 *hidden;
static IDirect3DStateBlock9 *state;
static float contact[3]; // strength, reach, thickness
static struct { VMatrix to; Vector eye; int bit; } lamps[64]; // the sky of a map is seen from elsewhere, with the same lamps
static int lampCount, bits;

typedef HRESULT(__stdcall *DrawFn)(IDirect3DDevice9 *, D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT);
static DrawFn draw;
static float settings[SETTINGS], view[16], moment;

void Own(const float (*looks)[4])
{
	memcpy(own, looks, sizeof(own));
	ownNew = true;
}

bool RaysMirror() { return wanted && RaysOn() && settings[S_REFLECT] > 0 && settings[S_REFLECTMATERIALS] > 0; }

static bool Modern(IDirect3DVertexShader9 *shader)
{
	auto known = modern.find(shader);
	if (known != modern.end())
		return known->second;
	UINT size = 0;
	shader->GetFunction(NULL, &size);
	std::vector<DWORD> code(size / 4 + 1);
	bool is = SUCCEEDED(shader->GetFunction(code.data(), &size)) && (code[0] & 0xFF00) == 0x300;
	shader->AddRef(); // or its place could be taken by another one
	return modern[shader] = is;
}

// Hair and eyes don't have their colour in the first texture. Their shaders are known by what goes into them: a number only hair uses, and which textures
static Kind KindOf(IDirect3DVertexShader9 *vertex, IDirect3DPixelShader9 *pixel)
{
	auto known = kinds.find(pixel);
	if (known != kinds.end())
		return known->second;
	UINT size = 0;
	pixel->GetFunction(NULL, &size);
	std::vector<DWORD> code(size / 4 + 1);
	pixel->GetFunction(code.data(), &size);
	int flat = 0, cubes = 0;
	std::set<std::pair<int, int>> in;
	for (size_t i = 1, n; i + 2 < code.size() && code[i] != 0xFFFF; i += n + 1)
	{
		const DWORD what = code[i] & 0xFFFF;
		n = what == 0xFFFE ? code[i] >> 16 & 0x7FFF : code[i] >> 24 & 15;
		if (what != D3DSIO_DCL) continue;
		const DWORD use = code[i + 1], to = code[i + 2], type = (to >> 28 & 7) | (to >> 8 & 0x18);
		if (type == D3DSPR_SAMPLER) ((use & D3DSP_TEXTURETYPE_MASK) == D3DSTT_CUBE ? cubes : flat) |= 1 << (to & 15);
		else if (type == D3DSPR_INPUT) in.insert({ use & 31, use >> 16 & 15 });
	}
	Kind is = ORDINARY;
	auto takes = [&](int place) { return in.count({ D3DDECLUSAGE_TEXCOORD, place }) > 0; };
	if (flat == 7 && !cubes && in.size() == 5 && takes(0) && takes(1) && takes(2) && takes(3) && takes(7)) is = EYES;
	else if (cubes == 4 && (flat & 11) == 11 && in.count({ D3DDECLUSAGE_COLOR, 0 }) && takes(5)) is = LENS;
	else
	{
		vertex->GetFunction(NULL, &size);
		code.assign(size / 4 + 1, 0);
		vertex->GetFunction(code.data(), &size);
		const float first = 0.11369f, second = 0.13787f;
		for (size_t i = 0; i + 1 < code.size(); i++)
			if (!memcmp(&code[i], &first, 4) && !memcmp(&code[i + 1], &second, 4)) is = HAIR;
	}
	pixel->AddRef();
	return kinds[pixel] = is;
}

// Whether a model's shader takes no light: it reads neither the six lights around it nor the four near it (c21 to c46), and has no tangents, with which
// the pixel shader would do that. Models with light stored in their corners came with the map, see RaysDrawn
static bool Unlit(IDirect3DVertexShader9 *shader)
{
	auto known = unlit.find(shader);
	if (known != unlit.end())
		return known->second;
	UINT size = 0;
	shader->GetFunction(NULL, &size);
	std::vector<DWORD> code(size / 4 + 1);
	bool is = SUCCEEDED(shader->GetFunction(code.data(), &size));
	std::set<int> own; // numbers of the shader itself
	for (size_t i = 1, n; is && i < size / 4 && code[i] != 0xFFFF; i += n + 1)
	{
		const DWORD what = code[i] & 0xFFFF;
		n = what == 0xFFFE ? code[i] >> 16 & 0x7FFF : code[i] >> 24 & 15;
		if (what == 0xFFFE || i + n >= size / 4) continue;
		auto type = [](DWORD t) { return (t >> 28 & 7) | (t >> 8 & 0x18); };
		if (what == D3DSIO_DEF) own.insert(code[i + 1] & 0x7FF);
		else if (what == D3DSIO_DCL)
			is = is && !(type(code[i + 2]) == D3DSPR_INPUT && (code[i + 1] & 31) == D3DDECLUSAGE_TANGENT);
		else if (what != D3DSIO_DEFI && what != D3DSIO_DEFB)
			for (size_t k = 1; k <= n; k++)
			{
				const int number = code[i + k] & 0x7FF;
				if (code[i + k] >> 31 && type(code[i + k]) == D3DSPR_CONST && number >= 21 && number <= 46 && !own.count(number)) is = false;
			}
	}
	shader->AddRef();
	return unlit[shader] = is;
}

static bool IsFront(IDirect3DSurface9 *target)
{
	IDirect3DSurface9 *into = NULL;
	if (front && SUCCEEDED(front->GetSurfaceLevel(0, &into)))
		into->Release();
	return target && target == into;
}

// SFM leaves out how far away maps are, as it never sets the direction of the camera their shaders ask for. How their bumps are placed it doesn't
// set either, so they had the size of what was drawn before. They go with the texture
static bool GiveDistance(IDirect3DDevice9 *device, float (*kept)[4])
{
	IDirect3DSurface9 *target = NULL;
	device->GetRenderTarget(0, &target);
	bool is = IsFront(target);
	if (target) target->Release();
	IDirect3DVertexShader9 *vertex = NULL;
	if (is)
		device->GetVertexShader(&vertex);
	if (!vertex)
		return false;
	is = !Modern(vertex);
	vertex->Release();
	device->GetVertexShaderConstantF(224, kept[0], 1);
	if (!is || kept[0][0] || kept[0][1] || kept[0][2])
		return false;
	float ahead[4]; // the last row of the camera's matrix
	device->GetVertexShaderConstantF(11, ahead, 1);
	for (int i = 0; i < 3; i++)
		ahead[i] /= camera[3][2];
	ahead[3] = 0;
	device->SetVertexShaderConstantF(224, ahead, 1);
	float placed[2][4];
	device->GetVertexShaderConstantF(50, kept[1], 2);
	device->GetVertexShaderConstantF(48, placed[0], 2);
	device->SetVertexShaderConstantF(50, placed[0], 2);
	return true;
}

static bool IsScene(IDirect3DDevice9 *device)
{
	IDirect3DSurface9 *target = NULL;
	D3DSURFACE_DESC like;
	device->GetRenderTarget(0, &target);
	bool is = target && SUCCEEDED(target->GetDesc(&like)) && like.Width == canvas.Width && like.Height == canvas.Height && like.Format == canvas.Format && !IsFront(target);
	if (target) target->Release();
	return is;
}

static void MarkHidden(IDirect3DDevice9 *device, const Vector &to, int bit)
{
	state->Capture(); // the depth buffer stays, so this is not an Aside
	Plain(device);
	const DWORD mark[][2] = { { D3DRS_COLORWRITEENABLE, 0 }, { D3DRS_TWOSIDEDSTENCILMODE, 0 }, { D3DRS_STENCILENABLE, 1 }, { D3DRS_STENCILFUNC, D3DCMP_ALWAYS }, { D3DRS_STENCILREF, 255 }, { D3DRS_STENCILMASK, 255 }, { D3DRS_STENCILWRITEMASK, 255 },
		{ D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE }, { D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP }, { D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP } };
	for (auto &p : mark) device->SetRenderState((D3DRENDERSTATETYPE)p[0], p[1]);
	if (bit == 1)
		device->Clear(0, NULL, D3DCLEAR_STENCIL, 0, 1, 0);
	device->SetRenderState(D3DRS_STENCILWRITEMASK, bit);
	const DWORD sharp[][2] = { { D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP }, { D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP }, { D3DSAMP_MINFILTER, D3DTEXF_POINT }, { D3DSAMP_MAGFILTER, D3DTEXF_POINT }, { D3DSAMP_MIPFILTER, D3DTEXF_NONE }, { D3DSAMP_SRGBTEXTURE, 0 } };
	for (auto &p : sharp) device->SetSamplerState(1, (D3DSAMPLERSTATETYPE)p[0], p[1]);
	static float dice[2];
	dice[0] = fmodf(dice[0] + 0.7548777f, 1);
	dice[1] = fmodf(dice[1] + 0.5698403f, 1);
	float all[8][4] = {};
	memcpy(all, camera, sizeof(camera));
	memcpy(all[4], contact, sizeof(contact));
	memcpy(all[6], dice, sizeof(dice));
	for (int i = 0; i < 3; i++)
		all[7][i] = camera[i][0] * to.x + camera[i][1] * to.y + camera[i][2] * to.z;
	device->SetTexture(1, front);
	device->SetVertexShader(corners);
	device->SetPixelShader(hidden);
	device->SetPixelShaderConstantF(0, all[0], 8);
	Square(device, canvas.Width, canvas.Height);
	state->Apply();
}

// The sky of a map is drawn from a place of its own
static bool IsHere(const float *eye) { return fabsf(eye[0] - standing[0]) + fabsf(eye[1] - standing[1]) + fabsf(eye[2] - standing[2]) < 1; }

// The bit of the lamp whose light is about to be added, or 0
static int LampBit(IDirect3DDevice9 *device)
{
	DWORD blend = 0, from = 0, to = 0, deep = 1, stencil = 1;
	if (!wanted || contact[0] <= 0 && !foggy && !RaysOn() || !front || !asked->InFlashlightMode())
		return 0;
	device->GetRenderState(D3DRS_ALPHABLENDENABLE, &blend);
	device->GetRenderState(D3DRS_SRCBLEND, &from);
	device->GetRenderState(D3DRS_DESTBLEND, &to);
	device->GetRenderState(D3DRS_ZWRITEENABLE, &deep);
	device->GetRenderState(D3DRS_STENCILENABLE, &stencil);
	if (!blend || from != D3DBLEND_ONE || to != D3DBLEND_ONE || deep || stencil || !IsScene(device))
		return 0;
	VMatrix toLamp;
	ITexture *depth = NULL;
	const FlashlightState_t &lamp = asked->GetFlashlightStateEx(toLamp, &depth);
	float eye[4];
	asked->GetWorldSpaceCameraPosition(eye);
	Vector seenFrom(eye[0], eye[1], eye[2]);
	int i = 0;
	while (i < lampCount && (lamps[i].eye != seenFrom || memcmp(&lamps[i].to, &toLamp, sizeof(toLamp)))) i++;
	if (i == ARRAYSIZE(lamps))
		return 0;
	if (i == lampCount)
	{
		lamps[i].to = toLamp;
		lamps[i].eye = seenFrom;
		lamps[i].bit = 0;
		lampCount++;
		if (contact[0] > 0 && hidden && lamp.m_bEnableShadows && bits < 8)
			MarkHidden(device, lamp.m_vecLightOrigin - seenFrom, lamps[i].bit = 1 << bits++);
		if (foggy)
		{
			FogSeen(device, seenFrom);
			FogLamp(device, lamp, toLamp);
		}
		if (RaysOn() && IsHere(eye))
			RaysLamp(device, lamp, toLamp);
	}
	return lamps[i].bit;
}

// SFM adds each sample to those before with a square of its own. The sample is in three samplers, and the first constant has its share and that of the others
static IDirect3DTexture9 *IsSample(IDirect3DDevice9 *device, float *share)
{
	IDirect3DBaseTexture9 *in[2] = {};
	D3DSURFACE_DESC like;
	DWORD blend = 1;
	device->GetRenderState(D3DRS_ALPHABLENDENABLE, &blend);
	device->GetPixelShaderConstantF(0, share, 1);
	if (blend || !(share[0] > 0) || fabsf(share[0] + share[1] - 1) > 0.001f || !IsScene(device))
		return NULL;
	device->GetTexture(0, &in[0]);
	device->GetTexture(2, &in[1]);
	bool is = in[0] && in[0] == in[1] && in[0]->GetType() == D3DRTYPE_TEXTURE && SUCCEEDED(((IDirect3DTexture9 *)in[0])->GetLevelDesc(0, &like)) && like.Usage & D3DUSAGE_RENDERTARGET && like.Width == canvas.Width && like.Height == canvas.Height;
	for (auto t : in) if (t) t->Release();
	return is ? (IDirect3DTexture9 *)in[0] : NULL;
}

// Whether something is drawn that the next sample is made of, and not the window
static bool IsPart(IDirect3DDevice9 *device)
{
	IDirect3DSurface9 *target = NULL;
	D3DSURFACE_DESC like = {};
	device->GetRenderTarget(0, &target);
	if (target) { target->GetDesc(&like); target->Release(); }
	return like.Width == canvas.Width && like.Height == canvas.Height || like.Format == (D3DFORMAT)MAKEFOURCC('N', 'U', 'L', 'L');
}

// Our material is drawn somewhere among the rest of the scene, so what was gathered goes with the first thing of a sample and not with that
static bool ended = true;
static void NewSample(IDirect3DDevice9 *device)
{
	if (!ended || !IsScene(device))
		return;
	ended = false;
	lampCount = bits = 0;
	RaysNew();
	LightsNew();
}

static HRESULT __stdcall DrawBoth(IDirect3DDevice9 *device, D3DPRIMITIVETYPE type, INT base, UINT least, UINT count, UINT first, UINT much)
{
	float share[4];
	if (much == 2 && wanted && front)
		if (IDirect3DTexture9 *sample = IsSample(device, share))
		{
			float kept[4];
			memcpy(kept, share, sizeof(kept));
			IDirect3DTexture9 *better = EachSample(device, sample, share, settings, moment, view);
			sampleBegins = ended = true;
			device->SetPixelShaderConstantF(0, share, 1);
			for (int i = 0; i < 4; i++) if (i != 1) device->SetTexture(i, better);
			HRESULT result = draw(device, type, base, least, count, first, much);
			for (int i = 0; i < 4; i++) if (i != 1) device->SetTexture(i, sample);
			device->SetPixelShaderConstantF(0, kept, 1);
			return result;
		}
	IDirect3DSurface9 *into = NULL;
	if (wanted && front)
		device->GetRenderTarget(0, &into);
	if (into)
	{
		// While our material is drawn SFM still has the camera of the map's sky
		if (IsFront(into))
		{
			device->GetVertexShaderConstantF(2, standing, 1);
			camera[3][2] = asked->GetFarZ();
			sampleBegins = ended = true;
		}
		into->Release();
	}
	if (wanted && front)
		NewSample(device);
	LightDrawn(device, wanted && front && IsScene(device));
	if (wanted && front && Enough(moment) && IsPart(device))
		return D3D_OK;
	if (ownNew && SUCCEEDED(device->GetPixelShader(&ownShader)) && ownShader)
		ownShader->Release(); // whatever becomes of this draw, or the next one would be taken for ours
	ownNew = false;
	float direction[3][4];
	bool given = precise && front && GiveDistance(device, direction);
	int bit = LampBit(device);
	if (bit)
	{
		const DWORD only[][2] = { { D3DRS_STENCILENABLE, 1 }, { D3DRS_STENCILFUNC, D3DCMP_EQUAL }, { D3DRS_STENCILREF, 0 }, { D3DRS_STENCILMASK, (DWORD)bit }, { D3DRS_STENCILWRITEMASK, 0 } };
		DWORD kept[5];
		for (int i = 0; i < 5; i++)
		{
			device->GetRenderState((D3DRENDERSTATETYPE)only[i][0], &kept[i]);
			device->SetRenderState((D3DRENDERSTATETYPE)only[i][0], only[i][1]);
		}
		HRESULT result = draw(device, type, base, least, count, first, much);
		for (int i = 0; i < 5; i++)
			device->SetRenderState((D3DRENDERSTATETYPE)only[i][0], kept[i]);
		return result;
	}
	if (foggy && !lampCount && IsScene(device))
	{
		float eye[4];
		asked->GetWorldSpaceCameraPosition(eye);
		FogSeen(device, Vector(eye[0], eye[1], eye[2]));
	}
	HRESULT result = draw(device, type, base, least, count, first, much);
	if (given)
	{
		device->SetVertexShaderConstantF(224, direction[0], 1);
		device->SetVertexShaderConstantF(50, direction[1], 2);
	}
	if (!wanted || !bounces || !colours.s || FAILED(result))
		return result;
	IDirect3DSurface9 *target = NULL;
	device->GetRenderTarget(0, &target);
	if (target) target->Release();
	DWORD blend = 1, deep = 0, colour = 0;
	if (!IsScene(device))
		return result;
	device->GetRenderState(D3DRS_ALPHABLENDENABLE, &blend);
	device->GetRenderState(D3DRS_ZWRITEENABLE, &deep);
	device->GetRenderState(D3DRS_COLORWRITEENABLE, &colour);
	if (blend || !deep || !(colour & 7))
		return result;
	IDirect3DVertexShader9 *vertex = NULL;
	IDirect3DPixelShader9 *pixel = NULL;
	device->GetVertexShader(&vertex);
	device->GetPixelShader(&pixel);
	if (vertex && pixel)
	{
		if (!begun)
			for (Picture *p : { &colours, &mirrors, &coats }) device->ColorFill(p->s, NULL, 0);
		begun = true;
		bool new_ = Modern(vertex), ours = new_ && pixel == ownShader;
		const Kind kind = new_ && !ours ? KindOf(vertex, pixel) : ORDINARY;
		float now[4];
		asked->GetWorldSpaceCameraPosition(now);
		if (RaysOn() && type == D3DPT_TRIANGLELIST && IsHere(now))
			RaysDrawn(device, base, least, count, first, much, ours ? own[0] : NULL, !new_, !ours && Unlit(vertex));
		float kept[4][4];
		D3DVIEWPORT9 view;
		DWORD curve, others[2];
		IDirect3DSurface9 *beside[2] = {};
		device->GetViewport(&view);
		device->GetRenderState(D3DRS_SRGBWRITEENABLE, &curve);
		const bool eyes = kind == EYES || kind == LENS;
		if (ours || eyes)
			device->GetPixelShaderConstantF(220, kept[0], 4);
		if (ours)
			device->SetPixelShaderConstantF(220, own[0], 4);
		IDirect3DSurface9 *facing = NULL;
		DWORD fourth = 0;
		if (eyes)
		{
			float round[2][4];
			if (kind == EYES) device->GetVertexShaderConstantF(48, round[0], 1);
			else device->GetPixelShaderConstantF(1, round[0], 1);
			device->GetVertexShaderConstantF(11, round[1], 1); // the last row of the camera's matrix
			for (float &f : round[1]) f /= camera[3][2];
			device->SetPixelShaderConstantF(220, round[0], 2);
			device->GetRenderState(D3DRS_COLORWRITEENABLE3, &fourth);
			D3DSURFACE_DESC like;
			if (SUCCEEDED(front->GetSurfaceLevel(0, &facing)) && SUCCEEDED(facing->GetDesc(&like)) && like.Width == canvas.Width && like.Height == canvas.Height)
			{
				device->SetRenderTarget(3, facing);
				device->SetRenderState(D3DRS_COLORWRITEENABLE3, 15);
			}
		}
		for (int i = 0; i < 2; i++)
		{
			const D3DRENDERSTATETYPE write = i ? D3DRS_COLORWRITEENABLE2 : D3DRS_COLORWRITEENABLE1;
			device->GetRenderTarget(i + 1, &beside[i]);
			device->GetRenderState(write, &others[i]);
			device->SetRenderState(write, 15);
		}
		device->SetRenderState(D3DRS_COLORWRITEENABLE, 15);
		device->SetRenderTarget(0, colours.s);
		device->SetRenderTarget(1, mirrors.s);
		device->SetRenderTarget(2, coats.s);
		device->SetViewport(&view);
		device->SetRenderState(D3DRS_SRGBWRITEENABLE, 0);
		device->SetRenderState(D3DRS_ZWRITEENABLE, 0);
		device->SetPixelShader(ours ? own3 : kind ? special[kind - 1] : new_ ? plain3 : plain2);
		draw(device, type, base, least, count, first, much);
		device->SetPixelShader(pixel);
		if (eyes)
		{
			device->SetRenderTarget(3, NULL);
			device->SetRenderState(D3DRS_COLORWRITEENABLE3, fourth);
			if (facing) facing->Release();
		}
		device->SetRenderState(D3DRS_ZWRITEENABLE, deep);
		device->SetRenderState(D3DRS_SRGBWRITEENABLE, curve);
		for (int i = 0; i < 2; i++)
		{
			device->SetRenderTarget(i + 1, beside[i]);
			if (beside[i]) beside[i]->Release();
			device->SetRenderState(i ? D3DRS_COLORWRITEENABLE2 : D3DRS_COLORWRITEENABLE1, others[i]);
		}
		device->SetRenderState(D3DRS_COLORWRITEENABLE, colour);
		device->SetRenderTarget(0, target);
		device->SetViewport(&view);
		if (ours || eyes)
			device->SetPixelShaderConstantF(220, kept[0], 4);
	}
	if (vertex) vertex->Release();
	if (pixel) pixel->Release();
	return result;
}

static void Release(int)
{
	Drop(colours);
	Drop(mirrors);
	Drop(coats);
	Drop(lit);
	for (Picture &p : light) Drop(p);
	for (IDirect3DPixelShader9 **s : { &steps[0], &steps[1], &plain2, &plain3, &own3, &special[0], &special[1], &special[2] }) { if (*s) (*s)->Release(); *s = NULL; }
	for (auto &m : modern) m.first->Release();
	modern.clear();
	for (auto &k : kinds) k.first->Release();
	kinds.clear();
	if (corners) corners->Release();
	if (hidden) hidden->Release();
	if (state) state->Release();
	corners = NULL; hidden = NULL; state = NULL;
	if (front) front->Release();
	front = NULL;
	canvas.Width = 0;
}

static void Tell()
{
	static bool told;
	if (!told) OnRelease(Release);
	told = true;
}

// For the picture that comes: the camera, and SFM's buffer, which is in the first sampler
bool sampleBegins = true;

void LookAhead(IShaderDynamicAPI *api, const float *v, float time)
{
	sampleBegins = !v;
	if (v) moment = time;
	bounces = v && (v[S_BOUNCE] > 0 || v[S_BOUNCESHADE] > 0 || Reflects(v) || LightsOn());
	foggy = v && v[S_FOG] > 0;
	precise = v && (bounces || foggy || v[S_CONTACT] > 0 || v[S_DENOISE] > 0);
	bool on = wanted = v != NULL;
	if (v) memcpy(settings, v, sizeof(settings));
	IDirect3DDevice9 *device = Device();
	IDirect3DBaseTexture9 *now = NULL;
	if (!on || !device)
		return;
	if (front) front->Release();
	front = NULL;
	if (SUCCEEDED(device->GetTexture(0, &now)) && now)
	{
		now->QueryInterface(IID_IDirect3DTexture9, (void **)&front);
		now->Release();
	}
	if (front)
		front->GetLevelDesc(0, &canvas);
	asked = api;
	contact[0] = 0;
	if (on && v[S_CONTACT] > 0 && front)
	{
		if (!hidden)
		{
			Tell();
			if (FAILED(device->CreateVertexShader(bloom_corners, &corners)) || FAILED(device->CreateStateBlock(D3DSBT_ALL, &state)) || FAILED(device->CreatePixelShader(bounce_step2, &hidden)))
				hidden = NULL;
		}
		contact[0] = v[S_CONTACT]; contact[1] = max(v[S_CONTACTREACH], 0.1f); contact[2] = max(v[S_CONTACTTHICKNESS], 0.05f);
	}
	float flat[16];
	api->GetMatrix(MATERIAL_VIEW, view);
	api->GetMatrix(MATERIAL_PROJECTION, flat);
	for (int i = 0; i < 3; i++)
	{
		for (int k = 0; k < 3; k++)
			camera[i][k] = view[k * 4 + i];
	}
	camera[0][3] = 1 / flat[0];
	camera[1][3] = 1 / flat[5];
	camera[3][0] = flat[8];
	camera[3][1] = flat[9];
	Enough(moment, view);
	if (!draw)
	{
		void **calls = *(void ***)device;
		DWORD old;
		if (VirtualProtect(&calls[82], sizeof(void *), PAGE_READWRITE, &old))
		{
			draw = (DrawFn)calls[82];
			calls[82] = (void *)DrawBoth;
			VirtualProtect(&calls[82], sizeof(void *), old, &old);
		}
	}
}

static bool Ready(IDirect3DDevice9 *device, int w, int h)
{
	if (lit.t && lit.w == w && lit.h == h)
		return true;
	IDirect3DTexture9 *kept = front;
	front = NULL;
	Release(0);
	front = kept;
	Tell();
	bool fine = Make(device, colours, w, h, D3DFMT_A8R8G8B8) && Make(device, mirrors, w, h, D3DFMT_A8R8G8B8) && Make(device, coats, w, h, D3DFMT_A8R8G8B8) && Make(device, lit, w, h);
	static const DWORD *const code[] = { bounce_step0, bounce_step1, bounce_plain2, bounce_plain3, bounce_own3, bounce_hair3, bounce_eyes3, bounce_lens3 };
	IDirect3DPixelShader9 **to[] = { &steps[0], &steps[1], &plain2, &plain3, &own3, &special[0], &special[1], &special[2] };
	for (int i = 0; i < 8; i++)
		fine = fine && SUCCEEDED(device->CreatePixelShader(code[i], to[i]));
	if (fine)
		for (Picture *p : { &colours, &mirrors, &coats }) device->ColorFill(p->s, NULL, 0);
	else
		Release(0);
	return fine;
}

IDirect3DTexture9 *Colours(IDirect3DDevice9 *device, int w, int h)
{
	begun = false;
	return Ready(device, w, h) ? colours.t : NULL;
}

IDirect3DTexture9 *ColoursSoFar() { return colours.t; }
IDirect3DTexture9 *Mirrors() { return mirrors.t; }
IDirect3DTexture9 *Coats() { return coats.t; }

// The picture with the light that rays found, or nothing
IDirect3DTexture9 *Bounce(IDirect3DDevice9 *device, IDirect3DTexture9 *scene, int w, int h, const float *v)
{
	const Picture *found = RaysLight();
	if (!front || !found || !Ready(device, w, h))
		return NULL;
	const bool smooth = v[S_BOUNCESMOOTH] > 0;
	for (Picture &p : light)
	{
		if (p.t && p.w == found->w && p.h == found->h)
			continue;
		Drop(p);
		if (smooth && !Make(device, p, found->w, found->h))
			return NULL;
	}
	float all[8][4] = {};
	memcpy(all, camera, sizeof(camera));
	const float rest[3][4] = { { v[S_BOUNCE], 0, 0, v[S_BOUNCESATURATION] }, { 0, v[S_BOUNCESHADE], 0, v[S_ONLYBOUNCE] }, { RaysAsked()[0], RaysAsked()[1], 1.0f / found->w, 1.0f / found->h } };
	memcpy(all[4], rest, sizeof(rest));
	auto pass = [&](int step, IDirect3DTexture9 *from, IDirect3DTexture9 *add, const Picture &to, float x, float y)
	{
		all[7][0] = x; all[7][1] = y;
		device->SetRenderTarget(0, to.s);
		IDirect3DTexture9 *in[] = { from, front, colours.t, add };
		for (int i = 0; i < 4; i++) device->SetTexture(i, in[i]);
		device->SetPixelShader(steps[step]);
		device->SetPixelShaderConstantF(0, all[0], 8);
		Square(device, to.w, to.h);
	};
	for (int i = 1; i < 3; i++)
	{
		device->SetSamplerState(i, D3DSAMP_MINFILTER, D3DTEXF_POINT);
		device->SetSamplerState(i, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
	}
	if (smooth)
	{
		const Picture *from = found;
		// Wide while there are few samples. Later ones have the corners sharp, and outnumber those
		for (float size = 1; size < (SamplesSoFar() <= 12 ? 2 + v[S_BOUNCESMOOTH] * 4 : 2); size *= 3)
		{
			pass(0, from->t, NULL, light[1], size / found->w, 0);
			pass(0, light[1].t, NULL, light[0], 0, size / found->h);
			from = &light[0];
		}
	}
	pass(1, scene, smooth ? light[0].t : found->t, lit, 0, 0);
	for (int i = 1; i < 3; i++)
	{
		device->SetSamplerState(i, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
		device->SetSamplerState(i, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
	}
	return lit.t;
}
