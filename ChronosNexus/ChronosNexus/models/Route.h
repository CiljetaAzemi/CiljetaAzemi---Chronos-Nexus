#pragma once

struct RouteWeights {
    double distance = 1.0;
    double fuel = 0.0;
    double time = 0.0;
    double risk = 0.0;
    double reliability = 0.0;
};
#include <optional>

class Route {
public:
    // Identification
    int id;
    int from;
    int to;

    // Travel information
    double distance;
    double travelTime;
    double fuelConsumption;

    // Risk and reliability
    double risk;
    double reliability;

    // Transportation capacity
    double maxCapacity;

    // Current availability
    bool isAvailable;

    // Route type
    bool isWormhole;

    // Bounds at reference speed. Legacy routes have a fixed travel time.
    std::optional<double> minimumTravelTime;
    std::optional<double> maximumTravelTime;
    double minimumTime() const { return minimumTravelTime.value_or(travelTime); }
    double maximumTime() const { return maximumTravelTime.value_or(travelTime); }
};

