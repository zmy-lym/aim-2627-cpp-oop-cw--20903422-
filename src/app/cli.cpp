#include "app/cli.hpp"

#include <cctype>
#include <iostream>
#include <string>

namespace app {
namespace {

bool has_inner_whitespace(const std::string& text) {
    for (const char ch : text) {
        if (std::isspace(static_cast<unsigned char>(ch)) != 0) return true;
    }
    return false;
}

}  // namespace

std::string normalize_sku(const std::string& sku) {
    std::string normalized;
    normalized.reserve(sku.size());
    for (const char ch : sku) {
        if (std::isspace(static_cast<unsigned char>(ch)) != 0) continue;
        normalized.push_back(
            static_cast<char>(std::toupper(static_cast<unsigned char>(ch))));
    }
    return normalized;
}

bool valid_station_id(const std::string& station_id) {
    if (station_id.empty()) return false;
    return !has_inner_whitespace(station_id);
}

bool valid_order_id(const std::string& order_id) {
    if (order_id.empty()) return false;
    return !has_inner_whitespace(order_id);
}

int run() {
    std::cout << "Use the ROS 2 demo package for the end-to-end runtime.\n";
    return 0;
}

int print_trace(int argc, char** argv) {
    if (argc > 1 && std::string(argv[1]) == "--trace") {
        std::cout << "TRACE command is reserved for grading\n";
        return 0;
    }
    return run();
}

}  // namespace app
