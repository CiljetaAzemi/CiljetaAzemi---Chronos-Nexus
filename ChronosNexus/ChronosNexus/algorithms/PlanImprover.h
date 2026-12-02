#pragma once

#include "MissionScheduler.h"

class PlanImprover {
public:
    static void reconstructChains(const SchedulingResult& seed, const std::vector<Mission>& missions,
        const std::vector<Spacecraft>& ships, const GalaxyGraph& graph,
        const std::vector<ResourceDemand>& inventory, const RouteWeights& weights,
        size_t trialBudget, const std::function<void(const SchedulingResult&)>& consider);
    static SchedulingResult improve(SchedulingResult plan, const std::vector<Mission>& missions,
        const std::vector<Spacecraft>& ships, const GalaxyGraph& graph,
        const std::vector<ResourceDemand>& inventory, const RouteWeights& weights, double horizon,
        bool benefitAware = false, bool pruneStock = false);
};
