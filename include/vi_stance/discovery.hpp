#pragma once
#include "vi_stance/profile.hpp"
#include <vise.h>
#include <vise.hpp>
#include <array>
#include <span>
#include <unordered_set>
#include <vector>
namespace vi_stance {
inline constexpr float kSavedCarDiscoveryRangeMeters=100.0f;
struct SavedVehicleIndex {
    std::unordered_set<std::uint64_t> models;
    std::unordered_set<std::string> keys;
};
SavedVehicleIndex read_saved_vehicle_index(std::span<const std::filesystem::path> directories);
// Copies the game's managed array before making any other native call.
std::vector<vise::NativeHandle> nearby_vehicle_handles(const vise_host_api_v1*,vise::NativeHandle,bool* query_ready=nullptr) noexcept;
bool sane_discovery_handle(vise::NativeHandle) noexcept;
}
