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
	// the selector never asks for more than this fraction of the tile budget
	static inline double selectBudgetFraction = 0.7;
	// ... nor for more than this many tiles for one view (the web version's ceiling is about
	// 1,430 grid tiles plus exact tiles; this value is our choice), so the rest of the budget
	// keeps tiles from earlier views loaded. When it is reached, the least blocky tiles stay coarser.
	static inline int maxSelectedTiles = 2000;
	// when over budget, unload tiles until this fraction of the budget is left
	static inline double evictDownToFraction = 0.9;
	// a tile used within this many frames is never unloaded
	static inline int keepFrames = 30;
	// render distance (web "medium", its desktop default): beyond this many camera distances
	// from the eye, tiles may be blockier by (distance / detailDistance)^2; 0 = full detail everywhere
	static inline double detailDistance = 6;
	// load order favours tiles near this point: centred across, this fraction of the view up from the bottom
	static inline double focusFromBottom = 0.3;
	// tile budget (tiles holding data) = min(RAM GB, tileBudgetMaxGB) * tileBudgetTilesPerGB + tileBudgetMinTiles
	static inline int tileBudgetMinTiles = 2500;
	// measured about 0.15 MB of process memory and 0.06 MB of graphics memory per tile
	// (Angelica, 2026-12-06), so 800 tiles per GB leaves a wide margin
	static inline int tileBudgetTilesPerGB = 800;
	static inline int tileBudgetMaxGB = 12;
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
