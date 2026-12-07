#pragma once
#include "Structs.h"
#include "Globals.h"
#include "imgui/imgui.h"
#include <string>
#include <vector>
#include "glm/glm.hpp"


class Settings
{
public:
	//adjusts the amount of detail shown, constant setting
	

#if TOC_VERSION
	static inline float xScale_slider_max = 30;
	static inline float xScale_slider_min = -30;
	static inline float DetailConstant = .0004f;  //was .0005
#else
	static inline float xScale_slider_max = 10;
	static inline float xScale_slider_min = -10;
	static inline float DetailConstant = .0005f;
#endif

	// Tile selection and memory (TileSelect.cpp; values from the web version, Selector.ts / Cache.ts)
	// refine a tile when its largest on-screen cell is more than this / detail pixels (larger = coarser)
	static inline double cellPxAtDetail1 = 24;
	// a tile refined last frame is refined again down to this fraction of the threshold (no flicker)
	static inline double refineHysteresis = 0.8;
	// Memory is budgeted in data points held by loaded tiles (each tile's point count is in the
	// file's index), since memory grows with points, not with the number of tiles.
	// the selector never asks for more than this fraction of the memory budget
	static inline double selectBudgetFraction = 0.7;
	// ... nor for more than this many points for one view, so the rest of the budget keeps
	// tiles from earlier views loaded. When it is reached, the least blocky tiles stay coarser.
	// (A choice: the earlier ceiling of 2,000 tiles at the 3,000-point grid-tile size.)
	static inline double maxSelectedPoints = 6e6;
	// when over budget, unload tiles until this fraction of the budget is left
	static inline double evictDownToFraction = 0.9;
	// a tile used within this many frames is never unloaded
	static inline int keepFrames = 30;
	// render distance (web "medium", its desktop default): beyond this many camera distances
	// from the eye, tiles may be blockier by (distance / detailDistance)^2; 0 = full detail everywhere
	static inline double detailDistance = 6;
	// load order favours tiles near this point: centred across, this fraction of the view up from the bottom
	static inline double focusFromBottom = 0.3;
	// memory budget (points in loaded tiles) = min(RAM, budgetMaxGB) * budgetRamFraction / budgetBytesPerPoint
	// Loaded tiles may use about this fraction of the computer's memory (a choice, 2026-12-07):
	static inline double budgetRamFraction = 0.25;
	// process memory per loaded point: measured 196 (HeLa profile mzML), 259 (Angelica) and
	// 364 (HeLa raw) bytes; graphics memory was 87-140 bytes per point (2026-12-07)
	static inline double budgetBytesPerPoint = 360;
	static inline int budgetMaxGB = 12;
	// A tile's wireframe fades with the on-screen spacing of its grid lines at the tile's centre
	// (as the web version, WIREFRAME_CONFIG): invisible at lineFadeStartPx, full at lineFadeFullPx.
	// Lines closer together than that would darken the picture.
	static inline double lineFadeStartPx = 3;
	static inline double lineFadeFullPx = 8;
	// the wireframe's opacity when fully shown (the earlier C++ cap)
	static inline double lineMaxAlpha = 0.6;
	// GPU meshes are made for new tiles for at most this long per frame (limits frame-time spikes)
	static inline double glMeshMsPerFrame = 8;
	// tiles are unloaded for at most this long per frame (freeing tiles is slow); the rest wait
	// for later frames, so the tile count can stay over the budget for a while
	static inline double unloadMsPerFrame = 2;

	static void setMouse() { 
		if (Settings::mouseSpeed >= 50)
			Globals::mouseSpeed = 1+ (Settings::mouseSpeed-50.0f)/5.0f;
		else
			Globals::mouseSpeed = -0.9f/(Settings::mouseSpeed - 50.0f) + .1f;
		 
		if (Settings::wheelSpeed >= 50)
			Globals::wheelSpeed = 1 + (Settings::wheelSpeed - 50.0f) / 5.0f;
		else
			Globals::wheelSpeed = -0.9f / (Settings::wheelSpeed - 50.0f) + .1f;

		//Globals::wheelSpeed = Globals::wheelSpeed * Globals::wheelSpeed;

	};

	static void setup(int  argc, char ** argv);

	// These are the UI Settings
	static std::string lastFilename;
	static std::string lastAnnotationFilename;
	static std::string autoLoadFile;

	static bool showBaseWireframe;
 	static bool showNumbers;
	static bool addGridLines;
	static float xScale_slider;
	static float yScale_slider;
	static float zScale_slider;
	static bool showInfoPanel;
	static int transformType;
	static float   cubeSize;
	static bool showNearest;
	static int numViewAnnotations;
	static bool mergeIdents;
	static int windowWidth;
	static int windowHeight;
	static bool enableRemoteControl;

 	static float hlFilterSize;
	static bool highlightFilter;
	static float detail;
	static bool displaySides;
	static bool flatLighting;
	static bool experimentalMzml;
	static float drawTarget;
	static bool dragMode;
	static bool expertMode;

	// These are used otherwise as globals
	static std::string version;
	static int maxViewAnnotations;

	static ImVec4 clearColour;
	static std::string loadPath;
	static std::string iniFilePath;
	static std::string logFilePath;
	static std::string iniFileName;
	static std::string logFileName;
	static vec3<float> scale;
	static bool disableCamera;
	static void loadSettings();
	static void saveSettings();
	static std::vector<std::string > transformTypes;
	static float nearPlane;
	static float   farPlane;
	static float baseRemoval;
	static bool remoteCamera;
	static float wheelSpeed;
	static float mouseSpeed;
	static int axisMarker;
	
	static std::string lastCameraString;

	static int colourScheme;
	static bool autoCorrelate;
	static float correlateRatio;
	static float correlateOffset;
	static std::string noiseValue;
	static bool noiseRemoval;
	static bool negativeNoiseRemoval;
	static bool colouredGridLines;
	static float peakScale;
	static std::string xLabel;
	static std::string yLabel;
	static std::string xLabels;
	static std::string yLabels;
	static std::string xLabeld;
	static std::string yLabeld;
	static bool preGridLines;
};
