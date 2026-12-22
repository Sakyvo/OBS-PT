#include "obspt-preview-demand-model.hpp"
#include "../libobs/obspt-cadence-model.h"

#include <iostream>

namespace {
int failures = 0;

void Check(bool condition, const char *message)
{
	if (condition)
		return;
	std::cerr << "FAIL: " << message << '\n';
	++failures;
}

void TestVisibleSurfacesAggregateToHighestDisplayRate()
{
	OBSPTPreviewDemandModel model;
	model.SetSurface(1, true, 144.0);
	model.SetSurface(2, true, 240.0);
	model.SetSurface(3, true, 60.0);
	Check(model.VisibleSurfaceCount() == 3,
	      "each visible Preview surface is independently counted");
	Check(model.PreviewRate(480.0) == 240.0,
	      "shared Preview cadence uses the highest visible display rate");
	Check(model.PreviewRate(120.0) == 120.0,
	      "Preview rate never exceeds the configured output rate");
}

void TestHiddenAndMinimizedSurfacesDoNotKeepPreviewDemand()
{
	OBSPTPreviewDemandModel model;
	model.SetSurface(4, true, 165.0);
	model.SetSurface(5, true, 240.0);
	model.SetSurface(5, false, 240.0);
	Check(model.VisibleSurfaceCount() == 1,
	      "minimized/hidden Projector is removed without dropping other demand");
	model.SetSurface(4, false, 165.0);
	Check(model.VisibleSurfaceCount() == 0,
	      "no visible surfaces means no Preview demand");
	Check(model.CurrentVideoRate(480.0) == 0.0,
	      "hidden surfaces do not keep an idle Preview cadence");
}

void TestUnknownDisplayRateFallsBackToSixtyAndRepeatedUpdatesAreIdempotent()
{
	OBSPTPreviewDemandModel model;
	model.SetSurface(6, true, 0.0);
	model.SetSurface(6, true, -1.0);
	Check(model.VisibleSurfaceCount() == 1,
	      "repeated visibility update does not duplicate one surface");
	Check(model.PreviewRate(480.0) == 60.0,
	      "unknown display refresh rate falls back to 60 FPS");
	Check(model.PreviewRate(30.0) == 30.0,
	      "fallback cadence remains capped by configured output FPS");
	model.SetSurface(6, false, 0.0);
	Check(model.PreviewRate(480.0) == 0.0,
	      "no visible Preview has no Preview cadence");
	model.SetVideoOutputActive(true);
	Check(model.HasVideoOutput(), "video output demand is independently tracked");
	Check(model.CurrentVideoRate(480.0) == 480.0,
	      "video output restores the configured cadence without a Preview");
	model.SetVideoOutputActive(false);
	Check(model.CurrentVideoRate(480.0) == 0.0,
	      "removing the last output returns to idle without a Preview");
}

void TestOutputDemandRestoresConfiguredCadenceAndCountsOutputs()
{
	obspt_cadence_state state{0, 2083333, 16666666};
	Check(obspt_cadence_interval(&state) == 16666666,
	      "Preview-only cadence uses the display interval");
	obspt_cadence_output_start(&state);
	obspt_cadence_output_start(&state);
	Check(obspt_cadence_interval(&state) == 2083333,
	      "any video output restores configured cadence");
	obspt_cadence_output_stop(&state);
	Check(obspt_cadence_interval(&state) == 2083333,
	      "one of two outputs cannot release the cadence");
	obspt_cadence_output_stop(&state);
	Check(obspt_cadence_interval(&state) == 16666666,
	      "last output release returns to Preview cadence");
	obspt_cadence_output_stop(&state);
}

void TestScreenRefreshChangesUpdateTheCurrentDemand()
{
	OBSPTPreviewDemandModel model;
	model.SetSurface(1, true, 120.0);
	model.SetSurface(1, true, 240.0);
	Check(model.PreviewRate(480.0) == 240.0,
	      "screen refresh change updates an existing surface");
	model.SetSurface(1, true, 0.0);
	Check(model.PreviewRate(480.0) == 60.0,
	      "screen refresh loss selects the fallback rate");
}
}

int main()
{
	TestVisibleSurfacesAggregateToHighestDisplayRate();
	TestHiddenAndMinimizedSurfacesDoNotKeepPreviewDemand();
	TestUnknownDisplayRateFallsBackToSixtyAndRepeatedUpdatesAreIdempotent();
	TestScreenRefreshChangesUpdateTheCurrentDemand();
	TestOutputDemandRestoresConfiguredCadenceAndCountsOutputs();
	if (failures)
		std::cerr << failures << " preview demand model test(s) failed\n";
	else
		std::cout << "Preview demand model tests passed\n";
	return failures ? 1 : 0;
}
