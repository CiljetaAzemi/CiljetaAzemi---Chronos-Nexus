#include "Benchmark.h"
#include "DatasetGenerator.h"
#include "Measurements.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <filesystem>
#include <sstream>
#include <stdexcept>
#include <unordered_set>
#include "../algorithms/InfrastructureOptimizer.h"
#include "../algorithms/CivilizationPlanner.h"
#include "../algorithms/LogisticsPlanner.h"
#include "../algorithms/PlanImprover.h"
#include "../simulation/SimulationEngine.h"

namespace {
struct RoutingWorkReport {
    const PlanningBudget::SearchWork& work;
    const CandidateRouteMemo* memo;
    ~RoutingWorkReport() {
        std::cout << "TOTAL_ROUTING_WORK," << work.states << ',' << work.edges << ','
            << work.constrainedStates << ',' << work.constrainedEdges << ',' << work.constrainedPruned << '\n';
        std::cout << "PLANNER_STATE_VISITS," << work.planStatesStarted << ',' << work.planStatesCompleted
            << ',' << work.constructionStates << ',' << work.assignmentStates << ',' << work.repairStates
            << ',' << work.reconstructionStates << ',' << work.allocationStates << ',' << work.partialPlanStates << '\n';
        if (memo)
            std::cout << "CANDIDATE_ROUTE_CACHE," << memo->paths.hits << ',' << memo->paths.misses << ','
                << memo->constrained.hits << ',' << memo->constrained.misses << ','
                << memo->bounds.hits << ',' << memo->bounds.misses << ','
                << memo->paths.peak + memo->constrained.peak + memo->bounds.peak << '\n';
    }
};

InfrastructureOptimizationResult greedyInfrastructure(std::vector<Infrastructure> projects, int budget) {
    std::sort(projects.begin(), projects.end(), [](const auto& a, const auto& b) {
        const auto av = a.strategicValue / a.constructionCost;
        const auto bv = b.strategicValue / b.constructionCost;
        return av == bv ? a.id < b.id : av > bv;
    });
    InfrastructureOptimizationResult result;
    for (const auto& p : projects) {
        if (result.totalCost + p.constructionCost <= budget) {
            result.totalCost += p.constructionCost;
            result.totalStrategicValue += p.strategicValue;
            result.selectedInfrastructureIds.push_back(p.id);
        }
    }
    return result;
}

void addStressClosures(const SchedulingResult& schedule, std::vector<Event>& events) {
    // Both stress variants use the same pre-disruption schedule and closures.
    std::unordered_set<int> routes;
    for (size_t i = 0; i < schedule.scheduled.size(); i += 8) {
        const auto& entry = schedule.scheduled[i];
        if (entry.routeIds.empty() || !routes.insert(entry.routeIds.front()).second)
            continue;
        Event event;
        event.eventTime = entry.departureTime;
        event.eventType = EventType::RouteBlocked;
        event.affectedObjectId = entry.routeIds.front();
        events.push_back(event);
    }
    std::cout << "Injected " << routes.size() << " exact-edge stress closures at scheduled departure times.\n";
}
}

int runBenchmark(int argc, char* argv[]) {
    if (argc < 4)
        throw std::invalid_argument(
            "Usage: --benchmark SIZE SEED [MODE [--trace-plan] [--objective=PROFILE] [--scenario=CASE] [--experimental-allocator|--feasibility-aware-allocator]]");
    const std::string name = argv[2];
    const auto size = benchmark::dimensions(name);
    size_t consumed = 0;
    const auto seed = std::stoul(argv[3], &consumed);
    if (consumed != std::string(argv[3]).size() || seed > 0xffffffffUL || argv[3][0] == '-')
        throw std::invalid_argument("Seed must be an unsigned 32-bit integer.");
    const std::string mode = argc >= 5 ? argv[4] : "custom";
    const bool improve = mode == "phase2";
    const bool civilization = mode == "phase3";
    const bool greedyControl = mode == "greedy-control";
    const bool inventoryMode = mode == "inventory" || mode == "inventory-uncached" || improve || civilization;
    if (mode != "custom" && mode != "earliest" && mode != "basic" &&
        mode != "all-routes" && mode != "greedy-build" && !greedyControl &&
        mode != "stress" && mode != "stress-all-routes" && !inventoryMode)
        throw std::invalid_argument("Unknown benchmark mode.");
    bool trace = false, traceCandidates = false, reportCivilization = civilization || greedyControl;
    bool diverseInfrastructure = false;
    std::optional<double> deprivationHalfLife, energyPerFuel, energyReference, energyPerInventory;
    using CacheMode = CandidateRouteMemo::Mode;
    auto cacheMode = CacheMode::Off;
    bool selectCacheBySize = false;
    std::optional<int> profileInitial;
    bool experimentalAllocator = false;
    bool feasibilityAwareAllocator = false;
    bool indexedAid = true;
    bool reverseAidBounds = false;
    bool expandedObjective = false;
    bool securityPriority = false;
    bool welfarePriority = false;
    bool protectedWelfare = false;
    int balancedBasisPoints = 0;
    BudgetLimits limits;
    LongSearchOptions search;
    bool longSearch = false;
    std::string profile = "balanced", scenario = "standard";
    for (int i = 5; i < argc; ++i) {
        const std::string option = argv[i];
        if (option == "--trace-plan")
            trace = true;
        else if (option == "--long-search" || option == "--long-search-fixed" ||
                 option == "--neighborhood-search" || option == "--neighborhood-greedy" ||
                 option == "--exact-hybrid" || option == "--expanding-hybrid" || option == "--coordinated-search") {
            longSearch = true;
            search.exactHybrid = option == "--exact-hybrid";
            search.coordinatedSearch = option == "--coordinated-search";
            search.expandingHybrid = option == "--expanding-hybrid" || search.coordinatedSearch;
            if (search.coordinatedSearch)
                search.progressive = true;
            search.neighborhoods = option.starts_with("--neighborhood-") || search.expandingHybrid;
            search.acceptWorse = option != "--neighborhood-greedy";
            search.adaptive = option != "--long-search-fixed";
        } else if (option.starts_with("--checkpoint="))
            search.checkpoint = option.substr(13);
        else if (option.starts_with("--search-progress="))
            search.progress = option.substr(18);
        else if (option == "--resume-search")
            search.resume = true;
        else if (option == "--replay-checkpoint")
            search.replayOnly = search.resume = true;
        else if (option.starts_with("--report-seconds=") || option.starts_with("--evaluation-time-reference=")) {
            const auto value = option.substr(option.find('=') + 1);
            size_t end = 0;
            const double seconds = std::stod(value, &end);
            if (end != value.size() || !std::isfinite(seconds) || seconds <= 0)
                throw std::invalid_argument("Expected a positive, finite duration.");
            if (option.starts_with("--report-seconds="))
                search.reportSeconds = seconds;
            else
                search.timeReference = seconds;
        } else if (option.starts_with("--overall-weights=")) {
            std::istringstream values(option.substr(18));
            std::string item;
            for (auto& coefficient : search.coefficients) {
                size_t end = 0;
                if (!std::getline(values, item, ','))
                    throw std::invalid_argument("Expected four overall coefficients.");
                coefficient = std::stod(item, &end);
                if (end != item.size() || !std::isfinite(coefficient) || coefficient < 0)
                    throw std::invalid_argument("Invalid overall coefficient.");
            }
            if (values.peek() != EOF)
                throw std::invalid_argument("Expected four overall coefficients.");
        }
        else if (option == "--profile-initial")
            profileInitial = false;
        else if (option == "--indexed-initial")
            profileInitial = 1;
        else if (option == "--pruned-initial")
            profileInitial = 2;
        else if (option == "--progressive-initial")
            search.progressive = true;
        else if (option == "--reconstruct-chains")
            search.reconstructChains = true;
        else if (option == "--expanded-coordination" || option == "--scalable-coordination") {
            search.scalableCoordination |= option == "--scalable-coordination";
            search.expandedCoordination = true;
            search.reconstructChains = true;
        }
        else if (option == "--diverse-infrastructure")
            search.diverseInfrastructure = diverseInfrastructure = true;
        else if (option.starts_with("--deprivation-half-life=") ||
                 option.starts_with("--energy-per-fuel=") || option.starts_with("--energy-reference=") ||
                 option.starts_with("--energy-per-inventory=")) {
            const auto input = option.substr(option.find('=') + 1);
            size_t parsed = 0;
            const double value = std::stod(input, &parsed);
            if (parsed != input.size() || !std::isfinite(value) || value <= 0)
                throw std::invalid_argument("Reporting calibration must be positive and finite.");
            if (option.starts_with("--deprivation-half-life="))
                deprivationHalfLife = value;
            else if (option.starts_with("--energy-per-fuel="))
                energyPerFuel = value;
            else if (option.starts_with("--energy-per-inventory="))
                energyPerInventory = value;
            else
                energyReference = value;
        }
        else if (option == "--candidate-route-cache")
            selectCacheBySize = true;
        else if (option == "--candidate-route-cache=all")
            cacheMode = CacheMode::All;
        else if (option == "--candidate-route-cache=paths")
            cacheMode = CacheMode::Paths;
        else if (option == "--candidate-route-cache=constrained")
            cacheMode = CacheMode::Constrained;
        else if (option == "--candidate-route-cache=bounds")
            cacheMode = CacheMode::Bounds;
        else if (option == "--trace-candidates")
            traceCandidates = true;
        else if (option == "--experimental-allocator")
            experimentalAllocator = true;
        else if (option == "--feasibility-aware-allocator")
            feasibilityAwareAllocator = true;
        else if (option == "--legacy-aid-search")
            indexedAid = false;
        else if (option == "--reverse-aid-bounds")
            reverseAidBounds = true;
        else if (option == "--balanced-priority" || option.starts_with("--balanced-priority=")) {
            const auto value = option == "--balanced-priority" ? std::string("100") : option.substr(20);
            if (value.empty() || value.size() > 5 || value.find_first_not_of("0123456789") != std::string::npos)
                throw std::invalid_argument("Expected balanced-priority width in basis points.");
            balancedBasisPoints = std::stoi(value);
            if (balancedBasisPoints < 1 || balancedBasisPoints > 10000)
                throw std::invalid_argument("Balanced-priority width must be 1-10000 basis points.");
            expandedObjective = true;
        }
        else if (option == "--expanded-objective" || option == "--security-priority" ||
                 option == "--welfare-priority" || option == "--protected-welfare") {
            protectedWelfare = protectedWelfare || option == "--protected-welfare";
            welfarePriority = welfarePriority || option == "--welfare-priority" || protectedWelfare;
            securityPriority = securityPriority || option == "--security-priority";
            expandedObjective = true;
            reportCivilization = true;
        }
        else if (option.starts_with("--objective=")) {
            profile = option.substr(12);
            reportCivilization = true;
        } else if (option.starts_with("--scenario="))
            scenario = option.substr(11);
        else if (!limits.parse(option))
            throw std::invalid_argument("Unknown benchmark option: " + option);
    }
    if (scenario != "standard" && scenario != "scarcity" && scenario != "production-cut" && scenario != "dynamic")
        throw std::invalid_argument("Expected standard, scarcity, production-cut, or dynamic scenario.");
    if (feasibilityAwareAllocator && (!civilization || experimentalAllocator))
        throw std::invalid_argument("Feasibility-aware allocation requires phase3 and a single allocator.");
    if (!indexedAid && !feasibilityAwareAllocator)
        throw std::invalid_argument("Legacy aid search requires feasibility-aware allocation.");
    if (reverseAidBounds && (!indexedAid || !feasibilityAwareAllocator))
        throw std::invalid_argument("Reverse aid bounds require indexed feasibility-aware allocation.");
    const auto coefficients = CivilizationObjective::parseWeights(profile);
    if (expandedObjective && (!civilization || profile.find(',') != std::string::npos))
        throw std::invalid_argument("Expanded planning requires phase3 and a named objective profile.");
    if (limits.enabled() && !civilization && !greedyControl)
        throw std::invalid_argument("Computational budgets require phase3 or greedy-control.");
    if (longSearch && (!civilization || limits.seconds <= 0 || (search.resume && search.checkpoint.empty())))
        throw std::invalid_argument("Long search requires phase3, a time budget, and a checkpoint for resume.");
    if (search.progressive && (!longSearch || search.exactHybrid))
        throw std::invalid_argument("Progressive construction requires a non-exact long-search mode.");
    if (search.reconstructChains && (!longSearch || search.exactHybrid))
        throw std::invalid_argument("Chain reconstruction requires a non-exact long-search mode.");
    if (longSearch && !search.checkpoint.empty() && !search.progress.empty() &&
        std::filesystem::absolute(search.checkpoint).lexically_normal() ==
        std::filesystem::absolute(search.progress).lexically_normal())
        throw std::invalid_argument("Checkpoint and progress must use different paths.");
    if (longSearch) {
        std::signal(SIGINT, PlanningBudget::consoleInterrupt);
        profileInitial = 2;
        search.seed = static_cast<unsigned>(seed);
        std::ostringstream identity;
        identity << name << ',' << seed << ',' << scenario << ',' << profile << ',' << expandedObjective
                 << ',' << securityPriority << ',' << balancedBasisPoints << ',' << feasibilityAwareAllocator
                 << ',' << indexedAid << ',' << reverseAidBounds << ',' << experimentalAllocator << ',' << search.adaptive
                 << ',' << std::setprecision(17) << search.timeReference;
        for (double value : search.coefficients)
            identity << ',' << value;
        if (search.neighborhoods)
            identity << ",neighborhood-v2," << search.acceptWorse;
        if (search.exactHybrid)
            identity << ",exact-hybrid-v1";
        if (search.expandingHybrid)
            identity << ",expanding-master-v3";
        if (search.progressive)
            identity << ",progressive-v1," << limits.memoryMiB;
        if (search.reconstructChains)
            identity << ",chain-reconstruction-v7";
        if (search.coordinatedSearch)
            identity << ",coordinated-v2";
        if (search.expandedCoordination)
            identity << ",expanded-coordination-v4";
        if (search.scalableCoordination)
            identity << ",scalable-coordination-v5";
        if (diverseInfrastructure)
            identity << ",diverse-infrastructure-v1";
        if (welfarePriority)
            identity << (protectedWelfare ? ",protected-welfare-v1" : ",welfare-v1");
        search.identity = identity.str();
    }

    PlanningBudget clock(limits);
    if (energyPerFuel.has_value() != energyReference.has_value())
        throw std::invalid_argument("Energy reporting requires both conversion and reference.");
    if (energyPerInventory && !energyPerFuel)
        throw std::invalid_argument("Inventory energy reporting requires flight calibration.");
    if (selectCacheBySize && cacheMode != CacheMode::Off)
        throw std::invalid_argument("Choose either the size-aware routing cache or one ablation mode.");
    const bool timedSmall = size.missions <= 50 && longSearch && limits.seconds > 0;
    const bool fixedMedium = size.missions > 50 && size.missions <= 500 &&
        !longSearch && limits.seconds == 0;
    if (selectCacheBySize && (timedSmall || fixedMedium))
        cacheMode = CacheMode::Paths;
    if (size.missions >= 5000)
        cacheMode = CacheMode::Off;
    CandidateRouteMemo memo(cacheMode);
    const PlanningBudget::RoutingMeasurement measurement;
    const RoutingWorkReport totalWork{measurement.work, cacheMode != CacheMode::Off ? &memo : nullptr};
    benchmark::Measurements measurements;
    std::cout << "Dataset " << name << ", seed " << seed << ", mode " << mode << ": "
              << size.planets << " planets, " << size.routes << " routes, " << size.missions
              << " input missions\n";
    measurements.report("generation", 0, 0, true);
    clock.stage("generation");
    auto data = benchmark::generate(size, seed);
    if (deprivationHalfLife) {
        const double hazard = std::log(2.0) / *deprivationHalfLife;
        if (!std::isfinite(hazard))
            throw std::invalid_argument("Deprivation half-life is too small.");
        data.deprivationMortalityPerDay = hazard;
    }
    data.operationalEnergyPerFuel = energyPerFuel;
    data.operationalEnergyReference = energyReference;
    data.inventoryEnergyConversion = energyPerInventory;
    if (diverseInfrastructure)
        benchmark::diversifyInfrastructure(data);
    const double generationSeconds = clock.elapsed();
    if (scenario == "dynamic") {
        Event request;
        request.eventType = EventType::HighPriorityMission;
        request.affectedObjectType = AffectedObjectType::Mission;
        request.eventTime = 1;
        request.urgentMission = data.missions.front();
        request.urgentMission->id = size.missions + 10 * size.planets;
        request.affectedObjectId = request.urgentMission->id;
        request.urgentMission->priority += 10;
        request.urgentMission->deadline = std::max(3.0, request.urgentMission->deadline);
        data.events.push_back(request);
    } else if (scenario != "standard") {
        data.events.clear();
        if (scenario == "scarcity") {
            for (auto& stock : data.inventory)
                stock.available = std::floor(stock.available * 0.4);
            for (auto& demand : data.aidDemands)
                demand.available = std::floor(demand.available * 0.4);
            std::erase_if(data.ships, [](const auto& ship) { return ship.id % 3 != 0; });
        } else {
            for (const auto& donor : data.aidDemands) {
                if (donor.available <= donor.required)
                    continue;
                Event event;
                event.eventType = EventType::ResourceProductionDecrease;
                event.affectedObjectId = donor.planetId;
                event.eventTime = 1;
                event.severity = 1;
                data.events.push_back(event);
            }
        }
    }
    const int budget = std::max(50, size.planets / 8);
    std::unordered_set<int> colonies;
    for (const auto& colony : data.colonies)
        colonies.insert(colony.id);
    const CivilizationObjective legacy(data.inventory, data.missions, data.projects,
        colonies, 30, budget, coefficients);
    const auto expanded = reportCivilization
        ? legacy.expanded(profile.find(',') == std::string::npos ? profile : "balanced",
            data.inventory, data.projects, data.populationByLocation(), 30) : legacy;
    const auto objective = protectedWelfare ? expanded.withProtectedWelfare() :
        welfarePriority ? expanded.withWelfarePriority() :
        balancedBasisPoints ? expanded.withBalancedPriority(balancedBasisPoints) :
        securityPriority ? expanded.withSecurityPriority() : expandedObjective ? expanded : legacy;
    std::cout << "Population " << data.population << ", colonies " << data.colonies.size()
              << ", stations " << data.stations.size() << ", spacecraft " << data.ships.size()
              << ", aid locations " << data.aidDemands.size() << ", external events "
              << data.events.size() << '\n';
    if (!data.events.empty()) {
        const auto& sample = data.events.front();
        if (scenario == "production-cut")
            std::cout << "Sample disruption: production stops at location " << sample.affectedObjectId
                      << " on day " << sample.eventTime << '\n';
        else
            std::cout << "Sample disruption: route " << sample.affectedObjectId
                      << " closes at day " << sample.eventTime << '\n';
    }

    const RouteWeights weights{0.02, 0.03, 0.5, 3.0, 2.0};
    if (limits.enabled() && !greedyControl) {
        std::cout << "INPUT_TIMING," << generationSeconds << ',' << clock.elapsed() << std::endl;
        const auto result = CivilizationPlanner::anytime(data, legacy, expanded, objective, colonies,
            budget, 30, weights, {}, clock, feasibilityAwareAllocator, indexedAid, reverseAidBounds, [&] {
                auto allocation = ResourceAllocator::allocateWithRoutes(data.aidDemands, data.graph, weights,
                    {}, experimentalAllocator);
                return LogisticsPlanner::createMissions(allocation, data.aidDemands, ResourceType::Food, 24, size.missions);
            }, false, profileInitial, longSearch ? &search : nullptr);
        if (profileInitial) {
            const auto& p = result.initialProfile;
            std::cout << std::setprecision(12) << "INITIAL_PROFILE," << p.missionsTested << ','
                      << p.retriesTested << ',' << p.routeCalls << ',' << p.routeHits << ',' << p.nodes << ','
                      << p.edges << ',' << p.shipChecks << ',' << p.inventoryChecks << ',' << p.workspaceBytes
                      << ',' << p.routeSeconds << ',' << p.inventorySeconds << ',' << p.totalSeconds
                      << ',' << p.carrierPrunes << ',' << p.fuelPrunes << ',' << p.foundQueries
                      << ',' << p.missingQueries << ',' << p.foundNodes << ',' << p.missingNodes
                      << ',' << p.foundDistance << ',' << p.stockPrunes << '\n';
        }
        std::cout << std::setprecision(12);
        for (const auto& row : result.trace)
            std::cout << "INCUMBENT," << row.seconds << ',' << row.legacyScore << ',' << row.expandedScore
                      << ',' << row.scheduled << ',' << row.failed << ',' << row.unscheduled
                      << ',' << row.timelyService << ',' << row.criticalShortage << ',' << row.shortage
                      << ',' << row.unserved << ',' << row.transportation << ',' << row.fuel
                      << ',' << row.waste << ',' << row.risk << ',' << row.essentialCoverage
                      << ',' << row.criticalUnserved << '\n';
        if (result.simulation) {
            const auto& actual = *result.simulation;
            auto old = legacy;
            auto next = expanded;
            for (const auto& request : actual.activatedUrgentMissions) {
                old.addExternalObligation(request);
                next.addExternalObligation(request);
            }
            const auto a = old.evaluate(actual, result.plan.construction);
            const auto b = next.evaluate(actual, result.plan.construction);
            const auto originalCompleted = std::count_if(data.missions.begin(), data.missions.end(),
                [&](const Mission& mission) {
                    const auto status = actual.missionStatuses.find(mission.id);
                    return status != actual.missionStatuses.end() && status->second == MissionStatus::Completed;
                });
            std::cout << "ORIGINAL_OUTCOME," << originalCompleted << ',' << data.missions.size() << '\n';
            std::cout << "REALIZED_SUPPLEMENT," << next.realizedReport(actual,
                result.plan.construction, data.populationByLocation(), 30) << '\n';
            std::cout << "ANYTIME_OUTCOME," << a.score << ',' << b.score << ',' << actual.completed << ','
                      << actual.failed << ',' << (expandedObjective ? b.service : a.service) << ','
                      << a.criticalEndingShortage << ',' << actual.remainingShortage << ',' << actual.stockoutAmount
                      << ',' << actual.transportationCost << ',' << actual.fuel << ',' << actual.waste << ','
                      << actual.risk << ',' << actual.eventsProcessed << ',' << b.populationCoverage << ','
                      << a.criticalUnserved << ',' << actual.deliveredAmount << ',' << result.plan.construction.totalCost
                      << ',' << result.plan.construction.selectedInfrastructureIds.size() << ',' << b.essentialUnserved << '\n';
            if (trace) {
                AllocationResult used;
                benchmark::reportResults(result.jobs, size.missions, result.jobs.size() - size.missions,
                    used, result.plan.schedule, result.plan.construction, actual, 0, measurements, true, false, true);
            }
        }
        const auto elapsed = clock.elapsed();
        const auto& work = result.plan.schedule;
        if (!trace || !result.simulation)
            benchmark::reportSearchCoverage(work, work.nodesExplored +
                (result.simulation ? result.simulation->nodesExplored : 0));
        std::cout << "ANYTIME_WORK," << work.nodesExplored << ',' << work.candidates << ','
                  << work.searchArcs << ',' << work.prunedArcs << ',' << work.routeCacheHits << '\n';
        std::cout << "ANYTIME," << result.forecast.has_value() << ',' << result.planningComplete << ','
                  << result.simulation.has_value() << ',' << (result.trace.empty() ? -1 : result.trace.front().seconds)
                  << ',' << result.firstUseful.value_or(-1) << ',' << result.evaluated << ',' << result.accepted
                  << ',' << result.interrupted << ',' << result.validationSeconds << ',' << clock.reserve()
                  << ',' << elapsed << ',' << clock.peakBytes() << ',' << clock.reason() << ','
                  << clock.exhaustedAt() << ',' << (limits.seconds ? std::max(0.0, elapsed - limits.seconds) : 0.0)
                  << '\n';
        return 0;
    }
    measurements.report("allocation", 0, 0, true);
    auto allocation = feasibilityAwareAllocator ? AllocationResult{} : (mode == "basic" || greedyControl) ? ResourceAllocator::allocate(data.aidDemands) :
        ResourceAllocator::allocateWithRoutes(data.aidDemands, data.graph, weights,
            [&](size_t count) { measurements.report("allocation", count, 0); }, experimentalAllocator);
    auto aid = LogisticsPlanner::createMissions(allocation, data.aidDemands,
        ResourceType::Food, 24.0, size.missions);
    if (!aid.empty())
        std::cout << "First aid proposal " << aid.front().origin << " -> " << aid.front().destination
                  << ", cargo " << aid.front().cargoAmount << ", deadline " << aid.front().deadline << '\n';
    data.missions.insert(data.missions.end(), aid.begin(), aid.end());
    std::cout << "Scheduling " << data.missions.size() << " missions, including "
              << aid.size() << " aid proposals.\n";

    measurements.report("scheduling", 0, 0, true);
    const InventoryPlanningInput planning{data.inventory, data.aidDemands, aid, mode != "inventory-uncached"};
    auto schedule = MissionScheduler::schedule(data.missions, data.ships, data.graph,
        weights, mode == "earliest", [&](size_t count) { measurements.report("scheduling", 0, count); },
        (inventoryMode || greedyControl) ? &planning : nullptr, civilization || greedyControl);
    if (improve) {
        measurements.report("local-search", 0, 0, true);
        schedule = PlanImprover::improve(std::move(schedule), data.missions, data.ships,
            data.graph, data.inventory, weights, 30);
    }
    CivilizationPlan selected;
    if (civilization) {
        measurements.report("civilization-planning", 0, 0, true);
        const auto planningStarted = benchmark::Clock::now();
        CivilizationPlanner::CandidateObserver observe;
        if (traceCandidates) {
            const auto bands = expanded.withBalancedPriority();
            observe = [&, bands](const auto& candidate, const auto& projects, SimulationResult&& forecast) {
                const auto a = legacy.evaluate(forecast, projects);
                const auto b = expanded.evaluate(forecast, projects);
                std::cout << std::setprecision(15) << "VALIDATED_CANDIDATE," << a.score << ',' << b.score << ','
                          << b.populationCoverage << ',' << b.criticalUnserved << ',' << b.criticalEndingShortage << ','
                          << b.service << ',' << forecast.remainingShortage << ',' << forecast.stockoutAmount << ','
                          << forecast.transportationCost << ',' << forecast.fuel << ',' << forecast.waste << ','
                          << forecast.risk << ',' << projects.totalCost << ',' << candidate.missionsScheduled;
                for (double coordinate : bands.balancedKey(b))
                    std::cout << ',' << coordinate;
                std::cout << '\n';
            };
        }
        selected = CivilizationPlanner::choose(std::move(schedule), data.missions, aid,
            data.inventory, data.aidDemands, data.ships, data.graph, data.projects,
            objective, colonies, budget, 30, weights, {}, observe);
        std::cout << "CIVILIZATION_PLANNING_SECONDS,"
                  << std::chrono::duration<double>(benchmark::Clock::now() - planningStarted).count() << '\n';
        if (feasibilityAwareAllocator) {
            measurements.report("aid-coordination", 0, 0, true);
            const auto builds = CivilizationPlanner::constructionEvents(data.projects, selected.construction);
            const auto coordinationStart = benchmark::Clock::now();
            auto lastSample = coordinationStart;
            auto emit = [&](const SimulationResult::AllocationWork& work) {
                std::cout << "AID_ROUTING," << work.receivers << ',' << work.attempted << ','
                    << work.deadlinePruned << ',' << work.routeQueries << ',' << work.repeatedQueries << ','
                    << work.routeNodes << ',' << work.routeEdges << ',' << work.routeSeconds << ','
                    << work.boundTrees << ',' << work.boundNodes << ',' << work.boundEdges << ','
                    << work.boundSeconds << ',' << work.feasibilityChecks << ','
                    << std::chrono::duration<double>(benchmark::Clock::now() - coordinationStart).count()
                    << std::endl;
            };
            const AidRoutingOptions routing{reverseAidBounds, [&](const SimulationResult::AllocationWork& work) {
                const auto sample = benchmark::Clock::now();
                if (sample - lastSample >= std::chrono::seconds(1)) {
                    emit(work);
                    lastSample = sample;
                }
            }};
            auto coordinated = CivilizationPlanner::coordinateAid(selected, data.missions, data.inventory,
                data.aidDemands, data.ships, data.graph, objective, builds, 30, size.missions, indexedAid, routing);
            emit(coordinated.work);
            aid = std::move(coordinated.missions);
            allocation = std::move(coordinated.allocation);
            data.missions.insert(data.missions.end(), aid.begin(), aid.end());
            const auto& work = coordinated.work;
            std::cout << "COORDINATED_AID," << work.attempted << ',' << work.rejected << ',' << work.partial
                      << ',' << work.routeQueries << ',' << work.feasibilityChecks << ',' << work.proposedCargo
                      << ',' << work.committedCargo << ',' << coordinated.retained << '\n';
            std::cout << "AID_PROFILE," << indexedAid << ',' << work.itineraryBuilds << ','
                      << work.donorShipCandidates << ',' << work.itinerarySeconds << ',' << work.recoverySeconds
                      << ',' << work.routeSeconds << ',' << coordinated.coordinationSeconds << ','
                      << coordinated.replaySeconds << '\n';
        }
        schedule = std::move(selected.schedule);
    }
    // Alternative suppliers change the source, while obligation ID, quantity and deadline stay fixed.
    for (auto& mission : data.missions)
        if (const auto source = schedule.revisedOrigins.find(mission.id);
            source != schedule.revisedOrigins.end())
            mission.origin = source->second;
    if (!schedule.scheduled.empty()) {
        const auto& first = schedule.scheduled.front();
        std::cout << "First assignment: mission " << first.missionId << ", ship " << first.spacecraftId
                  << ", depart " << first.departureTime << ", expected arrival " << first.arrivalTime
                  << ", fuel " << first.fuelUsed << '\n';
    }

    measurements.report("infrastructure", 0, 0, true);
    const auto buildStarted = benchmark::Clock::now();
    const auto construction = civilization ? selected.construction :
        (mode == "greedy-build" || greedyControl) ? greedyInfrastructure(data.projects, budget) :
        InfrastructureOptimizer::optimize(data.projects, budget);
    const double infrastructureSeconds = std::chrono::duration<double>(benchmark::Clock::now() - buildStarted).count();
    const auto constructionEvents = CivilizationPlanner::constructionEvents(data.projects, construction);
    data.events.insert(data.events.end(), constructionEvents.begin(), constructionEvents.end());
    if (mode == "stress" || mode == "stress-all-routes")
        addStressClosures(schedule, data.events);
    measurements.report("simulation", 0, 0, true);
    if (greedyControl)
        clock.finalWork();
    const auto population = data.populationByLocation();
    const SimulationObjective scoring{objective, construction, &population, data.deprivationMortalityPerDay,
        data.operationalEnergyPerFuel, data.operationalEnergyReference, data.inventoryEnergyConversion};
    const auto actual = SimulationEngine::run(data.graph, data.inventory, data.missions, data.ships,
        schedule, data.events, [&](size_t count) { measurements.report("simulation", 0, count); },
        mode == "all-routes" || mode == "stress-all-routes", 30, nullptr, &scoring);
    measurements.report("complete", 0, actual.completed + actual.failed, true);
    benchmark::reportResults(data.missions, size.missions, aid.size(), allocation, schedule, construction,
        actual, infrastructureSeconds, measurements, inventoryMode, improve, trace);
    std::unordered_map<int, double> pendingAid;
    for (const auto& job : aid)
        pendingAid.emplace(job.id, job.cargoAmount);
    double scheduledAidCargo = 0;
    size_t scheduledAid = 0;
    for (const auto& row : schedule.scheduled)
        if (const auto job = pendingAid.find(row.missionId); job != pendingAid.end()) {
            scheduledAidCargo += job->second;
            ++scheduledAid;
        }
    std::cout << "AID_CARGO," << scheduledAidCargo << ',' << aid.size() - scheduledAid << '\n';
    if (trace) {
        for (const auto& job : aid) {
            const auto delivery = actual.deliveries.find(job.id);
            std::cout << "AID_TRACE," << job.id << ',' << job.origin << ',' << job.destination << ','
                      << job.cargoAmount << ',' << job.deadline << ','
                      << (delivery == actual.deliveries.end() ? 0 : delivery->second.amount) << '\n';
        }
    }
    if (reportCivilization) {
        auto realizedLegacy = legacy;
        auto realizedExpanded = expanded;
        for (const auto& request : actual.activatedUrgentMissions) {
            realizedLegacy.addExternalObligation(request);
            realizedExpanded.addExternalObligation(request);
        }
        const auto oldScore = realizedLegacy.evaluate(actual, construction);
        const auto newScore = realizedExpanded.evaluate(actual, construction);
        if (greedyControl) {
            const auto originals = std::count_if(data.missions.begin(), data.missions.begin() + size.missions,
                [&](const Mission& mission) { return actual.missionStatuses.at(mission.id) == MissionStatus::Completed; });
            std::cout << "GREEDY_CONTROL," << clock.elapsed() << ',' << clock.peakBytes()
                << ',' << originals << ',' << newScore.score << '\n';
        }
        std::cout << "REALIZED_SUPPLEMENT," << realizedExpanded.realizedReport(actual,
            construction, data.populationByLocation(), 30) << '\n';
        const auto& m = expandedObjective ? newScore : oldScore;
        std::unordered_set<int> assigned;
        for (const auto& row : schedule.scheduled)
            assigned.insert(row.missionId);
        int unassigned = 0;
        for (int i = 0; i < size.missions; ++i)
            unassigned += !assigned.contains(data.missions[i].id);
        std::cout << std::setprecision(12) << "OUTCOME_DETAIL," << newScore.populationCoverage << ','
                  << oldScore.criticalUnserved << ',' << actual.deliveredAmount << ',' << construction.totalCost << ','
                  << construction.selectedInfrastructureIds.size() << ',' << unassigned << ','
                  << newScore.essentialUnserved << '\n';
        std::cout << std::setprecision(12) << "OBJECTIVE_PAIR," << oldScore.score << ',' << newScore.score << ','
            << newScore.applicableWeight << ',' << newScore.populationCoverage << ',' << newScore.missionLoss << ','
            << newScore.transportPenalty << ',' << newScore.fuelPenalty << ',' << newScore.constructionPenalty << '\n';
        std::cout << std::setprecision(12) << "CIVILIZATION,"
            << (profile.find(',') == std::string::npos ? profile : "custom-weights") << ',' << scenario << ','
            << m.score << ',' << m.security << ',' << m.criticalSecurity << ',' << m.service << ','
            << m.infrastructure << ',' << m.operatingPenalty << ',' << m.wastePenalty << ','
            << m.riskPenalty << ',' << m.criticalEndingShortage << ',' << m.criticalUnserved << ','
            << selected.evaluated << ',' << selected.feasible << ',' << selected.forecastScore << '\n';
    }
    return 0;
}
