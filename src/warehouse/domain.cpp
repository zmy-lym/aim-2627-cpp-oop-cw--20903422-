#include "warehouse/domain.hpp"

#include <stdexcept>

namespace warehouse {

void Inventory::add_station(const std::string& station_id, int stock) {
    if (!valid_text(station_id) || stock < 0 || stations_.count(station_id))
        throw std::invalid_argument("invalid or duplicate station");
    stations_.emplace(station_id, PickStation{station_id, stock, RobotState::idle, ""});
    }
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
    if (!valid_text(order))return result;
    for (const auto& entry : stations_) {
        const PickStation& station = entry.second;
        if (station.robot_state == RobotState::idle && station.stock >= order.quantity)
            result.push_back(station);
     }
    return result;
}

bool Inventory::reserve(const Order& order, const std::string& station_id) {
    if (!valid_text(order) || !valid_text(station_id)) return false;
    auto it = stations_.find(station_id);
    if (it == stations_.end()) return false;
    PickStation& station = it->second;
    if (station.robot_state != RobotState::idle || station.stock < order.quantity)
        return false;
    station.robot_state = RobotState::busy;
    station.current_order_id = order.order_id;
    station.stock -= order.quantity;
    return true;
}

bool Inventory::finish(const std::string& station_id,
                       const std::string& order_id) {
    (void)station_id;
    (void)order_id;
    throw std::runtime_error("TODO: implement Inventory::finish");
}

}  // namespace warehouse
