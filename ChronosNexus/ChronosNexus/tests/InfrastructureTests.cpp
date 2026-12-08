#include "TestSupport.h"
#include "../algorithms/CivilizationPlanner.h"
#include "../algorithms/InfrastructureOptimizer.h"
#include "../algorithms/CivilizationObjective.h"
#include <algorithm>

namespace regression {
void testInfrastructure() {
    {
        GalaxyGraph graph;
        graph.addLocation(1);
        std::vector<Infrastructure> facilities(8);
        InfrastructureOptimizationResult selected;
        for (size_t i = 0; i < facilities.size(); ++i) {
            auto& facility = facilities[i];
            facility.id = static_cast<int>(i);
            facility.type = static_cast<InfrastructureType>(i);
            facility.locationId = 1;
            facility.constructionTime = 2;
            selected.selectedInfrastructureIds.push_back(facility.id);
        }
        facilities[0].resourceImpact = {{ResourceType::Medicine, 1}};
        facilities[0].energyImpact = 2;
        facilities[0].populationImpact = 7;
        facilities[0].constructionEnergy = 11;
        const std::vector<ResourceDemand> stock{{1, 0, 0, 1, ResourceType::Energy, 0, 1},
            {1, 0, 0, 1, ResourceType::Medicine}};
        const auto events = CivilizationPlanner::constructionEvents(facilities, selected);
        const CivilizationObjective objective(stock, {}, facilities, {}, 5, 100,
            CivilizationObjective::parseWeights("balanced"));
        const SimulationObjective scoring{objective, selected, nullptr, {}, 2, 20, 3};
        const auto actual = SimulationEngine::run(graph, stock, {}, {}, {}, events, {}, false, 5, nullptr, &scoring);
        require(events.size() == 9 && actual.constructionCompletions.size() == 8 &&
            actual.constructionCompletions.at(0) == 2 && actual.finalResources.at(1) == 6 &&
            actual.infrastructureEnergyProduced == 6 && actual.populationOutcomes.at(1).introduced == 7,
            "All facilities complete once and each declared production effect applies.");
        require(actual.modeledFlightEnergy == 0 && actual.modeledStationaryEnergy == 9 &&
            actual.completedConstructionEnergy == 11 && actual.modeledOperationalEnergy == 20,
            "Stationary energy counts only served load. Construction energy is charged once per completed project.");
    }
    std::vector<Infrastructure> projects(4);
    const int costs[] = {40, 50, 60, 30};
    const int values[] = {60, 80, 90, 45};
    for (int i = 0; i < 4; ++i) {
        projects[i].id = i;
        projects[i].constructionCost = costs[i];
        projects[i].strategicValue = values[i];
    }
    int exact = 0;
    for (int mask = 0; mask < 16; ++mask) {
        int cost = 0;
        int value = 0;
        for (int i = 0; i < 4; ++i)
            if (mask & (1 << i)) {
                cost += costs[i];
                value += values[i];
            }
        if (cost <= 100)
            exact = std::max(exact, value);
    }
    const auto dp = InfrastructureOptimizer::optimize(projects, 100);
    require(dp.totalStrategicValue == exact && dp.totalCost <= 100,
        "Knapsack must equal exhaustive subset enumeration.");
}
}
