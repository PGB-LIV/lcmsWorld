#pragma once

#define NOMINMAX

#include "gl3w/gl3w.h"  
#include "GLTextureID.h"
#include "glm/glm.hpp"
#include "Structs.h"
#include "Globals.h"
#include "GLMesh.h"
#include "Utils.h"
#include <mutex>
#include <deque>
#include <set>
#include <map>
#include <chrono>
#include <thread>
#include <atomic>
#include <unordered_set>
#include "TileSelect.h"
class Tile;
class Camera;
#define zOffset .001f
#define cacheHeaderSize 4096
bool compareAlpha(Annotation* a, Annotation* b);

class Landscape
{
	friend Tile;

public:
	Landscape();
	~Landscape();
	void setTexture(GLuint texture) {
		peakTexture = texture;
	}

	long long numDataPoints = 0;
	void setInfo();
	void addTile(Tile* newTile);
	void drawTiles();
	void setDrawCallback(void(*callback)(Tile* tile, const SelClip& clip));
	void setLoadCallback(void(*callback)(const std::vector<Tile*>& requests));
	void setMakeMeshCallback(void(*callback)(Tile* mesh));
	std::vector<Tile*> &getTiles() { return tiles; }
	void updateLandscape(glm::dmat4 matrix);
	void reMake();
	void updateViewport(int x, int y);
	glm::vec2 getViewport() { return viewport; }

	std::vector<Label> &getLabels(unsigned int index) {
		while (index >= labels.size())
		{
			std::vector<Label> a;
			labels.push_back(a);
		}
		return labels[index]; 
	};

	std::vector<Label> &getLabels() { return getLabels(0); };
	void addLabel(unsigned int index, Label label) {
		while (index >= labels.size())
		{
			std::vector<Label> a;
			labels.push_back(a);
		}
		labels[index].push_back(label); }
	void addLabel(Label label) { addLabel(0,label); }
	void clearLabels(int index) { labels[index].clear(); }
	void clearLabels() { for (unsigned int i=0; i < labels.size(); i++)
		clearLabels(i); }
	std::vector<byte> serialiseData();
	void deSerialiseData(std::vector<byte> &buf, int viewLod);

 	Range<mzFloat> worldMzRange = { 3e37f,0 };
	Range<lcFloat> worldLcRange = { 3e37f,0 };
	Range<signalFloat> worldSignalRange = { 3e37f,0 };;

	void updateWorldRange(MZDataInfo info);
	std::deque<Tile*> tileList;
	std::set<Tile*> rebuildQueue;


	void registerTile(Tile* t);
	void reBuild();

	// this could use id and lookup table rather than map
	// value is not used for now anyway; will implement with queue
 
 

 

	void tileDrawn(Tile* tile);
	void addAnnotation(Annotation a);
		void drawAnnotations();
	void drawCubes();
	void readyToDraw(){ readyToDrawFlag = true; }
	GLMesh* makeBaseMesh(GLuint textureId);
	GLMesh* makeBaseQuads(GLuint textureId);
	DataPoint findDataPoint(mzFloat mz, lcFloat lc, signalFloat sig);
	void addMarker(float tx, float ty, float tz, int i, std::string text, float width, float height, float cubeSize, float cubeXSize, float cubeYSize);

	void addMarker(float tx, float ty, float tz, int i, std::string text, float width, float height, float cubeSize = 0);
	void add3dMarker(float tx, float ty, float tz, int i, std::string text, float width, float height, float cubeSize);
	void add3dMarker(float tx, float ty, float tz, int i, std::string text, float width, float height,  float cubeXSize, float cubeYSize);
	std::vector<std::string> getInfo() { 
		std::vector<std::string> infoCopy(info);
		info.clear();

		return infoCopy; };
	void addInfo(std::string infoString) {
		info.push_back(infoString);
	}
	MZDataInfo filter;
	MZDataInfo lastFilter;
	std::vector<float>  getFilterModelSpace();
	Annotation getClosestAnnotation(DataPoint cursor);

	std::vector<Annotation*> &getAnnotationsByName() { return annotationsByName; };
	std::vector<Annotation> &getAnnotations();
	
	void setVisible(int num)
	{
		getAnnotations();
		num = std::min((int) annotations.size(), num);
		if (num == 0)
		{
			for (auto &a : annotations)
			{
				setVisible(&a, false);
			}

		}

		for (int i = 0; i < num; i++)
		{
			setVisible(annotationsBestFirst[i], true, Settings::mergeIdents);
		}

	}

	void setVisible(Annotation* a, bool isVisible, bool range)
	{
		if (!range)
		{
			setVisible(a, isVisible);
			return;
		}
		auto lower = std::lower_bound(annotationsByName.begin(), annotationsByName.end(), a, compareAlpha);
		std::string name = a->text;
		while (!strcasecmp((*lower)->text, name))
		{
			setVisible((*lower), isVisible);

			lower++;


			if (lower >= annotationsByName.end())
				break;
		}
	}

 

	void setVisible(std::string name, bool isVisible, bool range)
	{
	 
		Annotation* temp = new Annotation;
		temp->text = name;
		temp->score = 0;

		auto lower = std::lower_bound(annotationsByName.begin(), annotationsByName.end(), temp, compareAlpha);
 
		delete temp;
		while (!strcasecmp((*lower)->text, name))
		{
			setVisible((*lower), isVisible);

			lower++;


			if (lower >= annotationsByName.end())
				break;
		}
	}
	void scaleAnnotations(double scale_factor)
	{
		for (auto &a : annotations)
		{
 
			a.lc *= (lcFloat) scale_factor;
 
		}

	}
	void setVisible(Annotation* a, bool vis)
	{
		if (vis)
			visibleAnnotations.insert(a);
		else
			visibleAnnotations.erase(a);
		a->isVisible = vis;
	}
	std::set<Annotation*> visibleAnnotations;
	bool hasAnnotations() { return annotationsLoaded; }
	void setAnnotationsLoaded(double scale_factor) { scaleAnnotations(scale_factor); annotationsLoaded = true; setMap(); }
	Camera* getCamera() { return camera; }
	 void updateCamera(float time );
	glm::mat4 getCameraMatrix();
	void addPendingTiles();
	Mesh* makeMesh(Tile *tile);
	Mesh* makeMesh2(Tile *tile);

	float xScale = 0;
	float yScale = 0;
	float zScale = 0;
	worldView viewData;
	void makeMeshProcess(Tile* tile);
	void setMap();

	std::vector<DataPointInfo> findDataPoints(mzFloat mz, lcFloat lc, signalFloat sig);
	void clearAnnotations() { visibleAnnotations.clear();  annotations.clear(); annotationsLoaded = false;
	}

private:
	glm::vec2  get2d(float tx, float ty, float tz);

	GLuint peakTexture;
	const signalFloat peakUV = 0.995f;

	bool scalingValuesSet = false;
	void setScale(Tile* tile);

	Mesh* getJaggedMesh(Tile* tile);
	void drawPinstripes();


	bool insertData(Tile* tile, std::vector<glm::vec3> &vertex_vec, std::vector<glm::vec2> &uv_vec, mzFloat x1, mzFloat x2, lcFloat y1, lcFloat y2, signalFloat z1, signalFloat z2, signalFloat z3, signalFloat z4);

	//takes a vb 
	bool inline insertData(Tile* tile, std::vector<glm::vec3> &vertex_vec, std::vector<glm::vec2> &uv_vec, std::vector<unsigned int> &vb_vec, std::vector<float> &attr_vec, mzFloat x1, mzFloat x2, lcFloat y1, lcFloat y2, signalFloat z1, signalFloat z2, signalFloat z3, signalFloat z4, byte mapVal, int alwaysDraw);

	//reuses points
	bool inline insertData(Tile* tile, std::vector<glm::vec3> &vertex_vec, std::vector<glm::vec2> &uv_vec, std::vector<unsigned int> &vb_vec, std::vector<float> &attr_vec, mzFloat x2, lcFloat y1, lcFloat y2, signalFloat z2, signalFloat z4, unsigned int p1, unsigned int p3, byte mapVal);
	//reuses 3 points
	bool inline insertData(Tile* tile, std::vector<glm::vec3> &vertex_vec, std::vector<glm::vec2> &uv_vec, std::vector<unsigned int> &vb_vec, std::vector<float> &attr_vec, mzFloat x2, lcFloat y2, signalFloat z4, unsigned int p1, unsigned int p3, unsigned int p2, byte mapVal);

	Camera* camera = NULL;
	std::vector<Annotation*> annotationsByName;
	std::vector<Annotation*> annotationsBestFirst;
	std::vector<std::string> info;


	void findDataPointMin(mzFloat mz, lcFloat lc, Tile* tile);

	void checkReBuild();
	// set by a builder thread once all tiles exist and the callbacks are set
	std::atomic<bool> readyToDrawFlag{ false };

	// Tile selection and memory (see TileSelect.h). Main thread only.
	std::vector<SelTile> selTiles;       // index = position in tileList
	std::vector<int> selRoots;           // the top-level tiles
	std::vector<char> selIsRoot;         // per tile: a top-level tile (never unloaded)
	std::vector<Tile*> trackedTiles;     // tiles holding or loading data; their points count against maxPoints
	double maxPoints = 0;                // memory budget in data points, fixed for the session
	int frame = 0;
	SelOutput currentSelection;          // what drawTiles draws
	std::unordered_set<int> prevRefined; // last frame's refined tiles (hysteresis)
	// GPU meshes are made this frame only until this time (Settings::glMeshMsPerFrame)
	std::chrono::steady_clock::time_point glMeshDeadline;
	bool glMeshTimeLeft() { return std::chrono::steady_clock::now() < glMeshDeadline; }
	TimeStamp lastUnloadLog = { 0 };

	void buildSelectIndex();
	void updateSelGrid(Tile* tile);
	double modelMaxHeight();
	SelSettings selectSettings();
	SelInput makeSelectInput();
	SelEye selectEye();
	void prepareUsedTiles(const std::vector<int>& used);
	void requestWantedTiles(const std::vector<SelWanted>& want);
	void trackTile(Tile* tile);
	void unloadOldTiles();
	double trackedPoints();
	bool outsideFilter(Tile* tile);
	float lineAlpha(int idx, const glm::dmat4& eyeFromModel, double pxPerEyeUnit);


	std::vector<byte> serialiseTiles(Tile* tile);

	glm::dmat4 transformMatrix;
	glm::ivec2 viewport;
	void reMake(Tile* tile);

	void(*drawCallback)(Tile* tile, const SelClip& clip) = NULL;
	void(*loadCallback)(const std::vector<Tile*>& requests) = NULL;
	void(*makeMeshCallback)(Tile* tile) = NULL;

	std::vector<std::vector<Label>> labels;

	std::vector<Tile*> tiles;
	std::vector<Tile*> new_tiles;
	std::mutex tileLock;
	inline glm::vec4  transform(glm::vec3 input);

	void addMarkers();
	std::vector< Annotation> annotations;
	bool annotationsLoaded = false;
	int sortedAnnotations = 0;
		
	void addSquare(float tx, float ty, float tz, float size, float sizey, int col);
	void addDSquare(float tx, float ty, float tz, float size, float sizey);
	void appendLine(int ax);
	void appendLiney(int ax);

	
};


