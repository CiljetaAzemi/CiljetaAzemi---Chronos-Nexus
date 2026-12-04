#pragma once

#include <vector>
#include <functional>
#include <map>
#include <tuple>
#include "../models/Mission.h"
#include "../models/Spacecraft.h"
#include "../graph/GalaxyGraph.h"
#include "Dijkstra.h"
#include "ResourceAllocator.h"

struct FlightEstimate {
    double earliestArrival = 0;
    double expectedArrival = 0;
    double latestArrival = 0;
    double routeReliability = 1;
    double risk = 0;

    static FlightEstimate from(const RouteMetrics& route, double departure, double speed) {
        return {departure + route.minimumTime / speed, departure + route.expectedTime / speed,
            departure + route.time / speed, route.reliability, route.risk};
    }
};

struct ScheduledMission {
    int missionId;
    int spacecraftId;
    double departureTime;
    double arrivalTime;
    double fuelUsed;
    std::vector<int> path;
    std::vector<int> routeIds;
    RouteWeights weights;
    FlightEstimate estimate;
};

struct RepositioningFlight {
    int spacecraftId;
    int origin;
    int destination;
    double departureTime;
    double arrivalDeadline;
    std::vector<int> routeIds;
    RouteWeights weights;
};

struct SchedulingResult {
    std::vector<ScheduledMission> scheduled;
    std::vector<RepositioningFlight> repositioning;
    std::vector<int> rejectedMissionIds;
    int missionsScheduled = 0;
    long long nodesExplored = 0;
    long long candidates = 0;
    std::vector<int> recoveredMissionIds;
    std::unordered_map<int, int> revisedOrigins;
    long long reservationChecks = 0;
    size_t routeCacheHits = 0;
    size_t routeCachePeakEntries = 0;
    size_t routeCachePeakPayloadBytes = 0;
    size_t routeCacheInvalidations = 0;
    int searchTrials = 0;
    int acceptedMoves = 0;
    int locallyRecovered = 0;
    long long searchArcs = 0;
    long long prunedArcs = 0;
    long long constrainedStatesExpanded = 0;
    bool interrupted = false;
};

struct InventoryPlanningInput {
    const std::vector<ResourceDemand>& balances;
    const std::vector<ResourceDemand>& aidNetwork;
    const std::vector<Mission>& aidMissions;
    bool cacheRoutes = true;
};

struct InitialSchedulingProfile {
    bool useWorkspace = false;
    bool pruneRoutes = false;
    size_t carrierPrunes = 0, fuelPrunes = 0, foundQueries = 0, missingQueries = 0;
    size_t stockPrunes = 0;
    long long foundNodes = 0, missingNodes = 0;
    double foundDistance = 0;
    size_t missionsTested = 0, retriesTested = 0, routeCalls = 0, routeHits = 0;
    size_t shipChecks = 0, inventoryChecks = 0, workspaceBytes = 0;
    long long nodes = 0, edges = 0;
    double routeSeconds = 0, inventorySeconds = 0, totalSeconds = 0;
    double localImprovementSeconds = 0;
};

// Scoped to one planning run. Inventory and ship feasibility are always checked again.
struct SchedulingRouteCache {
    using Key = std::tuple<int, int, double, double, double, double, double, double>;
    const GalaxyGraph* graph = nullptr;
    std::uint64_t revision = 0;
    size_t pathBytes = 0;
    std::map<Key, PathResult> paths;
};

class MissionScheduler {
public:
    static SchedulingResult schedule(
        std::vector<Mission> missions,
        std::vector<Spacecraft> spacecraft,
        const GalaxyGraph& galaxy,
        const RouteWeights& weights = {},
        bool earliestArrival = false,
        const std::function<void(size_t)>& progress = {},
        const InventoryPlanningInput* inventory = nullptr,
        bool benefitAware = false,
        const std::function<void(const SchedulingResult&)>& publishPrefix = {},
        InitialSchedulingProfile* profile = nullptr,
        bool preserveOrder = false,
        SchedulingRouteCache* sharedRoutes = nullptr,
        bool directRoutesOnly = false,
        const SchedulingResult* seed = nullptr
    );
    static bool feasible(const Mission& mission, const Spacecraft& ship,
        double departure, const RouteMetrics& route, double& arrival);
    static double serviceValue(const Mission& mission);
    static double bookingValue(const Mission& mission, const Spacecraft& ship, const RouteMetrics& route);
};


