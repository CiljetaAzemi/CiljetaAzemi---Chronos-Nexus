#include "CivilizationPlanner.h"
#include "PlanImprover.h"
#include "LogisticsPlanner.h"
#include "../benchmarks/DatasetGenerator.h"

#include <algorithm>
#include <chrono>
#include <limits>
#include <stdexcept>
#include <map>
#include <set>
#include <tuple>
#include <random>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <iomanip>
#include <deque>
#include <numeric>
#include <sstream>
#include <cmath>
#include <bit>
#include <charconv>
#include <system_error>
#include "../third_party/nlohmann/json.hpp"
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

namespace {
using Json = nlohmann::json;

constexpr bool recoveryTurn(bool reconstruct, size_t missions, size_t stagnant, size_t iteration) {
    return reconstruct && missions < 5000 && stagnant >= 64 + missions && iteration % 64 == 0;
}

static_assert(recoveryTurn(true, 50, 114, 128));
static_assert(!recoveryTurn(true, 50, 113, 128));
static_assert(!recoveryTurn(true, 50, 114, 127));
static_assert(!recoveryTurn(true, 5000, 6000, 128));

Json repositioningRows(const SchedulingResult& schedule) {
    auto rows = Json::array();
    for (const auto& flight : schedule.repositioning) {
        const auto& w = flight.weights;
        rows.push_back(Json::array({flight.spacecraftId, flight.origin, flight.destination,
            flight.departureTime, flight.arrivalDeadline, flight.routeIds,
            {w.distance, w.fuel, w.time, w.risk, w.reliability}}));
    }
    return rows;
}

void readRepositioning(const Json& rows, SchedulingResult& schedule) {
    for (const auto& row : rows) {
        const auto& w = row.at(6);
        schedule.repositioning.push_back({row.at(0), row.at(1), row.at(2), row.at(3),
            row.at(4), row.at(5), {w.at(0), w.at(1), w.at(2), w.at(3), w.at(4)}});
    }
}

// Exact equality is checked after hashing. Keep only a bounded suffix and
// preserve its order so a resumed search evicts the same entries.
class CandidateHistory {
public:
    explicit CandidateHistory(size_t limit) : limit(limit) {}

    bool remember(std::string key) {
        if (keys.contains(key))
            return false;
        const auto charge = cost(key);
        if (charge > limit)
            return true;
        while (bytes + charge > limit) {
            bytes -= cost(order.front());
            keys.erase(order.front());
            order.pop_front();
        }
        bytes += charge;
        keys.emplace(key);
        order.push_back(std::move(key));
        return true;
    }

    const std::deque<std::string>& entries() const { return order; }
    bool contains(const std::string& key) const { return keys.contains(key); }

private:
    static size_t cost(const std::string& key) { return 2 * key.size() + 160; }
    size_t limit, bytes = 0;
    std::deque<std::string> order;
    std::unordered_set<std::string> keys;
};

template<class... Numbers>
void appendKey(std::string& key, Numbers... values) {
    const auto append = [&](auto value) {
        char digits[32];
        const auto end = std::to_chars(digits, digits + sizeof digits, value).ptr;
        key.append(digits, end);
        key.push_back(',');
    };
    (append(values), ...);
}

void appendKey(std::string& key, const RouteWeights& weights) {
    appendKey(key, weights.distance, weights.fuel, weights.time, weights.risk, weights.reliability);
}

void appendKey(std::string& key, const ScheduledMission& leg) {
    appendKey(key, leg.missionId, leg.spacecraftId, leg.departureTime, leg.arrivalTime, leg.fuelUsed,
        leg.path.size(), leg.routeIds.size());
    for (int id : leg.path)
        appendKey(key, id);
    for (int id : leg.routeIds)
        appendKey(key, id);
    appendKey(key, leg.weights);
    const auto& e = leg.estimate;
    appendKey(key, e.earliestArrival, e.expectedArrival, e.latestArrival, e.routeReliability, e.risk);
}

void appendMissionKey(std::string& key, const Mission& job, int origin) {
    appendKey(key, job.id, origin, job.destination, static_cast<int>(job.cargoType), job.cargoAmount,
        job.deadline, job.priority, job.importance, job.requirements.minCargoCapacity,
        job.requirements.minFuelCapacity, job.requirements.minSpeed, job.requirements.minReliability);
    if (job.routeWeights)
        appendKey(key, *job.routeWeights);
}

Json bookingRows(const SchedulingResult& schedule) {
    Json rows = Json::array();
    for (const auto& s : schedule.scheduled)
        rows.push_back(Json::array({s.missionId, s.spacecraftId, s.departureTime, s.arrivalTime, s.fuelUsed,
            s.path, s.routeIds, {s.weights.distance, s.weights.fuel, s.weights.time, s.weights.risk, s.weights.reliability},
            {s.estimate.earliestArrival, s.estimate.expectedArrival, s.estimate.latestArrival,
                s.estimate.routeReliability, s.estimate.risk}}));
    return rows;
}

Json missionRows(const std::vector<Mission>& jobs) {
    Json rows = Json::array();
    for (const auto& m : jobs) {
        rows.push_back(Json::array({m.id, m.origin, m.destination, static_cast<int>(m.cargoType), m.cargoAmount,
            m.deadline, m.priority, m.importance, m.requirements.minCargoCapacity, m.requirements.minFuelCapacity,
            m.requirements.minSpeed, m.requirements.minReliability}));
        if (m.routeWeights) {
            const auto& w = *m.routeWeights;
            rows.back().push_back({w.distance, w.fuel, w.time, w.risk, w.reliability});
        }
    }
    return rows;
}

Mission readMission(const Json& row) {
    Mission m;
    m.id = row.at(0); m.origin = row.at(1); m.destination = row.at(2);
    const int type = row.at(3);
    if (type < 0 || type > static_cast<int>(ResourceType::ConstructionMaterials))
        throw std::runtime_error("Invalid checkpoint resource.");
    m.cargoType = static_cast<ResourceType>(type); m.cargoAmount = row.at(4);
    m.deadline = row.at(5); m.priority = row.at(6); m.importance = row.at(7);
    m.requirements = {row.at(8), row.at(9), row.at(10), row.at(11)};
    if (row.size() > 12) {
        const auto& w = row.at(12);
        m.routeWeights = RouteWeights{w.at(0), w.at(1), w.at(2), w.at(3), w.at(4)};
        for (double value : {m.routeWeights->distance, m.routeWeights->fuel,
                m.routeWeights->time, m.routeWeights->risk, m.routeWeights->reliability})
            if (!std::isfinite(value) || value < 0)
                throw std::runtime_error("Invalid checkpoint mission route weight.");
    }
    return m;
}

ScheduledMission readBooking(const Json& row) {
    const auto& w = row.at(7);
    const auto& f = row.at(8);
    return {row.at(0), row.at(1), row.at(2), row.at(3), row.at(4), row.at(5), row.at(6),
        {w.at(0), w.at(1), w.at(2), w.at(3), w.at(4)},
        {f.at(0), f.at(1), f.at(2), f.at(3), f.at(4)}};
}

void replaceCheckpoint(const std::string& path, const Json& state) {
    const std::filesystem::path target(path);
    auto temporary = target;
    temporary += ".tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        output << state;
        output.close();
        if (!output)
            throw std::runtime_error("Cannot write optimization checkpoint.");
    }
#ifdef _WIN32
    DWORD error;
    for (DWORD delay = 5;; delay *= 2) {
        if (MoveFileExW(temporary.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            return;
        error = GetLastError();
        if (delay > 80 || (error != ERROR_SHARING_VIOLATION && error != ERROR_ACCESS_DENIED &&
                error != ERROR_LOCK_VIOLATION))
            break;
        Sleep(delay);
    }
    throw std::system_error(static_cast<int>(error), std::system_category(),
        "Cannot publish optimization checkpoint");
#else
    std::filesystem::rename(temporary, target);
#endif
}

double overall(const LongSearchOptions& config, const CivilizationMetrics& old,
    const CivilizationMetrics& expanded, double seconds, size_t bytes) {
    const double quality = (old.security + old.criticalSecurity + expanded.service + old.infrastructure) / 4;
    const double burden = (expanded.transportPenalty + expanded.fuelPenalty + expanded.wastePenalty +
        expanded.riskPenalty + expanded.constructionPenalty) / 5;
    const auto& w = config.coefficients;
    return w[0] * quality - w[1] * seconds / config.timeReference -
        w[2] * static_cast<double>(bytes) / (1048576 * config.memoryReferenceMiB) - w[3] * burden;
}

struct ValidationTimer {
    double* total;
    PlanningBudget::Clock::time_point start = PlanningBudget::Clock::now();
    ~ValidationTimer() {
        if (total)
            *total += std::chrono::duration<double>(PlanningBudget::Clock::now() - start).count();
    }
};

std::vector<Mission> withOrigins(std::vector<Mission> jobs, const SchedulingResult& schedule) {
    for (auto& mission : jobs)
        if (const auto src = schedule.revisedOrigins.find(mission.id); src != schedule.revisedOrigins.end())
            mission.origin = src->second;
    return jobs;
}

bool intact(const SchedulingResult& schedule, const std::vector<Mission>& jobs, const SimulationResult& replay) {
    return replay.completed == schedule.missionsScheduled &&
        std::none_of(jobs.begin(), jobs.end(), [&](const Mission& job) {
            const auto delivery = replay.deliveries.find(job.id);
            return delivery != replay.deliveries.end() &&
                (delivery->second.arrival > job.deadline || delivery->second.amount + 1e-8 < job.cargoAmount);
        });
}
}

std::vector<Event> CivilizationPlanner::constructionEvents(const std::vector<Infrastructure>& projects,
    const InfrastructureOptimizationResult& construction) {
    std::vector<Event> result;
    for (int id : construction.selectedInfrastructureIds) {
        const auto project = std::find_if(projects.begin(), projects.end(),
            [=](const Infrastructure& p) { return p.id == id; });
        if (project == projects.end())
            continue;
        Event e;
        e.eventType = EventType::ConstructionCompleted;
        e.constructionProjectId = project->id;
        e.affectedObjectType = AffectedObjectType::Planet;
        e.affectedObjectId = project->locationId;
        e.populationAdded = project->populationImpact;
        e.constructionEnergy = project->constructionEnergy;
        const auto start = construction.startDays.find(id);
        e.eventTime = project->constructionTime + (start == construction.startDays.end() ? 0 : start->second);
        // One event per modeled production effect. The simulator records the
        // project once even when several resource events share this identity.
        std::map<ResourceType, double> impacts(project->resourceImpact.begin(), project->resourceImpact.end());
        if (project->energyImpact > 0)
            impacts[ResourceType::Energy] += project->energyImpact;
        for (const auto& [resource, rate] : impacts) {
            e.resourceType = resource;
            e.severity = rate;
            result.push_back(e);
            e.populationAdded = 0;
            e.constructionEnergy = 0;
        }
        if (impacts.empty()) {
            e.constructionCompletionOnly = true;
            result.push_back(e);
        }
    }
    return result;
}

CivilizationPlan CivilizationPlanner::choose(SchedulingResult initial, const std::vector<Mission>& obligations,
    const std::vector<Mission>& aid, const std::vector<ResourceDemand>& inventory,
    const std::vector<ResourceDemand>& aidNetwork, const std::vector<Spacecraft>& ships,
    const GalaxyGraph& graph, const std::vector<Infrastructure>& projects,
    const CivilizationObjective& objective, const std::unordered_set<int>& colonies,
    int budget, double horizon, const RouteWeights& weights,
    const std::vector<Event>& knownProductionChanges, const CandidateObserver& observer,
    double* validationSeconds, int* evaluatedCandidates, bool pruneRepeatedScheduling,
    SchedulingRouteCache* sharedRoutes, InitialSchedulingProfile* candidateProfile) {
    CivilizationPlan best;
    int evaluated = 0, feasible = 0;
    auto nominalEvents = [&](const InfrastructureOptimizationResult& build) {
        auto construction = constructionEvents(projects, build);
        if (knownProductionChanges.empty())
            return construction;
        std::vector<Event> events;
        // Callers supply only changes already announced at planning time.
        for (const auto& change : knownProductionChanges)
            if (change.eventType == EventType::ResourceProductionDecrease)
                events.push_back(change);
        events.insert(events.end(), construction.begin(), construction.end());
        return events;
    };
    auto consider = [&](const SchedulingResult& schedule, const InfrastructureOptimizationResult& construction) {
        ++evaluated;
        if (evaluatedCandidates)
            ++*evaluatedCandidates;
        ValidationTimer timer{validationSeconds};
        const auto missions = withOrigins(obligations, schedule);
        auto forecast = PlanningBudget::evaluatePlan([&] {
            return SimulationEngine::run(graph, inventory, missions, ships, schedule,
                nominalEvents(construction), {}, false, horizon);
        });
        if (!intact(schedule, missions, forecast))
            return;
        ++feasible;
        const auto metrics = objective.evaluate(forecast, construction);
        if (feasible == 1 || objective.better(metrics, best.forecastMetrics)) {
            best.schedule = schedule;
            best.construction = construction;
            best.forecastScore = metrics.score;
            best.forecastMetrics = metrics;
        }
        if (observer)
            observer(schedule, construction, std::move(forecast));
    };

    const auto standard = InfrastructureOptimizer::optimize(projects, budget);
    consider(initial, standard);
    consider(initial, {});
    if (objective.usesExpanded()) {
        auto appraised = projects;
        for (auto& project : appraised)
            project.strategicValue = objective.developmentPreference(project);
        auto development = InfrastructureOptimizer::optimize(appraised, budget);
        const std::unordered_set<int> selected(development.selectedInfrastructureIds.begin(),
            development.selectedInfrastructureIds.end());
        development.totalStrategicValue = 0;
        for (const auto& project : projects)
            if (selected.contains(project.id))
                development.totalStrategicValue += project.strategicValue;
        if (!selected.empty() && development.selectedInfrastructureIds != standard.selectedInfrastructureIds)
            consider(initial, development);
    }
    const auto considerLocal = [&] {
        const auto runLocal = [&] {
            ValidationTimer timer{candidateProfile ? &candidateProfile->localImprovementSeconds : nullptr};
            return PlanImprover::improve(initial, obligations, ships, graph, inventory, weights, horizon, true);
        };
        consider(runLocal(), standard);
    };
    if (sharedRoutes && initial.interrupted)
        considerLocal();
    if (std::any_of(obligations.begin(), obligations.end(), [](const Mission& mission) { return mission.importance > 0; })) {
        const InventoryPlanningInput priorityInventory{inventory, aidNetwork, aid};
        InitialSchedulingProfile indexed;
        indexed.useWorkspace = indexed.pruneRoutes = pruneRepeatedScheduling;
        auto priorityPlan = MissionScheduler::schedule(obligations, ships, graph, weights, false, {},
            &priorityInventory, false, {}, candidateProfile ? candidateProfile :
                (pruneRepeatedScheduling ? &indexed : nullptr), false, sharedRoutes);
        consider(priorityPlan, standard);
    }
    if (!sharedRoutes || !initial.interrupted)
        considerLocal();

    std::map<std::pair<int, ResourceType>, const ResourceDemand*> balances;
    for (const auto& b : inventory)
        balances.emplace(std::make_pair(b.planetId, b.type), &b);

    // Revalue production where the unassisted forecast shows a deficit.
    auto targeted = projects;
    for (auto& project : targeted) {
        project.strategicValue = objective.developmentPreference(project);
        const auto b = balances.find({project.locationId, ResourceType::Food});
        const auto impact = project.resourceImpact.find(ResourceType::Food);
        if (b == balances.end() || impact == project.resourceImpact.end())
            continue;
        const auto& stock = *b->second;
        const double deficit = std::max(0.0, stock.required - stock.available +
            (stock.consumption - stock.production) * horizon);
        const double benefit = std::min(deficit, std::max(0.0, horizon - project.constructionTime) *
            std::max(0.0, impact->second));
        project.strategicValue += benefit * (colonies.contains(project.locationId) ? 2 : 1);
    }
    auto securityBuild = InfrastructureOptimizer::optimize(targeted, budget);
    securityBuild.totalStrategicValue = 0;
    for (const auto& p : projects)
        if (std::find(securityBuild.selectedInfrastructureIds.begin(),
                securityBuild.selectedInfrastructureIds.end(), p.id) != securityBuild.selectedInfrastructureIds.end())
            securityBuild.totalStrategicValue += p.strategicValue;

    auto securedSchedule = [&](const InfrastructureOptimizationResult& build, bool preferEarliest) {
        std::map<std::pair<int, ResourceType>, double> production;
        for (const auto& e : constructionEvents(projects, build))
            production[{e.affectedObjectId, e.resourceType}] +=
                std::max(0.0, horizon - e.eventTime) * std::max(0.0, e.severity);
        auto jobs = obligations;
        std::unordered_set<int> aidIds;
        for (const auto& m : aid)
            aidIds.insert(m.id);
        for (auto& m : jobs) {
            const auto key = std::make_pair(m.destination, m.cargoType);
            if (const auto b = balances.find(key); b != balances.end()) {
                const auto& stock = *b->second;
                const double forecast = stock.available + horizon * (stock.production - stock.consumption) -
                    stock.required + production[key];
                if (forecast < 0)
                    m.priority += colonies.contains(m.destination) ? 8 : 3;
                else if (aidIds.contains(m.id))
                    m.priority -= 4; // Keep the obligation, but defer noncritical aid in this candidate.
            }
        }

        // Compare a bounded number of alternate donors with locally available ships.
        std::unordered_map<int, std::vector<const Spacecraft*>> localShips;
        for (const auto& ship : ships)
            localShips[ship.currentLocation].push_back(&ship);
        std::set<std::pair<int, ResourceType>> donors;
        for (const auto& stock : aidNetwork)
            if (stock.available > stock.required)
                donors.emplace(stock.planetId, stock.type);
        std::vector<Mission*> proposals;
        for (auto& m : jobs)
            if (aidIds.contains(m.id))
                proposals.push_back(&m);
        std::sort(proposals.begin(), proposals.end(), [](const Mission* a, const Mission* b) {
            return std::tuple{-a->priority, a->deadline, a->id} < std::tuple{-b->priority, b->deadline, b->id};
        });
        if (proposals.size() > 24)
            proposals.resize(24);
        std::unordered_map<int, int> revised;
        if (!proposals.empty()) {
            const auto reverse = graph.reversed();
            for (auto* m : proposals) {
                const auto path = Dijkstra::findNearest(reverse, m->destination, [&](int id) {
                    if (id == m->destination || !donors.contains({id, m->cargoType}) ||
                        !localShips.contains(id))
                        return false;
                    const auto& stock = *balances.at({id, m->cargoType});
                    return stock.available - stock.required >= m->cargoAmount &&
                        std::any_of(localShips.at(id).begin(), localShips.at(id).end(),
                            [&](const Spacecraft* ship) { return ship->maxCargoCapacity >= m->cargoAmount; });
                }, weights, m->cargoAmount);
                if (path.found && path.path.back() != m->origin) {
                    m->origin = path.path.back();
                    revised.emplace(m->id, m->origin);
                }
            }
        }
        const InventoryPlanningInput planning{inventory, aidNetwork, aid};
        auto schedule = MissionScheduler::schedule(jobs, ships, graph, weights, preferEarliest, {}, &planning, true,
            {}, candidateProfile, false, sharedRoutes);
        for (const auto& entry : schedule.scheduled)
            if (const auto src = revised.find(entry.missionId); src != revised.end())
                schedule.revisedOrigins.try_emplace(entry.missionId, src->second);
        return schedule;
    };
    consider(securedSchedule(standard, false), standard);
    consider(securedSchedule(securityBuild, true), securityBuild);

    if (feasible == 0 || objective.prioritizesSecurity()) {
        SchedulingResult empty;
        for (const auto& m : obligations)
            empty.rejectedMissionIds.push_back(m.id);
        consider(empty, {});
    }
    best.evaluated = evaluated;
    best.feasible = feasible;
    return best;
}
CoordinatedAid CivilizationPlanner::coordinateAid(CivilizationPlan& plan, const std::vector<Mission>& obligations,
    const std::vector<ResourceDemand>& accounts, const std::vector<ResourceDemand>& network,
    const std::vector<Spacecraft>& ships, const GalaxyGraph& graph, const CivilizationObjective& objective,
    const std::vector<Event>& knownSupply, double horizon, int firstAidId, bool indexedAid,
    const AidRoutingOptions& aidRouting, SimulationResult* validatedForecast) {
    CoordinatedAid aid;
    if (network.empty())
        return aid;
    const SimulationObjective scoring{objective, plan.construction};
    auto started = std::chrono::steady_clock::now();
    const auto trial = PlanningBudget::evaluatePlan([&] {
        return SimulationEngine::run(graph, accounts, obligations, ships, plan.schedule,
            {}, {}, false, horizon, &knownSupply, &scoring, &network, indexedAid, aidRouting);
    });
    aid.coordinationSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    aid.work = trial.allocationWork;
    aid.allocation.nodesExplored = trial.nodesExplored;
    aid.allocation.candidates = trial.allocationWork.routeQueries;
    auto candidate = plan.schedule;
    auto missions = obligations;
    for (const auto& proposal : trial.preventiveDecisions) {
        if (!proposal.assignment || !proposal.mission)
            continue;
        if (firstAidId == std::numeric_limits<int>::max())
            throw std::invalid_argument("Not enough mission IDs for coordinated aid.");
        auto assignment = *proposal.assignment;
        auto mission = *proposal.mission;
        assignment.missionId = mission.id = firstAidId++;
        missions.push_back(mission);
        aid.missions.push_back(mission);
        candidate.scheduled.push_back(assignment);
        ++candidate.missionsScheduled;
        double routeCost = 0;
        for (int edge : assignment.routeIds)
            routeCost += Dijkstra::edgeCost(*graph.findRoute(edge), assignment.weights);
        aid.allocation.transfers.push_back({mission.origin, mission.destination, mission.cargoAmount,
            routeCost * mission.cargoAmount, assignment.path, assignment.routeIds});
        aid.allocation.totalDelivered += mission.cargoAmount;
    }
    if (aid.missions.empty())
        return aid;
    ++plan.evaluated;
    started = std::chrono::steady_clock::now();
    auto forecast = PlanningBudget::evaluatePlan([&] {
        return SimulationEngine::run(graph, accounts, missions, ships, candidate,
            knownSupply, {}, false, horizon);
    });
    aid.replaySeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    std::unordered_map<int, const Mission*> byId;
    for (const auto& job : missions)
        byId.emplace(job.id, &job);
    const bool fullDeliveries = std::all_of(candidate.scheduled.begin(), candidate.scheduled.end(), [&](const auto& row) {
        const auto delivery = forecast.deliveries.find(row.missionId);
        if (delivery == forecast.deliveries.end())
            return false;
        const auto& job = *byId.at(row.missionId);
        return delivery->second.arrival <= job.deadline && delivery->second.amount + 1e-8 >= job.cargoAmount;
    });
    if (fullDeliveries) {
        ++plan.feasible;
        const auto metrics = objective.evaluate(forecast, plan.construction);
        auto incumbent = plan.forecastMetrics;
        incumbent.score = plan.forecastScore;
        if (objective.better(metrics, incumbent)) {
            plan.schedule = std::move(candidate);
            plan.forecastScore = metrics.score;
            plan.forecastMetrics = metrics;
            aid.retained = true;
            if (validatedForecast)
                *validatedForecast = std::move(forecast);
            return aid;
        }
    }
    aid.missions.clear();
    aid.allocation.transfers.clear();
    aid.allocation.totalDelivered = 0;
    return aid;
}

AnytimePlan CivilizationPlanner::anytime(const benchmark::Scenario& data, const CivilizationObjective& legacy,
    const CivilizationObjective& expanded, const CivilizationObjective& objective,
    const std::unordered_set<int>& colonies, int budget, double horizon, const RouteWeights& weights,
    const std::vector<Event>& knownProductionChanges, PlanningBudget& clock,
    bool coordinatedAllocator, bool indexedAid, bool reverseBounds,
    const std::function<std::vector<Mission>()>& proposeAid, bool proactiveSimulation,
    std::optional<int> profileInitial, const LongSearchOptions* longSearch) {
    AnytimePlan result;
    const bool progressive = longSearch && longSearch->progressive;
    SchedulingRouteCache routeCache;
    auto* sharedRoutes = progressive ? &routeCache : nullptr;
    InitialSchedulingProfile candidateProfile;
    candidateProfile.useWorkspace = candidateProfile.pruneRoutes = progressive;
    double initialEnd = 0, candidateStart = 0, searchStart = 0, aidSeconds = 0;
    bool constructionDeferred = false;
    result.initialProfile.useWorkspace = profileInitial.value_or(0) > 0;
    result.initialProfile.pruneRoutes = profileInitial.value_or(0) > 1;
    result.jobs = data.missions;
    auto publish = [&](const SchedulingResult& schedule, const InfrastructureOptimizationResult& construction,
        SimulationResult&& replay, const std::vector<Mission>& jobs, const CivilizationMetrics* metrics = nullptr) {
        const auto active = metrics ? *metrics : objective.evaluate(replay, construction);
        const double ready = clock.elapsed();
        if (schedule.missionsScheduled > 0 && !result.firstUseful)
            result.firstUseful = ready;
        const auto next = expanded.evaluate(replay, construction);
        if (result.forecast) {
            const auto& incumbent = result.trace.back();
            // Construct resource-secure schedules with the existing policy first.
            // Otherwise an early fuel saving can lock out paths to critical aid.
            if (longSearch && longSearch->expandedCoordination && data.missions.size() < 5000 &&
                    incumbent.criticalShortage <= 1e-8 && incumbent.criticalUnserved <= 1e-8) {
                if (next.criticalEndingShortage > incumbent.criticalShortage + 1e-8 ||
                    next.criticalUnserved > incumbent.criticalUnserved + 1e-8)
                    return;
                const bool securityImproved =
                    next.criticalEndingShortage < incumbent.criticalShortage - 1e-8 ||
                    next.criticalUnserved < incumbent.criticalUnserved - 1e-8;
                if (!securityImproved && next.score <= incumbent.expandedScore + 1e-8)
                    return;
            } else {
                if (!objective.better(active, result.plan.forecastMetrics))
                    return;
                if (longSearch && longSearch->scalableCoordination && data.missions.size() >= 5000 &&
                    std::abs(next.criticalEndingShortage - incumbent.criticalShortage) <= 1e-8 &&
                    std::abs(next.criticalUnserved - incumbent.criticalUnserved) <= 1e-8 &&
                    next.score + 1e-8 < incumbent.expandedScore)
                    return;
            }
        }

        const auto old = legacy.evaluate(replay, construction);
        auto committed = withOrigins(jobs, schedule);
        auto accepted = schedule;
        std::unordered_set<int> scheduled;
        for (const auto& row : schedule.scheduled)
            scheduled.insert(row.missionId);
        accepted.rejectedMissionIds.clear();
        int unscheduled = 0;
        for (const auto& job : committed)
            if (!scheduled.contains(job.id))
                accepted.rejectedMissionIds.push_back(job.id);
        for (const auto& job : data.missions)
            unscheduled += !scheduled.contains(job.id);
        PlanningBudget::checkpoint();
        result.plan.schedule = std::move(accepted);
        result.plan.construction = construction;
        result.plan.forecastScore = active.score;
        result.plan.forecastMetrics = active;
        result.jobs = std::move(committed);
        result.trace.push_back({clock.elapsed(), old.score, next.score, active.service,
            active.criticalEndingShortage, replay.remainingShortage, replay.stockoutAmount,
            replay.transportationCost, replay.fuel, replay.waste, replay.risk,
            replay.completed, replay.failed, unscheduled, next.populationCoverage, old.criticalUnserved});
        result.forecast = std::move(replay);
        if (result.trace.size() > 1)
            ++result.accepted;
    };
    auto replay = [&](const SchedulingResult& schedule, const InfrastructureOptimizationResult& construction,
        const std::vector<Mission>& jobs, CivilizationMetrics* evaluatedMetrics = nullptr) {
        PlanningBudget::checkpoint();
        ++result.evaluated;
        ValidationTimer timer{&result.validationSeconds};
        auto events = knownProductionChanges;
        const auto builds = constructionEvents(data.projects, construction);
        events.insert(events.end(), builds.begin(), builds.end());
        const auto revised = withOrigins(jobs, schedule);
        auto forecast = PlanningBudget::evaluatePlan([&] {
            return SimulationEngine::run(data.graph, data.inventory, revised, data.ships, schedule,
                events, {}, false, horizon);
        });
        const bool valid = !forecast.repositioningFailed && intact(schedule, revised, forecast) &&
            (!longSearch || !forecast.rerouted) &&
            (!longSearch || !longSearch->neighborhoods ||
                std::all_of(schedule.scheduled.begin(), schedule.scheduled.end(), [&](const auto& leg) {
                    const auto delivery = forecast.deliveries.find(leg.missionId);
                    return delivery != forecast.deliveries.end() &&
                        std::abs(delivery->second.arrival - leg.arrivalTime) <= 1e-8;
                }));
        if (valid && evaluatedMetrics)
            *evaluatedMetrics = objective.evaluate(forecast, construction);
        if (valid)
            publish(schedule, construction, std::move(forecast), jobs, evaluatedMetrics);
        return valid;
    };

    std::mt19937 random(longSearch ? longSearch->seed : 0);
    std::array<size_t, 3> trials{}, wins{};
    std::array<double, 3> costs{};
    size_t iterations = 0, duplicates = 0, feasible = 0, evaluated = 0, improvements = 0;
    Json pool = Json::array(), frontier;
    std::unordered_set<std::string> columnKeys;
    size_t poolBytes = 0, nextColumn = 0, partner = 0, masterTrials = 0, masterWins = 0;
    const size_t searchMiB = clock.memoryLimitMiB() ? clock.memoryLimitMiB() : 1024;
    const size_t poolLimit = std::min<size_t>(32, searchMiB / 32) * 1024 * 1024;
    const size_t historyLimit = std::min<size_t>(12, searchMiB / 64) * 1024 * 1024;
    CandidateHistory history(historyLimit), retired(historyLimit / 4);
    size_t evicted = 0, admitted = 0, masterDuplicates = 0, generationDuplicates = 0;
    size_t stagnant = 0, escapes = 0, downhill = 0;
    size_t repairCursor = 0, repairMoves = 0, repairSkips = 0;
    std::string lastBoundedSweep;
    size_t reconstructionCursor = 0;
    Json exploration;
    size_t generated = 0, repeated = 0, capacityRejected = 0, compatibilityRejected = 0, throttled = 0;
    const auto columnKey = [](int ship, const auto& chain, const auto& jobs) {
        std::string key;
        appendKey(key, ship, chain.size(), jobs.size());
        for (const auto& leg : chain)
            appendKey(key, leg);
        for (const auto& job : jobs)
            appendMissionKey(key, job, job.origin);
        return key;
    };
    const auto storedColumnKey = [&](const Json& column) {
        std::vector<ScheduledMission> chain;
        std::vector<Mission> jobs;
        for (const auto& row : column.at("bookings"))
            chain.push_back(readBooking(row));
        for (const auto& row : column.at("jobs"))
            jobs.push_back(readMission(row));
        return columnKey(column.at("ship").get<int>(), chain, jobs);
    };
    const auto columnCharge = [](const Json& column, const std::string& key) {
        return 6 * key.size() + 192 * (column.at("bookings").size() + column.at("jobs").size()) + 256;
    };
    const auto planKey = [&](const SchedulingResult& schedule, const InfrastructureOptimizationResult& build,
        const std::vector<Mission>& jobs) {
        const std::map<int, double> starts(build.startDays.begin(), build.startDays.end());
        // Preserve booking order and route weights. Event ordering and repairs
        // can matter even when two bookings have identical nominal routes.
        std::string key("plan:");
        if (!schedule.repositioning.empty())
            key += repositioningRows(schedule).dump();
        appendKey(key, schedule.scheduled.size(), build.selectedInfrastructureIds.size(), jobs.size(), starts.size());
        for (const auto& leg : schedule.scheduled)
            appendKey(key, leg);
        for (int id : build.selectedInfrastructureIds)
            appendKey(key, id);
        for (const auto& job : jobs) {
            const auto origin = schedule.revisedOrigins.find(job.id);
            appendMissionKey(key, job, origin == schedule.revisedOrigins.end() ? job.origin : origin->second);
        }
        for (const auto& [id, day] : starts)
            appendKey(key, id, day);
        return key;
    };
    auto reclaimColumns = [&](size_t required) {
        if (nextColumn != pool.size())
            return;
        std::unordered_map<int, size_t> count;
        for (const auto& column : pool)
            ++count[column.at("ship").get<int>()];
        Json kept = Json::array();
        for (auto& column : pool) {
            auto& alternatives = count[column.at("ship").get<int>()];
            if ((poolBytes > poolLimit / 2 && alternatives > 1) || poolBytes + required > poolLimit) {
                auto key = storedColumnKey(column);
                poolBytes -= columnCharge(column, key);
                columnKeys.erase(key);
                retired.remember(std::move(key));
                --alternatives;
                ++evicted;
            } else {
                kept.push_back(std::move(column));
            }
        }
        pool = std::move(kept);
        nextColumn = pool.size();
    };
    double elapsedBefore = 0, lastReport = 0, restoredBestSeconds = -1;
    double peakOverall = -std::numeric_limits<double>::infinity();
    std::ofstream progress;
    if (longSearch && !longSearch->progress.empty()) {
        const bool append = longSearch->resume && std::filesystem::exists(longSearch->progress);
        progress.open(longSearch->progress, append ? std::ios::app : std::ios::trunc);
        if (!progress)
            throw std::runtime_error("Cannot open optimization progress file.");
        if (!append)
            progress << "seconds,remaining_seconds,iterations,duplicates,feasible,improvements,operator,legacy,expanded,overall,best_observed_overall,assigned,coverage,critical_ending,total_ending,unserved,service,transport,fuel,waste,risk,projects,construction,peak_bytes,last_improvement_seconds,checkpoint,evaluated,rejected,multi_start_trials,portfolio_trials,rebuild_trials,multi_start_wins,portfolio_wins,rebuild_wins,best_found_seconds\n";
    }
    const auto portfolio = [&](const std::vector<int>& ids) {
        InfrastructureOptimizationResult build;
        std::unordered_set<int> seen;
        for (int id : ids) {
            const auto p = std::find_if(data.projects.begin(), data.projects.end(),
                [=](const Infrastructure& project) { return project.id == id; });
            if (p == data.projects.end() || !seen.insert(id).second ||
                p->status != ConstructionStatus::Proposed || !std::isfinite(p->constructionCost) ||
                p->constructionCost < 0)
                throw std::runtime_error("Invalid project in long-search portfolio.");
            build.totalCost += p->constructionCost;
            build.totalStrategicValue += p->strategicValue;
            build.selectedInfrastructureIds.push_back(id);
        }
        return build;
    };
    const auto readPortfolio = [&](const Json& ids, const Json& starts) {
        auto build = portfolio(ids.get<std::vector<int>>());
        build.startDays = starts.get<std::unordered_map<int, double>>();
        if (build.totalCost > budget)
            throw std::runtime_error("Checkpoint exceeds construction budget.");
        for (const auto& [id, day] : build.startDays) {
            const auto project = std::find_if(data.projects.begin(), data.projects.end(),
                [=](const auto& row) { return row.id == id; });
            if (std::find(build.selectedInfrastructureIds.begin(), build.selectedInfrastructureIds.end(), id) ==
                    build.selectedInfrastructureIds.end() || project == data.projects.end() ||
                !std::isfinite(day) || day < 0 || day + project->constructionTime > horizon)
                throw std::runtime_error("Invalid checkpoint construction timing.");
        }
        return build;
    };
    const auto addColumns = [&](const SchedulingResult& schedule, const std::vector<Mission>& jobs) {
        std::map<int, SchedulingResult> chains;
        std::unordered_map<int, const Mission*> byId;
        for (const auto& job : jobs)
            byId.emplace(job.id, &job);
        for (const auto& leg : schedule.scheduled)
            chains[leg.spacecraftId].scheduled.push_back(leg);
        for (const auto& flight : schedule.repositioning)
            chains.erase(flight.spacecraftId);
        for (const auto& [ship, chain] : chains) {
            ++generated;
            std::vector<Mission> manifests;
            for (const auto& leg : chain.scheduled)
                manifests.push_back(*byId.at(leg.missionId));
            auto key = columnKey(ship, chain.scheduled, manifests);
            if (columnKeys.contains(key) || retired.contains(key))
                ++repeated;
            else {
                Json column{{"ship", ship}, {"bookings", bookingRows(chain)}, {"jobs", missionRows(manifests)}};
                const auto charge = columnCharge(column, key);
                if (charge > poolLimit) {
                    ++capacityRejected;
                    continue;
                }
                if (poolBytes + charge > poolLimit)
                    reclaimColumns(charge);
                if (poolBytes + charge > poolLimit) {
                    ++capacityRejected;
                    continue;
                }
                columnKeys.insert(key);
                poolBytes += charge;
                pool.push_back(std::move(column));
                ++admitted;
            }
        }
    };
    auto report = [&](const char* strategy, bool force) {
        const double elapsed = clock.elapsed();
        if (!longSearch || !result.forecast || (!force && elapsed - lastReport < longSearch->reportSeconds))
            return;
        lastReport = elapsed;
        const auto& sample = result.trace.back();
        const double bestFoundSeconds = result.trace.size() == 1 && restoredBestSeconds >= 0 ?
            restoredBestSeconds : elapsedBefore + sample.seconds;
        const auto a = legacy.evaluate(*result.forecast, result.plan.construction);
        const auto b = expanded.evaluate(*result.forecast, result.plan.construction);
        const auto peak = clock.peakBytes();
        const double score = overall(*longSearch, a, b, elapsed + elapsedBefore, peak);
        peakOverall = std::max(peakOverall, score);
        if (!longSearch->checkpoint.empty() && !longSearch->replayOnly) {
            std::ostringstream rng;
            rng << random;
            replaceCheckpoint(longSearch->checkpoint, {{"version", longSearch->expandingHybrid ? 2 : 1}, {"identity", longSearch->identity},
                {"elapsed", elapsed + elapsedBefore}, {"remaining", clock.remaining()}, {"rng", rng.str()},
                {"iterations", iterations}, {"duplicates", duplicates}, {"feasible", feasible}, {"trials", trials},
                {"evaluated", evaluated}, {"improvements", improvements},
                {"best_found_seconds", bestFoundSeconds},
                {"wins", wins}, {"costs", costs}, {"best_overall", peakOverall},
                {"jobs", missionRows(result.jobs)}, {"bookings", bookingRows(result.plan.schedule)},
                {"repositioning", repositioningRows(result.plan.schedule)},
                {"projects", result.plan.construction.selectedInfrastructureIds}, {"legacy_score", a.score},
                {"expanded_score", b.score}, {"start_days", result.plan.construction.startDays},
                {"pool", pool}, {"frontier", frontier}, {"next_column", nextColumn}, {"partner", partner},
                {"master_trials", masterTrials}, {"master_wins", masterWins},
                {"generated", generated}, {"repeated", repeated}, {"capacity_rejected", capacityRejected},
                {"compatibility_rejected", compatibilityRejected}, {"throttled", throttled},
                {"history", history.entries()}, {"retired", retired.entries()}, {"evicted", evicted},
                {"admitted", admitted}, {"master_duplicates", masterDuplicates},
                {"generation_duplicates", generationDuplicates}, {"exploration", exploration},
                {"stagnant", stagnant}, {"escapes", escapes}, {"downhill", downhill},
                {"repair_cursor", repairCursor}, {"repair_moves", repairMoves}, {"repair_skips", repairSkips},
                {"last_bounded_sweep", lastBoundedSweep}, {"reconstruction_cursor", reconstructionCursor}});
        }
        std::cout << std::setprecision(10) << "LONG_SEARCH," << elapsed + elapsedBefore << ',' << clock.remaining()
                  << ',' << iterations << ',' << duplicates << ',' << feasible << ',' << strategy
                  << ',' << result.plan.forecastScore << ',' << score << ',' << sample.scheduled << ','
                  << sample.essentialCoverage << ',' << sample.criticalShortage << ',' << peak << std::endl;
        if (longSearch->expandingHybrid)
            std::cout << "EXPANDING_MASTER," << elapsed + elapsedBefore << ',' << pool.size() << ','
                      << poolBytes << ',' << nextColumn << ',' << partner << ',' << masterTrials << ','
                      << masterWins << ',' << result.plan.forecastScore << ',' << generated << ',' << repeated
                      << ',' << capacityRejected << ',' << compatibilityRejected << ',' << throttled << std::endl;
        if (longSearch->expandingHybrid)
            std::cout << "SEARCH_REPAIR," << elapsed + elapsedBefore << ',' << admitted << ',' << evicted
                      << ',' << generationDuplicates << ',' << masterDuplicates << ',' << duplicates << std::endl;
        if (longSearch->coordinatedSearch)
            std::cout << "COORDINATED," << elapsed + elapsedBefore << ',' << repairCursor << ',' << repairMoves
                      << ',' << repairSkips << ',' << trials[2] << ',' << wins[2] << ',' << costs[2] << std::endl;
        if (progress.is_open()) {
            progress << std::setprecision(15) << elapsed + elapsedBefore << ',' << clock.remaining() << ','
                << iterations << ',' << duplicates << ',' << feasible << ',' << improvements << ',' << strategy
                << ',' << a.score << ',' << b.score << ',' << score << ',' << peakOverall << ','
                << data.missions.size() - sample.unscheduled << ',' << sample.essentialCoverage << ','
                << sample.criticalShortage << ',' << sample.shortage << ',' << sample.unserved << ','
                << sample.timelyService << ',' << sample.transportation << ',' << sample.fuel << ',' << sample.waste
                << ',' << sample.risk << ',' << result.plan.construction.selectedInfrastructureIds.size() << ','
                << result.plan.construction.totalCost << ',' << peak << ',' << elapsed + elapsedBefore - bestFoundSeconds << ','
                << !longSearch->checkpoint.empty() << ',' << evaluated << ',' << evaluated - feasible;
            for (auto total : trials)
                progress << ',' << total;
            for (auto total : wins)
                progress << ',' << total;
            progress << ',' << bestFoundSeconds << std::endl;
        }
    };
    auto restore = [&] {
        std::ifstream file(longSearch->checkpoint, std::ios::binary);
        if (!file)
            throw std::runtime_error("Cannot open optimization checkpoint.");
        Json state;
        file >> state;
        if (state.at("version") != (longSearch->expandingHybrid ? 2 : 1) || state.at("identity") != longSearch->identity)
            throw std::runtime_error("Optimization checkpoint is incompatible with this run.");
        std::vector<Mission> jobs;
        for (const auto& row : state.at("jobs"))
            jobs.push_back(readMission(row));
        std::unordered_map<int, size_t> ids;
        for (size_t i = 0; i < jobs.size(); ++i)
            if (!ids.emplace(jobs[i].id, i).second)
                throw std::runtime_error("Duplicate checkpoint mission.");
        for (const auto& original : data.missions) {
            const auto& restored = jobs.at(ids.at(original.id));
            if (missionRows({restored}) != missionRows({original}))
                throw std::runtime_error("Checkpoint changed an external obligation.");
        }
        SchedulingResult schedule;
        if (state.contains("repositioning"))
            readRepositioning(state.at("repositioning"), schedule);
        std::unordered_set<int> assigned;
        for (const auto& row : state.at("bookings")) {
            const int id = row.at(0);
            if (!ids.contains(id) || !assigned.insert(id).second)
                throw std::runtime_error("Invalid checkpoint assignment ID.");
            const auto& w = row.at(7);
            const auto& f = row.at(8);
            schedule.scheduled.push_back({id, row.at(1), row.at(2), row.at(3), row.at(4), row.at(5), row.at(6),
                {w.at(0), w.at(1), w.at(2), w.at(3), w.at(4)},
                {f.at(0), f.at(1), f.at(2), f.at(3), f.at(4)}});
        }
        schedule.missionsScheduled = static_cast<int>(schedule.scheduled.size());
        auto construction = portfolio(state.at("projects").get<std::vector<int>>());
        if (longSearch->expandingHybrid) {
            construction = readPortfolio(state.at("projects"), state.at("start_days"));
            pool = state.at("pool");
            frontier = state.at("frontier");
            nextColumn = state.at("next_column"); partner = state.at("partner");
            masterTrials = state.at("master_trials"); masterWins = state.at("master_wins");
            generated = state.at("generated"); repeated = state.at("repeated");
            capacityRejected = state.at("capacity_rejected");
            compatibilityRejected = state.at("compatibility_rejected"); throttled = state.at("throttled");
            if (!pool.is_array() || nextColumn > pool.size() || partner > std::bit_width(nextColumn) ||
                (nextColumn == pool.size() && (!frontier.is_null() || partner)))
                throw std::runtime_error("Invalid expanding master checkpoint cursor.");
            for (const auto& col : pool) {
                auto key = storedColumnKey(col);
                poolBytes += columnCharge(col, key);
                if (poolBytes > poolLimit || !columnKeys.insert(std::move(key)).second)
                    throw std::runtime_error("Invalid expanding master checkpoint pool.");
            }
            for (const auto& key : state.at("retired"))
                retired.remember(key.get<std::string>());
            evicted = state.at("evicted"); admitted = state.at("admitted");
            masterDuplicates = state.at("master_duplicates");
            exploration = state.at("exploration");
            stagnant = state.at("stagnant"); escapes = state.at("escapes"); downhill = state.at("downhill");
            if (longSearch->coordinatedSearch) {
                repairCursor = state.at("repair_cursor");
                repairMoves = state.at("repair_moves");
                repairSkips = state.at("repair_skips");
            }
        }
        if (state.contains("history")) {
            for (const auto& key : state.at("history"))
                history.remember(key.get<std::string>());
            generationDuplicates = state.value("generation_duplicates", size_t{0});
        }
        lastBoundedSweep = state.value("last_bounded_sweep", std::string{});
        reconstructionCursor = state.value("reconstruction_cursor", size_t{});
        if (construction.totalCost > budget)
            throw std::runtime_error("Checkpoint exceeds construction budget.");
        elapsedBefore = state.at("elapsed");
        restoredBestSeconds = state.value("best_found_seconds", -1.0);
        if (!std::isfinite(restoredBestSeconds) || restoredBestSeconds < -1 || restoredBestSeconds > elapsedBefore)
            throw std::runtime_error("Invalid checkpoint incumbent timestamp.");
        iterations = state.at("iterations"); duplicates = state.at("duplicates"); feasible = state.at("feasible");
        evaluated = state.at("evaluated"); improvements = state.at("improvements");
        if (feasible > evaluated || improvements > feasible)
            throw std::runtime_error("Invalid checkpoint evaluation counts.");
        trials = state.at("trials"); wins = state.at("wins"); costs = state.at("costs");
        peakOverall = state.at("best_overall");
        std::istringstream rng(state.at("rng").get<std::string>());
        if (!(rng >> random) || elapsedBefore < 0 || !std::isfinite(elapsedBefore))
            throw std::runtime_error("Invalid checkpoint search state.");
        replay(schedule, construction, jobs);
        if (!result.forecast)
            throw std::runtime_error("Checkpoint plan failed nominal replay.");
    };
    auto masterStep = [&] {
        if (nextColumn == pool.size())
            return;
        if (frontier.is_null()) {
            frontier = {{"jobs", missionRows(result.jobs)}, {"bookings", bookingRows(result.plan.schedule)},
                {"repositioning", repositioningRows(result.plan.schedule)},
                {"projects", result.plan.construction.selectedInfrastructureIds},
                {"start_days", result.plan.construction.startDays}};
        }
        const auto& first = pool.at(nextColumn);
        // Compare geometrically spaced ages so the frontier can reach newly
        // discovered columns before spending all its time on old pairs.
        const size_t pairCount = std::bit_width(nextColumn);
        // Include the earliest column even when the oldest dyadic offset falls short.
        const Json* second = partner ? &pool.at(partner == pairCount ? 0 :
            nextColumn - (size_t{1} << (partner - 1))) : nullptr;
        const int ship = first.at("ship");
        const int other = second ? second->at("ship").get<int>() : ship;
        const auto advance = [&] {
            if (++partner > pairCount) {
                ++nextColumn;
                partner = 0;
                frontier = nullptr;
            }
        };
        if (second && ship == other) {
            ++compatibilityRejected;
            advance();
            return;
        }
        SchedulingResult candidate;
        if (frontier.contains("repositioning")) {
            readRepositioning(frontier.at("repositioning"), candidate);
            if (std::any_of(candidate.repositioning.begin(), candidate.repositioning.end(),
                    [&](const auto& flight) { return flight.spacecraftId == ship || flight.spacecraftId == other; })) {
                ++compatibilityRejected;
                advance();
                return;
            }
        }
        std::unordered_set<int> assigned;
        std::map<int, Mission> manifests;
        for (const auto& row : frontier.at("jobs")) {
            auto job = readMission(row);
            manifests.emplace(job.id, std::move(job));
        }
        for (const auto& row : frontier.at("bookings")) {
            auto leg = readBooking(row);
            if (leg.spacecraftId != ship && leg.spacecraftId != other) {
                assigned.insert(leg.missionId);
                candidate.scheduled.push_back(std::move(leg));
            }
        }
        for (const Json* column : {&first, second}) {
            if (!column)
                continue;
            for (const auto& row : column->at("bookings")) {
                auto leg = readBooking(row);
                if (!assigned.insert(leg.missionId).second) {
                    ++compatibilityRejected;
                    advance();
                    return;
                }
                candidate.scheduled.push_back(std::move(leg));
            }
            for (const auto& row : column->at("jobs")) {
                auto job = readMission(row);
                manifests.insert_or_assign(job.id, std::move(job));
            }
        }
        std::vector<Mission> jobs;
        for (auto& [id, job] : manifests)
            jobs.push_back(std::move(job));
        candidate.missionsScheduled = static_cast<int>(candidate.scheduled.size());
        const auto build = readPortfolio(frontier.at("projects"), frontier.at("start_days"));
        auto key = planKey(candidate, build, jobs);
        if (history.contains(key)) {
            ++masterDuplicates;
            advance();
            return;
        }
        const auto before = result.trace.size();
        const bool valid = replay(candidate, build, jobs);
        history.remember(std::move(key));
        ++evaluated;
        ++masterTrials;
        feasible += valid;
        advance();
        if (result.trace.size() > before) {
            ++improvements;
            ++masterWins;
            report("master-improved", true);
        }
    };
    auto explore = [&] {
        const std::vector<Mission> noAid;
        const InventoryPlanningInput input{data.inventory, data.aidDemands, noAid};
        std::vector<int> projects;
        auto current = result.plan;
        auto currentJobs = result.jobs;
        if (longSearch->expandingHybrid && !exploration.is_null()) {
            currentJobs.clear();
            for (const auto& row : exploration.at("jobs"))
                currentJobs.push_back(readMission(row));
            current.schedule = {};
            if (exploration.contains("repositioning"))
                readRepositioning(exploration.at("repositioning"), current.schedule);
            for (const auto& row : exploration.at("bookings"))
                current.schedule.scheduled.push_back(readBooking(row));
            current.schedule.missionsScheduled = static_cast<int>(current.schedule.scheduled.size());
            current.construction = readPortfolio(exploration.at("projects"), exploration.at("starts"));
            if (!replay(current.schedule, current.construction, currentJobs, &current.forecastMetrics))
                throw std::runtime_error("Checkpoint exploratory plan failed nominal replay.");
            current.forecastScore = current.forecastMetrics.score;
        }
        const auto saveExploration = [&] {
            if (longSearch->expandingHybrid)
                exploration = {{"jobs", missionRows(currentJobs)}, {"bookings", bookingRows(current.schedule)},
                    {"repositioning", repositioningRows(current.schedule)},
                    {"projects", current.construction.selectedInfrastructureIds},
                    {"starts", current.construction.startDays}};
        };
        std::unordered_map<int, const Spacecraft*> carriers;
        std::unordered_map<int, std::vector<const Spacecraft*>> initialCarriers;
        for (const auto& ship : data.ships)
            carriers.emplace(ship.id, &ship);
        if (longSearch->neighborhoods)
            for (const auto& ship : data.ships)
                initialCarriers[ship.currentLocation].push_back(&ship);
        for (const auto& project : data.projects)
            if (project.status == ConstructionStatus::Proposed && project.constructionCost >= 0 &&
                project.constructionCost <= budget && project.constructionTime <= horizon)
                projects.push_back(project.id);
        if (data.missions.empty() && projects.empty())
            return;
        report("seed", true);
        if (longSearch->coordinatedSearch)
            history.remember(planKey(result.plan.schedule, result.plan.construction, result.jobs));
        if (longSearch->expandingHybrid && pool.empty())
            addColumns(result.plan.schedule, result.jobs);
        if (data.missions.empty() && projects.size() == 1) {
            for (const auto& ids : {std::vector<int>{}, projects}) {
                ++iterations;
                ++evaluated;
                if (replay({}, portfolio(ids), data.missions))
                    ++feasible;
            }
            return;
        }
        // Try a coordinated fleet reassignment without changing delivery slots.
        // Whole chains move together, so downstream bookings retain their carrier.
        if (longSearch->scalableCoordination && longSearch->resume) {
            const auto seed = result.plan.schedule;
            auto rematched = seed;
            std::map<int, std::vector<size_t>> chains;
            std::unordered_set<int> occupied, positioned;
            for (const auto& flight : seed.repositioning) {
                occupied.insert(flight.spacecraftId);
                positioned.insert(flight.spacecraftId);
            }
            for (size_t i = 0; i < seed.scheduled.size(); ++i) {
                const int id = seed.scheduled[i].spacecraftId;
                occupied.insert(id);
                chains[id].push_back(i);
            }
            std::unordered_map<int, std::vector<const Spacecraft*>> idleAt;
            for (const auto& ship : data.ships)
                if (!occupied.contains(ship.id))
                    idleAt[ship.currentLocation].push_back(&ship);
            for (auto& [location, idle] : idleAt)
                std::sort(idle.begin(), idle.end(), [](const auto* a, const auto* b) {
                    return std::tie(a->operatingCost, a->id) < std::tie(b->operatingCost, b->id);
                });
            std::unordered_map<int, const Mission*> jobs;
            const auto manifest = result.jobs;
            for (const auto& job : manifest)
                jobs.emplace(job.id, &job);
            size_t movedChains = 0, movedBookings = 0;
            for (auto& [id, bookingIndices] : chains) {
                PlanningBudget::checkpoint();
                if (positioned.contains(id))
                    continue;
                const auto& original = *carriers.at(id);
                const auto found = idleAt.find(original.currentLocation);
                if (found == idleAt.end())
                    continue;
                std::stable_sort(bookingIndices.begin(), bookingIndices.end(), [&](size_t a, size_t b) {
                    return seed.scheduled[a].departureTime < seed.scheduled[b].departureTime;
                });
                std::vector<RouteMetrics> metrics;
                for (size_t i : bookingIndices) {
                    const auto& leg = seed.scheduled[i];
                    const auto& mission = *jobs.at(leg.missionId);
                    RouteMetrics route;
                    if (!Dijkstra::measure(data.graph, leg.routeIds, mission.origin,
                            mission.destination, mission.cargoAmount, route))
                        break;
                    metrics.push_back(route);
                }
                if (metrics.size() != bookingIndices.size())
                    continue;
                for (const auto* idle : found->second) {
                    PlanningBudget::checkpoint();
                    if (idle->operatingCost >= original.operatingCost)
                        break;
                    if (occupied.contains(idle->id) || idle->reliability < original.reliability ||
                            idle->speed <= 0)
                        continue;
                    auto state = *idle;
                    std::vector<double> departures;
                    for (size_t j = 0; j < bookingIndices.size(); ++j) {
                        const auto& leg = seed.scheduled[bookingIndices[j]];
                        const auto& mission = *jobs.at(leg.missionId);
                        double arrival;
                        const double departure = std::max({leg.departureTime, state.availableAt,
                            leg.arrivalTime - metrics[j].time / state.speed});
                        if (!MissionScheduler::feasible(mission, state, departure, metrics[j], arrival) ||
                                std::abs(arrival - leg.arrivalTime) > 1e-8)
                            break;
                        departures.push_back(departure);
                        state.availableAt = arrival;
                        state.currentLocation = mission.destination;
                        state.currentFuel -= metrics[j].fuel;
                    }
                    if (departures.size() != bookingIndices.size())
                        continue;
                    for (size_t j = 0; j < bookingIndices.size(); ++j) {
                        auto& leg = rematched.scheduled[bookingIndices[j]];
                        leg.spacecraftId = idle->id;
                        leg.departureTime = departures[j];
                        leg.estimate = FlightEstimate::from(metrics[j], departures[j], idle->speed);
                    }
                    occupied.insert(idle->id);
                    ++movedChains;
                    movedBookings += bookingIndices.size();
                    break;
                }
            }
            if (movedChains) {
                const auto build = result.plan.construction;
                auto key = planKey(rematched, build, manifest);
                if (!history.contains(key)) {
                    const auto before = result.accepted;
                    const bool valid = replay(rematched, build, manifest);
                    history.remember(std::move(key));
                    ++evaluated;
                    feasible += valid;
                    std::cout << "CHAIN_REMATCH," << movedChains << ',' << movedBookings << ','
                        << valid << ',' << result.accepted - before << '\n';
                    if (result.accepted != before) {
                        ++improvements;
                        current = result.plan;
                        currentJobs = result.jobs;
                        saveExploration();
                        report("chain-rematch-improved", true);
                    }
                }
            }
        }
        // Diversify a mature Medium incumbent before returning to the
        // portfolio operator. Try cheaper routes without moving delivery slots.
        if (longSearch->scalableCoordination && longSearch->resume &&
                data.missions.size() >= 500 && data.missions.size() < 5000 &&
                stagnant >= 64 + data.missions.size()) {
            const auto routeStart = clock.elapsed();
            const auto& slots = result.plan.schedule.scheduled;
            const size_t slotCount = slots.size();
            std::unordered_map<int, double> speed;
            std::unordered_map<int, const Mission*> byId;
            const auto manifest = result.jobs;
            for (const auto& ship : data.ships)
                speed.emplace(ship.id, ship.speed);
            for (const auto& mission : manifest)
                byId.emplace(mission.id, &mission);
            const auto build = result.plan.construction;
            RouteSearchWorkspace workspace;
            const auto testRoute = [&](SchedulingResult&& candidate) {
                auto key = planKey(candidate, build, manifest);
                if (history.contains(key)) {
                    ++duplicates;
                    return;
                }
                const auto before = result.accepted;
                const bool valid = replay(candidate, build, manifest);
                history.remember(std::move(key));
                ++evaluated;
                feasible += valid;
                if (result.accepted != before) {
                    ++improvements;
                    report("slot-route-improved", true);
                }
            };
            for (size_t i = 0; i < slotCount; ++i) {
                PlanningBudget::checkpoint();
                for (const auto& criterion : {RouteWeights{0, 1, 0}, RouteWeights{1, 0, 0}}) {
                    const auto leg = result.plan.schedule.scheduled[i];
                    const auto& job = *byId.at(leg.missionId);
                    const auto path = Dijkstra::findShortestPath(data.graph, job.origin,
                        job.destination, criterion, job.cargoAmount, &workspace);
                    if (!path.found || path.routeIds == leg.routeIds)
                        continue;
                    RouteMetrics old;
                    if (!Dijkstra::measure(data.graph, leg.routeIds, job.origin, job.destination,
                            job.cargoAmount, old) ||
                        (path.metrics.distance >= old.distance && path.metrics.fuel >= old.fuel))
                        continue;
                    const double departure = leg.arrivalTime - path.metrics.time / speed.at(leg.spacecraftId);
                    if (departure + 1e-8 < leg.departureTime)
                        continue;
                    auto candidate = result.plan.schedule;
                    auto& updated = candidate.scheduled[i];
                    updated.departureTime = std::max(departure, leg.departureTime);
                    updated.fuelUsed = path.metrics.fuel;
                    updated.path = path.path;
                    updated.routeIds = path.routeIds;
                    updated.weights = criterion;
                    updated.estimate = FlightEstimate::from(path.metrics, updated.departureTime,
                        speed.at(leg.spacecraftId));
                    testRoute(std::move(candidate));
                }
            }
            std::cout << "SLOT_ROUTE_SWEEP," << slotCount << ',' << clock.elapsed() - routeStart << '\n';
            current = result.plan;
            currentJobs = result.jobs;
            saveExploration();
        }
        size_t segmentIterations = 0;
        const bool sizeAdaptiveRecovery = longSearch->scalableCoordination && data.missions.size() >= 50;
        const auto plateau = std::max<size_t>(64, std::min<size_t>(data.missions.size(), 512));
        while (true) {
            PlanningBudget::checkpoint();
            if (longSearch->expandingHybrid) {
                // When the incumbent stalls, spend more turns on generating
                // new schedules instead of recombining the same small pool.
                const auto plateau = 64 + data.missions.size();
                const size_t masterStride = data.missions.size() < 500 && stagnant >= plateau ? 4 : 1;
                const bool backlog = pool.size() - nextColumn > std::max<size_t>(32, data.ships.size() * 2);
                if (backlog || iterations % masterStride == 0)
                    masterStep();
                // Drain accumulated work before generating another batch. A
                // full validated proposal can still publish before admission.
                if (backlog && (!longSearch->reconstructChains || data.missions.size() >= 5000 ||
                        stagnant < 64 + data.missions.size())) {
                    ++throttled;
                    continue;
                }
            }
            size_t op = iterations % trials.size();
            // Every fourth attempt is reserved for exploration. Other attempts
            // prefer operators that have improved the incumbent per unit time.
            if (longSearch->adaptive) {
                if (!longSearch->coordinatedSearch && longSearch->neighborhoods && stagnant >= 64 + data.missions.size())
                    op = iterations % trials.size();
                else if (iterations % 4 == 0)
                    op = (iterations / 4) % trials.size();
                else {
                    op = 0;
                    for (size_t i = 1; i < trials.size(); ++i)
                        if (wins[i] / std::max(.001, costs[i]) >
                                wins[op] / std::max(.001, costs[op]))
                            op = i;
                }
            }
            const bool plateauRecovery = sizeAdaptiveRecovery && stagnant >= plateau;
            const bool extremePlateau = sizeAdaptiveRecovery && data.missions.size() >= 50000 && (longSearch->resume || stagnant >= 8);
            if (plateauRecovery && !extremePlateau)
                op = iterations % trials.size();
            const auto start = PlanningBudget::Clock::now();
            ++iterations;
            ++segmentIterations;
            ++trials[op];
            ++stagnant;
            const bool restart = longSearch->neighborhoods &&
                stagnant % (64 + data.missions.size()) == 0;
            if (restart && stagnant % (2 * (64 + data.missions.size())) == 0) {
                current = result.plan;
                currentJobs = result.jobs;
                saveExploration();
            }
            const auto& base = longSearch->neighborhoods ? current : result.plan;
            auto construction = base.construction;
            auto jobs = longSearch->neighborhoods ? currentJobs : result.jobs;
            SchedulingResult schedule;
            bool changesItineraries = true;
            const bool localRecovery = longSearch->scalableCoordination && data.missions.size() >= 5000;
            const bool targetedRecovery = (plateauRecovery || extremePlateau) &&
                (extremePlateau ? (segmentIterations % 32 != 31 || clock.remaining() < 1200) :
                 segmentIterations % (data.missions.size() >= 5000 ? 4 : 8) == 0);
            if (targetedRecovery || (localRecovery && (segmentIterations <= 4 || segmentIterations % 2 == 0)) ||
                recoveryTurn(longSearch->reconstructChains, data.missions.size(), stagnant, iterations)) {
                const auto seed = result.plan.schedule;
                const auto manifest = result.jobs;
                const auto incumbentBuild = result.plan.construction;
                auto sweep = "bounded-repair:" + planKey(seed, incumbentBuild, manifest);
                const size_t depth = localRecovery ? 1 : std::min<size_t>(8, std::bit_width(stagnant / 64));
                appendKey(sweep, depth);
                const auto omitted = manifest.size() - std::min(manifest.size(), seed.scheduled.size());
                const auto offset = longSearch->expandedCoordination && omitted ?
                    reconstructionCursor % omitted : (depth - 1) * 8;
                if (longSearch->expandedCoordination)
                    appendKey(sweep, offset);
                if (longSearch->scalableCoordination && omitted)
                    appendKey(sweep, (reconstructionCursor / omitted) % 2);
                const auto before = result.accepted;
                const auto evaluatedBefore = evaluated;
                const auto feasibleBefore = feasible;
                size_t generatedHere = 0, replayedHere = 0, validHere = 0, duplicateHere = 0;
                const bool repeatedSweep = sweep == lastBoundedSweep || history.contains(sweep);
                if (!repeatedSweep) {
                    std::cout << "BOUNDED_REPAIR_BEGIN," << iterations << ',' << stagnant
                              << ',' << depth << std::endl;
                    auto supplies = knownProductionChanges;
                    const auto builds = constructionEvents(data.projects, incumbentBuild);
                    supplies.insert(supplies.end(), builds.begin(), builds.end());
                    PlanImprover::ReconstructionWork reconstruction;
                    const bool extremeRecovery = localRecovery && data.missions.size() >= 50000;
                    std::unordered_set<int> shortageTargets;
                    if (extremeRecovery) {
                        for (const auto& job : manifest) {
                            if (!colonies.contains(job.destination) || (job.cargoType != ResourceType::Food && job.cargoType != ResourceType::Medicine))
                                continue;
                            const auto location = result.forecast->resourceOutcomes.find(job.destination);
                            if (location == result.forecast->resourceOutcomes.end())
                                continue;
                            const auto resource = location->second.find(job.cargoType);
                            if (resource != location->second.end() && resource->second.endingShortage > 0)
                                shortageTargets.insert(job.id);
                        }
                    }
                    PlanImprover::reconstructChains(seed, manifest, data.ships, data.graph,
                        data.inventory, weights, 8 * depth, [&](const SchedulingResult& candidate) {
                            ++generatedHere;
                            if (localRecovery && (replayedHere >= 2 ||
                                    (extremeRecovery && replayedHere > 0 && clock.remaining() < clock.reserve() + 5)))
                                return;
                            if (!longSearch->expandedCoordination && candidate.scheduled.size() <= seed.scheduled.size())
                                return;
                            auto key = planKey(candidate, incumbentBuild, manifest);
                            if (history.contains(key)) {
                                ++duplicates;
                                ++duplicateHere;
                                return;
                            }
                            const bool valid = replay(candidate, incumbentBuild, manifest);
                            ++replayedHere;
                            validHere += valid;
                            history.remember(std::move(key));
                            ++evaluated;
                            feasible += valid;
                        }, longSearch->scalableCoordination ? reconstructionCursor : offset, supplies, &reconstruction,
                        longSearch->expandedCoordination, longSearch->scalableCoordination, shortageTargets);
                    if (longSearch->expandedCoordination)
                        reconstructionCursor += std::max<size_t>(1, reconstruction.targets);
                    std::cout << "CHAIN_CANDIDATES," << iterations << ',' << offset << ','
                              << reconstruction.targets << ',' << reconstruction.trials << ','
                              << reconstruction.requirements << ',' << reconstruction.emptyRoute << ','
                              << reconstruction.emptyFuel << ',' << reconstruction.emptyDeadline << ','
                              << reconstruction.inventory << ',' << reconstruction.routeFailures << ','
                              << reconstruction.reservationFailures << ',' << reconstruction.branchLimit << ','
                              << reconstruction.chainLimit << ',' << reconstruction.trialLimit << ','
                              << generatedHere << ',' << replayedHere << ',' << validHere << ','
                              << duplicateHere << ',' << result.accepted - before << ',';
                    for (int id : reconstruction.attemptedMissions)
                        std::cout << id << ';';
                    std::cout << '\n';
                    std::cout << "RECONSTRUCTION_WORK," << iterations << ','
                              << reconstruction.seedInventoryRejected << ',' << reconstruction.trials
                              << ',' << reconstruction.routeFailures << ','
                              << reconstruction.reservationFailures << '\n';
                    // Solve a restricted binary construction subproblem exactly
                    // when all masks finish. Fix bookings and all other projects.
                    std::vector<int> switches;
                    auto fixed = incumbentBuild.selectedInfrastructureIds;
                    for (const auto& project : data.projects)
                        if (project.status == ConstructionStatus::Proposed && switches.size() < 3)
                            switches.push_back(project.id);
                    std::erase_if(fixed, [&](int id) {
                        return std::find(switches.begin(), switches.end(), id) != switches.end();
                    });
                    for (size_t mask = 0; !localRecovery && mask < (size_t{1} << switches.size()); ++mask) {
                        PlanningBudget::checkpoint();
                        auto ids = fixed;
                        for (size_t i = 0; i < switches.size(); ++i)
                            if (mask & (size_t{1} << i))
                                ids.push_back(switches[i]);
                        std::sort(ids.begin(), ids.end());
                        auto build = portfolio(ids);
                        if (build.totalCost > budget)
                            continue;
                        build.startDays = incumbentBuild.startDays;
                        std::erase_if(build.startDays, [&](const auto& day) {
                            return !std::binary_search(ids.begin(), ids.end(), day.first);
                        });
                        auto key = planKey(seed, build, manifest);
                        if (history.contains(key)) {
                            ++duplicates;
                            continue;
                        }
                        const bool valid = replay(seed, build, manifest);
                        history.remember(std::move(key));
                        ++evaluated;
                        feasible += valid;
                    }
                    if (sizeAdaptiveRecovery)
                        history.remember(sweep);
                    lastBoundedSweep = std::move(sweep);
                    std::cout << "BOUNDED_REPAIR_END," << iterations << ',' << generatedHere
                              << ',' << evaluated - evaluatedBefore << ',' << feasible - feasibleBefore
                              << ',' << result.accepted - before << ','
                              << std::chrono::duration<double>(PlanningBudget::Clock::now() - start).count()
                              << std::endl;
                }
                if (longSearch->expandedCoordination && repeatedSweep)
                    ++reconstructionCursor;
                costs[op] += std::chrono::duration<double>(PlanningBudget::Clock::now() - start).count();
                if (result.accepted != before) {
                    if (!sizeAdaptiveRecovery)
                        wins[op] += result.accepted - before;
                    improvements += result.accepted - before;
                    stagnant = 0;
                    current = result.plan;
                    currentJobs = result.jobs;
                    saveExploration();
                    report("bounded-repair-improved", true);
                }
                continue;
            } else if (longSearch->reconstructChains && data.missions.size() < 5000 &&
                    op == 2 && trials[op] % 2 == 1 && !jobs.empty()) {
                schedule = base.schedule;
                std::unordered_set<int> booked, occupied;
                for (const auto& leg : schedule.scheduled) {
                    booked.insert(leg.missionId);
                    occupied.insert(leg.spacecraftId);
                }
                for (const auto& flight : schedule.repositioning)
                    occupied.insert(flight.spacecraftId);
                std::vector<const Mission*> omitted;
                for (const auto& job : jobs)
                    if (!booked.contains(job.id))
                        omitted.push_back(&job);
                if (!omitted.empty() && !data.ships.empty()) {
                    const size_t probe = trials[op] / 2;
                    const auto& job = *omitted[probe % omitted.size()];
                    auto ship = data.ships[(probe / omitted.size()) % data.ships.size()];
                    const auto attempt = "position:" + planKey(schedule, construction, jobs);
                    auto key = attempt;
                    appendKey(key, ship.id, job.id);
                    if (!history.remember(std::move(key))) {
                        ++generationDuplicates;
                    } else if (!occupied.contains(ship.id) && ship.currentLocation != job.origin &&
                            ship.speed > 0 && ship.availableAt < job.deadline) {
                        const auto empty = Dijkstra::findShortestPath(data.graph, ship.currentLocation,
                            job.origin, RouteWeights{0, 1, 0}, 0);
                        const double arrival = ship.availableAt + empty.metrics.time / ship.speed;
                        if (empty.found && empty.metrics.fuel <= ship.currentFuel &&
                                arrival > ship.availableAt && arrival < job.deadline) {
                            auto positioned = ship;
                            positioned.currentLocation = job.origin;
                            positioned.currentFuel -= empty.metrics.fuel;
                            positioned.availableAt = arrival;
                            const auto loaded = Dijkstra::findShortestPath(data.graph, job.origin,
                                job.destination, weights, job.cargoAmount);
                            double delivery;
                            if (loaded.found && MissionScheduler::feasible(job, positioned, arrival,
                                    loaded.metrics, delivery)) {
                                schedule.repositioning.push_back({ship.id, ship.currentLocation,
                                    job.origin, ship.availableAt, arrival, empty.routeIds, {0, 1, 0}});
                                schedule.scheduled.push_back({job.id, ship.id, arrival, delivery,
                                    loaded.metrics.fuel, loaded.path, loaded.routeIds, weights,
                                    FlightEstimate::from(loaded.metrics, arrival, ship.speed)});
                                ++schedule.missionsScheduled;
                                std::erase(schedule.rejectedMissionIds, job.id);
                            }
                        }
                    }
                }
            } else if (longSearch->coordinatedSearch && op == 2 && !jobs.empty() &&
                    base.schedule.repositioning.empty()) {
                schedule = base.schedule;
                std::unordered_map<int, const Mission*> byId;
                std::unordered_set<int> booked;
                for (const auto& job : jobs)
                    byId.emplace(job.id, &job);
                for (const auto& leg : schedule.scheduled)
                    booked.insert(leg.missionId);
                std::vector<const Mission*> focuses;
                for (const auto& job : jobs)
                    if (!booked.contains(job.id))
                        focuses.push_back(&job);
                if (focuses.empty())
                    for (const auto& job : jobs)
                        focuses.push_back(&job);
                const auto sweep = repairCursor / focuses.size();
                const auto& focus = *focuses[repairCursor++ % focuses.size()];
                const size_t radius = 1 + std::bit_width(stagnant / 64);
                const auto related = [&](const Mission& job) {
                    return job.origin == focus.origin || job.destination == focus.destination ||
                        job.destination == focus.origin || job.origin == focus.destination;
                };
                const auto route = sweep % 3 == 0 ? weights :
                    (sweep % 3 == 1 ? RouteWeights{0, 1, 0} : RouteWeights{0, 0, 1});
                auto context = "repair:" + planKey(schedule, construction, jobs);
                appendKey(context, focus.id, radius, sweep % 3);
                if (history.contains(context)) {
                    ++repairSkips;
                    costs[op] += std::chrono::duration<double>(PlanningBudget::Clock::now() - start).count();
                    report("repeat-repair", false);
                    continue;
                }
                std::unordered_set<int> shipsToRepair, removed;
                std::unordered_map<int, size_t> suffixLengths;
                std::unordered_set<int> repositioned;
                for (const auto& flight : schedule.repositioning)
                    repositioned.insert(flight.spacecraftId);
                std::unordered_map<int, double> conflictStart;
                std::unordered_map<int, double> remainingFuel;
                for (const auto& ship : data.ships)
                    remainingFuel.emplace(ship.id, ship.currentFuel);
                const auto pickupRoute = Dijkstra::findShortestPath(data.graph, focus.origin,
                    focus.destination, RouteWeights{0, 1, 0}, focus.cargoAmount);
                for (const auto& leg : schedule.scheduled) {
                    PlanningBudget::checkpoint();
                    const auto& booking = *byId.at(leg.missionId);
                    const auto& initialShip = *carriers.at(leg.spacecraftId);
                    auto available = initialShip;
                    available.currentLocation = focus.origin;
                    available.currentFuel = remainingFuel.at(leg.spacecraftId);
                    available.availableAt = std::max(initialShip.availableAt, leg.departureTime);
                    double arrival;
                    const bool canUseSlot = pickupRoute.found && MissionScheduler::feasible(
                        focus, available, available.availableAt, pickupRoute.metrics, arrival);
                    remainingFuel.at(leg.spacecraftId) -= leg.fuelUsed;
                    const bool inventoryConflict = booking.cargoType == focus.cargoType &&
                        booking.origin == focus.origin && leg.departureTime <= focus.deadline;
                    const bool carrierConflict = booking.origin == focus.origin && canUseSlot &&
                        (booking.destination != focus.origin || leg.arrivalTime +
                            pickupRoute.metrics.time / initialShip.speed > focus.deadline ||
                            remainingFuel.at(leg.spacecraftId) < pickupRoute.metrics.fuel);
                    if (!repositioned.contains(leg.spacecraftId) && (inventoryConflict || carrierConflict) &&
                        (conflictStart.contains(leg.spacecraftId) || conflictStart.size() < radius)) {
                        const auto [entry, inserted] = conflictStart.try_emplace(leg.spacecraftId, leg.departureTime);
                        if (!inserted)
                            entry->second = std::min(entry->second, leg.departureTime);
                    }
                }
                for (const auto& [carrier, departure] : conflictStart)
                    shipsToRepair.insert(carrier);
                for (auto it = schedule.scheduled.rbegin(); it != schedule.scheduled.rend(); ++it) {
                    if (repositioned.contains(it->spacecraftId))
                        continue;
                    if (const auto conflict = conflictStart.find(it->spacecraftId); conflict != conflictStart.end()) {
                        if (it->departureTime >= conflict->second)
                            removed.insert(it->missionId);
                        continue;
                    }
                    const auto& job = *byId.at(it->missionId);
                    auto& length = suffixLengths[it->spacecraftId];
                    if (shipsToRepair.contains(it->spacecraftId) && length < 1 + radius / 3) {
                        removed.insert(it->missionId);
                        ++length;
                    } else if (length == 0 && shipsToRepair.size() < radius && related(job)) {
                        shipsToRepair.insert(it->spacecraftId);
                        removed.insert(it->missionId);
                        ++length;
                    } else {
                        length = 1 + radius / 3; // A retained leg closes the suffix.
                    }
                }
                std::erase_if(schedule.scheduled, [&](const auto& leg) { return removed.contains(leg.missionId); });
                schedule.missionsScheduled = static_cast<int>(schedule.scheduled.size());
                schedule.rejectedMissionIds.clear();
                for (const auto& job : jobs)
                    if (removed.contains(job.id) || (!booked.contains(job.id) && related(job)))
                        schedule.rejectedMissionIds.push_back(job.id);
                schedule.searchTrials = 0;
                schedule.acceptedMoves = 0;
                schedule = PlanImprover::improve(std::move(schedule), jobs, data.ships, data.graph,
                    data.inventory, route, horizon, true, true);
                repairMoves += schedule.acceptedMoves;
                history.remember(std::move(context));
            } else if (longSearch->neighborhoods && !restart && op != 1 && !base.schedule.scheduled.empty()) {
                schedule = base.schedule;
                const size_t radius = std::min(schedule.scheduled.size(), size_t{1} +
                    static_cast<size_t>(std::log2(1.0 + stagnant / (64.0 + data.missions.size()))));
                const size_t count = 1 + random() % radius;
                for (size_t move = 0; move < count; ++move) {
                    PlanningBudget::checkpoint();
                    auto& leg = schedule.scheduled[random() % schedule.scheduled.size()];
                    const auto job = std::find_if(jobs.begin(), jobs.end(),
                        [&](const Mission& m) { return m.id == leg.missionId; });
                    if (job == jobs.end())
                        continue;
                    const bool generated = std::none_of(data.missions.begin(), data.missions.end(),
                        [&](const Mission& m) { return m.id == job->id; });
                    auto shipment = *job;
                    auto ship = carriers.at(leg.spacecraftId);
                    auto route = leg.weights;
                    double depart = leg.departureTime;
                    switch (random() % 4) {
                    case 0:
                        route = random() % 2 ? RouteWeights{0, 1, 0} : RouteWeights{0, 0, 1};
                        break;
                    case 1:
                        depart = std::max(0.0, depart + (static_cast<int>(random() % 9) - 4) * .25);
                        break;
                    case 2:
                        if (const auto local = initialCarriers.find(shipment.origin);
                            local != initialCarriers.end())
                            ship = local->second[random() % local->second.size()];
                        break;
                    case 3:
                        if (generated) {
                            shipment.cargoAmount *= longSearch->expandingHybrid ?
                                .5 + std::generate_canonical<double, 32>(random) :
                                .5 + (random() % 5) * .25;
                            if (random() % 2 && !data.aidDemands.empty()) {
                                const auto& donor = data.aidDemands[random() % data.aidDemands.size()];
                                if (donor.type == shipment.cargoType && donor.available > donor.required &&
                                    donor.planetId != shipment.destination) {
                                    const auto other = std::find_if(data.ships.begin(), data.ships.end(),
                                        [&](const Spacecraft& s) { return s.currentLocation == donor.planetId; });
                                    if (other != data.ships.end()) {
                                        shipment.origin = donor.planetId;
                                        ship = &*other;
                                    }
                                }
                            }
                        }
                        break;
                    }
                    PathResult path;
                    if (route.distance == leg.weights.distance && route.fuel == leg.weights.fuel &&
                        route.time == leg.weights.time && route.risk == leg.weights.risk &&
                        route.reliability == leg.weights.reliability && shipment.origin == job->origin) {
                        path.path = leg.path;
                        path.routeIds = leg.routeIds;
                        path.found = Dijkstra::measure(data.graph, leg.routeIds, shipment.origin,
                            shipment.destination, shipment.cargoAmount, path.metrics);
                    } else {
                        path = Dijkstra::findShortestPath(data.graph, shipment.origin, shipment.destination,
                            route, shipment.cargoAmount);
                    }
                    auto projected = *ship;
                    projected.currentLocation = shipment.origin;
                    double arrival;
                    if (path.found && MissionScheduler::feasible(shipment, projected, depart, path.metrics, arrival)) {
                        *job = std::move(shipment);
                        leg = {leg.missionId, ship->id, depart, arrival, path.metrics.fuel, path.path, path.routeIds,
                            route, FlightEstimate::from(path.metrics, depart, ship->speed)};
                        schedule.revisedOrigins.erase(leg.missionId);
                    }
                }
                if (longSearch->expandingHybrid && op == 2 && schedule.scheduled.size() > 1) {
                    const auto isExternal = [&](int id) {
                        return std::any_of(data.missions.begin(), data.missions.end(),
                            [=](const Mission& m) { return m.id == id; });
                    };
                    const size_t index = random() % schedule.scheduled.size();
                    auto& leg = schedule.scheduled[index];
                    auto first = std::find_if(jobs.begin(), jobs.end(),
                        [&](const Mission& m) { return m.id == leg.missionId; });
                    if (first != jobs.end() && !isExternal(first->id)) {
                        const size_t otherIndex = random() % schedule.scheduled.size();
                        const auto otherId = schedule.scheduled[otherIndex].missionId;
                        const auto second = std::find_if(jobs.begin(), jobs.end(),
                            [=](const Mission& m) { return m.id == otherId; });
                        if (index != otherIndex && second != jobs.end() && !isExternal(otherId) &&
                            first->origin == second->origin && first->destination == second->destination &&
                            first->cargoType == second->cargoType && first->deadline == second->deadline) {
                            first->cargoAmount += second->cargoAmount;
                            schedule.scheduled.erase(schedule.scheduled.begin() + otherIndex);
                            jobs.erase(second);
                        } else if (const auto locally = initialCarriers.find(first->origin);
                            locally != initialCarriers.end()) {
                            const auto* ship = locally->second[random() % locally->second.size()];
                            if (ship->id != leg.spacecraftId) {
                                Mission part = *first;
                                part.id = LogisticsPlanner::firstAvailableMissionId(jobs, data.events);
                                part.cargoAmount *= .25 + .5 * std::generate_canonical<double, 32>(random);
                                const auto path = Dijkstra::findShortestPath(data.graph, part.origin,
                                    part.destination, leg.weights, part.cargoAmount);
                                double arrival;
                                const double depart = std::max(leg.departureTime, ship->availableAt);
                                if (path.found && MissionScheduler::feasible(part, *ship, depart, path.metrics, arrival)) {
                                    first->cargoAmount -= part.cargoAmount;
                                    schedule.scheduled.push_back({part.id, ship->id, depart, arrival, path.metrics.fuel,
                                        path.path, path.routeIds, leg.weights,
                                        FlightEstimate::from(path.metrics, depart, ship->speed)});
                                    jobs.push_back(part);
                                }
                            }
                        }
                        schedule.missionsScheduled = static_cast<int>(schedule.scheduled.size());
                    }
                }
            } else if (op == 1 && !projects.empty() && !restart) {
                changesItineraries = false;
                auto ids = construction.selectedInfrastructureIds;
                const auto pick = projects[random() % projects.size()];
                if (auto it = std::find(ids.begin(), ids.end(), pick); it != ids.end())
                    ids.erase(it);
                else {
                    ids.push_back(pick);
                    while (ids.size() > 1 && portfolio(ids).totalCost > budget)
                        ids.erase(ids.begin() + random() % (ids.size() - 1));
                }
                construction = portfolio(ids);
                if (longSearch->expandingHybrid && !ids.empty() && random() % 2) {
                    construction.startDays = base.construction.startDays;
                    std::erase_if(construction.startDays,
                        [&](const auto& row) { return std::find(ids.begin(), ids.end(), row.first) == ids.end(); });
                    const int id = ids[random() % ids.size()];
                    const auto p = std::find_if(data.projects.begin(), data.projects.end(),
                        [=](const auto& project) { return project.id == id; });
                    if (p != data.projects.end() && p->constructionTime <= horizon)
                        construction.startDays[id] = (horizon - p->constructionTime) *
                            std::generate_canonical<double, 32>(random);
                }
                schedule = base.schedule;
            } else {
                auto candidates = op == 0 ? jobs : data.missions;
                std::shuffle(candidates.begin(), candidates.end(), random);
                if (op == 2 && !candidates.empty()) {
                    // Coordinated destruction exposes alternatives to a greedy
                    // chain that always starts from the same high-benefit jobs.
                    const auto remove = random() % (candidates.size() + 1);
                    candidates.resize(candidates.size() - remove);
                }
                if (longSearch->expandingHybrid && restart && stagnant >= 2 * (64 + data.missions.size())) {
                    // Change the order of competition for ships and inventory,
                    // favoring obligations omitted by the exploratory schedule.
                    std::unordered_set<int> booked;
                    for (const auto& leg : base.schedule.scheduled)
                        booked.insert(leg.missionId);
                    std::stable_partition(candidates.begin(), candidates.end(),
                        [&](const Mission& mission) { return !booked.contains(mission.id); });
                }
                auto route = weights;
                if (op == 2) {
                    route.fuel += (random() % 8) * .125;
                    route.time += (random() % 8) * .125;
                }
                std::string generationKey;
                {
                    generationKey = "ordering:";
                    appendKey(generationKey, route);
                    for (const auto& job : candidates)
                        appendMissionKey(generationKey, job, job.origin);
                    if (history.contains(generationKey)) {
                        ++generationDuplicates;
                        costs[op] += std::chrono::duration<double>(PlanningBudget::Clock::now() - start).count();
                        report("repeat-ordering", false);
                        continue;
                    }
                }
                InitialSchedulingProfile indexed;
                indexed.useWorkspace = indexed.pruneRoutes = true;
                schedule = MissionScheduler::schedule(std::move(candidates), data.ships, data.graph, route,
                    false, {}, &input, true, {}, &indexed, true, sharedRoutes);
                if (op != 0)
                    jobs = data.missions;
                if (!generationKey.empty())
                    history.remember(std::move(generationKey));
            }
            auto key = planKey(schedule, construction, jobs);
            if (!history.contains(key)) {
                const auto before = result.trace.size();
                CivilizationMetrics metrics{};
                const bool valid = replay(schedule, construction, jobs, &metrics);
                history.remember(std::move(key));
                ++evaluated;
                if (valid)
                    ++feasible;
                if (valid && longSearch->expandingHybrid && changesItineraries)
                    addColumns(schedule, withOrigins(jobs, schedule));
                if (result.trace.size() > before) {
                    if (downhill && stagnant > 1)
                        ++escapes;
                    stagnant = downhill = 0;
                    ++wins[op];
                    ++improvements;
                    if (longSearch->neighborhoods)
                        std::cout << "NEIGHBORHOOD_IMPROVEMENT," << iterations << ',' << escapes << '\n';
                    report("improved", true);
                }
                if (valid && longSearch->neighborhoods) {
                    const bool better = objective.better(metrics, current.forecastMetrics);
                    const double loss = std::max(0.0, current.forecastScore - metrics.score);
                    const double temperature = std::min(1.0, .05 + .05 * stagnant / (64 + data.missions.size()));
                    const bool exploratory = longSearch->acceptWorse &&
                        std::generate_canonical<double, 32>(random) < std::exp(-loss / temperature) *
                            (objective.prioritizesSecurity() ? .05 : .5);
                    if (better || exploratory) {
                        downhill += !better;
                        current.schedule = std::move(schedule);
                        current.construction = std::move(construction);
                        current.forecastMetrics = metrics;
                        current.forecastScore = metrics.score;
                        currentJobs = withOrigins(std::move(jobs), current.schedule);
                        saveExploration();
                    }
                }
            } else {
                ++duplicates;
            }
            costs[op] += std::chrono::duration<double>(PlanningBudget::Clock::now() - start).count();
            report(op == 0 ? "multi-start" : op == 1 ? "portfolio" : "destroy-rebuild", false);
        }
    };

    auto exactHybrid = [&] {
        // Fix the menu at entry. A column is an entire spacecraft itinerary,
        // with concrete ship, departure times and routes.
        const auto seed = result.plan.schedule;
        const auto jobs = result.jobs;
        using Chain = std::vector<ScheduledMission>;
        std::map<int, std::vector<Chain>> columns;
        std::unordered_set<int> seedShips;
        for (const auto& leg : seed.scheduled) {
            seedShips.insert(leg.spacecraftId);
            auto& menu = columns[leg.spacecraftId];
            if (menu.empty())
                menu.emplace_back();
            menu.front().push_back(leg);
        }
        const std::vector<Mission> noAid;
        const InventoryPlanningInput input{data.inventory, data.aidDemands, noAid};
        InitialSchedulingProfile profile;
        profile.useWorkspace = profile.pruneRoutes = true;
        for (const auto& strategy : {RouteWeights{0, 1, 0}, RouteWeights{0, 0, 1}}) {
            auto alternative = MissionScheduler::schedule(jobs, data.ships, data.graph, strategy,
                false, {}, &input, true, {}, &profile);
            std::map<int, Chain> grouped;
            for (auto& leg : alternative.scheduled)
                grouped[leg.spacecraftId].push_back(std::move(leg));
            for (auto& [ship, chain] : grouped) {
                auto& menu = columns[ship];
                const auto same = [&](const Chain& other) {
                    return chain.size() == other.size() &&
                        std::equal(chain.begin(), chain.end(), other.begin(), [](const auto& a, const auto& b) {
                            return a.missionId == b.missionId && a.departureTime == b.departureTime &&
                                a.arrivalTime == b.arrivalTime && a.routeIds == b.routeIds;
                        });
                };
                if (std::none_of(menu.begin(), menu.end(), same))
                    menu.push_back(std::move(chain));
            }
        }
        std::vector<const std::vector<Chain>*> menus;
        for (auto& [ship, menu] : columns) {
            if (seedShips.contains(ship)) {
                auto prefix = menu.front();
                while (prefix.size() > 1) {
                    prefix.pop_back();
                    const auto samePrefix = [&](const Chain& other) {
                        return other.size() == prefix.size() &&
                            std::equal(other.begin(), other.end(), prefix.begin(), [](const auto& a, const auto& b) {
                                return a.missionId == b.missionId && a.departureTime == b.departureTime &&
                                    a.arrivalTime == b.arrivalTime && a.routeIds == b.routeIds;
                            });
                    };
                    if (std::none_of(menu.begin(), menu.end(), samePrefix))
                        menu.push_back(prefix);
                }
            }
            // A ship absent from the seed starts with the empty itinerary.
            if (!seedShips.contains(ship))
                menu.insert(menu.begin(), Chain{});
            else
                menu.emplace_back();
            menus.push_back(&menu);
        }
        std::vector<int> projects;
        for (const auto& p : data.projects)
            if (p.status == ConstructionStatus::Proposed && p.constructionCost >= 0 && p.constructionCost <= budget)
                projects.push_back(p.id);
        SchedulingResult candidate;
        std::unordered_set<int> used;
        std::vector<int> selected;
        size_t conflicts = 0, portfolios = 0;
        report("exact-seed", true);
        auto evaluatePortfolio = [&](auto&& self, size_t start) -> void {
            PlanningBudget::checkpoint();
            const auto build = portfolio(selected);
            if (build.totalCost > budget) {
                ++conflicts;
                return;
            }
            ++iterations;
            ++portfolios;
            const auto before = result.trace.size();
            if (replay(candidate, build, jobs))
                ++feasible;
            ++evaluated;
            if (result.trace.size() != before) {
                ++improvements;
                report("exact-improved", true);
            }
            report("exact-enumeration", false);
            for (size_t i = start; i < projects.size(); ++i) {
                selected.push_back(projects[i]);
                self(self, i + 1);
                selected.pop_back();
            }
        };
        auto combine = [&](auto&& self, size_t index, size_t edits) -> void {
            PlanningBudget::countState(PlanningBudget::StateVisit::PartialPlan);
            PlanningBudget::checkpoint();
            if (edits > menus.size() - index)
                return;
            if (index == menus.size()) {
                candidate.missionsScheduled = static_cast<int>(candidate.scheduled.size());
                evaluatePortfolio(evaluatePortfolio, 0);
                return;
            }
            const auto& menu = *menus[index];
            for (size_t choice = 0; choice < menu.size(); ++choice) {
                if (choice > 0 && !edits)
                    break;
                const auto& chain = menu[choice];
                if (std::any_of(chain.begin(), chain.end(),
                    [&](const auto& leg) { return used.contains(leg.missionId); })) {
                    ++conflicts;
                    continue;
                }
                const auto start = candidate.scheduled.size();
                for (const auto& leg : chain) {
                    used.insert(leg.missionId);
                    candidate.scheduled.push_back(leg);
                }
                self(self, index + 1, edits - (choice != 0));
                candidate.scheduled.resize(start);
                for (const auto& leg : chain)
                    used.erase(leg.missionId);
            }
        };
        // Leave the general-purpose mode available for large inputs. The
        // recursive exhaustive master is intended for Small scenarios.
        if (menus.size() + projects.size() > 256)
            throw std::invalid_argument("Exact hybrid requires at most 256 active ship and project decisions.");
        try {
            for (size_t depth = 0; depth <= menus.size(); ++depth) {
                combine(combine, 0, depth);
                std::cout << "EXACT_DEPTH," << depth << ',' << menus.size() << ',' << portfolios
                          << ',' << conflicts << ',' << result.plan.forecastScore << std::endl;
            }
        } catch (const PlanningBudget::Interrupted&) {
            std::cout << "EXACT_STATUS,interrupted," << portfolios << ',' << conflicts << std::endl;
            throw;
        }
        std::cout << "EXACT_STATUS,restricted-exhausted," << portfolios << ',' << conflicts << std::endl;
    };

    SchedulingResult prefix;
    try {
        if (longSearch && longSearch->resume) {
            clock.stage("restore");
            restore();
        } else {
        clock.stage("initial-validation");
        replay({}, {}, data.missions);
        clock.stage("initial-scheduling");
        const std::vector<Mission> noAid;
        const InventoryPlanningInput initialInventory{data.inventory, data.aidDemands, noAid};
        const double available = std::max(0.0, clock.remaining() - clock.reserve());
        const bool earlyAid = progressive && coordinatedAllocator && data.missions.size() >= 5000
            && std::isfinite(available);
        const bool largeConstruction = earlyAid && data.missions.size() < 50000;
        const double initialDeadline = clock.elapsed() + available *
            (largeConstruction ? .45 : earlyAid ? .30 : .65);
        const double constructionDeadline = clock.elapsed() + available * .82;
        if (longSearch && longSearch->reconstructChains && data.missions.size() >= 5000 && available > 0) {
            clock.stage("direct-seed");
            try {
                if (data.missions.size() < 50000) {
                    PlanningBudget::PhaseLimit limit(clock, clock.elapsed() + available * .10);
                    const auto direct = MissionScheduler::schedule(data.missions, data.ships, data.graph,
                        weights, false, {}, &initialInventory, true, {}, nullptr, false, sharedRoutes, true);
                    if (!direct.scheduled.empty())
                        replay(direct, {}, data.missions);
                } else {
                SchedulingResult direct;
                {
                    // Return the constructed prefix at the soft cutoff. Replay
                    // has its own window and must not inherit the routing cutoff.
                    const double now = clock.elapsed();
                    const double left = std::max(0.0, initialDeadline - now);
                    PlanningBudget::PhaseLimit limit(clock, now +
                        (data.missions.size() >= 50000 ? left * .65 : available * .10));
                    direct = MissionScheduler::schedule(data.missions, data.ships, data.graph,
                        weights, false, {}, &initialInventory, true, [](const SchedulingResult&) {},
                        nullptr, false, sharedRoutes, true);
                }
                if (!direct.scheduled.empty())
                {
                    clock.stage("direct-seed-validation");
                    replay(direct, {}, data.missions);
                }
                }
            } catch (const PlanningBudget::Interrupted&) {
                if (*clock.reason())
                    throw;
            }
            clock.stage("initial-scheduling");
        }
        const bool extendDirectSeed = longSearch && longSearch->reconstructChains &&
            (data.missions.size() >= 50000 || (largeConstruction && longSearch->scalableCoordination)) && !result.plan.schedule.scheduled.empty();
        size_t lastValidatedPrefix = 0;
        double nextPrefixCheck = 0;
        {
        PlanningBudget::PhaseLimit limit(clock, progressive ? initialDeadline : 0);
        prefix = MissionScheduler::schedule(data.missions, data.ships, data.graph, weights, false, {},
            &initialInventory, true, [&](const SchedulingResult& partial) {
                if (largeConstruction && lastValidatedPrefix && clock.elapsed() < nextPrefixCheck)
                    return;
                clock.stage("prefix-validation");
                const double before = clock.elapsed();
                replay(partial, {}, data.missions);
                lastValidatedPrefix = partial.scheduled.size();
                if (largeConstruction)
                    nextPrefixCheck = clock.elapsed() + 4 * (clock.elapsed() - before);
                clock.stage("initial-scheduling");
            }, profileInitial ? &result.initialProfile : nullptr, false, sharedRoutes, false,
            extendDirectSeed ? &result.plan.schedule : nullptr);
        }
        if (prefix.interrupted && (!progressive || *clock.reason()))
            throw PlanningBudget::Interrupted{};
        constructionDeferred = prefix.interrupted;
        clock.stage("prefix-validation");
        if (!progressive || prefix.scheduled.size() != lastValidatedPrefix)
            replay(prefix, {}, data.missions);
        if (prefix.interrupted) {
            std::unordered_set<int> assigned;
            for (const auto& leg : prefix.scheduled)
                assigned.insert(leg.missionId);
            prefix.rejectedMissionIds.clear();
            for (const auto& job : data.missions)
                if (!assigned.contains(job.id))
                    prefix.rejectedMissionIds.push_back(job.id);
        }
        initialEnd = clock.elapsed();

        // On the diverse Large catalog, validate the Greedy allocation
        // alongside construction before the remaining aid window is spent.
        if (largeConstruction && longSearch && longSearch->diverseInfrastructure) {
            const double remaining = std::max(0.0, clock.remaining() - clock.reserve());
            PlanningBudget::PhaseLimit limit(clock, clock.elapsed() + remaining * .55);
            try {
                clock.stage("large-supply-seed");
                const auto build = InfrastructureOptimizer::optimize(data.projects, budget);
                auto transfers = ResourceAllocator::allocate(data.aidDemands);
                const auto aid = LogisticsPlanner::createMissions(transfers, data.aidDemands,
                    ResourceType::Food, 24, LogisticsPlanner::firstAvailableMissionId(data.missions, data.events));
                auto jobs = data.missions;
                jobs.insert(jobs.end(), aid.begin(), aid.end());
                InitialSchedulingProfile indexed;
                indexed.useWorkspace = indexed.pruneRoutes = true;
                const InventoryPlanningInput input{data.inventory, data.aidDemands, aid};
                const auto seeded = MissionScheduler::schedule(jobs, data.ships, data.graph, weights,
                    false, {}, &input, true, {}, &indexed, false, sharedRoutes);
                const auto before = result.accepted;
                if (!seeded.interrupted)
                    replay(seeded, build, jobs);
                std::cout << "LARGE_SUPPLY_SEED," << seeded.missionsScheduled << ','
                    << seeded.interrupted << ',' << (result.accepted != before) << '\n';
            } catch (const PlanningBudget::Interrupted&) {
                if (*clock.reason())
                    throw;
            }
        }
        const auto coordinateIncumbent = [&](double searchDeadline = 0) {
            if (!coordinatedAllocator || !result.forecast)
                return;
            clock.stage("aid-coordination");
            ValidationTimer timer{&aidSeconds};
            auto candidate = result.plan;
            auto known = knownProductionChanges;
            const auto builds = constructionEvents(data.projects, candidate.construction);
            known.insert(known.end(), builds.begin(), builds.end());
            SimulationResult aidForecast;
            auto coordination = coordinateAid(candidate, result.jobs, data.inventory, data.aidDemands,
                data.ships, data.graph, objective, known, horizon,
                LogisticsPlanner::firstAvailableMissionId(result.jobs, data.events), indexedAid,
                AidRoutingOptions{reverseBounds, {}, [&, searchDeadline] {
                    return searchDeadline > 0 && clock.elapsed() >= searchDeadline;
                }}, progressive ? &aidForecast : nullptr);
            if (coordination.retained) {
                auto augmented = result.jobs;
                augmented.insert(augmented.end(), coordination.missions.begin(), coordination.missions.end());
                const auto before = result.trace.size();
                if (!progressive) {
                    replay(candidate.schedule, candidate.construction, augmented);
                } else if (!aidForecast.rerouted && intact(candidate.schedule, augmented, aidForecast) &&
                    (!longSearch->neighborhoods || std::all_of(candidate.schedule.scheduled.begin(),
                        candidate.schedule.scheduled.end(), [&](const auto& leg) {
                            return std::abs(aidForecast.deliveries.at(leg.missionId).arrival - leg.arrivalTime) <= 1e-8;
                        }))) {
                    ++result.evaluated;
                    publish(candidate.schedule, candidate.construction, std::move(aidForecast), augmented,
                        &candidate.forecastMetrics);
                }
                if (result.trace.size() != before)
                    result.coordinated = std::move(coordination);
            }
        };
        if (earlyAid) {
            // Protect critical supply work from the general construction portfolio.
            // Reuse any unused time in the downstream portfolio and search.
            // Large must still have time to finish critical aid after slow construction.
            // Leave the existing deadline for ordinary portfolio work and for Extreme.
            const bool protectLargeAid = largeConstruction && longSearch && longSearch->scalableCoordination;
            const double aidDeadline = protectLargeAid
                ? std::max(constructionDeadline, clock.elapsed() +
                    .94 * std::max(0.0, clock.remaining() - clock.reserve()))
                : constructionDeadline;
            PlanningBudget::PhaseLimit limit(clock, aidDeadline);
            try {
                const double aidWindow = std::max(0.0, aidDeadline - clock.elapsed());
                const double validationReserve = std::min(aidWindow * .45,
                    std::max(aidWindow * .15, result.validationSeconds));
                coordinateIncumbent(aidDeadline - validationReserve);
            } catch (const PlanningBudget::Interrupted&) {
                if (*clock.reason())
                    throw;
                constructionDeferred = true;
            }
        }

        try {
        PlanningBudget::PhaseLimit limit(clock, progressive ? constructionDeadline : 0);
        std::vector<Mission> jobs = data.missions;
        std::vector<Mission> aid;
        SchedulingResult initial;
        if (!coordinatedAllocator) {
            clock.stage("allocation");
            aid = proposeAid();
            jobs.insert(jobs.end(), aid.begin(), aid.end());
        }
        if (aid.empty())
            initial = !earlyAid && longSearch && longSearch->reconstructChains && result.plan.schedule.missionsScheduled >
                prefix.missionsScheduled ? result.plan.schedule : prefix;
        else {
            clock.stage("scheduling-with-aid");
            const InventoryPlanningInput input{data.inventory, data.aidDemands, aid};
            InitialSchedulingProfile indexed;
            indexed.useWorkspace = result.initialProfile.useWorkspace;
            indexed.pruneRoutes = result.initialProfile.pruneRoutes;
            initial = MissionScheduler::schedule(jobs, data.ships, data.graph, weights, false, {}, &input, true,
                {}, progressive ? &candidateProfile :
                    (longSearch && longSearch->expandingHybrid && profileInitial ? &indexed : nullptr),
                false, sharedRoutes);
        }
        clock.stage("candidate-planning");
        candidateStart = clock.elapsed();
        choose(std::move(initial), jobs, aid, data.inventory, data.aidDemands, data.ships, data.graph,
            data.projects, objective, colonies, budget, horizon, weights, knownProductionChanges,
            [&](const SchedulingResult& schedule, const InfrastructureOptimizationResult& construction,
                SimulationResult&& forecast) {
                if (!longSearch || !forecast.rerouted)
                    publish(schedule, construction, std::move(forecast), jobs);
            },
            &result.validationSeconds, &result.evaluated,
            longSearch && longSearch->expandingHybrid && result.initialProfile.pruneRoutes,
            sharedRoutes, progressive ? &candidateProfile : nullptr);

        if (!earlyAid)
            coordinateIncumbent();
        } catch (const PlanningBudget::Interrupted&) {
            if (!progressive || *clock.reason())
                throw;
            constructionDeferred = true;
        }
        }
        if (longSearch && result.forecast && !longSearch->replayOnly) {
            clock.stage("long-search");
            searchStart = clock.elapsed();
            // The incumbent has already passed nominal replay. Share its
            // identity with all subsequent candidate generators.
            history.remember(planKey(result.plan.schedule, result.plan.construction, result.jobs));
            if (longSearch->reconstructChains && !longSearch->resume) {
                const auto seed = result.plan.schedule;
                const auto jobs = result.jobs;
                const auto build = result.plan.construction;
                std::unordered_set<int> externalIds;
                if (data.missions.size() < 5000)
                    for (const auto& mission : data.missions)
                        externalIds.insert(mission.id);
                const double allowance = std::max(0.0, clock.remaining() - clock.reserve());
                PlanningBudget::PhaseLimit limit(clock, clock.elapsed() + .20 * allowance);
                try {
                    PlanImprover::reconstructChains(seed, jobs, data.ships, data.graph, data.inventory,
                        weights, std::min<size_t>(4096, jobs.size() * 8), [&](const SchedulingResult& candidate) {
                            if (!externalIds.empty()) {
                                std::unordered_set<int> assigned;
                                for (const auto& leg : candidate.scheduled)
                                    assigned.insert(leg.missionId);
                                if (std::any_of(result.plan.schedule.scheduled.begin(), result.plan.schedule.scheduled.end(),
                                        [&](const auto& leg) {
                                            return externalIds.contains(leg.missionId) && !assigned.contains(leg.missionId);
                                        }))
                                    return;
                            }
                            auto key = planKey(candidate, build, jobs);
                            if (history.contains(key)) {
                                ++duplicates;
                                return;
                            }
                            const auto before = result.accepted;
                            const bool valid = replay(candidate, build, jobs);
                            history.remember(std::move(key));
                            if (result.accepted != before)
                                report("chain-reconstructed", true);
                        });
                } catch (const PlanningBudget::Interrupted&) {
                    if (*clock.reason())
                        throw;
                }
            }
            if (longSearch->exactHybrid)
                exactHybrid();
            else
                explore();
        }
        result.planningComplete = true;
    } catch (const PlanningBudget::Interrupted&) {
        ++result.interrupted;
    }

    const double planningSeconds = clock.elapsed();
    clock.finalWork();
    if (prefix.interrupted && *clock.reason() && std::string_view(clock.exhaustedAt()) != "long-search" &&
        !prefix.scheduled.empty() && clock.memoryAvailable()) {
        try {
            clock.stage("final-prefix-validation");
            replay(prefix, {}, data.missions);
        } catch (const PlanningBudget::Interrupted&) {
            ++result.interrupted;
        }
    }
    // Publish the validated incumbent before optional event simulation.
    // A cooperative timeout in final replay must not delay recovery.
    const double publicationStart = clock.elapsed();
    if (longSearch)
        report("return", true);
    const double simulationStart = clock.elapsed();
    if (result.forecast && clock.memoryAvailable()) {
        try {
            clock.stage("simulation");
            PlanningBudget::checkpoint();
            auto events = data.events;
            const auto builds = constructionEvents(data.projects, result.plan.construction);
            events.insert(events.end(), builds.begin(), builds.end());
            auto known = knownProductionChanges;
            known.insert(known.end(), builds.begin(), builds.end());
            const auto population = data.populationByLocation();
            const SimulationObjective scoring{objective, result.plan.construction, &population,
                data.deprivationMortalityPerDay, data.operationalEnergyPerFuel, data.operationalEnergyReference,
                data.inventoryEnergyConversion};
            auto simulation = SimulationEngine::run(data.graph, data.inventory, result.jobs, data.ships,
                result.plan.schedule, events, {}, false, horizon, proactiveSimulation ? &known : nullptr, &scoring);
            PlanningBudget::checkpoint();
            result.simulation = std::move(simulation);
        } catch (const PlanningBudget::Interrupted&) {
            // An incomplete replay is never exposed as a simulation outcome.
        }
    }
    if (!result.forecast)
        for (const auto& job : data.missions)
            result.plan.schedule.rejectedMissionIds.push_back(job.id);
    if (longSearch)
        std::cout << "FINAL_PHASES," << planningSeconds << ',' << publicationStart - planningSeconds
                  << ',' << simulationStart - publicationStart << ',' << clock.elapsed() - simulationStart
                  << ',' << static_cast<bool>(result.simulation) << '\n';
    if (progressive)
        std::cout << "PROGRESSIVE_PROFILE," << initialEnd << ',' << candidateStart << ',' << searchStart << ','
                  << constructionDeferred << ',' << candidateProfile.totalSeconds << ','
                  << candidateProfile.routeSeconds << ',' << candidateProfile.inventorySeconds << ','
                  << candidateProfile.routeCalls << ',' << candidateProfile.routeHits << ','
                  << candidateProfile.nodes << ',' << result.validationSeconds << ',' << generationDuplicates << ','
                  << candidateProfile.localImprovementSeconds << ',' << aidSeconds << '\n';
    if (longSearch && result.simulation) {
        auto actualLegacy = legacy;
        auto actualExpanded = expanded;
        for (const auto& urgent : result.simulation->activatedUrgentMissions) {
            actualLegacy.addExternalObligation(urgent);
            actualExpanded.addExternalObligation(urgent);
        }
        const auto a = actualLegacy.evaluate(*result.simulation, result.plan.construction);
        const auto b = actualExpanded.evaluate(*result.simulation, result.plan.construction);
        std::cout << "LONG_REALIZED_OVERALL," << overall(*longSearch, a, b,
            elapsedBefore + clock.elapsed(), clock.peakBytes()) << '\n';
    }
    return result;
}
