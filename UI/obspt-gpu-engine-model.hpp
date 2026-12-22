#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct OBSPTGpuEngineSample {
	std::wstring instanceName;
	double utilization = 0.0;
	bool valid = false;
};

bool OBSPTGpuEngineInstanceMatchesProcess(const std::wstring &instanceName,
					  uint32_t processId);
bool OBSPTMaximumGpuEngineUtilization(
	const std::vector<OBSPTGpuEngineSample> &samples, uint32_t processId,
	double &utilization);
