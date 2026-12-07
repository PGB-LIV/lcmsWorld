#pragma once
// Per-frame tile selection (level of detail) and cache eviction, ported from the web
// version (viewer/src/tiles/Selector.ts and Cache.ts). Plain structs and free functions:
// no OpenGL, no Tile, no globals, so the unit test (tests/tile_select_test.cpp) can build it alone.
//
// Size measure: the on-screen size, in pixels, of one grid cell of a tile, along its coarser
// axis, where it is largest inside the view. The blockiest tiles are decided first. A loaded
// tile whose cells are too large is replaced by its visible children; a child that is not
// loaded yet is requested, and its area is drawn from its loaded parent, clipped to the child.

#include <array>
#include <functional>
#include <unordered_set>
#include <vector>

// One tile as the selector sees it. Index = position in Landscape::tileList.
struct SelTile {
	double mzMin, mzMax, rtMin, rtMax;   // data ranges (Tile::mzRange, Tile::lcRange)
	int gridW, gridH;                    // cells along m/z and time; <= 0 is treated as 1
	std::vector<int> children;           // indices of child tiles
	// data points the tile holds (Tile::numDataPoints, from the file's index): its cost
	// against the budgets, as memory grows with points, not with tiles; < 1 counts as 1
	int points = 1;
};

// model x = (mz - mzCentre) * kx, model z = (rt - rtCentre) * kz, model y = height
struct SelTransform { double mzCentre, rtCentre, kx, kz; };

// A model-space rectangle on the ground (x: m/z axis, z: time axis); on = false: no clipping.
struct SelClip { bool on; double x0, x1, z0, z1; };
struct SelDraw { int idx; SelClip clip; };
struct SelWanted { int idx; double priority; };
// Budgets are in data points (SelTile::points). maxPoints: the cache limit (points in tiles
// holding data); maxSelected: the most points one view may use, so the rest of the cache
// keeps tiles from earlier views (<= 0: no separate limit)
struct SelBudget { double maxPoints; double maxSelected = 0; };

// Tunable values, filled from Settings.h by the caller (this module does not include it).
struct SelSettings {
	double cellPxAtDetail1;       // refine when a cell is larger than this / detail (px)
	double refineHysteresis;      // threshold factor for tiles refined last frame
	double selectBudgetFraction;  // the selector asks for at most this fraction of the budget
	double evictDownToFraction;   // eviction frees tiles until this fraction of the budget is left
	int keepFrames;               // a tile used within this many frames is never evicted
	double focusFromBottom;       // load-order focus: this fraction of the view up from the bottom
	// render distance: a tile whose nearest point is more than this many camera distances
	// from the eye may be blockier, by (distance / detailDistance)^2; <= 0 turns this off
	double detailDistance = 0;
};

// Where the camera is, for the render distance. World space is model space scaled per axis
// (Render::prepareView); the camera distance (eye to the point it looks at) is in world space.
struct SelEye {
	double pos[3] = { 0, 0, 0 };          // the eye, in model space
	double worldScale[3] = { 1, 1, 1 };   // world length of one model unit along x, y, z
	double camDist = 0;                   // eye to target, world space; <= 0 turns the rule off
};

struct SelInput {
	const std::vector<SelTile>* tiles;
	const std::vector<int>* roots;
	SelTransform t;
	const double* vp;   // 16 doubles, column-major model-to-clip matrix
	double viewW, viewH, detail, maxHeight;   // maxHeight: model-space y ceiling of tile boxes
	std::function<bool(int)> isResident;      // tile can be drawn now
	const std::unordered_set<int>* prevRefined;   // last frame's SelOutput::refined
	SelBudget budget;
	SelSettings settings;
	SelEye eye;
};

struct SelOutput {
	std::vector<SelDraw> draw;        // tiles to draw, each whole or clipped
	std::vector<SelWanted> want;      // tiles to load, with a priority (higher first)
	std::unordered_set<int> refined;  // tiles replaced by their children (pass back next frame)
	std::vector<int> used;            // every loaded tile this frame's picture depends on
};

SelOutput selectTiles(const SelInput& in);

// Helpers, exposed for the unit test.
typedef std::array<double, 4> SelPlane;
struct SelBox { double x0, x1, y0, y1, z0, z1; };
std::array<SelPlane, 6> frustumPlanes(const double* vp);
bool boxOutsideFrustum(const std::array<SelPlane, 6>& planes, const SelBox& b);
SelBox tileBox(const SelTile& tile, const SelTransform& t, double maxHeight);
double visibleCellPx(const SelTile& tile, const SelTransform& t, const double* vp,
                     double viewW, double viewH, double maxHeight);
double focusWeight(const SelTile& tile, const SelTransform& t, const double* vp,
                   double viewW, double viewH, double focusFromBottom);
double farFactor(const SelTile& tile, const SelTransform& t, double maxHeight,
                 const SelEye& eye, double detailDistance);

// One loaded (or loading) tile, for eviction.
struct CacheEntry { int idx; int lastUsedFrame; bool isRoot; bool workerOwned; };

// The cost of one tile against the budgets: its points, at least 1.
double tileCost(const SelTile& tile);

// Returns tile indices to unload, deepest descendants before their ancestors.
// Nothing unless the tracked tiles hold more than maxPoints; then least recently used first,
// never a root, a worker-owned tile or a tile used within keepFrames, until at most
// evictDownToFraction * maxPoints are left. A tile goes together with its tracked descendants.
std::vector<int> chooseEvictions(const std::vector<CacheEntry>& tracked,
                                 const std::vector<SelTile>& tiles,
                                 int frame, double maxPoints, const SelSettings& settings);
