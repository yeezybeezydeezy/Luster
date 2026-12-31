#pragma once
#include <string>
#include <vector>

// What rays can hit. The map comes from its file, all else from what SFM draws
struct V3 { float x, y, z; };
struct Corner { V3 p, n; float u, v, s, t; }; // s, t: on the light of the map, or s alone: which set of six lights
struct Surface { Corner c[3]; int material; bool six; int holes; }; // holes: 1 + the tile that says where it can be seen through, or 0

// A model that stands somewhere. Rays are turned to it, as many have the same triangles
struct Standing { V3 low, high; float in[3][4]; int part, six; };
struct Part { int first, number, root; };

struct World
{
	std::vector<Surface> surfaces;       // of the map itself, then those of each part
	std::vector<Part> parts;             // the first is the map
	std::vector<Standing> standing;
	std::vector<std::string> materials;
	std::string sky;                     // the material of its six sides, without the ends of their names
	std::vector<float> light;            // red, green, blue, nothing
	int wide, high;
	std::vector<float> sixes;            // six colours of four numbers each: from +x, -x, +y, -y, +z, -z
};
bool ReadWorld(const char *path, World &level);
std::string ReadShader(const std::string &material); // the first word of its file, or of the one that a patch is for, without the LUX_ of the LUX addon
bool ReadAverage(const std::string &texture, float *colour); // of a .vtf, linear

// A tree of boxes in the order it is walked, three texels for each. A box: its low corner and where to go on when it is missed, its high corner.
// A triangle: a corner and -1 - its number, the two sides from there, with its holes after the first. A standing model: where its own tree begins, its lights, the last number of the matrix
// that turns rays to it, -0.5, and the first two rows. RETURN leads back from there
const float RETURN = 5e6f;
const int ELEMENT = 12;
void Grow(const std::vector<Surface> &surfaces, int first, int number, int base, float after, std::vector<float> &out, std::vector<int> &order, const std::vector<Standing> *standing = NULL, const std::vector<Part> *parts = NULL);
void Refit(const std::vector<Surface> &surfaces, int base, const std::vector<int> &order, std::vector<float> &out);
