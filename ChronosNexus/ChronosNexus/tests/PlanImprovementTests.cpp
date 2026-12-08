#include "TestSupport.h"
#include "../algorithms/PlanImprover.h"
#include "../benchmarks/Measurements.h"
#include "../simulation/SimulationEngine.h"
#include <iostream>
#include <tuple>

namespace regression {
void testPlanImprovement() {
    auto [graph, first, second, ship] = makeFlightFixture();
    {
        auto incumbent = first;
        auto omitted = first;
        incumbent.cargoAmount = omitted.cargoAmount = 1;
        omitted.id = incumbent.id + 1000;
        const std::vector<Mission> jobs{incumbent, omitted};
        const std::vector<ResourceDemand> stock{{1, 1, 0, 1}, {2, 0, 0, 1}};
        const auto seed = MissionScheduler::schedule({incumbent}, {ship}, graph);
        require(seed.scheduled.size() == 1, "Replacement fixture requires a booked incumbent.");
        bool replaced = false;
        PlanImprover::reconstructChains(seed, jobs, {ship}, graph, stock, {}, 16,
            [&](const auto& candidate) {
                if (candidate.scheduled.size() != 1 || candidate.scheduled.front().missionId != omitted.id)
                    return;
                const auto replay = SimulationEngine::run(graph, stock, jobs, {ship}, candidate, {});
                replaced |= replay.completed == 1 && replay.failed == 0;
            }, 0, {}, nullptr, true);
        require(replaced, "Replacement must release the incumbent stock reservation and replay successfully.");
    }
    {
        const std::vector<Mission> jobs{first, second};
        const std::vector<ResourceDemand> stock{{1, 0, 0, 1}, {2, 0, 0, 1}, {3, 0, 0, 1}};
        auto seed = MissionScheduler::schedule({first}, {ship}, graph);
        seed.scheduled.front().departureTime = 1;
        seed.scheduled.front().arrivalTime = 2;
        Event farm;
        farm.eventType = EventType::ConstructionCompleted;
        farm.affectedObjectId = 1;
        farm.severity = 6;
        bool recovered = false;
        PlanImprover::reconstructChains(seed, jobs, {ship}, graph, stock, {}, 32,
            [&](const auto& candidate) {
                recovered |= SimulationEngine::run(graph, stock, jobs, {ship}, candidate, {farm}).completed == 2;
            }, 0, {farm});
        require(recovered, "A known construction event must supply the retained and dependent bookings.");
    }
    {
        GalaxyGraph network;
        addTestRoute(network, 101, 1, 2, 1, 1, 20);
        addTestRoute(network, 102, 1, 3, 1, 1, 20);
        addTestRoute(network, 103, 1, 4, 1, 1, 20);
        addTestRoute(network, 104, 4, 1, 1, 1, 20);
        addTestRoute(network, 105, 1, 5, 1, 1, 20);
        auto a = ship;
        auto b = ship;
        auto c = ship;
        b.id = 2;
        c.id = 3;
        b.reliability = c.reliability = .9;
        c.maxCargoCapacity = 6;
        auto firstBooking = first;
        firstBooking.cargoAmount = 10;
        firstBooking.deadline = 1;
        auto secondBooking = first;
        secondBooking.id = 102;
        secondBooking.destination = 3;
        secondBooking.deadline = 1;
        auto thirdBooking = first;
        thirdBooking.id = 103;
        thirdBooking.destination = 5;
        thirdBooking.deadline = 3;
        auto omitted = first;
        omitted.id = 104;
        omitted.destination = 4;
        omitted.deadline = 1;
        omitted.requirements.minReliability = .95;
        const std::vector<Spacecraft> fleet{a, b, c};
        const std::vector<Mission> jobs{firstBooking, secondBooking, thirdBooking, omitted};
        const std::vector<ResourceDemand> stock{{1, 28, 0, 1}, {2, 0, 0, 1},
            {3, 0, 0, 1}, {4, 0, 0, 1}, {5, 0, 0, 1}};
        SchedulingResult seed;
        for (size_t i = 0; i < fleet.size(); ++i) {
            auto single = MissionScheduler::schedule({jobs[i]}, {fleet[i]}, network);
            seed.scheduled.push_back(single.scheduled.at(0));
        }
        seed.missionsScheduled = 3;
        bool found = false;
        PlanImprover::reconstructChains(seed, jobs, fleet, network, stock, {}, 128,
            [&](const auto& candidate) {
                const auto actual = SimulationEngine::run(network, stock, jobs, fleet, candidate, {});
                if (actual.completed != 4 || actual.failed || actual.repositioningFailed)
                    return;
                const auto assignedTo = [&](int id) {
                    return std::find_if(candidate.scheduled.begin(), candidate.scheduled.end(),
                        [id](const auto& leg) { return leg.missionId == id; })->spacecraftId;
                };
                found |= assignedTo(omitted.id) == a.id && assignedTo(firstBooking.id) == b.id &&
                    assignedTo(secondBooking.id) == c.id && assignedTo(thirdBooking.id) == a.id;
            });
        require(found, "The exact four-completion fixture requires all three occupied carriers to change jobs.");
    }
    {
        auto network = graph;
        addTestRoute(network, 95, 2, 4, 1, 1, 20);
        addTestRoute(network, 96, 4, 5, 1, 1, 20);
        addTestRoute(network, 97, 5, 2, 1, 1, 20);
        addTestRoute(network, 98, 6, 1, 1, 1, 20);
        auto retained = second;
        retained.deadline = 9;
        auto omitted = first;
        omitted.id = 75;
        omitted.origin = 4;
        omitted.destination = 5;
        omitted.deadline = 4;
        auto carrier = ship;
        carrier.currentFuel = carrier.maxFuelCapacity = 20;
        const std::vector<Mission> jobs{first, retained, omitted};
        const std::vector<ResourceDemand> stock{{1, 6, 0, 1}, {2, 0, 0, 1},
            {3, 0, 0, 1}, {4, 6, 0, 1}, {5, 0, 0, 1}};
        const std::vector<Mission> noAid;
        const InventoryPlanningInput inventory{stock, stock, noAid};
        auto seed = MissionScheduler::schedule({first, retained}, {carrier}, network,
            {}, false, {}, &inventory);
        require(seed.scheduled.size() == 2, "Occupied-chain fixture must start with two bookings.");
        for (auto& leg : seed.scheduled) {
            ++leg.departureTime;
            ++leg.arrivalTime;
        }
        seed.repositioning.push_back({carrier.id, 6, 1, 0, 1, {98}, {}});
        carrier.currentLocation = 6;
        bool inserted = false;
        PlanImprover::reconstructChains(seed, jobs, {carrier}, network, stock, {}, 32,
            [&](const auto& candidate) {
                const auto actual = SimulationEngine::run(network, stock, jobs, {carrier}, candidate, {});
                inserted |= actual.completed == 3 && actual.repositioningCompleted == 3 &&
                    !actual.repositioningFailed;
            });
        require(inserted, "An omitted mission must fit between two occupied bookings using empty flights.");
    }
    {
        auto network = graph;
        addTestRoute(network, 93, 4, 1, 1, 2, 1);
        addTestRoute(network, 94, 4, 1, 1, 3, 1);
        auto positioned = ship;
        positioned.currentLocation = 4;
        positioned.operatingCost = 2;
        SchedulingResult plan;
        plan.repositioning.push_back({ship.id, 4, 1, 0, 1, {93}, {}});
        plan.scheduled.push_back({first.id, ship.id, 1, 2, 2, {1, 2}, {1}, {}, {}});
        const std::vector<ResourceDemand> stock{{1, 6, 0, 1}, {2, 0, 0, 1}};
        Event blocked;
        blocked.eventType = EventType::RouteBlocked;
        blocked.affectedObjectId = 93;
        const auto actual = SimulationEngine::run(network, stock, {first}, {positioned}, plan, {blocked});
        require(actual.repositioningCompleted == 1 && actual.completed == 1 &&
            actual.repositioningFailed == 0 && actual.fuel == 5 && actual.transportationCost == 4 &&
            actual.deliveredAmount == 6,
            "An empty flight must reroute and enable cargo without consuming inventory or earning service credit.");
    }
    {
        auto network = graph;
        addTestRoute(network, 90, 1, 4, 1, 1, 20);
        addTestRoute(network, 91, 4, 1, 1, 1, 20);
        addTestRoute(network, 92, 1, 5, 1, 1, 20);
        auto donorBooking = first;
        donorBooking.deadline = 1;
        auto receiverBooking = first;
        receiverBooking.id = 90;
        receiverBooking.destination = 5;
        auto omitted = first;
        omitted.id = 91;
        omitted.destination = 4;
        omitted.deadline = 1;
        omitted.requirements.minReliability = .95;
        auto connector = omitted;
        connector.id = 92;
        connector.origin = 4;
        connector.destination = 1;
        connector.deadline = 2;
        auto receiver = ship;
        receiver.id++;
        receiver.reliability = .9;
        const std::vector<Spacecraft> fleet{ship, receiver};
        const std::vector<Mission> jobs{donorBooking, receiverBooking, omitted, connector};
        const std::vector<ResourceDemand> stock{{1, 18, 0, 1}, {2, 0, 0, 1},
            {4, 0, 0, 1}, {5, 0, 0, 1}};
        auto seed = MissionScheduler::schedule({donorBooking}, {ship}, network);
        const auto other = MissionScheduler::schedule({receiverBooking}, {receiver}, network);
        seed.scheduled.push_back(other.scheduled.at(0));
        ++seed.missionsScheduled;
        int completed = 0;
        PlanImprover::reconstructChains(seed, jobs, fleet, network, stock, {}, 24,
            [&](const auto& candidate) {
                const auto actual = SimulationEngine::run(network, stock, jobs, fleet, candidate, {});
                if (!actual.failed)
                    completed = std::max(completed, actual.completed);
            });
        require(completed == 4, "A loaded connector must enable exchanging both spacecraft suffixes.");
    }
    {
        auto network = graph;
        addTestRoute(network, 98, 2, 1, 1, 1, 20);
        addTestRoute(network, 99, 1, 4, 1, 1, 20);
        auto bridge = first;
        bridge.id = 70;
        bridge.origin = 2;
        bridge.destination = 1;
        auto existing = first;
        existing.id = 71;
        existing.destination = 4;
        auto omitted = existing;
        omitted.id = 72;
        omitted.requirements.minReliability = .95;
        omitted.deadline = 3;
        existing.cargoType = ResourceType::Water;
        auto receiver = ship;
        receiver.id++;
        receiver.reliability = .9;
        auto original = first;
        original.deadline = 3;
        auto donor = ship;
        donor.currentFuel = donor.maxFuelCapacity = 30;
        receiver.currentFuel = receiver.maxFuelCapacity = 30;
        const std::vector<Spacecraft> fleet{donor, receiver};
        const std::vector<Mission> jobs{original, bridge, existing, omitted};
        const std::vector<ResourceDemand> stock{{1, 6, 0, 1}, {2, 0, 0, 1}, {4, 0, 0, 1},
            {1, 6, 0, 1, ResourceType::Water}, {4, 0, 0, 1, ResourceType::Water}};
        const std::vector<Mission> noAid;
        const InventoryPlanningInput input{stock, stock, noAid};
        auto seed = MissionScheduler::schedule({original, bridge}, {donor}, network, {},
            false, {}, &input, false, {}, nullptr, true);
        const auto other = MissionScheduler::schedule({existing}, {receiver}, network);
        seed.scheduled.push_back(other.scheduled.at(0));
        ++seed.missionsScheduled;
        int best = 0;
        PlanImprover::reconstructChains(seed, jobs, fleet, network, stock, {}, 24,
            [&](const auto& candidate) {
                const auto actual = SimulationEngine::run(network, stock, jobs, fleet, candidate, {});
                if (!actual.failed && !actual.inventoryFailures)
                    best = std::max(best, actual.completed);
            });
        require(best == 4, "A two-leg transfer must fit before the receiving ship's existing booking.");
    }
    {
        GalaxyGraph network;
        addTestRoute(network, 40, 1, 2, 1, 5, 20);
        addTestRoute(network, 41, 1, 2, 2, 2, 20);
        addTestRoute(network, 42, 2, 3, 1, 4, 20);
        auto pending = first;
        pending.deadline = 8;
        auto downstream = second;
        downstream.deadline = 8;
        auto carrier = ship;
        carrier.currentFuel = 6;
        const std::vector<Mission> jobs{pending, downstream};
        const std::vector<Spacecraft> fleet{carrier};
        const std::vector<ResourceDemand> stock{{1, 6, 0, 1}, {2, 0, 0, 1}, {3, 0, 0, 1}};
        // Seed the downstream leg with its prerequisite already booked on the
        // low-fuel path. Reconstruct a different omitted mission in its place.
        auto booked = pending;
        booked.id = 80;
        const std::vector<Mission> bookedJobs{booked, downstream};
        const std::vector<Mission> noAid;
        const InventoryPlanningInput input{stock, stock, noAid};
        auto seed = MissionScheduler::schedule(bookedJobs, fleet, network, {0, 1, 0},
            false, {}, &input, false, {}, nullptr, true);
        require(seed.missionsScheduled == 2, "Expected a feasible low-fuel seed.");
        const auto direct = MissionScheduler::schedule(bookedJobs, fleet, network, {0, 1, 0},
            false, {}, &input, false, {}, nullptr, true, nullptr, true);
        requireSamePlan(direct, seed);
        bool found = false;
        PlanImprover::reconstructChains(seed, {pending, booked, downstream}, fleet, network, stock, {}, 16,
            [&](const auto& candidate) {
                const auto actual = SimulationEngine::run(network, stock,
                    {pending, booked, downstream}, fleet, candidate, {});
                found |= actual.completed == 2 && actual.deliveries.contains(pending.id) &&
                    actual.deliveries.contains(downstream.id);
            });
        require(found, "A cheap high-fuel route must be undone when it starves the dependent leg.");
    }
    {
        auto newJob = first;
        newJob.id = 81;
        auto original = first;
        original.cargoAmount = 3;
        newJob.cargoAmount = 3;
        newJob.requirements.minReliability = .95;
        auto alternate = ship;
        alternate.id++;
        alternate.reliability = .9;
        const std::vector<Mission> jobs{original, newJob};
        const std::vector<Spacecraft> fleet{ship, alternate};
        const std::vector<ResourceDemand> stock{{1, 6, 0, 1}, {2, 0, 0, 1}};
        const auto seed = MissionScheduler::schedule({original}, {ship}, graph);
        int best = 0;
        PlanImprover::reconstructChains(seed, jobs, fleet, graph, stock, {}, 16,
            [&](const auto& candidate) {
                const auto actual = SimulationEngine::run(graph, stock, jobs, fleet, candidate, {});
                best = std::max(best, actual.completed);
            });
        require(best == 2, "A coupled carrier exchange must recover both obligations.");
    }
    {
        auto network = graph;
        addTestRoute(network, 98, 1, 4, 1, 1, 20);
        auto urgent = first;
        urgent.id = 82;
        urgent.destination = 4;
        urgent.requirements.minReliability = .95;
        auto alternate = ship;
        alternate.id++;
        alternate.reliability = .9;
        const std::vector<Mission> jobs{first, second, urgent};
        const std::vector<Spacecraft> fleet{ship, alternate};
        const std::vector<ResourceDemand> stock{{1, 12, 0, 1}, {2, 0, 0, 1},
            {3, 0, 0, 1}, {4, 0, 0, 1}};
        const std::vector<Mission> noAid;
        const InventoryPlanningInput input{stock, stock, noAid};
        const auto seed = MissionScheduler::schedule({first, second}, {ship}, network, {},
            false, {}, &input);
        require(seed.missionsScheduled == 2, "Expected the two-leg seed chain.");
        bool found = false;
        PlanImprover::reconstructChains(seed, jobs, fleet, network, stock, {}, 16,
            [&](const auto& candidate) {
                const auto actual = SimulationEngine::run(network, stock, jobs, fleet, candidate, {});
                found |= actual.completed == 3 && actual.inventoryFailures == 0;
            });
        require(found, "Transferring a dependent suffix must release the qualified carrier for the third mission.");
    }
    {
        auto network = graph;
        addTestRoute(network, 99, 2, 1, 1, 1, 20);
        auto bridge = first;
        bridge.id = 20;
        bridge.origin = 2;
        bridge.destination = 1;
        auto incumbent = first;
        incumbent.id = 21;
        incumbent.destination = 3;
        incumbent.cargoAmount = 4;
        auto carrier = ship;
        carrier.currentFuel = carrier.maxFuelCapacity = 20;
        const std::vector<ResourceDemand> stock{{1, 10, 0, 1}, {2, 0, 0, 1}, {3, 0, 0, 1}};
        const std::vector<Mission> jobs{first, bridge, incumbent};
        const std::vector<Spacecraft> fleet{carrier};
        const auto seed = MissionScheduler::schedule({incumbent}, fleet, network);
        int best = 0;
        PlanImprover::reconstructChains(seed, jobs, fleet, network, stock, {}, 24,
            [&](const auto& candidate) {
                const auto replay = SimulationEngine::run(network, stock, jobs, fleet, candidate, {});
                require(replay.failed == 0 && replay.inventoryFailures == 0,
                    "Reconstructed chains must respect fuel, time, and shared inventory.");
                best = std::max(best, replay.completed);
            });
        require(seed.missionsScheduled == 1 && best == 3,
            "Rebuilding a nonterminal chain must recover both dependent missions and retain the incumbent booking.");
    }
    second.deadline = 6;
    second.priority = first.priority + 1;
    const std::vector<ResourceDemand> chainBalances{{1, 6, 0, 1}, {2, 0, 0, 1}, {3, 0, 0, 1}};
    const std::vector<Mission> noAid;
    const InventoryPlanningInput chainPlanning{chainBalances, chainBalances, noAid};
    auto secondShip = ship;
    secondShip.id = 2;

    addTestRoute(graph, 5, 3, 4, 1, 1, 20);
    auto third = second;
    third.id = 3;
    third.origin = 3;
    third.destination = 4;
    third.priority = second.priority + 1;
    auto longChainBalances = chainBalances;
    longChainBalances.push_back({4, 0, 0, 1});
    const InventoryPlanningInput longChainCached{longChainBalances, longChainBalances, noAid};
    const InventoryPlanningInput longChainUncached{longChainBalances, longChainBalances, noAid, false};
    const auto longChain = MissionScheduler::schedule({first, second, third}, {ship}, graph,
        {}, false, {}, &longChainCached);
    requireSamePlan(MissionScheduler::schedule({first, second, third}, {ship}, graph,
        {}, false, {}, &longChainUncached), longChain);
    require(longChain.missionsScheduled == 2, "Cache changed the bounded three-leg retry outcome.");
    const auto improvedChain = PlanImprover::improve(longChain, {first, second, third}, {ship},
        graph, longChainBalances, {}, 30);
    const auto prunedRepair = PlanImprover::improve(longChain, {first, second, third}, {ship},
        graph, longChainBalances, {}, 30, false, true);
    requireSamePlan(prunedRepair, improvedChain);
    const auto chainActual = SimulationEngine::run(graph, longChainBalances, {first, second, third},
        {ship}, improvedChain, {});
    require(improvedChain.locallyRecovered == 1 && chainActual.completed == 3 &&
        chainActual.inventoryFailures == 0, "Local search must attain the three-obligation chain optimum.");

    GalaxyGraph constrained;
    for (const auto& [id, fuel, time] : std::vector<std::tuple<int, double, double>>{
        {1, 1, 12}, {2, 12, 1}, {3, 6, 6}}) {
        Route route{};
        route.id = id;
        route.from = 1;
        route.to = 2;
        route.distance = id == 2 ? 1 : 2;
        route.travelTime = time;
        route.fuelConsumption = fuel;
        route.reliability = 1;
        route.maxCapacity = 6;
        route.isAvailable = true;
        constrained.addRoute(route);
    }
    auto tight = first;
    tight.deadline = 6;
    auto lowFuel = ship;
    lowFuel.currentFuel = 6;
    const std::vector<Mission> tightJobs{tight};
    const auto missed = MissionScheduler::schedule(tightJobs, {lowFuel}, constrained, {}, false, {}, &chainPlanning);
    const auto found = PlanImprover::improve(missed, tightJobs, {lowFuel}, constrained, chainBalances, {}, 30);
    require(missed.missionsScheduled == 0 && found.missionsScheduled == 1 &&
        found.scheduled.front().routeIds == std::vector<int>{3} &&
        SimulationEngine::run(constrained, chainBalances, tightJobs, {lowFuel}, found, {}).completed == 1,
        "Only the middle route meets both six-unit bounds.");
    const auto reduction = benchmark::routeExtensionPrunedPercent(found);
    require(found.constrainedStatesExpanded > 0 && found.constrainedStatesExpanded <= found.nodesExplored &&
        found.prunedArcs > 0 && found.prunedArcs <= found.searchArcs && reduction &&
        *reduction == 100.0 * found.prunedArcs / found.searchArcs &&
        !benchmark::routeExtensionPrunedPercent(missed),
        "Constrained state work and immediate arc pruning must have separate counters.");

    const std::vector<ResourceDemand> donorTarget{{1, 6, 6, 1}, {2, 0, 0, 1}};
    const auto guarded = PlanImprover::improve(missed, tightJobs, {lowFuel}, constrained, donorTarget, {}, 30);
    require(guarded.missionsScheduled == 0, "An improvement cannot drain protected ending stock.");

    auto costly = ship;
    costly.operatingCost = 100;
    auto cheap = secondShip;
    cheap.operatingCost = 1;
    cheap.availableAt = 1;
    const auto incumbent = MissionScheduler::schedule({first}, {costly, cheap}, graph, {},
        true, {}, &chainPlanning);
    const auto relocated = PlanImprover::improve(incumbent, {first}, {costly, cheap}, graph,
        chainBalances, {}, 30);
    require(incumbent.scheduled.front().spacecraftId == costly.id &&
        relocated.scheduled.front().spacecraftId == cheap.id,
        "Equivalent timely service can be relocated to a cheaper ship.");
    auto simpleGraph = [](const std::vector<std::pair<int, int>>& links) {
        GalaxyGraph network;
        int id = 0;
        for (const auto& [from, to] : links) {
            Route route{};
            route.id = ++id;
            route.from = from;
            route.to = to;
            route.distance = route.travelTime = route.fuelConsumption = 1;
            route.reliability = 1;
            route.isAvailable = true;
            route.maxCapacity = 10;
            network.addRoute(route);
        }
        return network;
    };
    const auto loop = simpleGraph({{1, 2}, {2, 1}, {1, 3}});
    auto last = first;
    last.destination = 3;
    last.priority = 9;
    auto outbound = first;
    outbound.id = 2;
    outbound.priority = 2;
    auto inbound = outbound;
    inbound.id = 3;
    inbound.origin = 2;
    inbound.destination = 1;
    inbound.deadline = 8;
    const std::vector<Mission> resequence{last, outbound, inbound};
    const auto beforeLoop = MissionScheduler::schedule(resequence, {ship}, loop, {}, false, {}, &chainPlanning);
    const auto afterLoop = PlanImprover::improve(beforeLoop, resequence, {ship}, loop, chainBalances, {}, 30);
    require(beforeLoop.missionsScheduled == 1 && afterLoop.missionsScheduled == 3 &&
        SimulationEngine::run(loop, chainBalances, resequence, {ship}, afterLoop, {}).completed == 3,
        "A returning enabling pair can be inserted before the previous terminal leg.");

    auto exchangeGraph = simpleGraph({{1, 2}});
    Route longRoute = *exchangeGraph.findRoute(1);
    longRoute.id = 2;
    longRoute.to = 3;
    longRoute.distance = longRoute.travelTime = longRoute.fuelConsumption = 5;
    exchangeGraph.addRoute(longRoute);
    const std::vector<ResourceDemand> exchangeStock{{1, 12, 0, 1}, {2, 0, 0, 1}, {3, 0, 0, 1}};
    const InventoryPlanningInput exchangeInput{exchangeStock, exchangeStock, noAid};
    const std::vector<Mission> exchangeJobs{last, outbound};
    const auto beforeExchange = MissionScheduler::schedule(exchangeJobs, {costly, cheap}, exchangeGraph,
        {}, true, {}, &exchangeInput);
    const auto afterExchange = PlanImprover::improve(beforeExchange, exchangeJobs, {costly, cheap},
        exchangeGraph, exchangeStock, {}, 30);
    const auto exchanged = SimulationEngine::run(exchangeGraph, exchangeStock, exchangeJobs,
        {costly, cheap}, afterExchange, {});
    require(beforeExchange.scheduled.size() == 2 &&
        beforeExchange.scheduled.front().spacecraftId == costly.id && exchanged.completed == 2 &&
        exchanged.transportationCost == 105,
        "Swapping terminal assignments must realize the cheaper of the two feasible ship pairings.");

    const auto supplyGraph = simpleGraph({{1, 3}, {1, 4}, {2, 3}});
    auto x = first;
    x.destination = 3;
    x.cargoAmount = 5;
    x.priority = 2;
    auto y = x;
    y.id = 2;
    y.destination = 4;
    y.priority = 1;
    auto supplierB = secondShip;
    supplierB.currentLocation = 2;
    const std::vector<ResourceDemand> twoDonors{{1, 5, 0, 1}, {2, 5, 0, 1}, {3, 0, 5, 2}, {4, 0, 5, 1}};
    const std::vector<Mission> competingAid{x, y};
    const InventoryPlanningInput donorsPlan{twoDonors, twoDonors, competingAid};
    const auto greedyDonor = MissionScheduler::schedule(competingAid, {ship, supplierB}, supplyGraph,
        {}, false, {}, &donorsPlan);
    const auto localDonor = PlanImprover::improve(greedyDonor, competingAid, {ship, supplierB},
        supplyGraph, twoDonors, {}, 30);
    x.origin = 2;
    const auto donorWitness = MissionScheduler::schedule({x, y}, {ship, supplierB}, supplyGraph,
        {}, false, {}, &donorsPlan);
    require(localDonor.missionsScheduled == 1 && donorWitness.missionsScheduled == 2 &&
        SimulationEngine::run(supplyGraph, twoDonors, {x, y}, {ship, supplierB}, donorWitness, {}).deliveredAmount == 10,
        "Changing a committed aid supplier remains outside the local neighborhood.");
    std::cout << "Phase 2 exact fixtures: chain 3/3, constrained route 1/1, "
                 "scarcity guard 0/0, cheaper relocation and swap, terminal resequence 3/3, "
                 "donor counterexample 1/2.\n";
}
}
