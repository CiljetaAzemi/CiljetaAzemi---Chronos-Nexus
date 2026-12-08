#include "TestSupport.h"
#include "../algorithms/InventoryReservations.h"
#include "../simulation/SimulationEngine.h"

namespace regression {
void testInventoryAndCache() {
    auto [graph, first, second, ship] = makeFlightFixture();
    second.deadline = 6;
    second.priority = first.priority + 1;
    const std::vector<ResourceDemand> chainBalances{{1, 6, 0, 1}, {2, 0, 0, 1}, {3, 0, 0, 1}};
    const std::vector<Mission> noAid;
    const InventoryPlanningInput chainPlanning{chainBalances, chainBalances, noAid};
    const auto chainPlan = MissionScheduler::schedule({first, second}, {ship}, graph,
        {}, false, {}, &chainPlanning);
    const auto chainRun = SimulationEngine::run(graph, chainBalances, {first, second},
        {ship}, chainPlan, {});
    // Two obligations is the upper bound. The only feasible order is 1 then 2.
    require(chainRun.completed == 2 && chainRun.inventoryFailures == 0 &&
        chainPlan.recoveredMissionIds == std::vector<int>{second.id},
        "The second pass must recover the chain using the first delivery as inventory.");
    const auto seed = MissionScheduler::schedule({first}, {ship}, graph, {}, false, {}, &chainPlanning);
    const auto extension = MissionScheduler::schedule({first, second}, {ship}, graph, {}, false,
        {}, &chainPlanning, false, {}, nullptr, false, nullptr, false, &seed);
    const auto extended = SimulationEngine::run(graph, chainBalances, {first, second}, {ship}, extension, {});
    require(extension.scheduled.size() == 2 && extension.scheduled.front().missionId == first.id &&
        extension.scheduled.front().routeIds == seed.scheduled.front().routeIds &&
        extension.scheduled.front().departureTime == seed.scheduled.front().departureTime &&
        extended.completed == 2 && extended.inventoryFailures == 0,
        "Extending a validated seed must keep its booking and use the resulting ship and stock state.");
    SchedulingRouteCache chainCache;
    InitialSchedulingProfile chainProfile;
    auto stagedCarrier = ship;
    stagedCarrier.id = ship.id + 1;
    stagedCarrier.currentLocation = second.origin;
    const auto prunedChain = MissionScheduler::schedule({first, second}, {ship, stagedCarrier}, graph,
        {}, false, {}, &chainPlanning, false, {}, &chainProfile, false, &chainCache);
    require(chainProfile.stockPrunes > 0 && prunedChain.missionsScheduled == 2 &&
        prunedChain.recoveredMissionIds == std::vector<int>{second.id},
        "The stock bound must be rechecked after an enabling arrival is reserved.");

    auto competing = first;
    competing.id = 9;
    auto secondShip = ship;
    secondShip.id = 2;
    const auto competingPlan = MissionScheduler::schedule({first, competing}, {ship, secondShip},
        graph, {}, false, {}, &chainPlanning);
    const auto competingRun = SimulationEngine::run(graph, chainBalances, {first, competing},
        {ship, secondShip}, competingPlan, {});
    // A common source has six units and each obligation requires six, so the exact optimum is one.
    require(competingPlan.rejectedMissionIds.size() == 1 && competingRun.completed == 1 &&
        competingRun.inventoryFailures == 0, "Concurrent withdrawals cannot reserve the same cargo.");

    const std::vector<ResourceDemand> productionBalances{
        {1, 0, 0, 1, ResourceType::Food, 5, 2, 20}, {2, 0, 0, 1}, {3, 0, 0, 1}};
    const InventoryPlanningInput productionPlanning{productionBalances, productionBalances, noAid};
    first.deadline = 3;
    const auto delayed = MissionScheduler::schedule({first}, {ship}, graph,
        {}, false, {}, &productionPlanning);
    require(delayed.scheduled.size() == 1 && delayed.scheduled[0].departureTime == 2 &&
        SimulationEngine::run(graph, productionBalances, {first}, {ship}, delayed, {}).completed == 1,
        "Net production must enable a departure exactly at the latest feasible time.");

    SchedulingRouteCache shared;
    const auto warm = MissionScheduler::schedule({first}, {ship}, graph,
        {}, false, {}, &productionPlanning, false, {}, nullptr, false, &shared);
    const auto reused = MissionScheduler::schedule({first}, {ship}, graph,
        {}, false, {}, &productionPlanning, false, {}, nullptr, false, &shared);
    require(warm.missionsScheduled == 1 && reused.routeCacheHits > 0 &&
        reused.scheduled.at(0).routeIds == warm.scheduled.at(0).routeIds &&
        reused.scheduled.at(0).departureTime == warm.scheduled.at(0).departureTime,
        "Cross-candidate cache reuse must preserve the selected route and departure.");
    const auto unavailableStock = MissionScheduler::schedule({first}, {ship}, graph,
        {}, false, {}, &chainPlanning, false, {}, nullptr, false, &shared);
    require(unavailableStock.scheduled.at(0).departureTime != reused.scheduled.at(0).departureTime,
        "Route reuse must recompute the departure against the current inventory.");
    auto differentGraph = graph;
    differentGraph.blockRoute(warm.scheduled.at(0).routeIds.at(0));
    const auto invalidated = MissionScheduler::schedule({first}, {ship}, differentGraph,
        {}, false, {}, &productionPlanning, false, {}, nullptr, false, &shared);
    require(invalidated.routeCacheInvalidations == 1 && invalidated.missionsScheduled == 0,
        "Cross-candidate cache must discard paths when the graph changes.");

    InventoryReservations book(chainBalances);
    require(book.reserve(1, 2, ResourceType::Food, 2, 3, 6, true) &&
        !book.reserve(1, 3, ResourceType::Food, 0, 1, 6, true) &&
        book.reserve(2, 3, ResourceType::Food, 3, 4, 6, false),
        "Rejecting an inserted withdrawal must preserve existing reservations and incoming stock.");
    InventoryReservations boundedSink({{1, 12, 0, 1}, {2, 0, 0, 1, ResourceType::Food, 0, 0, 6}});
    require(boundedSink.reserve(1, 2, ResourceType::Food, 3, 4, 6, true) &&
        !boundedSink.reserve(1, 2, ResourceType::Food, 1, 2, 6, true),
        "An earlier insertion cannot consume storage needed by a reserved arrival.");

    auto alternativeAid = first;
    alternativeAid.origin = 2;
    const std::vector<Mission> eligibleAid{alternativeAid};
    const InventoryPlanningInput supplierPlanning{chainBalances, chainBalances, eligibleAid};
    const auto supplierPlan = MissionScheduler::schedule(eligibleAid, {ship}, graph,
        {}, false, {}, &supplierPlanning);
    require(supplierPlan.revisedOrigins.at(alternativeAid.id) == 1 &&
        supplierPlan.recoveredMissionIds.size() == 1 && supplierPlan.missionsScheduled == 1,
        "A rejected aid obligation can retain its identity while changing supplier.");

    auto changedGraph = graph;
    std::vector<Mission> repeated(4, first);
    std::vector<Spacecraft> fleet(4, ship);
    for (size_t i = 0; i < repeated.size(); ++i) {
        repeated[i].id = static_cast<int>(i + 1);
        repeated[i].deadline = 8;
        fleet[i].id = static_cast<int>(i + 1);
    }
    const std::vector<ResourceDemand> stocked{{1, 60, 0, 1}, {2, 0, 0, 1}};
    const InventoryPlanningInput stockedPlan{stocked, stocked, noAid};
    const auto afterUpdates = MissionScheduler::schedule(repeated, fleet, changedGraph,
        {1, 0, 0, 10}, false, [&](size_t i) {
            if (i == 1) {
                changedGraph.blockRoute(1);
                changedGraph.blockRoute(2);
            } else if (i == 2) {
                changedGraph.unblockRoute(1);
                changedGraph.unblockRoute(2);
            } else if (i == 3) {
                changedGraph.updateRouteRisk(1, 1);
            } else if (i == 4) {
                Route shortcut = *changedGraph.findRoute(2);
                shortcut.id = 77;
                shortcut.distance = shortcut.travelTime = 0.5;
                changedGraph.addRoute(shortcut);
            }
        }, &stockedPlan);
    require(afterUpdates.routeCacheInvalidations == 4 &&
        afterUpdates.scheduled.size() == 4 &&
        afterUpdates.scheduled[0].routeIds == std::vector<int>{1} &&
        afterUpdates.scheduled[1].missionId == 3 &&
        afterUpdates.scheduled[1].routeIds == std::vector<int>{1} &&
        afterUpdates.scheduled[2].routeIds == std::vector<int>{2} &&
        afterUpdates.scheduled[3].routeIds == std::vector<int>{77} &&
        afterUpdates.recoveredMissionIds == std::vector<int>{2},
        "Closure, reopening, risk changes, and new edges must invalidate cached searches.");

    const InventoryPlanningInput uncachedChain{chainBalances, chainBalances, noAid, false};
    InitialSchedulingProfile indexed;
    indexed.useWorkspace = true;
    requireSamePlan(MissionScheduler::schedule({first, second}, {ship}, graph, {}, false, {}, &uncachedChain),
        MissionScheduler::schedule({first, second}, {ship}, graph, {}, false, {}, &uncachedChain,
            false, {}, &indexed));
    require(indexed.routeCalls > 0 && indexed.workspaceBytes > 0,
        "The compact scheduler must exercise reusable indexed routing.");
    {
        auto underfueled = ship;
        underfueled.currentFuel = 1;
        InitialSchedulingProfile pruned;
        pruned.useWorkspace = pruned.pruneRoutes = true;
        requireSamePlan(MissionScheduler::schedule({first}, {underfueled}, graph, {}, false, {}, &uncachedChain),
            MissionScheduler::schedule({first}, {underfueled}, graph, {}, false, {}, &uncachedChain,
                false, {}, &pruned));
        require(pruned.fuelPrunes > 0, "Minimum fuel must certify that the minimum-time fallback cannot succeed.");
        auto late = ship;
        late.availableAt = first.deadline + 1;
        pruned = {};
        pruned.useWorkspace = pruned.pruneRoutes = true;
        requireSamePlan(MissionScheduler::schedule({first}, {late}, graph, {}, false, {}, &uncachedChain),
            MissionScheduler::schedule({first}, {late}, graph, {}, false, {}, &uncachedChain,
                false, {}, &pruned));
        require(pruned.carrierPrunes > 0 && pruned.routeCalls == 0,
            "An already-late carrier must be rejected before searching.");
    }
    {
        GalaxyGraph directed;
        addTestRoute(directed, 10, 0, 1, 1, 2, 20);
        addTestRoute(directed, 11, 0, 2, 1, 2, 20);
        addTestRoute(directed, 12, 1, 3, 1, 2, 20);
        addTestRoute(directed, 13, 2, 3, 1, 2, 20);
        RouteSearchWorkspace workspace;
        const auto compare = [&] {
            const auto a = Dijkstra::findShortestPath(directed, 0, 3);
            const auto b = Dijkstra::findShortestPath(directed, 0, 3, {}, 0, &workspace);
            require(a.found && a.routeIds == b.routeIds && a.nodesExplored == b.nodesExplored &&
                a.edgesExplored == b.edgesExplored, "Indexed routing must preserve deterministic tied paths.");
        };
        compare();
        directed.blockRoute(12);
        compare();
        directed.addLocation(1000000000);
        compare();
        {
            CandidateRouteMemo memo(CandidateRouteMemo::Mode::All);
            const auto firstPath = Dijkstra::findShortestPath(directed, 0, 3);
            const auto reused = Dijkstra::findShortestPath(directed, 0, 3, {}, 0, &workspace);
            require(memo.paths.hits == 1 && reused.routeIds == firstPath.routeIds &&
                reused.totalCost == firstPath.totalCost && reused.nodesExplored == 0,
                "Exact candidate routing must preserve the route without expanding nodes.");
            require(!Dijkstra::findShortestPath(directed, 0, 3, {}, 21).found,
                "A route cached for one cargo capacity cannot serve a larger load.");
            const auto bounds = Dijkstra::candidateTimeBounds(directed, 3);
            require(bounds == Dijkstra::candidateTimeBounds(directed, 3) && memo.bounds.hits == 1,
                "Unchanged reverse bounds must be shared.");
            auto changed = directed;
            changed.blockRoute(13);
            require(!Dijkstra::findShortestPath(changed, 0, 3).found &&
                !Dijkstra::candidateTimeBounds(changed, 3)->time.contains(0) &&
                Dijkstra::findShortestPath(directed, 0, 3).found,
                "Diverging graph revisions must invalidate routes and bounds independently.");
            const auto misses = memo.paths.misses;
            require(!Dijkstra::findShortestPath(changed, 0, 3).found && memo.paths.misses == misses,
                "An exact no-route result can be reused for the same revision.");
        }
        PlanningBudget budget({10});
        budget.requestStop();
        bool cancelled = false;
        try { Dijkstra::findShortestPath(directed, 0, 3, {}, 0, &workspace); }
        catch (const PlanningBudget::Interrupted&) { cancelled = true; }
        require(cancelled, "An indexed route query must honor cooperative cancellation.");
    }
    first.deadline = 8;
    requireSamePlan(MissionScheduler::schedule({first, second}, {ship}, graph, {}, false, {}, &uncachedChain),
        chainPlan);
    requireSamePlan(MissionScheduler::schedule({first, competing}, {ship, secondShip}, graph,
        {}, false, {}, &uncachedChain), competingPlan);

    Event shock;
    shock.eventType = EventType::ResourceProductionDecrease;
    shock.affectedObjectType = AffectedObjectType::Planet;
    shock.affectedObjectId = 1;
    shock.eventTime = 2;
    shock.severity = 0.5;
    const InventoryPlanningInput uncachedProduction{productionBalances, productionBalances, noAid, false};
    first.deadline = 3;
    requireSamePlan(MissionScheduler::schedule({first}, {ship}, graph, {}, false, {}, &uncachedProduction),
        delayed);
    auto surpriseCut = shock;
    surpriseCut.eventTime = 1;
    surpriseCut.severity = 1;
    require(SimulationEngine::run(graph, productionBalances, {first}, {ship}, delayed,
        {surpriseCut}).inventoryFailures == 1,
        "A production shock can still invalidate a nominal reservation.");
}
}
