#include "TestSupport.h"
#include "../scenario/ScenarioJson.h"
#include "../third_party/nlohmann/json.hpp"

#include <sstream>
#include <string>
#include <cmath>

namespace regression {
namespace {
using Json = nlohmann::json;

scenario::Input parse(const std::string& text) {
    std::istringstream source(text);
    return scenario::loadJson(source);
}

void requireInvalid(const std::string& input, const std::string& expected) {
    try {
        parse(input);
    } catch (const std::invalid_argument& error) {
        require(std::string(error.what()).find(expected) != std::string::npos,
            "Scenario validation reported the wrong error");
        return;
    }
    require(false, "Invalid scenario was accepted");
}
}

void testScenarioJson() {
    const auto fixture = Json::parse(R"({
      "version": 1, "budget": 0, "horizon": 3,
      "locations": [{"id": 1, "type": "planet"}, {"id": 2, "type": "station"}],
      "routes": [{"id": 10, "from": 1, "to": 2, "distance": 4, "travel_time": 1, "fuel": 1, "capacity": 4}],
      "inventory": [
        {"location": 1, "resource": "water", "stock": 4, "target": 0, "storage": 8},
        {"location": 2, "resource": "water", "stock": 0, "target": 3, "storage": 8}
      ],
      "spacecraft": [{"id": 9, "location": 1, "cargo_capacity": 4, "fuel_capacity": 4, "fuel": 4, "speed": 1}],
      "missions": [{"id": 2, "origin": 1, "destination": 2, "resource": "water", "amount": 3, "deadline": 2, "priority": 4}],
      "events": [{"id": 8, "time": 0, "type": "route_blocked", "target": 10}]
    })");
    const auto input = parse(fixture.dump());
    require(input.data.stations.size() == 1 && input.data.missions.front().cargoType == ResourceType::Water,
        "JSON scenario was not mapped to the existing models");
    std::ostringstream exported;
    scenario::writeResult(input, exported);
    const auto result = Json::parse(exported.str());
    const auto& plan = result.at("planned");
    require(plan.at("assignments").size() == 1 &&
        plan.at("assignments").at(0).at("route_ids") == Json::array({10}) &&
        plan.at("assignments").at(0).at("spacecraft_id") == 9 &&
        plan.at("forecast").at("completed") == 1, "Expected a feasible nominal JSON assignment");
    require(result.at("simulation").at("completed") == 0 && result.at("simulation").at("failed") == 1 &&
        result.at("simulation").at("missions").at(0).at("status") == "failed" &&
        !result.at("simulation").at("missions").at(0).contains("arrival"),
        "Export mixed forecast and realized outcomes");
    const auto& repair = result.at("simulation").at("replanning_decisions").at(0);
    const auto& performance = result.at("performance");
    const auto& visits = performance.at("planner_state_visits");
    require(visits.at("plan_evaluations_started") == visits.at("plan_evaluations_completed") &&
        visits.at("plan_evaluations_started").get<unsigned long long>() > 0 &&
        visits.at("assignment_probes").get<unsigned long long>() > 0,
        "Planner state visits must include completed candidate replays and assignment probes.");
    require(performance.at("plan_candidate_evaluations").get<int>() > 0 &&
        performance.at("instrumented_total_routing_state_expansions").get<long long>() > 0 &&
        performance.at("global_unique_states_explored").is_null() &&
        performance.at("global_search_space_reduction_percent").is_null() &&
        performance.at("routing_state_expansions_retained_schedule_and_simulation").get<long long>() >= 0 &&
        performance.at("route_extension_pruned_percent_retained_schedule").is_null() &&
        performance.at("route_extensions_examined_retained_schedule") == 0,
        "Scenario telemetry must distinguish counted states from an inapplicable pruning ratio.");
    require(repair.at("reason") == "blocked_route" && repair.at("previous").at("route_ids") == Json::array({10}) &&
        repair.at("replacement").is_null() && repair.at("recovered") == false,
        "Export must retain the invalidated assignment and unsuccessful recovery.");

    auto urgent = fixture;
    auto mission = urgent["missions"][0];
    urgent["missions"] = Json::array();
    urgent["events"][0] = {{"id", 8}, {"time", 1}, {"type", "urgent_mission"}, {"mission", mission}};
    std::ostringstream urgentOutput;
    scenario::writeResult(parse(urgent.dump()), urgentOutput);
    const auto urgentResult = Json::parse(urgentOutput.str());
    const auto& urgentRepair = urgentResult.at("simulation").at("replanning_decisions").at(0);
    require(urgentResult.at("planned").at("assignments").empty() &&
        urgentRepair.at("previous").is_null() && urgentRepair.at("recovered") == true &&
        urgentRepair.at("replacement").at("departure") == 1 &&
        urgentResult.at("simulation").at("missions").at(0).at("kind") == "urgent" &&
        urgentResult.at("simulation").at("completed") == 1,
        "Urgent JSON missions must become visible only at their event time.");
    auto later = mission;
    later["id"] = 3;
    later["priority"] = 12;
    urgent["events"].push_back({{"id", 9}, {"time", 1.5}, {"type", "urgent_mission"}, {"mission", later}});
    std::ostringstream competingOutput;
    scenario::writeResult(parse(urgent.dump()), competingOutput);
    const auto competing = Json::parse(competingOutput.str());
    const auto& competingActual = competing.at("simulation");
    require(competing.at("planned").at("forecast") == urgentResult.at("planned").at("forecast") &&
        competingActual.at("completed") == 1 && competingActual.at("failed") == 1 &&
        competingActual.at("service_obligations") == 2 &&
        std::abs(competingActual.at("civilization").at("service").get<double>() - 0.25) < 1e-12,
        "An unserved external request must count in the denominator without entering the earlier plan.");
    urgent["events"].erase(1);
    urgent["missions"].push_back(mission);
    requireInvalid(urgent.dump(), "events[0]: duplicate id");

    requireInvalid("{", "Invalid scenario JSON");
    auto invalid = fixture;
    invalid["routes"][0]["to"] = 99;
    requireInvalid(invalid.dump(), "routes[0]: to: unknown location");
    invalid = fixture;
    invalid["spacecraft"][0]["fuel"] = "four";
    requireInvalid(invalid.dump(), "spacecraft[0]: fuel:");
    invalid = fixture;
    invalid["inventory"].push_back(fixture["inventory"][0]);
    requireInvalid(invalid.dump(), "inventory[2]: duplicate location/resource account");
    invalid = fixture;
    invalid["missions"][0]["resource"] = "food";
    requireInvalid(invalid.dump(), "missions[0]: mission requires inventory accounts");
    invalid = fixture;
    invalid["events"][0]["announced"] = true;
    requireInvalid(invalid.dump(), "events[0]: announced:");
    auto weighted = fixture;
    weighted["events"] = Json::array();
    auto fast = weighted["routes"][0];
    fast.update(Json{{"id", 12}, {"distance", 40}, {"travel_time", 0.25}});
    weighted["routes"].push_back(fast);
    for (const auto& [metric, expected] : {std::pair{"distance", 10}, std::pair{"time", 12}}) {
        weighted["missions"][0]["route_weights"] = {{metric, 1}};
        std::ostringstream output;
        scenario::writeResult(parse(weighted.dump()), output);
        require(Json::parse(output.str())["planned"]["assignments"][0]["route_ids"] == Json::array({expected}),
            "Declared mission weights must change the selected route.");
    }
    weighted["missions"][0]["route_weights"] = {{"risk", -1}};
    requireInvalid(weighted.dump(), "risk:");
    weighted["missions"][0]["route_weights"] = {{"fuel", 0}};
    requireInvalid(weighted.dump(), "at least one weight must be positive");

    const auto demographic = Json::parse(R"({
        "version":1, "budget":0, "horizon":5, "deprivation_mortality_per_day":0.5,
        "operational_energy_per_fuel_unit":2, "operational_energy_reference":10,
        "locations":[{"id":1,"type":"planet","population":100}],
        "routes":[], "spacecraft":[], "missions":[],
        "inventory":[{"location":1,"resource":"water","stock":0,"target":0,
                      "production":2,"consumption":2,"storage":10}],
        "events":[
            {"id":1,"time":1,"type":"resource_unavailable","target":1,"resource":"water","duration":2},
            {"id":2,"time":2,"type":"population_increase","target":1,"population_added":20},
            {"id":3,"time":2,"type":"resource_unavailable","target":1,"resource":"water","duration":2},
            {"id":4,"time":3,"type":"new_colony_discovered","target":2,"population":10,
             "inventory":[{"resource":"water","stock":0,"target":0,"production":0,"consumption":1,"storage":10}],
             "routes":[{"id":15,"from":1,"to":2,"distance":1,"travel_time":1,"fuel":1,"capacity":5}]}
        ]
    })");
    const auto discoveryData = parse(demographic.dump());
    require(!discoveryData.data.graph.hasLocation(2), "Undiscovered topology leaked into initial planning.");
    std::ostringstream demographicOutput;
    scenario::writeResult(discoveryData, demographicOutput);
    const auto demographicResult = Json::parse(demographicOutput.str());
    const auto& demo = demographicResult.at("simulation");
    const auto& supplement = demo.at("civilization_realized_supplement");
    const auto& cohort = supplement.at("population_cohort_model");
    const double expected = 100 * std::exp(-1.5) + 30 * std::exp(-1.0);
    require(demo.at("events_processed") == 4 && demo.at("unsupported_events") == 0 &&
        demo.at("stockout_amount") == 8 && cohort.at("introduced") == 30 &&
        std::abs(cohort.at("expected_survivors").get<double>() - expected) < 1e-10 &&
        std::abs(cohort.at("expected_survival_rate").get<double>() - expected / 130) < 1e-12 &&
        supplement.at("modeled_operational_energy_consumed") == 0 &&
        supplement.at("observed_population_survival_rate").is_null() &&
        !supplement.at("scenario_modeled_score").is_null(),
        "Discovery and overlapping outages must affect only the actual exposure of each population cohort.");
    auto badOutage = demographic;
    badOutage["events"][0]["duration"] = 10;
    requireInvalid(badOutage.dump(), "outage must end within");

    auto discoveredDetour = fixture;
    auto firstLeg = fixture["routes"][0];
    auto secondLeg = firstLeg;
    firstLeg.update(Json{{"id", 11}, {"to", 3}, {"travel_time", 0.5}});
    secondLeg.update(Json{{"id", 12}, {"from", 3}, {"travel_time", 0.5}});
    discoveredDetour["events"].insert(discoveredDetour["events"].begin(),
        Json{{"id", 7}, {"time", 0}, {"type", "new_colony_discovered"}, {"target", 3},
            {"routes", Json::array({firstLeg, secondLeg})}});
    discoveredDetour["operational_energy_per_fuel_unit"] = 2;
    discoveredDetour["operational_energy_reference"] = 10;
    discoveredDetour["operational_energy_per_inventory_unit"] = 3;
    discoveredDetour["inventory"].push_back({{"location", 1}, {"resource", "energy"},
        {"stock", 2}, {"target", 0}, {"storage", 8}, {"consumption", 2}});
    std::ostringstream detourOutput;
    scenario::writeResult(parse(discoveredDetour.dump()), detourOutput);
    const auto detour = Json::parse(detourOutput.str());
    require(detour["planned"]["assignments"][0]["route_ids"] == Json::array({10}) &&
        detour["simulation"]["completed"] == 1 &&
        detour["simulation"]["replanning_decisions"][0]["replacement"]["route_ids"] == Json::array({11,12}) &&
        detour["simulation"]["civilization_realized_supplement"]["modeled_flight_energy"] == 4 &&
        detour["simulation"]["civilization_realized_supplement"]["modeled_stationary_energy"] == 6 &&
        detour["simulation"]["civilization_realized_supplement"]["modeled_operational_energy_consumed"] == 10,
        "A discovered connection must become available to recovery without leaking into nominal planning.");
}
}
