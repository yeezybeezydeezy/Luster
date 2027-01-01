// Reflections on everything, and wet ground
#include "passes.h"
#include "settings.h"
#include "reflect_code.h"
#include <math.h>
#include <string.h>

static Picture mirrored;
static IDirect3DPixelShader9 *steps[2];

static void Release(int)
{
	Drop(mirrored);
	for (auto &s : steps) { if (s) s->Release(); s = NULL; }
}

static bool Ready(IDirect3DDevice9 *device, int w, int h)
{
	if (mirrored.t && mirrored.w == w && mirrored.h == h)
		return true;
	static bool told;
	Drop(mirrored);
	if (!told) OnRelease(Release);
	told = true;
	return Make(device, mirrored, w, h) && (steps[1] || SUCCEEDED(device->CreatePixelShader(reflect_step0, &steps[0])) && SUCCEEDED(device->CreatePixelShader(reflect_step1, &steps[1])));
}

bool Reflects(const float *v) { return v[S_REFLECT] > 0 || v[S_WET] > 0 || v[S_PUDDLES] > 0; }

static void Pass(IDirect3DDevice9 *device, int step, const Picture &to, const float *v, float time, std::initializer_list<IDirect3DTexture9 *> in)
{
	static float dice[4];
	if (!step)
	{
		dice[0] = fmodf(dice[0] + 0.7548777f, 1);
		dice[1] = fmodf(dice[1] + 0.5698403f, 1);
		dice[2] = fmodf(dice[2] + 0.8191725f, 1); // numbers of their own, or some pixels would look the same way for ever
		dice[3] = fmodf(dice[3] + 0.4142136f, 1);
	}
	float all[10][4];
	memcpy(all, camera, sizeof(camera));
	const float rest[6][4] = { { standing[0], standing[1], standing[2], fmodf(time, 1000) }, { v[S_REFLECT], v[S_REFLECTAHEAD], v[S_REFLECTROUGH], 1.0f / to.w }, { v[S_REFLECTFLOORS], v[S_REFLECTTEXTURE], 1.0f / to.h, v[S_ONLYREFLECT] },
		{ v[S_PUDDLES], v[S_PUDDLESIZE], v[S_WET], v[S_RIPPLES] }, { dice[0], dice[1], v[S_REFLECTFLAT], dice[2] }, { dice[3] } };
	memcpy(all[4], rest, sizeof(rest));
	int i = 0;
	for (IDirect3DTexture9 *t : in)
	{
		device->SetSamplerState(i, D3DSAMP_MINFILTER, D3DTEXF_POINT); // all are as large as the picture
		device->SetSamplerState(i, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
		device->SetTexture(i++, t);
	}
	device->SetRenderTarget(0, to.s);
	device->SetPixelShader(steps[step]);
	device->SetPixelShaderConstantF(0, all[0], 10);
	Square(device, to.w, to.h);
	while (i--)
	{
		device->SetSamplerState(i, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
		device->SetSamplerState(i, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
	}
}

void ReflectWays(IDirect3DDevice9 *device, const Picture &to, const float *v, float time)
{
	if (Ready(device, canvas.Width, canvas.Height))
		Pass(device, 0, to, v, time, { NULL, front, ColoursSoFar(), NULL, NULL, Mirrors(), Coats() });
	else
		device->ColorFill(to.s, NULL, 0);
}

IDirect3DTexture9 *Reflect(IDirect3DDevice9 *device, IDirect3DTexture9 *scene, IDirect3DTexture9 *seen, IDirect3DTexture9 *ways, const float *v)
{
	if (!seen || !Ready(device, canvas.Width, canvas.Height))
		return NULL;
	Pass(device, 1, mirrored, v, 0, { scene, front, ColoursSoFar(), seen, ways, Mirrors(), Coats() });
	return mirrored.t;
}
