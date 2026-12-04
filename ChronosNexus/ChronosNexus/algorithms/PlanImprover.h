#pragma once

#include "MissionScheduler.h"
#include "../models/Event.h"

class PlanImprover {
public:
    struct ReconstructionWork {
        bool seedInventoryRejected = false;
        size_t trials = 0;
        size_t routeFailures = 0;
        size_t reservationFailures = 0;
    };
    static void reconstructChains(const SchedulingResult& seed, const std::vector<Mission>& missions,
        const std::vector<Spacecraft>& ships, const GalaxyGraph& graph,
        const std::vector<ResourceDemand>& inventory, const RouteWeights& weights,
        size_t trialBudget, const std::function<void(const SchedulingResult&)>& consider,
        size_t targetOffset = 0, const std::vector<Event>& supplyEvents = {},
        ReconstructionWork* work = nullptr);
    static SchedulingResult improve(SchedulingResult plan, const std::vector<Mission>& missions,
        const std::vector<Spacecraft>& ships, const GalaxyGraph& graph,
        const std::vector<ResourceDemand>& inventory, const RouteWeights& weights, double horizon,
        bool benefitAware = false, bool pruneStock = false);
};
