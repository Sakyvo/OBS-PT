#pragma once

#include <map>

// Pure demand aggregation shared by visible OBS Preview surfaces.
class OBSPTPreviewDemandModel {
public:
	void SetSurface(unsigned long long surfaceId, bool visible,
			double refreshRate);
	unsigned VisibleSurfaceCount() const;
	double PreviewRate(double configuredOutputRate) const;
	void SetVideoOutputActive(bool active);
	bool HasVideoOutput() const;
	double CurrentVideoRate(double configuredOutputRate) const;

private:
	struct SurfaceDemand {
		bool visible = false;
		double refreshRate = 0.0;
	};

	std::map<unsigned long long, SurfaceDemand> surfaces;
	bool videoOutputActive = false;
};
