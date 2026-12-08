#pragma once

#include <chrono>
#include <atomic>
#include <cstddef>
#include <csignal>
#include <string>
#include <string_view>

struct BudgetLimits {
    double seconds = 0;
    std::size_t memoryMiB = 0;
    double reserveSeconds = 0;
    bool enabled() const { return seconds > 0 || memoryMiB > 0; }
    bool parse(std::string_view option);
};

class PlanningBudget {
public:
    struct Interrupted {};
    struct SearchWork {
        unsigned long long states = 0, edges = 0;
        unsigned long long constrainedStates = 0, constrainedEdges = 0, constrainedPruned = 0;
        unsigned long long planStatesStarted = 0, planStatesCompleted = 0;
        unsigned long long constructionStates = 0, assignmentStates = 0;
        unsigned long long repairStates = 0, reconstructionStates = 0;
        unsigned long long allocationStates = 0, partialPlanStates = 0;
    };
    enum class StateVisit { PlanStart, PlanComplete, Construction, Assignment, Repair, Reconstruction,
        Allocation, PartialPlan };
    static void countState(StateVisit visit, unsigned long long count = 1) {
        const auto increment = [&](SearchWork& work) {
            switch (visit) {
            case StateVisit::PlanStart: work.planStatesStarted += count; break;
            case StateVisit::PlanComplete: work.planStatesCompleted += count; break;
            case StateVisit::Construction: work.constructionStates += count; break;
            case StateVisit::Assignment: work.assignmentStates += count; break;
            case StateVisit::Repair: work.repairStates += count; break;
            case StateVisit::Reconstruction: work.reconstructionStates += count; break;
            case StateVisit::Allocation: work.allocationStates += count; break;
            case StateVisit::PartialPlan: work.partialPlanStates += count; break;
            }
        };
        if (current)
            increment(current->searchWork);
        if (measuredWork)
            increment(*measuredWork);
    }
    template<class Replay>
    static auto evaluatePlan(Replay&& replay) {
        countState(StateVisit::PlanStart);
        auto result = replay();
        countState(StateVisit::PlanComplete);
        return result;
    }
    struct ConstructionVisits {
        unsigned long long visited = 0;
        ~ConstructionVisits() { countState(StateVisit::Construction, visited); }
    };
    class RoutingMeasurement {
    public:
        RoutingMeasurement() : previous(measuredWork) { measuredWork = &work; }
        ~RoutingMeasurement() { measuredWork = previous; }
        RoutingMeasurement(const RoutingMeasurement&) = delete;
        RoutingMeasurement& operator=(const RoutingMeasurement&) = delete;
        SearchWork work;
    private:
        SearchWork* previous;
    };
    struct RouteWork {
        explicit RouteWork(bool constrained = false) : constrained(constrained) {}
        ~RouteWork() {
            const auto accumulate = [&](SearchWork& work) {
                work.states += states;
                work.edges += edges;
                if (constrained) {
                    work.constrainedStates += states;
                    work.constrainedEdges += edges;
                    work.constrainedPruned += pruned;
                }
            };
            if (current)
                accumulate(current->searchWork);
            if (measuredWork)
                accumulate(*measuredWork);
        }
        bool constrained;
        unsigned long long states = 0, edges = 0, pruned = 0;
    };
    const SearchWork& routingWork() const { return searchWork; }
    class PhaseLimit {
    public:
        PhaseLimit(PlanningBudget& clock, double at) : clock(clock), previous(clock.phaseDeadline) {
            clock.phaseDeadline = at;
        }
        ~PhaseLimit() { clock.phaseDeadline = previous; }
        PhaseLimit(const PhaseLimit&) = delete;
        PhaseLimit& operator=(const PhaseLimit&) = delete;
    private:
        PlanningBudget& clock;
        double previous;
    };
    using Clock = std::chrono::steady_clock;

    explicit PlanningBudget(BudgetLimits limits);
    ~PlanningBudget() { current = previous; }
    PlanningBudget(const PlanningBudget&) = delete;
    PlanningBudget& operator=(const PlanningBudget&) = delete;

    static void checkpoint() {
        if (current)
            current->check();
    }

    void stage(const char* value) { stageName = value; }
    void finalWork() { finalizing = true; }
    void requestStop() { stopRequested.store(true, std::memory_order_relaxed); }
    static void consoleInterrupt(int) { consoleStop = 1; }
    double elapsed() const;
    double remaining() const;
    double reserve() const { return reserved; }
    std::size_t memoryLimitMiB() const { return limits.memoryMiB; }
    std::size_t peakBytes() const;
    bool memoryAvailable() const;
    const char* reason() const { return exhaustedReason; }
    const char* exhaustedAt() const { return exhaustedStage; }

private:
    static inline thread_local SearchWork* measuredWork = nullptr;
    void check();
    static inline thread_local PlanningBudget* current = nullptr;
    static inline volatile std::sig_atomic_t consoleStop = 0;
    PlanningBudget* previous = current;
    BudgetLimits limits;
    Clock::time_point started = Clock::now();
    Clock::time_point lastMemorySample{};
    double reserved = 0;
    double phaseDeadline = 0;
    const char* stageName = "input";
    const char* exhaustedReason = "";
    const char* exhaustedStage = "";
    bool finalizing = false;
    SearchWork searchWork;
    std::atomic<bool> stopRequested{false};
};
