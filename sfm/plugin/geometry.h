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

// A tree of boxes in the order it is walked, ELEMENT numbers for each. A box: its low corner and where to go on when it is missed, its high corner.
// A triangle: a corner and -1 - its number, the two sides from there, with its holes after the first. A standing model: where its own tree begins, its lights, the last number of the matrix
// that turns rays to it, -0.5, and the first two rows
const int ELEMENT = 12;
void Grow(const std::vector<Surface> &surfaces, int first, int number, std::vector<float> &out, std::vector<int> &order, const std::vector<Standing> *standing = NULL, const std::vector<Part> *parts = NULL);

// What rays walk, in texels. It begins with where a grid of 4096 steps over all of it is, -0.25, and how large the steps are. A box is a single texel:
// low + 4096 * high on the grid for each axis, and where to go on when it is missed. All else is three texels, as above.
// It ends with where to go on, and -0.1. RETURN leads back from a standing model, DONE is the end of everything
const float RETURN = 2e7f, DONE = 3e7f;
struct Step { int from, up, texel; }; // from: which element of the tree it was, up: the step of the box around it, texel: where it is in out
void Pack(const std::vector<float> &tree, float after, int base, std::vector<float> &out, std::vector<Step> *steps = NULL); // base: the texel that out begins at. It is added to what is there
void Refill(const std::vector<Surface> &surfaces, const std::vector<int> &order, const std::vector<Step> &steps, std::vector<float> &out); // the same tree after its triangles have moved
