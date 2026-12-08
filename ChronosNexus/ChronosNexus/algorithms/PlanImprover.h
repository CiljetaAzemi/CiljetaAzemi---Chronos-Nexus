#pragma once

#include <unordered_set>

#include "MissionScheduler.h"
#include "../models/Event.h"

class PlanImprover {
public:
    struct ReconstructionWork {
        bool seedInventoryRejected = false;
        size_t trials = 0;
        size_t routeFailures = 0;
        size_t reservationFailures = 0;
        size_t targets = 0, capacity = 0, availability = 0, requirements = 0;
        size_t emptyRoute = 0, emptyFuel = 0, emptyDeadline = 0, inventory = 0;
        size_t branchLimit = 0, chainLimit = 0, trialLimit = 0;
        std::vector<int> attemptedMissions;
    };
    static void reconstructChains(const SchedulingResult& seed, const std::vector<Mission>& missions,
        const std::vector<Spacecraft>& ships, const GalaxyGraph& graph,
        const std::vector<ResourceDemand>& inventory, const RouteWeights& weights,
        size_t trialBudget, const std::function<void(const SchedulingResult&)>& consider,
        size_t targetOffset = 0, const std::vector<Event>& supplyEvents = {},
        ReconstructionWork* work = nullptr, bool allowReplacement = false, bool scalable = false, const std::unordered_set<int>& shortageTargets = {});
    static SchedulingResult improve(SchedulingResult plan, const std::vector<Mission>& missions,
        const std::vector<Spacecraft>& ships, const GalaxyGraph& graph,
        const std::vector<ResourceDemand>& inventory, const RouteWeights& weights, double horizon,
        bool benefitAware = false, bool pruneStock = false);
};
