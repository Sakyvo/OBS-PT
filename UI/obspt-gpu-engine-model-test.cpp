#include "obspt-gpu-engine-model.hpp"

#include <cmath>
#include <iostream>
#include <limits>

namespace {
int failures = 0;
void Check(bool condition, const char *name)
{
	if (!condition) {
		std::cerr << "FAIL: " << name << '\n';
		++failures;
	}
}
}

int main()
{
	constexpr uint32_t pid = 4321;
	Check(OBSPTGpuEngineInstanceMatchesProcess(
		L"pid_4321_luid_0x00000000_0x0000D3A0_phys_0_eng_0_engtype_3D",
		pid), "matches the current PID token");
	Check(!OBSPTGpuEngineInstanceMatchesProcess(
		L"pid_43210_luid_0x00000000_0x0000D3A0_phys_0_eng_0_engtype_3D",
		pid), "does not match a PID prefix");
	Check(!OBSPTGpuEngineInstanceMatchesProcess(
		L"pid_1234_luid_0x00000000_0x0000D3A0_phys_0_eng_0_engtype_3D",
		pid), "rejects another process");
	Check(!OBSPTGpuEngineInstanceMatchesProcess(
		L"pid_4321_luid_a_phys_0_eng_1_engtype_3D", 432),
	      "rejects a PID that only matches a prefix");

	std::vector<OBSPTGpuEngineSample> samples = {
		{L"pid_4321_luid_a_phys_0_eng_0_engtype_3D", 22.0, true},
		{L"pid_4321_luid_a_phys_0_eng_1_engtype_Copy", 61.5, true},
		{L"pid_4321_luid_b_phys_0_eng_0_engtype_3D", 47.0, true},
		{L"pid_9999_luid_a_phys_0_eng_0_engtype_3D", 99.0, true},
		{L"pid_4321_luid_a_phys_0_eng_2_engtype_Compute", 100.0, false},
	};
	double value = -1.0;
	Check(OBSPTMaximumGpuEngineUtilization(samples, pid, value),
	      "valid current-process samples produce a value");
	Check(value == 61.5, "uses the maximum current-process engine, not sum/system usage");

	samples[1].utilization = 160.0;
	Check(OBSPTMaximumGpuEngineUtilization(samples, pid, value) &&
	      value == 100.0, "clamps utilization to 100 percent");
	Check(OBSPTMaximumGpuEngineUtilization(
		      {{L"pid_4321_luid_a_phys_0_eng_0_engtype_3D", -12.0, true}},
		      pid, value) &&
	      value == 0.0, "clamps utilization to zero");
	samples[1].utilization = std::numeric_limits<double>::quiet_NaN();
	Check(OBSPTMaximumGpuEngineUtilization(samples, pid, value) &&
	      value == 47.0, "ignores non-finite samples");

	std::vector<OBSPTGpuEngineSample> unavailable = {
		{L"pid_9999_luid_a_phys_0_eng_0_engtype_3D", 90.0, true},
		{L"pid_4321_luid_a_phys_0_eng_0_engtype_3D", 50.0, false},
	};
	Check(!OBSPTMaximumGpuEngineUtilization(unavailable, pid, value),
	      "no valid current-process samples report unavailable");
	Check(OBSPTMaximumGpuEngineUtilization(
		      {{L"pid_4321_luid_a_phys_0_eng_0_engtype_3D", 37.0, true},
		       {L"pid_4321_luid_b_phys_0_eng_0_engtype_3D", 0.0, true}},
		      pid, value) &&
	      value == 37.0, "recomputes only the current instance set without stale maxima");
	if (failures)
		std::cerr << failures << " GPU engine model test(s) failed\n";
	else
		std::cout << "ALL GPU ENGINE MODEL TESTS PASSED\n";
	return failures ? 1 : 0;
}
