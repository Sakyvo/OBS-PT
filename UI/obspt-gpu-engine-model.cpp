#include "obspt-gpu-engine-model.hpp"

#include <algorithm>
#include <cmath>

bool OBSPTGpuEngineInstanceMatchesProcess(const std::wstring &instanceName,
					  uint32_t processId)
{
	const std::wstring pid = L"pid_" + std::to_wstring(processId) + L"_";
	return instanceName.find(pid) != std::wstring::npos;
}

bool OBSPTMaximumGpuEngineUtilization(
	const std::vector<OBSPTGpuEngineSample> &samples, uint32_t processId,
	double &utilization)
{
	bool found = false;
	double maximum = 0.0;

	for (const auto &sample : samples) {
		if (!sample.valid ||
		    !OBSPTGpuEngineInstanceMatchesProcess(sample.instanceName,
						  processId) ||
		    !std::isfinite(sample.utilization))
			continue;

		maximum = std::max(maximum,
				   std::clamp(sample.utilization, 0.0, 100.0));
		found = true;
	}

	if (found)
		utilization = maximum;
	return found;
}
