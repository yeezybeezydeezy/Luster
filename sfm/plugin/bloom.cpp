// Luster's bloom. SFM adds its own in a last step, with a shader called sfm_integercombine_shader. In shots with settings for it, this draws
// over what that has done, from the same picture. Other shots are left as SFM makes them.
#include <windows.h>
#include <d3d9.h>
#include <math.h>
#include <stdio.h>
#include <vector>
#include "BaseVSShader.h"
#include "../../materialsystem/IShaderSystem.h"
#include "passes.h"
#include "bloom_code.h" // written by build.py
#include "settings.h"   // as well

static struct { float v[SETTINGS], tint[3], raytint[3], shadow[3], light[3], frame; int table; } set;
static void TakePlace();
static int since = 1000; // how many pictures ago the settings were in the scene

// A colour of the circle, mixed into white. It keeps as much light
static void Tint(float hue, float much, float *out)
{
	float sum = 0;
	for (int i = 0; i < 3; i++)
	{
		float at = fabsf(fmodf(hue / 60 + 6 - 2 * i, 6) - 3) - 1; // 3 from the colour across
		out[i] = 1 + (clamp(at, 0.0f, 1.0f) - 1) * much;
		sum += out[i] * (i == 0 ? 0.3f : i == 1 ? 0.6f : 0.1f);
	}
	for (int i = 0; i < 3; i++)
		out[i] /= max(sum, 0.2f);
}

// Draws nothing. It is on a model in the shot, so its values are saved, keyed and different in every shot like those of any material
BEGIN_VS_SHADER(LusterBloom, "Settings of the bloom")
	BEGIN_SHADER_PARAMS
		SETTINGS_PARAMS
		SHADER_PARAM(SHOTTIME, SHADER_PARAM_TYPE_FLOAT, "0", "seconds into the shot. No clock of the engine follows SFM")
		SHADER_PARAM(LUTFILE, SHADER_PARAM_TYPE_FLOAT, "0", "number of the table of colours, see ReadTable")
		SHADER_PARAM(INFRONT, SHADER_PARAM_TYPE_TEXTURE, "", "")
	END_SHADER_PARAMS
	SHADER_INIT_PARAMS()
	{
		params[INFRONT]->SetStringValue("_rt_IFM_Front_ND_Buffer");
		InitFloatParam(SHOTTIME, params, 0);
		InitFloatParam(LUTFILE, params, 0);
		for (int i = 0; i < SETTINGS; i++)
			InitFloatParam(FIRST_SETTING + i, params, usual[i]);
		RaysSoon();
	}
	SHADER_FALLBACK { return 0; }
	SHADER_INIT { LoadTexture(INFRONT); }
	void Begin(IMaterialVar **params, IShaderDynamicAPI *pShaderAPI)
	{
		for (int i = 0; i < SETTINGS; i++)
			set.v[i] = params[FIRST_SETTING + i]->GetFloatValue();
		Tint(set.v[S_BLOOMHUE], set.v[S_BLOOMTINT], set.tint);
		Tint(set.v[S_RAYSHUE], set.v[S_RAYSTINT], set.raytint);
		since = 0;
		BindTexture(SHADER_SAMPLER0, INFRONT);
		const float time = params[SHOTTIME]->GetFloatValue(), exposure = pShaderAPI->GetToneMappingScaleLinear().x;
		if (sampleBegins || !front)
		{
			LookAhead(pShaderAPI, set.v, time);
			float air[3];
			Tint(set.v[S_FOGHUE], set.v[S_FOGTINT], air);
			auto bind = [this](ITexture *texture, int frame) { BindTexture(SHADER_SAMPLER0, texture, frame); };
			if (set.v[S_FOG] > 0 || Traces(set.v))
				LampsAhead(Device(), bind);
			FogAhead(Device(), set.v, air, exposure, time);
			pShaderAPI->BindStandardTexture(SHADER_SAMPLER0, TEXTURE_LOCAL_ENV_CUBEMAP);
			RaysAhead(Device(), set.v, exposure, bind);
		}
		set.frame = floorf(time * 24 + 0.25f);
		set.table = (int)params[LUTFILE]->GetFloatValue();
		Tint(set.v[S_SHADOWHUE], set.v[S_SHADOWTINT], set.shadow);
		Tint(set.v[S_LIGHTHUE], set.v[S_LIGHTTINT], set.light);
		TakePlace();
	}

	SHADER_DRAW
	{
		// Twice: a sampler that what was drawn before left off is only on after a draw, and until then nothing can be bound to it
		for (int pass = 0; pass < 2; pass++)
		{
			SHADOW_STATE
			{
				pShaderShadow->EnableColorWrites(false);
				pShaderShadow->EnableAlphaWrites(false);
				pShaderShadow->EnableDepthWrites(false);
				pShaderShadow->EnableTexture(SHADER_SAMPLER0, true);
				pShaderShadow->VertexShaderVertexFormat(VERTEX_POSITION, 1, 0, 0);
				pShaderShadow->SetVertexShader("luster_bloom_vs30", 0);
				pShaderShadow->SetPixelShader("luster_bloom_ps30", 0);
			}
			DYNAMIC_STATE
			{
				if (pass) Begin(params, pShaderAPI);
				else pShaderAPI->BindStandardTexture(SHADER_SAMPLER0, TEXTURE_BLACK);
				pShaderAPI->SetVertexShaderIndex(0);
				pShaderAPI->SetPixelShaderIndex(0);
			}
			Draw(!pass);
		}
	}
END_SHADER

static bool fresh; // the glow is there
const int MOST = 11;
static Picture down[MOST], up[MOST], ray[4], flare; // ray: two to pass a ray to and fro, all of them, nothing
static IDirect3DPixelShader9 *steps[7]; // the last two put it all together, for a picture that is stored as light and for one that is shown
static int levels;

void Drop(Picture &p)
{
	if (p.s) p.s->Release();
	if (p.t) p.t->Release();
	memset(&p, 0, sizeof(p));
}

// A table that turns colours into others. The window makes these files from what other programs save as .cube
static struct { IDirect3DVolumeTexture9 *t; int number, size; float low[3], high[3]; } table;

static void ReleaseTable()
{
	if (table.t) table.t->Release();
	memset(&table, 0, sizeof(table));
}

static bool ReadTable(IDirect3DDevice9 *device, int number)
{
	if (table.number == number)
		return table.t != NULL;
	ReleaseTable();
	table.number = number;
	char path[64];
	sprintf_s(path, "usermod/luster_luts/%06x.lut", number);
	FILE *file = number > 0 ? fopen(path, "rb") : NULL;
	if (!file)
		return false;
	std::vector<unsigned short> colours;
	bool fine = fread(&table.size, 4, 1, file) == 1 && table.size >= 2 && table.size <= 129 && fread(table.low, 24, 1, file) == 1;
	if (fine) colours.resize((size_t)table.size * table.size * table.size * 4);
	fine = fine && fread(colours.data(), 2, colours.size(), file) == colours.size();
	fclose(file);
	const int n = table.size;
	IDirect3DVolumeTexture9 *copy = NULL;
	D3DLOCKED_BOX lock;
	fine = fine && SUCCEEDED(device->CreateVolumeTexture(n, n, n, 1, 0, D3DFMT_A16B16G16R16, D3DPOOL_SYSTEMMEM, &copy, NULL)) && SUCCEEDED(device->CreateVolumeTexture(n, n, n, 1, 0, D3DFMT_A16B16G16R16, D3DPOOL_DEFAULT, &table.t, NULL)) && SUCCEEDED(copy->LockBox(0, &lock, NULL, 0));
	if (fine)
	{
		for (int z = 0; z < n; z++)
			for (int y = 0; y < n; y++)
				memcpy((BYTE *)lock.pBits + z * lock.SlicePitch + y * lock.RowPitch, &colours[((size_t)z * n + y) * n * 4], n * 8);
		copy->UnlockBox(0);
		fine = SUCCEEDED(device->UpdateTexture(copy, table.t));
	}
	if (copy) copy->Release();
	if (!fine && table.t) { table.t->Release(); table.t = NULL; }
	return fine;
}

static void Release(int)
{
	ReleaseTable();
	for (Picture &p : down) Drop(p);
	for (Picture &p : up) Drop(p);
	for (Picture &p : ray) Drop(p);
	Drop(flare);
	for (IDirect3DPixelShader9 *&s : steps) { if (s) s->Release(); s = NULL; }
	levels = 0; fresh = false;
}

bool Make(IDirect3DDevice9 *device, Picture &p, int w, int h, D3DFORMAT format)
{
	p.w = max(w, 1); p.h = max(h, 1);
	return SUCCEEDED(device->CreateTexture(p.w, p.h, 1, D3DUSAGE_RENDERTARGET, format, D3DPOOL_DEFAULT, &p.t, NULL)) && SUCCEEDED(p.t->GetSurfaceLevel(0, &p.s));
}

void Plain(IDirect3DDevice9 *device)
{
	const DWORD plain[][2] = { { D3DRS_ZENABLE, 0 }, { D3DRS_ZWRITEENABLE, 0 }, { D3DRS_ALPHATESTENABLE, 0 }, { D3DRS_STENCILENABLE, 0 }, { D3DRS_SCISSORTESTENABLE, 0 }, { D3DRS_CULLMODE, D3DCULL_NONE }, { D3DRS_FOGENABLE, 0 }, { D3DRS_FILLMODE, D3DFILL_SOLID },
		{ D3DRS_COLORWRITEENABLE, 15 }, { D3DRS_SRGBWRITEENABLE, 0 }, { D3DRS_SRCBLEND, D3DBLEND_ONE }, { D3DRS_DESTBLEND, D3DBLEND_ONE }, { D3DRS_BLENDOP, D3DBLENDOP_ADD }, { D3DRS_ALPHABLENDENABLE, 0 }, { D3DRS_SEPARATEALPHABLENDENABLE, 0 }, { D3DRS_CLIPPLANEENABLE, 0 } };
	for (auto &p : plain) device->SetRenderState((D3DRENDERSTATETYPE)p[0], p[1]);
	device->SetFVF(D3DFVF_XYZ | D3DFVF_TEX1);
	device->SetStreamSourceFreq(0, 1);
}

static IDirect3DVertexShader9 *corners;
static IDirect3DStateBlock9 *state;

static void ReleaseAside(int)
{
	if (corners) corners->Release();
	if (state) state->Release();
	corners = NULL; state = NULL;
}

Aside::Aside(IDirect3DDevice9 *device) : device(device), fine(false)
{
	static bool told;
	if (!told) OnRelease(ReleaseAside);
	told = true;
	if (!state && (FAILED(device->CreateVertexShader(bloom_corners, &corners)) || FAILED(device->CreateStateBlock(D3DSBT_ALL, &state))))
	{
		ReleaseAside(0);
		return;
	}
	fine = true;
	state->Capture();
	device->GetViewport(&view);
	for (int i = 0; i < 4; i++)
	{
		targets[i] = NULL;
		device->GetRenderTarget(i, &targets[i]);
		if (i) device->SetRenderTarget(i, NULL);
	}
	depth = NULL;
	device->GetDepthStencilSurface(&depth);
	device->SetDepthStencilSurface(NULL);
	Plain(device);
	for (int i = 0; i < 5; i++)
	{
		const DWORD even[][2] = { { D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP }, { D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP }, { D3DSAMP_MINFILTER, D3DTEXF_LINEAR }, { D3DSAMP_MAGFILTER, D3DTEXF_LINEAR }, { D3DSAMP_MIPFILTER, D3DTEXF_NONE }, { D3DSAMP_SRGBTEXTURE, 0 } };
		for (auto &p : even) device->SetSamplerState(i, (D3DSAMPLERSTATETYPE)p[0], p[1]);
	}
	device->SetVertexShader(corners);
}

Aside::~Aside()
{
	if (!fine)
		return;
	for (int i = 0; i < 4; i++)
	{
		device->SetRenderTarget(i, targets[i]);
		if (targets[i]) targets[i]->Release();
	}
	device->SetDepthStencilSurface(depth);
	if (depth) depth->Release();
	state->Apply();
	device->SetViewport(&view);
}

static bool Ready(IDirect3DDevice9 *device, int w, int h)
{
	static int wide, high;
	static bool told;
	if (levels && w == wide && h == high)
		return true;
	Release(0);
	if (!told) OnRelease(Release);
	told = true; wide = w; high = h;
	static const DWORD *const code[] = { bloom_step0, bloom_step1, bloom_step2, bloom_step3, bloom_step4, bloom_final0, bloom_final1 };
	bool fine = true;
	for (int i = 0; i < 7; i++)
		fine = fine && SUCCEEDED(device->CreatePixelShader(code[i], &steps[i]));
	int n = 0;
	for (int x = w / 2, y = h / 2; fine && n < MOST && min(x, y) >= 3; x /= 2, y /= 2, n++)
		fine = Make(device, down[n], x, y) && Make(device, up[n], x, y);
	for (int i = 0; i < 4; i++)
		fine = fine && Make(device, ray[i], i == 3 ? 1 : w / 2, i == 3 ? 1 : h / 2);
	fine = fine && Make(device, flare, w / 2, h / 2);
	if (fine)
		device->ColorFill(ray[3].s, NULL, 0);
	else
		Release(0);
	levels = fine ? n : 0;
	return fine;
}

void Square(IDirect3DDevice9 *device, int w, int h, float u, float v)
{
	float x = 1.0f / w, y = 1.0f / h; // Direct3D 9 has the middle of pixels at whole numbers
	float square[4][5] = { { -1 - x, 1 + y, 0, u, v }, { 1 - x, 1 + y, 0, 1 - u, v }, { -1 - x, -1 + y, 0, u, 1 - v }, { 1 - x, -1 + y, 0, 1 - u, 1 - v } };
	device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, square, sizeof(square[0]));
}

static void Pass(IDirect3DDevice9 *device, int step, IDirect3DBaseTexture9 *from, int w, int h, IDirect3DBaseTexture9 *other, const Picture &to, const float (&rest)[3][4], bool add = false)
{
	float all[4][4] = { { 1.0f / w, 1.0f / h, (float)w, (float)h } };
	memcpy(all[1], rest, sizeof(rest));
	device->SetRenderTarget(0, to.s); // sets the viewport as well
	device->SetTexture(0, from);
	device->SetTexture(1, other);
	device->SetPixelShader(steps[step]);
	device->SetPixelShaderConstantF(0, all[0], 4);
	device->SetRenderState(D3DRS_ALPHABLENDENABLE, add);
	Square(device, to.w, to.h);
}



static void Glow(IDirect3DDevice9 *device, IDirect3DTexture9 *scene, int wide, int high, const float *v)
{
	{
		float k[3][4] = { { v[S_BLOOMTHRESHOLD], v[S_BLOOMSOFTNESS], max(v[S_BLOOMLIMIT], 0.1f), powf(2, v[S_EXPOSURE]) }, { max(v[S_BLOOMSTEADY], 0.0f) } };
		Pass(device, 0, scene, wide, high, NULL, down[0], k);
	}
	for (int i = 1; i < levels; i++)
	{
		float k[3][4] = {};
		Pass(device, 1, down[i - 1].t, down[i - 1].w, down[i - 1].h, NULL, down[i], k);
	}
	// how much there is of every size. They are counted from a picture 1080 high, so that it looks the same in every resolution
	float much[MOST], sum = 0;
	for (int i = 0; i < levels; i++)
	{
		float at = (i - log2f(high / 1080.0f)) / 7, off = (at - v[S_BLOOMSIZE]) / (0.1f + 0.6f * max(v[S_BLOOMSPREAD], 0.0f));
		sum += much[i] = expf(-off * off);
	}
	const Picture *wider = &ray[3];
	float sx = powf(2, 1.6f * v[S_BLOOMSTRETCH]), sy = 1 / sx;
	for (int i = levels - 1; i >= 0; i--)
	{
		float m = much[i] / max(sum, 1e-6f), part = v[S_BLOOMRAINBOW] * ((i - log2f(high / 1080.0f)) / 7 - v[S_BLOOMSIZE]) * 2;
		float k[3][4] = { { sx / wider->w, sy / wider->h }, { m * max(1 + part, 0.0f), m, m * max(1 - part, 0.0f) }, { 1, 1, 1 } };
		Pass(device, 2, wider->t, wider->w, wider->h, down[i].t, up[i], k);
		wider = &up[i];
	}
	if (v[S_RAYS] > 0)
	{
		int lines = clamp((int)(v[S_RAYSCOUNT] + 0.5f), 1, 8);
		device->SetRenderTarget(0, ray[2].s);
		device->Clear(0, NULL, D3DCLEAR_TARGET, 0, 1, 0);
		for (int i = 0; i < lines * 2; i++)
		{
			float turn = DEG2RAD(v[S_RAYSANGLE]) + i * 3.14159265f / lines, reach = max(v[S_RAYSLENGTH], 0.01f) * ray[0].w, stride = 1;
			for (int step = 0; step < 3; step++, stride *= 8)
			{
				float k[3][4] = { { cosf(turn) * stride / ray[0].w, -sinf(turn) * stride / ray[0].h }, {}, { step ? 0.0f : v[S_RAYSTHRESHOLD], 1, 1, 1 } };
				for (int c = 0; c < 3; c++)
				{
					float left = powf(0.01f, 1 / (reach * max(1 + v[S_RAYSRAINBOW] * (0.5f - 0.5f * c), 0.05f))); // after one pixel
					k[1][c] = powf(left, stride);
					if (step == 2) k[2][c + 1] = (1 - left) * 0.9f / sqrtf((float)lines);
				}
				const Picture &from = step ? ray[step - 1] : down[0];
				Pass(device, 3, from.t, from.w, from.h, NULL, ray[step], k, step == 2);
			}
		}
	}
	if (v[S_GHOSTS] > 0 || v[S_HALO] > 0)
	{
		float k[3][4] = { { v[S_GHOSTS], v[S_GHOSTSSPREAD], v[S_HALO], v[S_HALOSIZE] }, { (float)high / wide, v[S_FLARERAINBOW] } };
		const Picture &from = down[min(2, levels - 1)];
		Pass(device, 4, from.t, from.w, from.h, NULL, flare, k);
	}
}

// From the picture to the glow, the rays and the flares, and all of it to where SFM has just drawn
static void Bloom(IDirect3DDevice9 *device, IDirect3DTexture9 *scene, bool shown)
{
	D3DSURFACE_DESC size;
	if (FAILED(scene->GetLevelDesc(0, &size)) || !Ready(device, size.Width, size.Height))
		return;
	Aside aside(device);
	if (!aside.fine)
		return;
	const D3DVIEWPORT9 &view = aside.view;
	const float *v = set.v;
	scene = Denoise(device, scene, size.Width, size.Height, v);
	// the glow hardly changes once there are many samples
	static decltype(set) used;
	static int had;
	const int have = SamplesSoFar();
	bool again = have < 16 || have < had || have > had * 3 / 2 || memcmp(used.v, set.v, sizeof(set.v)) || !fresh;
	if (again)
	{
		Glow(device, scene, size.Width, size.Height, v);
		used = set; had = have; fresh = true;
	}
	device->SetRenderTarget(0, aside.targets[0]);
	device->SetViewport(&view);
	static float dice; dice = fmodf(dice + 5.588238f, 64);
	float wide = (float)size.Width / view.Width, high = (float)size.Height / view.Height;
	if (wide > 1.5f || wide < 1) wide = high = 1; // a small copy of all of it
	float all[16][4] = { { 0, 0, v[S_ONLYBLOOM], (float)size.Height }, { 2 * v[S_BLOOMSTRENGTH] * set.tint[0], 2 * v[S_BLOOMSTRENGTH] * set.tint[1], 2 * v[S_BLOOMSTRENGTH] * set.tint[2], v[S_BLOOMSATURATION] },
		{ v[S_RAYS] * set.raytint[0], v[S_RAYS] * set.raytint[1], v[S_RAYS] * set.raytint[2], v[S_DIRT] }, { 1.0f / up[0].w, 1.0f / up[0].h, max(v[S_DIRTSIZE], 0.05f), (float)size.Width / size.Height },
		{ powf(2, v[S_EXPOSURE]), v[S_ROLLOFF], v[S_FILM], v[S_ROLLWHITE] }, { 1, dice, dice }, { v[S_VIGNETTE], wide, high },
		{ v[S_AGX], v[S_BLACKS], exp2f(-v[S_MIDDLES]), exp2f(v[S_CONTRAST]) }, { v[S_SATURATION], v[S_VIBRANCE], v[S_GRAIN], max(v[S_GRAINSIZE], 0.3f) * size.Height / (1080 * high) },
		{ set.shadow[0], set.shadow[1], set.shadow[2], v[S_BARS] }, { set.light[0], set.light[1], set.light[2], v[S_SHARPEN] }, {}, { v[S_FRINGE], v[S_DISTORTION], fmodf(set.frame * 17.31f, 97), fmodf(set.frame * 5.77f, 89) } };
	// warm or cold light, as bright as before
	float *gain = all[11];
	gain[0] = exp2f(0.4f * v[S_TEMPERATURE] + 0.12f * v[S_GREENPINK]); gain[1] = exp2f(-0.25f * v[S_GREENPINK]); gain[2] = exp2f(-0.5f * v[S_TEMPERATURE] + 0.12f * v[S_GREENPINK]);
	float bright = 0.2126f * gain[0] + 0.7152f * gain[1] + 0.0722f * gain[2];
	for (int i = 0; i < 3; i++)
		gain[i] /= bright;
	if (v[S_LUT] > 0 && ReadTable(device, set.table))
	{
		const float n = (float)table.size;
		all[13][0] = v[S_LUT]; all[13][1] = (n - 1) / n; all[13][2] = 0.5f / n;
		for (int i = 0; i < 3; i++) { all[14][i] = table.low[i]; all[15][i] = 1 / max(table.high[i] - table.low[i], 1e-4f); }
		const DWORD even[][2] = { { D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP }, { D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP }, { D3DSAMP_ADDRESSW, D3DTADDRESS_CLAMP }, { D3DSAMP_MINFILTER, D3DTEXF_LINEAR }, { D3DSAMP_MAGFILTER, D3DTEXF_LINEAR }, { D3DSAMP_MIPFILTER, D3DTEXF_NONE }, { D3DSAMP_SRGBTEXTURE, 0 } };
		for (auto &p : even) device->SetSamplerState(5, (D3DSAMPLERSTATETYPE)p[0], p[1]);
		device->SetTexture(5, table.t);
	}
	IDirect3DBaseTexture9 *from[] = { scene, NULL, up[0].t, (v[S_RAYS] > 0 ? ray[2] : ray[3]).t, (v[S_GHOSTS] > 0 || v[S_HALO] > 0 ? flare : ray[3]).t };
	for (int i = 0; i < 5; i++)
		device->SetTexture(i, from[i]);
	device->SetPixelShader(steps[5 + shown]);
	device->SetPixelShaderConstantF(0, all[0], 16);
	device->SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	Square(device, view.Width, view.Height, 0.5f - 0.5f / wide, 0.5f - 0.5f / high); // SFM makes the picture larger than it shows
}

typedef void(__thiscall *DrawFn)(IShader *, IMaterialVar **params, int modulation, IShaderShadow *, IShaderDynamicAPI *, VertexCompressionType_t, CBasePerMaterialContextData **, CBasePerInstanceContextData **);
static DrawFn draw;

static void __fastcall Combine(IShader *shader, void *, IMaterialVar **params, int modulation, IShaderShadow *shadow, IShaderDynamicAPI *api, VertexCompressionType_t compression, CBasePerMaterialContextData **data, CBasePerInstanceContextData **instance)
{
	draw(shader, params, modulation, shadow, api, compression, data, instance);
	if (shadow)
		return;
	sampleBegins = true; // for when there are no samples
	if (since++ > 1)
	{
		LookAhead(api, NULL, 0);
		return;
	}
	IDirect3DDevice9 *device = Device();
	IDirect3DBaseTexture9 *now = NULL;
	if (!device || FAILED(device->GetTexture(0, &now)) || !now)
		return;
	bool shown = false;
	for (int i = 0; i < shader->GetParamCount(); i++)
		if (!_stricmp(shader->GetParamInfo(i).m_pName, "$ISFLOAT"))
			shown = params[i]->GetIntValue() != 0;
	IDirect3DTexture9 *scene = NULL;
	if (SUCCEEDED(now->QueryInterface(IID_IDirect3DTexture9, (void **)&scene)))
	{
		Bloom(device, scene, shown);
		scene->Release();
	}
	now->Release();
}

// Gets between SFM and its shader, once there is a shot with settings. All materials share the one object
static void TakePlace()
{
	QuickPictures();
	if (draw)
		return;
	HMODULE module = GetModuleHandleA("stdshader_dx9.dll");
	CreateInterfaceFn factory = module ? (CreateInterfaceFn)GetProcAddress(module, "CreateInterface") : NULL;
	IShaderDLLInternal *shaders = factory ? (IShaderDLLInternal *)factory(SHADER_DLL_INTERFACE_VERSION, NULL) : NULL;
	for (int i = 0; shaders && i < shaders->ShaderCount(); i++)
	{
		IShader *shader = shaders->GetShader(i);
		if (!_stricmp(shader->GetName(), "sfm_integercombine_shader"))
		{
			void **calls = *(void ***)shader;
			DWORD old;
			if (VirtualProtect(&calls[6], sizeof(void *), PAGE_READWRITE, &old))
			{
				draw = (DrawFn)calls[6];
				calls[6] = (void *)Combine;
				VirtualProtect(&calls[6], sizeof(void *), old, &old);
			}
		}
	}
}
