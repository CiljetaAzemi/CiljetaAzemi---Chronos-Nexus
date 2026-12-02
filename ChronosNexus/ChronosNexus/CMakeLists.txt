cmake_minimum_required(VERSION 3.20)
project(ChronosNexus LANGUAGES CXX)

add_executable(ChronosNexus
    examples/Demonstration.cpp
    benchmarks/DatasetGenerator.cpp
    benchmarks/Measurements.cpp
    benchmarks/Benchmark.cpp
    tests/TestSupport.cpp
    tests/RoutingSimulationTests.cpp
    tests/LogisticsTests.cpp
    tests/InfrastructureTests.cpp
    tests/CivilizationTests.cpp
    tests/InventoryCacheTests.cpp
    tests/PlanImprovementTests.cpp
    tests/StressTests.cpp
    scenario/ScenarioJson.cpp
    scenario/ScenarioResult.cpp
    tests/ScenarioJsonTests.cpp
    tests/RegressionTests.cpp
    examples/RoutingDemo.cpp
    examples/PlanningDemo.cpp
    examples/LogisticsDemo.cpp
    algorithms/PlanningBudget.cpp
    algorithms/CivilizationObjective.cpp
    algorithms/CivilizationPlanner.cpp
    algorithms/PlanImprover.cpp
    algorithms/Dijkstra.cpp
    algorithms/InfrastructureOptimizer.cpp
    algorithms/MissionScheduler.cpp
    algorithms/ResourceAllocator.cpp
    graph/GalaxyGraph.cpp
    main.cpp
    simulation/RecoveryPlanner.cpp
    tests/DynamicReplanningTests.cpp
    simulation/SimulationEngine.cpp
)
set_target_properties(ChronosNexus PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO)
if(WIN32)
    target_link_libraries(ChronosNexus PRIVATE Psapi)
endif()
enable_testing()
add_test(NAME self-test COMMAND ChronosNexus --self-test)
