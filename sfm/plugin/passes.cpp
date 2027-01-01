// Depth, normals and masks of what SFM shows, for the window
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <string>
#include <vector>
#include "passes.h"
#include "tier0/memdbgon.h"

struct Pixel { float n[3], depth; };
static std::vector<Pixel> shown;
static std::vector<float> normals, depths;
static std::vector<std::vector<unsigned short>> masks;
static int wide, high, looks;

bool reflections = true;
int drawn;

extern "C" __declspec(dllexport) void Reflections(bool on) { reflections = on; }
// Goes up whenever Luster draws something, so it tells when a new picture is there
extern "C" __declspec(dllexport) int Drawn() { return drawn; }

// The buffer is a little larger than the picture on every side
static bool Look(std::vector<Pixel> &out)
{
	int w, h;
	if (!Frame(NULL, &wide, &high) || !ReadBuffer("_rt_IFM_Front_ND_Buffer", 29, NULL, &w, &h))
		return false;
	std::vector<Pixel> all(w * h);
	ReadBuffer("_rt_IFM_Front_ND_Buffer", 29, all.data(), &w, &h);
	out.resize(wide * high);
	int left = (w - wide) / 2, top = (h - high) / 2;
	if (left < 0 || top < 0)
		return false;
	for (int y = 0; y < high; y++)
		memcpy(&out[y * wide], &all[(y + top) * w + left], wide * sizeof(Pixel));
	return true;
}

// What is at a place of the picture, each from 0 to 1. out: where the camera is, which way that is, where it is and where it faces. 0: no picture yet, 1: only the sky, 2: all of it
extern "C" __declspec(dllexport) int Seen(float x, float y, float *out)
{
	int w, h;
	if (!canvas.Width || !camera[3][2] || !Look(shown) || !ReadBuffer("_rt_IFM_Front_ND_Buffer", 29, NULL, &w, &h))
		return 0;
	const int px = min((int)(x * wide), wide - 1), py = min((int)(y * high), high - 1);
	const Pixel &p = shown[py * wide + px];
	const float across = (((px + 0.5f + (w - wide) / 2) / w - 0.5f) * 2 + camera[3][0]) * camera[0][3], up = (((py + 0.5f + (h - high) / 2) / h - 0.5f) * -2 + camera[3][1]) * camera[1][3];
	for (int i = 0; i < 3; i++)
	{
		const float way = camera[0][i] * across + camera[1][i] * up - camera[2][i];
		out[i] = standing[i]; out[3 + i] = way; out[6 + i] = standing[i] + way * p.depth * camera[3][2]; out[9 + i] = p.n[i];
	}
	return p.depth > 0 ? 2 : 1;
}

extern "C" __declspec(dllexport) void StartFrame(int characters)
{
	masks.assign(characters, {});
	normals.clear();
	depths.clear();
	looks = 0;
}

// Takes in the picture as it is
extern "C" __declspec(dllexport) bool AddFrame()
{
	if (!Look(shown))
		return false;
	normals.resize(shown.size() * 3);
	if (depths.empty())
		for (const Pixel &p : shown)
			depths.push_back(p.depth);
	for (size_t i = 0; i < shown.size(); i++)
		for (int k = 0; k < 3; k++)
			normals[i * 3 + k] += shown[i].n[k];
	looks++;
	return true;
}

// Takes in the picture without a character: what is different now is where it was
extern "C" __declspec(dllexport) bool AddMask(int character)
{
	std::vector<Pixel> without;
	if (!Look(without) || without.size() != shown.size())
		return false;
	masks[character].resize(shown.size());
	for (size_t i = 0; i < shown.size(); i++)
		masks[character][i] += memcmp(&shown[i], &without[i], sizeof(Pixel)) != 0;
	return true;
}

// A mask as blue, green, red and nothing
extern "C" __declspec(dllexport) void GetMask(int character, BYTE *out)
{
	for (size_t i = 0; i < masks[character].size(); i++, out += 4)
	{
		out[0] = out[1] = out[2] = (BYTE)(masks[character][i] * 255 / looks);
		out[3] = 255;
	}
}

// What the first picture has more than the second one, in the first one's place
extern "C" __declspec(dllexport) void Difference(BYTE *more, const BYTE *less, int pixels)
{
	for (int i = 0; i < pixels * 4; i++)
		more[i] = more[i] > less[i] ? more[i] - less[i] : 0;
}

template <class T> static void Put(std::string &to, T value) { to.append((const char *)&value, sizeof(value)); }
static void Attribute(std::string &to, const char *name, const char *type, const std::string &value)
{
	to.append(name, strlen(name) + 1);
	to.append(type, strlen(type) + 1);
	Put(to, (int)value.size());
	to += value;
}

static unsigned short Half(float f)
{
	int e;
	float m = frexpf(fabsf(f), &e);
	if (e < -13) return 0;
	int bits = ((e + 14) << 10) + (int)((m * 2 - 1) * 1024 + 0.5f);
	return (unsigned short)(bits | (f < 0 ? 0x8000 : 0));
}

// OpenEXR with 16 bit floats and no compression. Every line has all of blue, then green, then red
static bool WriteExr(const wchar_t *path, const std::vector<float> &data)
{
	std::string file("\x76\x2f\x31\x01\x02\0\0\0", 8), list, box, one;
	for (const char *name : { "B", "G", "R" })
	{
		list.append(name, 2);
		for (int value : { 1, 0, 1, 1 }) // half, not linear, every pixel across and down
			Put(list, value);
	}
	list += '\0';
	for (int value : { 0, 0, wide - 1, high - 1 })
		Put(box, value);
	Put(one, 1.0f);
	Attribute(file, "channels", "chlist", list);
	Attribute(file, "compression", "compression", std::string(1, '\0'));
	Attribute(file, "dataWindow", "box2i", box);
	Attribute(file, "displayWindow", "box2i", box);
	Attribute(file, "lineOrder", "lineOrder", std::string(1, '\0'));
	Attribute(file, "pixelAspectRatio", "float", one);
	Attribute(file, "screenWindowCenter", "v2f", std::string(8, '\0'));
	Attribute(file, "screenWindowWidth", "float", one);
	file += '\0';
	const int line = wide * 6;
	const size_t first = file.size() + (size_t)high * 8;
	for (int y = 0; y < high; y++)
		Put(file, (unsigned long long)(first + (size_t)y * (line + 8)));
	file.reserve(first + (size_t)high * (line + 8));
	for (int y = 0; y < high; y++)
	{
		Put(file, y);
		Put(file, line);
		for (int c = 2; c >= 0; c--)
			for (int x = 0; x < wide; x++)
				Put(file, Half(data[(y * wide + x) * 3 + c]));
	}
	FILE *out = _wfopen(path, L"wb");
	if (!out)
		return false;
	bool good = fwrite(file.data(), file.size(), 1, out) == 1;
	return fclose(out) == 0 && good;
}

// distance: from the camera to the end of what it sees, in units
extern "C" __declspec(dllexport) bool SaveDepth(const wchar_t *path, float distance)
{
	std::vector<float> out(depths.size() * 3);
	for (size_t i = 0; i < depths.size(); i++)
		out[i * 3] = out[i * 3 + 1] = out[i * 3 + 2] = depths[i] > 0 ? depths[i] * distance : 1;
	return WriteExr(path, out);
}

// axes: what is right, up and towards the camera. They become red, green and blue, with the middle at 0.5
extern "C" __declspec(dllexport) bool SaveNormals(const wchar_t *path, const float *axes)
{
	std::vector<float> out(normals.size());
	for (size_t i = 0; i < normals.size(); i += 3)
	{
		const float *n = &normals[i];
		float size = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
		for (int k = 0; k < 3; k++)
			out[i + k] = size > 0 ? 0.5f + 0.5f * (n[0] * axes[k * 3] + n[1] * axes[k * 3 + 1] + n[2] * axes[k * 3 + 2]) / size : 0;
	}
	return WriteExr(path, out);
}
