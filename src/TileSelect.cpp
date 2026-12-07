// Tile selection and eviction, ported function by function from the web version
// (viewer/src/tiles/Selector.ts and Cache.ts). See TileSelect.h.
#include "TileSelect.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>
#include <unordered_map>

// Clip-space polygons are kept as 4 numbers per point (x, y, z, w). A box slice has 4 points
// and each of the 5 clip planes adds at most one, so 16 points are plenty.
static const int MAX_POINTS = 16;
static const int NEAR_PLANE = 1;
static const int ALL_PLANES = 31; // near, left, right, bottom, top
// load-order weight of a tile whose ground is all behind the camera (from Selector.ts)
static const double MIN_FOCUS_WEIGHT = 0.1;

static int gridOrOne(int g) { return g > 0 ? g : 1; }

// from Selector.ts frustumPlanes
// Six frustum planes (dot(plane, point) >= 0 inside) from a column-major matrix.
std::array<SelPlane, 6> frustumPlanes(const double* m)
{
	auto row = [&](int r) { return SelPlane{ m[r], m[4 + r], m[8 + r], m[12 + r] }; };
	SelPlane r0 = row(0), r1 = row(1), r2 = row(2), r3 = row(3);
	auto add = [](const SelPlane& a, const SelPlane& b, double s) {
		return SelPlane{ a[0] + s * b[0], a[1] + s * b[1], a[2] + s * b[2], a[3] + s * b[3] };
	};
	return { add(r3, r0, 1), add(r3, r0, -1), add(r3, r1, 1), add(r3, r1, -1), add(r3, r2, 1), add(r3, r2, -1) };
}

// from Selector.ts boxOutsideFrustum
bool boxOutsideFrustum(const std::array<SelPlane, 6>& planes, const SelBox& b)
{
	for (const SelPlane& p : planes)
	{
		double px = p[0] >= 0 ? b.x1 : b.x0;
		double py = p[1] >= 0 ? b.y1 : b.y0;
		double pz = p[2] >= 0 ? b.z1 : b.z0;
		if (p[0] * px + p[1] * py + p[2] * pz + p[3] < 0)
			return true;
	}
	return false;
}

// from Selector.ts tileBox
SelBox tileBox(const SelTile& tile, const SelTransform& t, double maxHeight)
{
	return { (tile.mzMin - t.mzCentre) * t.kx, (tile.mzMax - t.mzCentre) * t.kx, 0, maxHeight,
	         (tile.rtMin - t.rtCentre) * t.kz, (tile.rtMax - t.rtCentre) * t.kz };
}

// from Selector.ts planeDistance
// Signed distance inside clip plane `bit` of the point at a[o]: w + z, w + x, w - x, w + y, w - y.
static double planeDistance(const double* a, int o, int bit)
{
	switch (bit)
	{
	case 1: return a[o + 3] + a[o + 2];
	case 2: return a[o + 3] + a[o];
	case 4: return a[o + 3] - a[o];
	case 8: return a[o + 3] + a[o + 1];
	default: return a[o + 3] - a[o + 1];
	}
}

// from Selector.ts clipPolygon
// Clips a convex polygon of 4 points (src) to the planes in `mask`; writes the points to `out`
// (room for MAX_POINTS) and returns their number.
static int clipPolygon(const double* src, int mask, double* out)
{
	int any = 0;    // planes some point is outside of
	int all = mask; // planes every point is outside of
	for (int o = 0; o < 16; o += 4)
	{
		double x = src[o], y = src[o + 1], w = src[o + 3];
		int code = mask & ((w + src[o + 2] < 0 ? 1 : 0) | (w + x < 0 ? 2 : 0) | (w - x < 0 ? 4 : 0) |
		                   (w + y < 0 ? 8 : 0) | (w - y < 0 ? 16 : 0));
		any |= code;
		all &= code;
	}
	if (all != 0)
		return 0;

	double bufA[4 * MAX_POINTS], bufB[4 * MAX_POINTS];
	double* cur = bufA;
	double* next = bufB;
	std::copy(src, src + 16, cur);
	int n = 4;
	for (int bit = 1; bit <= any && n > 0; bit <<= 1)
	{
		if ((any & bit) == 0)
			continue;
		int m = 0;
		int a = 4 * (n - 1);
		double da = planeDistance(cur, a, bit);
		for (int i = 0; i < n; i++)
		{
			int b = 4 * i;
			double db = planeDistance(cur, b, bit);
			if ((da >= 0) != (db >= 0))
			{
				double f = da / (da - db);
				for (int k = 0; k < 4; k++)
					next[4 * m + k] = cur[a + k] + (cur[b + k] - cur[a + k]) * f;
				m++;
			}
			if (db >= 0)
			{
				for (int k = 0; k < 4; k++)
					next[4 * m + k] = cur[b + k];
				m++;
			}
			a = b;
			da = db;
		}
		std::swap(cur, next);
		n = m;
	}
	std::copy(cur, cur + 4 * n, out);
	return n;
}

// from Selector.ts boxSlice
// Corners of the horizontal slice at height y of a box, in order round the rectangle, in clip space.
static void boxSlice(double* out, double x0, double x1, double y, double z0, double z1, const double* vp)
{
	for (int k = 0; k < 4; k++)
	{
		double base = vp[4 + k] * y + vp[12 + k];
		double xa = vp[k] * x0;
		double xb = vp[k] * x1;
		double za = vp[8 + k] * z0 + base;
		double zb = vp[8 + k] * z1 + base;
		out[k] = xa + za;
		out[4 + k] = xb + za;
		out[8 + k] = xb + zb;
		out[12 + k] = xa + zb;
	}
}

// from Selector.ts visibleCellPx
// On-screen size (px) of one grid cell of a tile, along its coarser axis, at the place inside
// the view where it is largest; 0 when nothing of the tile's box is in view. The largest, not
// the average: a tile running away from the camera looks blocky at its near end.
double visibleCellPx(const SelTile& tile, const SelTransform& t, const double* vp,
                     double viewW, double viewH, double maxHeight)
{
	double x0 = (tile.mzMin - t.mzCentre) * t.kx;
	double x1 = (tile.mzMax - t.mzCentre) * t.kx;
	double z0 = (tile.rtMin - t.rtCentre) * t.kz;
	double z1 = (tile.rtMax - t.rtCentre) * t.kz;
	double cellX = (x1 - x0) / gridOrOne(tile.gridW);
	double cellZ = (z1 - z0) / gridOrOne(tile.gridH);
	double hw = viewW / 2;
	double hh = viewH / 2;
	double best2 = 0; // squared

	// the largest cell (squared px) at the n points in `pts`: at a point, the on-screen length
	// of a short step along a model axis is |d/dw of the projection| times the step
	auto take = [&](const double* pts, int n) {
		for (int o = 0; o < 4 * n; o += 4)
		{
			double w = pts[o + 3];
			if (w <= 0)
				continue;
			double cx = pts[o], cy = pts[o + 1];
			double w2 = w * w;
			double ax = ((vp[0] * w - cx * vp[3]) * hw * cellX) / w2;
			double ay = ((vp[1] * w - cy * vp[3]) * hh * cellX) / w2;
			double bx = ((vp[8] * w - cx * vp[11]) * hw * cellZ) / w2;
			double by = ((vp[9] * w - cy * vp[11]) * hh * cellZ) / w2;
			best2 = std::max({ best2, ax * ax + ay * ay, bx * bx + by * by });
		}
	};

	double floorPts[16], topPts[16], sidePts[16], clipped[4 * MAX_POINTS];
	boxSlice(floorPts, x0, x1, 0, z0, z1, vp);
	int n = clipPolygon(floorPts, ALL_PLANES, clipped);
	if (n > 0)
		take(clipped, n);
	else
	{
		// the ground of the tile is out of view but its peaks may show: the rest of its box
		boxSlice(topPts, x0, x1, maxHeight, z0, z1, vp);
		take(clipped, clipPolygon(topPts, ALL_PLANES, clipped));
		for (int i = 0; i < 4; i++)
		{
			int j = (i + 1) % 4;
			for (int k = 0; k < 4; k++)
			{
				sidePts[k] = floorPts[4 * i + k];
				sidePts[4 + k] = floorPts[4 * j + k];
				sidePts[8 + k] = topPts[4 * j + k];
				sidePts[12 + k] = topPts[4 * i + k];
			}
			take(clipped, clipPolygon(sidePts, ALL_PLANES, clipped));
		}
	}
	return std::sqrt(best2);
}

// from Selector.ts focusWeight
// Load-order weight of a tile: 1 when its on-screen ground footprint covers the viewing focus,
// falling with distance from it. Only the order tiles are loaded in uses it.
double focusWeight(const SelTile& tile, const SelTransform& t, const double* vp,
                   double viewW, double viewH, double focusFromBottom)
{
	// the part in front of the camera (all of it, for most tiles)
	double floorPts[16], clipped[4 * MAX_POINTS];
	boxSlice(floorPts, (tile.mzMin - t.mzCentre) * t.kx, (tile.mzMax - t.mzCentre) * t.kx, 0,
	         (tile.rtMin - t.rtCentre) * t.kz, (tile.rtMax - t.rtCentre) * t.kz, vp);
	int n = clipPolygon(floorPts, NEAR_PLANE, clipped);
	if (n == 0)
		return MIN_FOCUS_WEIGHT; // all behind: only the tops of its peaks can show

	// pixels relative to the view centre, y up
	const double inf = std::numeric_limits<double>::infinity();
	double x0 = inf, x1 = -inf, y0 = inf, y1 = -inf;
	for (int o = 0; o < 4 * n; o += 4)
	{
		double px = ((clipped[o] / clipped[o + 3]) * viewW) / 2;
		double py = ((clipped[o + 1] / clipped[o + 3]) * viewH) / 2;
		x0 = std::min(x0, px);
		x1 = std::max(x1, px);
		y0 = std::min(y0, py);
		y1 = std::max(y1, py);
	}
	double fx = 0;
	double fy = (focusFromBottom - 0.5) * viewH;
	double dx = std::max({ x0 - fx, 0.0, fx - x1 });
	double dy = std::max({ y0 - fy, 0.0, fy - y1 });
	double dn = std::hypot(dx, dy) / (0.5 * std::max(1.0, std::min(viewW, viewH)));
	return 1 / (1 + 2 * dn * dn);
}

// from Selector.ts nearest and farFactor (render distance)
// How much blockier a tile may be: 1 within detailDistance camera distances of the eye,
// beyond that (distance / detailDistance)^2, where distance is from the eye to the tile's
// nearest point (its box from the ground to maxHeight), in camera distances.
double farFactor(const SelTile& tile, const SelTransform& t, double maxHeight,
                 const SelEye& eye, double detailDistance)
{
	if (!(detailDistance > 0) || !(eye.camDist > 0))
		return 1;
	double x0 = (tile.mzMin - t.mzCentre) * t.kx, x1 = (tile.mzMax - t.mzCentre) * t.kx;
	double z0 = (tile.rtMin - t.rtCentre) * t.kz, z1 = (tile.rtMax - t.rtCentre) * t.kz;
	const double* e = eye.pos;
	double dx = std::max({ x0 - e[0], 0.0, e[0] - x1 }) * eye.worldScale[0];
	double dy = std::max({ -e[1], 0.0, e[1] - maxHeight }) * eye.worldScale[1];
	double dz = std::max({ z0 - e[2], 0.0, e[2] - z1 }) * eye.worldScale[2];
	double d = std::sqrt(dx * dx + dy * dy + dz * dz) / eye.camDist / detailDistance;
	return d > 1 ? d * d : 1;
}

// from Selector.ts Node and Heap: a max-heap on px
struct SelNode {
	int idx;
	int fallback; // nearest loaded ancestor, or -1
	double px;    // on-screen cell size (see visibleCellPx)
};
struct SelNodeLess {
	bool operator()(const SelNode& a, const SelNode& b) const { return a.px < b.px; }
};

// from Selector.ts select (without the render-distance limits, unknown tiles and SizeCache;
// a tile costs its points against the budget, where the web counts grid tiles and exact-tile
// bytes separately)
SelOutput selectTiles(const SelInput& in)
{
	const std::vector<SelTile>& tiles = *in.tiles;
	const SelSettings& s = in.settings;
	const std::array<SelPlane, 6> planes = frustumPlanes(in.vp);
	SelOutput out;
	double maxCost = in.budget.maxPoints * s.selectBudgetFraction;
	if (in.budget.maxSelected > 0)
		maxCost = std::min(maxCost, in.budget.maxSelected);
	double cost = 0;
	std::priority_queue<SelNode, std::vector<SelNode>, SelNodeLess> heap;

	auto visible = [&](int idx) {
		return !boxOutsideFrustum(planes, tileBox(tiles[idx], in.t, in.maxHeight));
	};
	// the blockiest tile is decided first, so if the budget runs out it is the
	// least blocky tiles that stay coarse
	auto add = [&](int idx, int fallback) {
		cost += tileCost(tiles[idx]);
		heap.push({ idx, fallback, visibleCellPx(tiles[idx], in.t, in.vp, in.viewW, in.viewH, in.maxHeight) });
	};

	for (int r : *in.roots)
		if (visible(r))
			add(r, -1);

	while (!heap.empty())
	{
		SelNode n = heap.top();
		heap.pop();
		int idx = n.idx;
		if (!in.isResident(idx))
		{
			// not loaded: ask for it, and show its area from the nearest loaded ancestor
			// load order: blockiest first, weighted towards the viewing focus
			double fw = focusWeight(tiles[idx], in.t, in.vp, in.viewW, in.viewH, s.focusFromBottom);
			out.want.push_back({ idx, n.px * fw });
			if (n.fallback >= 0)
			{
				const SelTile& fb = tiles[n.fallback];
				const SelTile& me = tiles[idx];
				// pad by half a cell of the ancestor, so no gap shows at the clip edge
				double padX = ((fb.mzMax - fb.mzMin) / gridOrOne(fb.gridW)) * 0.5;
				double padZ = ((fb.rtMax - fb.rtMin) / gridOrOne(fb.gridH)) * 0.5;
				SelClip clip = { true,
					(me.mzMin - padX - in.t.mzCentre) * in.t.kx,
					(me.mzMax + padX - in.t.mzCentre) * in.t.kx,
					(me.rtMin - padZ - in.t.rtCentre) * in.t.kz,
					(me.rtMax + padZ - in.t.rtCentre) * in.t.kz };
				out.draw.push_back({ n.fallback, clip });
			}
			continue;
		}
		out.used.push_back(idx);
		const std::vector<int>& children = tiles[idx].children;
		if (!children.empty())
		{
			double threshold = (s.cellPxAtDetail1 / in.detail)
				* farFactor(tiles[idx], in.t, in.maxHeight, in.eye, s.detailDistance);
			if (in.prevRefined->count(idx))
				threshold *= s.refineHysteresis;
			if (n.px > threshold)
			{
				std::vector<int> kids;
				double kidsCost = 0;
				for (int c : children)
					if (visible(c)) // off-screen tiles are never requested
					{
						kids.push_back(c);
						kidsCost += tileCost(tiles[c]);
					}
				if (cost + kidsCost <= maxCost)
				{
					out.refined.insert(idx);
					for (int c : kids)
						add(c, idx);
					continue;
				}
			}
		}
		out.draw.push_back({ idx, { false, 0, 0, 0, 0 } });
	}
	return out;
}

// Adds the tracked descendants of idx, then idx itself, to `group` (children before parents).
// Only tracked tiles are followed: a tile is loaded only while its parent is loaded, and is
// unloaded with it, so an untracked tile has no tracked descendants.
static void collectTracked(int idx, const std::vector<SelTile>& tiles,
                           const std::vector<int>& pos,
                           const std::vector<char>& removed, std::vector<int>& group)
{
	for (int c : tiles[idx].children)
		if (pos[c] >= 0 && !removed[c])
			collectTracked(c, tiles, pos, removed, group);
	group.push_back(idx);
}

double tileCost(const SelTile& tile)
{
	return std::max(1, tile.points);
}

// from Cache.ts evict, with one tile kind and decision 3 of PLAN_TILE_MEMORY:
// a tile is unloaded together with all its tracked descendants, deepest first.
std::vector<int> chooseEvictions(const std::vector<CacheEntry>& tracked,
                                 const std::vector<SelTile>& tiles,
                                 int frame, double maxPoints, const SelSettings& settings)
{
	std::vector<int> result;
	double left = 0;   // points held by tracked tiles not (yet) chosen for eviction
	for (const CacheEntry& e : tracked)
		left += tileCost(tiles[e.idx]);
	if (left <= maxPoints)
		return result;

	// per tile index: position in tracked (-1 = not tracked); plain arrays, as this runs every
	// frame while over budget and hash tables of thousands of entries cost milliseconds
	std::vector<int> pos(tiles.size(), -1);
	for (int i = 0; i < (int)tracked.size(); i++)
		pos[tracked[i].idx] = i;

	auto old = [&](const CacheEntry& e) { return e.lastUsedFrame < frame - settings.keepFrames; };

	std::vector<CacheEntry> candidates;
	for (const CacheEntry& e : tracked)
		if (!e.isRoot && !e.workerOwned && old(e))
			candidates.push_back(e);
	std::stable_sort(candidates.begin(), candidates.end(),
		[](const CacheEntry& a, const CacheEntry& b) { return a.lastUsedFrame < b.lastUsedFrame; });

	const double target = settings.evictDownToFraction * maxPoints;
	std::vector<char> removed(tiles.size(), 0);
	for (const CacheEntry& c : candidates)
	{
		if (left <= target)
			break;
		if (removed[c.idx])
			continue; // already taken as a descendant of an earlier candidate

		std::vector<int> group;
		collectTracked(c.idx, tiles, pos, removed, group);

		// a descendant being loaded or recently used keeps the whole group
		bool keep = false;
		for (int g : group)
		{
			const CacheEntry& e = tracked[pos[g]];
			if (e.workerOwned || !old(e))
				keep = true;
		}
		if (keep)
			continue;

		for (int g : group)
		{
			removed[g] = 1;
			result.push_back(g);
			left -= tileCost(tiles[g]);
		}
	}
	return result;
}
