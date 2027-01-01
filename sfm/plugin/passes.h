#pragma once
#include <windows.h>
#include <d3d9.h>
#include <functional>

extern bool reflections; // false while a picture without them is taken
extern int drawn;

void OnRelease(void (*work)(int)); // before Direct3D starts over
IDirect3DDevice9 *Device();
void QuickPictures();
void UseLast(int sampler);
bool ReadBuffer(const char *name, int format, void *out, int *wide, int *high);
extern "C" __declspec(dllexport) bool Frame(BYTE *out, int *wide, int *high);

// Pictures that are made on the way to the last one
struct Picture { IDirect3DTexture9 *t; IDirect3DSurface9 *s; int w, h; };
bool Make(IDirect3DDevice9 *device, Picture &p, int w, int h, D3DFORMAT format = D3DFMT_A16B16G16R16F);
void Drop(Picture &p);
void Square(IDirect3DDevice9 *device, int w, int h, float u = 0, float v = 0);
// While there is one the device is ours: nothing is tested or blended, the first five samplers are smooth, and afterwards everything is as it was
struct Aside
{
	IDirect3DDevice9 *device;
	IDirect3DSurface9 *targets[4], *depth;
	D3DVIEWPORT9 view;
	bool fine;
	Aside(IDirect3DDevice9 *device);
	~Aside();
};
void Plain(IDirect3DDevice9 *device);

// What is known about the scene that is drawn
extern IDirect3DTexture9 *front;  // SFM's buffer with normals and distances
extern D3DSURFACE_DESC canvas;    // what the picture is like. SFM draws the scene to another one like it, and copies it
extern float standing[4];              // where the camera is
extern float camera[4][4];        // its axes, what turns places on the screen into places, the middle of the screen, how far it sees

class IShaderDynamicAPI;
extern bool sampleBegins; // SFM can draw our material more than once for a sample. What was gathered in between has to stay
void LookAhead(IShaderDynamicAPI *api, const float *settings, float time); // NULL when there are none
void Own(const float (*looks)[4]); // the colour of what is drawn next and how it mirrors, four times four numbers as in bounce.hlsl
bool RaysMirror(); // whether rays look for what Luster's materials mirror, in place of a cubemap
IDirect3DTexture9 *Bounce(IDirect3DDevice9 *device, IDirect3DTexture9 *scene, int w, int h, const float *settings);

class ITexture;
class Vector;
class VMatrix;
struct FlashlightState_t;
void FogAhead(IDirect3DDevice9 *device, const float *settings, const float *tint, float exposure, float time);
void LampsAhead(IDirect3DDevice9 *device, const std::function<void(ITexture *, int)> &bind);
bool LampReady(IDirect3DDevice9 *device, const FlashlightState_t &lamp, const VMatrix &to, float (*all)[4]);
void FogSeen(IDirect3DDevice9 *device, const Vector &from);
void FogLamp(IDirect3DDevice9 *device, const FlashlightState_t &lamp, const VMatrix &to);
IDirect3DTexture9 *Fog(IDirect3DDevice9 *device, IDirect3DTexture9 *scene);
IDirect3DTexture9 *EachSample(IDirect3DDevice9 *device, IDirect3DTexture9 *scene, float *share, const float *settings, float time, const float *view);
bool Enough(float time, const float *view = NULL);
int SamplesSoFar();
IDirect3DTexture9 *Denoise(IDirect3DDevice9 *device, IDirect3DTexture9 *scene, int w, int h, const float *settings);
IDirect3DTexture9 *Colours(IDirect3DDevice9 *device, int w, int h); // of the textures alone, for every pixel of this sample
IDirect3DTexture9 *ColoursSoFar();
IDirect3DTexture9 *Mirrors(); // how Luster's materials mirror, and what lies over them
IDirect3DTexture9 *Coats();
bool Reflects(const float *settings);
void ReflectWays(IDirect3DDevice9 *device, const Picture &to, const float *settings, float time); // which way each pixel looks for what it mirrors
IDirect3DTexture9 *Reflect(IDirect3DDevice9 *device, IDirect3DTexture9 *scene, IDirect3DTexture9 *seen, IDirect3DTexture9 *ways, const float *settings);
bool Traces(const float *settings);
void DrawEverything(bool on); // also what the camera doesn't see
void RaysAhead(IDirect3DDevice9 *device, const float *settings, float exposure, const std::function<void(ITexture *, int)> &bind);
void RaysDrawn(IDirect3DDevice9 *device, INT base, UINT least, UINT count, UINT first, UINT triangles, const float *tint, bool older, bool unlit);
void RaysGo(IDirect3DDevice9 *device, const float *settings, float time, IDirect3DTexture9 *scene); // lights of our own go right into the scene
void RaysLamp(IDirect3DDevice9 *device, const FlashlightState_t &lamp, const VMatrix &to);
bool RaysOn();
void RaysNew(); // forgets the models and lamps of the last sample
IDirect3DTexture9 *RaysReflection();
IDirect3DTexture9 *RaysWays();
const Picture *RaysLight();
// Lights of our own
bool LightsOn();
bool LightsLate();
extern "C" __declspec(dllexport) void RaysSoon(); // there are render settings
void LightsNew();
void LightDrawn(IDirect3DDevice9 *device, bool counts); // what is drawn now may be one
int LightsReady(IDirect3DDevice9 *device, const float *eye, float exposure, const float *settings); // how many there are
void LightStep(IDirect3DDevice9 *device, int lamp, IDirect3DTexture9 *places, const std::initializer_list<IDirect3DTexture9 *> &look, const Picture &ways, const Picture &gives);
void LightAdd(IDirect3DDevice9 *device, IDirect3DTexture9 *hits, IDirect3DTexture9 *gives, const Picture &to);
bool LightInAir(int lamp, float (*to)[4]);
const Picture *FogLight(IDirect3DDevice9 *device, int light, const Picture &places, const Picture &ways, const Picture &gives);
const float *RaysAsked(); // where in its pixels that was looked for, from the middle
