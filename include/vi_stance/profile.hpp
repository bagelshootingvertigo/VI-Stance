#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

namespace vi_stance {

struct VehicleIdentity {
    std::uint64_t model{};
    std::string plate;
    bool operator==(const VehicleIdentity&) const = default;
};

// Relative millimetres, camber tenths of a degree and wheel size percentages,
// not engine offsets. Wheel-size 100 means the captured original dimensions.
// Track width is the total axle
// width change: a geometry backend would move each side by half this value.
// Persistence alone does not establish that in-game geometry is supported.
struct Profile {
    int front_height_mm{};
    int rear_height_mm{};
    int front_track_width_mm{};
    int rear_track_width_mm{};
    int front_camber_tenths{};
    int rear_camber_tenths{};
    int front_wheel_diameter_percent{100};
    int rear_wheel_diameter_percent{100};
    int front_wheel_width_percent{100};
    int rear_wheel_width_percent{100};
    constexpr Profile() = default;
    constexpr Profile(int front_height, int rear_height, int front_track, int rear_track,
                      int front_camber = 0, int rear_camber = 0,
                      int front_diameter = 100, int rear_diameter = 100,
                      int front_wheel_width = 100, int rear_wheel_width = 100)
        : front_height_mm(front_height), rear_height_mm(rear_height),
          front_track_width_mm(front_track), rear_track_width_mm(rear_track),
          front_camber_tenths(front_camber), rear_camber_tenths(rear_camber),
          front_wheel_diameter_percent(front_diameter), rear_wheel_diameter_percent(rear_diameter),
          front_wheel_width_percent(front_wheel_width), rear_wheel_width_percent(rear_wheel_width) {}
    static constexpr Profile symmetric(int height, int track) noexcept {
        return {height,height,track,track};
    }
    // The verified hierarchy order is LF, RF, LR, RR (30,31,32,33).
    constexpr int height_for_wheel(unsigned index) const noexcept {
        return index<2 ? front_height_mm : rear_height_mm;
    }
    constexpr int track_for_wheel(unsigned index) const noexcept {
        return index<2 ? front_track_width_mm : rear_track_width_mm;
    }
    constexpr int camber_for_wheel(unsigned index) const noexcept {
        return index<2 ? front_camber_tenths : rear_camber_tenths;
    }
    constexpr int diameter_for_wheel(unsigned index) const noexcept {
        return index<2 ? front_wheel_diameter_percent : rear_wheel_diameter_percent;
    }
    constexpr int width_for_wheel(unsigned index) const noexcept {
        return index<2 ? front_wheel_width_percent : rear_wheel_width_percent;
    }
    bool operator==(const Profile&) const = default;
};

inline constexpr int kMinAdjustmentMm = -200;
inline constexpr int kMaxAdjustmentMm = 200;
// Tenths of a degree; negative means the top of each tire leans inward.
inline constexpr int kMinCamberTenths = -150;
inline constexpr int kMaxCamberTenths = 150;
inline constexpr int kMinWheelScalePercent = 75;
inline constexpr int kMaxWheelDiameterPercent = 120;
inline constexpr int kMaxWheelWidthPercent = 150;

// Only ASCII letters, digits and spaces; at most 8 characters before trimming.
// Empty plates and model 0 are rejected: there is no model-only fallback.
VehicleIdentity normalize_identity(const VehicleIdentity& identity);
std::string profile_key(const VehicleIdentity& identity);
void validate_profile(const Profile& profile);
// Used by profile and Airfit settings writers; same-directory atomic replace.
void atomic_write_configuration(const std::filesystem::path&,const std::string&);

class ProfileStore {
public:
    explicit ProfileStore(std::filesystem::path directory);

    const std::filesystem::path& directory() const noexcept { return directory_; }
    std::filesystem::path path_for(const VehicleIdentity& identity) const;
    // Missing files return nullopt. Invalid identities, malformed files and I/O
    // failures throw; malformed data is never turned into a default adjustment.
    std::optional<Profile> load(const VehicleIdentity& identity) const;
    // Complete temporary file + same-directory atomic replacement. No per-frame
    // writing is performed by this storage class.
    void save(const VehicleIdentity& identity, const Profile& profile) const;
    bool erase(const VehicleIdentity& identity) const;

private:
    std::filesystem::path directory_;
};

} // namespace vi_stance
