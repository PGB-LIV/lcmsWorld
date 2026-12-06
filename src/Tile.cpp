#include "Tile.h"

#include <algorithm>
#include <deque>
#include "Globals.h"
#include "Error.h"
#include "Settings.h"
#include "Camera.h"

std::vector<Tile*> Tile::tileBuffer;

static int version_number = 123;
 
// builder threads construct tiles concurrently, so the counter must be atomic
static std::atomic<int> count_id{0};
Tile::Tile(int lod, DataSource src, Landscape* o)
{
	owner = o;
	id = count_id++;

	LOD = lod;
	source = src;


	owner->registerTile(this);

}

float Tile::visTime = 0.2 * 1e6;

float XS_MIN = -1;
float XS_MAX = 1;
float YS_MIN = -1;
float YS_MAX = 1;
//Line Clipping Algorithm
//Liang-Barsky

int clipTest(float p, float q, float& u1, float& u2)
{
float r;
if (p < 0)
{
	r = q / p;
	if (r > u2)
		return 0;
	else if (r > u1)
		u1 = r;
}
else if (p > 0)
{
	r = q / p;
	if (r < u1)
		return 0;
	else if (r < u2)
		u2 = r;
}
else if (q < 0)
	return 0;
return 1;
}

void clipping(float& x1, float& y1, float& x2, float& y2)
{
	const float dx = x2 - x1;
	const float dy = y2 - y1;
	float u1 = 0;
	float u2 = 1;
	if ((clipTest(-dx, x1 - XS_MIN, u1, u2)) &&
		(clipTest(dx, XS_MAX - x1, u1, u2)) &&
		(clipTest(-dy, y1 - YS_MIN, u1, u2)) &&
		(clipTest(dy, YS_MAX - y1, u1, u2)))
	{
		if (u2 < 1)
			x2 = x1 + (u2 * dx),
			y2 = y1 + (u2 * dy);
		if (u1 > 0)
			x1 += (u1 * dx),
			y1 += (u1 * dy);
	}
}



void Tile::updateWorldRange(MZDataInfo info)
{
	owner->updateWorldRange(info);
}

 


void Tile::setChildren()
{
	// from geoWorld Tile.cpp: skip empty slots, and free the id lists and the buffer
	// once the pointers are set, as they are not needed again
	for (auto tile : tileBuffer)
	{
		if (tile == NULL)
			continue;

		int numIds = tile->childIds.size();

		tile->children.resize(numIds);
		for (int i = 0; i < numIds; i++)
		{
			tile->children[i] = tileBuffer[tile->childIds[i]];
			tile->children[i]->parent = tile;
		}
		std::vector<int>().swap(tile->childIds);
	}

	std::vector<Tile *>().swap(tileBuffer);
}

int Tile::deserialise(byte* buffer)
{
	int ptr = 0;
	int ver = version_number;
 
	memcpy(&ver, &buffer[ptr], sizeof(ver));
	ptr += sizeof(ver);


	memcpy( &id, &buffer[ptr], sizeof(id));
	ptr += sizeof(id);

	if (tileBuffer.size() < id + 1)
		tileBuffer.resize(id + 1);
	tileBuffer[id] = this;

	memcpy( &LOD, &buffer[ptr], sizeof(LOD));
	ptr += sizeof(LOD);
	if (ver != version_number)
	{
		
		return -1;

	}
		memcpy(&type, &buffer[ptr], sizeof(type));
		ptr += sizeof(type);
 

	memcpy( &source, &buffer[ptr], sizeof(source));
	ptr += sizeof(source);

	memcpy( &mzRange, &buffer[ptr], sizeof(mzRange));
	ptr += sizeof(mzRange);

	memcpy( &lcRange, &buffer[ptr], sizeof(lcRange));
	ptr += sizeof(lcRange);


	memcpy(&maxSignal, &buffer[ptr], sizeof(maxSignal));
	ptr += sizeof(maxSignal);

 
	memcpy(&numDataPoints, &buffer[ptr], sizeof(numDataPoints));
	ptr += sizeof(numDataPoints);
 

	int numChildren;

	memcpy( &numChildren, &buffer[ptr], sizeof(numChildren));
	ptr += sizeof(numChildren);


	childIds.resize(numChildren);
	for (int i=0; i < numChildren; i++)
	{
		memcpy( &childIds[i], &buffer[ptr], sizeof(id));
		ptr += sizeof(id);
	}
	if (numChildren == 0)
	owner->numDataPoints += numDataPoints;

	return ptr;
}
const std::vector<byte>  Tile::serialise()
{
	std::vector<byte> buffer;
	
	return buffer;

}

//serialises directly to (allocated) memory
//returns size of data written
int  Tile::serialise(byte *buffer)
{
	
	int ptr = 0;

	int ver = version_number;
	
	memcpy(&buffer[ptr], &ver, sizeof(ver));
	ptr += sizeof(ver);


	memcpy(&buffer[ptr], &id, sizeof(id));
	ptr += sizeof(id);

	memcpy(&buffer[ptr], &LOD, sizeof(LOD));
	ptr += sizeof(LOD);

	memcpy(&buffer[ptr], &type, sizeof(type));
	ptr += sizeof(type);

	memcpy(&buffer[ptr], &source, sizeof(source));
	ptr += sizeof(source);

	memcpy(&buffer[ptr], &mzRange, sizeof(mzRange));
	ptr += sizeof(mzRange);

	memcpy(&buffer[ptr], &lcRange, sizeof(lcRange));
	ptr += sizeof(lcRange);

	memcpy(&buffer[ptr], &maxSignal, sizeof(maxSignal));
	ptr += sizeof(maxSignal);

 
	memcpy(&buffer[ptr], &numDataPoints, sizeof(numDataPoints));
	ptr += sizeof(numDataPoints);
	

	int numChildren = children.size();

	memcpy(&buffer[ptr], &numChildren, sizeof(numChildren));
	ptr += sizeof(numChildren);
 
	for (auto child : children)
	{
		int id = child->id;
		memcpy(&buffer[ptr], &id, sizeof(id));
		ptr += sizeof(id);
	}

	if(children.size() ==0)
	owner->numDataPoints += numDataPoints;
 	return ptr;

}

void Tile::setMZData(MZData* n) 
{ 
	hasMzData = false;
	mzdata = n; 
	type = n->type;
 
	n->setRange(true);
 

	mzRange = n->info.mzRange;
	lcRange = n->info.lcRange; 
	if (drawStatus == DrawStatus::noGLMesh)
	{
		std::cout << " clear error \n";
	}


	drawStatus = DrawStatus::noMesh;
	numDataPoints = n->info.num_points;
	maxSignal = n->info.signalRange.max;
	setGridSize();

	updateWorldRange(n->info);
	hasMzData = true;
}

// Grid size used by the tile selection: square tiles have one m/z column per point of a scan
// and one row per scan; jagged tiles have no grid (0, and the selector estimates one).
void Tile::setGridSize()
{
	if (mzdata != NULL && mzdata->type == MZDataType::square)
	{
		// the longest scan (MZData::getMaxSize is only set by setRange, which loading skips)
		int w = 0;
		for (auto scan : mzdata->getScans())
			w = std::max(w, (int)scan->getIntensity().size());
		gridW = w;
		gridH = (int)mzdata->getScans().size();
	}
	else
	{
		gridW = 0;
		gridH = 0;
	}
}

/*
DrawStatus Tile::getChildrenStatus()
{
	if (children.size() == 0)
		return DrawStatus::noData;

	DrawStatus status = DrawStatus::ready;

	for (auto child : children)
	{
		if (child->drawStatus < status)
			status = child->drawStatus;
	}

	return status;
}
*/

// Main thread only (deletes GPU meshes). In loadingData, creatingMesh and reCreatingMesh a
// worker thread may be using the tile, so nothing is freed. An empty tile stays empty.
bool Tile::unLoad()
{
	DrawStatus s = drawStatus;
	if (s == DrawStatus::loadingData || s == DrawStatus::creatingMesh || s == DrawStatus::reCreatingMesh)
		return false;

	delete wglMesh;
	delete glMesh;
	wglMesh = NULL;
	glMesh = NULL;
	delete mesh;
	mesh = NULL;
	hasMzData = false;
	delete mzdata;
	mzdata = NULL;

	if (s != DrawStatus::empty)
		drawStatus = DrawStatus::noData;
	return true;
}
int numTileMeshesSet = 0;

void Tile::setMesh(Mesh* m, DrawStatus next)
{
	lastLoaded = Globals::getCurrentTime();
	//testing - move it to the front of the queue
	//i.e. - preloaded means it should be considered drawn, to keep the two queues in balance
	lastDrawn = Globals::getCurrentTime();
	// mesh is currently deleted when GLMesh is created
	//so no need to delete old one here
	 
	numTileMeshesSet++;
	if (mesh != m)
	{
		//I will usually have deleted it anyway
		if (mesh != NULL)
			delete mesh;   
	}
	mesh = m;

	// last, so the mesh pointer is set before another thread can see the new state
	drawStatus = next;
}
void Tile::clearGLMesh(bool rebuild)
{
	if (drawStatus != DrawStatus::ready)
		return;
 

	drawStatus = DrawStatus::noGLMesh;
	
	delete wglMesh;
	delete glMesh;
	glMesh = NULL;
	wglMesh = NULL;

	if (mesh == NULL)
	{
		drawStatus = DrawStatus::noMesh;

	}

}
void Tile::clearMesh(bool rebuild)
{
 

	if (rebuild)
	{
		if (drawStatus != DrawStatus::ready)
			return;
		drawStatus = DrawStatus::reCreateMesh;

	}
	else
	{
		if (drawStatus != DrawStatus::noGLMesh)
			return;
		drawStatus = DrawStatus::noMesh;
		if (mesh != NULL)
			delete mesh;
	}
	//
//	if (mesh != NULL)
//		delete mesh;
	mesh = NULL;
}

void Tile::clearMZData()
{
	if (drawStatus == DrawStatus::noGLMesh)
	{
		return;
	}
	drawStatus = DrawStatus::noData;

	if (mzdata != NULL)
	{
		hasMzData = false;
		delete mzdata;
		mzdata = NULL;
	}

	 
}

static std::mutex s_lock;
const std::vector<byte> Tile::serialiseData(int thread_id)
{
	

	s_lock.lock();
	if (mzdata == NULL)
		std::cout << " NULL mz\n";

	assert(mzdata != NULL);
	auto ret = mzdata->serialise(thread_id, true);
	 

	s_lock.unlock();
	return ret;
}

//This must only be called in the same thread as the GL drawing
// (hence it is a separate function from getGLMesh)

int numTileGLMeshesSet = 0;
int numTileMeshesDeleted = 0;
GLMesh* Tile::setGLMesh( bool recreate)
{
	if (mesh == NULL)
	{
		return NULL;
	}
	drawStatus = DrawStatus::creatingGLMesh;

	numTileGLMeshesSet++;
	 
	{
		auto standard = new GLMesh(mesh, true);
		auto wire =  new GLMesh(mesh, standard);
 
		// always free the old GPU meshes, whatever recreate is, so they are never leaked
		if (wglMesh != NULL)
			delete wglMesh;
		if (glMesh != NULL)
			delete glMesh;
		wglMesh = wire;
		glMesh = standard;

	}
		drawStatus = DrawStatus::ready;

	delete mesh;

//	numTileMeshesDeleted++;
//	std::cout << numTileMeshesSet << " , " << numTileMeshesDeleted << "  " << numTileMeshesSet - numTileMeshesDeleted << "\n";
	//don't try and delete it again
	mesh = NULL;

	return glMesh;
}


std::mutex bufferLock;

void Tile::deSerialiseData(const std::vector<byte> &buf)
{

	bufferLock.lock();
	//lock / unlock is probably no longer necessary
	//but if so, won't cause any problems
 
	if (drawStatus == DrawStatus::noMesh)
	{
		bufferLock.unlock();
		return;
	}



	if (mzdata == NULL)
		mzdata = new MZData();
 
	mzdata->deSerialise(buf);
	setGridSize(); // before the state change below, which makes it visible to the main thread

	assert(mesh == NULL);
	hasMzData = true;
	drawStatus = DrawStatus::noMesh;
	bufferLock.unlock();
}

Tile::~Tile()
{
	 
	// GPU meshes are freed on the main (OpenGL) thread before this, never here
		delete mesh;
		if (mzdata != NULL)
			delete mzdata;

	 
	 
}
