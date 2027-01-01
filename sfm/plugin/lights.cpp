// Lights with the units and the sizes of Blender's. Each is a model in the shot that has a material with its settings and that nothing is seen of, so it is
// moved, keyed and locked to other things like any model
#include <windows.h>
#include <d3d9.h>
#include <math.h>
#include <initializer_list>
#include "BaseVSShader.h"
#include "passes.h"
#include "shine.h"
#include "lights_code.h" // written by build.py
#include "settings.h"
#include "light_settings.h"

const float METRE = 39.3701f, PI = 3.14159265f;
enum { POINT_, SUN, SPOT, RECTANGLE, ELLIPSE };
const int MOST = 64, AT_ONCE = 16; // bounced light picks one of that many
const int REGISTERS = 8 + AT_ONCE * 6;
struct Light { float at[4], x[4], y[4], z[4], shine[4], more[4]; }; // as in lights.hlsl
struct Lamp { Light l; float bounce, volume; };
static Lamp lamps[MOST];
static int count, shown; // in this sample, and in the one before
static float pending[L_SETTINGS];
static bool waits;
static IDirect3DPixelShader9 *steps[3];
static IDirect3DTexture9 *tables[2];
static float set[REGISTERS][4];

BEGIN_VS_SHADER(LusterLight, "A light of Luster's")
	BEGIN_SHADER_PARAMS
		L_SETTINGS_PARAMS
	END_SHADER_PARAMS
	SHADER_INIT_PARAMS()
	{
		for (int i = 0; i < L_SETTINGS; i++)
			InitFloatParam(L_FIRST_SETTING + i, params, L_usual[i]);
	}
	SHADER_FALLBACK { return 0; }
	SHADER_INIT {}
	SHADER_DRAW
	{
		SHADOW_STATE
		{
			pShaderShadow->EnableColorWrites(false);
			pShaderShadow->EnableAlphaWrites(false);
			pShaderShadow->EnableDepthWrites(false);
			pShaderShadow->VertexShaderVertexFormat(VERTEX_POSITION, 1, 0, 0);
			pShaderShadow->SetVertexShader("luster_bloom_vs30", 0);
			pShaderShadow->SetPixelShader("luster_bloom_ps30", 0);
		}
		DYNAMIC_STATE
		{
			for (int i = 0; i < L_SETTINGS; i++)
				pending[i] = params[L_FIRST_SETTING + i]->GetFloatValue();
			waits = true; // where it is comes with the draw
			shown = max(shown, 1); // the first one of all switches the rest on for the next picture
			pShaderAPI->SetVertexShaderIndex(0);
			pShaderAPI->SetPixelShaderIndex(0);
		}
		Draw();
	}
END_SHADER

// The colour of something that hot, as bright as white. The curves of the eye are those of Wyman, Sloan and Shirley, 2013
static void Hot(float kelvin, float *out)
{
	auto bell = [](float x, float middle, float left, float right) { const float t = (x - middle) * (x < middle ? left : right); return expf(-0.5f * t * t); };
	float x = 0, y = 0, z = 0;
	for (float nm = 380; nm <= 780; nm += 5)
	{
		const float much = powf(560 / nm, 5) / (expf(1.4387769e7f / (nm * kelvin)) - 1);
		x += much * (1.056f * bell(nm, 599.8f, 0.0264f, 0.0323f) + 0.362f * bell(nm, 442.0f, 0.0624f, 0.0374f) - 0.065f * bell(nm, 501.1f, 0.0490f, 0.0382f));
		y += much * (0.821f * bell(nm, 568.8f, 0.0213f, 0.0247f) + 0.286f * bell(nm, 530.9f, 0.0613f, 0.0322f));
		z += much * (1.217f * bell(nm, 437.0f, 0.0845f, 0.0278f) + 0.681f * bell(nm, 459.0f, 0.0385f, 0.0725f));
	}
	x /= y; z /= y;
	out[0] = max(3.2404542f * x - 1.5371385f - 0.4985314f * z, 0.0f);
	out[1] = max(-0.9692660f * x + 1.8760108f + 0.0415560f * z, 0.0f);
	out[2] = max(0.0556434f * x - 0.2040259f + 1.0572252f * z, 0.0f);
}

bool LightsOn() { return shown || count; }
void LightsNew() { count = 0; }

void LightDrawn(IDirect3DDevice9 *device, bool counts)
{
	if (!waits)
		return;
	waits = false;
	if (!counts)
		return;
	float bone[3][4];
	device->GetVertexShaderConstantF(58, bone[0], 3);
	const float *v = pending;
	const int kind = clamp((int)(v[L_LIGHTKIND] + 0.5f), 0, 4);
	Lamp lamp = {};
	Light &l = lamp.l;
	float wide = max(v[L_LIGHTWIDTH], 0.1f) / 2, high = max(v[L_LIGHTHEIGHT], 0.1f) / 2, area;
	const float radius = max(v[L_LIGHTRADIUS], 0.02f), half = DEG2RAD(clamp(v[L_LIGHTANGLE], 0.02f, 170.0f)) / 2;
	// it points where its model looks
	for (int i = 0; i < 3; i++) { l.at[i] = bone[i][3]; l.x[i] = bone[i][1]; l.y[i] = bone[i][2]; l.z[i] = bone[i][0]; }
	l.at[3] = kind + (1 - clamp(v[L_LIGHTSHADOW], 0.0f, 1.0f)) * 0.4f;
	float much = (kind == SUN ? v[L_LIGHTSTRENGTH] : v[L_LIGHTPOWER]) * exp2f(v[L_LIGHTEXPOSURE]);
	if (kind == SUN) { l.x[3] = tanf(half); area = PI * sinf(half) * sinf(half); much /= area; }
	else if (kind == RECTANGLE || kind == ELLIPSE)
	{
		l.x[3] = wide; l.y[3] = high;
		area = (kind == ELLIPSE ? PI : 4) * wide * high / (METRE * METRE);
		much /= PI * area;
	}
	else { l.x[3] = radius; area = 4 * PI * radius * radius / (METRE * METRE); much /= PI * area; }
	if (v[L_LIGHTNORMALIZE] < 0.5f) much *= area;
	float hot[3] = { 1, 1, 1 };
	if (v[L_LIGHTUSETEMPERATURE] > 0) Hot(v[L_LIGHTTEMPERATURE], hot);
	for (int i = 0; i < 3; i++) l.shine[i] = much * v[L_LIGHTRED + i] * (1 + (hot[i] - 1) * v[L_LIGHTUSETEMPERATURE]);
	l.z[3] = v[L_LIGHTSOFTFALLOFF];
	l.shine[3] = kind != SUN && v[L_LIGHTDISTANCE] > 0 ? 1 / v[L_LIGHTDISTANCE] : 0;
	l.more[0] = v[L_LIGHTDIFFUSE]; l.more[1] = v[L_LIGHTSPECULAR];
	if (kind == SPOT)
	{
		const float edge = cosf(DEG2RAD(clamp(v[L_LIGHTSPOTSIZE], 1.0f, 179.0f)) / 2), soft = max((1 - edge) * v[L_LIGHTSPOTBLEND], 1e-4f);
		l.more[2] = 1 / soft; l.more[3] = -edge / soft;
	}
	lamp.bounce = v[L_LIGHTBOUNCE]; lamp.volume = v[L_LIGHTVOLUME];
	for (int i = 0; i < count; i++)
		if (!memcmp(&lamps[i], &lamp, sizeof(lamp))) return; // SFM can draw a thing twice
	static bool told;
	if (count == MOST && !told) { Warning("Luster: only %d of its lights can shine at a time.\n", MOST); told = true; }
	if (much > 0 && count < MOST) lamps[count++] = lamp;
}

static void Release(int)
{
	for (auto &s : steps) { if (s) s->Release(); s = NULL; }
	for (auto &t : tables) { if (t) t->Release(); t = NULL; }
}

static bool Ready(IDirect3DDevice9 *device)
{
	if (tables[1])
		return true;
	static bool told;
	if (!told) OnRelease(Release);
	told = true;
	bool fine = true;
	static const DWORD *const code[] = { lights_step0, lights_step1, lights_step2 };
	for (int i = 0; i < 3; i++) fine = fine && (steps[i] || SUCCEEDED(device->CreatePixelShader(code[i], &steps[i])));
	for (int i = 0; i < 2 && fine; i++)
	{
		IDirect3DTexture9 *copy = NULL;
		D3DLOCKED_RECT lock;
		fine = SUCCEEDED(device->CreateTexture(SHINE, SHINE, 1, 0, D3DFMT_A32B32G32R32F, D3DPOOL_SYSTEMMEM, &copy, NULL)) && SUCCEEDED(device->CreateTexture(SHINE, SHINE, 1, 0, D3DFMT_A32B32G32R32F, D3DPOOL_DEFAULT, &tables[i], NULL)) && SUCCEEDED(copy->LockRect(0, &lock, NULL, 0));
		if (fine)
		{
			for (int y = 0; y < SHINE; y++) memcpy((BYTE *)lock.pBits + y * lock.Pitch, &shine[i][y * SHINE * 4], SHINE * 16);
			copy->UnlockRect(0);
			fine = SUCCEEDED(device->UpdateTexture(copy, tables[i]));
		}
		if (copy) copy->Release();
	}
	if (!fine) Release(0);
	return fine;
}

int LightsReady(IDirect3DDevice9 *device, const float *eye, float exposure, const float *v)
{
	shown = count;
	if (!count || !Ready(device))
		return 0;
	static float dice[3];
	dice[0] = fmodf(dice[0] + 0.7548777f, 1);
	dice[1] = fmodf(dice[1] + 0.5698403f, 1);
	dice[2] = fmodf(dice[2] + 0.6180340f, 1);
	memcpy(set[0], dice, 8);
	memcpy(set[1], eye, 12);
	set[2][0] = dice[2]; set[2][1] = exposure;
	set[3][0] = v[S_FOG] / 1000; set[3][1] = v[S_FOGGROUND]; set[3][2] = v[S_FOGHEIGHT];
	set[0][2] = 0.5f; set[0][3] = 0.5f;
	return count;
}

// What fog needs of one, as in the shaders. False when it leaves nothing in the air
bool LightInAir(int lamp, float (*to)[4])
{
	const Lamp &from = lamps[lamp];
	memcpy(to, &from.l, sizeof(Light));
	for (int i = 0; i < 3; i++) to[4][i] *= from.volume;
	return from.volume > 0;
}

void LightStep(IDirect3DDevice9 *device, int lamp, IDirect3DTexture9 *places, const std::initializer_list<IDirect3DTexture9 *> &look, const Picture &ways, const Picture &gives)
{
	float all[REGISTERS][4];
	memcpy(all, set, sizeof(all));
	const int some = lamp < 0 ? min(count, AT_ONCE) : 1, first = lamp < 0 ? (int)(set[2][0] * count) : lamp;
	all[1][3] = (float)some;
	// each of them takes numbers of its own
	all[0][0] = fmodf(all[0][0] + (lamp + 1) * 0.3819660f, 1);
	all[0][1] = fmodf(all[0][1] + (lamp + 1) * 0.6710436f, 1);
	for (int i = 0; i < some; i++)
	{
		const Lamp &from = lamps[(first + i) % count];
		memcpy(all[8 + i * 6], &from.l, sizeof(Light));
		for (int j = 0; j < 3; j++) all[8 + i * 6 + 4][j] *= set[2][1] * (lamp < 0 ? (float)count / some : 1); // for the others
		if (lamp < 0) all[8 + i * 6 + 5][0] *= from.bounce;
	}
	device->SetTexture(0, places);
	int s = 1;
	for (IDirect3DTexture9 *t : look) device->SetTexture(s++, t);
	for (int i = 0; i < 2; i++)
		device->SetTexture(4 + i, tables[i]);
	device->SetRenderTarget(0, ways.s);
	device->SetRenderTarget(1, gives.s);
	device->SetPixelShader(steps[lamp < 0]);
	device->SetPixelShaderConstantF(0, all[0], REGISTERS);
	Square(device, ways.w, ways.h);
	device->SetRenderTarget(1, NULL);
}

void LightAdd(IDirect3DDevice9 *device, IDirect3DTexture9 *hits, IDirect3DTexture9 *gives, const Picture &to)
{
	device->SetRenderTarget(0, to.s);
	device->SetTexture(0, hits);
	device->SetTexture(1, gives);
	device->SetPixelShader(steps[2]);
	device->SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
	Square(device, to.w, to.h);
	device->SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
}
