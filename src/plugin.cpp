#include "vi_stance/profile.hpp"
#include "vi_stance/vehicle.hpp"
#include "vi_stance/ui_transport.hpp"
#include "vi_stance/selection.hpp"
#include "vi_stance/input_guard.hpp"
#include "vi_stance/visual_scale.hpp"
#include "vi_stance/discovery.hpp"
#include <vise_game.hpp>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <iomanip>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace vi_stance;
enum class Command : std::size_t { FrontHeightUp, FrontHeightDown, RearHeightUp, RearHeightDown,
    FrontWidthUp, FrontWidthDown, RearWidthUp, RearWidthDown,
    FrontCamberUp, FrontCamberDown, RearCamberUp, RearCamberDown,
    FrontHeightReset, FrontCamberReset, FrontWidthReset, RearHeightReset, RearCamberReset, RearWidthReset,
    FrontDiameterUp,FrontDiameterDown,FrontDiameterReset,RearDiameterUp,RearDiameterDown,RearDiameterReset,
    FrontWheelWidthUp,FrontWheelWidthDown,FrontWheelWidthReset,RearWheelWidthUp,RearWheelWidthDown,RearWheelWidthReset,
    Save, Load, Reset, Erase, Capture, Status, Count };
struct RetainedVehicle {
    GeometryBinding geometry;
    Profile pending,applied;
    bool geometry_applied{};
    bool warned{};
    VehicleObservation observation;
    bool profile_loaded=true;
    AirVehicle air{};
    std::uintptr_t initialization_wake_component{};
    // Only armed for a newly discovered, never-selected saved car.
    double delivery_window{};
    std::optional<double> stationary_time;
    bool delivery_woken{},delivery_nudged{};
    std::optional<SuspensionSample> delivery_sample;
    std::uintptr_t sampled_component{};
};
struct State {
    const vise_host_api_v1* host{};
    vise_handle_t tick{};
    std::filesystem::path home;
    std::unique_ptr<ProfileStore> store;
    std::unique_ptr<AirfitStore> air_store;
    AirVehicle air{};AirBindings air_bindings{};std::array<bool,256> air_keys{};int air_capture=-1;
    UiTransport ui;
    GameInputGuard input;
    std::string feedback="Ready. F6 opens VI-Stance.";
    double ui_poll{};
    bool ui_error{};
    std::mutex mutex;
    SelectionEpoch selection;
    std::deque<SelectedCommand<Command>> queue;
    std::deque<SelectedCommand<std::string>> air_queue;
    std::optional<VehicleIdentity> identity;
    VehicleObservation observation;
    GeometryBinding geometry;
    std::vector<RetainedVehicle> retained;
    bool geometry_applied{};
    Profile pending{};
    Profile applied{};
    bool profile_loaded{};
    vise::NativeHandle player{};
    double elapsed{};
    std::uint64_t capture_id{};
    SavedVehicleIndex saved_index;double discovery_elapsed{};
    bool discovery_dirty=true,discovery_error{};
} g;
void ensure_airfit(AirVehicle&,const Profile&,const VehicleIdentity&);
bool air_command(const std::string&);
void poll_air_keys();
void tick_airfit(double);
void cancel_air_to_current();
Profile current_air_profile();
bool apply_air_frame(const AirVehicle&,GeometryBinding&,Profile,const Stance&,bool,std::string&);
constexpr wchar_t module_anchor = L'V';
constexpr std::array<Command,static_cast<std::size_t>(Command::Count)> commands = {
    Command::FrontHeightUp,Command::FrontHeightDown,Command::RearHeightUp,Command::RearHeightDown,
    Command::FrontWidthUp,Command::FrontWidthDown,Command::RearWidthUp,Command::RearWidthDown,
    Command::FrontCamberUp,Command::FrontCamberDown,Command::RearCamberUp,Command::RearCamberDown,
    Command::FrontHeightReset,Command::FrontCamberReset,Command::FrontWidthReset,
    Command::RearHeightReset,Command::RearCamberReset,Command::RearWidthReset,
    Command::FrontDiameterUp,Command::FrontDiameterDown,Command::FrontDiameterReset,
    Command::RearDiameterUp,Command::RearDiameterDown,Command::RearDiameterReset,
    Command::FrontWheelWidthUp,Command::FrontWheelWidthDown,Command::FrontWheelWidthReset,
    Command::RearWheelWidthUp,Command::RearWheelWidthDown,Command::RearWheelWidthReset,
    Command::Save,Command::Load,Command::Reset,Command::Erase,Command::Capture,Command::Status
};
struct Setting {
    const char* label;
    Command reset,down,up;
    int Profile::* field;
    bool camber;
    int neutral{};
};
constexpr std::array<Setting,10> settings={{
    {"Front ride height",Command::FrontHeightReset,Command::FrontHeightDown,Command::FrontHeightUp,&Profile::front_height_mm,false},
    {"Front camber",Command::FrontCamberReset,Command::FrontCamberDown,Command::FrontCamberUp,&Profile::front_camber_tenths,true},
    {"Front track",Command::FrontWidthReset,Command::FrontWidthDown,Command::FrontWidthUp,&Profile::front_track_width_mm,false},
    {"Front diameter",Command::FrontDiameterReset,Command::FrontDiameterDown,Command::FrontDiameterUp,&Profile::front_wheel_diameter_percent,false,100},
    {"Front wheel width",Command::FrontWheelWidthReset,Command::FrontWheelWidthDown,Command::FrontWheelWidthUp,&Profile::front_wheel_width_percent,false,100},
    {"Rear ride height",Command::RearHeightReset,Command::RearHeightDown,Command::RearHeightUp,&Profile::rear_height_mm,false},
    {"Rear camber",Command::RearCamberReset,Command::RearCamberDown,Command::RearCamberUp,&Profile::rear_camber_tenths,true},
    {"Rear track",Command::RearWidthReset,Command::RearWidthDown,Command::RearWidthUp,&Profile::rear_track_width_mm,false},
    {"Rear diameter",Command::RearDiameterReset,Command::RearDiameterDown,Command::RearDiameterUp,&Profile::rear_wheel_diameter_percent,false,100},
    {"Rear wheel width",Command::RearWheelWidthReset,Command::RearWheelWidthDown,Command::RearWheelWidthUp,&Profile::rear_wheel_width_percent,false,100}
}};
void log(vise_log_level_t level, const std::string& message) noexcept {
    if (g.host && g.host->log) g.host->log(g.host->ctx,level,{message.data(),message.size()});
}
std::filesystem::path module_home() {
    HMODULE mod{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           &module_anchor,&mod)) throw std::runtime_error("Cannot locate plugin module");
    std::array<wchar_t,32768> path{};
    const auto length=GetModuleFileNameW(mod,path.data(),static_cast<DWORD>(path.size()));
    if (!length || length==path.size()) throw std::runtime_error("Cannot locate plugin path");
    return std::filesystem::path(std::wstring(path.data(),length)).parent_path()/"vi-stance";
}
constexpr std::array<const char*,static_cast<std::size_t>(Command::Count)> command_names={
    "front_height_up","front_height_down","rear_height_up","rear_height_down",
    "front_width_up","front_width_down","rear_width_up","rear_width_down",
    "front_camber_up","front_camber_down","rear_camber_up","rear_camber_down",
    "front_height_reset","front_camber_reset","front_width_reset",
    "rear_height_reset","rear_camber_reset","rear_width_reset",
    "front_diameter_up","front_diameter_down","front_diameter_reset",
    "rear_diameter_up","rear_diameter_down","rear_diameter_reset",
    "front_wheel_width_up","front_wheel_width_down","front_wheel_width_reset",
    "rear_wheel_width_up","rear_wheel_width_down","rear_wheel_width_reset",
    "save","load","reset","erase","capture","status"
};
void publish_ui(bool online=true) noexcept {
    try {
        UiState state;state.online=online;state.selected=g.identity.has_value();
        state.pointer=g.input.pointer();
        state.loaded=g.profile_loaded;state.applied=g.geometry_applied;
        state.input_locked=g.input.installed() && g.input.active(GetTickCount64());
        state.generation=g.selection.stamp(Command::Status).generation;
        state.values=g.air.transition.active()?with_stance(g.pending,g.air.transition.current()):g.pending;state.feedback=g.feedback;
        state.air=g.air.config;state.bindings=g.air_bindings;state.air_transition=g.air.transition.active();
        state.air_manual=g.air.automatic.manual();state.air_selected=g.air.selected+1;state.air_capture=g.air_capture+1;
        state.air_progress=static_cast<int>(g.air.transition.progress()*1000);state.air_speed=static_cast<int>(g.air.speed*360);
        state.air_motion=static_cast<int>(g.air.automatic.state());

        const auto visual=wheel_visual_stats();state.visual_stats={visual.calls,visual.commands,visual.scaled,visual.invalid};
        if(g.identity){state.plate=g.identity->plate;state.model=g.identity->model;}
        g.ui.publish(state);
    }catch(...) {} // Never unwind from invalidation/shutdown through the host.
}
void poll_ui() {
    try {
        const auto requests=g.ui.poll();g.ui_error=false;
        for(const auto& request:requests) {
            // Visibility is session-bound, not vehicle-bound: the panel must
            // block gameplay on foot too, including while no car is readable.
            if(request.command=="ui_open" || request.command=="ui_close") {
                if(request.command=="ui_open")g.input.renew(GetTickCount64());else {g.input.release();g.air_capture=-1;}
                g.ui.acknowledge(request.id);continue;
            }
            if(request.command.starts_with("air_")) {
                if(request.command.starts_with("air_bind_") || request.command.starts_with("air_unbind_")) {
                    try{if(!air_command(request.command))g.feedback="Unknown Airfit action.";}catch(const std::exception& e){g.feedback=e.what();}
                }else if(g.air_queue.size()<32)g.air_queue.push_back({request.command,request.generation});
                else g.feedback="Too many Airfit actions pending.";
                g.ui.acknowledge(request.id);continue;
            }
            const auto it=std::find(command_names.begin(),command_names.end(),request.command);
            if(it!=command_names.end()) {
                const auto index=static_cast<std::size_t>(it-command_names.begin());
                std::lock_guard lock(g.mutex);
                if(g.queue.size()<64) g.queue.push_back({commands[index],request.generation});
                else g.feedback="Too many pending changes; try again.";
            }else g.feedback="Unknown UI command ignored.";
            g.ui.acknowledge(request.id);
        }
        if(!requests.empty())publish_ui();
    }catch(const std::exception& e){
        if(!g.ui_error)log(VISE_LOG_WARN,std::string("VI-Stance UI request refused: ")+e.what());
        g.ui_error=true;g.feedback="Could not read UI requests; retrying.";
    }
}
void status() {
    if (!g.identity) { log(VISE_LOG_WARN,"VI-Stance: no four-wheel car or motorbike with readable model + plate"); return; }
    std::ostringstream s;
    s<<"VI-Stance model="<<std::hex<<g.identity->model<<" plate="<<g.identity->plate<<std::dec
     <<" front_height_mm="<<g.pending.front_height_mm<<" rear_height_mm="<<g.pending.rear_height_mm
     <<" front_track_width_mm="<<g.pending.front_track_width_mm<<" rear_track_width_mm="<<g.pending.rear_track_width_mm
     <<" front_camber_tenths="<<g.pending.front_camber_tenths<<" rear_camber_tenths="<<g.pending.rear_camber_tenths
     <<" front_diameter_percent="<<g.pending.front_wheel_diameter_percent<<" rear_diameter_percent="<<g.pending.rear_wheel_diameter_percent
     <<" front_wheel_width_percent="<<g.pending.front_wheel_width_percent<<" rear_wheel_width_percent="<<g.pending.rear_wheel_width_percent
     <<" geometry_applied="<<g.geometry_applied;
    const auto visual=wheel_visual_stats();
    s<<" dimension_checks="<<visual.calls<<" mesh_controllers="<<visual.matched
     <<" dimension_writes="<<visual.commands<<" native_mesh_refreshes="<<visual.scaled<<" dimension_invalid="<<visual.invalid
     <<" contact_refreshes="<<visual.contact_refreshes
     <<" collision_updates="<<visual.collision_updates
     <<" wheel_hierarchies=";
    for(const auto& wheel:g.geometry.vehicle.wheels)s<<wheel.hierarchy<<',';
    log(VISE_LOG_INFO,s.str());
    publish_ui();
}

void apply_pending() {
    if(!g.profile_loaded) throw std::runtime_error("Profile read pending; retrying automatically");
    std::string error;
    bool recovered=false;
    if(!g.geometry.bound && !bind_geometry(g.observation,g.geometry,error)) {
        g.geometry_applied=false;
        throw std::runtime_error("Vehicle geometry not ready: "+error);
    }
    g.geometry_applied=apply_air_frame(g.air,g.geometry,g.pending,g.air.transition.active()?g.air.transition.current():stance_of(g.pending),true,error);
    if(!g.geometry_applied && recover_geometry(g.geometry,g.observation,error)) {
        recovered=true;
        g.geometry_applied=apply_air_frame(g.air,g.geometry,g.pending,g.air.transition.active()?g.air.transition.current():stance_of(g.pending),true,error);
    }
    if(!g.geometry_applied) throw std::runtime_error("Geometry adjustment refused: "+error);
    if(g.applied!=g.pending || recovered) {
        const vise::game::NativeInvoker inv(g.host);
        (void)inv.invoke_void(vise::natives::PHYSICS::ACTIVATE_PHYSICS,g.observation.handle);
    }
    if(recovered) log(VISE_LOG_INFO,"VI-Stance geometry recovered for plate "+g.identity->plate);
    g.applied=g.pending;
}
void invalidate_selection() noexcept {
    // Selection lifetime is independent of geometry lifetime. In particular,
    // leaving a car cancels queued UI actions, not that car's adjustments.
    if(g.identity) {
        try {g.retained.push_back({std::move(g.geometry),g.pending,g.applied,g.geometry_applied,false,
                                  g.observation,g.profile_loaded,std::move(g.air)});}
        catch(...) {
            // Allocation failure must not restore vanilla values or unwind
            // through the engine callback.
            log(VISE_LOG_ERROR,"VI-Stance could not retain tracking; existing geometry left untouched");
        }
    }
    g.geometry={};g.air={};g.geometry_applied=false;g.applied={};
    if (g.identity) g.selection.advance();
    g.identity.reset(); g.observation={}; g.pending={};
    g.profile_loaded=false;
    publish_ui();
}
bool same_instance(const VehicleObservation& a,const VehicleObservation& b) noexcept {
    return a.handle.lo==b.handle.lo && a.handle.hi==b.handle.hi && a.address==b.address &&
        a.model==b.model && a.plate==b.plate;
}
void settle_delivery(RetainedVehicle& car,double elapsed) {
    if(car.delivery_window<=0)return;
    car.delivery_window=std::max(0.0,car.delivery_window-elapsed);
    const auto& now=car.observation;
    const auto handle=now.handle;
    const vise::game::NativeInvoker inv(g.host);
    namespace entity=vise::natives::ENTITY;
    // Delivery scripts may park the body after the wheel values have already
    // been written. Wait for a nearby, unattended, grounded car at rest.
    const auto ready=[&]{
        if(!car.geometry_applied || car.air.transition.active() || now.wheel_count!=4 ||
           (!car.pending.front_height_mm && !car.pending.rear_height_mm))return false;
        const auto speed=inv.try_call<float>(entity::GET_ENTITY_SPEED,handle);
        if(!speed || !std::isfinite(*speed) || *speed<0 || *speed>0.14f)return false;
        const auto ped=inv.try_call<vise::NativeHandle>(vise::natives::PLAYER::PLAYER_PED_ID);
        if(!ped || !sane_discovery_handle(*ped))return false;
        const auto player=inv.try_call<vise::Vec3>(entity::GET_ENTITY_COORDS,*ped,true);
        const auto pos=inv.try_call<vise::Vec3>(entity::GET_ENTITY_COORDS,handle,true);
        if(!player || !pos || !vise::game::is_finite(*player) || !vise::game::is_finite(*pos) ||
           std::hypot(pos->x-player->x,pos->y-player->y,pos->z-player->z)>30.0f)return false;
        return inv.try_call<bool>(vise::natives::VEHICLE::IS_VEHICLE_SEAT_FREE,handle,std::int32_t{-1})==true &&
            inv.try_call<bool>(entity::IS_ENTITY_ATTACHED,handle)==false &&
            inv.try_call<bool>(entity::IS_ENTITY_IN_AIR,handle)==false &&
            inv.try_call<bool>(entity::IS_ENTITY_WAITING_FOR_WORLD_COLLISION,handle)==false &&
            inv.try_call<bool>(entity::HAS_COLLISION_LOADED_AROUND_ENTITY,handle)==true;
    };
    if(!ready()){
        car.stationary_time.reset();
        if(car.delivery_woken)car.delivery_window=0;
        return;
    }
    if(car.delivery_woken){
        // A successful native call is not proof of suspension movement.
        // Compare the same four histories across a full second after waking.
        SuspensionSample travel{};
        if(!read_suspension_sample(car.geometry,travel)){car.delivery_window=0;return;}
        if(!car.delivery_sample){
            car.delivery_sample=travel;car.sampled_component=now.component;car.stationary_time=0;
            return;
        }
        if(now.component!=car.sampled_component){car.delivery_window=0;return;}
        const auto key=profile_key({now.model,now.plate});
        if(travel!=*car.delivery_sample){
            log(VISE_LOG_INFO,"VI-Stance delivery suspension changed: "+key+(car.delivery_nudged?" after vertical wake":" after normal wake"));
            car.delivery_window=0;return;
        }
        *car.stationary_time+=elapsed;
        if(*car.stationary_time<1.0)return;
        car.delivery_window=0;
        if(car.delivery_nudged){
            log(VISE_LOG_WARN,"VI-Stance delivery suspension unchanged after vertical wake: "+key);
            return;
        }
        // Both stuck deliveries showed a repeated A/B/A/B signature with
        // >7 mm separation. Settled cars instead have nearly equal samples.
        const bool stale=std::all_of(travel.begin(),travel.end(),[](const auto& w){
            return std::abs(w[0]-w[1])>0.001f && w[0]==w[2] && w[1]==w[3];
        });
        if(!stale)return;
        const auto velocity=inv.try_call<vise::Vec3>(entity::GET_ENTITY_VELOCITY,handle,std::int32_t{-1});
        if(!velocity || !vise::game::is_finite(*velocity) ||
           std::hypot(velocity->x,velocity->y,velocity->z)>0.02f ||
           inv.try_call<bool>(entity::DOES_ENTITY_HAVE_PHYSICS,handle)!=true){
            log(VISE_LOG_INFO,"VI-Stance vertical wake skipped: velocity/physics not ready "+key);
            return;
        }
        // One small world-Z wake only. Keep both horizontal components and
        // never change gravity, freeze flags, coordinates or wheel travel.
        if(!inv.invoke_void(vise::natives::PHYSICS::ACTIVATE_PHYSICS,handle) ||
           !inv.invoke_void(entity::SET_ENTITY_VELOCITY,handle,vise::Vec3{velocity->x,velocity->y,-0.05f})){
            log(VISE_LOG_WARN,"VI-Stance vertical wake unavailable: "+key);return;
        }
        car.delivery_nudged=true;car.delivery_window=2.0;car.stationary_time=0;
        car.air.physics_settle_remaining=1.0;
        log(VISE_LOG_INFO,"VI-Stance delivery vertical wake requested: "+key);
        return;
    }
    if(!car.stationary_time){car.stationary_time=0;return;}
    *car.stationary_time+=elapsed;
    if(*car.stationary_time<1.0)return;
    const auto stationary=inv.try_call<bool>(entity::IS_ENTITY_STATIC,handle);
    const auto physics=inv.try_call<bool>(entity::DOES_ENTITY_HAVE_PHYSICS,handle);
    if(!stationary || !physics || (!*stationary && !*physics))return;
    // A static body needs to become dynamic before an ordinary wake can work.
    if(*stationary && !inv.invoke_void(entity::SET_ENTITY_DYNAMIC,handle,true))return;
    car.delivery_woken=true;
    car.geometry.refresh_height=true;
    car.air.physics_settle_remaining=std::max(1.0,car.air.physics_settle_remaining);
    log(VISE_LOG_INFO,"VI-Stance delivery settle: "+profile_key({now.model,now.plate})+
        " static="+std::to_string(*stationary)+" physics="+std::to_string(*physics));
}
void maintain_retained(double elapsed) {
    for(auto it=g.retained.begin();it!=g.retained.end();) {
        VehicleObservation now;
        if(!observe_vehicle(it->observation.handle,now)) {
            // An unreadable plate/rig is not proof of despawn. Preserve the
            // baseline across transient observation/native failures.
            const auto exists=vise::game::NativeInvoker(g.host).try_call<bool>(
                vise::natives::ENTITY::DOES_ENTITY_EXIST,it->observation.handle);
            if(exists && !*exists) it=g.retained.erase(it);
            else ++it;
            continue;
        }
        if(!same_instance(now,it->observation)) {
            // Despawn/recycled handle: discard without touching old pointers.
            it=g.retained.erase(it);continue;
        }
        std::string error;
        it->observation=now;
        if(!it->profile_loaded) {
            try {
                if(const auto saved=g.store->load({now.model,now.plate})) it->pending=*saved;
                it->profile_loaded=true;
            }catch(const std::exception& e){error=e.what();}
        }
        if(!it->profile_loaded) {++it;continue;}
        try{ensure_airfit(it->air,it->pending,{now.model,now.plate});}catch(const std::exception& e){if(!it->warned)log(VISE_LOG_WARN,e.what());}
        // A newly streamed parked car may not initialize its wheel runtimes
        // until physics is activated. Request it once per observed component;
        // all actual tuning still waits for the full owned binding validation.
        if(!it->geometry.bound && now.component && it->initialization_wake_component!=now.component){
            if(vise::game::NativeInvoker(g.host).invoke_void(vise::natives::PHYSICS::ACTIVATE_PHYSICS,now.handle))it->initialization_wake_component=now.component;
        }
        if(!it->geometry.bound && !bind_geometry(now,it->geometry,error)) {
            if(!it->warned) log(VISE_LOG_WARN,"VI-Stance parked plate "+now.plate+" awaiting geometry: "+error);
            it->warned=true;++it;continue;
        }
        const bool needs_wake=!it->geometry_applied || it->applied!=it->pending;
        it->geometry_applied=apply_air_frame(it->air,it->geometry,it->pending,it->air.transition.active()?it->air.transition.current():stance_of(it->pending),true,error);
        bool recovered=false;
        if(!it->geometry_applied && recover_geometry(it->geometry,now,error)) {
            recovered=true;
            it->geometry_applied=apply_air_frame(it->air,it->geometry,it->pending,it->air.transition.active()?it->air.transition.current():stance_of(it->pending),true,error);
        }
        if(it->geometry_applied && (needs_wake || recovered)){
            it->air.physics_settle_remaining=0.5;
            if(!vise::game::NativeInvoker(g.host).invoke_void(vise::natives::PHYSICS::ACTIVATE_PHYSICS,now.handle)){
                it->geometry_applied=false;error="Could not wake newly applied vehicle physics";
            }
        }
        if(it->geometry_applied){
            it->applied=it->pending;
            if(needs_wake)log(VISE_LOG_INFO,"VI-Stance saved settings applied to tracked plate "+now.plate);
        }
        settle_delivery(*it,elapsed);
        if(recovered && it->geometry_applied)log(VISE_LOG_INFO,"VI-Stance parked geometry recovered for plate "+now.plate);
        if(!it->geometry_applied && !it->warned) log(VISE_LOG_WARN,"VI-Stance parked plate "+now.plate+" temporarily unavailable: "+error);
        it->warned=!it->geometry_applied;
        ++it;
    }
}
bool refresh_vehicle() {
    const vise::game::NativeInvoker inv(g.host);
    if (!inv.ready()) { invalidate_selection(); return false; }
    // Resolve the ACTIVE protagonist, rather than assuming player slot 0's
    // previous ped is authoritative throughout a character transition.
    auto ped=inv.call<vise::NativeHandle>(vise::natives::PLAYER::PLAYER_PED_ID);
    if(!ped.valid()) ped=vise::game::Player::local(inv).ped_handle();
    if(!vise::game::handles_equal(ped,g.player)) {invalidate_selection();g.player=ped;g.selection.advance();}
    auto vehicle=ped.valid()?inv.call<vise::NativeHandle>(vise::natives::PED::GET_VEHICLE_PED_IS_USING,ped,false):vise::NativeHandle{};
    if(!vehicle.valid() && ped.valid() && g.identity) {
        // On foot: the car just left stays selected while it is the player's last vehicle and near.
        const auto last=inv.try_call<vise::NativeHandle>(vise::natives::PLAYER::GET_PLAYERS_LAST_VEHICLE);
        if(last && last->valid() && vise::game::handles_equal(*last,g.observation.handle)) {
            const auto at=inv.try_call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_COORDS,ped,true);
            const auto car=inv.try_call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_COORDS,*last,true);
            const float distance=at && car ? std::hypot(at->x-car->x,at->y-car->y,at->z-car->z) : -1.0f;
            if(keeps_selection_on_foot(true,true,distance)) vehicle=*last;
        }
    }
    VehicleObservation now;
    if (!vehicle.valid() || !observe_vehicle(vehicle,now) || !supported_wheel_count(now.wheel_count)) {
        invalidate_selection(); return false;
    }
    const auto identity=normalize_identity({now.model,now.plate});
    const bool changed=!g.identity || identity.model!=g.identity->model || identity.plate!=g.identity->plate ||
        !same_instance(now,g.observation);
    if (changed) {
        invalidate_selection();
        g.observation=now;
        g.identity=identity;
        g.selection.advance();
        const auto retained=std::find_if(g.retained.begin(),g.retained.end(),[&](const auto& entry) {
            return same_instance(entry.observation,g.observation);
        });
        if(retained!=g.retained.end()) {
            g.geometry=std::move(retained->geometry);
            g.pending=retained->pending;g.applied=retained->applied;
            g.geometry_applied=retained->geometry_applied;
            g.profile_loaded=retained->profile_loaded;g.air=std::move(retained->air);
            g.retained.erase(retained);
        } else {
            try {
                if(const auto saved=g.store->load(identity))g.pending=*saved;
                else if(now.wheel_count==4 && g.saved_index.models.contains(identity.model) &&
                        !g.saved_index.keys.contains(profile_key(identity)))
                    log(VISE_LOG_INFO,"VI-Stance: saved model, no matching plate for "+profile_key(identity)+"; other plates ignored");
                g.profile_loaded=true;
            }
            catch (const std::exception& e) { log(VISE_LOG_ERROR,std::string("VI-Stance profile not loaded: ")+e.what()); }
            std::string error;
            if(!bind_geometry(g.observation,g.geometry,error)) log(VISE_LOG_WARN,"VI-Stance geometry unavailable: "+error);
        }
        try{ensure_airfit(g.air,g.pending,identity);}catch(const std::exception& e){log(VISE_LOG_WARN,e.what());}
        try {apply_pending();}catch(const std::exception& e){log(VISE_LOG_WARN,e.what());}
        g.feedback=g.geometry_applied?"Settings applied.":"Waiting for vehicle geometry...";
        status();
    }
    g.observation=std::move(now);
    if(!g.profile_loaded) {
        try {if(const auto saved=g.store->load(identity)) g.pending=*saved;g.profile_loaded=true;}
        catch(const std::exception&) {} // Retry without discarding prepared edits.
    }
    if(!g.air.loaded && g.profile_loaded){try{ensure_airfit(g.air,g.pending,identity);}catch(const std::exception&) {}}
    return true;
}
void discover_last_vehicle() {
    const vise::game::NativeInvoker inv(g.host);
    const auto last=inv.try_call<vise::NativeHandle>(vise::natives::PLAYER::GET_PLAYERS_LAST_VEHICLE);
    VehicleObservation now;
    if(!last || !last->valid() || !observe_vehicle(*last,now) || !supported_wheel_count(now.wheel_count) ||
       (g.identity && same_instance(now,g.observation))) return;
    for(const auto& entry:g.retained) if(same_instance(now,entry.observation)) return;
    // No model-wide fallback and no unsolicited tuning of unsaved NPC cars.
    try {
        if(const auto saved=g.store->load({now.model,now.plate})) {
            RetainedVehicle entry{};entry.observation=now;entry.pending=*saved;
            if(now.wheel_count==4)entry.delivery_window=30.0;
            g.retained.push_back(std::move(entry));
        }
    }catch(const std::exception&) {} // Transitions/I/O failure: retry next poll.
}
void discover_nearby_saved_vehicles(){
    try {
        if(g.discovery_dirty || g.discovery_elapsed>=2.0){
            const auto air=g.air_store?g.air_store->directory():g.home/"airlift";
            const std::array<std::filesystem::path,5> roots={g.store->directory(),air/"vehicles",air/"presets/1",air/"presets/2",air/"presets/3"};
            auto index=read_saved_vehicle_index(roots);g.saved_index=std::move(index);g.discovery_dirty=false;g.discovery_elapsed=0;
        }
        if(g.saved_index.models.empty())return;
        const vise::game::NativeInvoker inv(g.host);
        auto ped=inv.try_call<vise::NativeHandle>(vise::natives::PLAYER::PLAYER_PED_ID);
        if(!ped || !sane_discovery_handle(*ped))return;
        const auto center=inv.try_call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_COORDS,*ped,true);
        if(!center || !vise::game::is_finite(*center))return;
        bool query_ready=false;const auto nearby=nearby_vehicle_handles(g.host,*ped,&query_ready);
        if(!query_ready)throw std::runtime_error("Nearby native/managed vehicle array not ready; retrying");
        bool had_error=false;
        for(const auto handle:nearby){
            try {
            if(g.identity && vise::game::handles_equal(handle,g.observation.handle))continue;
            if(std::any_of(g.retained.begin(),g.retained.end(),[&](const auto& entry){return vise::game::handles_equal(entry.observation.handle,handle);}))continue;
            const auto exists=inv.try_call<bool>(vise::natives::ENTITY::DOES_ENTITY_EXIST,handle);
            if(!exists || !*exists)continue;
            const auto model=inv.try_call<std::uint64_t>(vise::natives::ENTITY::GET_ENTITY_MODEL,handle);
            if(!model || !g.saved_index.models.contains(*model))continue;
            const auto at=inv.try_call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_COORDS,handle,true);
            if(!at || !vise::game::is_finite(*at) || std::hypot(at->x-center->x,at->y-center->y,at->z-center->z)>kSavedCarDiscoveryRangeMeters)continue;
            VehicleObservation now;
            // BIKE is model-wide; never auto-tune unrelated nearby NPC bikes.
            if(!observe_vehicle(handle,now) || now.wheel_count!=4 || now.model!=*model || !g.saved_index.keys.contains(profile_key({now.model,now.plate})))continue;
            const auto saved=g.store->load({now.model,now.plate});RetainedVehicle entry{};
            if(saved)entry.pending=*saved;
            else {
                if(!g.air_store)continue;
                entry.air.config=g.air_store->load({now.model,now.plate});
                if(!entry.air.config.automatic || std::none_of(entry.air.config.presets.begin(),entry.air.config.presets.end(),[](const auto& p){return p.saved;}))continue;
                entry.air.transition.reset(stance_of(entry.pending));entry.air.loaded=true;
            }
            entry.delivery_window=30.0;
            entry.observation=std::move(now);g.retained.push_back(std::move(entry));
            log(VISE_LOG_INFO,"VI-Stance discovered nearby saved car: "+profile_key({*model,g.retained.back().observation.plate}));
            }catch(const std::exception& e){
                had_error=true;if(!g.discovery_error)log(VISE_LOG_WARN,std::string("VI-Stance nearby profile deferred: ")+e.what());g.discovery_error=true;
            }
        }
        g.discovery_error=had_error;
    }catch(const std::exception& e){if(!g.discovery_error)log(VISE_LOG_WARN,std::string("VI-Stance nearby discovery deferred: ")+e.what());g.discovery_error=true;}
}
#include "airfit_runtime.inl"
void execute(Command cmd) {
    if (!g.identity) return;
    if(cmd==Command::Save || cmd==Command::Erase)g.discovery_dirty=true;
    if(cmd!=Command::Save && cmd!=Command::Capture && cmd!=Command::Status)cancel_air_to_current();
    switch(cmd) {
    case Command::FrontDiameterUp:g.pending.front_wheel_diameter_percent=std::min(kMaxWheelDiameterPercent,g.pending.front_wheel_diameter_percent+1);break;
    case Command::FrontDiameterDown:g.pending.front_wheel_diameter_percent=std::max(kMinWheelScalePercent,g.pending.front_wheel_diameter_percent-1);break;
    case Command::FrontDiameterReset:g.pending.front_wheel_diameter_percent=100;break;
    case Command::RearDiameterUp:g.pending.rear_wheel_diameter_percent=std::min(kMaxWheelDiameterPercent,g.pending.rear_wheel_diameter_percent+1);break;
    case Command::RearDiameterDown:g.pending.rear_wheel_diameter_percent=std::max(kMinWheelScalePercent,g.pending.rear_wheel_diameter_percent-1);break;
    case Command::RearDiameterReset:g.pending.rear_wheel_diameter_percent=100;break;
    case Command::FrontWheelWidthUp:g.pending.front_wheel_width_percent=std::min(kMaxWheelWidthPercent,g.pending.front_wheel_width_percent+1);break;
    case Command::FrontWheelWidthDown:g.pending.front_wheel_width_percent=std::max(kMinWheelScalePercent,g.pending.front_wheel_width_percent-1);break;
    case Command::FrontWheelWidthReset:g.pending.front_wheel_width_percent=100;break;
    case Command::RearWheelWidthUp:g.pending.rear_wheel_width_percent=std::min(kMaxWheelWidthPercent,g.pending.rear_wheel_width_percent+1);break;
    case Command::RearWheelWidthDown:g.pending.rear_wheel_width_percent=std::max(kMinWheelScalePercent,g.pending.rear_wheel_width_percent-1);break;
    case Command::RearWheelWidthReset:g.pending.rear_wheel_width_percent=100;break;
    case Command::FrontHeightReset: g.pending.front_height_mm=0; break;
    case Command::FrontCamberReset: g.pending.front_camber_tenths=0; break;
    case Command::FrontWidthReset: g.pending.front_track_width_mm=0; break;
    case Command::RearHeightReset: g.pending.rear_height_mm=0; break;
    case Command::RearCamberReset: g.pending.rear_camber_tenths=0; break;
    case Command::RearWidthReset: g.pending.rear_track_width_mm=0; break;
    case Command::FrontHeightUp: g.pending.front_height_mm=std::min(kMaxAdjustmentMm,g.pending.front_height_mm+5); break;
    case Command::FrontHeightDown: g.pending.front_height_mm=std::max(kMinAdjustmentMm,g.pending.front_height_mm-5); break;
    case Command::RearHeightUp: g.pending.rear_height_mm=std::min(kMaxAdjustmentMm,g.pending.rear_height_mm+5); break;
    case Command::RearHeightDown: g.pending.rear_height_mm=std::max(kMinAdjustmentMm,g.pending.rear_height_mm-5); break;
    case Command::FrontWidthUp: g.pending.front_track_width_mm=std::min(kMaxAdjustmentMm,g.pending.front_track_width_mm+5); break;
    case Command::FrontWidthDown: g.pending.front_track_width_mm=std::max(kMinAdjustmentMm,g.pending.front_track_width_mm-5); break;
    case Command::RearWidthUp: g.pending.rear_track_width_mm=std::min(kMaxAdjustmentMm,g.pending.rear_track_width_mm+5); break;
    case Command::RearWidthDown: g.pending.rear_track_width_mm=std::max(kMinAdjustmentMm,g.pending.rear_track_width_mm-5); break;
    case Command::FrontCamberUp: g.pending.front_camber_tenths=std::min(kMaxCamberTenths,g.pending.front_camber_tenths+1); break;
    case Command::FrontCamberDown: g.pending.front_camber_tenths=std::max(kMinCamberTenths,g.pending.front_camber_tenths-1); break;
    case Command::RearCamberUp: g.pending.rear_camber_tenths=std::min(kMaxCamberTenths,g.pending.rear_camber_tenths+1); break;
    case Command::RearCamberDown: g.pending.rear_camber_tenths=std::max(kMinCamberTenths,g.pending.rear_camber_tenths-1); break;
    case Command::Save:
        if(!g.geometry_applied) throw std::runtime_error("Geometry not applied; refusing to save a misleading profile");
        g.store->save(*g.identity,current_air_profile());g.feedback="Profile saved.";log(VISE_LOG_INFO,"VI-Stance applied profile saved");break;
    case Command::Load: {
        const auto loaded=g.store->load(*g.identity);
        if (!loaded) {
            g.feedback="No saved profile for this vehicle.";
            log(VISE_LOG_WARN,"VI-Stance: no saved profile; prepared values retained");
            return;
        }
        g.pending=*loaded;g.feedback="Profile reloaded.";
        break;
    }
    case Command::Reset: g.pending={};g.feedback="All ten settings reset.";break;
    case Command::Erase: g.store->erase(*g.identity);if(g.air_store)g.air_store->erase(*g.identity);g.air={};g.air.loaded=true;g.pending={};g.feedback="Profile deleted; settings reset.";break;
    case Command::Capture: {
        VehicleObservation captured;
        if (!observe_vehicle(g.observation.handle,captured,true)) throw std::runtime_error("Vehicle disappeared before capture");
        const auto key=normalize_identity({captured.model,captured.plate});
        if (key.model!=g.identity->model || key.plate!=g.identity->plate) throw std::runtime_error("Vehicle identity changed during capture");
        const auto name=std::to_string(GetTickCount64())+"-"+std::to_string(++g.capture_id);
        write_observation(g.home/"diagnostics"/name,captured);
        log(VISE_LOG_INFO,"VI-Stance read-only wheel capture written"); break;
    }
    case Command::Status: break;
    default: return;
    }
    if(cmd!=Command::Save && cmd!=Command::Capture && cmd!=Command::Status) {
        apply_pending();
        if(cmd<Command::Save)g.feedback="Setting updated.";
    }
    status();
}
void VISE_CALL on_tick(void*, double dt) {
    try {
        dt=std::isfinite(dt) ? std::clamp(dt,0.0,1.0) : 0.5;
        g.ui_poll+=dt;g.elapsed+=dt;
        g.discovery_elapsed+=dt;
        if(g.ui_poll>=0.02){g.ui_poll=0;poll_ui();}
        std::deque<SelectedCommand<Command>> batch;
        { std::lock_guard lock(g.mutex); batch.swap(g.queue); }
        poll_air_keys();
        if (g.elapsed<0.5 && batch.empty() && g.air_queue.empty()) {tick_airfit(dt);publish_ui();return;}
        const auto elapsed=g.elapsed;g.elapsed=0;
        const auto switching=vise::game::NativeInvoker(g.host).try_call<bool>(vise::natives::STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS);
        if(switching && *switching) {invalidate_selection();return;}
        discover_last_vehicle();
        discover_nearby_saved_vehicles();
        maintain_retained(elapsed); // Also runs while the player is on foot.
        if (!refresh_vehicle()) {tick_airfit(dt);publish_ui();return;}
        {
            const bool was_applied=g.geometry_applied;
            try {apply_pending();}
            catch(const std::exception& e) {if(was_applied) log(VISE_LOG_WARN,e.what());}
        }
        publish_ui();
        for (const auto& command:batch) {
            const auto disposition=execute_selected(g.selection,command,
                [](Command action) { execute(action); },
                [](const char* error) {
                    g.feedback="Change could not be applied. Your prepared values are retained.";
                    log(VISE_LOG_ERROR,std::string("VI-Stance command refused; prepared values retained: ")+error);
                });
            if (disposition==CommandDisposition::Stale) {
                g.feedback="Vehicle changed; previous action ignored.";
                log(VISE_LOG_WARN,"VI-Stance: ignored action for a previous vehicle selection");
            }
            // Later actions in this batch may depend on the failed one (for
            // example Load followed by Save); do not execute them blindly.
            if (disposition==CommandDisposition::Failed) break;
        }
        while(!g.air_queue.empty()) {
            auto request=std::move(g.air_queue.front());g.air_queue.pop_front();
            if(execute_selected(g.selection,request,[](const std::string& action){(void)air_command(action);},[](const char* error){g.feedback=error;})==CommandDisposition::Stale)g.feedback="Vehicle changed; Airfit action ignored.";
        }
        tick_airfit(dt);publish_ui();
    } catch (const std::exception& e) {
        invalidate_selection(); // Never keep a previous car on an observation/tick failure.
        log(VISE_LOG_ERROR,std::string("VI-Stance observation/tick refused: ")+e.what());
    } catch (...) { invalidate_selection(); log(VISE_LOG_ERROR,"VI-Stance observation failed"); }
}
} // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info) {
    try {
        const vise::Host api(host);
        if (const auto rc=api.check();rc!=VISE_OK) return rc;
        if (!api.has_capability("script_tick")) return VISE_ERR_NOT_SUPPORTED;
        if (g.host) return VISE_ERR_ALREADY_REGISTERED;
        if (const auto rc=vise::fill_info(info,"vi-stance","0.8.3-alpha.1","TeamX");rc!=VISE_OK) return rc;
        g.home=module_home(); g.store=std::make_unique<ProfileStore>(g.home/"profiles");
        g.air_store=std::make_unique<AirfitStore>(g.home/"airlift");
        try{g.air_bindings=g.air_store->load_bindings();}catch(const std::exception& e){log(VISE_LOG_WARN,e.what());}
        g.host=host;
        std::string geometry_error;
        const bool geometry_ready=initialize_geometry_backend(geometry_error);
        log(geometry_ready?VISE_LOG_INFO:VISE_LOG_WARN,
            "VI-Stance native Mod Shop dimension backend: "+(geometry_error.empty()?std::string("verified; no animation hook"):geometry_error));
        const auto input_coverage=g.input.install();
        log(g.input.installed()?VISE_LOG_INFO:VISE_LOG_WARN,"VI-Stance host input guard import coverage="+std::to_string(input_coverage));
        try {g.ui.start(g.home);}catch(const std::exception& e){log(VISE_LOG_WARN,std::string("VI-Stance UI startup: ")+e.what());}
        if (const auto rc=api.register_tick(on_tick,nullptr,&g.tick);rc!=VISE_OK) {g.input.uninstall();g.host=nullptr;return rc;}
        log(VISE_LOG_INFO,"VI-Stance loaded: persistent model+plate height, total track width and camber; shared handling untouched");
        publish_ui();
        return VISE_OK;
    } catch (...) {g.input.uninstall();g.host=nullptr;return VISE_ERR_INTERNAL;}
}
VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host) {
    if (g.host!=host) return;
    status(); // Keep render diagnostics in vise.log after a user-run test.
    vise::Host(host).unregister_tick(g.tick);
    g.input.uninstall();
    clear_wheel_visual_scales();
    // Never call game thunks from a non-script shutdown thread. During normal
    // gameplay only explicit Reset/Delete restore a car to its baseline.
    g.geometry={};g.retained.clear();g.identity.reset();g.observation={};
    g.pending={};g.applied={};g.geometry_applied=false;g.selection.advance();
    g.profile_loaded=false;g.player={};
    g.elapsed=0;g.ui_poll=0;g.air={};g.air_bindings={};g.air_keys.fill(false);g.air_capture=-1;g.air_store.reset();g.store.reset();publish_ui(false);g.host=nullptr;
    g.saved_index={};g.discovery_elapsed=0;g.discovery_dirty=true;g.discovery_error=false;
    std::lock_guard lock(g.mutex); g.queue.clear();g.air_queue.clear();
}
