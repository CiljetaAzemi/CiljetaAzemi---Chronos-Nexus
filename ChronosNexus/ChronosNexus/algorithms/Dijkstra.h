#pragma once
#include <limits>
#include <algorithm>
#include <deque>
#include <map>
#include <memory>
#include <tuple>

#include <vector>
#include <functional>
#include "../graph/GalaxyGraph.h"

struct RouteMetrics {
    double distance = 0;
    double fuel = 0;
    double time = 0; // Sum of upper bounds, used for deadlines and reservations.
    double risk = 0;
    double minimumTime = 0;
    double expectedTime = 0;
    double reliability = 1;

    void add(const Route& edge);
};

struct PathResult {
    bool found = false;
    double totalCost = 0.0;
    std::vector<int> path;
    int nodesExplored = 0;
    long long edgesExplored = 0;
    std::vector<int> routeIds;
    RouteMetrics metrics;
};

struct TravelTimeBounds {
    std::unordered_map<int, double> time;
    long long nodes = 0;
    long long edges = 0;
};

// Run-scoped exact routing reuse. The byte charge includes keys, container
// overhead, and route payloads. Interrupted searches never enter the cache.
class CandidateRouteMemo {
public:
    enum class Mode { Off, Paths, Constrained, Bounds, All };
    template<class Key, class Value>
    struct Table {
        const Value* find(const Key& key) {
            const auto it = values.find(key);
            if (it == values.end()) {
                ++misses;
                return nullptr;
            }
            ++hits;
            return &it->second.first;
        }
        void remember(const Key& key, Value value, size_t payload) {
            const size_t charge = payload + 2 * sizeof(Key) + sizeof(Value) + 128;
            if (charge > limit || values.contains(key))
                return;
            while (bytes + charge > limit) {
                const auto it = values.find(order.front());
                bytes -= it->second.second;
                values.erase(it);
                order.pop_front();
            }
            values.emplace(key, std::make_pair(std::move(value), charge));
            order.push_back(key);
            bytes += charge;
            peak = std::max(peak, bytes);
        }
        explicit Table(size_t limit) : limit(limit) {}
        size_t hits = 0, misses = 0, peak = 0;
    private:
        size_t limit, bytes = 0;
        std::map<Key, std::pair<Value, size_t>> values;
        std::deque<Key> order;
    };
    using PathKey = std::tuple<std::uint64_t, int, int, double, double, double, double, double, double>;
    using ConstrainedKey = std::tuple<PathKey, double, double>;
    using BoundKey = std::pair<std::uint64_t, int>;
    Table<PathKey, PathResult> paths{2 * 1024 * 1024};
    Table<ConstrainedKey, std::vector<PathResult>> constrained{1024 * 1024};
    Table<BoundKey, std::shared_ptr<const TravelTimeBounds>> bounds{2 * 1024 * 1024};
    std::unique_ptr<GalaxyGraph> reversedGraph;
    std::uint64_t reversedRevision = 0;
    explicit CandidateRouteMemo(Mode mode) : mode(mode), previous(current) {
        if (mode != Mode::Off) current = this;
    }
    ~CandidateRouteMemo() { current = previous; }
    CandidateRouteMemo(const CandidateRouteMemo&) = delete;
    CandidateRouteMemo& operator=(const CandidateRouteMemo&) = delete;
    static CandidateRouteMemo* active() { return current; }
    static CandidateRouteMemo* forComponent(Mode component) {
        return current && (current->mode == component || current->mode == Mode::All) ? current : nullptr;
    }
    static bool canReuseBounds(const GalaxyGraph& graph) {
        return forComponent(Mode::Bounds) && graph.locationCount() < 5000 && graph.routeCount() <= 20000;
    }
    static PathKey key(const GalaxyGraph& graph, int start, int destination,
        const RouteWeights& w, double cargo) {
        return {graph.revision(), start, destination, cargo,
            w.distance, w.fuel, w.time, w.risk, w.reliability};
    }
    static size_t payload(const PathResult& path) {
        return sizeof(int) * (path.path.capacity() + path.routeIds.capacity());
    }
private:
    Mode mode;
    CandidateRouteMemo* previous;
    inline static thread_local CandidateRouteMemo* current = nullptr;
};

// Reused by a caller issuing many searches on one graph revision.
class RouteSearchWorkspace {
    friend class Dijkstra;
    struct Label { double cost; int parent; std::uint64_t stamp = 0; };
    std::vector<Label> labels;
    std::vector<const std::vector<Route>*> outgoing;
    std::vector<std::pair<double, int>> queue;
    std::uint64_t stamp = 0;
    std::uint64_t revision = 0;
    const GalaxyGraph* graph = nullptr;
public:
    void prepare(const GalaxyGraph& source);
    size_t bytes() const;
};

class Dijkstra {
public:
    static std::shared_ptr<const TravelTimeBounds> candidateTimeBounds(const GalaxyGraph& graph, int receiver);
    static TravelTimeBounds reverseTimeBounds(const GalaxyGraph& reversed, int receiver,
        double maxTravelTime = std::numeric_limits<double>::infinity());
    static bool usable(const Route& edge, double cargo);
    static double edgeCost(const Route& edge, const RouteWeights& weights);
    static PathResult findShortestPath(
        const GalaxyGraph& graph,
        int start,
        int destination,
        const RouteWeights& weights = {},
        double cargo = 0,
        RouteSearchWorkspace* workspace = nullptr
    );
    static bool measure(const GalaxyGraph& graph,
        const std::vector<int>& routeIds, int origin, int destination,
        double cargo, RouteMetrics& metrics);
    static PathResult findNearest(const GalaxyGraph& graph, int start,
        const std::function<bool(int)>& isDestination,
        const RouteWeights& weights, double cargo = 0, RouteSearchWorkspace* workspace = nullptr);
};
