// What is done to every sample before SFM adds it to the others, and to their mean
#include <windows.h>
#include <d3d9.h>
#include <math.h>
#include "BaseVSShader.h"
#include "passes.h"
#include "clean_code.h" // written by build.py
#include "settings.h"

static Picture sample, fronts[2], known[2], smooth[2];
static IDirect3DPixelShader9 *steps[4];
static IDirect3DQuery9 *count;
static int now, looked;  // which of the two is the last one, and how many samples it has
static int samples;      // how many are in the picture
static int most;
static bool enough;      // the picture is as good as it has to be. What SFM still draws for it is left out
static float from, to;  // when the samples were taken
static float low[16], high[16]; // and what the camera was like

// The most samples a picture has had since the last time this was asked
extern "C" __declspec(dllexport) int Samples() { int n = most; most = 0; return n; }

int SamplesSoFar() { return samples; }

static void Release(int)
{
	Drop(sample);
	for (int i = 0; i < 2; i++) { Drop(fronts[i]); Drop(known[i]); Drop(smooth[i]); }
	for (IDirect3DPixelShader9 *&s : steps) { if (s) s->Release(); s = NULL; }
	if (count) count->Release();
	count = NULL;
	looked = 0;
}

static bool Ready(IDirect3DDevice9 *device, int w, int h)
{
	if (sample.t && sample.w == w && sample.h == h)
		return true;
	static bool told;
	Release(0);
	if (!told) OnRelease(Release);
	told = true;
	bool fine = Make(device, sample, w, h) && SUCCEEDED(device->CreateQuery(D3DQUERYTYPE_OCCLUSION, &count));
	for (int i = 0; i < 2; i++)
		fine = fine && Make(device, fronts[i], w, h) && Make(device, known[i], w, h) && Make(device, smooth[i], w, h);
	static const DWORD *const code[] = { clean_step0, clean_step1, clean_step2, clean_step3 };
	for (int i = 0; i < 4; i++)
		fine = fine && SUCCEEDED(device->CreatePixelShader(code[i], &steps[i]));
	if (!fine) Release(0);
	return fine;
}

// A picture that is done gets no more samples, until something moves. SFM doesn't say when it starts over, but time and camera do
bool Enough(float time, const float *view)
{
	if (!enough)
		return false;
	const float spare = (to - from) * 0.5f + 1e-4f;
	enough = time >= from - spare && time <= to + spare;
	for (int i = 0; view && enough && i < 16; i++)
	{
		const float wide = (high[i] - low[i]) * 0.5f + 1e-4f * (1 + fabsf(high[i]));
		enough = view[i] >= low[i] - wide && view[i] <= high[i] + wide;
	}
	return enough;
}

static float left; // the part of the picture that wasn't good enough when that was last measured
extern "C" __declspec(dllexport) int Left() { return (int)(left * 1e6f); }

static bool Clean(IDirect3DDevice9 *device, float limit)
{
	const float all[2][4] = { { 1.0f / sample.w, 1.0f / sample.h }, { limit, (float)samples } };
	device->SetRenderTarget(0, known[!now].s);
	device->SetRenderState(D3DRS_COLORWRITEENABLE, 0);
	device->SetTexture(2, known[now].t);
	device->SetPixelShader(steps[3]);
	device->SetPixelShaderConstantF(0, all[0], 2);
	count->Issue(D3DISSUE_BEGIN);
	Square(device, sample.w, sample.h);
	count->Issue(D3DISSUE_END);
	device->SetRenderState(D3DRS_COLORWRITEENABLE, 15);
	DWORD bad = ~0u;
	HRESULT got;
	while ((got = count->GetData(&bad, sizeof(bad), D3DGETDATA_FLUSH)) == S_FALSE) SwitchToThread();
	left = (float)bad / (sample.w * sample.h);
	return got == S_OK && left < 0.005f;
}

// share: how much of the picture this sample is, and how much are those before
IDirect3DTexture9 *EachSample(IDirect3DDevice9 *device, IDirect3DTexture9 *scene, float *share, const float *v, float time, const float *view)
{
	const bool first = share[0] > 0.999f, stale = enough;
	if (first)
	{
		enough = false;
		samples = looked = 0;
	}
	if (stale)
	{
		share[0] = 0; share[1] = 1; // nothing was drawn for it. If SFM has started over the next one is the first
		return scene;
	}
	if (first && LightsLate())
	{
		share[0] = 1; share[1] = 0; // shown, but the next one begins anew
		return scene;
	}
	if (!samples)
	{
		from = to = time;
		memcpy(low, view, sizeof(low));
		memcpy(high, view, sizeof(high));
	}
	from = min(from, time); to = max(to, time);
	for (int i = 0; i < 16; i++) { low[i] = min(low[i], view[i]); high[i] = max(high[i], view[i]); }
	samples++;
	share[0] = 1.0f / samples; share[1] = 1 - share[0];
	most = max(most, samples);
	if (v[S_BOUNCE] <= 0 && v[S_BOUNCESHADE] <= 0 && v[S_FOG] <= 0 && !Reflects(v) && v[S_DENOISE] <= 0 && v[S_FIREFLIES] <= 0 && v[S_ENOUGH] <= 0 && !LightsOn())
		return scene;
	Aside aside(device);
	if (!aside.fine)
		return scene;
	const int w = canvas.Width, h = canvas.Height;
	RaysGo(device, v, time, scene);
	if (v[S_BOUNCE] > 0 || v[S_BOUNCESHADE] > 0)
		if (IDirect3DTexture9 *lit = Bounce(device, scene, w, h, v))
			scene = lit;
	if (Reflects(v))
		if (IDirect3DTexture9 *mirrored = Reflect(device, scene, RaysReflection(), RaysWays(), v))
			scene = mirrored;
	Colours(device, w, h); // begins anew
	if (IDirect3DTexture9 *misty = Fog(device, scene))
		scene = misty;
	// what they differ by is known well enough after a while
	const bool look = (v[S_DENOISE] > 0 || v[S_ENOUGH] > 0) && (samples <= 32 || samples % 4 == 0);
	if (!look && v[S_FIREFLIES] <= 0 || !Ready(device, w, h))
		return scene;
	looked++;
	const float all[4] = { 1.0f / w, 1.0f / h, 1.0f / looked, clamp(v[S_FIREFLIES], 0.0f, 1.0f) };
	IDirect3DTexture9 *in[] = { scene, front, known[now].t, fronts[now].t };
	now = !now;
	device->SetRenderTarget(0, sample.s);
	device->SetRenderTarget(1, fronts[now].s);
	device->SetRenderTarget(2, known[now].s);
	for (int i = 0; i < 4; i++) device->SetTexture(i, in[i]);
	device->SetPixelShader(steps[0]);
	device->SetPixelShaderConstantF(0, all, 1);
	Square(device, w, h);
	device->SetRenderTarget(1, NULL);
	device->SetRenderTarget(2, NULL);
	if (v[S_ENOUGH] > 0 && samples >= 16 && samples % 8 == 0 && (samples <= 64 || samples % 32 == 0))
		enough = Clean(device, v[S_ENOUGH] / 255);
	return sample.t;
}

IDirect3DTexture9 *Denoise(IDirect3DDevice9 *device, IDirect3DTexture9 *scene, int w, int h, const float *v)
{
	const float much = v[S_DENOISE] * clamp((128 - samples) / 64.0f, 0.0f, 1.0f); // nothing is left to do after that
	if (much <= 0 || !looked || w != sample.w || h != sample.h)
		return scene;
	float all[2][4] = { { 1.0f / w, 1.0f / h }, { much, (float)samples } };
	IDirect3DTexture9 *from = scene;
	const int passes = 4;
	for (int i = 0; i <= passes; i++)
	{
		all[0][2] = (float)(1 << max(i - 1, 0));
		all[0][3] = i == passes;
		device->SetRenderTarget(0, smooth[i & 1].s);
		device->SetTexture(0, from);
		device->SetTexture(1, fronts[now].t);
		device->SetTexture(2, known[now].t);
		device->SetTexture(4, scene);
		device->SetPixelShader(steps[i ? 2 : 1]);
		device->SetPixelShaderConstantF(0, all[0], 2);
		Square(device, w, h);
		from = smooth[i & 1].t;
	}
	return from;
}
