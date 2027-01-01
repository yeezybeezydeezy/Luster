// Reads what a map is made of, and sorts triangles into a tree that rays find their way through
#include <windows.h>
#include <math.h>
#include <float.h>
#include <string.h>
#include <ppl.h>
#include <algorithm>
#include <map>
#include "geometry.h"

namespace
{
V3 operator+(V3 a, V3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
static V3 operator-(V3 a, V3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
static V3 operator*(V3 a, float f) { return { a.x * f, a.y * f, a.z * f }; }
static float Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V3 Cross(V3 a, V3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
static V3 Unit(V3 a) { float l = sqrtf(Dot(a, a)); return l > 1e-12f ? a * (1 / l) : V3{ 0, 0, 1 }; }

// Files of the game, from its folders and packages
class Files // the beginning of IBaseFileSystem
{
public:
	virtual int Read(void *out, int size, void *file) = 0;
	virtual int Write(const void *in, int size, void *file) = 0;
	virtual void *Open(const char *name, const char *how, const char *where = NULL) = 0;
	virtual void Close(void *file) = 0;
	virtual void Seek(void *file, int at, int from) = 0;
	virtual unsigned Tell(void *file) = 0;
};

struct Data
{
	std::vector<char> all;
	bool Load(const char *name)
	{
		HMODULE module = GetModuleHandleA("filesystem_stdio.dll");
		typedef void *(*Factory)(const char *, int *);
		Factory factory = module ? (Factory)GetProcAddress(module, "CreateInterface") : NULL;
		Files *files = factory ? (Files *)factory("VBaseFileSystem011", NULL) : NULL;
		void *file = files ? files->Open(name, "rb", "GAME") : NULL;
		all.clear();
		if (!file)
			return false;
		files->Seek(file, 0, 2);
		all.resize(files->Tell(file));
		files->Seek(file, 0, 0);
		const bool read = all.size() && files->Read(all.data(), (int)all.size(), file) == (int)all.size();
		files->Close(file);
		return read;
	}
	// NULL when the file ends before that. Nothing in it is taken on trust
	template <class T> const T *At(long long at, long long number = 1) const
	{
		return at >= 0 && number >= 0 && at + number * (long long)sizeof(T) <= (long long)all.size() ? (const T *)(all.data() + at) : NULL;
	}
	const char *Text(long long at) const { return at >= 0 && at < (long long)all.size() && memchr(all.data() + at, 0, all.size() - at) ? all.data() + at : ""; }
};

struct Lump { int at, size, version, packed; };
struct Face { unsigned short plane; BYTE side, on; int edge; short edges, texture, bent, fog; BYTE styles[4]; int light; float area; int low[2], size[2], original; unsigned short primitives, primitive; unsigned smooth; };
struct Texture { float to[2][4], light[2][4]; int flags, data; };
struct Bent { V3 start; int first, triangles, power; char rest[176 - 24]; };
struct Rgbe { BYTE r, g, b; signed char e; };

static V3 Light(Rgbe c) { float k = ldexpf(1 / 255.0f, c.e); return { c.r * k, c.g * k, c.b * k }; }

// The pictures of light of all faces, one next to the other
struct Shelf
{
	std::vector<float> &out;
	int wide, x, y, tall;
	Shelf(std::vector<float> &out, int wide) : out(out), wide(wide), x(0), y(0), tall(0) {}
	void Place(int w, int h, int *px, int *py)
	{
		if (x + w > wide) { x = 0; y += tall; tall = 0; }
		tall = max(tall, h);
		if ((int)out.size() < (y + tall) * wide * 4) out.resize((y + tall) * wide * 4);
		*px = x; *py = y;
		x += w;
	}
};

static V3 Rotate(const float m[3][4], V3 p, float w) { return { m[0][0] * p.x + m[0][1] * p.y + m[0][2] * p.z + m[0][3] * w, m[1][0] * p.x + m[1][1] * p.y + m[1][2] * p.z + m[1][3] * w, m[2][0] * p.x + m[2][1] * p.y + m[2][2] * p.z + m[2][3] * w }; }

// Pitch, yaw and roll in degrees
static void Matrix(V3 a, V3 at, float m[3][4])
{
	const float r = 3.14159265f / 180, sp = sinf(a.x * r), cp = cosf(a.x * r), sy = sinf(a.y * r), cy = cosf(a.y * r), sr = sinf(a.z * r), cr = cosf(a.z * r);
	const float all[3][4] = { { cp * cy, sr * sp * cy - cr * sy, cr * sp * cy + sr * sy, at.x }, { cp * sy, sr * sp * sy + cr * cy, cr * sp * sy - sr * cy, at.y }, { -sp, sr * cp, cr * cp, at.z } };
	memcpy(m, all, sizeof(all));
}

struct Mesh { std::vector<Surface> surfaces; std::vector<int> lit; int corners; std::vector<std::string> names; std::vector<short> skins; int across; };

static bool ReadModel(const std::string &name, Mesh &mesh)
{
	const std::string base = name.substr(0, name.size() > 4 ? name.size() - 4 : 0);
	Data mdl, vvd, vtx;
	if (!mdl.Load(name.c_str()) || !vvd.Load((base + ".vvd").c_str()) || !vtx.Load((base + ".dx90.vtx").c_str()))
		return false;
	const int *h = mdl.At<int>(0, 60), *v = vvd.At<int>(0, 16), *x = vtx.At<int>(0, 9);
	if (!h || !v || !x)
		return false;
	const int *folders = mdl.At<int>(h[54], h[53]), *textures = NULL;
	for (int i = 0; i < h[51]; i++)
	{
		textures = mdl.At<int>(h[52] + i * 64LL, 16);
		std::string file = textures ? mdl.Text(h[52] + i * 64LL + textures[0]) : "";
		// the first folder that has it
		Data there;
		std::string found = file;
		for (int k = 0; folders && k < h[53]; k++)
		{
			std::string full = std::string(mdl.Text(folders[k])) + file;
			if (there.Load(("materials/" + full + ".vmt").c_str())) { found = full; break; }
		}
		mesh.names.push_back(found);
	}
	mesh.across = h[55];
	if (const short *skins = mdl.At<short>(h[57], (long long)h[55] * h[56]))
		mesh.skins.assign(skins, skins + h[55] * h[56]);
	// corners, put together from parts when there are simpler versions of the model
	struct Point { float weights[3]; BYTE bones[4]; V3 p, n; float u, v; };
	std::vector<Point> points;
	const Point *stored = vvd.At<Point>(v[14], v[4]);
	if (!stored)
		return false;
	if (v[12] > 0)
	{
		const int *fix = vvd.At<int>(v[13], v[12] * 3LL);
		for (int i = 0; fix && i < v[12]; i++)
			if (fix[i * 3 + 1] >= 0 && fix[i * 3 + 2] >= 0 && fix[i * 3 + 1] + (long long)fix[i * 3 + 2] <= v[4])
				points.insert(points.end(), stored + fix[i * 3 + 1], stored + fix[i * 3 + 1] + fix[i * 3 + 2]);
	}
	else
		points.assign(stored, stored + v[4]);
	mesh.corners = 0;
	for (int b = 0; b < h[58] && b < x[7]; b++)
	{
		const long long part = h[59] + b * 16LL, xpart = x[8] + b * 8LL;
		const int *p = mdl.At<int>(part, 4), *xp = vtx.At<int>(xpart, 2);
		if (!p || !xp || p[1] < 1 || xp[0] < 1)
			continue;
		const long long model = part + p[3], xmodel = xpart + xp[1];
		const int *m = mdl.At<int>(model, 37), *xm = vtx.At<int>(xmodel, 2);
		const long long lod = xm ? xmodel + xm[1] : 0;
		const int *xl = xm && xm[0] > 0 ? vtx.At<int>(lod, 2) : NULL;
		if (!m || !xl)
			continue;
		for (int k = 0; k < m[18] && k < xl[0]; k++)
		{
			const int *s = mdl.At<int>(model + m[19] + k * 116LL, 4);
			const long long at = lod + xl[1] + k * 9LL;
			const int *xs = vtx.At<int>(at, 2);
			if (!s || !xs)
				continue;
			for (int g = 0; g < xs[0]; g++)
			{
				const long long group = at + xs[1] + g * 25LL;
				const int *q = vtx.At<int>(group, 4);
				const BYTE *corners = q ? vtx.At<BYTE>(group + q[1], q[0] * 9LL) : NULL;
				const unsigned short *index = q ? vtx.At<unsigned short>(group + q[3], q[2]) : NULL;
				for (int i = 0; corners && index && i + 2 < q[2]; i += 3)
				{
					Surface f = {};
					bool good = true;
					for (int c = 0; c < 3 && good; c++)
					{
						good = index[i + c] < q[0];
						if (!good) break;
						const long long n = (long long)m[21] / 48 + s[3] + *(const unsigned short *)(corners + index[i + c] * 9 + 4);
						good = n >= 0 && n < (long long)points.size();
						if (good) f.c[c] = { points[(size_t)n].p, points[(size_t)n].n, points[(size_t)n].u, points[(size_t)n].v, 0, 0 };
					}
					f.material = s[0];
					if (!good) continue;
					mesh.surfaces.push_back(f);
					for (int c = 0; c < 3; c++) mesh.lit.push_back(mesh.corners + index[i + c]);
				}
				if (q) mesh.corners += q[0];
			}
		}
	}
	return mesh.surfaces.size() > 0;
}

}

// The light on each corner of a model that stands in the map, made into light from six sides. False when the map has none for it
static bool ReadLit(const Data &bsp, long long file, const Mesh &mesh, const float m[3][4], float *six)
{
	static float curve[256];
	if (!curve[255])
		for (int i = 0; i < 256; i++) curve[i] = powf(i / 127.5f, 2.2f);
	const int *h = file > 0 ? bsp.At<int>(file, 10) : NULL;
	if (!h || h[0] != 2 || h[3] != 4)
		return false;
	std::vector<BYTE> colours;
	for (int i = 0; i < h[5]; i++)
	{
		const int *part = bsp.At<int>(file + 40 + i * 28LL, 7);
		const BYTE *from = part && part[1] > 0 ? bsp.At<BYTE>(file + part[2], part[1] * 4LL) : NULL;
		if (from && !part[0]) colours.insert(colours.end(), from, from + part[1] * 4);
	}
	if ((int)colours.size() != mesh.corners * 4)
		return false;
	// What each corner of each triangle faces, how large that is, and how bright
	struct Spot { float part[3], area, light[3]; int side[3]; };
	std::vector<Spot> spots(mesh.lit.size());
	for (size_t i = 0; i < spots.size(); i++)
	{
		const Surface &s = mesh.surfaces[i / 3];
		const V3 n = Rotate(m, s.c[i % 3].n, 0), across = Cross(s.c[1].p - s.c[0].p, s.c[2].p - s.c[0].p);
		const BYTE *q = &colours[mesh.lit[i] * 4];
		spots[i] = { { n.x * n.x, n.y * n.y, n.z * n.z }, sqrtf(Dot(across, across)), { curve[q[2]], curve[q[1]], curve[q[0]] }, { n.x < 0, 2 + (n.y < 0), 4 + (n.z < 0) } };
	}
	for (int i = 0; i < 24; i++) six[i] = i % 4 < 3 ? 0.1f : 0;
	for (int round = 0; round < 8; round++) // each time closer to what the corners have
	{
		float more[24] = {}, much[6] = {};
		for (const Spot &s : spots)
		{
			for (int k = 0; k < 3; k++)
			{
				float now = 1e-5f;
				for (int j = 0; j < 3; j++) now += s.part[j] * six[s.side[j] * 4 + k];
				const float ratio = s.area * s.light[k] / now;
				for (int j = 0; j < 3; j++) more[s.side[j] * 4 + k] += s.part[j] * ratio;
			}
			for (int j = 0; j < 3; j++) much[s.side[j]] += s.area * s.part[j];
		}
		for (int j = 0; j < 6; j++)
			for (int k = 0; k < 3 && much[j] > 0; k++) six[j * 4 + k] *= more[j * 4 + k] / much[j];
	}
	return true;
}

bool ReadAverage(const std::string &texture, float *colour)
{
	Data file;
	const float *there = file.Load(("materials/" + texture + ".vtf").c_str()) ? file.At<float>(32, 3) : NULL;
	if (!there)
		return false;
	memcpy(colour, there, 12);
	return true;
}

std::string ReadShader(const std::string &material)
{
	std::string name = "materials/" + material + ".vmt";
	for (int depth = 0; depth < 4; depth++)
	{
		Data file;
		if (!file.Load(name.c_str())) return "";
		const std::string text(file.all.begin(), file.all.end());
		auto word = [&](size_t from)
		{
			from = text.find_first_not_of(" \t\r\n\"", from);
			return from == std::string::npos ? std::string() : text.substr(from, text.find_first_of("\"{ \t\r\n", from) - from);
		};
		const std::string first = word(0);
		const size_t include = text.find("include");
		if (_stricmp(first.c_str(), "patch") || include == std::string::npos) return _strnicmp(first.c_str(), "LUX_", 4) ? first : first.substr(4); // the LUX addon has SFM's own shaders under these names
		name = word(text.find_first_of("\" \t", include) + 1);
	}
	return "";
}

bool ReadWorld(const char *path, World &level)
{
	level = World();
	Data bsp;
	if (!bsp.Load(path))
		return false;
	const Lump *lumps = bsp.At<Lump>(8, 64);
	if (!lumps || memcmp(bsp.all.data(), "VBSP", 4))
		return false;
	#define LUMP(type, name, n) const int name##s = lumps[n].size / sizeof(type); const type *name = lumps[n].packed ? NULL : bsp.At<type>(lumps[n].at, name##s)
	const bool bright = lumps[53].size > 0 && lumps[58].size > 0;
	LUMP(V3, point, 3); LUMP(Texture, texture, 6); LUMP(Face, face, bright ? 58 : 7); LUMP(Rgbe, luxel, bright ? 53 : 8);
	LUMP(unsigned short, edge, 12); LUMP(int, turn, 13); LUMP(int, model, 14); LUMP(int, picture, 2); LUMP(int, title, 44);
	LUMP(Bent, bend, 26); LUMP(float, bump, 33); LUMP(int, node, 5); LUMP(float, plane, 1);
	if (!point || !texture || !face || !edge || !turn || !model || !picture || !title)
		return false;
	level.wide = 1024;
	Shelf shelf(level.light, level.wide);
	std::map<std::string, int> known;
	auto material = [&](std::string name)
	{
		for (char &c : name) c = c == '\\' ? '/' : (char)tolower(c);
		auto found = known.find(name);
		if (found != known.end()) return found->second;
		level.materials.push_back(name);
		return known[name] = (int)level.materials.size() - 1;
	};
	// doors and the like stand where the map puts them
	std::vector<V3> origins(models / 12);
	std::vector<bool> shown(models / 12, false);
	if (shown.size()) shown[0] = true;
	std::string entities(bsp.At<char>(lumps[0].at, lumps[0].size) ? bsp.At<char>(lumps[0].at) : "", bsp.At<char>(lumps[0].at, lumps[0].size) ? lumps[0].size : 0);
	for (size_t at = 0; (at = entities.find('{', at)) != std::string::npos;)
	{
		size_t end = entities.find('}', at);
		if (end == std::string::npos) break;
		std::map<std::string, std::string> keys;
		std::vector<std::string> words;
		for (size_t q = at; (q = entities.find('"', q)) < end;)
		{
			size_t close = entities.find('"', q + 1);
			if (close == std::string::npos) break;
			words.push_back(entities.substr(q + 1, close - q - 1));
			q = close + 1;
		}
		for (size_t i = 0; i + 1 < words.size(); i += 2) keys[words[i]] = words[i + 1];
		if (keys["classname"] == "worldspawn") level.sky = keys["skyname"];
		const int n = keys["model"].size() > 1 && keys["model"][0] == '*' ? atoi(keys["model"].c_str() + 1) : 0;
		if (n > 0 && n < (int)origins.size() && keys["rendermode"] != "10")
		{
			shown[n] = true;
			sscanf(keys["origin"].c_str(), "%f %f %f", &origins[n].x, &origins[n].y, &origins[n].z);
		}
		at = end;
	}
	for (int m = 0; m < (int)origins.size(); m++)
	{
		const int first = model[m * 12 + 10], last = first + model[m * 12 + 11];
		for (int i = max(first, 0); shown[m] && i < min(last, faces); i++)
		{
			const Face &f = face[i];
			if (f.texture < 0 || f.texture >= textures || f.edges < 3 || f.edge < 0 || f.edge + f.edges > turns)
				continue;
			const Texture &t = texture[f.texture];
			if (t.flags & (2 | 4 | 0x10 | 0x40 | 0x80 | 0x100 | 0x200) || t.data < 0 || (t.data + 1) * 8 > pictures) // sky, glass, triggers and what is never drawn
				continue;
			const int *look = picture + t.data * 8;
			if (look[3] < 0 || look[3] >= titles || look[4] <= 0 || look[5] <= 0)
				continue;
			std::vector<Corner> corners(f.edges);
			bool good = true;
			const int w = f.size[0] + 1, h = f.size[1] + 1;
			int px = 0, py = 0;
			const bool lit = luxel && f.light >= 0 && w > 0 && h > 0 && w <= 256 && h <= 256 && f.light / 4 + w * h <= luxels;
			if (lit)
			{
				shelf.Place(w, h, &px, &py);
				for (int k = 0; k < w * h; k++)
				{
					V3 c = Light(luxel[f.light / 4 + k]);
					memcpy(&level.light[((py + k / w) * level.wide + px + k % w) * 4], &c, 12);
				}
			}
			for (int k = 0; k < f.edges && good; k++)
			{
				const int e = turn[f.edge + k], n = abs(e) * 2 + (e < 0);
				good = n < edges && edge[n] < points;
				if (!good) break;
				const V3 p = point[edge[n]];
				auto on = [&](const float *a) { return a[0] * p.x + a[1] * p.y + a[2] * p.z + a[3]; };
				corners[k] = { p + origins[m], {}, on(t.to[0]) / look[4], on(t.to[1]) / look[5], lit ? px + on(t.light[0]) - f.low[0] + 0.5f : -1, lit ? py + on(t.light[1]) - f.low[1] + 0.5f : -1 };
			}
			if (!good)
				continue;
			const int name = material(bsp.Text(lumps[43].at + (long long)title[look[3]]));
			auto add = [&](const Corner &a, const Corner &b, const Corner &c)
			{
				Surface s = { { a, b, c }, name, false };
				level.surfaces.push_back(s);
			};
			if (f.bent < 0)
			{
				V3 n = { 0, 0, 1 };
				if (plane && f.plane * 5 + 4 < planes) { const float *q = plane + f.plane * 5; n = V3{ q[0], q[1], q[2] } * (f.side ? -1.0f : 1.0f); }
				for (Corner &c : corners) c.n = n;
				for (int k = 2; k < f.edges; k++) add(corners[0], corners[k - 1], corners[k]);
				continue;
			}
			if (!bend || !bump || f.bent >= bends || f.edges != 4 || bend[f.bent].power < 2 || bend[f.bent].power > 4)
				continue;
			const Bent &b = bend[f.bent];
			const int n = (1 << b.power) + 1;
			if (b.first < 0 || (b.first + n * n) * 5 > bumps)
				continue;
			int nearest = 0;
			for (int k = 1; k < 4; k++)
			{
				V3 now = corners[k].p - b.start, best = corners[nearest].p - b.start;
				if (Dot(now, now) < Dot(best, best)) nearest = k;
			}
			Corner c[4];
			for (int k = 0; k < 4; k++) c[k] = corners[(k + nearest) & 3];
			std::vector<Corner> grid(n * n);
			for (int y = 0; y < n; y++)
				for (int x = 0; x < n; x++)
				{
					const float fy = (float)y / (n - 1), fx = (float)x / (n - 1), *q = bump + (b.first + y * n + x) * 5;
					auto mix = [&](float Corner::*m) { return (c[0].*m * (1 - fy) + c[1].*m * fy) * (1 - fx) + (c[3].*m * (1 - fy) + c[2].*m * fy) * fx; };
					V3 left = c[0].p * (1 - fy) + c[1].p * fy, right = c[3].p * (1 - fy) + c[2].p * fy;
					grid[y * n + x] = { left * (1 - fx) + right * fx + V3{ q[0], q[1], q[2] } * q[3], {}, mix(&Corner::u), mix(&Corner::v), lit ? px + 0.5f + fx * (w - 1) : -1, lit ? py + 0.5f + fy * (h - 1) : -1 };
				}
			auto at = [&](int x, int y) { return grid[min(max(y, 0), n - 1) * n + min(max(x, 0), n - 1)].p; };
			const V3 out = plane && f.plane * 5 + 4 < planes ? V3{ plane[f.plane * 5], plane[f.plane * 5 + 1], plane[f.plane * 5 + 2] } * (f.side ? -1.0f : 1.0f) : V3{ 0, 0, 1 };
			for (int y = 0; y < n; y++)
				for (int x = 0; x < n; x++)
				{
					V3 up = Unit(Cross(at(x + 1, y) - at(x - 1, y), at(x, y + 1) - at(x, y - 1)));
					grid[y * n + x].n = Dot(up, out) < 0 ? up * -1 : up;
				}
			for (int y = 0; y + 1 < n; y++)
				for (int x = 0; x + 1 < n; x++)
				{
					const Corner &p = grid[y * n + x], &q = grid[y * n + x + 1], &r = grid[(y + 1) * n + x], &s = grid[(y + 1) * n + x + 1];
					if ((x + y) & 1) { add(p, r, q); add(q, r, s); }
					else { add(p, r, s); add(p, s, q); }
				}
		}
	}
	level.high = (int)level.light.size() / level.wide / 4;
	level.parts.push_back({ 0, (int)level.surfaces.size(), 0 });

	// models that stand in the map
	const int leafSize = lumps[10].version == 0 ? 56 : 32, leaves = lumps[10].size / leafSize, sizes = lumps[bright ? 51 : 52].size / 4, cubes = lumps[bright ? 55 : 56].size / 28;
	const char *leaf = lumps[10].packed ? NULL : bsp.At<char>(lumps[10].at, (long long)leaves * leafSize);
	const unsigned short *which = bsp.At<unsigned short>(lumps[bright ? 51 : 52].at, sizes * 2);
	const Rgbe *cube = bsp.At<Rgbe>(lumps[bright ? 55 : 56].at, cubes * 7);
	auto six = [&](V3 p)
	{
		int n = 0;
		for (int k = 0; node && plane && n >= 0 && k < 1000 && (n + 1) * 8 <= nodes; k++)
		{
			const int q = node[n * 8];
			if (q < 0 || (q + 1) * 5 > planes) break;
			n = node[n * 8 + (Dot({ plane[q * 5], plane[q * 5 + 1], plane[q * 5 + 2] }, p) >= plane[q * 5 + 3] ? 1 : 2)];
		}
		const int l = -1 - n;
		const Rgbe *from = NULL;
		if (n < 0 && l < leaves)
		{
			if (lumps[10].version == 0 && leaf) from = (const Rgbe *)(leaf + l * leafSize + 30);
			else if (which && cube && l < sizes && which[l * 2] && which[l * 2 + 1] < cubes) from = cube + which[l * 2 + 1] * 7;
		}
		for (int k = 0; k < 6; k++)
		{
			V3 c = from ? Light(from[k]) : V3{ 0, 0, 0 };
			level.sixes.insert(level.sixes.end(), { c.x, c.y, c.z, 0 });
		}
		return (int)level.sixes.size() / 24 - 1;
	};
	// The files that are packed in the map, and where: at its end a .zip lists them
	std::map<std::string, long long> packed;
	const long long zip = lumps[40].at, zipSize = lumps[40].size;
	const BYTE *end = zipSize >= 22 ? bsp.At<BYTE>(zip + zipSize - 22, 22) : NULL;
	if (end && !memcmp(end, "PK\5\6", 4))
	{
		long long at = zip + *(const unsigned *)(end + 16);
		for (int i = 0; i < *(const unsigned short *)(end + 10); i++)
		{
			const BYTE *f = bsp.At<BYTE>(at, 46);
			if (!f || memcmp(f, "PK\1\2", 4)) break;
			const int name = *(const unsigned short *)(f + 28), more = *(const unsigned short *)(f + 30), note = *(const unsigned short *)(f + 32);
			const long long there = zip + *(const unsigned *)(f + 42);
			const BYTE *head = bsp.At<BYTE>(there, 30);
			const char *text = bsp.At<char>(at + 46, name);
			if (head && text && !*(const unsigned short *)(f + 10)) // only those that are not compressed
				packed[std::string(text, name)] = there + 30 + *(const unsigned short *)(head + 26) + *(const unsigned short *)(head + 28);
			at += 46 + name + more + note;
		}
	}
	const int *games = lumps[35].packed ? NULL : bsp.At<int>(lumps[35].at, 1);
	for (int g = 0; games && g < *games; g++)
	{
		const int *lump = bsp.At<int>(lumps[35].at + 4 + g * 16LL, 4);
		if (!lump || lump[0] != 'sprp' || lump[1] & 0xFFFF & 1)
			continue;
		long long at = lump[2];
		const int *number = bsp.At<int>(at);
		const char *names = number ? bsp.At<char>(at + 4, *number * 128LL) : NULL;
		if (!names) break;
		at += 4 + *number * 128LL;
		const int *near_ = bsp.At<int>(at);
		if (!near_) break;
		at += 4 + *near_ * 2LL;
		const int *props = bsp.At<int>(at);
		if (!props || *props <= 0) break;
		at += 4;
		const long long size = (lump[2] + (long long)lump[3] - at) / *props;
		std::map<int, Mesh> meshes;
		std::map<std::pair<int, int>, int> parts; // of each model in each of its looks
		for (int i = 0; i < *props && size >= 56; i++)
		{
			const float *p = bsp.At<float>(at + i * size, 14);
			if (!p) break;
			const int kind = *(const unsigned short *)(p + 6), skin = ((const int *)p)[8];
			if (kind >= *number) continue;
			if (!meshes.count(kind))
				ReadModel(std::string(names + kind * 128, strnlen(names + kind * 128, 128)), meshes[kind]);
			const Mesh &mesh = meshes[kind];
			float m[3][4];
			const V3 stand = { p[0], p[1], p[2] };
			Matrix({ p[3], p[4], p[5] }, stand, m);
			if (mesh.surfaces.empty()) continue;
			auto known = parts.find(std::make_pair(kind, skin));
			if (known == parts.end())
			{
				Part part = { (int)level.surfaces.size(), 0, 0 };
				for (Surface s : mesh.surfaces)
				{
					const size_t other = (size_t)max(skin, 0) * mesh.across + s.material;
					const int look = other < mesh.skins.size() ? mesh.skins[other] : s.material;
					if (look < 0 || look >= (int)mesh.names.size()) continue;
					s.material = material(mesh.names[look]);
					s.six = true;
					level.surfaces.push_back(s);
				}
				part.number = (int)level.surfaces.size() - part.first;
				level.parts.push_back(part);
				known = parts.insert(std::make_pair(std::make_pair(kind, skin), (int)level.parts.size() - 1)).first;
			}
			Standing s = { { FLT_MAX, FLT_MAX, FLT_MAX }, { -FLT_MAX, -FLT_MAX, -FLT_MAX } };
			s.part = known->second;
			for (const Surface &f : mesh.surfaces)
				for (const Corner &c : f.c)
				{
					const V3 q = Rotate(m, c.p, 1);
					s.low = { min(s.low.x, q.x), min(s.low.y, q.y), min(s.low.z, q.z) };
					s.high = { max(s.high.x, q.x), max(s.high.y, q.y), max(s.high.z, q.z) };
				}
			for (int r = 0; r < 3; r++)
			{
				for (int c = 0; c < 3; c++) s.in[r][c] = m[c][r];
				s.in[r][3] = -(m[0][r] * stand.x + m[1][r] * stand.y + m[2][r] * stand.z);
			}
			s.six = six((s.low + s.high) * 0.5f);
			float baked[24];
			auto file = bright ? packed.find("sp_hdr_" + std::to_string(i) + ".vhv") : packed.end();
			if (file == packed.end()) file = packed.find("sp_" + std::to_string(i) + ".vhv");
			if (file != packed.end() && ReadLit(bsp, file->second, mesh, m, baked))
				memcpy(&level.sixes[s.six * 24], baked, sizeof(baked));
			level.standing.push_back(s);
		}
	}
	return level.surfaces.size() > 0;
}

namespace
{
struct Box
{
	V3 low, high;
	Box() : low({ FLT_MAX, FLT_MAX, FLT_MAX }), high({ -FLT_MAX, -FLT_MAX, -FLT_MAX }) {}
	void Add(V3 p) { low = { min(low.x, p.x), min(low.y, p.y), min(low.z, p.z) }; high = { max(high.x, p.x), max(high.y, p.y), max(high.z, p.z) }; }
	void Add(const Box &b) { Add(b.low); Add(b.high); }
	float Area() const { V3 d = high - low; return d.x < 0 ? 0 : d.x * d.y + d.y * d.z + d.z * d.x; }
};

struct Tree
{
	const std::vector<Surface> &surfaces;
	std::vector<float> &out;
	std::vector<int> &order;
	std::vector<Box> boxes;
	std::vector<V3> middles;
	int first, end; // items after the last triangle are standing models
	const std::vector<Standing> *standing;
	const std::vector<Part> *parts;

	void Item(int i)
	{
		if (i >= end)
		{
			const Standing &s = (*standing)[i - end];
			const float (*m)[4] = s.in;
			out.insert(out.end(), { (float)(*parts)[s.part].root, (float)s.six, m[2][3], -0.5f, m[0][0], m[0][1], m[0][2], m[0][3], m[1][0], m[1][1], m[1][2], m[1][3] });
			order.push_back(i);
			return;
		}
		const Corner *c = surfaces[i].c;
		const V3 a = c[1].p - c[0].p, b = c[2].p - c[0].p;
		out.insert(out.end(), { c[0].p.x, c[0].p.y, c[0].p.z, -1.0f - i, a.x, a.y, a.z, (float)surfaces[i].holes, b.x, b.y, b.z, 0 });
		order.push_back(i);
	}
	void Node(int *items, int number)
	{
		Box all, inner;
		for (int i = 0; i < number; i++) { all.Add(boxes[items[i] - first]); inner.Add(middles[items[i] - first]); }
		const size_t at = out.size();
		out.insert(out.end(), { all.low.x, all.low.y, all.low.z, 0, all.high.x, all.high.y, all.high.z, 0, 0, 0, 0, 0 });
		order.push_back(-1);
		int cut = 0;
		if (number > 2)
		{
			float best = number > 4 ? FLT_MAX : all.Area() * number; // what it costs not to cut
			int axis = -1, where = 0;
			const int BINS = 16;
			for (int k = 0; k < 3; k++)
			{
				const float low = (&inner.low.x)[k], wide = (&inner.high.x)[k] - low;
				if (wide < 1e-4f) continue;
				Box bins[BINS], right[BINS];
				int count[BINS] = {}, more[BINS] = {};
				for (int i = 0; i < number; i++)
				{
					const int b = min((int)(((&middles[items[i] - first].x)[k] - low) / wide * BINS), BINS - 1);
					bins[b].Add(boxes[items[i] - first]); count[b]++;
				}
				for (int b = BINS - 1; b > 0; b--)
				{
					right[b] = bins[b]; more[b] = count[b];
					if (b < BINS - 1) { right[b].Add(right[b + 1]); more[b] += more[b + 1]; }
				}
				Box left; int less = 0;
				for (int b = 1; b < BINS; b++)
				{
					left.Add(bins[b - 1]); less += count[b - 1];
					const float cost = left.Area() * less + right[b].Area() * more[b] + all.Area();
					if (less && more[b] && cost < best) { best = cost; axis = k; where = b; }
				}
			}
			if (axis >= 0)
			{
				const float low = (&inner.low.x)[axis], wide = (&inner.high.x)[axis] - low;
				cut = (int)(std::partition(items, items + number, [&](int i) { return min((int)(((&middles[i - first].x)[axis] - low) / wide * BINS), BINS - 1) < where; }) - items);
			}
			else if (number > 4)
				cut = number / 2;
		}
		if (cut > 0 && cut < number)
		{
			Node(items, cut);
			Node(items + cut, number - cut);
		}
		else
			for (int i = 0; i < number; i++) Item(items[i]);
		out[at + 3] = (float)(out.size() / ELEMENT);
	}
};

}

void Grow(const std::vector<Surface> &surfaces, int first, int number, std::vector<float> &out, std::vector<int> &order, const std::vector<Standing> *standing, const std::vector<Part> *parts)
{
	out.clear(); order.clear();
	Tree tree = { surfaces, out, order };
	tree.first = first; tree.end = first + number;
	tree.standing = standing; tree.parts = parts;
	std::vector<int> items;
	auto add = [&](const Box &b)
	{
		items.push_back(first + (int)items.size());
		tree.boxes.push_back(b);
		tree.middles.push_back((b.low + b.high) * 0.5f);
	};
	for (int i = 0; i < number; i++)
	{
		Box b;
		for (const Corner &c : surfaces[first + i].c) b.Add(c.p);
		add(b);
	}
	for (size_t i = 0; standing && i < standing->size(); i++)
	{
		Box b;
		b.Add((*standing)[i].low); b.Add((*standing)[i].high);
		add(b);
	}
	if (items.size()) tree.Node(items.data(), (int)items.size());
}

namespace
{
struct Packing
{
	const std::vector<float> &tree;
	std::vector<float> &out;
	int base;
	std::vector<Step> *steps;
	V3 low, step;

	void Grid(const float *from, const float *to)
	{
		for (int k = 0; k < 3; k++)
		{
			(&low.x)[k] = from[k];
			(&step.x)[k] = max(to[k] - from[k], 1e-3f) / 4090;
		}
	}
	// A box on the grid
	void Round(const float *from, const float *to, float *both) const
	{
		for (int k = 0; k < 3; k++)
		{
			const float zero = (&low.x)[k], each = (&step.x)[k];
			both[k] = max(floorf((from[k] - zero) / each - 0.02f), 0.0f) + 4096 * min(ceilf((to[k] - zero) / each + 0.02f), 4095.0f);
		}
	}
	// The room around an element
	float Area(int i) const
	{
		const float *e = &tree[i * ELEMENT];
		Box b;
		if (e[3] >= 0) { b.Add({ e[0], e[1], e[2] }); b.Add({ e[4], e[5], e[6] }); }
		else if (e[3] > -0.75f) return 0;
		else
			for (int k = 0; k < 3; k++) b.Add(k ? V3{ e[0] + e[k * 4], e[1] + e[k * 4 + 1], e[2] + e[k * 4 + 2] } : V3{ e[0], e[1], e[2] });
		return b.Area();
	}
	// around: the area of the box it is in, of those that are kept
	void Add(int i, float around, int up)
	{
		const float *e = &tree[i * ELEMENT];
		const Step now = { i, up, (int)out.size() / 4 };
		if (e[3] < 0 && steps) steps->push_back(now);
		if (e[3] < 0) { out.insert(out.end(), e, e + ELEMENT); return; }
		// A box that is almost as large as the one around it seldom saves anything
		const float area = Area(i);
		const bool keep = !(area > around * 0.9f);
		const size_t at = out.size();
		if (keep)
		{
			if (steps) { up = (int)steps->size(); steps->push_back(now); }
			out.resize(at + 4);
			Round(e, e + 4, &out[at]);
		}
		// The largest first, as a ray that hits it soon has less to look for behind
		int inside[8], number = 0;
		float large[8];
		for (int next = i + 1, end = (int)e[3]; next < end && number < 8; next = tree[next * ELEMENT + 3] < 0 ? next + 1 : (int)tree[next * ELEMENT + 3])
		{
			const float size = Area(next);
			int k = number++;
			for (; k > 0 && large[k - 1] < size; k--) { large[k] = large[k - 1]; inside[k] = inside[k - 1]; }
			large[k] = size; inside[k] = next;
		}
		for (int k = 0; k < number; k++) Add(inside[k], keep ? area : around, up);
		if (keep) out[at + 3] = (float)(base + out.size() / 4);
	}
};
}

void Pack(const std::vector<float> &tree, float after, int base, std::vector<float> &out, std::vector<Step> *steps)
{
	Packing p = { tree, out, base, steps };
	if (tree.size()) p.Grid(&tree[0], &tree[4]);
	out.insert(out.end(), { p.low.x, p.low.y, p.low.z, -0.25f, p.step.x, p.step.y, p.step.z, 0 });
	if (tree.size()) p.Add(0, FLT_MAX, -1);
	out.insert(out.end(), { after, 0, 0, -0.1f });
}

void Refill(const std::vector<Surface> &surfaces, const std::vector<int> &order, const std::vector<Step> &steps, std::vector<float> &out)
{
	const int number = (int)steps.size(), some = 4096;
	std::vector<Box> boxes(number);
	concurrency::parallel_for(0, number, some, [&](int first)
	{
		for (int i = first; i < min(first + some, number); i++)
		{
			const int surface = order[steps[i].from];
			if (surface < 0) continue;
			const Corner *c = surfaces[surface].c;
			const V3 a = c[1].p - c[0].p, b = c[2].p - c[0].p;
			float *e = &out[steps[i].texel * 4];
			memcpy(e, &c[0].p, 12); memcpy(e + 4, &a, 12); memcpy(e + 8, &b, 12);
			for (int k = 0; k < 3; k++) boxes[i].Add(c[k].p);
		}
	});
	for (int i = number - 1; i > 0; i--) boxes[steps[i].up].Add(boxes[i]); // what is in a box comes after it
	Packing p = { out, out, 0 };
	p.Grid(&boxes[0].low.x, &boxes[0].high.x);
	memcpy(&out[0], &p.low, 12); memcpy(&out[4], &p.step, 12);
	concurrency::parallel_for(0, number, some, [&](int first)
	{
		for (int i = first; i < min(first + some, number); i++)
			if (order[steps[i].from] < 0) p.Round(&boxes[i].low.x, &boxes[i].high.x, &out[steps[i].texel * 4]);
	});
}
