#pragma once

#include "Structs.h"
#include "Mesh.h"
#include "GLMesh.h"
#include "MZData.h"
#include <mutex>
#include <atomic>
#include <deque>

#include "Landscape.h"

class Tile
{
public:
	Tile(int lod, DataSource src, Landscape* o);
	Tile(Landscape* o)
	{
		owner = o;
	}
	
	~Tile();

	MZDataType type;

	GLMesh* getGLMesh() { return glMesh; }
	GLMesh* getwGLMesh() { return wglMesh; }
	Mesh* getMesh() { return mesh; }
	//
	GLMesh* setGLMesh(bool recreate = false);
	
 
 
	// Stores the mesh, then sets drawStatus = next as its last step, so the main thread
	// never sees the new state before the mesh pointer.
	void setMesh(Mesh* m, DrawStatus next);
	void updateWorldRange()
	{
		if (mzdata!=NULL)
		{
			owner->scalingValuesSet = false;
			mzdata->setRange();
			updateWorldRange(mzdata->info);
		}
	}
	void setSource(DataSource d)
	{
		source = d;
	}



	const std::vector<byte> serialiseData(int thread_id);

	const std::vector<byte> serialise();
	int deserialise(byte* buffer);
	int  serialise(byte *buffer);

	void deSerialiseData(const std::vector<byte> &buf);

	DataSource getSource() { return source; }

	void setMZData(MZData* n);


	MZData* getMZData() { return mzdata; }

	// Written by the main, load and mesh threads, so it must be atomic.
	std::atomic<DrawStatus> drawStatus{ DrawStatus::noData };

	// The tile has GPU meshes that can be drawn (a rebuild in progress keeps the old ones).
	inline bool isDrawable()
	{
		DrawStatus s = drawStatus;
		return s == DrawStatus::ready || s == DrawStatus::reCreateMesh || s == DrawStatus::reCreatingMesh
			|| s == DrawStatus::reCreateGLMesh || s == DrawStatus::reCreatingGLMesh;
	}

	// Used by Landscape's tile selection (TileSelect) and its memory budget (in points).
	int selIndex = -1;        // position in Landscape::tileList and Landscape::selTiles
	int gridW = 0, gridH = 0; // cells along m/z and time of square tiles, set with the data; 0 = unknown
	bool tracked = false;     // its points count against the memory budget (in Landscape::trackedTiles)
	int lastUsedFrame = 0;    // last frame the selection used or wanted the tile
	int getNumDataPoints() { return numDataPoints; }
	void setGridSize();

	void clearGLMesh(bool rebuild);
	void clearMesh(bool rebuild);
	void clearGLMesh() { clearGLMesh(false); }
	void clearMesh() {
		clearMesh(false);
	}
	void clearMZData();
	
	void clearRAM(){
		clearGLMesh();
		clearMesh();
		clearMZData();
		drawStatus = DrawStatus::noData;
	}


 

//	DrawStatus getChildrenStatus();
	const std::vector< Tile*> &getChildren() { return children; };

	//we are originally going to restore the childIds
   // only when we are finished, can we restore the pointers
	static std::vector<Tile*> tileBuffer;

	// from geoWorld Tile.h: size the buffer once before deserialising all tiles
	static inline void setBufferSize(int new_size)
	{
		if (tileBuffer.capacity() < new_size)
		{
			tileBuffer.reserve(new_size);
			tileBuffer.resize(new_size);
		}
	}

	Range<mzFloat> getWorldMzRange() {
		return owner->worldMzRange;
	}
	Range<lcFloat> getWorldLcRange() {
		return owner->worldLcRange;
	}
	Range<signalFloat> getWorldSignalRange() {
		return owner->worldSignalRange;
	}
	void updateWorldRange(MZDataInfo info);
	void addChild(Tile* tile) { children.push_back(tile); tile->parent = this; }
	// a tile to be loaded into memory
	unsigned int id = 0;
	int LOD = 0;

	static void setChildren();
	Range<mzFloat> mzRange;
	Range<lcFloat> lcRange;
	// how visible this tile's wireframe is (0..1); set each frame by Landscape::drawTiles
	float lineAlpha = 0;

	// notified that the tile is ready to be drawn, may not actually be visible
	inline void beingDrawn()
	{
		lastDrawn = Globals::getCurrentTime();
		auto p = parent;
		while (p != NULL) {
//			if (p->id < 2)
//				std::cout << " set p " << p->id << "\n";
			p->beingDrawn();
			p = p->parent;
		}

	}
	inline bool isDrawnOnScreen()
	{
		if (Globals::getCurrentTime().time - lastVisible.time < visTime)
			if (Globals::getCurrentTime().time - lastDrawn.time < visTime)
				return true;
		return false;
	}
	inline bool isBeingDrawn()
	{
		
			if (Globals::getCurrentTime().time - lastDrawn.time < visTime)
				return true;
		return false;
	}
 
	// Frees the tile's GPU meshes, CPU mesh and data (main thread only). Returns false, and
	// frees nothing, while a worker thread owns the tile.
	bool unLoad();

	// use this to see if it is actually going to be visible
	inline bool isOnScreen()
	{

		return (Globals::getCurrentTime().time - lastVisible.time < visTime);
	}

	inline bool hasData()
	{
		if (drawStatus > DrawStatus::loadingData)
		{
			return mzdata != NULL;
		}
		return false;
	}


	std::vector<DataPointInfo> findClosest(DataPoint s)
	{
	// 	DataPointInfo d = { s.mz,s.lc,s.signal,-1 };
		std::vector<DataPointInfo> d;

		if (mzdata == NULL)
			return d;
		if (isBeingDrawn() == false)
			return d;
		if (!hasMzData)
			return d;
		// only a ready tile's data is safe to read here (other states may be changing it)
		if (drawStatus != DrawStatus::ready)
			return d;

 		auto res = mzdata->findClosest(s);
		d.reserve(res.size());
		for (auto p : res)
		{
//			d.push_back(DataPointInfo{ p.mz,p.lc,p.signal,LOD,this,p.mz2,p.lc2 });
			d.push_back(DataPointInfo{ p.mz,p.lc,p.signal,LOD,this  });

		}

 		
		return (d);
	}

	std::vector<DataPointInfo> findClosePoints(DataPoint s)
	{
		// 	DataPointInfo d = { s.mz,s.lc,s.signal,-1 };
		std::vector<DataPointInfo> d;

		if (mzdata == NULL)
			return d;
		if (isBeingDrawn() == false)
			return d;
		if (drawStatus != DrawStatus::ready)
			return d;
		auto res = mzdata->findClosePoints(s);
		d.reserve(res.size());
		for (auto p : res)
		{
			d.push_back(DataPointInfo{ p.mz,p.lc,p.signal,LOD, this });
		}

		return (d);
	}


	Landscape* owner = NULL;
	Tile * parent = NULL;
	TimeStamp childTime = { 0 };
	TimeStamp lastLoaded = { 0 };
	TimeStamp lastVisible = { 0 };

	// a tile may be visible, but too large/small to be drawn itself - this is when it was actually drawn
	TimeStamp lastDrawn = { 0 };
private:
	signalFloat maxSignal;

	bool hasMzData = false;

	int numDataPoints = 0;

	static float visTime ;


	//where to load data from
	DataSource source;

	bool dataLoaded = false;
 
	
	MZData* mzdata = NULL;
	std::vector<Tile*> children;
	//may not be needed any more
//	std::vector<Tile*> new_children;
	

	
	
 	Mesh* mesh = NULL;
	GLMesh* glMesh = NULL;
	GLMesh* wglMesh = NULL;
	std::vector<int> childIds;

 


};

