#include "PlanImprover.h"
#include "PlanningBudget.h"
#include "InventoryReservations.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <queue>
#include <set>
#include <stdexcept>
#include <tuple>
#include <unordered_set>

namespace {
constexpr int moveLimit = 192;
constexpr int insertionLimit = 144;
constexpr int targetLimit = 64;
constexpr size_t nearbyLimit = 3;
constexpr int expansionLimit = 256;
constexpr size_t arcLimit = 4096;
constexpr size_t labelsPerVertex = 8;
constexpr size_t pathLimit = 3;
constexpr double tolerance = 1e-8;

struct Track {
    Spacecraft tail;
    std::vector<int> missions;
    std::vector<double> fuelBefore;
};

struct Label {
    int vertex;
    RouteMetrics metrics;
    double cost;
    size_t parent;
    int edge;
    bool active = true;
};

struct Leg {
    size_t track;
    int mission;
};

bool dominates(const Label& a, const Label& b) {
    return a.metrics.fuel <= b.metrics.fuel && a.metrics.time <= b.metrics.time && a.cost <= b.cost;
}

// Bounded multi-label search. A label records both constrained resources.
std::vector<PathResult> constrainedRoutes(const GalaxyGraph& graph, const Mission& mission,
    const Spacecraft& ship, const RouteWeights& weights, SchedulingResult& stats) {
    std::vector<PathResult> result;
    PlanningBudget::RouteWork work(true);
    if (!graph.hasLocation(mission.origin) || !graph.hasLocation(mission.destination) ||
        ship.currentLocation != mission.origin || ship.speed <= 0 ||
        ship.maxCargoCapacity < std::max(mission.cargoAmount, mission.requirements.minCargoCapacity) ||
        ship.maxFuelCapacity < mission.requirements.minFuelCapacity ||
        ship.speed < mission.requirements.minSpeed || ship.reliability < mission.requirements.minReliability ||
        ship.availableAt > mission.deadline)
        return result;
    const double timeLimit = (mission.deadline - ship.availableAt) * ship.speed;
    auto* memo = CandidateRouteMemo::forComponent(CandidateRouteMemo::Mode::Constrained);
    if (!std::isfinite(mission.cargoAmount) || !std::isfinite(ship.currentFuel) ||
        !std::isfinite(timeLimit) || !std::isfinite(weights.distance) ||
        !std::isfinite(weights.fuel) || !std::isfinite(weights.time) ||
        !std::isfinite(weights.risk) || !std::isfinite(weights.reliability))
        memo = nullptr;
    const CandidateRouteMemo::ConstrainedKey key{
        CandidateRouteMemo::key(graph, mission.origin, mission.destination, weights, mission.cargoAmount),
        ship.currentFuel, timeLimit};
    if (memo) {
        PlanningBudget::checkpoint();
        if (const auto* cached = memo->constrained.find(key))
            return *cached;
    }
    std::vector<Label> labels{{mission.origin, {}, 0, 0, 0}};
    std::unordered_map<int, std::vector<size_t>> frontier;
    frontier[mission.origin].push_back(0);
    using QueueItem = std::pair<double, size_t>;
    std::priority_queue<QueueItem, std::vector<QueueItem>, std::greater<QueueItem>> queue;
    queue.push({0, 0});
    int expanded = 0;
    size_t arcs = 0;
    while (!queue.empty() && expanded < expansionLimit && arcs < arcLimit && result.size() < pathLimit) {
        PlanningBudget::checkpoint();
        const auto index = queue.top().second;
        queue.pop();
        const auto current = labels[index];
        if (!current.active)
            continue;
        ++expanded;
        ++stats.nodesExplored;
        ++stats.constrainedStatesExpanded;
        ++work.states;
        if (current.vertex == mission.destination) {
            PathResult path;
            path.found = true;
            path.metrics = current.metrics;
            path.totalCost = current.cost;
            for (auto i = index; i != 0; i = labels[i].parent) {
                path.path.push_back(labels[i].vertex);
                path.routeIds.push_back(labels[i].edge);
            }
            path.path.push_back(mission.origin);
            std::reverse(path.path.begin(), path.path.end());
            std::reverse(path.routeIds.begin(), path.routeIds.end());
            result.push_back(std::move(path));
            continue;
        }
        for (const auto& edge : graph.getRoutes(current.vertex)) {
            if (arcs == arcLimit)
                break;
            ++arcs;
            ++stats.searchArcs;
            ++work.edges;
            if (!Dijkstra::usable(edge, mission.cargoAmount)) {
                ++stats.prunedArcs;
                ++work.pruned;
                continue;
            }
            Label next{edge.to, current.metrics, current.cost, index, edge.id};
            next.metrics.add(edge);
            next.cost += Dijkstra::edgeCost(edge, weights);
            if (!std::isfinite(next.cost) || !std::isfinite(next.metrics.distance) ||
                next.metrics.fuel > ship.currentFuel || next.metrics.time > timeLimit) {
                ++stats.prunedArcs;
                ++work.pruned;
                continue;
            }
            auto& at = frontier[edge.to];
            if (std::any_of(at.begin(), at.end(), [&](size_t i) { return dominates(labels[i], next); })) {
                ++stats.prunedArcs;
                ++work.pruned;
                continue;
            }
            const auto survivors = std::count_if(at.begin(), at.end(),
                [&](size_t i) { return !dominates(next, labels[i]); });
            if (static_cast<size_t>(survivors) >= labelsPerVertex) {
                ++stats.prunedArcs;
                ++work.pruned;
                continue;
            }
            std::erase_if(at, [&](size_t i) {
                if (!dominates(next, labels[i]))
                    return false;
                labels[i].active = false;
                return true;
            });
            at.push_back(labels.size());
            queue.push({next.cost, labels.size()});
            labels.push_back(next);
        }
    }
    if (memo) {
        size_t payload = result.capacity() * sizeof(PathResult);
        for (const auto& path : result)
            payload += CandidateRouteMemo::payload(path);
        memo->constrained.remember(key, result, payload);
    }
    return result;
}

double value(const Mission& mission, const Spacecraft& ship, const RouteMetrics& route) {
    return std::max(0, mission.priority) * mission.cargoAmount -
        0.01 * ship.operatingCost * route.distance - route.risk;
}
}

void PlanImprover::reconstructChains(const SchedulingResult& seed, const std::vector<Mission>& missions,
    const std::vector<Spacecraft>& ships, const GalaxyGraph& graph,
    const std::vector<ResourceDemand>& inventory, const RouteWeights& weights,
    size_t trialBudget, const std::function<void(const SchedulingResult&)>& consider,
    size_t targetOffset, const std::vector<Event>& supplyEvents, ReconstructionWork* diagnostic, bool allowReplacement, bool scalable, const std::unordered_set<int>& shortageTargets) {
    const bool localOnly = scalable && missions.size() >= 5000;
    const bool extreme = scalable && missions.size() >= 50000;
    struct Position { Spacecraft state; size_t offset; };
    std::map<int, std::vector<size_t>> chains;
    std::unordered_map<int, const Mission*> jobs;
    std::unordered_map<int, std::vector<Position>> positions;
    std::map<InventoryReservations::Key, std::vector<Position>> reservationsByPickup;
    std::map<std::pair<int, int>, std::vector<const Mission*>> bridgesByEndpoints;
    std::unordered_set<int> assigned;
    std::unordered_map<int, std::vector<const RepositioningFlight*>> emptyByCarrier;
    for (const auto& flight : seed.repositioning)
        emptyByCarrier[flight.spacecraftId].push_back(&flight);
    for (auto& [id, flights] : emptyByCarrier)
        std::stable_sort(flights.begin(), flights.end(), [](const auto* a, const auto* b) {
            return a->departureTime < b->departureTime;
        });
    InventoryReservations ledger(inventory);
    std::map<InventoryReservations::Key, double> production;
    for (const auto& account : inventory)
        production.emplace(InventoryReservations::Key{account.planetId, account.type}, account.production);
    auto ordered = supplyEvents;
    std::stable_sort(ordered.begin(), ordered.end(),
        [](const auto& a, const auto& b) { return a.eventTime < b.eventTime; });
    for (const auto& event : ordered) {
        const auto found = production.find({event.affectedObjectId, event.resourceType});
        if (found == production.end() || !std::isfinite(event.severity) ||
                !std::isfinite(event.eventTime) || event.eventTime < 0)
            continue;
        double delta;
        if (event.constructionCompletionOnly)
            continue;
        if (event.eventType == EventType::ConstructionCompleted)
            delta = std::max(0.0, event.severity);
        else if (event.eventType == EventType::ResourceProductionDecrease)
            delta = -found->second * std::clamp(event.severity, 0.0, 1.0);
        else
            continue;
        found->second += delta;
        ledger.addRateChange(found->first.first, found->first.second, event.eventTime, delta);
    }
    for (const auto& mission : missions)
        jobs.emplace(mission.id, &mission);
    const auto origin = [&](const Mission& job) {
        const auto revised = seed.revisedOrigins.find(job.id);
        return revised == seed.revisedOrigins.end() ? job.origin : revised->second;
    };
    for (size_t i = 0; i < seed.scheduled.size(); ++i) {
        PlanningBudget::checkpoint();
        const auto& row = seed.scheduled[i];
        const auto& job = *jobs.at(row.missionId);
        assigned.insert(job.id);
        chains[row.spacecraftId].push_back(i);
        if (!ledger.adjust(origin(job), job.destination, job.cargoType,
                row.departureTime, row.arrivalTime, job.cargoAmount))
            return;
    }
    if (!ledger.feasible()) {
        if (diagnostic)
            diagnostic->seedInventoryRejected = true;
        return;
    }
    for (const auto& ship : ships) {
        const auto& chain = chains[ship.id];
        const auto& flights = emptyByCarrier[ship.id];
        size_t nextFlight = 0;
        auto state = ship;
        positions[state.currentLocation].push_back({state, 0});
        for (size_t i = 0; i < chain.size(); ++i) {
            const auto& row = seed.scheduled[chain[i]];
            if (allowReplacement) {
                const auto& job = *jobs.at(row.missionId);
                reservationsByPickup[{origin(job), job.cargoType}].push_back({state, i});
            }
            while (nextFlight < flights.size() && flights[nextFlight]->departureTime <= row.departureTime) {
                const auto& flight = *flights[nextFlight++];
                RouteMetrics route;
                if (state.currentLocation != flight.origin || state.availableAt > flight.departureTime ||
                    state.speed <= 0 || !Dijkstra::measure(graph, flight.routeIds, flight.origin,
                        flight.destination, 0, route) || route.fuel > state.currentFuel)
                    return;
                state.availableAt = flight.departureTime + route.time / state.speed;
                if (state.availableAt > flight.arrivalDeadline)
                    return;
                state.currentFuel -= route.fuel;
                state.currentLocation = flight.destination;
            }
            if (state.availableAt > row.departureTime || state.currentFuel < row.fuelUsed ||
                state.currentLocation != origin(*jobs.at(row.missionId)))
                return;
            state.currentLocation = jobs.at(row.missionId)->destination;
            state.availableAt = row.arrivalTime;
            state.currentFuel -= row.fuelUsed;
            positions[state.currentLocation].push_back({state, i + 1});
        }
    }
    std::vector<const Mission*> pending;
    for (const auto& job : missions)
        if (!assigned.contains(job.id)) {
            pending.push_back(&job);
            bridgesByEndpoints[{origin(job), job.destination}].push_back(&job);
        }
    if (extreme) {
        // Prioritize opportunities with stock and a carrier free at pickup.
        // The remaining missions stay in the cursor's second tier.
        std::unordered_set<int> ready;
        for (const auto* job : pending) {
            PlanningBudget::checkpoint();
            const auto slots = positions.find(origin(*job));
            if (slots == positions.end() || !ledger.canPossiblyShip(origin(*job), job->destination,
                    job->cargoType, job->cargoAmount, job->deadline))
                continue;
            Mission pickup = *job;
            pickup.origin = origin(*job);
            if (std::any_of(slots->second.begin(), slots->second.end(), [&](const auto& slot) {
                    double arrival;
                    return slot.offset == chains.at(slot.state.id).size() &&
                        MissionScheduler::feasible(pickup, slot.state, slot.state.availableAt, {}, arrival);
                }))
                ready.insert(job->id);
        }
        std::stable_partition(pending.begin(), pending.end(), [&](const Mission* job) {
            return ready.contains(job->id);
        });
        std::stable_partition(pending.begin(), pending.end(), [&](const Mission* job) {
            return shortageTargets.contains(job->id) && ready.contains(job->id);
        });
    }
    if (!extreme)
    std::stable_sort(pending.begin(), pending.end(), [](const Mission* a, const Mission* b) {
        return MissionScheduler::serviceValue(*a) > MissionScheduler::serviceValue(*b);
    });
    if (!pending.empty())
        std::rotate(pending.begin(), pending.begin() + targetOffset % pending.size(), pending.end());
    const bool reuseBounds = CandidateRouteMemo::canReuseBounds(graph);
    const auto reversed = allowReplacement && !localOnly && !reuseBounds ? graph.reversed() : GalaxyGraph{};
    const size_t pass = pending.empty() ? 0 : targetOffset / pending.size();
    std::unordered_map<int, std::vector<const Mission*>> onward;
    if (scalable)
        for (const auto* mission : pending)
            onward[origin(*mission)].push_back(mission);
    const size_t targetBudget = localOnly ? trialBudget * 8 : trialBudget;
    size_t visitedTargets = 0;
    std::map<int, std::vector<PathResult>> loadedFallback;
    for (const auto* target : pending) {
        PlanningBudget::checkpoint();
        if (allowReplacement && visitedTargets == targetBudget)
            break;
        ++visitedTargets;
        if (diagnostic) ++diagnostic->targets;
        // An untouched source with insufficient projected supply cannot
        // support this insertion. Keep it eligible if a pending delivery
        // can act as a connector in another trial.
        if (!allowReplacement && !ledger.canPossiblyShip(origin(*target), target->destination,
                target->cargoType, target->cargoAmount, target->deadline))
            continue;
        const auto found = positions.find(origin(*target));
        std::vector<Position> candidates;
        if (found != positions.end())
            candidates = found->second;
        if (missions.size() < 5000)
            for (const auto& [location, slots] : positions)
                if (location != origin(*target))
                    for (const auto& slot : slots)
                        if (slot.state.availableAt < target->deadline &&
                            slot.state.maxCargoCapacity >= std::max(target->cargoAmount,
                                target->requirements.minCargoCapacity) &&
                            slot.state.reliability >= target->requirements.minReliability)
                            candidates.push_back(slot);
        if (allowReplacement && !localOnly) {
            const auto pickup = reuseBounds ? Dijkstra::candidateTimeBounds(graph, origin(*target)) :
                std::make_shared<const TravelTimeBounds>(Dijkstra::reverseTimeBounds(reversed, origin(*target)));
            const auto delivery = reuseBounds ? Dijkstra::candidateTimeBounds(graph, target->destination) :
                std::make_shared<const TravelTimeBounds>(Dijkstra::reverseTimeBounds(reversed, target->destination));
            const auto loaded = delivery->time.find(origin(*target));
            if (loaded == delivery->time.end()) {
                if (diagnostic) ++diagnostic->routeFailures;
                continue;
            }
            auto lowerArrival = [&](const Position& slot) {
                const auto approach = pickup->time.find(slot.state.currentLocation);
                return approach == pickup->time.end() || slot.state.speed <= 0 ?
                    std::numeric_limits<double>::infinity() : slot.state.availableAt +
                    (approach->second + loaded->second) / slot.state.speed;
            };
            std::erase_if(candidates, [&](const Position& slot) {
                if (lowerArrival(slot) <= target->deadline + 1e-9)
                    return false;
                if (diagnostic) {
                    if (pickup->time.contains(slot.state.currentLocation)) ++diagnostic->emptyDeadline;
                    else ++diagnostic->emptyRoute;
                }
                return true;
            });
            std::stable_sort(candidates.begin(), candidates.end(), [&](const Position& a, const Position& b) {
                return std::tuple{a.offset != chains.at(a.state.id).size(), lowerArrival(a), a.state.id, a.offset} <
                    std::tuple{b.offset != chains.at(b.state.id).size(), lowerArrival(b), b.state.id, b.offset};
            });
        }
        if (extreme) {
            std::stable_sort(candidates.begin(), candidates.end(), [&](const Position& a, const Position& b) {
                return std::tuple{a.offset != chains.at(a.state.id).size(), -a.state.currentFuel,
                           a.state.availableAt, a.state.id} <
                       std::tuple{b.offset != chains.at(b.state.id).size(), -b.state.currentFuel,
                           b.state.availableAt, b.state.id};
            });
        } else if (scalable && pass % 2 == 1)
            std::stable_sort(candidates.begin(), candidates.end(), [](const Position& a, const Position& b) {
                return std::tie(a.state.operatingCost, a.state.availableAt, a.state.id) <
                    std::tie(b.state.operatingCost, b.state.availableAt, b.state.id);
            });
        const bool enableEmpty = missions.size() < 5000;
        size_t targetTrials = localOnly ? 2 : (allowReplacement ? 12 : (targetOffset || diagnostic ? 4 : trialBudget));
        for (const auto& position : candidates) {
            if (!trialBudget)
                return;
            if (!targetTrials) {
                if (diagnostic) ++diagnostic->trialLimit;
                break;
            }
            PlanningBudget::checkpoint();
            const auto& chain = chains.at(position.state.id);
            const auto& state = position.state;
            double earliest;
            Mission first = *target;
            first.origin = origin(first);
            auto atOrigin = state;
            atOrigin.currentLocation = first.origin;
            if (!MissionScheduler::feasible(first, atOrigin, state.availableAt, {}, earliest)) {
                if (diagnostic) ++diagnostic->requirements;
                continue;
            }
            const size_t offset = position.offset;
            const Mission* successor = offset < chain.size() ?
                jobs.at(seed.scheduled[chain[offset]].missionId) : nullptr;
            const auto trial = [&](const Mission* bridge, size_t skip, const Position* transfer = nullptr,
                bool moveSuffix = false, bool exchange = false, const Position* third = nullptr,
                bool dropThird = false) {
                if (!trialBudget || !targetTrials)
                    return;
                --trialBudget;
                --targetTrials;
                PlanningBudget::countState(PlanningBudget::StateVisit::Reconstruction);
                if (diagnostic) {
                    ++diagnostic->trials;
                    if (diagnostic->attemptedMissions.empty() || diagnostic->attemptedMissions.back() != first.id)
                        diagnostic->attemptedMissions.push_back(first.id);
                }
                PlanningBudget::checkpoint();
                std::vector<InventoryReservations::Key> accounts;
                const auto touch = [&](const Mission& job) {
                    accounts.emplace_back(origin(job), job.cargoType);
                    accounts.emplace_back(job.destination, job.cargoType);
                };
                touch(first);
                if (bridge)
                    touch(*bridge);
                for (size_t i = offset; i < chain.size(); ++i)
                    touch(*jobs.at(seed.scheduled[chain[i]].missionId));
                const auto* receiving = transfer ? &chains.at(transfer->state.id) : nullptr;
                if (receiving)
                    for (size_t i = transfer->offset; i < receiving->size(); ++i)
                        touch(*jobs.at(seed.scheduled[(*receiving)[i]].missionId));
                const auto* thirdChain = third ? &chains.at(third->state.id) : nullptr;
                if (thirdChain)
                    for (size_t i = third->offset; i < thirdChain->size(); ++i)
                        touch(*jobs.at(seed.scheduled[(*thirdChain)[i]].missionId));
                auto inventoryTrial = ledger.subset(accounts);
                if (thirdChain)
                    for (size_t i = third->offset; i < thirdChain->size(); ++i) {
                        const auto& row = seed.scheduled[(*thirdChain)[i]];
                        const auto& job = *jobs.at(row.missionId);
                        if (!inventoryTrial.adjust(origin(job), job.destination, job.cargoType,
                                row.departureTime, row.arrivalTime, -job.cargoAmount))
                            return;
                    }
                for (size_t i = offset; i < chain.size(); ++i) {
                    const auto& row = seed.scheduled[chain[i]];
                    const auto& job = *jobs.at(row.missionId);
                    if (!inventoryTrial.adjust(origin(job), job.destination, job.cargoType,
                            row.departureTime, row.arrivalTime, -job.cargoAmount))
                        return;
                }
                if (receiving)
                    for (size_t i = transfer->offset; i < receiving->size(); ++i) {
                        const auto& row = seed.scheduled[(*receiving)[i]];
                        const auto& job = *jobs.at(row.missionId);
                        if (!inventoryTrial.adjust(origin(job), job.destination, job.cargoType,
                                row.departureTime, row.arrivalTime, -job.cargoAmount))
                            return;
                    }
                SchedulingResult work;
                struct Job { const Mission* mission; const ScheduledMission* prior; };
                std::vector<Job> sequence{{&first, nullptr}};
                if (bridge)
                    sequence.push_back({bridge, nullptr});
                if (exchange)
                    for (size_t i = transfer->offset; i < receiving->size(); ++i) {
                        const auto& row = seed.scheduled[(*receiving)[i]];
                        sequence.push_back({jobs.at(row.missionId), &row});
                    }
                for (size_t i = moveSuffix ? chain.size() : offset + skip; i < chain.size(); ++i) {
                    const auto& row = seed.scheduled[chain[i]];
                    sequence.push_back({jobs.at(row.missionId), &row});
                }
                const size_t transferIndex = sequence.size();
                if (transfer) {
                    const size_t end = moveSuffix ? chain.size() : offset + 1;
                    for (size_t i = offset; i < end; ++i) {
                        const auto& row = seed.scheduled[chain[i]];
                        sequence.push_back({jobs.at(row.missionId), &row});
                    }
                    for (size_t i = exchange ? receiving->size() : transfer->offset; i < receiving->size(); ++i) {
                        const auto& row = seed.scheduled[(*receiving)[i]];
                        sequence.push_back({jobs.at(row.missionId), &row});
                    }
                }
                const size_t thirdIndex = sequence.size();
                if (thirdChain)
                    for (size_t i = third->offset + (dropThird ? 1 : 0); i < thirdChain->size(); ++i) {
                        const auto& row = seed.scheduled[(*thirdChain)[i]];
                        sequence.push_back({jobs.at(row.missionId), &row});
                    }
                if (sequence.size() > 64) {
                    if (diagnostic) ++diagnostic->chainLimit;
                    return;
                }
                // Bound route/departure branching per trial, including failed prefixes.
                size_t branches = sequence.size() * 4 + 8;
                const std::array<size_t, 3> ends{transferIndex, thirdIndex, sequence.size()};
                const auto book = [&](auto&& self, std::array<size_t, 3> cursor,
                    const std::array<Spacecraft, 3>& states) -> bool {
                    PlanningBudget::checkpoint();
                    if (cursor == ends)
                        return inventoryTrial.feasible();
                    const auto tryLeg = [&](size_t chainIndex, size_t carrier) {
                        PlanningBudget::countState(PlanningBudget::StateVisit::PartialPlan);
                        const size_t index = cursor[chainIndex];
                        auto ship = states[carrier];
                        if (!branches) {
                            if (diagnostic) ++diagnostic->branchLimit;
                            return false;
                        }
                        --branches;
                        Mission job = *sequence[index].mission;
                        const auto* previous = sequence[index].prior;
                        job.origin = origin(job);
                        double arrival;
                        auto pickupState = ship;
                        pickupState.currentLocation = job.origin;
                        if (!MissionScheduler::feasible(job, pickupState, ship.availableAt, {}, arrival))
                            return false;
                        std::optional<RepositioningFlight> empty;
                        if (ship.currentLocation != job.origin) {
                            if (!enableEmpty || ship.speed <= 0)
                                return false;
                            for (const auto& criterion : {RouteWeights{0, 1, 0}, RouteWeights{0, 0, 1}}) {
                                const auto route = Dijkstra::findShortestPath(graph, ship.currentLocation,
                                    job.origin, criterion, 0);
                                const double end = ship.availableAt + route.metrics.time / ship.speed;
                                if (!route.found || route.metrics.fuel > ship.currentFuel ||
                                    end <= ship.availableAt || end >= job.deadline) {
                                    if (diagnostic) {
                                        if (!route.found) ++diagnostic->emptyRoute;
                                        else if (route.metrics.fuel > ship.currentFuel) ++diagnostic->emptyFuel;
                                        else ++diagnostic->emptyDeadline;
                                    }
                                    continue;
                                }
                                empty = RepositioningFlight{ship.id, ship.currentLocation, job.origin,
                                    ship.availableAt, end, route.routeIds, criterion};
                                ship.currentLocation = job.origin;
                                ship.currentFuel -= route.metrics.fuel;
                                ship.availableAt = end;
                                break;
                            }
                            if (!empty)
                                return false;
                        }
                        if (!MissionScheduler::feasible(job, ship, ship.availableAt, {}, arrival)) {
                            if (diagnostic) ++diagnostic->requirements;
                            return false;
                        }
                        if (!inventoryTrial.canPossiblyShip(job.origin, job.destination,
                                job.cargoType, job.cargoAmount, job.deadline)) {
                            if (diagnostic) ++diagnostic->inventory;
                            return false;
                        }
                        const auto criteria = job.routeWeights.value_or(weights);
                        std::vector<PathResult> paths;
                        if (localOnly) {
                            for (const auto& edge : graph.getRoutes(job.origin)) {
                                if (edge.to != job.destination || !Dijkstra::usable(edge, job.cargoAmount))
                                    continue;
                                RouteMetrics metrics;
                                metrics.add(edge);
                                if (MissionScheduler::feasible(job, ship, ship.availableAt, metrics, arrival))
                                    paths.push_back({true, Dijkstra::edgeCost(edge, criteria),
                                        {job.origin, job.destination}, 0, 0, {edge.id}, metrics});
                            }
                            if (paths.empty()) {
                                // Probe short paths before spending labels on unrelated branches.
                                size_t inspected = 0;
                                for (const auto& firstEdge : graph.getRoutes(job.origin)) {
                                    if (inspected >= arcLimit)
                                        break;
                                    PlanningBudget::checkpoint();
                                    if (!Dijkstra::usable(firstEdge, job.cargoAmount))
                                        continue;
                                    for (const auto& secondEdge : graph.getRoutes(firstEdge.to)) {
                                        if (++inspected > arcLimit)
                                            break;
                                        if (secondEdge.to != job.destination ||
                                            !Dijkstra::usable(secondEdge, job.cargoAmount))
                                            continue;
                                        RouteMetrics metrics;
                                        metrics.add(firstEdge);
                                        metrics.add(secondEdge);
                                        if (MissionScheduler::feasible(job, ship, ship.availableAt, metrics, arrival))
                                            paths.push_back({true, Dijkstra::edgeCost(firstEdge, criteria) +
                                                Dijkstra::edgeCost(secondEdge, criteria),
                                                {job.origin, firstEdge.to, job.destination}, 0, 0,
                                                {firstEdge.id, secondEdge.id}, metrics});
                                    }
                                }
                            }
                            std::stable_sort(paths.begin(), paths.end(), [](const auto& a, const auto& b) {
                                return std::tie(a.metrics.fuel, a.totalCost) < std::tie(b.metrics.fuel, b.totalCost);
                            });
                        }
                        if (paths.empty())
                            paths = constrainedRoutes(graph, job, ship, criteria, work);
                        if (paths.empty() && localOnly) {
                            auto [cached, inserted] = loadedFallback.try_emplace(job.id);
                            if (inserted) {
                            for (const auto& criterion : {RouteWeights{0, 1, 0}, RouteWeights{0, 0, 1}}) {
                                auto path = Dijkstra::findShortestPath(graph, job.origin, job.destination,
                                    criterion, job.cargoAmount);
                                if (path.found &&
                                        std::none_of(cached->second.begin(), cached->second.end(), [&](const auto& prior) {
                                            return prior.routeIds == path.routeIds;
                                        }))
                                    cached->second.push_back(std::move(path));
                            }
                            }
                            for (const auto& path : cached->second)
                                if (MissionScheduler::feasible(job, ship, ship.availableAt, path.metrics, arrival))
                                    paths.push_back(path);
                        }
                        if (previous) {
                            PathResult old;
                            old.path = previous->path;
                            old.routeIds = previous->routeIds;
                            if (Dijkstra::measure(graph, old.routeIds, job.origin, job.destination, job.cargoAmount, old.metrics)) {
                                std::erase_if(paths, [&](const auto& path) { return path.routeIds == old.routeIds; });
                                paths.insert(paths.begin(), std::move(old));
                            }
                        }
                        if (paths.empty() && diagnostic)
                            ++diagnostic->routeFailures;
                        for (auto& path : paths) {
                            const double duration = path.metrics.time / ship.speed;
                            for (double departure : inventoryTrial.departures(job.origin, job.destination,
                                job.cargoType, ship.availableAt, job.deadline - duration, duration, job.cargoAmount)) {
                                if (!MissionScheduler::feasible(job, ship, departure, path.metrics, arrival) ||
                                    !inventoryTrial.reserve(job.origin, job.destination, job.cargoType,
                                        departure, arrival, job.cargoAmount, true)) {
                                    if (diagnostic)
                                        ++diagnostic->reservationFailures;
                                    continue;
                                }
                                work.scheduled.push_back({job.id, ship.id, departure, arrival, path.metrics.fuel,
                                    path.path, path.routeIds, criteria,
                                    FlightEstimate::from(path.metrics, departure, ship.speed)});
                                auto next = ship;
                                next.currentLocation = job.destination;
                                next.currentFuel -= path.metrics.fuel;
                                next.availableAt = arrival;
                                if (empty)
                                    work.repositioning.push_back(*empty);
                                auto nextCursor = cursor;
                                auto nextStates = states;
                                ++nextCursor[chainIndex];
                                nextStates[carrier] = next;
                                if (self(self, nextCursor, nextStates))
                                    return true;
                                if (empty)
                                    work.repositioning.pop_back();
                                work.scheduled.pop_back();
                                if (!inventoryTrial.adjust(job.origin, job.destination, job.cargoType,
                                        departure, arrival, -job.cargoAmount))
                                    throw std::logic_error("Cannot roll back a checked chain reservation.");
                            }
                        }
                        return false;
                    };
                    for (size_t i = 0; i < cursor.size(); ++i)
                        if (cursor[i] < ends[i] && tryLeg(i, i))
                            return true;
                    if (third)
                        for (size_t i = 0; i < cursor.size(); ++i)
                            if (cursor[i] < ends[i])
                                for (size_t carrier = 0; carrier < states.size(); ++carrier)
                                    if (carrier != i && (carrier != 1 || transfer) && tryLeg(i, carrier))
                                        return true;
                    return false;
                };
                if (!book(book, {0, transferIndex, thirdIndex},
                        {state, transfer ? transfer->state : state, third ? third->state : state}))
                    return;
                auto candidate = seed;
                std::erase_if(candidate.repositioning, [&](const auto& flight) {
                    return (flight.spacecraftId == state.id && flight.departureTime >= state.availableAt) ||
                        (transfer && flight.spacecraftId == transfer->state.id &&
                            flight.departureTime >= transfer->state.availableAt) ||
                        (third && flight.spacecraftId == third->state.id &&
                            flight.departureTime >= third->state.availableAt);
                });
                candidate.repositioning.insert(candidate.repositioning.end(),
                    work.repositioning.begin(), work.repositioning.end());
                std::unordered_set<int> removed;
                for (size_t i = offset; i < chain.size(); ++i)
                    removed.insert(seed.scheduled[chain[i]].missionId);
                if (receiving)
                    for (size_t i = transfer->offset; i < receiving->size(); ++i)
                        removed.insert(seed.scheduled[(*receiving)[i]].missionId);
                if (thirdChain)
                    for (size_t i = third->offset; i < thirdChain->size(); ++i)
                        removed.insert(seed.scheduled[(*thirdChain)[i]].missionId);
                std::erase_if(candidate.scheduled, [&](const auto& row) { return removed.contains(row.missionId); });
                candidate.scheduled.insert(candidate.scheduled.end(), work.scheduled.begin(), work.scheduled.end());
                std::stable_sort(candidate.scheduled.begin(), candidate.scheduled.end(),
                    [](const auto& a, const auto& b) { return a.departureTime < b.departureTime; });
                candidate.missionsScheduled = static_cast<int>(candidate.scheduled.size());
                candidate.nodesExplored += work.nodesExplored;
                candidate.constrainedStatesExpanded += work.constrainedStatesExpanded;
                candidate.searchArcs += work.searchArcs;
                candidate.prunedArcs += work.prunedArcs;
                consider(candidate);
            };
            if (!successor || first.destination == origin(*successor) || enableEmpty)
                trial(nullptr, 0);
            if (allowReplacement && successor)
                trial(nullptr, 1);
            if (allowReplacement && targetTrials && trialBudget) {
                // Release a shared stock reservation on another carrier, then rebuild its suffix.
                const auto atPickup = reservationsByPickup.find({first.origin, first.cargoType});
                if (atPickup != reservationsByPickup.end())
                    for (const auto& slot : atPickup->second) {
                        if (!targetTrials || !trialBudget)
                            break;
                        const auto& otherChain = chains.at(slot.state.id);
                        if (slot.state.id == state.id || slot.offset == otherChain.size())
                            continue;
                        trial(nullptr, 0, nullptr, false, false, &slot, true);
                    }
            }
            if (!successor) {
                if (scalable) {
                    const auto nextJobs = onward.find(first.destination);
                    if (nextJobs != onward.end())
                        for (const auto* next : nextJobs->second) {
                            if (!trialBudget || !targetTrials)
                                break;
                            if (next->id != first.id)
                                trial(next, 0);
                        }
                }
                continue;
            }
            const auto alternatives = positions.find(origin(*successor));
            if (alternatives != positions.end())
                for (const auto& carrier : alternatives->second) {
                    if (!trialBudget)
                        return;
                    if (!targetTrials)
                        break;
                    PlanningBudget::checkpoint();
                    double arrival;
                    if (carrier.state.id != state.id &&
                        MissionScheduler::feasible(*successor, carrier.state, carrier.state.availableAt, {}, arrival)) {
                        const auto& receiving = chains.at(carrier.state.id);
                        const bool atTail = carrier.offset == receiving.size();
                        const int nextOrigin = atTail ? -1 :
                            origin(*jobs.at(seed.scheduled[receiving[carrier.offset]].missionId));
                        if (first.destination == successor->destination &&
                            (atTail || successor->destination == nextOrigin))
                            trial(nullptr, 1, &carrier);
                        const auto& tail = *jobs.at(seed.scheduled[chain.back()].missionId);
                        if ((first.destination != successor->destination || offset + 1 < chain.size()) &&
                            (atTail || tail.destination == nextOrigin))
                            trial(nullptr, 1, &carrier, true);
                        if (enableEmpty && !atTail) {
                            // The displaced carrier's next pickup identifies
                            // other chains competing for the same location.
                            const auto nearby = positions.find(nextOrigin);
                            if (nearby != positions.end()) {
                                size_t checked = 0;
                                for (const auto& other : nearby->second) {
                                    if (other.state.id == state.id || other.state.id == carrier.state.id ||
                                        other.offset == chains.at(other.state.id).size())
                                        continue;
                                    trial(nullptr, 1, &carrier, true, false, &other);
                                    if (++checked == 2 || !trialBudget)
                                        break;
                                }
                            }
                        }
                        if (!atTail) {
                            const auto connectors = bridgesByEndpoints.find({first.destination, nextOrigin});
                            if (connectors != bridgesByEndpoints.end())
                                for (const auto* connector : connectors->second) {
                                    if (!trialBudget)
                                        return;
                                    trial(connector, 1, &carrier, true, true);
                                }
                        }
                    }
                }
            if (first.destination == successor->destination)
                trial(nullptr, 1);
            const auto bridges = bridgesByEndpoints.find({first.destination, origin(*successor)});
            if (bridges != bridgesByEndpoints.end())
                for (const auto* bridge : bridges->second) {
                    if (!trialBudget)
                        return;
                    if (bridge->id != first.id)
                        trial(bridge, 0);
                }
        }
    }
}

SchedulingResult PlanImprover::improve(SchedulingResult plan, const std::vector<Mission>& missions,
    const std::vector<Spacecraft>& ships, const GalaxyGraph& graph,
    const std::vector<ResourceDemand>& inventory, const RouteWeights& weights, double horizon,
    bool benefitAware, bool pruneStock) {
    const auto legValue = benefitAware ? MissionScheduler::bookingValue : value;
    for (double weight : {weights.distance, weights.fuel, weights.time, weights.risk, weights.reliability})
        if (!std::isfinite(weight) || weight < 0)
            return plan;
    if (!std::isfinite(horizon) || horizon < 0)
        return plan;
    InventoryReservations ledger(inventory);
    std::map<int, Mission> jobs;
    std::map<int, ScheduledMission> assignments;
    std::map<int, size_t> shipIndex;
    std::vector<Track> tracks;
    for (const auto& ship : ships) {
        if (!shipIndex.emplace(ship.id, tracks.size()).second)
            return plan;
        tracks.push_back({ship, {}, {}});
    }
    for (auto mission : missions) {
        if (const auto revised = plan.revisedOrigins.find(mission.id); revised != plan.revisedOrigins.end())
            mission.origin = revised->second;
        if (!jobs.emplace(mission.id, mission).second)
            return plan;
    }
    for (const auto& leg : plan.scheduled) {
        const auto& mission = jobs.at(leg.missionId);
        auto& track = tracks.at(shipIndex.at(leg.spacecraftId));
        track.missions.push_back(leg.missionId);
        track.fuelBefore.push_back(track.tail.currentFuel);
        track.tail.availableAt = leg.arrivalTime;
        track.tail.currentLocation = mission.destination;
        track.tail.currentFuel -= leg.fuelUsed;
        assignments.emplace(leg.missionId, leg);
        if (!ledger.adjust(mission.origin, mission.destination, mission.cargoType,
                leg.departureTime, leg.arrivalTime, mission.cargoAmount))
            return plan;
    }
    if (!ledger.feasible())
        return plan;

    std::set<int> originalRejected(plan.rejectedMissionIds.begin(), plan.rejectedMissionIds.end());
    std::set<int> pending = originalRejected;
    std::map<int, std::vector<int>> incoming, outgoing;
    std::vector<int> targets(pending.begin(), pending.end());
    std::erase_if(targets, [&](int id) {
        const auto& m = jobs.at(id);
        return !std::isfinite(m.deadline) || m.deadline < 0 ||
            !std::isfinite(m.cargoAmount) || m.cargoAmount <= 0 ||
            !graph.hasLocation(m.origin) || !graph.hasLocation(m.destination);
    });
    std::sort(targets.begin(), targets.end(), [&](int a, int b) {
        const auto& x = jobs.at(a);
        const auto& y = jobs.at(b);
        if (benefitAware && MissionScheduler::serviceValue(x) != MissionScheduler::serviceValue(y))
            return MissionScheduler::serviceValue(x) > MissionScheduler::serviceValue(y);
        if (x.priority != y.priority)
            return x.priority > y.priority;
        return std::tie(x.deadline, x.id) < std::tie(y.deadline, y.id);
    });
    for (int id : targets) {
        PlanningBudget::checkpoint();
        incoming[jobs.at(id).destination].push_back(id);
        if (benefitAware)
            outgoing[jobs.at(id).origin].push_back(id);
    }
    if (targets.size() > targetLimit)
        targets.resize(targetLimit);

    std::map<int, std::set<size_t>> tailLocations, terminalOrigins;
    auto indexTrack = [&](size_t i, bool insert) {
        const auto& track = tracks[i];
        auto update = [&](auto& index, int location) {
            if (insert)
                index[location].insert(i);
            else
                index.at(location).erase(i);
        };
        update(tailLocations, track.tail.currentLocation);
        if (!track.missions.empty())
            update(terminalOrigins, jobs.at(track.missions.back()).origin);
    };
    for (size_t i = 0; i < tracks.size(); ++i)
        indexTrack(i, true);

    // A move replaces only named terminal legs. Account and ship state is committed atomically.
    int activeLimit = insertionLimit;
    auto trial = [&](const std::vector<size_t>& remove, const std::vector<Leg>& add) {
        PlanningBudget::countState(PlanningBudget::StateVisit::Reconstruction);
        if (plan.searchTrials >= activeLimit)
            return false;
        ++plan.searchTrials;
        std::map<size_t, Spacecraft> affected;
        std::vector<InventoryReservations::Key> accounts;
        std::vector<int> removed;
        auto touch = [&](const Mission& m) {
            accounts.emplace_back(m.origin, m.cargoType);
            accounts.emplace_back(m.destination, m.cargoType);
        };
        for (size_t i : remove) {
            const auto& track = tracks[i];
            if (track.missions.empty())
                return false;
            const int id = track.missions.back();
            removed.push_back(id);
            const auto& mission = jobs.at(id);
            const auto& leg = assignments.at(id);
            auto state = track.tail;
            state.currentLocation = mission.origin;
            state.currentFuel = track.fuelBefore.back();
            state.availableAt = track.missions.size() == 1 ? ships[i].availableAt :
                assignments.at(track.missions[track.missions.size() - 2]).arrivalTime;
            affected.emplace(i, state);
            touch(mission);
        }
        for (const auto& leg : add) {
            PlanningBudget::checkpoint();
            affected.try_emplace(leg.track, tracks[leg.track].tail);
            touch(jobs.at(leg.mission));
        }
        auto candidate = ledger.subset(accounts);
        const auto before = candidate.shortages(horizon);
        double delta = 0;
        for (int id : removed) {
            const auto& mission = jobs.at(id);
            const auto& leg = assignments.at(id);
            RouteMetrics metric;
            if (!Dijkstra::measure(graph, leg.routeIds, mission.origin, mission.destination,
                mission.cargoAmount, metric) || !candidate.adjust(mission.origin, mission.destination,
                mission.cargoType, leg.departureTime, leg.arrivalTime, -mission.cargoAmount))
                return false;
            delta -= legValue(mission, ships[shipIndex.at(leg.spacecraftId)], metric);
        }

        std::vector<ScheduledMission> newLegs;
        std::vector<double> fuelBefore;
        for (const auto& leg : add) {
            PlanningBudget::checkpoint();
            auto& state = affected.at(leg.track);
            const auto& mission = jobs.at(leg.mission);
            double earliest;
            if (pruneStock && (!MissionScheduler::feasible(mission, state, state.availableAt, {}, earliest) ||
                !candidate.canPossiblyShip(mission.origin, mission.destination, mission.cargoType,
                    mission.cargoAmount, mission.deadline)))
                return false;
            const auto criteria = mission.routeWeights.value_or(weights);
            auto routes = constrainedRoutes(graph, mission, state, criteria, plan);
            bool fitted = false;
            for (auto& route : routes) {
                const double duration = route.metrics.time / state.speed;
                for (double departure : candidate.departures(mission.origin, mission.destination,
                    mission.cargoType, state.availableAt, mission.deadline - duration, duration, mission.cargoAmount)) {
                    double arrival;
                    ++plan.reservationChecks;
                    if (!MissionScheduler::feasible(mission, state, departure, route.metrics, arrival) ||
                        !candidate.reserve(mission.origin, mission.destination, mission.cargoType,
                            departure, arrival, mission.cargoAmount, true))
                        continue;
                    newLegs.push_back({mission.id, state.id, departure, arrival, route.metrics.fuel,
                        std::move(route.path), std::move(route.routeIds), criteria,
                        FlightEstimate::from(route.metrics, departure, state.speed)});
                    fuelBefore.push_back(state.currentFuel);
                    state.currentLocation = mission.destination;
                    state.availableAt = arrival;
                    state.currentFuel -= route.metrics.fuel;
                    delta += legValue(mission, state, route.metrics);
                    fitted = true;
                    break;
                }
                if (fitted)
                    break;
            }
            if (!fitted)
                return false;
        }
        if (!candidate.feasible())
            return false;
        const auto after = candidate.shortages(horizon);
        const double endingChange = after.ending - before.ending;
        const double unservedChange = after.unserved - before.unserved;
        if (endingChange > tolerance || unservedChange > tolerance ||
            delta - 2 * endingChange - 2 * unservedChange <= tolerance)
            return false;

        ledger.replaceAccounts(std::move(candidate));
        for (const auto& [i, tail] : affected)
            indexTrack(i, false);
        for (size_t i : remove) {
            tracks[i].missions.pop_back();
            tracks[i].fuelBefore.pop_back();
        }
        for (int id : removed) {
            assignments.erase(id);
            pending.insert(id);
        }
        for (size_t i = 0; i < add.size(); ++i) {
            tracks[add[i].track].missions.push_back(add[i].mission);
            tracks[add[i].track].fuelBefore.push_back(fuelBefore[i]);
            pending.erase(add[i].mission);
            assignments.emplace(add[i].mission, std::move(newLegs[i]));
        }
        for (const auto& [i, tail] : affected) {
            tracks[i].tail = tail;
            indexTrack(i, true);
        }
        ++plan.acceptedMoves;
        return true;
    };

    auto atOrigin = [&](int origin, bool beforeTail, size_t exclude = static_cast<size_t>(-1)) {
        std::vector<size_t> options;
        const auto& index = beforeTail ? terminalOrigins : tailLocations;
        if (const auto at = index.find(origin); at != index.end()) {
            for (size_t i : at->second) {
                if (i != exclude)
                    options.push_back(i);
                if (options.size() == nearbyLimit)
                    break;
            }
        }
        return options;
    };

    for (int id : targets) {
        PlanningBudget::checkpoint();
        if (plan.searchTrials >= activeLimit)
            break;
        if (!pending.contains(id))
            continue;
        const auto& job = jobs.at(id);
        bool accepted = false;
        for (size_t i : atOrigin(job.origin, false))
            if ((accepted = trial({}, {{i, id}})))
                break;
        if (accepted)
            continue;

        // A rejected delivery terminating at the target's origin can enable both ship and stock.
        if (const auto source = incoming.find(job.origin); source != incoming.end()) {
            size_t inspected = 0;
            for (int parent : source->second) {
                if (parent == id || !pending.contains(parent))
                    continue;
                if (inspected++ == nearbyLimit)
                    break;
                for (size_t i : atOrigin(jobs.at(parent).origin, false))
                    if ((accepted = trial({}, {{i, parent}, {i, id}})))
                        break;
                if (accepted)
                    break;
            }
        }
        if (accepted)
            continue;

        for (size_t i : atOrigin(job.origin, true)) {
            const int incumbent = tracks[i].missions.back();
            if (const auto next = outgoing.find(job.destination); next != outgoing.end()) {
                for (int successor : next->second) {
                    if (plan.searchTrials >= activeLimit)
                        break;
                    if (successor != id && pending.contains(successor) &&
                        (accepted = trial({i}, {{i, id}, {i, successor}})))
                        break;
                }
            }
            if (accepted)
                break;
            // A compatible return leg can place a two-leg chain before the incumbent.
            if (const auto returns = incoming.find(job.origin); returns != incoming.end()) {
                size_t inspected = 0;
                for (int bridge : returns->second) {
                    if (bridge == id || !pending.contains(bridge) ||
                        jobs.at(bridge).origin != job.destination)
                        continue;
                    if (inspected++ == nearbyLimit)
                        break;
                    if ((accepted = trial({i}, {{i, id}, {i, bridge}, {i, incumbent}})))
                        break;
                }
            }
            if (accepted)
                break;
            // Try a different spacecraft for the displaced incumbent.
            for (size_t other : atOrigin(jobs.at(incumbent).origin, false, i))
                if ((accepted = trial({i}, {{i, id}, {other, incumbent}})))
                    break;
            if (accepted || trial({i}, {{i, id}}))
                break;
        }
    }

    // Inspect a fixed number of terminal legs for relocation and pairwise exchange.
    activeLimit = moveLimit;
    for (size_t i = 0, inspected = 0; i < tracks.size() && plan.searchTrials < moveLimit &&
        inspected < 24; ++i) {
        if (tracks[i].missions.empty())
            continue;
        ++inspected;
        const int id = tracks[i].missions.back();
        const auto origin = jobs.at(id).origin;
        bool accepted = false;
        for (size_t other : atOrigin(origin, false, i))
            if ((accepted = trial({i}, {{other, id}})))
                break;
        if (accepted)
            continue;
        for (size_t other : atOrigin(origin, true, i)) {
            const int second = tracks[other].missions.back();
            if (trial({i, other}, {{i, second}, {other, id}}))
                break;
        }
    }

    if (plan.acceptedMoves == 0)
        return plan;
    auto oldOrder = std::move(plan.scheduled);
    plan.scheduled.clear();
    auto collect = [&](int id) {
        if (auto entry = assignments.find(id); entry != assignments.end()) {
            plan.scheduled.push_back(std::move(entry->second));
            assignments.erase(entry);
        }
    };
    for (const auto& old : oldOrder)
        collect(old.missionId);
    for (const auto& track : tracks)
        for (int id : track.missions)
            collect(id);
    std::stable_sort(plan.scheduled.begin(), plan.scheduled.end(), [](const auto& a, const auto& b) {
        return a.departureTime < b.departureTime;
    });
    plan.rejectedMissionIds.assign(pending.begin(), pending.end());
    std::erase_if(plan.recoveredMissionIds, [&](int id) { return pending.contains(id); });
    for (int id : originalRejected)
        if (!pending.contains(id)) {
            ++plan.locallyRecovered;
            plan.recoveredMissionIds.push_back(id);
        }
    std::erase_if(plan.revisedOrigins, [&](const auto& item) { return pending.contains(item.first); });
    plan.missionsScheduled = static_cast<int>(plan.scheduled.size());
    return plan;
}
