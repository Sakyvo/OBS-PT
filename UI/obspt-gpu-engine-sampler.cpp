#include "obspt-gpu-engine-sampler.hpp"

#ifdef _WIN32
namespace {
constexpr wchar_t GpuEngineCounterPath[] =
	L"\\GPU Engine(*)\\Utilization Percentage";
}

OBSPTGpuEngineSampler::OBSPTGpuEngineSampler() = default;

OBSPTGpuEngineSampler::~OBSPTGpuEngineSampler()
{
	CloseQuery();
}

void OBSPTGpuEngineSampler::CloseQuery()
{
	if (query)
		PdhCloseQuery(query);
	query = nullptr;
	counter = nullptr;
	firstSample = true;
}

bool OBSPTGpuEngineSampler::EnsureQuery()
{
	if (query && counter)
		return true;

	PDH_HQUERY newQuery = nullptr;
	if (PdhOpenQueryW(nullptr, 0, &newQuery) != ERROR_SUCCESS)
		return false;

	PDH_HCOUNTER newCounter = nullptr;
	if (PdhAddEnglishCounterW(newQuery, GpuEngineCounterPath, 0,
				  &newCounter) != ERROR_SUCCESS) {
		PdhCloseQuery(newQuery);
		return false;
	}

	query = newQuery;
	counter = newCounter;
	firstSample = true;
	return true;
}

bool OBSPTGpuEngineSampler::Sample(double &utilization)
{
	if (!EnsureQuery()) {
		CloseQuery();
		return false;
	}

	if (PdhCollectQueryData(query) != ERROR_SUCCESS) {
		CloseQuery();
		return false;
	}
	if (firstSample) {
		firstSample = false;
		return false;
	}

	DWORD bufferBytes = 0;
	DWORD itemCount = 0;
	PDH_STATUS status = PdhGetFormattedCounterArrayW(
		counter, PDH_FMT_DOUBLE, &bufferBytes, &itemCount, nullptr);
	if (status != PDH_MORE_DATA || !bufferBytes) {
		CloseQuery();
		return false;
	}

	std::vector<unsigned char> storage(bufferBytes);
	auto items = reinterpret_cast<PPDH_FMT_COUNTERVALUE_ITEM_W>(
		storage.data());
	status = PdhGetFormattedCounterArrayW(counter, PDH_FMT_DOUBLE,
					      &bufferBytes, &itemCount, items);
	if (status != ERROR_SUCCESS) {
		CloseQuery();
		return false;
	}

	std::vector<OBSPTGpuEngineSample> samples;
	samples.reserve(itemCount);
	for (DWORD i = 0; i < itemCount; ++i) {
		OBSPTGpuEngineSample sample;
		if (items[i].szName)
			sample.instanceName = items[i].szName;
		sample.utilization = items[i].FmtValue.doubleValue;
		sample.valid = items[i].FmtValue.CStatus == PDH_CSTATUS_VALID_DATA ||
			       items[i].FmtValue.CStatus == PDH_CSTATUS_NEW_DATA;
		samples.push_back(std::move(sample));
	}

	return OBSPTMaximumGpuEngineUtilization(samples,
						GetCurrentProcessId(), utilization);
}
#else
OBSPTGpuEngineSampler::OBSPTGpuEngineSampler() = default;
OBSPTGpuEngineSampler::~OBSPTGpuEngineSampler() = default;
bool OBSPTGpuEngineSampler::Sample(double &)
{
	return false;
}
#endif
