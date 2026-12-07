#pragma once

#include "MZData.h"
class MZLoader
{
public:
	MZLoader();
	virtual ~MZLoader()=0;
	virtual MZData* loadData() = 0; 
	size_t getFileSize();
	double getProgress();
protected:
	// A section of the file is handed to a builder thread when it reaches either limit, so
	// memory during conversion is about (threads + 1) sections whatever the points per scan.
	// (Profile data has tens of thousands of points per scan: 2,970 scans of the HeLa
	// profile mzML were about 70 M points, and conversion peaked at 2-3 GB.)
	const int linesPerChunk = 990*3;
	const int pointsPerChunk = 20 * 1000 * 1000;


	SignalMz insertZeros(const std::vector<mzFloat> &mz, const std::vector<signalFloat> &sig);
	void addScan();
	MZData  *result = NULL;
	lcFloat lcTime = 0;

	std::vector<mzFloat> mzData;
	std::vector<signalFloat> intensityData;
	MZScan *last_line = NULL;
	int lcount = 0;

};

