#pragma once

#include "obspt-gpu-engine-model.hpp"

#ifdef _WIN32
#include <windows.h>
#include <pdh.h>
#include <pdhmsg.h>
#endif

class OBSPTGpuEngineSampler {
public:
	OBSPTGpuEngineSampler();
	~OBSPTGpuEngineSampler();

	OBSPTGpuEngineSampler(const OBSPTGpuEngineSampler &) = delete;
	OBSPTGpuEngineSampler &operator=(const OBSPTGpuEngineSampler &) = delete;

	bool Sample(double &utilization);

private:
#ifdef _WIN32
	void CloseQuery();
	bool EnsureQuery();

	PDH_HQUERY query = nullptr;
	PDH_HCOUNTER counter = nullptr;
	bool firstSample = true;
#endif
};
