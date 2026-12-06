#pragma once
#include "Landscape.h"
#include <atomic>
class System
{

public:
	static void setup();
	static Landscape *primary ;
	// A landscape taken out of use by a builder thread. Its tiles hold OpenGL meshes, so it is
	// deleted at the start of the next frame by the main (OpenGL) thread (main.cpp drawLoop).
	static std::atomic<Landscape*> retired;
	static void retirePrimary();
	static void setPrimaryTexture();
	static double frameTime;
 	static int64 loopCount;
	static double systemMemory;

};