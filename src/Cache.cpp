#include "gl3w/gl3w.h"    // Initialize with gl3wInit()

#include <chrono>
#include <thread>
#include <array>
#include <iostream>
#include <thread>
#include <random>
#include <time.h>
#include <thread>
#include <fstream>
#include <atomic>
#include <unordered_set>
#include "shader.hpp"
#include "texture.hpp"
#include "Structs.h"
#include "Mesh.h"
#include "Landscape.h"
#include "Tile.h"
#include "GLMesh.h"
#include "MZLoader.h"
#include "MzmlLoader.h"
#include "RawLoader.h"
 #include "Utils.h"
#include <sstream>
#include <iomanip>
// #include <GL/gl3w.h>    
#include <cmath>
#include "glm/glm.hpp"
#include "glm/gtc/matrix_transform.hpp"
#include "glm/gtx/transform.hpp" // after <glm/glm.hpp>

#include "SampleLoader.h"
#include "Camera.h"
#include "Error.h"
#include "Zip.h"
#include "LCHttp.h"
#include "Annotations.h"
#include "Cache.h"
#include "Builder.h"
#include "Render.h"
bool Cache::makeMetaFile = false;

int Cache::queueSize = 0;

std::fstream Cache::metaFile;

std::string sanity_string = "lcms.file.0x34012c";

std::streamoff  Cache::cachePosition = 0;
#if TOC_VERSION
std::string Cache::cacheFileEnding = ".tocms";
#else
std::string Cache::cacheFileEnding = ".lcms";
#endif
std::fstream Cache::cacheFile;
std::streamoff  Cache::cacheFileSize = 0;
bool Cache::cacheCacheFile = false;
bool Cache::loadFromURL = false;
bool Cache::compressData = true;
std::mutex Cache::meshLock;
std::mutex Cache::cacheLock;

std::vector<byte> Cache::dataCache;

std::atomic<bool> Cache::processQueue{ true };
std::mutex Cache::loadmtx;
std::condition_variable Cache::loadcv;
std::vector<Tile*> Cache::loadQueue;
Tile* Cache::loadingTile = NULL;
std::mutex Cache::loadQueueLock;
int Cache::make_tiles = 0;
int Cache::made_tiles = 0;


std::mutex Cache::makeQueueLock;
std::condition_variable Cache::makecv;


std::queue<Tile*> Cache::makeQueue;

bool Cache::cancelling = false;
bool Cache::loadQueueEnded = false;
bool Cache::makeQueueEnded = false;


void Cache::insertHeaderSpace(std::fstream &outFile)
{
	std::vector<char> empty(cacheHeaderSize);
	for (int i = 0; i < cacheHeaderSize; i++)
		empty[i] = -1;
	outFile.write(&empty[0], empty.size());
}



void Cache::setupCache(std::string inputFileName, bool newFile)
{
	std::string fileName = inputFileName;
	if (newFile)
		fileName = inputFileName + cacheFileEnding;

	std::cout << " load cache " << inputFileName << "\n";

	for (int i = 1; i < 10; i++)
	{
		auto flags = std::ios::in | std::ios::out | std::ios::binary | std::ios::trunc;
		if (newFile == false)
			flags = std::ios::in | std::ios::binary;
		fileName = convertFilename(fileName);


		cacheFile.open(fileName, flags);
		if (cacheFile.is_open())
		{
			std::cout << "Cache file opened " << fileName << "\n";
			cacheFile.seekp(0);
			cachePosition = 0;
			if (newFile)
			{
				//write some space at the beginning,  which will be used for some headers
				cachePosition = cacheHeaderSize;
				insertHeaderSpace(cacheFile);


			}
			return;
		}
		fileName = inputFileName + "_" + std::to_string(i) + cacheFileEnding;
	}
	std::cout << "Error - cache file could not be opened " << fileName << " \n";
	new Error(Error::ErrorType::file, "lcms file " + fileName + " could not be opened");

}



inline std::vector<byte> Cache::getDataFromFile(DataSource d)
{
	std::vector<byte> empty;


#if 1
	if (loadFromURL)
		return LCHttp::getFromHttp(d);
#endif
	std::lock_guard<std::mutex> lock(cacheLock);


 

	cacheFile.seekg(d.offset);
	std::vector<byte> data(d.compressed_size);
	cacheFile.read((char*)&data[0], d.compressed_size);
	auto readSize = cacheFile.gcount();

	if (readSize != d.compressed_size)
	{
		std::cout << "file read size mismatch \n";
 
		new Error(Error::ErrorType::file, "There was a problem loading data from the "+ cacheFileEnding+" file. \nIit may be invalid, or the disk may be full.\n");

		return empty;

	}

	if (d.compressed_size != d.size)
	{
		std::vector<byte> decompressedData(d.size);

		int length = Zip::UncompressData(&data[0], (int)data.size(), &decompressedData[0], decompressedData.size());
		data = decompressedData;
		//decompress data 
	}


 


	return data;
}

void Cache::loadCache()
{
	//wont work on 32 but, but not called anyway
	cacheLock.lock();
	cacheFile.seekg(0, std::ios::end);
	cacheFileSize = cacheFile.tellg();
	cacheFile.seekg(0, std::ios::beg);
	dataCache.resize(cacheFileSize);
	cacheFile.read((char*)&dataCache[0], cacheFileSize);
	cacheLock.unlock();
	std::cout << " cache loaded \n";
}

std::vector<byte> Cache::getData(DataSource d)
{
	if (cacheCacheFile)
	{

		if (dataCache.size() == 0)
		{
			if (loadQueue.size() == 0)
			{

				std::cout << " make thread \n";

				const auto data = getDataFromFile(d);
				std::thread t1(&loadCache);
				t1.detach();


				return data;
			}
			else
				return getDataFromFile(d);
		}

		cacheFile.seekg(d.offset);
		std::vector<byte> data(d.size);


		if (d.compressed_size != d.size)
		{


			long long length = Zip::UncompressData(&dataCache[d.offset], (int)d.compressed_size, &data[0], (int) d.size);
			assert(length == d.size);
			//decompress data 
		}
		else
		{
			memcpy(&data[0], &dataCache[d.offset], d.size);
		}


		return data;

	}
	return getDataFromFile(d);
}

//note - can Compress the data here (for e.g. internet transfer)
//This could throw an error - e.g., out of disk space

// use ZLIB compression on data

DataSource Cache::putData(const std::vector<byte> & data)
{
	cacheLock.lock();

	cacheFile.seekp(cachePosition);
	size_t  size = data.size();
	size_t comp_size = size;
	if (makeMetaFile)
	{
		// if I am making a metafile, I am going to compress this data
		// if it doesn't compress, I just write it as-is
		// the size == compressed size indicates that it is not compressed
		int bufferSize = Zip::GetMaxCompressedLen(data.size());
		std::vector<byte> compressed_buffer;
		compressed_buffer.resize(bufferSize);
		comp_size = Zip::CompressData(&data[0], data.size(), &compressed_buffer[0], bufferSize);
		if (comp_size < size)
		{
			cacheFile.write((char*)&compressed_buffer[0], comp_size);
		}
		else
		{
			comp_size = size;
			cacheFile.write((char*)&data[0], size);
		}

		//	std::cout << " was " << data.size() << " now " << len << "  " << (len*100.0 / data.size()) << "\n";
	}
	else
	{
		if (cacheFile.write((char*)&data[0], size))
		{

		}
		else
		{		 std::cout << " error writing " << size << " to cache "    << "\n";

			 new Error(Error::ErrorType::file, "Could not write to disk.  ");
		}
	}
	 	DataSource d;
	d.sourceIndex = 0;
	d.offset = cachePosition;
	d.size = size;
	d.compressed_size = comp_size;

	cachePosition += comp_size;
	cacheLock.unlock();
	return d;
}




void Cache::processLoadQueue()
{
	std::unique_lock<std::mutex> lck(loadmtx);
	loadQueueEnded = false;

	while (processQueue)
	{
		// loadQueue is only read under loadQueueLock. lck (loadmtx) is held from here until the
		// wait, so setLoadRequests cannot notify between this check and the wait.
		loadQueueLock.lock();
		if (loadQueue.empty())
		{
			queueSize = 0;
			loadQueueLock.unlock();
			loadcv.wait(lck);
			continue;
		}

		// setLoadRequests keeps the queue sorted: the last tile has the highest priority
		queueSize = (int)loadQueue.size();
		Tile* tile = loadQueue.back();
		loadQueue.pop_back();
		loadingTile = tile;
		loadQueueLock.unlock();

		// loadmtx is released while reading, so the main thread never waits for a read
		lck.unlock();
		loadTile(tile);
		lck.lock();

		loadQueueLock.lock();
		loadingTile = NULL;
		loadQueueLock.unlock();
	}
	loadQueueEnded = true;

}

// Reads one tile's data from the cache file (load thread).
void Cache::loadTile(Tile* tile)
{
	// only the main thread's request (loadingData) is acted on
	if (tile->drawStatus != DrawStatus::loadingData)
		return;

	DataSource d = tile->getSource();
	if (d.size <= 0)
	{
		// nothing stored for this tile: it can never be drawn
		tile->drawStatus = DrawStatus::empty;
		return;
	}

	auto data = getData(d);
	if (data.size() != d.size)
	{
		//we had an error, so stick it back in the queue
		//if it's an http error, there should be some delay
		std::cout << " size mismatch " << data.size() << " , " << d.size << "\n";

		std::lock_guard<std::mutex> g(loadQueueLock);
		loadQueue.insert(loadQueue.begin(), tile); // lowest priority
		return;
	}
	tile->deSerialiseData(data);
}

// Main thread, once a frame: the tiles to load, highest priority first, all in state
// loadingData. They replace the queue. A queued tile that is no longer wanted goes back to
// noData (only if still loadingData). The tile being read now is neither queued nor touched.
void Cache::setLoadRequests(const std::vector<Tile*>& requests)
{
	{
		std::lock_guard<std::mutex> g(loadQueueLock);
		std::unordered_set<Tile*> wanted(requests.begin(), requests.end());
		for (Tile* t : loadQueue)
		{
			if (wanted.count(t) == 0)
			{
				DrawStatus expected = DrawStatus::loadingData;
				t->drawStatus.compare_exchange_strong(expected, DrawStatus::noData);
			}
		}
		// stored lowest priority first, so the load thread takes the last one in O(1)
		loadQueue.assign(requests.rbegin(), requests.rend());
		if (loadingTile != NULL)
			loadQueue.erase(std::remove(loadQueue.begin(), loadQueue.end(), loadingTile), loadQueue.end());
		if (loadQueue.empty())
			return;
	}
	// Taking loadmtx waits until the load thread is waiting or reading, so the notify
	// below cannot fall in the gap after it saw an empty queue.
	{ std::lock_guard<std::mutex> g(loadmtx); }
	loadcv.notify_all();
}


void Cache::closeCache()
{
	// Called when closing the program and by Builder after a failed load:
	// stops the load and mesh threads, empties the queues and closes the file.

	processQueue = false;
	loadcv.notify_all();
	makecv.notify_all();

	int count = 0;
	// wait until both threads have ended
	while (!(Cache::loadQueueEnded && Cache::makeQueueEnded))
	{
		std::this_thread::sleep_for(std::chrono::milliseconds(10));

		// 1 second is more than long enough
		if (++count > 100)
		{
			std::cout << "Not waiting for cache queue to end \n";
			break;
		}
	}


 
	std::queue<Tile *>().swap(makeQueue);
	loadQueue.clear();
	cachePosition = 0;
	cacheFile.close();
}

void Cache::processmakeQueueFG()
{


	makeQueueLock.lock();
	while (!makeQueue.empty())
	{
	
		Tile* tile = makeQueue.front();

		makeQueue.pop();


		tile->owner->makeMeshProcess(tile);
	}
	makeQueueLock.unlock();
 
}


void Cache::processmakeQueue()
{
	makeQueueEnded = false;

	while (processQueue)
	{
		Tile* tile;
		{
			// sleep until makeMeshStandard adds a tile or closeCache stops the queue
			std::unique_lock<std::mutex> lk(makeQueueLock);
			makecv.wait(lk, [] { return !makeQueue.empty() || !processQueue; });
			if (!processQueue)
				break;
			tile = makeQueue.front();
			makeQueue.pop();
		}

		tile->owner->makeMeshProcess(tile);
	}

	makeQueueEnded = true;
}



void Cache::makeMeshStandard(Tile* tile)
{
	std::lock_guard<std::mutex> lock(makeQueueLock);

  
	makeQueue.push(tile);
	makecv.notify_one();
}





void Cache::saveMetaData(Landscape *l, std::string inputFileName, std::string url)
{
	// l->addTile(tile);

	std::string fileName = inputFileName + cacheFileEnding;
	auto flags = std::ios::in | std::ios::out | std::ios::binary;
	fileName = convertFilename(fileName);
	metaFile.open(fileName, flags);
	if (metaFile.is_open() == false)

	{
		new Error(Error::ErrorType::file, "File " + fileName + " could not be opened");

		std::cout << "Error - meta file could not be opened " << fileName << "\n";
		return;
	}

	metaFile.seekg(0, std::ios::end);

	auto position = metaFile.tellg();
	std::cout << " write at position " << position << "\n";


	metaFile.seekp(position, std::ios::beg);
	auto data = l->serialiseData();
	size_t  size = data.size();
	size_t  compressedSize = size;

	std::cout << " writing meta data size " << size << "\n";

	if (url.length() > 1)
	{
		int bufferSize = Zip::GetMaxCompressedLen(data.size());
		std::vector<byte> compressed_buffer;
		compressed_buffer.resize(bufferSize);
		compressedSize = Zip::CompressData(&data[0], data.size(), &compressed_buffer[0], bufferSize);
		std::cout << "compressedSize " << compressedSize << "\n";
		if (compressedSize < size)
		{
			metaFile.write((char*)&compressed_buffer[0], compressedSize);
		}
		else
		{
			compressedSize = size;
			metaFile.write((char*)&data[0], size);
		}

	}
	else
	{

		std::cout << "size " << size << "\n";
		metaFile.write((char*)&data[0], size);
	}

	metaFile.close();

	fileName = convertFilename(fileName);
	metaFile.open(fileName, std::ios::binary | std::ios::out | std::ios::in);
	if (metaFile.is_open() == false)

	{

		new Error(Error::ErrorType::file, "file could not be re-opened");

		std::cout << "Error - meta file could not be re-opened \n";
		return;
	}
	metaFile.seekp(0, std::ios::beg);
	metaFile << Settings::version<<"\n";

	if (url.length() > 1)
	{
		metaFile << "2\n";
		metaFile << url << "\n";
	}
	else
	{
		metaFile << "0\n";
		metaFile << "this\n";
	}

	metaFile << position << "\n";
	metaFile << data.size() << "\n";


	metaFile << compressedSize << "\n";
	metaFile << sanity_string << "\n";
	metaFile.close();





}

 
Landscape* Cache::loadMetaData(std::string fileName)
{

	fileName = convertFilename(fileName);
	std::cout << " Load metadata " << fileName << "\n";


	metaFile.open(fileName, std::ios::in);

	


	std::string ver;
	metaFile >> ver;

 

	if (ver.length() > 10)
	{
 
			reportError("This "+ cacheFileEnding+" file is not valid\nPlease reload from original file.");
			return NULL;
 

	}
	bool supported = false;
	for (const std::string &allv : Globals::supported_versions)
		if (ver == allv)
			supported = true;

	std::cout << " version " << ver << "\n";
	if (!supported)
	{
		reportError("This "+ cacheFileEnding+" file is no longer supported\nPlease reload from original file.");
		return NULL;
	}

	std::string sourceType;
	metaFile >> sourceType;
	if (sourceType == "3")
	{
		std::vector<std::string> script;
		std::string line;
		std::getline(metaFile, line);

		while (!metaFile.eof())
		{
			std::getline(metaFile, line);
			rtrim(line);

			if (line.length() < 2)
				break;
			script.push_back(line);
 
		}

		Globals::script = script;
		metaFile.close();

		return NULL;
		//need to open 
	}

	std::string sourceURL;
	metaFile >> sourceURL;





	long long offset = -1;
	metaFile >> offset;
	std::cout << "offset " << offset  << "\n";
	long long metaSize;
	metaFile >> metaSize;
	long long metaCompressedSize;
	metaFile >> metaCompressedSize;
	std::cout << "metaCompressedSize " << metaCompressedSize << "\n";
	std::string sanity;
	metaFile >> sanity;

	metaFile.close();
	if (sanity != sanity_string)
	{
		new Error(Error::ErrorType::file, "The lcms file is not valid\n"+   fileName );
		return NULL;
	}
	if (offset < 1)
	{
		new Error(Error::ErrorType::file, "The lcms file is not valid\n" +  fileName );
		return NULL;
	}

	if (sourceType == "2")
	{
		LCHttp::loadUrl = sourceURL;
		loadFromURL = true;
		cacheCacheFile = false;
	}


	std::cout << " opening as binary" << ver << "\n";
	metaFile.open(fileName, std::ios::in | std::ios::binary | std::ios::ate);

	long long size = metaCompressedSize;


	std::vector<byte> buffer(size);
	metaFile.seekg(offset, std::ios::beg);

	metaFile.read((char*)&buffer[0], size);
	if (metaCompressedSize < metaSize)
	{
		std::cout << "decompressing" << metaSize << "\n";

		std::vector<byte> de_buffer(metaSize);
		int length = Zip::UncompressData(&buffer[0], metaCompressedSize, &de_buffer[0], metaSize);
		assert(length == metaSize);
		de_buffer.swap(buffer);
	}

	std::cout << "prepare landscape" << metaSize << "\n";

	Landscape* l = new Landscape();

	l->setTexture(Render::Texture[0]);
	std::cout << "deserialise landscape" << metaSize << "\n";

	l->deSerialiseData(buffer,  Builder::viewLod);

	metaFile.close();
	

	std::cout << "mz Range " << l->worldMzRange.min << " - " << l->worldMzRange.max << "\n";
	std::cout << "lc Range " << l->worldLcRange.min << " - " << l->worldLcRange.max << "\n";

	return l;
}

