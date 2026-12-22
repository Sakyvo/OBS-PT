#include "obspt-preview-demand-model.hpp"

#include <algorithm>

void OBSPTPreviewDemandModel::SetSurface(unsigned long long surfaceId,
					 bool visible, double refreshRate)
{
	if (visible) {
		auto &demand = surfaces[surfaceId];
		demand.visible = true;
		demand.refreshRate = refreshRate;
	} else {
		surfaces.erase(surfaceId);
	}
}

unsigned OBSPTPreviewDemandModel::VisibleSurfaceCount() const
{
	return static_cast<unsigned>(std::count_if(
		surfaces.begin(), surfaces.end(),
		[](const auto &entry) { return entry.second.visible; }));
}

void OBSPTPreviewDemandModel::SetVideoOutputActive(bool active)
{
	videoOutputActive = active;
}

bool OBSPTPreviewDemandModel::HasVideoOutput() const
{
	return videoOutputActive;
}

double OBSPTPreviewDemandModel::CurrentVideoRate(
	double configuredOutputRate) const
{
	return videoOutputActive ? configuredOutputRate
				 : PreviewRate(configuredOutputRate);
}

double OBSPTPreviewDemandModel::PreviewRate(double configuredOutputRate) const
{
	if (!VisibleSurfaceCount())
		return 0.0;

	double rate = 0.0;
	for (const auto &entry : surfaces) {
		const auto &surface = entry.second;
		if (surface.visible && surface.refreshRate > rate)
			rate = surface.refreshRate;
	}
	if (rate <= 0.0)
		rate = 60.0;
	return std::min(rate, configuredOutputRate);
}
