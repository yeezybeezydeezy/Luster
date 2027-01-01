// Fog. Each lamp adds the light it leaves in the air when SFM is about to add its light to the scene, as its shadows are at hand then
#include <windows.h>
#include <d3d9.h>
#include <functional>
#include <math.h>
#include <vector>
#include "BaseVSShader.h"
#include "passes.h"
#include "fog_code.h" // written by build.py
#include "settings.h"

static Picture gathered, misty;
static IDirect3DPixelShader9 *lampStep, *lightStep, *mix;
static IDirect3DVolumeTexture9 *clouds;
static float set[9][4]; // what the shaders get, up to the lamp
static float brightness, own, dice;
static Vector eye;
static bool on, some;

// Pictures of lamps, which only the material system can hand out, and only while it draws a material of ours
static struct { ITexture *texture; int frame; IDirect3DTexture9 *d3d; } cookies[32];
static int cookieCount;

static void Release(int)
{
	Drop(gathered);
	Drop(misty);
	if (lampStep) lampStep->Release();
	if (lightStep) lightStep->Release();
	if (mix) mix->Release();
	if (clouds) clouds->Release();
	lampStep = lightStep = mix = NULL; clouds = NULL;
}

static bool MakeClouds(IDirect3DDevice9 *device)
{
	const int N = 32, CELLS = 8; // it repeats
	if (FAILED(device->CreateVolumeTexture(N, N, N, 1, D3DUSAGE_DYNAMIC, D3DFMT_L8, D3DPOOL_DEFAULT, &clouds, NULL)))
		return false;
	D3DLOCKED_BOX box;
	if (FAILED(clouds->LockBox(0, &box, NULL, D3DLOCK_DISCARD)))
		return false;
	static float grid[CELLS][CELLS][CELLS];
	unsigned seed = 7;
	for (float *g = &grid[0][0][0]; g < &grid[0][0][0] + CELLS * CELLS * CELLS; g++)
		*g = (float)((seed = seed * 1664525 + 1013904223) >> 16) / 65535;
	for (int i = 0; i < N * N * N; i++)
	{
		int at[3] = { i % N, i / N % N, i / N / N }, cell[3];
		float part[3], sum = 0;
		for (int k = 0; k < 3; k++)
		{
			float p = (float)at[k] * CELLS / N;
			cell[k] = (int)p; p -= cell[k];
			part[k] = p * p * (3 - 2 * p);
		}
		for (int c = 0; c < 8; c++)
		{
			float w = 1;
			for (int k = 0; k < 3; k++) w *= c >> k & 1 ? part[k] : 1 - part[k];
			sum += w * grid[(cell[2] + (c >> 2 & 1)) % CELLS][(cell[1] + (c >> 1 & 1)) % CELLS][(cell[0] + (c & 1)) % CELLS];
		}
		((BYTE *)box.pBits)[at[2] * box.SlicePitch + at[1] * box.RowPitch + at[0]] = (BYTE)(sum * 255);
	}
	clouds->UnlockBox(0);
	return true;
}

static bool Ready(IDirect3DDevice9 *device)
{
	if (gathered.t && misty.w == canvas.Width && misty.h == canvas.Height)
		return true;
	static bool told;
	Release(0);
	if (!told) OnRelease(Release);
	told = true;
	bool fine = Make(device, gathered, canvas.Width / 2, canvas.Height / 2) && Make(device, misty, canvas.Width, canvas.Height) && MakeClouds(device)
		 && SUCCEEDED(device->CreatePixelShader(fog_step0, &lampStep)) && SUCCEEDED(device->CreatePixelShader(fog_step1, &mix)) && SUCCEEDED(device->CreatePixelShader(fog_step2, &lightStep));
	if (!fine) Release(0);
	return fine;
}

static void ReleaseCookies(int)
{
	for (auto &c : cookies) { if (c.d3d) c.d3d->Release(); c.d3d = NULL; }
	cookieCount = 0;
}

// Pictures of lamps for what comes. bind: puts a texture into the first sampler
void LampsAhead(IDirect3DDevice9 *device, const std::function<void(ITexture *, int)> &bind)
{
	static bool told;
	if (!told) OnRelease(ReleaseCookies);
	told = true;
	for (int i = 0; i < cookieCount; i++)
	{
		IDirect3DBaseTexture9 *now = NULL;
		if (cookies[i].d3d) cookies[i].d3d->Release();
		cookies[i].d3d = NULL;
		bind(cookies[i].texture, cookies[i].frame);
		if (SUCCEEDED(device->GetTexture(0, &now)) && now)
		{
			now->QueryInterface(IID_IDirect3DTexture9, (void **)&cookies[i].d3d);
			now->Release();
		}
	}
}

// For the picture that comes
void FogAhead(IDirect3DDevice9 *device, const float *v, const float *tint, float exposure, float time)
{
	on = v && v[S_FOG] > 0 && front && Ready(device);
	some = false;
	if (!on)
		return;
	dice = fmodf(dice + 0.618034f, 1);
	const float rest[5][4] = { { 0, 0, 0, max(v[S_FOGREACH], 1.0f) }, { v[S_FOG] / 1000, v[S_FOGGROUND], v[S_FOGHEIGHT], clamp(v[S_FOGFORWARD], -0.95f, 0.95f) }, { v[S_FOGCLOUDS], max(v[S_FOGCLOUDSIZE], 1.0f), dice },
		{ time * v[S_FOGWIND], time * v[S_FOGWIND] * 0.4f, time * fabsf(v[S_FOGWIND]) * -0.15f }, { tint[0], tint[1], tint[2] } };
	memcpy(set, camera, sizeof(camera));
	set[3][3] = clamp(floorf(v[S_FOGSTEPS] + 0.5f), 1.0f, 64.0f);
	memcpy(set[4], rest, sizeof(rest));
	brightness = v[S_FOGLAMPS] * exposure;
	own = v[S_FOGBRIGHTNESS];
}

// Where the picture is taken from. The sky of a map comes first, from elsewhere, and what lamps did there doesn't count
void FogSeen(IDirect3DDevice9 *device, const Vector &from)
{
	if (!on || some && from == eye)
		return;
	device->ColorFill(gathered.s, NULL, 0);
	eye = from;
	some = true;
	memcpy(set[4], &eye, 12);
}

// Puts the shadows of a lamp and its picture into samplers 4 and 5, and all else about it into the constants from 9 to 23. False when its picture isn't there yet
bool LampReady(IDirect3DDevice9 *device, const FlashlightState_t &lamp, const VMatrix &to, float (*all)[4])
{
	int i = 0;
	while (i < cookieCount && (cookies[i].texture != lamp.m_pSpotlightTexture || cookies[i].frame != lamp.m_nSpotlightTextureFrame)) i++;
	if (i == cookieCount && i < ARRAYSIZE(cookies) && lamp.m_pSpotlightTexture)
	{
		cookies[cookieCount].texture = lamp.m_pSpotlightTexture;
		cookies[cookieCount++].frame = lamp.m_nSpotlightTextureFrame;
	}
	if (i >= cookieCount || !cookies[i].d3d)
		return false; // the next sample has it
	// the shadows are in one of the samplers, whatever material comes first
	IDirect3DTexture9 *shadow = NULL;
	D3DSURFACE_DESC like;
	for (int s = 0; s < 16 && lamp.m_bEnableShadows && !shadow; s++)
	{
		IDirect3DBaseTexture9 *now = NULL;
		if (FAILED(device->GetTexture(s, &now)) || !now)
			continue;
		if (now->GetType() == D3DRTYPE_TEXTURE && SUCCEEDED(((IDirect3DTexture9 *)now)->GetLevelDesc(0, &like)) && like.Usage & D3DUSAGE_DEPTHSTENCIL)
			shadow = (IDirect3DTexture9 *)now;
		now->Release();
	}
	for (int s = 4; s < 6; s++)
	{
		DWORD soft = D3DTEXF_LINEAR, edge = D3DTADDRESS_CLAMP;
		const DWORD even[][2] = { { D3DSAMP_ADDRESSU, edge }, { D3DSAMP_ADDRESSV, edge }, { D3DSAMP_ADDRESSW, edge }, { D3DSAMP_MINFILTER, soft }, { D3DSAMP_MAGFILTER, soft }, { D3DSAMP_MIPFILTER, D3DTEXF_NONE }, { D3DSAMP_SRGBTEXTURE, s == 5 } };
		for (auto &p : even) device->SetSamplerState(s, (D3DSAMPLERSTATETYPE)p[0], p[1]);
	}
	const UberlightState_t &u = lamp.m_uberlightState;
	const float scale = lamp.m_fBrightnessScale * r_flashlightbrightness.GetFloat();
	const float about[3][4] = { { lamp.m_vecLightOrigin.x, lamp.m_vecLightOrigin.y, lamp.m_vecLightOrigin.z, max(lamp.m_FarZAtten, 1.0f) }, { lamp.m_fConstantAtten, lamp.m_fLinearAtten, lamp.m_fQuadraticAtten, shadow ? 1.0f : 0.0f },
		{ scale * lamp.m_Color[0], scale * lamp.m_Color[1], scale * lamp.m_Color[2], lamp.m_bUberlight ? 1.0f : 0.0f } };
	memcpy(all[9], about, sizeof(about));
	memcpy(all[12], to.Base(), 64);
	QAngle angles;
	matrix3x4_t out, in;
	QuaternionAngles(lamp.m_quatOrientation, angles);
	AngleMatrix(angles, lamp.m_vecLightOrigin, out);
	MatrixInvert(out, in);
	memcpy(all[16], in.Base(), 48);
	const float form[5][4] = { { 0, u.m_fCutOn - u.m_fNearEdge, u.m_fCutOff }, { 0, u.m_fCutOn, u.m_fCutOff + u.m_fFarEdge }, { 0, 1 / u.m_fNearEdge, 1 / u.m_fFarEdge }, { u.m_fShearx, u.m_fSheary, 2 / u.m_fRoundness, -u.m_fRoundness / 2 },
		{ u.m_fWidth, u.m_fWidth + u.m_fWedge, u.m_fHeight, u.m_fHeight + u.m_fHedge } };
	memcpy(all[19], form, sizeof(form));
	device->SetTexture(4, shadow);
	device->SetTexture(5, cookies[i].d3d);
	return true;
}

void FogLamp(IDirect3DDevice9 *device, const FlashlightState_t &lamp, const VMatrix &to)
{
	if (!on || !some)
		return;
	float all[24][4] = {};
	memcpy(all, set, sizeof(set));
	all[8][3] = brightness;
	Aside aside(device);
	if (!aside.fine || !LampReady(device, lamp, to, all))
		return;
	for (int i = 0; i < 3; i++) all[11][i] *= 2.5f;
	device->SetRenderTarget(0, gathered.s);
	device->SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
	for (int s = 1; s < 4; s++)
	{
		DWORD soft = s == 1 ? D3DTEXF_POINT : D3DTEXF_LINEAR, edge = s == 3 ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP;
		const DWORD even[][2] = { { D3DSAMP_ADDRESSU, edge }, { D3DSAMP_ADDRESSV, edge }, { D3DSAMP_ADDRESSW, edge }, { D3DSAMP_MINFILTER, soft }, { D3DSAMP_MAGFILTER, soft }, { D3DSAMP_MIPFILTER, D3DTEXF_NONE }, { D3DSAMP_SRGBTEXTURE, 0 } };
		for (auto &p : even) device->SetSamplerState(s, (D3DSAMPLERSTATETYPE)p[0], p[1]);
	}
	device->SetTexture(1, front);
	device->SetTexture(3, clouds);
	device->SetPixelShader(lampStep);
	device->SetPixelShaderConstantF(0, all[0], 24);
	Square(device, gathered.w, gathered.h);
}

// For a light of Luster's own, rays know where it gets. Gives what to add to when it got there, or nothing
const Picture *FogLight(IDirect3DDevice9 *device, int light, const Picture &places, const Picture &ways, const Picture &gives)
{
	float all[9 + 6][4];
	memcpy(all, set, sizeof(set));
	if (!on || !some || brightness <= 0 || !LightInAir(light, all + 9))
		return NULL;
	static float more[3]; // numbers of their own, or where it is looked for and what is looked for would go together
	if (!light)
		for (int i = 0; i < 3; i++) { const float steps[] = { 0.4142136f, 0.7548777f, 0.5698403f }; more[i] = fmodf(more[i] + steps[i], 1); }
	all[7][3] = fmodf(more[0] + light * 0.3819660f, 1);
	all[14][0] = more[1]; all[14][1] = more[2]; // it has no use for the rest of the light
	all[8][3] = brightness;
	for (int s = 1; s < 4; s += 2)
		for (D3DSAMPLERSTATETYPE to : { D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV, D3DSAMP_ADDRESSW }) device->SetSamplerState(s, to, s == 3 ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP);
	device->SetSamplerState(3, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
	device->SetSamplerState(3, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
	device->SetTexture(1, front);
	device->SetTexture(3, clouds);
	device->SetRenderTarget(0, places.s);
	device->SetRenderTarget(1, ways.s);
	device->SetRenderTarget(2, gives.s);
	device->SetPixelShader(lightStep);
	device->SetPixelShaderConstantF(0, all[0], ARRAYSIZE(all));
	Square(device, places.w, places.h);
	device->SetRenderTarget(1, NULL);
	device->SetRenderTarget(2, NULL);
	device->SetSamplerState(3, D3DSAMP_MINFILTER, D3DTEXF_POINT);
	device->SetSamplerState(3, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
	for (D3DSAMPLERSTATETYPE to : { D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV }) device->SetSamplerState(3, to, D3DTADDRESS_CLAMP);
	return &gathered;
}

// The picture in the fog, or nothing
IDirect3DTexture9 *Fog(IDirect3DDevice9 *device, IDirect3DTexture9 *scene)
{
	if (!on || !some)
		return NULL;
	float all[9][4];
	memcpy(all, set, sizeof(set));
	all[7][0] = 1.0f / gathered.w; all[7][1] = 1.0f / gathered.h;
	all[8][3] = own;
	device->SetSamplerState(1, D3DSAMP_MINFILTER, D3DTEXF_POINT);
	device->SetSamplerState(1, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
	device->SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	device->SetRenderTarget(0, misty.s);
	device->SetTexture(0, scene);
	device->SetTexture(1, front);
	device->SetTexture(2, gathered.t);
	device->SetPixelShader(mix);
	device->SetPixelShaderConstantF(0, all[0], 9);
	Square(device, misty.w, misty.h);
	device->SetSamplerState(1, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
	device->SetSamplerState(1, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
	return misty.t;
}
