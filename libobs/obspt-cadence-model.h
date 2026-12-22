#pragma once

#include <stdint.h>

struct obspt_cadence_state {
	uint32_t output_demand;
	uint64_t configured_interval_ns;
	uint64_t preview_interval_ns;
};

static inline uint64_t obspt_cadence_interval(
	const struct obspt_cadence_state *state)
{
	if (state->output_demand)
		return state->configured_interval_ns;
	return state->preview_interval_ns;
}

static inline void obspt_cadence_output_start(
	struct obspt_cadence_state *state)
{
	++state->output_demand;
}

static inline void obspt_cadence_output_stop(
	struct obspt_cadence_state *state)
{
	if (state->output_demand)
		--state->output_demand;
}
