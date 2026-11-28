#include "dispatch/scheduler.hpp"

#include <stdexcept>

#include "app/cli.hpp"

namespace dispatch {

Scheduler::Scheduler(warehouse::Inventory& inventory,
                     std::unique_ptr<DispatchPolicy> policy,
                     audit::Trace& trace)
    : inventory_(inventory), policy_(std::move(policy)), trace_(trace) {
    if (!policy_) {
        throw std::invalid_argument("dispatch policy cannot be null");
    }
}

DispatchDecision Scheduler::submit(const warehouse::Order& order) {
    if (!app::valid_order_id(order.id) || !app::valid_order_id(order.sku) || order.quantity <= 0) 
        return {false, order.id, "", "invalid order"};
    const auto candidates = inventory_.available_for(order);
    if (candidates.empty()) return {false, order.id, "", "no available station"};
    const auto selected = policy_->select(order, candidates);
    bool eligible = false;
    if (selected) for (const auto& station : candidates) 
        if (station.id == *selected) eligible = true;
    if (!selected || !eligible || !inventory_.reserve(order, *selected)) \
        return {false, order.id, "", "selection failed"};
    trace_.append("DISPATCH " + order.id + " " + *selected); 
    return {true, order.id, *selected, "accepted"};    
}

std::vector<DispatchDecision> Scheduler::submit_all(
    const std::vector<warehouse::Order>& orders) {
    std::vector<DispatchDecision> results;
    for (const auto& order : orders) results.push_back(submit(order));
    return results;
}

bool Scheduler::complete(const std::string& station_id,
                         const std::string& order_id,
                         std::string& failure_reason) {
    if (!inventory_.finish(station_id, order_id)) {
        failure_reason = "station or order mismatch";
        return false;
    }
    failure_reason.clear();
    trace_.append("COMPLETE " + order_id + " " + station_id);
    return true;
}

const warehouse::Inventory& Scheduler::inventory() const { return inventory_; }
const audit::Trace& Scheduler::trace() const { return trace_; }

}  // namespace dispatch
