#include "dispatch/scheduler.hpp"

#include <cctype>
#include <stdexcept>
#include <string>

namespace dispatch {
namespace {

bool valid_text(const std::string& text) {
    if (text.empty()) return false;
    for (const char ch : text) {
        if (std::isspace(static_cast<unsigned char>(ch)) != 0) return false;
    }
    return true;
}

bool valid_order(const warehouse::Order& order) {
    return valid_text(order.id) && valid_text(order.sku) &&
           order.quantity > 0;
}

}  // namespace

Scheduler::Scheduler(warehouse::Inventory& inventory,
                     std::unique_ptr<DispatchPolicy> policy,
                     audit::Trace& trace)
    : inventory_(inventory), policy_(std::move(policy)), trace_(trace) {
    if (!policy_) {
        throw std::invalid_argument("dispatch policy cannot be null");
    }
}

DispatchDecision Scheduler::submit(const warehouse::Order& order) {
    if (!valid_order(order)) return {false, order.id, "", "invalid order"};
    const auto candidates = inventory_.available_for(order);
    if (candidates.empty())
        return {false, order.id, "", "no available station"};
    const auto selected = policy_->select(order, candidates);
    bool eligible = false;
    if (selected) {
        for (const auto& station : candidates) {
            if (station.id == *selected) eligible = true;
        }
    }
    if (!selected || !eligible || !inventory_.reserve(order, *selected)) {
        return {false, order.id, "", "selection failed"};
    }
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
