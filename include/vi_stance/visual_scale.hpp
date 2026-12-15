#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <string>
namespace vi_stance {
struct WheelCollisionNatives {
    std::uintptr_t image{};
    std::uintptr_t (*rig)(std::uintptr_t owner){};
    void (*make_unique)(std::uintptr_t controller,std::uint32_t part){};
    void (*radius)(std::uintptr_t bound,float inner_radius){};
    void (*refit)(std::uintptr_t rig,std::uint32_t flags){};
};
bool resize_wheel_collisions(const WheelCollisionNatives&,std::uintptr_t owner,
    const std::array<std::uintptr_t,4>& wheels,const std::array<std::array<float,4>,4>& dimensions,
    bool validate_only,bool& changed,std::string& error,bool force_refit=false,unsigned count=4) noexcept;
struct WheelDimensionState {
    // Outer radius, rim radius, full tire width, full rim width; not bone scales.
    std::array<float,4> original{},applied{},source{},applied_source{};
    bool contact_pending{};
    bool collision_refit_pending{};
};
struct WheelDimensionNatives {
    std::uintptr_t image{};
    void (*radii)(std::uintptr_t,float,float){};
    void (*width)(std::uintptr_t,float,bool){};
    void (*tires)(std::uintptr_t,std::uintptr_t,bool){};
    void (*rims)(std::uintptr_t,std::uintptr_t,bool){};
    void (*contacts)(std::uintptr_t,std::uintptr_t){};
    WheelCollisionNatives collision{};
};
bool valid_wheel_dimensions(const std::array<float,4>&) noexcept;
bool capture_wheel_dimensions(std::uintptr_t,WheelDimensionState&) noexcept;
bool wheel_dimension_target(const WheelDimensionState&,int diameter,int width,
                            std::array<float,4>& dimensions,std::array<float,4>& source) noexcept;
bool initialize_wheel_dimensions(std::uintptr_t,std::string& error) noexcept;
WheelDimensionNatives wheel_dimension_natives(std::uintptr_t) noexcept;
bool apply_wheel_dimensions(const WheelDimensionNatives&,std::uintptr_t owner,std::uintptr_t component,
    const std::array<std::uintptr_t,4>& wheels,std::span<WheelDimensionState,4>,
    const std::array<int,4>& diameter,const std::array<int,4>& width,std::string& error,bool defer_contacts=false,unsigned count=4) noexcept;
bool refresh_wheel_contacts(const WheelDimensionNatives&,std::uintptr_t owner,std::uintptr_t component,
    const std::array<std::uintptr_t,4>& wheels,std::span<WheelDimensionState,4>,std::string& error,unsigned count=4) noexcept;
bool reconcile_wheel_dimensions(const WheelDimensionState&,WheelDimensionState&) noexcept;
struct VisualScaleStats {
    std::uint32_t calls{},commands{},scaled{},invalid{},matched{};
    std::uint32_t contact_refreshes{};
    std::uint32_t collision_updates{};
    std::array<std::uint32_t,8> recent_commands{};
};
VisualScaleStats wheel_visual_stats() noexcept;
void clear_wheel_visual_scales() noexcept;
}
