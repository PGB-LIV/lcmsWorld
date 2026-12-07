#include "Landscape.h"
#include "Tile.h"

#include <algorithm>
#include <ctime>
#include <ratio>
#include <chrono>
#include <thread>
#include "Globals.h"
#include "Structs.h"
#include "Camera.h"
#include "SystemSetup.h"
#include "Render.h"
#include <list>
#include <sstream>
#include <iomanip>
#include "glm/glm.hpp"
#include "glm/gtc/matrix_transform.hpp"
#include "glm/gtx/transform.hpp" // after <glm/glm.hpp>
#include "glm/gtc/type_ptr.hpp"

#include "Settings.h"


Landscape::Landscape()
{
	//defines aspect ratio of default view; the first value is the peak height, which the
	//shaders' colour scale also uses (files/vertex.txt, files/macvertex.txt: keep them equal)
#if TOC_VERSION
	viewData = { 7000,40000*4,40000 };
#else
	viewData = { 7000,40000 * 16/9,40000 };
#endif
 
	// The memory budget, in data points held by loaded tiles, never changes during the session.
	double gb = std::min(System::systemMemory, (double)Settings::budgetMaxGB);
	maxPoints = gb * 1024 * 1024 * 1024 * Settings::budgetRamFraction / Settings::budgetBytesPerPoint;
 	std::cout << "memory budget " << maxPoints / 1e6 << " M points for " << gb << " GB\n";
	Range<mzFloat> t1;
	t1.min = mzFloat_max;
	t1.max = mzFloat_min;
	Range<lcFloat> t2;
	t2.min = lcFloat_max;
	t2.max = lcFloat_min;

	Range<signalFloat> t3;
	t3.min = signalFloat_max;
	t3.max = signalFloat_min;
 

	MZDataInfo defaultFilter = { worldMzRange,worldLcRange,worldSignalRange,0 };
	filter = defaultFilter;
	sortedAnnotations = 0;
}

void Landscape::updateWorldRange(MZDataInfo info)
{
 
	
	worldMzRange.min = std::min(worldMzRange.min, info.mzRange.min);
	worldMzRange.max = std::max(worldMzRange.max, info.mzRange.max);

 
	worldLcRange.min = std::min(worldLcRange.min, info.lcRange.min);
	worldLcRange.max = std::max(worldLcRange.max, info.lcRange.max);


	worldSignalRange.min = std::min(worldSignalRange.min, info.signalRange.min);
	worldSignalRange.max = std::max(worldSignalRange.max, info.signalRange.max);
	MZDataInfo defaultFilter = { worldMzRange,worldLcRange,worldSignalRange,0 };
	filter = defaultFilter;

}

 
static std::mutex annotationsLock;

void Landscape::addAnnotation(Annotation a) {
	

	if (a.shortText.length() < 1)
		a.shortText = a.text;

	if (a.shortText.length() > 60)
		a.shortText = a.shortText.substr(0, 60);

	std::lock_guard<std::mutex> guard(annotationsLock);


	annotations.push_back(a);

}


static std::mutex rebuildLock;

//todo - check that this actually gets cleared
void Landscape::checkReBuild()
{
	
	if (!(filter == lastFilter))
	{
		lastFilter = filter;
		//todo - don't rebuild the wireframe, just the quads
		// Render::rebuildWireframe();
	}
	std::lock_guard<std::mutex> guard(rebuildLock);


	std::list<Tile*> remove;

	
	
		for (auto tile : rebuildQueue)
		{
			if (tile->drawStatus == DrawStatus::ready)
			{
				tile->clearMesh(true);
				remove.push_back(tile);
			}
			if (tile->drawStatus == DrawStatus::noData)
				remove.push_back(tile);

		}
	
		for (auto tile : remove)
		{
			rebuildQueue.erase(tile);

		}

	
}

void Landscape::reBuild()
{
	std::lock_guard<std::mutex> guard(rebuildLock);


	Render::rebuildWireframe();

	for (auto tile : tileList)
	{

#if 1
		//will try to leave the gl mesh in place
		if (tile->drawStatus == DrawStatus::ready)
			tile->clearMesh(true);
		else
		{
			if (tile->drawStatus != DrawStatus::noData)
			rebuildQueue.insert(tile);
		}
#else
		if (tile->drawStatus == DrawStatus::ready)
			tile->clearGLMesh(false);
		if (tile->drawStatus == DrawStatus::noGLMesh)
			tile->clearMesh(false);
#endif

	}

}
void Landscape::reMake(Tile* tile)
{
 //This can ONLY be used if we are loading on the fly
	return;

	tile->updateWorldRange();
	tile->clearGLMesh();
	tile->clearMesh();

	for (auto child : tile->getChildren())
		reMake(child);

}

void Landscape::reMake()
{
	for (auto tile : tiles)
		reMake(tile);
}

void Landscape::updateCamera(float time)
{
	if (camera == NULL)
		return;

	camera->updateCamera(time);
 }

glm::mat4 Landscape::getCameraMatrix()
{
	if (camera == NULL)
		return glm::mat4(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1);
	return camera->getViewMatrix();
}


Annotation Landscape::getClosestAnnotation(DataPoint cursor)
{
	Annotation closest;
	float mzSearch = 2.0f;
	float lcSearch = 5.0f;

	std::lock_guard<std::mutex> guard(annotationsLock);


	closest.mz = -10;
	if (annotations.size() == 0)
	{
 
		return closest;
	}

 	float dist = (mzSearch*mzSearch)+ (lcSearch*lcSearch);

	Annotation find;
	find.mz = cursor.mz - mzSearch;
	find.lc = cursor.lc;
 
	auto low = std::lower_bound(annotations.begin(), annotations.end(), find);
 
	while (low < annotations.end())
	{
		auto a = *low;

		float dx = cursor.mz - a.mz;
		dx *= dx;
		
		float dy = cursor.lc - a.lc;
		dy *= dy;
		
		if (dx < mzSearch*mzSearch)
		if (dx + dy < dist)
		{
 
			closest = a;
			dist = dx + dy;

		}

		if (low->mz > cursor.mz + mzSearch)
			break;
		low++;
	}
 
 
	return closest;
}
 
void  Landscape::drawAnnotations()
{
	int max_annotations = 999;

	std::lock_guard<std::mutex> guard(annotationsLock);

	int i = 0;
	for (auto ap : visibleAnnotations)
	{
		auto a = *ap;
		addMarker((float) a.mz, (float) a.lc,0, 2, a.shortText,a.width,a.height, Settings::cubeSize);
		a.isVisible = true;
		if (i++ > max_annotations)
			break;
	}
}


glm::vec2  Landscape::get2d(float tx, float ty, float tz)
{


	glm::vec4  mid = transform({ tx,ty,tz });

 


	glm::vec2 ret = glm::vec2(-100, -100);

	auto m = transformMatrix * mid;
	m = m / (m.w);

	if (m.z < 1)
		if (m.z > 0.0001)
			if (std::abs(m.x) < 1.1)
				if (std::abs(m.y) < 1.1)
				{
					int label_x = (int)(((m.x + 1) * viewport.x / 2)  );


					int label_y = (int)(((-m.y + 1) * viewport.y / 2)  );
 

					ret = glm::vec2(label_x, label_y);

				}
	return ret;

}


DataPoint get3dPos(glm::vec3 cursor3d, Landscape*l)
{
float posX, posY, posZ;

float maxZ = .9999999999f;
float minZ = .6f;
DataPoint cursorPoint;
auto vp = l->getViewport();

int lp = 0;
std::cout << " lc get3d called\n";


do
{



	glm::vec4 vp4 = glm::vec4(0.0, 0.0, (GLdouble)vp.x, (GLdouble)vp.y);
	float zScale = Settings::scale.z;


	auto 	sm = glm::scale(glm::vec3(Settings::scale.x, zScale, Settings::scale.y));

	auto xyz = glm::unProject(cursor3d, sm, Render::ProjectionMatrix * Render::ViewMatrix, vp4);

	posX = xyz.x;
	posY = xyz.z;
	posX /= l->xScale;
	posX += (l->worldMzRange.min + l->worldMzRange.max) / 2;

	//if (Globals::neg_y)
//		posY = -posY;


	posY /= l->yScale;
	posY += (l->worldLcRange.min + l->worldLcRange.max) / 2;
//	posY += (l->worldSignalRange.min + l->worldSignalRange.max) / 2;

	posZ = xyz.y;
	posZ /= l->zScale;
	posZ += (l->worldLcRange.min + l->worldLcRange.max) / 2;
	//posZ += (l->worldSignalRange.min + l->worldSignalRange.max) / 2;
	//std::cout << posX << " , " << posY << " , " << posZ << "\n";

	cursorPoint.mz = posX;
	cursorPoint.lc = posY;
	cursorPoint.signal = posZ;


	if (cursorPoint.signal < 0)
	{
		maxZ = cursor3d.z;
		cursor3d.z = (cursor3d.z + minZ) / 2;
	}

	else
	{
		minZ = cursor3d.z;
		cursor3d.z = (cursor3d.z + maxZ) / 2;
	}

	//move closer to the camera if getting a -ve signal position
	lp++;

 } while ( ((cursorPoint.signal < 0) || (cursorPoint.signal > 100)) && (lp < 32));


return cursorPoint;


}


 
void Landscape::addMarkers()
{

	Camera* c =getCamera();
	auto centre_mz = c->currentTarget.mz;
	auto centre_lc = c->currentTarget.lc;
 

	auto dist = c->distance;

	//how many there are depends on how far from the camera
	int xs = (int) ((worldMzRange.max - worldMzRange.min) / dist ) * 2 ;

	int ys = (int)((worldLcRange.max - worldLcRange.min) / dist ) * 2;
	auto xscale = (worldMzRange.max - worldMzRange.min);

 
	auto yscale = (worldLcRange.max - worldLcRange.min);
 

	//don't draw too close  together (possible due to perspective)
	float screen_gap = 20;
	float screen_size = Globals::windowWidthActive;
	//move it slightly so that it doesn't cover the centre of the screen
//	glm::vec3 screenpos = glm::vec3(Globals::windowWidthActive *2/5, Settings::windowHeight *3/ 5,1/100000);
	
	glm::vec3 screenpos = glm::vec3(Globals::windowWidthActive * 2 / 5, Settings::windowHeight * 3 / 5, 1000  );

	//auto data = get3dPos(screenpos, this);
	
 

	centre_mz -= xscale* dist * .000001 / Settings::scale.x;
	centre_lc -= yscale* dist * .000005 / Settings::scale.y;

	if (centre_lc < worldLcRange.min)
		centre_lc = worldLcRange.min;
	if (centre_lc > worldLcRange.max)
		centre_lc = worldLcRange.max;

	if (centre_mz < worldMzRange.min)
		centre_mz = worldMzRange.min;
	if (centre_mz > worldMzRange.max)
		centre_mz = worldMzRange.max;
//	centre_lc = data.lc;
//	centre_mz = data.mz;
	//  std::cout << xs << "  " << xscale * 2 << "  " << (xs == xscale * 2) << "\n";
	// std::cout << xscale <<"  " << xs << "\n";

 
	double xsc = xs / xscale ;

	glm::vec2 last_pos = glm::vec2(-100, -100);


	float xranges[] = {.001, .01,.1, .5,1,2,5,10,20,50,100, 200, 400, 1000};
	float yranges[] = {.1, .5,1,2,5,10,20,50,100, 200, 400, 1000 };
//	float yranges[] = { .1, .2, .5,1,2,5,10,20,30,60 };

	 


	auto screen1 = get2d(centre_mz, centre_lc, 0);
	auto screen2 = get2d(centre_mz, centre_lc, 0);



	int u = 0;
	float xrange = 1;
	do
	{
		float ypos = centre_lc;
		xrange = xranges[u];
		float x1 = centre_mz - xrange / 2;
		float x2 = centre_mz + xrange / 2;
		screen1 = get2d(x1, ypos, 0);
		screen2 = get2d(x2, ypos, 0);
		u = u + 1;
		
	} while (glm::distance(screen1, screen2) < (screen_gap*4) && (u < sizeof(xranges)/sizeof(float)));
	
	u = 0;
	float yrange = 1;
	do
	{
		
		yrange = yranges[u];
		float xpos = centre_mz ;
		float y1 = centre_lc - yrange / 2;
		float y2 = centre_lc + yrange / 2;
		
		screen1 = get2d(xpos, y1, 0);
		screen2 = get2d(xpos, y2, 0);
		u = u + 1;

	} while (glm::distance(screen1, screen2) < (screen_gap*2  ) && (u < sizeof(yranges) / sizeof(float)));




	float xstart = centre_mz;
 
	auto centreyp = c->currentTarget.lc;;
	auto centre = get2d(c->currentTarget.mz, centreyp, 0);

 
	{
		float dist = 0.001;


		while (true)

		{
			dist = dist * 2;
			auto screen = get2d(c->currentTarget.mz - dist, centreyp, 0);
			
 
 
			if (screen.x < -99)
				break;

			if (glm::distance(screen, centre) > screen_size  )
				break;
			if (dist > worldMzRange.max)
				break;
		}
 		xstart = xstart - dist;
		if (xstart < worldMzRange.min)
			xstart = worldMzRange.min;
	}

	
	xstart = ((int)(xstart / xrange + 0.5)) * xrange;
	//std::cout << xstart << "   " << xrange << "\n";

	bool drawing = false;
	for (float xpos = xstart; xpos < worldMzRange.max; xpos += xrange)
	{

	 
		float ypos = centre_lc;;

		auto screen = get2d(xpos, ypos, 0);

		
			if (glm::distance(screen, centre) > screen_size)
			{
				if (drawing)
					break;
				continue;
			}


		if (glm::distance(screen, last_pos) < screen_gap * 2)
		{

			continue;
		}
		drawing = true;
		last_pos = screen;
		
		std::stringstream stream;
		stream <<  xpos;
		std::string s = stream.str();


		 		std::string text = std::to_string((int)(xpos + .49));
				text = s;

		 
					addMarker(xpos, ypos, 0, 1, text, 30, 15);
		 

	}

 
 
		double ysc = ys / yscale * 400;
 
 
 

	last_pos = glm::vec2(-100, -100);

	float ystart = (float) round(worldLcRange.min);
	ystart = ((int)(ystart / yrange)) * yrange;

	for (float ypos = ystart; ypos < worldLcRange.max; ypos += yrange)
	{

		
		float xpos = centre_mz;
 
 

		auto screen = get2d(xpos, ypos, 0);
		
		if (glm::distance(screen, last_pos) < screen_gap)
			continue;

		last_pos = screen;

		float yd = (float)(ystart + (yscale * 1) / ys);
		std::stringstream stream;
 
		int dp = 0;
		if (yrange < 1)
			dp = 1;

		stream << std::fixed << std::setprecision(dp) << ypos;
		std::string label = stream.str();

 
			addMarker(xpos, ypos, 0, 0, label, 30, 15);
	 


	}



}


//Cube data
static const GLfloat g_vertex_buffer_data[] = {


-1.0f,-1.0f,-1.0f, // triangle 1 : begin
	-1.0f,-1.0f, 1.0f,
	-1.0f, 1.0f, 1.0f, // triangle 1 : end

		-1.0f,-1.0f,-1.0f,
	-1.0f, 1.0f, 1.0f,
	-1.0f, 1.0f,-1.0f,
	#if 1 // this is the bottom quad

	1.0f, 1.0f,-1.0f, // triangle 2 : begin
	-1.0f,-1.0f,-1.0f,
	-1.0f, 1.0f,-1.0f, // triangle 2 : end
				1.0f, 1.0f,-1.0f,
	1.0f,-1.0f,-1.0f,
	-1.0f,-1.0f,-1.0f,

	#endif
		1.0f,-1.0f, 1.0f,
	-1.0f,-1.0f, 1.0f,
	-1.0f,-1.0f,-1.0f,

	1.0f,-1.0f, 1.0f,
	-1.0f,-1.0f,-1.0f,
	1.0f,-1.0f,-1.0f,


	//ok
	1.0f, 1.0f, 1.0f,
1.0f, 1.0f, -1.0f,
-1.0f, 1.0f, -1.0f,

1.0f, 1.0f, 1.0f,
-1.0f, 1.0f, -1.0f,
-1.0f, 1.0f, 1.0f,


//tf
1.0f, 1.0f, 1.0f,
1.0f, -1.0f, -1.0f,
1.0f, 1.0f, -1.0f,




1.0f, -1.0f, -1.0f,
1.0f, 1.0f, 1.0f,
1.0f, -1.0f, 1.0f,




//tf
-1.0f, 1.0f, 1.0f,
-1.0f, -1.0f, 1.0f,
1.0f, -1.0f, 1.0f,

1.0f, 1.0f, 1.0f,
-1.0f, 1.0f, 1.0f,
1.0f, -1.0f, 1.0f,







};

std::vector<glm::vec3> vertex_vec;
std::vector<glm::vec2> uv_vec;
std::vector < GLMesh *> cubeMarkers;

void Landscape::addDSquare(float tx, float ty, float tz, float size, float sizey)
{

	glm::vec4  mid = transform({ tx,ty,tz });

 

	float u = 0.75f;
	float v = 0.25f;
 
	float xoffs[] = { 0, 1, -1,   0, 2, 1 };
	float yoffs[] = { 1, 0, 0,    1,1, 0 };

	
	for (int i = 0; i < 6; i++)
	{
		int j = i;
		auto x = mid.x + ( xoffs[j])*size;
		auto y = mid.z + yoffs[j] * sizey;
		
		auto z = mid.y ;

 		vertex_vec.push_back(glm::vec3(x, z, y));
		uv_vec.push_back(glm::vec2(u, v));
	 
	}

}

void Landscape::addSquare(float tx, float ty, float tz, float size, float sizey, int col)
{

	glm::vec4  mid = transform({ tx,ty,tz });

	float ucols[] = { .05,.75,.95,.05,.25,.25,.95,.75,             .75,.95,.25,.25, .05, .95, .75, .05 };
	float vcols[] = { .05,.25,.05,.95,.75,.25,.95,.75    ,      .75,.95,.25,.75, .95, .05, .25, .05 };

	if (!Settings::colouredGridLines)
		col = 2;

	float u = ucols[col & 7];
	float v = vcols[col & 7];
	
	

	float xoffs[] = { 0, 1, 0,    0, 1, 1 };
	float yoffs[] = { 1, 0, 0,    1, 1, 0 };


	for (int i = 0; i < 6; i++)
	{
		int j = i;
		auto x = mid.x + xoffs[j] * size;
		auto y = mid.z + yoffs[j] * sizey;

		auto z = mid.y;
	//	if (y > worldLcRange.max)
	//		y = worldLcRange.max;

		vertex_vec.push_back(glm::vec3(x, z, y));
		uv_vec.push_back(glm::vec2(u, v));

	}

}



void Landscape::add3dMarker(float tx, float ty, float tz, int type, std::string text, float width, float height, float cubeSize)
{
 

	tz += 0;
	for (int i = 0; i < sizeof(g_vertex_buffer_data) / sizeof(g_vertex_buffer_data[0]); i += 3)
	{
		float x, y, z;
		if (g_vertex_buffer_data[i+0] < 0)
			x = tx ;
		else
			x = tx + cubeSize / Settings::scale.x *.75;

		if (g_vertex_buffer_data[i + 1] < 0)
			y = ty; //  -cubeSize / Settings::scale.y / 2;
		else
			y = ty + cubeSize / Settings::scale.y;

		if (g_vertex_buffer_data[i + 2] < 0)
			z = tz  ;
		else
			z = tz + cubeSize / Settings::scale.z;


		vertex_vec.push_back(glm::vec3(x, z, y));
		//yellow (type 2)
		float u = 0.25f;
		float v = 0.25f;
		
			 //red
		if (type == 1)
		{
			u = 0.75f;
			v = 0.75f;
		}
 
		if (type == 3)
		{
		 	v = 0.75f;
		}
	 

		uv_vec.push_back(glm::vec2(u, v));

	}


}



void Landscape::add3dMarker(float tx, float ty, float tz, int type, std::string text, float width, float height, float cubeXSize, float cubeYSize)
{
	//this version has specific sizes, so it is definitely not to be centered
	float cubeSize = std::min(cubeXSize, cubeYSize);
	tz += 0;
	for (int i = 0; i < sizeof(g_vertex_buffer_data) / sizeof(g_vertex_buffer_data[0]); i += 3)
	{
		float x, y, z;
		if (g_vertex_buffer_data[i + 0] < 0)
			x = tx;
		else
			x = tx + cubeXSize  ;

		if (g_vertex_buffer_data[i + 1] < 0)
			y = ty; //  -cubeSize / Settings::scale.y / 2;
		else
			y = ty + cubeYSize ;

		if (g_vertex_buffer_data[i + 2] < 0)
			z = tz;
		else
			z = tz + 50 / Settings::scale.z;


		vertex_vec.push_back(glm::vec3(x, z, y));
		//yellow (type 2)
		float u = 0.25f;
		float v = 0.25f;

		//red
		if (type == 1)
		{
			u = 0.75f;
			v = 0.75f;
		}

		if (type == 3)
		{
			v = 0.75f;
		}

		uv_vec.push_back(glm::vec2(u, v));

	}
}

void Landscape::appendLine(int ax)
{
	int steps = 250;



#if TOC_VERSION
	if (camera == NULL)
		return;
#else
	return;
#endif


	float size = viewData.worldSizeMz / steps;
	float sizey = viewData.worldSizeLc / steps;



	float yscale = Settings::correlateRatio;

	if (yscale < 0)
	{
		yscale = -1 / (yscale - 1);
	}
	else
		yscale = yscale + 1;


	auto camtarget = camera->currentTarget;
	auto pos2d = get2d(camtarget.mz, camtarget.lc, 0);


	double ranges[] = { .00001, .0001, 0.01, 0.1, 1, 10,100,1000,10000 };
	double range = 1000;
	int cnt = 0;
	int rangeIndex = 0;
	for (auto r : ranges)
	{
		auto pos2da = get2d(camtarget.mz + r, camtarget.lc, 0);
		auto dist = glm::distance(pos2d, pos2da);



		if (dist > 30)
		{
			range = r;
			rangeIndex = cnt;
			break;
		}
		cnt++;
	}

	{
		static int lastRange = 0;
		static int count = 0;
		count++;
		if (count & 31)
		{
			rangeIndex = lastRange;
			range = ranges[rangeIndex];


		}
		lastRange = rangeIndex;

	}



	float xoff = (worldMzRange.max - worldMzRange.min) * Settings::correlateOffset;


	// goes to *2 just because can start below 0, and it's easier

	double world_ratio = (worldMzRange.max - worldMzRange.min) / (worldLcRange.max - worldLcRange.min);
	yscale *= world_ratio;



	float yoff = (worldMzRange.min - worldLcRange.min);


	if (Settings::autoCorrelate)
		for (int i = -steps; i < steps * 2; i++)
		{
			float x1 = (float)worldMzRange.min + ((worldMzRange.max - worldMzRange.min) / steps) * i;
			float y1 = (float)((worldLcRange.max - worldLcRange.min) / steps) * i;

			float pos = std::min(x1, y1);

			float x = x1 + xoff;
			//	float y = (float)worldLcRange.min + ((worldLcRange.max - worldLcRange.min) / steps) * i * yscale;
			float y = y1 * yscale + worldLcRange.min + yoff;


			if ((x < worldMzRange.min) || x > worldMzRange.max)
				continue;

			if (y > worldLcRange.max)
				break;

			addDSquare(x, y, 0, size * 1, sizey * yscale);



		}



	if (Settings::addGridLines == false)
		return;


	for (int r = 0; r < 2; r++)
	{
		float x = (float)worldMzRange.min;
		steps = 30;
		size = viewData.worldSizeMz / 50000;
		sizey = viewData.worldSizeLc / steps;

		size = range;
		if (size > 400)
			size = 400;

		//	auto pos2d = get2d(camtarget.mz, camtarget.lc, 0);

		x = camtarget.mz - (range * 50);
		x = (int)(x / range);
		x *= range;


		cnt = 0;
		while (x < worldMzRange.max)
		{
			for (float i = 0; i < steps * 2; i++)
			{
				float y = (float)worldLcRange.min + ((worldLcRange.max - worldLcRange.min) / steps) * i;



				auto draw_size_y = sizey;
				if ((y - draw_size_y / 2) >= worldLcRange.max)
					continue;
				if ((y + draw_size_y / 2) >= worldLcRange.max)
				{

					//		draw_size_y = (worldLcRange.max - y)  ;
				}

				//		y = worldLcRange.max;
						//		 	draw_size_y = (worldLcRange.max - y)  *2;

				addSquare(x, y, 0, size * .5, draw_size_y, rangeIndex);



			}
			x += range;
			if (cnt++ > 100)
				break;
		}

		range *= 10;
		rangeIndex++;
	}

}






void Landscape::appendLiney(int ax)
{
	int steps = 250;



#if TOC_VERSION
	if (camera == NULL)
		return;
#else
	return;
#endif


	float sizex = viewData.worldSizeMz / steps;
	float size = viewData.worldSizeLc / steps;



	auto camtarget = camera->currentTarget;
	auto pos2d = get2d(camtarget.mz, camtarget.lc, 0);


	double ranges[] = { .00001, .0001, 0.01, 0.1, 1, 10,100,1000,10000 };
	double range = 1000;
	int cnt = 0;
	int rangeIndex = 0;
	for (auto r : ranges)
	{
		auto pos2da = get2d(camtarget.mz, camtarget.lc + r, 0);
		auto dist = glm::distance(pos2d, pos2da);



		if (dist > 30)
		{
			range = r;
			rangeIndex = cnt;
			break;
		}
		cnt++;
	}


	{
		static int lastRange = 0;
		static int count = 0;
		count++;
		if (count & 31)
		{
			rangeIndex = lastRange;
			range = ranges[rangeIndex];


		}
		lastRange = rangeIndex;

	}

 
 

	for (int r = 0; r < 2; r++)
	{
		float x = (float)worldMzRange.min;
		steps = 30;
 
	 
			sizex = viewData.worldSizeMz / steps;

		size = range;
		if (size > 200)
			size = 200;


		//	auto pos2d = get2d(camtarget.mz, camtarget.lc, 0);

		float y = camtarget.lc - (range * 50);
		y = (int)(y / range);
		y *= range;


		cnt = 0;
		while (y < worldLcRange.max)
		{
			for (float i = 0; i < steps * 2; i++)
			{
				float x = (float)worldMzRange.min + ((worldMzRange.max - worldMzRange.min) / steps) * i;


				auto draw_size_y = sizex;
				if ((x - draw_size_y / 2) >= worldMzRange.max)
					continue;

			addSquare(x, y, 0, sizex, size * .5, rangeIndex);



			}
			y += range;
			if (cnt++ > 100)
				break;
		}

		range *= 10;
		rangeIndex++;
	}

}







void Landscape::drawPinstripes()
{
	// does not need to be separated - maybe if there is a priority change
	return;
 
}


void Landscape::drawCubes()
{
	static GLMesh*  cubeMesh = NULL;
 

	//this regenerates the meshes list every frame
 
 

	if (cubeMesh != NULL)
	{
		delete cubeMesh;
		cubeMesh = NULL;

	}

	
 	appendLine(0);
	if (Settings::preGridLines)
		appendLiney(1);

	if ((cubeMesh == NULL) && vertex_vec.size() > 0)
	{
 
	

		Mesh* newMesh = new Mesh(vertex_vec, uv_vec);
		cubeMesh = new GLMesh(newMesh, false);
		delete newMesh;
	}

	if (cubeMesh != NULL)
	{
 
		Render::drawCubeMesh(cubeMesh, 0);
	}
	

	cubeMarkers.clear();
	vertex_vec.clear();
	uv_vec.clear();

}

bool compareAlpha(Annotation* a, Annotation* b) { return (a->text < b->text); }
bool compareScore(Annotation* a, Annotation* b) { return (a->score > b->score); }

std::vector<Annotation> &Landscape::getAnnotations() {
	if (sortedAnnotations != annotations.size())
	{
		annotationsLock.lock();
		std::sort(annotations.begin(), annotations.end());
		annotationsLock.unlock();

		sortedAnnotations = annotations.size();

		annotationsByName.clear();
		annotationsByName.reserve(sortedAnnotations);
		annotationsBestFirst.clear();
		annotationsBestFirst.reserve(sortedAnnotations);
		for (unsigned int i = 0; i < annotations.size(); i++)
		{
			annotations[i].isVisible = false;
			annotationsByName.push_back(&annotations[i]);
			annotationsBestFirst.push_back(&annotations[i]);

		}

 
		std::sort(annotationsByName.begin(), annotationsByName.end(), compareAlpha);
		std::sort(annotationsBestFirst.begin(), annotationsBestFirst.end(), compareScore);

		visibleAnnotations.clear();
	}
	return annotations;
}

void Landscape::setInfo()
{
	addInfo("<b>File Information");

	addInfo(Settings::xLabel);
	addInfo("<c>range:");
	std::string mzr = std::to_string(worldMzRange.min) + " - " + std::to_string(worldMzRange.max);
	if (worldSignalRange.max < 0.1)
		mzr = "  ";

		addInfo(mzr);
		addInfo(Settings::yLabel +" range:");

		if (worldSignalRange.max < 0.1)
			addInfo("  ");
		else

		addInfo(std::to_string(worldLcRange.min) + " - " + std::to_string(worldLcRange.max));


		std::ostringstream streamObj;
		// Set Fixed -Point Notation
		streamObj << std::scientific << std::setprecision(2) << worldSignalRange.max;

		
 
	addInfo("Max. Intensity : " + streamObj.str());
	
	std::ostringstream streamObj2;
	streamObj2.imbue(std::locale(""));

	streamObj2   << numDataPoints;

	addInfo("Num. points : " + streamObj2.str());
	if (annotations.size() > 0)
	{
		std::ostringstream streamObj2;
		streamObj2.imbue(std::locale(""));

		streamObj2 << annotations.size();
		addInfo("Num. annotations : "   +streamObj2.str());
	}

	addInfo("");

}


void Landscape::addMarker(float tx, float ty, float tz, int i, std::string text, float width, float height, float cubeSize)
{
	
 

		glm::vec4  mid = transform({ tx,ty,tz });

		tz = 0;
		 


		if (cubeSize > 0)
		{
			add3dMarker(mid.x, mid.z, mid.y, i, text, width, height, cubeSize);
			add3dMarker(mid.x, mid.z, mid.y, 3, text, width, height, 10);
		}
 
		auto m = transformMatrix * mid;
 

		m = m / (m.w);

		if (m.z < 1)
			if (m.z > 0.0001)
				if (std::abs(m.x) < 1.1)
					if (std::abs(m.y) < 1.1)
					{
						int label_x = (int)(((m.x + 1)*viewport.x / 2) - (width/2));


						int label_y = (int)(((-m.y + 1)*viewport.y / 2) - (height/2));
				 
						Label label = { label_x,label_y,text,0 };

							addLabel(i+1, label);
					}
	 
}

void Landscape::addMarker(float tx, float ty, float tz, int i, std::string text, float width, float height, float cubeSize, float cubeXSize, float cubeYSize)
{



	glm::vec4  mid = transform({ tx,ty,tz });

	tz = 0;



	if (cubeXSize > 0)
	{
		add3dMarker(mid.x, mid.z, mid.y, i, text, width, height, cubeSize);
		add3dMarker(mid.x, mid.z, mid.y, 3, text, width, height, cubeXSize, cubeYSize);
	}

	auto m = transformMatrix * mid;


	m = m / (m.w);

	if (m.z < 1)
		if (m.z > 0.0001)
			if (std::abs(m.x) < 1.1)
				if (std::abs(m.y) < 1.1)
				{
					int label_x = (int)(((m.x + 1) * viewport.x / 2) - (width / 2));


					int label_y = (int)(((-m.y + 1) * viewport.y / 2) - (height / 2));

					Label label = { label_x,label_y,text,0 };

					addLabel(i + 1, label);
				}

}

std::vector<float>  Landscape::getFilterModelSpace()
{
	glm::vec3 tl = { (float) filter.mzRange.min, (float)filter.lcRange.min,(float)filter.signalRange.min-1 };
	glm::vec3 br = { (float) filter.mzRange.max, (float)filter.lcRange.max,(float)filter.signalRange.min };
	
	auto tlt = transform(tl);
	auto brt = transform(br);

	std::vector<float> result = { tlt.x, brt.x, tlt.z, brt.z, brt.y };
	return result;

}
 

inline glm::vec4  Landscape::transform(glm::vec3 input)
{
	//todo
	//owner dereferencing should be removed, and values cached

	auto y1 = input.y;
	glm::vec4  result;
	y1 -= (float) (worldLcRange.min + worldLcRange.max) / 2;

	y1 *= yScale;




	auto x1 = input.x;
	x1 -= (float)(worldMzRange.min + worldMzRange.max) / 2;
	x1 *= xScale;

	auto z1 = input.z;
	z1 *= zScale;

	// z1 /= Settings::peakScale;


	//then convert them - e.g., function could be logarithmic
	//note it is already normalised into 3d world space, which is current undefined
	z1 = Mesh::convertZ(z1);
	result.x = x1;
	result.z = y1;
	result.y = z1;


	result.w = 1;
	return result;

}



GLMesh* Landscape::makeBaseQuads(GLuint textureId)
{
	

	if (readyToDrawFlag == false)
		return NULL;
	int height = (int) (worldLcRange.max - worldLcRange.min);


	if ((height == 0) || (xScale == 0) )
		return NULL;

	int num_vertices = 6;

	std::vector<glm::vec3> vertex_vec;
	vertex_vec.reserve(num_vertices);

	std::vector<glm::vec2> uv_vec;
	uv_vec.reserve(num_vertices);
	auto mzRange = worldMzRange;
	auto lcRange = worldLcRange;
	
	auto fmzRange = filter.mzRange;
	auto flcRange = filter.lcRange;

	mzFloat x1 = fmzRange.min;
	mzFloat x2 = fmzRange.max;


	x1 -= (mzRange.min + mzRange.max) / 2;
	x2 -= (mzRange.min + mzRange.max) / 2;


	x1 *= (mzFloat)xScale;
	x2 *= (mzFloat)xScale;



	lcFloat y1 = flcRange.min;
	y1 -= (lcRange.min + lcRange.max) / 2;
	y1 *= (mzFloat)yScale;
	lcFloat y2 = flcRange.max;
	y2 -= (lcRange.min + lcRange.max) / 2;
	y2 *= (mzFloat)yScale;


 
 
	float z = 0;
	//points in Z shape
	glm::vec3 p1 = glm::vec3(x1, z, y1);
	glm::vec3 p2 = glm::vec3(x2, z, y1);
	glm::vec3 p3 = glm::vec3(x2, z, y2);
	glm::vec3 p4 = glm::vec3(x1, z, y2);

	vertex_vec.push_back(p1);
	vertex_vec.push_back(p2);
	vertex_vec.push_back(p3);

	vertex_vec.push_back(p1);
	vertex_vec.push_back(p3);
	vertex_vec.push_back(p4);
	


	//uvs
	glm::vec2 c = glm::vec2(0.25, zOffset);
	

	uv_vec.push_back(c);
	uv_vec.push_back(c);
	uv_vec.push_back(c);
	uv_vec.push_back(c);
	uv_vec.push_back(c);
	uv_vec.push_back(c);

	Mesh* mesh = new Mesh(vertex_vec, uv_vec);
	mesh->setTexture(textureId);
	auto wire = new GLMesh(mesh, false);

	delete mesh;
	return wire;
}

GLMesh* Landscape::makeBaseMesh(GLuint textureId)
{
 
	

	if (readyToDrawFlag == false)
		return NULL;

	int width = (int) (filter.mzRange.max - filter.mzRange.min) / 10;



	int height = (int) (filter.lcRange.max - filter.lcRange.min) ;

	
	if (height == 0)
		return NULL;

	//todo - this is not a good way of telling we are ready to draw
	if (xScale == 0)
	return NULL;
	int num_vertices = (width + height) * 2;

	std::vector<glm::vec3> vertex_vec;
	vertex_vec.reserve(num_vertices);

	std::vector<glm::vec2> uv_vec;
	uv_vec.reserve(num_vertices);

	auto mzRange = worldMzRange;
	auto lcRange = worldLcRange;

	auto mzRangef = filter.mzRange;
	auto lcRangef = filter.lcRange;
	float z = 0;

	for (int i = 0; i < height; i++)
	{
		float x1 = (float)mzRangef.min;
		float x2 = (float)mzRangef.max;

		x1 -= (float)(mzRange.min + mzRange.max) / 2;
		x2 -= (float)(mzRange.min + mzRange.max) / 2;
 

		x1 *= (float)xScale;
		x2 *= (float)xScale;
 


		float y = (float)  ((((lcRangef.max - lcRangef.min)*i) / height) + lcRangef.min);
		y -= (float)(lcRange.min + lcRange.max) / 2;

		y *= (float)yScale;
		
 
		
		//points in Z shape
		glm::vec3 p1 = glm::vec3(x1, z, y);
		glm::vec3 p2 = glm::vec3(x2, z, y);

		//push the triangles onto the vertices




		vertex_vec.push_back(p1);
		vertex_vec.push_back(p2);


		//uvs
		glm::vec2 c1 = glm::vec2(0, 0);
		glm::vec2 c2 = glm::vec2(0, 0);

		uv_vec.push_back(c1);
		uv_vec.push_back(c2);
	}

	

	for (int i = 0; i < width; i++)
	{
		float y1 = (float)lcRangef.min;
		float y2 = (float)lcRangef.max;

		y1 -= (float)(lcRange.min + lcRange.max) / 2;
		y2 -= (float)(lcRange.min + lcRange.max) / 2;


		y1 *= (float)yScale;
		y2 *= (float)yScale;



		float x = (((mzRangef.max - mzRangef.min)*i) / width) + mzRangef.min;
		x -= (float)(mzRange.min + mzRange.max) / 2;

		x *= (float)xScale;

 

		//points in Z shape
		glm::vec3 p1 = glm::vec3(x, z, y1);
		glm::vec3 p2 = glm::vec3(x, z, y2);

		//push the triangles onto the vertices




		vertex_vec.push_back(p1);
		vertex_vec.push_back(p2);


		//uvs
		glm::vec2 c1 = glm::vec2(0, 0);
		glm::vec2 c2 = glm::vec2(0, 0);

		uv_vec.push_back(c1);
		uv_vec.push_back(c2);
	}

	assert(vertex_vec.size() == num_vertices);
 
	Mesh* mesh = new Mesh(vertex_vec, uv_vec);
	mesh->setTexture(textureId);
	auto wire = new GLMesh(mesh, false);

	delete mesh;
	return wire;
}

 
inline void Landscape::tileDrawn(Tile* tile)
{
	//is actually being drawn (but may be offscreen)
	tile->beingDrawn();
 
}

void Landscape::updateViewport(int x, int y)
{
	
	viewport.x = x;
	viewport.y = y;
}

void Landscape::addPendingTiles()
{
	if (new_tiles.size() < 1)
		return;
	//  
	//adding new tiles is to buffer to prevent delays due to thread safety

	tileLock.lock();

	for (Tile* newTile : new_tiles)
	{
		tiles.push_back(newTile);
	}
	new_tiles.clear();

	tileLock.unlock();
}


void Landscape::updateLandscape(glm::dmat4 matrix)
{
	transformMatrix = matrix;

	//todo tidy up markers  /vbo etc.
	//markers.clear();

		
	if (Settings::showNumbers)
	if (readyToDrawFlag)
		addMarkers();

	addPendingTiles();

	// nothing to select until a builder thread has finished the tiles and set the callbacks
	if (!readyToDrawFlag || makeMeshCallback == NULL || loadCallback == NULL)
		return;
	// built here, on the main thread, the first frame the tiles are complete
	if (selTiles.size() != tileList.size())
		buildSelectIndex();

	frame++;
	SelInput in = makeSelectInput();
	SelOutput sel = selectTiles(in);

	prepareUsedTiles(sel.used);
	requestWantedTiles(sel.want);
	unloadOldTiles();

	prevRefined = sel.refined;
	currentSelection = std::move(sel);
}

// Builds the selector's copy of the tile tree: one SelTile per tile, in tileList order.
void Landscape::buildSelectIndex()
{
	int n = (int)tileList.size();
	for (int i = 0; i < n; i++)
		tileList[i]->selIndex = i;

	selTiles.assign(n, SelTile());
	selIsRoot.assign(n, 0);
	for (int i = 0; i < n; i++)
	{
		Tile* tile = tileList[i];
		SelTile& s = selTiles[i];
		s.mzMin = tile->mzRange.min;
		s.mzMax = tile->mzRange.max;
		s.rtMin = tile->lcRange.min;
		s.rtMax = tile->lcRange.max;
		for (Tile* child : tile->getChildren())
			s.children.push_back(child->selIndex);
		s.points = tile->getNumDataPoints();
		updateSelGrid(tile);
	}

	selRoots.clear();
	for (Tile* tile : tiles)
	{
		selRoots.push_back(tile->selIndex);
		selIsRoot[tile->selIndex] = 1;
	}
	std::cout << "tile selection index: " << n << " tiles, " << selRoots.size() << " top-level\n";
}

// A tile's grid as the selector sees it: the real grid once its data has been loaded
// (square tiles), otherwise an estimate of sqrt(points) cells along each axis.
void Landscape::updateSelGrid(Tile* tile)
{
	int estimate = (int)std::sqrt((double)std::max(1, tile->getNumDataPoints()));
	SelTile& s = selTiles[tile->selIndex];
	s.gridW = tile->gridW > 0 ? tile->gridW : estimate;
	s.gridH = tile->gridH > 0 ? tile->gridH : estimate;
}

// The highest a peak can reach in model space (before the view's scaling): the vertex
// shader divides heights by peakScale / 100, caps them at the peak height, then applies
// the square-root or log transform (files/vertex.txt).
double Landscape::modelMaxHeight()
{
	double h = transform(glm::vec3(worldMzRange.min, worldLcRange.min, worldSignalRange.max)).y;
	h = h * 100.0 / std::max(1.0f, Settings::peakScale);
	h = std::min(h, (double)viewData.peakHeight);
	if (Settings::transformType == sqrtTransform)
		h = std::sqrt(h + 1);
	if (Settings::transformType == logTransform)
		h = std::log2(h + 1);
	return std::max(h, 0.0);
}

SelSettings Landscape::selectSettings()
{
	return { Settings::cellPxAtDetail1, Settings::refineHysteresis, Settings::selectBudgetFraction,
	         Settings::evictDownToFraction, Settings::keepFrames, Settings::focusFromBottom,
	         Settings::detailDistance };
}

// The camera for the render distance (SelEye). transformMatrix is projection * view * model
// (Render::prepareView); without the projection it takes model space to eye space, so the eye
// is where that maps the origin from, and its column lengths are the per-axis world scales
// (the view is a rotation and translation).
SelEye Landscape::selectEye()
{
	SelEye eye;
	if (camera == NULL)
		return eye; // camDist 0: no render distance
	glm::dmat4 eyeFromModel = glm::inverse(glm::dmat4(Render::FixedProjectionMatrix)) * transformMatrix;
	glm::dvec4 pos = glm::inverse(eyeFromModel) * glm::dvec4(0, 0, 0, 1);
	for (int i = 0; i < 3; i++)
	{
		eye.pos[i] = pos[i] / pos.w;
		eye.worldScale[i] = glm::length(glm::dvec3(eyeFromModel[i]));
	}
	eye.camDist = camera->eyeToTarget;
	return eye;
}

SelInput Landscape::makeSelectInput()
{
	SelInput in;
	in.tiles = &selTiles;
	in.roots = &selRoots;
	// the same model space as Landscape::transform
	in.t = { (worldMzRange.min + worldMzRange.max) / 2.0, (worldLcRange.min + worldLcRange.max) / 2.0,
	         (double)xScale, (double)yScale };
	in.vp = glm::value_ptr(transformMatrix);
	in.viewW = viewport.x;
	in.viewH = viewport.y;
	in.detail = Settings::detail;
	in.maxHeight = modelMaxHeight();
	in.isResident = [this](int idx) { return tileList[idx]->isDrawable(); };
	in.prevRefined = &prevRefined;
	in.budget = { maxPoints, Settings::maxSelectedPoints };
	in.settings = selectSettings();
	in.eye = selectEye();
	return in;
}

// Tiles the picture depends on: keep them, and finish any rebuild after a settings change.
void Landscape::prepareUsedTiles(const std::vector<int>& used)
{
	glMeshDeadline = std::chrono::steady_clock::now()
		+ std::chrono::microseconds((long long)(Settings::glMeshMsPerFrame * 1000));
	for (int idx : used)
	{
		Tile* tile = tileList[idx];
		tile->lastUsedFrame = frame;
		if (tile->drawStatus == DrawStatus::reCreateMesh)
		{
			tile->drawStatus = DrawStatus::reCreatingMesh;
			makeMeshCallback(tile);
		}
		else if (tile->drawStatus == DrawStatus::reCreateGLMesh && glMeshTimeLeft())
		{
			tile->drawStatus = DrawStatus::reCreatingGLMesh;
			tile->setGLMesh(true);
		}
	}
}

// Moves each wanted tile one step towards drawable, highest priority first, and hands
// the tiles to load to the load thread.
void Landscape::requestWantedTiles(const std::vector<SelWanted>& want)
{
	std::vector<SelWanted> sorted = want;
	std::stable_sort(sorted.begin(), sorted.end(),
		[](const SelWanted& a, const SelWanted& b) { return a.priority > b.priority; });

	std::vector<Tile*> loadList; // highest priority first
	for (const SelWanted& w : sorted)
	{
		Tile* tile = tileList[w.idx];
		tile->lastUsedFrame = frame;
		DrawStatus s = tile->drawStatus;
		if (s == DrawStatus::noData)
		{
			tile->drawStatus = DrawStatus::loadingData;
			trackTile(tile);
			loadList.push_back(tile);
		}
		else if (s == DrawStatus::loadingData)
		{
			loadList.push_back(tile); // still wanted: stays in the load queue
		}
		else if (s == DrawStatus::noMesh)
		{
			trackTile(tile); // top-level tiles of a new conversion arrive with data
			updateSelGrid(tile);
			tile->drawStatus = DrawStatus::creatingMesh;
			makeMeshCallback(tile);
		}
		else if (s == DrawStatus::noGLMesh && glMeshTimeLeft())
		{
			tile->drawStatus = DrawStatus::creatingGLMesh;
			tile->setGLMesh();
		}
		// empty: nothing to do; other states: a worker thread is busy with it
	}
	loadCallback(loadList);
}

void Landscape::trackTile(Tile* tile)
{
	if (tile->tracked)
		return;
	tile->tracked = true;
	trackedTiles.push_back(tile);
}

// Points held by tracked tiles (the budget's measure).
double Landscape::trackedPoints()
{
	double points = 0;
	for (Tile* tile : trackedTiles)
		points += tileCost(selTiles[tile->selIndex]);
	return points;
}

// Keeps the points held by tracked tiles within maxPoints (TileSelect chooseEvictions), unloading
// for at most Settings::unloadMsPerFrame a frame. chooseEvictions lists children before their
// parents, so stopping part way never leaves a loaded child under an unloaded parent.
void Landscape::unloadOldTiles()
{
	if (trackedPoints() <= maxPoints)
		return;

	std::vector<CacheEntry> entries;
	entries.reserve(trackedTiles.size());
	for (Tile* tile : trackedTiles)
	{
		DrawStatus s = tile->drawStatus;
		bool workerOwned = s == DrawStatus::loadingData || s == DrawStatus::creatingMesh || s == DrawStatus::reCreatingMesh;
		entries.push_back({ tile->selIndex, tile->lastUsedFrame, selIsRoot[tile->selIndex] != 0, workerOwned });
	}

	int unloaded = 0;
	std::vector<int> evict = chooseEvictions(entries, selTiles, frame, maxPoints, selectSettings());
	// for a limited time: the rest are unloaded in later frames, while still over budget
	auto deadline = std::chrono::steady_clock::now()
		+ std::chrono::microseconds((long long)(Settings::unloadMsPerFrame * 1000));
	for (int idx : evict)
	{
		if (std::chrono::steady_clock::now() >= deadline)
			break;
		Tile* tile = tileList[idx];
		if (tile->unLoad())
		{
			tile->tracked = false;
			unloaded++;
		}
	}
	trackedTiles.erase(std::remove_if(trackedTiles.begin(), trackedTiles.end(),
		[](Tile* t) { return !t->tracked; }), trackedTiles.end());

	// at most one log line a second
	TimeStamp now = Globals::getCurrentTime();
	if (unloaded > 0 && now.time - lastUnloadLog.time > 1e6)
	{
		std::cout << "unloaded " << unloaded << " tiles; in use " << trackedTiles.size() << " tiles, "
			<< trackedPoints() / 1e6 << " of " << maxPoints / 1e6 << " M points\n";
		lastUnloadLog = now;
	}
}

// How visible a tile's wireframe is (0..1), from the on-screen spacing of its grid lines at
// the tile's centre, as the web version does (scene.ts fadeOf): the smaller of the two cell
// sides, measured as if facing the camera. None at Settings::lineFadeStartPx, full at
// Settings::lineFadeFullPx, times Settings::lineMaxAlpha.
float Landscape::lineAlpha(int idx, const glm::dmat4& eyeFromModel, double pxPerEyeUnit)
{
	const SelTile& s = selTiles[idx];
	double mzCentre = (worldMzRange.min + worldMzRange.max) / 2.0;
	double rtCentre = (worldLcRange.min + worldLcRange.max) / 2.0;
	double x0 = (s.mzMin - mzCentre) * xScale, x1 = (s.mzMax - mzCentre) * xScale;
	double z0 = (s.rtMin - rtCentre) * yScale, z1 = (s.rtMax - rtCentre) * yScale;
	double cellX = (x1 - x0) / std::max(1, s.gridW);
	double cellZ = (z1 - z0) / std::max(1, s.gridH);

	// the clip-space w of the centre is its distance in front of the camera
	glm::dvec4 centre = transformMatrix * glm::dvec4((x0 + x1) / 2, 0, (z0 + z1) / 2, 1);
	double w = std::max(centre.w, 1e-4);
	double lenX = glm::length(glm::dvec3(eyeFromModel * glm::dvec4(cellX, 0, 0, 0)));
	double lenZ = glm::length(glm::dvec3(eyeFromModel * glm::dvec4(0, 0, cellZ, 0)));
	double px = std::min(lenX, lenZ) * pxPerEyeUnit / w;

	double span = std::max(1e-3, Settings::lineFadeFullPx - Settings::lineFadeStartPx);
	double fade = std::min(std::max((px - Settings::lineFadeStartPx) / span, 0.0), 1.0);
	return (float)(fade * Settings::lineMaxAlpha);
}

// The user's m/z and time filter: tiles wholly outside it are not drawn.
bool Landscape::outsideFilter(Tile* tile)
{
	return tile->mzRange.max < filter.mzRange.min || tile->mzRange.min > filter.mzRange.max
		|| tile->lcRange.max < filter.lcRange.min || tile->lcRange.min > filter.lcRange.max;
}


void Landscape::drawTiles()
{

	//drawTiles(tiles);
	Globals::setCurrentTime();
#if 1

	if (tiles.size() < 1)
		return;
	if (drawCallback == NULL)
		return;

	checkReBuild();

	// for the wireframe fade (lineAlpha): eye space from model space, and pixels per eye-space
	// unit at distance 1 (transformMatrix is projection * view * model, see Render::prepareView)
	glm::dmat4 projection = Render::FixedProjectionMatrix;
	glm::dmat4 eyeFromModel = glm::inverse(projection) * transformMatrix;
	double pxPerEyeUnit = projection[1][1] * viewport.y / 2;

	// draw what the last selection chose (Landscape::updateLandscape): each tile whole, or
	// clipped where it stands in for a child that is not loaded yet
	for (const SelDraw& item : currentSelection.draw)
	{
		Tile* tile = tileList[item.idx];
		if (!tile->isDrawable() || outsideFilter(tile))
			continue;
		// no wireframe on a tile standing in for a child not loaded yet: its cells are large, so
		// its lines would show fully, only to vanish when the child arrives
		tile->lineAlpha = item.clip.on ? 0.0f : lineAlpha(item.idx, eyeFromModel, pxPerEyeUnit);
		drawCallback(tile, item.clip);
		tileDrawn(tile);
	}

	Render::drawDeferred();
	Render::drawTarget();

	drawPinstripes();


	Render::resetUV();

	drawCubes();

 

	static GLMesh* targetMesh = NULL;


	//this regenerates the meshes list every frame
	//no longer use target

 
	if ((targetMesh == NULL))
	{

		//		
		static const GLfloat g_vertex_buffer_data[] = { 0,0,0,  0,0,1,  1,0,0 , 0,0,1,   1,0,0,  1,0,1 };

		std::vector<glm::vec3> vertex_vec;
		std::vector<glm::vec2> uv_vec;

		for (int i = 0; i < sizeof(g_vertex_buffer_data) / sizeof(g_vertex_buffer_data[0]); i += 3)
		{
			GLfloat x, y, z;
			x = (g_vertex_buffer_data[i + 0] - .5f) * -300;
			y = (g_vertex_buffer_data[i + 1]) * 300;
			z = (g_vertex_buffer_data[i + 2] - .5f) * 300;



			vertex_vec.push_back(glm::vec3(x, y, z));




			uv_vec.push_back(glm::vec2(-g_vertex_buffer_data[i + 0], -g_vertex_buffer_data[i + 2]));
		}


		Mesh* newMesh = new Mesh(vertex_vec, uv_vec);
		targetMesh = new GLMesh(newMesh, false);

		delete newMesh;
	}

	if (targetMesh != NULL)
		Render::drawCubeMeshDirection(targetMesh, 0);

#endif

 }
 
 

std::vector<byte> Landscape::serialiseTiles(Tile* tile)
{
 
	std::vector<byte>  buffer = tile->serialise();
	
 
	auto children = tile->getChildren();
//	std::cout << children.size() << "  ";
	for (auto child : children)
	{
		auto childBuffer = serialiseTiles(child);
		// buffer.insert(buffer.end(), childBuffer.begin(), childBuffer.end());

	}
	return buffer;
}
std::mutex listLock;
void Landscape::registerTile(Tile* t) { 
	listLock.lock();
	tileList.push_back(t);
	listLock.unlock();
}


std::vector<byte> Landscape::serialiseData()
{
	std::vector<byte> buffer;
	int ptr = 0;

	buffer.resize(1024 * 1024 *16);
	
	int ver = 87654321;

	memcpy(&buffer[ptr], &ver, sizeof(ver));
	ptr += sizeof(ver);



 	memcpy(&buffer[ptr], &worldLcRange, sizeof(worldLcRange));
	ptr += sizeof(worldLcRange);

 	memcpy(&buffer[ptr], &worldMzRange, sizeof(worldMzRange));
	ptr += sizeof(worldMzRange);
 	memcpy(&buffer[ptr], &worldSignalRange, sizeof(worldSignalRange));
	ptr += sizeof(worldSignalRange);

	//todo - urgent - fix numTiles - this is only the number of top-level tiles

	int numTiles = (int) tileList.size();
	memcpy(&buffer[ptr], &numTiles, sizeof(numTiles));
	ptr += sizeof(numTiles);

	for (auto tile : tileList)
	{
		ptr += tile->serialise(&buffer[ptr]);
		if (ptr > buffer.size() *3/4)
			buffer.resize(buffer.size()*4/3);
	}
	buffer.resize(ptr);

	camera = new Camera(this);

	return buffer;
}

void tileInfo(Tile* tile, std::string par)
{
	auto mzRange = tile -> mzRange;
	auto lcRange = tile->lcRange;
	par = par + "  " + std::to_string(tile->id) + ". ";

	return;

	std::cout << tile->LOD << " , " << tile->id << " , " << mzRange.min  << "  " << par << "\n";
	for (auto child : tile->getChildren())
	{
		tileInfo(child,par);
		auto mzRange_c = child->mzRange;
		auto lcRange_c = child->lcRange;
		if (lcRange_c.min < lcRange.min)
			std::cout << " error lc min " << tile->id << " , " << child->id << "\n";
		if (lcRange_c.max > lcRange.max)
			std::cout << " error lc max " << tile->id << " , " << child->id << "\n";

		if (mzRange_c.min < mzRange.min)
			std::cout << " error mz min " << tile->id << " , " << child->id << "\n";

		if (mzRange_c.max > mzRange.max)
			std::cout << " error mz max " << tile->id << " , " << child->id << "\n";

	}
	
}
void Landscape::deSerialiseData(std::vector<byte> &buffer, int viewLod)
{
	int ptr = 0;

	int ver = 87654321;

	memcpy(&ver, &buffer[ptr], sizeof(ver));
	ptr += sizeof(ver);

	std::cout << " Landscape ver = " << ver << "\n";

 

 	memcpy( &worldLcRange, &buffer[ptr], sizeof(worldLcRange));
	ptr += sizeof(worldLcRange);

 	memcpy( &worldMzRange, &buffer[ptr], sizeof(worldMzRange));
	ptr += sizeof(worldMzRange);

 	memcpy( &worldSignalRange, &buffer[ptr], sizeof(worldSignalRange));
	ptr += sizeof(worldSignalRange);

	int numTiles = 0;
 	memcpy(&numTiles, &buffer[ptr], sizeof(numTiles));
	ptr += sizeof(numTiles);

	std::cout << " Landscape range = " << worldSignalRange.max << "\n" << std::flush;

	Tile::setBufferSize(numTiles);
	for (int i=0; i < numTiles; i++)
	{
		Tile* tile = new Tile(this);
		int size = tile->deserialise(&buffer[ptr]);
		ptr += size;
 
		tileList.push_back(tile);
		if (tile->LOD == viewLod)
			addTile(tile);
	}
	Tile::setChildren();
	addPendingTiles();

	for (auto tile : tiles)
		tileInfo(tile, "");
	MZDataInfo info = { worldMzRange,worldLcRange,worldSignalRange, 1};
	std::cout << " Landscape range = " << worldSignalRange.max << "\n" << std::flush;

	updateWorldRange( info);
	camera = new Camera(this);

}

void Landscape::addTile(Tile* newTile) { 

	tileLock.lock();

	new_tiles.push_back(newTile); 

	tileLock.unlock();
}



void Landscape::findDataPointMin(mzFloat mz, lcFloat lc, Tile* tile)
{

}


std::vector<DataPointInfo> Landscape::findDataPoints(mzFloat mz, lcFloat lc, signalFloat sig)
{
	std::deque<Tile*> q;
	for (auto tile : tiles)
		q.push_back(tile);

	std::vector<DataPointInfo> found;
	while (q.size() > 0)
	{
		Tile* tile = q.front();
		q.pop_front();
		if (mz >= tile->mzRange.min)
			if (mz <= tile->mzRange.max)
				if (lc >= tile->lcRange.min)
					if (lc >= tile->lcRange.min)
					{
							DataPoint s = { mz,lc, -sig };
							std::vector<DataPointInfo> res = tile->findClosest(s);
							if (tile->type == MZDataType::jagged)
							{

								for (auto f : res)
								{
									if (f.signal >= 0)
										found.push_back(f);
								}
							}
							for (auto child : tile->getChildren())
							{
								if (child->hasData())
									q.push_back(child);

							}
						
					}
	}

	return found;
}

DataPoint Landscape::findDataPoint(mzFloat mz, lcFloat lc, signalFloat sig)
{
 

	std::deque<Tile*> q;
	for (auto tile : tiles)
		q.push_back(tile);

	std::vector<DataPointInfo> found;
	while (q.size() > 0)
	{
		Tile* tile = q.front();
		q.pop_front();
		if (mz >= tile->mzRange.min - .01)
			if (mz <= tile->mzRange.max + .01)
				if (lc >= tile->lcRange.min-.01)
					if (lc <= tile->lcRange.max + .01)
					{
						DataPoint s = { mz,lc, -sig };
						std::vector<DataPointInfo> res = tile->findClosest(s);
						 
						for (auto f : res)
						{
 								if (f.signal >= 0)
									found.push_back(f);
						}
						
						for (auto child : tile->getChildren())
						{
							if (child->hasData())
								q.push_back(child);

						}
					}
		}

	
	if (found.size() == 0)
	{
		DataPoint p = { mz,lc,-1 };
		return p;
	}
	auto best = found[0];
	best.LOD = -1;
	//found contains the closest data point in each tile (that is being drawn)
	//look for one with highest LOD

	double closestDistance = std::numeric_limits<double>::max();
	 
 	DataPoint s = { mz,lc, std::max(sig ,0.0f )};

	for (auto p : found)
	{
//		if (p.LOD >= best.LOD)
		{
			double dx = p.mz - s.mz;
			double dy = p.lc - s.lc;

			dx *= xScale;
			dy *= yScale;

			double dz = p.signal - s.signal; //  (dx*dx) + (dy*dy);
			dz *= zScale;
			dz = Mesh::convertZ((signalFloat) dz);

			dx *= Settings::scale.x;
			dy *= Settings::scale.y;
			dz *= Settings::scale.z;
 
			

			double dist = std::sqrt((dx*dx) + (dy*dy));
			dist = dist * dist +(dz*dz);

			dist /= p.LOD +1;
			if (dist < closestDistance)
			{
				closestDistance = dist;
				best = p;
			}
		}
	}

 
	// std::cout << best.mz << " , " << best.mz2 << "\n";

	// std::cout << dx << " , " << dy << ", " << dz << "\n";
 	DataPoint p = { best.mz,best.lc,best.signal };
	//p.mz2 = best.mz2;
	//p.lc2 = best.lc2;
	while (best.tile != NULL)
	{
		best.tile = best.tile->parent;
	}
	
	

	return p;
	
}



// Must run on the main (OpenGL) thread: it deletes the tiles' GPU meshes.
// Deletes every tile (tileList), not only the top-level ones (tiles).
Landscape::~Landscape()
{
	for (auto tile : tileList)
	{
		delete tile->getGLMesh();
		delete tile->getwGLMesh();
		delete tile;   // ~Tile frees the CPU mesh and MZData
	}
}
void Landscape::setDrawCallback(void(*callback)(Tile* tile, const SelClip& clip))
{
	drawCallback = callback;
}
void Landscape::setMakeMeshCallback(void(*callback)(Tile* mesh))
{
	makeMeshCallback = callback;
}

void Landscape::setLoadCallback(void(*callback)(const std::vector<Tile*>& requests))
{
	loadCallback = callback;
}

