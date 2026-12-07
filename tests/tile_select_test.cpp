// Unit tests for src/TileSelect.cpp, ported from the web version's
// viewer/tests/selector.test.ts and viewer/tests/cache.test.ts.
// Build and run (PowerShell):
//   cmd /c "D:\dev\lcmsWorld\tests\build_test.bat tile_select_test src\TileSelect.cpp"
//   D:\dev\lcmsWorld_test\bin\tile_select_test.exe
#include "TileSelect.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include "glm/glm.hpp"
#include "glm/gtc/matrix_transform.hpp"
#include "glm/gtc/type_ptr.hpp"

static int failures = 0;
static void check(bool cond, const std::string& name)
{
	std::printf("%s %s\n", cond ? "PASS" : "FAIL", name.c_str());
	if (!cond)
		failures++;
}

// The web code's values (Selector.ts, Cache.ts). Settings.h holds the same values for the app.
static const SelSettings WEB = { 24, 0.8, 0.7, 0.9, 30, 0.3 };

// ---- synthetic index (selector.test.ts makeIndex) ----
// Shaped like a large real file: 6 roots; a binary pyramid (halved in time) down to 96 strips;
// each strip halved along m/z six times, then time, m/z, time. Leaves are the web's "exact"
// tiles (kind 1); here every tile is one kind, so leaves get the 128 x 64 grid the web code
// rates exact tiles with.
static const double MZ0 = 300, MZ1 = 1700, RT0 = 0, RT1 = 16000;
static const double W = 1600, H = 900;

struct Draft { int kind; double mz0, mz1, rt0, rt1; std::vector<Draft*> kids; };

static std::vector<SelTile> tiles;
static std::vector<int> kind;   // 0 = grid tile (has children), 1 = leaf
static std::vector<int> roots;

static void halve(Draft* d, bool alongMz, int k)
{
	for (int i = 0; i < 2; i++)
	{
		Draft* c = new Draft{ k, d->mz0, d->mz1, d->rt0, d->rt1, {} };
		if (alongMz) { c->mz0 = d->mz0 + (d->mz1 - d->mz0) * i / 2; c->mz1 = d->mz0 + (d->mz1 - d->mz0) * (i + 1) / 2; }
		else { c->rt0 = d->rt0 + (d->rt1 - d->rt0) * i / 2; c->rt1 = d->rt0 + (d->rt1 - d->rt0) * (i + 1) / 2; }
		d->kids.push_back(c);
	}
}
static const bool STRIP_MZ[9] = { true, true, true, true, true, true, false, true, false };
static void growStrip(Draft* d, int level)
{
	if (level >= 9) return;
	halve(d, STRIP_MZ[level], level == 8 ? 1 : 0);
	for (Draft* k : d->kids) growStrip(k, level + 1);
}
static void growPyramid(Draft* d, int level)
{
	if (level >= 4) { growStrip(d, 0); return; }
	halve(d, false, 0);
	for (Draft* k : d->kids) growPyramid(k, level + 1);
}
static void makeIndex()
{
	std::vector<Draft*> queue;
	for (int r = 0; r < 6; r++)
	{
		Draft* root = new Draft{ 0, MZ0, MZ1, RT0 + (RT1 - RT0) * r / 6, RT0 + (RT1 - RT0) * (r + 1) / 6, {} };
		growPyramid(root, 0);
		queue.push_back(root);
	}
	// breadth-first order, children contiguous
	std::vector<Draft*> order;
	while (!queue.empty())
	{
		std::vector<Draft*> next;
		for (Draft* d : queue) { order.push_back(d); for (Draft* k : d->kids) next.push_back(k); }
		queue = next;
	}
	std::map<Draft*, int> pos;
	for (int i = 0; i < (int)order.size(); i++) pos[order[i]] = i;
	for (Draft* d : order)
	{
		SelTile t = { d->mz0, d->mz1, d->rt0, d->rt1, 128, 64, {} };
		for (Draft* k : d->kids) t.children.push_back(pos[k]);
		tiles.push_back(t);
		kind.push_back(d->kind);
	}
	for (int i = 0; i < 6; i++) roots.push_back(i);
	// the drafts are not needed any more; the test program exits soon, so they are not freed
}

static const SelTransform transform = { (MZ0 + MZ1) / 2, (RT0 + RT1) / 2, 16.0 / 9.0 / (MZ1 - MZ0), 1.0 / (RT1 - RT0) };
// The web test budgets were 2048 grid tiles + 256 MB of exact tiles (about 1525 leaves of
// 11000 points); here one count covers both, so the default is my choice of 3500 tiles.
static const int DEFAULT_TILES = 3500;

// ---- camera (web OrbitCamera: target at the origin, 45 degree FOV, near d/100, far d*100) ----
struct Cam { glm::dmat4 vp; glm::dvec3 eye; };
static Cam orbit(double azimuth, double elevation, double distance)
{
	double ce = std::cos(elevation);
	glm::dvec3 eye(std::sin(azimuth) * ce * distance, std::sin(elevation) * distance, std::cos(azimuth) * ce * distance);
	glm::dmat4 view = glm::lookAt(eye, glm::dvec3(0), glm::dvec3(0, 1, 0));
	glm::dmat4 proj = glm::perspective(3.14159265358979 / 4, W / H, distance / 100, distance * 100);
	return { proj * view, eye };
}
static Cam vpAt(double distance) { return orbit(0.175, 0.7, distance); }

// Ground point (y = 0) under a pixel (top-left origin), or false (web rayToGround).
static bool rayToGround(const Cam& c, double px, double py, double& gx, double& gz)
{
	glm::dmat4 inv = glm::inverse(c.vp);
	double nx = 2 * px / W - 1, ny = 1 - 2 * py / H;
	glm::dvec4 n4 = inv * glm::dvec4(nx, ny, -1, 1);
	glm::dvec4 f4 = inv * glm::dvec4(nx, ny, 1, 1);
	glm::dvec3 o = glm::dvec3(n4) / n4.w, f = glm::dvec3(f4) / f4.w;
	glm::dvec3 d = f - o;
	if (std::abs(d.y) < 1e-12) return false;
	double t = -o.y / d.y;
	if (t < 0) return false;
	gx = o.x + d.x * t;
	gz = o.z + d.z * t;
	return true;
}

static SelOutput run(const Cam& c, std::function<bool(int)> isResident, const std::unordered_set<int>& prev, int maxTiles = DEFAULT_TILES)
{
	SelInput in;
	in.tiles = &tiles;
	in.roots = &roots;
	in.t = transform;
	in.vp = glm::value_ptr(c.vp);
	in.viewW = W; in.viewH = H; in.detail = 5; in.maxHeight = 0.35;
	in.isResident = isResident;
	in.prevRefined = &prev;
	in.budget = { (double)maxTiles }; // test tiles hold 1 point each unless set
	in.settings = WEB;
	return selectTiles(in);
}
static bool all(int) { return true; }
static const std::unordered_set<int> none;

static double measure(int i, const Cam& c) { return visibleCellPx(tiles[i], transform, glm::value_ptr(c.vp), W, H, 0.35); }
static bool isVisible(int i, const Cam& c)
{
	return !boxOutsideFrustum(frustumPlanes(glm::value_ptr(c.vp)), tileBox(tiles[i], transform, 0.35));
}

// ---- selector.test.ts ----

// selector.test.ts:143
static void neverAsksMoreThan70Percent()
{
	bool ok = true;
	for (double d : { 3.0, 1.5, 1.0, 0.5, 0.3, 0.15, 0.05 })
	{
		SelOutput s = run(vpAt(d), all, none);
		std::set<int> cost(s.used.begin(), s.used.end());
		for (auto& w : s.want) cost.insert(w.idx);
		if (cost.size() > DEFAULT_TILES * WEB.selectBudgetFraction) ok = false;
		if (s.draw.size() >= 3000) ok = false;
		if (!s.want.empty()) ok = false;
	}
	check(ok, "never asks for more than 70 % of the budget, at any zoom");
}

// new case (point budget): with heavy tiles the same budget buys fewer of them, and what one
// view uses never costs more than 70 % of the budget in points
static void budgetCountsPoints()
{
	std::vector<SelTile> saved = tiles;
	for (SelTile& t : tiles)
		t.points = 20;
	bool ok = true;
	bool fewer = false;
	for (double d : { 1.0, 0.5, 0.3, 0.15, 0.05 })
	{
		SelOutput s = run(vpAt(d), all, none);
		std::set<int> used(s.used.begin(), s.used.end());
		double points = 0;
		for (int i : used) points += tileCost(tiles[i]);
		if (points > DEFAULT_TILES * WEB.selectBudgetFraction) ok = false;
		std::swap(tiles, saved); // the same view with every tile holding 1 point
		SelOutput light = run(vpAt(d), all, none);
		std::swap(tiles, saved);
		if (s.used.size() < light.used.size()) fewer = true;
	}
	tiles = saved;
	check(ok, "a view never uses more than 70 % of the budget, counted in points");
	check(fewer, "heavy tiles: the same budget refines less somewhere (the test exercises it)");
}

// selector.test.ts:154
static void noBlockyDrawnTiles()
{
	double threshold = WEB.cellPxAtDetail1 / 5;
	bool ok = true;
	for (double d : { 3.0, 2.0, 1.5, 1.0, 0.7, 0.5, 0.3, 0.15, 0.05 })
	{
		Cam c = vpAt(d);
		SelOutput s = run(c, all, none);
		double worst = 0;
		for (auto& item : s.draw)
		{
			if (kind[item.idx] != 0 || tiles[item.idx].children.empty()) continue;
			worst = std::max(worst, measure(item.idx, c));
		}
		// far out the size rule alone decides; closer in the budget may stop refinement
		double limit = d >= 2 ? threshold : threshold * 2;
		if (worst > limit) { ok = false; std::printf("  distance %g: worst %g > %g\n", d, worst, limit); }
	}
	check(ok, "no blocky tiles: drawn grid tiles have small on-screen cells at every zoom");
}

// selector.test.ts:170
static void longThinTileRefined()
{
	SelOutput s = run(vpAt(3), all, none);
	int strips = 0;
	for (int i : s.refined)
		if (tiles[i].mzMax - tiles[i].mzMin == MZ1 - MZ0 && tiles[i].rtMax - tiles[i].rtMin < (RT1 - RT0) / 90)
			strips++;
	check(strips > 0, "a long thin tile is refined when its columns are wide on screen");
}

static std::string drawList(const SelOutput& s)
{
	std::string list;
	for (auto& x : s.draw) list += std::to_string(x.idx) + (x.clip.on ? "c," : ",");
	return list;
}

// selector.test.ts:178, with the cache's eviction done by chooseEvictions
static void settlesAndStaysStill(double scale)
{
	int maxTiles = (int)std::floor(DEFAULT_TILES * scale);
	std::map<int, int> resident; // idx -> last used frame
	int frame = 0;
	std::unordered_set<int> prev;
	for (int r : roots) resident[r] = 0;
	bool ok = true;
	for (double d : { 3.0, 1.0, 0.3, 0.05, 0.5, 3.0 }) // zoom in, then back out
	{
		Cam c = vpAt(d);
		int settledAt = -1;
		std::string settledList;
		int evictionsAfter = 0, wantsAfter = 0, changesAfter = 0;
		for (int f = 0; f < 6000; f++)
		{
			frame++;
			SelOutput s = run(c, [&](int i) { return resident.count(i) > 0; }, prev, maxTiles);
			prev = s.refined;
			for (int u : s.used) resident[u] = frame;
			// the loader: install up to 6 wanted tiles per frame, best first
			std::vector<SelWanted> wants = s.want;
			std::stable_sort(wants.begin(), wants.end(), [](const SelWanted& a, const SelWanted& b) { return a.priority > b.priority; });
			if (wants.size() > 6) wants.resize(6);
			for (auto& w : wants)
			{
				resident[w.idx] = frame;
				if ((int)resident.size() > maxTiles)
				{
					std::vector<CacheEntry> tracked;
					for (auto& kv : resident) tracked.push_back({ kv.first, kv.second, kv.first < 6, false });
					for (int e : chooseEvictions(tracked, tiles, frame, maxTiles, WEB))
					{
						resident.erase(e);
						if (settledAt >= 0) evictionsAfter++;
					}
					// nothing more could be freed: the tile is not loaded (no load loop)
					if ((int)resident.size() > maxTiles) resident.erase(w.idx);
				}
			}
			std::string list = drawList(s);
			if (settledAt < 0)
			{
				if (s.want.empty()) { settledAt = f; settledList = list; }
			}
			else
			{
				if (!s.want.empty()) wantsAfter++;
				if (list != settledList) changesAfter++;
				if (f >= settledAt + 200) break;
			}
		}
		if (settledAt < 0) { ok = false; std::printf("  distance %g never settled\n", d); }
		if (evictionsAfter || wantsAfter || changesAfter)
		{
			ok = false;
			std::printf("  distance %g after settling: evictions %d wants %d changes %d\n", d, evictionsAfter, wantsAfter, changesAfter);
		}
		if ((int)resident.size() > maxTiles) { ok = false; std::printf("  distance %g: %d resident > %d\n", d, (int)resident.size(), maxTiles); }
	}
	check(ok, "settles and then stays still (budget x" + std::to_string(scale).substr(0, 3) + ")");
}

// selector.test.ts:246
static void loadedChildrenDrawnMissingFromParent()
{
	Cam c = vpAt(0.3);
	SelOutput full = run(c, all, none);
	int parent = -1, missing = -1;
	for (int p : full.refined)
	{
		std::vector<int> kids;
		for (int k : tiles[p].children) if (isVisible(k, c)) kids.push_back(k);
		bool leaves = true;
		for (int k : kids) if (!tiles[k].children.empty()) leaves = false;
		if (kids.size() >= 2 && leaves) { parent = p; missing = kids[0]; break; }
	}
	bool ok = parent >= 0;
	if (ok)
	{
		SelOutput s = run(c, [&](int i) { return i != missing; }, full.refined);
		ok = s.want.size() == 1 && s.want[0].idx == missing;
		std::vector<SelDraw> clipped;
		for (auto& x : s.draw) if (x.clip.on) clipped.push_back(x);
		ok = ok && clipped.size() == 1 && clipped[0].idx == parent;
		if (ok)
		{
			// the clip rectangle covers the missing child's box
			SelBox b = tileBox(tiles[missing], transform, 0.35);
			SelClip cl = clipped[0].clip;
			ok = cl.x0 <= b.x0 && cl.x1 >= b.x1 && cl.z0 <= b.z0 && cl.z1 >= b.z1;
		}
		// the other visible children are still drawn whole, the parent is not
		std::set<int> whole;
		for (auto& x : s.draw) if (!x.clip.on) whole.insert(x.idx);
		for (int k : tiles[parent].children)
			if (k != missing && isVisible(k, c) && !whole.count(k)) ok = false;
		if (whole.count(parent)) ok = false;
	}
	check(ok, "draws loaded children at once and fills a missing child from its parent, clipped");
}

// selector.test.ts:287
static void neverAsksForOffScreenTile()
{
	bool ok = true;
	for (double d : { 1.0, 0.3, 0.05 })
	{
		Cam c = vpAt(d);
		std::set<int> resident(roots.begin(), roots.end());
		std::unordered_set<int> prev;
		for (int f = 0; f < 4000; f++)
		{
			SelOutput s = run(c, [&](int i) { return resident.count(i) > 0; }, prev);
			prev = s.refined;
			if (s.want.empty()) break;
			for (auto& w : s.want)
			{
				if (!isVisible(w.idx, c)) ok = false;
				resident.insert(w.idx);
			}
		}
	}
	check(ok, "never asks for a tile that is off screen");
}

// selector.test.ts:308
static void hysteresis()
{
	bool ok = true, shown = false;
	for (double d : { 3.4, 3.2, 3.0, 2.8, 2.6, 2.4, 2.2, 2.0 }) // distances where the budget is not the limit
	{
		std::unordered_set<int> r0 = run(vpAt(d), all, none).refined;
		Cam out = vpAt(d * 1.06);
		std::unordered_set<int> withMemory = run(out, all, r0).refined;
		for (int idx : r0) if (!withMemory.count(idx)) ok = false;
		std::unordered_set<int> withoutMemory = run(out, all, none).refined;
		for (int idx : r0) if (!withoutMemory.count(idx)) shown = true;
	}
	check(ok, "hysteresis: a small zoom-out does not undo refinement");
	check(shown, "hysteresis made a difference somewhere (the test exercises it)");
}

// ---- selector.test.ts: cell size measure (visibleCellPx) ----

// selector.test.ts:339
static void noBlockyPlaceOnGround(double azimuth, double elevation, double distance)
{
	Cam c = orbit(azimuth, elevation, distance);
	SelOutput s = run(c, all, none);
	double threshold = WEB.cellPxAtDetail1 / 5;
	const double* vp = glm::value_ptr(c.vp);
	int sampled = 0;
	bool ok = true;
	for (double a = 0.5; a < 40; a++)
		for (double b = 0.5; b < 24; b++)
		{
			double gx, gz;
			if (!rayToGround(c, a / 40 * W, b / 24 * H, gx, gz)) continue;
			double mz = transform.mzCentre + gx / transform.kx;
			double rt = transform.rtCentre + gz / transform.kz;
			int found = -1;
			for (auto& x : s.draw)
			{
				const SelTile& t = tiles[x.idx];
				if (mz >= t.mzMin && mz <= t.mzMax && rt >= t.rtMin && rt <= t.rtMax) { found = x.idx; break; }
			}
			if (found < 0 || kind[found] != 0 || tiles[found].children.empty()) continue;
			// the cell there, measured by projecting both its sides
			auto project = [&](double x, double z, double& sx, double& sy) {
				double w = vp[3] * x + vp[11] * z + vp[15];
				sx = (vp[0] * x + vp[8] * z + vp[12]) / w * (W / 2);
				sy = (vp[1] * x + vp[9] * z + vp[13]) / w * (H / 2);
			};
			SelBox box = tileBox(tiles[found], transform, 0);
			double hx = (box.x1 - box.x0) / 128 / 2, hz = (box.z1 - box.z0) / 64 / 2;
			double ax, ay, bx, by, cx, cy, dx, dy;
			project(gx - hx, gz, ax, ay); project(gx + hx, gz, bx, by);
			project(gx, gz - hz, cx, cy); project(gx, gz + hz, dx, dy);
			double cell = std::max(std::hypot(bx - ax, by - ay), std::hypot(dx - cx, dy - cy));
			if (cell > threshold * 1.05) ok = false;
			sampled++;
		}
	char name[160];
	std::snprintf(name, sizeof(name), "no blocky place on the ground in view (%g, %g, %g), %d samples", azimuth, elevation, distance, sampled);
	check(ok && sampled > 100, name);
}

// selector.test.ts:377
static void behindCameraFinitePriority()
{
	Cam c = orbit(0.175, 0.12, 0.3);
	const double* vp = glm::value_ptr(c.vp);
	auto reachesBehind = [&](int i) {
		SelBox b = tileBox(tiles[i], transform, 0);
		for (double x : { b.x0, b.x1 })
			for (double z : { b.z0, b.z1 })
				if (vp[3] * x + vp[11] * z + vp[15] <= 0) return true;
		return false;
	};
	std::set<int> resident(roots.begin(), roots.end());
	std::map<int, double> seen;
	std::unordered_set<int> prev;
	for (int f = 0; f < 500; f++)
	{
		SelOutput s = run(c, [&](int i) { return resident.count(i) > 0; }, prev);
		prev = s.refined;
		if (s.want.empty()) break;
		for (auto& w : s.want) { seen[w.idx] = w.priority; resident.insert(w.idx); }
	}
	std::vector<int> behind, front;
	for (auto& kv : seen) (reachesBehind(kv.first) ? behind : front).push_back(kv.first);
	bool ok = !behind.empty();
	for (auto& kv : seen)
		if (!std::isfinite(kv.second) || kv.second > measure(kv.first, c)) ok = false;
	bool ordered = false;
	for (int f : front)
		for (int b : behind)
			if (seen[f] > seen[b]) ordered = true;
	check(ok && ordered, "tiles reaching behind the camera have a finite load priority, in order with the others");
}

// selector.test.ts:402
static void zeroOutOfView()
{
	Cam deep = vpAt(0.05);
	int checked = 0;
	bool ok = true;
	for (int i = 0; i < (int)tiles.size(); i += 97)
	{
		if (isVisible(i, deep)) continue;
		if (measure(i, deep) != 0) ok = false;
		checked++;
	}
	check(ok && checked > 0, "visibleCellPx is 0 for a tile with no part of its box in view");
}

// ---- cache.test.ts, adapted: one tile kind, a budget in points, and decision 3 (a tile goes
// together with its tracked descendants). Test tiles hold 1 point unless set, so these budgets
// read as tile counts. Eviction starts only when the tracked tiles hold more than the budget
// (the web `need` argument is not ported). ----

static std::vector<SelTile> flatTiles(int n)
{
	return std::vector<SelTile>(n, SelTile{ 0, 1, 0, 1, 1, 1, {} });
}
static std::vector<CacheEntry> entries(const std::vector<int>& idx, const std::vector<int>& lastUsed)
{
	std::vector<CacheEntry> e;
	for (size_t i = 0; i < idx.size(); i++) e.push_back({ idx[i], lastUsed[i], false, false });
	return e;
}

// cache.test.ts:19
static void evictsOldestDownTo90()
{
	// 9 tiles, budget 8: only tile 0 is old; the goal (<= 7.2 left) wants two but only one is legal
	auto t = flatTiles(9);
	auto e = entries({ 0, 1, 2, 3, 4, 5, 6, 7, 8 }, { 0, 41, 41, 41, 41, 41, 41, 41, 41 });
	check(chooseEvictions(e, t, 41, 8, WEB) == std::vector<int>{ 0 }, "over budget: evicts the oldest unused tile (only legal one)");
}

// cache.test.ts:33
static void allUsedNothingEvicted()
{
	auto t = flatTiles(9);
	auto e = entries({ 0, 1, 2, 3, 4, 5, 6, 7, 8 }, { 41, 41, 41, 41, 41, 41, 41, 41, 41 });
	check(chooseEvictions(e, t, 41, 8, WEB).empty(), "all used this frame -> nothing evicted");
}

// cache.test.ts:44
static void usedThirtyFramesAgoPinned()
{
	auto t = flatTiles(9);
	auto e = entries({ 0, 1, 2, 3, 4, 5, 6, 7, 8 }, { 10, 10, 10, 10, 10, 10, 10, 10, 10 });
	bool ok = chooseEvictions(e, t, 11, 8, WEB).empty();
	ok = ok && chooseEvictions(e, t, 10 + WEB.keepFrames, 8, WEB).empty(); // exactly 30 frames: pinned
	check(ok, "tiles used 30 frames ago are still pinned");
}

// cache.test.ts:59
static void usedTenFramesAgoNotEvicted()
{
	// budget 1; tile 1 is in use every frame, tile 0 was last used at frame 10
	auto t = flatTiles(2);
	bool ok = chooseEvictions(entries({ 0, 1 }, { 10, 10 }), t, 10, 1, WEB).empty();
	ok = ok && chooseEvictions(entries({ 0, 1 }, { 10, 20 }), t, 20, 1, WEB).empty();
	ok = ok && chooseEvictions(entries({ 0, 1 }, { 10, 41 }), t, 41, 1, WEB) == std::vector<int>{ 0 };
	check(ok, "a tile used 10 frames ago is not evicted; 31 frames later it is");
}

// cache.test.ts:87
static void rootsAndPinnedDescendants()
{
	// tiles 0..3 (not roots), tile 4 is a child of tile 0 and was used this frame
	auto t = flatTiles(5);
	t[0].children = { 4 };
	auto e = entries({ 0, 1, 2, 3, 4 }, { 0, 1, 2, 3, 41 });
	// goal <= 3.6: tile 0 is kept by its recently used child, so 1 and 2 go
	bool ok = chooseEvictions(e, t, 41, 4, WEB) == std::vector<int>{ 1, 2 };
	// roots are never evicted
	auto roots5 = entries({ 0, 1, 2, 3, 4 }, { 0, 0, 0, 0, 0 });
	for (auto& r : roots5) r.isRoot = true;
	ok = ok && chooseEvictions(roots5, flatTiles(5), 41, 4, WEB).empty();
	check(ok, "roots, and tiles with a recently used descendant, are never evicted");
}

// new case (decision 3)
static void oldTileEvictedWithChildrenFirst()
{
	// root 0 with children 1, 2, 3; 1 has children 10, 11; 10 has child 20; 2 has 12, 13; 3 has 14, 15
	auto t = flatTiles(21);
	t[0].children = { 1, 2, 3 };
	t[1].children = { 10, 11 };
	t[10].children = { 20 };
	t[2].children = { 12, 13 };
	t[3].children = { 14, 15 };
	auto e = entries({ 0, 1, 2, 3, 10, 11, 12, 13, 14, 15, 20 }, { 50, 5, 10, 50, 5, 5, 10, 10, 50, 50, 5 });
	e[0].isRoot = true;
	// 11 tracked, budget 8, goal <= 7.2: tile 1 (oldest) goes with its descendants, deepest first
	std::vector<int> got = chooseEvictions(e, t, 50, 8, WEB);
	check(got == std::vector<int>({ 20, 10, 11, 1 }), "an old tile with old loaded children is evicted together with them, children first");
}

// new case (point budget): eviction counts points, not tiles
static void evictionCountsPoints()
{
	// 2 tiles, budget 50: tile 0 (old) holds 100 points, tile 1 (in use) 1 point
	auto t = flatTiles(2);
	auto e = entries({ 0, 1 }, { 0, 41 });
	bool ok = chooseEvictions(e, t, 41, 50, WEB).empty(); // 2 points: under budget
	t[0].points = 100;
	ok = ok && chooseEvictions(e, t, 41, 50, WEB) == std::vector<int>{ 0 };
	// 4 old tiles of 10 points and one of 40, budget 70 (goal <= 63): the oldest goes first
	// until the points left reach the goal, however many tiles that is
	auto t2 = flatTiles(5);
	for (int i = 0; i < 4; i++) t2[i].points = 10;
	t2[4].points = 40;
	auto e2 = entries({ 0, 1, 2, 3, 4 }, { 1, 2, 3, 4, 5 });
	ok = ok && chooseEvictions(e2, t2, 41, 70, WEB) == std::vector<int>({ 0, 1 });
	check(ok, "eviction counts points: one heavy tile can be over budget, and enough tiles go to reach the goal");
}

int main()
{
	makeIndex();
	std::printf("synthetic index: %d tiles\n", (int)tiles.size());

	neverAsksMoreThan70Percent();
	budgetCountsPoints();
	noBlockyDrawnTiles();
	longThinTileRefined();
	settlesAndStaysStill(1);
	settlesAndStaysStill(0.1);
	loadedChildrenDrawnMissingFromParent();
	neverAsksForOffScreenTile();
	hysteresis();
	noBlockyPlaceOnGround(1.56144, 0.3578, 0.0435);
	noBlockyPlaceOnGround(1.56, 0.1, 0.05);
	noBlockyPlaceOnGround(1.56, 0.3, 0.3);
	noBlockyPlaceOnGround(0.175, 0.15, 0.3);
	behindCameraFinitePriority();
	zeroOutOfView();

	evictsOldestDownTo90();
	allUsedNothingEvicted();
	usedThirtyFramesAgoPinned();
	usedTenFramesAgoNotEvicted();
	rootsAndPinnedDescendants();
	oldTileEvictedWithChildrenFirst();
	evictionCountsPoints();

	if (failures == 0)
	{
		std::printf("ALL PASSED\n");
		return 0;
	}
	std::printf("FAILURES: %d\n", failures);
	return 1;
}
