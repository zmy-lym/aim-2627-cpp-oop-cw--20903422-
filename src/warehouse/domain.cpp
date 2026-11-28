#include "warehouse/domain.hpp"

#include <cctype>
#include <stdexcept>
#include <string>

namespace warehouse {
namespace {

bool valid_text(const std::string& text) {
    if (text.empty()) return false;
    for (const char ch : text) {
        if (std::isspace(static_cast<unsigned char>(ch)) != 0) return false;
    }
    return true;
}

bool valid_order(const Order& order) {
    return valid_text(order.id) && valid_text(order.sku) &&
           order.quantity > 0;
}

}  // namespace

void Inventory::add_station(const std::string& station_id, int stock) {
    if (!valid_text(station_id) || stock < 0 || stations_.count(station_id))
        throw std::invalid_argument("invalid or duplicate station");
    stations_.emplace(station_id,
                      PickStation{station_id, stock, RobotState::idle, ""});
}

std::optional<PickStation> Inventory::station(
    const std::string& station_id) const {
    const auto it = stations_.find(station_id);
    if (it == stations_.end()) return std::nullopt;
    return it->second;
    
}

std::vector<PickStation> Inventory::stations() const {
    std::vector<PickStation> result;
    for (const auto& entry : stations_) result.push_back(entry.second);
    return result;
}

std::vector<PickStation> Inventory::available_for(const Order& order) const {
    std::vector<PickStation> result;
    if (!valid_order(order)) return result;
    for (const auto& entry : stations_) {
        const PickStation& station = entry.second;
        if (station.robot_state == RobotState::idle && station.stock >= order.quantity)
            result.push_back(station);
     }
    return result;
}

bool Inventory::reserve(const Order& order, const std::string& station_id) {
    if (!valid_order(order) || !valid_text(station_id)) return false;
    auto it = stations_.find(station_id);
    if (it == stations_.end()) return false;
    PickStation& station = it->second;
    if (station.robot_state != RobotState::idle || station.stock < order.quantity)
        return false;
    std::string assigned = order.id;
    station.current_order_id.swap(assigned);
    station.stock -= order.quantity;
    station.robot_state = RobotState::busy;
    return true;
}

bool Inventory::finish(const std::string& station_id,
                       const std::string& order_id) {
    if (!valid_text(station_id) || !valid_text(order_id)) return false;
    auto it = stations_.find(station_id);
    if (it == stations_.end()) return false;
    PickStation& station = it->second;
    if (station.robot_state != RobotState::busy || station.current_order_id != order_id)
        return false;
    station.robot_state = RobotState::idle;
    station.current_order_id.clear();
    return true;
}

}  // namespace warehouse
