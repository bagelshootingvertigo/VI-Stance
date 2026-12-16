#pragma once
#include "vi_stance/profile.hpp"
#include <array>
#include <optional>
namespace vi_stance {
using Stance = std::array<double,6>; // front height/camber/track; rear, mm/tenths/mm
enum class AirOrder : int { AllFour, FrontFirst, RearFirst };
struct AirPreset {bool saved{};Stance values{};};
struct AirConfig {
    std::array<AirPreset,3> presets{};
    bool automatic{},reference_set{};
    std::array<int,2> native_reference_mm{};
    int moving=1,stopped=0,parked=-1,duration_ms=2000; // parked -1: disabled
    AirOrder order=AirOrder::AllFour;
};
struct AirBinding {int key{},modifiers{};bool operator==(const AirBinding&) const=default;};
using AirBindings=std::array<AirBinding,3>; // modifiers: Ctrl1 Shift2 Alt4
Stance stance_of(const Profile&) noexcept;
Profile with_stance(Profile,const Stance&) noexcept;
void validate_airfit(const AirConfig&);
void validate_air_bindings(const AirBindings&);
class AirTransition {
public:
    void reset(const Stance&) noexcept;
    void start(const Stance& current,const Stance& target,int duration_ms,AirOrder) noexcept;
    bool advance(double dt) noexcept;
    bool active() const noexcept {return active_;}
    const Stance& current() const noexcept {return current_;}
    double progress() const noexcept;
private:
    Stance from_{},target_{},current_{};
    double time_{},duration_=2;
    AirOrder order_{};
    bool active_{},front_{},rear_{};
};
enum class AirMotion { Unknown, Stopped, Moving, Parked };
class AirAutomatic {
public:
    std::optional<AirMotion> update(double speed_mps,double dt,bool engine_running=true) noexcept;
    void reset() noexcept {*this=AirAutomatic{};}
    void manual_override() noexcept {manual_=true;manual_during_delay_=engine_delay_.has_value();}
    bool manual() const noexcept{return manual_;}
    AirMotion state() const noexcept{return state_;}
private:
    AirMotion state_=AirMotion::Unknown;double stopped_time_{};bool manual_{};
    std::optional<bool> engine_running_;
    std::optional<double> engine_delay_;
    bool manual_during_delay_{};
};
class AirfitStore {
public:
    explicit AirfitStore(std::filesystem::path home):home_(std::move(home)){}
    const std::filesystem::path& directory() const noexcept {return home_;}
    AirConfig load(const VehicleIdentity&) const;
    void save_preset(const VehicleIdentity&,int,const Stance&) const;
    void save_settings(const VehicleIdentity&,const AirConfig&) const;
    AirBindings load_bindings() const;
    void save_bindings(const AirBindings&) const;
    void erase(const VehicleIdentity&) const;
private:std::filesystem::path home_;
};
struct AirVehicle {
    AirConfig config{};AirTransition transition{};AirAutomatic automatic{};
    bool loaded{};int selected=-1;double speed{};
    double physics_settle_remaining{}; // runtime only; never saved in a preset
};
}
