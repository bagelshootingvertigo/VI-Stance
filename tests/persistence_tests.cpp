// Exercise the real plugin tick/selection/commands against a simulated host.
// No game executable, graphics, or guessed live pointers are involved.
#include "../src/plugin.cpp"
#include <iostream>
#include <map>
#include <fstream>
#include <bit>

namespace {
struct SimulatedCar {
    VehicleObservation observation;
    Profile value{};
    bool alive=true,available=true,readable=true;
    unsigned generation{},bound_generation{};
    unsigned binds{},writes{};
    float speed{};
    bool engine_running=true,engine_readable=true;
    int native_secondary{};double world_height{};
    bool sleepy_physics{},wake_available=true;unsigned wakes{};Profile body_pose{};
};
std::map<std::uint64_t,SimulatedCar> cars;
std::uint64_t occupied{};
unsigned restores{};
bool switching{};
std::uint64_t last_vehicle{},active_ped=999;
void check(bool value,const char* why) {if(!value) throw std::runtime_error(why);}
vise_status_t VISE_CALL capability(void*,vise_str_view_t,int32_t* yes) { *yes=1;return VISE_OK; }
vise_status_t VISE_CALL native(void*,uint64_t hash,vise_native_ctx_v1* ctx) {
    ctx->return_count=2;
    ctx->returns[0]=0;ctx->returns[1]=0;
    if(hash==vise::natives::PLAYER::GET_PLAYER_PED || hash==vise::natives::PLAYER::PLAYER_PED_ID) {
        ctx->returns[0]=active_ped;return VISE_OK;
    }
    if(hash==vise::natives::PED::GET_VEHICLE_PED_IS_USING) {
        ctx->returns[0]=occupied;return VISE_OK;
    }
    if(hash==vise::natives::PHYSICS::ACTIVATE_PHYSICS){
        auto& car=cars[ctx->args[0]];if(!car.wake_available)return VISE_ERR_UNAVAILABLE;
        ++car.wakes;if(car.sleepy_physics)car.body_pose=car.value;return VISE_OK;
    }
    if(hash==vise::natives::ENTITY::GET_ENTITY_SPEED){ctx->returns[0]=std::bit_cast<std::uint32_t>(cars[ctx->args[0]].speed);return VISE_OK;}
    if(hash==vise::natives::VEHICLE::GET_IS_VEHICLE_ENGINE_RUNNING){const auto& car=cars[ctx->args[0]];if(!car.engine_readable)return VISE_ERR_UNAVAILABLE;ctx->returns[0]=car.engine_running;return VISE_OK;}
    if(hash==vise::natives::STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS) {ctx->returns[0]=switching;return VISE_OK;}
    if(hash==vise::natives::PLAYER::GET_PLAYERS_LAST_VEHICLE) {ctx->returns[0]=last_vehicle;return VISE_OK;}
    if(hash==vise::natives::ENTITY::DOES_ENTITY_EXIST) {
        const auto it=cars.find(ctx->args[0]);
        ctx->returns[0]=it!=cars.end() && it->second.alive;return VISE_OK;
    }
    return VISE_ERR_UNAVAILABLE;
}
void make_car(std::uint64_t handle,std::uint64_t model,const char* plate) {
    auto& o=cars[handle].observation;
    o.handle={handle,0};o.address=static_cast<std::uintptr_t>(handle*4096);
    o.component=o.address+100;o.model=model;o.plate=plate;o.wheel_count=4;
    for(unsigned i=0;i<4;++i) o.wheels[i].address=o.address+200+i;
}
void step() {on_tick(nullptr,0.5);}
}
namespace vi_stance {
bool initialize_geometry_backend(std::string&) noexcept {return false;}
bool observe_vehicle(vise::NativeHandle handle,VehicleObservation& out,bool) noexcept {
    const auto it=cars.find(handle.lo);
    if(it==cars.end() || !it->second.alive || !it->second.readable) return false;
    out=it->second.observation;return true;
}
bool geometry_bindings_verified() noexcept {return true;}
bool bind_geometry(const VehicleObservation& o,GeometryBinding& out,std::string&) noexcept {
    auto& car=cars[o.handle.lo];
    if(!car.available) return false;
    out={};out.vehicle=o;out.bound=true;car.bound_generation=car.generation;++car.binds;return true;
}
bool apply_geometry(GeometryBinding& binding,Profile p,std::string& error) noexcept {
    auto& car=cars[binding.vehicle.handle.lo];
    if(!binding.bound || !car.alive || !same_instance(car.observation,binding.vehicle) || !car.available || car.bound_generation!=car.generation) {
        error="Simulated unavailable/recycled binding";return false;
    }
    car.value=p;car.world_height=p.front_height_mm+car.native_secondary;++car.writes;return true;
}
bool apply_airfit_geometry(GeometryBinding& b,Profile p,const Stance& s,std::string& e) noexcept {return apply_geometry(b,with_stance(p,s),e);}
bool capture_airfit_reference(const GeometryBinding& b,std::array<int,2>& out,std::string&) noexcept {out={cars[b.vehicle.handle.lo].native_secondary,cars[b.vehicle.handle.lo].native_secondary};return true;}
bool apply_controlled_airfit_geometry(GeometryBinding& b,Profile p,const Stance& s,const std::array<int,2>& refs,bool,std::string& e) noexcept {const bool ok=apply_airfit_geometry(b,p,s,e);if(ok)cars[b.vehicle.handle.lo].world_height=cars[b.vehicle.handle.lo].value.front_height_mm+refs[0];return ok;}
bool recover_geometry(GeometryBinding& binding,const VehicleObservation& now,std::string& error) noexcept {
    return binding.bound && same_instance(binding.vehicle,now) && bind_geometry(now,binding,error);
}
bool restore_geometry(GeometryBinding& binding,std::string& error) noexcept {
    ++restores;return apply_geometry(binding,{},error);
}
void write_observation(const std::filesystem::path&,const VehicleObservation&) {}
}
int main() {
    try {
        vise_host_api_v1 host{};host.size=sizeof(host);host.abi_major=VISE_ABI_MAJOR;host.abi_minor=VISE_ABI_MINOR;
        host.query_capability=capability;host.invoke_native=native;
        g.host=&host;
        // All accesses are reads of absent profiles; no test writes beside the plugin.
        g.store=std::make_unique<ProfileStore>(std::filesystem::temp_directory_path()/
            ("vi-stance-absent-"+std::to_string(GetCurrentProcessId())));
        make_car(1,123,"CAR A");make_car(2,123,"CAR B");
        occupied=1;step();check(g.identity.has_value(),"Initial selection unavailable");
        execute(Command::FrontHeightDown);execute(Command::RearWidthUp);
        execute(Command::FrontCamberDown);execute(Command::RearCamberUp);
        execute(Command::FrontDiameterUp);execute(Command::RearDiameterDown);
        execute(Command::FrontWheelWidthDown);execute(Command::RearWheelWidthUp);
        const Profile tuned{-5,0,0,5,-1,1,101,99,99,101};
        check(cars[1].value==tuned,"Camber commands must change only the selected axle by 0.1 degree");
        check(!std::filesystem::exists(g.store->directory()),"Unsaved edits wrote a profile");
        const auto stale=g.selection.stamp(Command::Reset);
        occupied=0;step();
        check(!g.identity && g.retained.size()==1,"Exit did not retain the instance");
        check(cars[1].value==tuned && restores==0,"Exit restored vanilla geometry");
        check(!g.selection.accepts(stale),"Exit did not invalidate queued UI commands");
        cars[1].value={};step();
        check(cars[1].value==tuned,"On-foot ticks did not reapply a native reset");
        occupied=2;step();execute(Command::RearCamberDown);
        check(cars[1].value==tuned && cars[2].value==Profile{0,0,0,0,0,-1},"Switch leaked changes across cars");
        occupied=1;step();
        check(cars[1].binds==1 && g.pending==tuned,"Re-entry recaptured an adjusted baseline or lost unsaved edits");
        for(unsigned n=0;n<100;++n) {occupied=0;step();occupied=1;step();}
        check(cars[1].binds==1 && cars[1].value==tuned,"Repeated exit/re-entry accumulated/rebound offsets");
        execute(Command::Reset);
        check(cars[1].value==Profile{},"Explicit Reset failed to restore all ten values (scales to 100 percent)");
        check(cars[2].value==Profile{0,0,0,0,0,-1},"Reset changed another car");
        for(unsigned n=0;n<200;++n) execute(Command::FrontCamberDown);
        check(g.pending.front_camber_tenths==-150 && g.pending.rear_camber_tenths==0,"Negative camber clamp/axle isolation");
        for(unsigned n=0;n<400;++n) execute(Command::FrontCamberUp);
        check(g.pending.front_camber_tenths==150,"Positive camber clamp");
        occupied=0;step();cars[1].available=false;step();
        check(g.retained.size()==2,"Transient unavailability discarded a live tuned vehicle");
        cars[1].available=true;cars[1].value={};step();
        check(cars[1].value.front_camber_tenths==150,"Live vehicle did not recover after temporary override");
        cars[1].readable=false;step();
        check(g.retained.size()==2,"Temporary observation failure discarded a live baseline");
        cars[1].readable=true;occupied=1;step();
        check(cars[1].binds==1 && g.pending.front_camber_tenths==150,"Observation recovery recaptured an adjusted baseline");
        occupied=0;step();
        const auto before=cars[1].writes;
        cars[1].observation.address+=1000;step();
        check(cars[1].writes==before && g.retained.size()==1,"Recycled handle received old geometry");
        const auto other_before=cars[2].writes;
        cars[2].alive=false;step();
        check(g.retained.empty() && cars[2].writes==other_before,"Despawn wrote through stale pointers");
        // Simulate a mission rebuilding internal wheel/suspension storage while
        // preserving the car's logical handle/model/plate.
        occupied=1;step();execute(Command::RearCamberDown);
        const auto mission_profile=g.pending;
        ++cars[1].generation;cars[1].value={};step();
        check(g.geometry_applied && cars[1].value==mission_profile,"Mission rebuild remained stuck on stale bindings");
        switching=true;const auto before_switch=cars[1].writes;step();
        check(!g.identity && cars[1].writes==before_switch,"Character switch wrote during transition");
        ++active_ped;++cars[1].generation;cars[1].value={};switching=false;step();
        check(g.pending==mission_profile && cars[1].value==mission_profile,"Character switch lost desired settings/recovery");
        // Every row reset must leave the other nine values unchanged.
        for(const auto& row:settings) {
            g.pending={-20,15,30,-10,-12,7,110,95,120,90};apply_pending();
            auto expected=g.pending;expected.*(row.field)=row.neutral;
            g.queue.push_back(g.selection.stamp(row.reset));on_tick(nullptr,0.01);
            check(g.pending==expected && cars[1].value==expected,"Per-setting RESET affected another field");
        }
        for(unsigned n=0;n<200;++n)execute(Command::FrontDiameterDown);
        check(g.pending.front_wheel_diameter_percent==75,"Minimum diameter clamp");
        for(unsigned n=0;n<200;++n){execute(Command::FrontDiameterUp);execute(Command::RearDiameterUp);}
        check(g.pending.front_wheel_diameter_percent==120 && g.pending.rear_wheel_diameter_percent==120,
              "Both diameter controls must stop at +20 percent");
        for(unsigned n=0;n<200;++n)execute(Command::RearWheelWidthUp);
        check(g.pending.rear_wheel_width_percent==150 && g.pending.front_wheel_width_percent==120,"Wheel-width clamp/axle isolation");
        for(unsigned n=0;n<100;++n){execute(Command::FrontHeightDown);execute(Command::RearHeightUp);execute(Command::FrontWidthUp);execute(Command::RearWidthDown);}
        check(g.pending.front_height_mm==-200 && g.pending.rear_height_mm==200 &&
              g.pending.front_track_width_mm==200 && g.pending.rear_track_width_mm==-200,
              "Extended independent height/track bounds must clamp at +/-200 mm");
        // A recreated last-player vehicle is discovered while on foot, without
        // forcing the player to re-enter it just to apply an existing profile.
        g.store->save({123,"CAR A"},mission_profile);
        cars[1].alive=false;make_car(3,123,"CAR A");occupied=0;last_vehicle=3;step();
        check(!g.identity && cars[3].value==mission_profile,"Recreated last-player car did not load its saved profile on foot");
        make_car(4,456,"LATEIO");last_vehicle=0;occupied=4;
        g.store->save({456,"LATEIO"},mission_profile);
        {std::ofstream broken(g.store->path_for({456,"LATEIO"}));broken<<"schema=3\n";}
        step();check(!g.profile_loaded && !g.geometry_applied,"Corrupt initial profile silently applied zero offsets");
        g.store->save({456,"LATEIO"},mission_profile);step();
        check(g.geometry_applied && cars[4].value==mission_profile,"Profile read was not retried on the same selection");
        make_car(5,789,"LATERIG");g.store->save({789,"LATERIG"},mission_profile);
        cars[5].available=false;occupied=5;step();occupied=0;step();
        cars[5].available=true;step();
        check(cars[5].value==mission_profile,"Failed initial binding lost its profile when player exited");
        // Real plugin Airfit flow: explicit slot saves, smooth endpoints,
        // retained animation on foot, automatic state changes and stale actions.
        g.air_store=std::make_unique<AirfitStore>(g.store->directory()/"airlift");
        make_car(6,999,"AIR TEST");occupied=6;step();
        g.pending={-10,15,20,25,-5,10,110,115,130,140};apply_pending();
        air_command("air_save_1");const auto preset1=g.pending;
        g.pending={-80,-50,60,55,-35,-20,110,115,130,140};apply_pending();air_command("air_save_2");const auto preset2=g.pending;
        g.pending=preset1;apply_pending();air_command("air_order_front");air_command("air_apply_2");
        for(int i=0;i<20;++i)on_tick(nullptr,.05);
        check(cars[6].value.front_height_mm==preset2.front_height_mm && cars[6].value.rear_height_mm==preset1.rear_height_mm,"Plugin sequencing moved the rear before front completed");
        for(int i=0;i<22;++i)on_tick(nullptr,.05);
        check(cars[6].value==preset2 && !g.air.transition.active(),"Plugin transition failed exact endpoint or changed wheel dimensions");
        air_command("air_apply_1");on_tick(nullptr,.05);occupied=0;
        for(int i=0;i<55;++i)on_tick(nullptr,.05);
        check(cars[6].value==preset1,"Airfit stopped when leaving the vehicle");
        occupied=6;step();check(g.air.config.presets[1].saved,"Re-entry lost the per-vehicle presets");
        air_command("air_auto");cars[6].speed=2;cars[6].native_secondary=40;
        for(int i=0;i<45;++i)on_tick(nullptr,.05);
        check(cars[6].value==preset2,"Moving preset not selected automatically");
        check(cars[6].world_height==preset2.front_height_mm,"Native moving offset was added on top of Airfit");
        air_command("air_apply_1");for(int i=0;i<45;++i)on_tick(nullptr,.05);
        check(cars[6].value==preset1 && g.air.automatic.manual(),"Auto defeated a manual preset before a speed-state change");
        cars[6].speed=0;cars[6].native_secondary=0;for(int i=0;i<90;++i)on_tick(nullptr,.05);
        check(cars[6].value==preset1 && !g.air.automatic.manual(),"Stopped state failed to release manual override");
        check(cars[6].world_height==preset1.front_height_mm,"Native stopped offset changed the saved stance");
        g.pending.front_height_mm=-120;g.pending.rear_height_mm=-100;apply_pending();air_command("air_save_3");const auto preset3=g.pending;
        air_command("air_parked");air_command("air_parked");air_command("air_parked");
        check(g.air.config.parked==2 && g.air_store->load({999,"AIR TEST"}).parked==2,"Parked selector was not persisted");
        cars[6].speed=2;for(int i=0;i<45;++i)on_tick(nullptr,.05);
        check(cars[6].value==preset2,"Engine-running vehicle did not use moving mode");
        cars[6].engine_readable=false;for(int i=0;i<45;++i)on_tick(nullptr,.05);
        check(cars[6].value==preset2 && g.air.automatic.state()==AirMotion::Moving,"Unavailable engine native was treated as engine off");
        cars[6].engine_readable=true;cars[6].engine_running=false;on_tick(nullptr,.05);
        check(g.air.automatic.state()==AirMotion::Parked && g.air.transition.active() && cars[6].value!=preset3,"Engine-off preset was not a smooth transition");
        occupied=0;for(int i=0;i<55;++i)on_tick(nullptr,.05);
        check(cars[6].value==preset3,"Parked transition stopped after leaving the vehicle");
        cars[6].engine_running=true;cars[6].speed=0;for(int i=0;i<55;++i)on_tick(nullptr,.05);
        check(cars[6].value==preset1,"Restart at rest did not return to stopped preset");
        cars[6].speed=2;for(int i=0;i<55;++i)on_tick(nullptr,.05);
        check(cars[6].value==preset2,"Restart did not recover moving preset");
        occupied=6;step();air_command("air_parked");check(g.air.config.parked==-1,"Parked selector did not cycle back to Off");
        cars[6].engine_running=false;for(int i=0;i<45;++i)on_tick(nullptr,.05);
        check(cars[6].value==preset2,"Disabled Parked changed existing automatic behavior");
        g.air_queue.push_back(g.selection.stamp(std::string("air_apply_2")));make_car(7,111,"AIROTHER");occupied=7;on_tick(nullptr,.05);
        check(g.air.selected==-1 && g.feedback.find("ignored")!=std::string::npos,"Stale Airfit action affected another vehicle");
        g.air_store->erase({999,"AIR TEST"});g.air_store.reset();
        // A programmed suspension target is not the physical body's pose.
        // Let the solver sleep between the two axle phases: no driver nudge
        // is supplied, so the real frame updater must reactivate physics.
        make_car(9,909,"SLEEPY");auto& sleepy=cars[9];sleepy.sleepy_physics=true;
        const Profile high{-30,-25,10,15},low{-70,-55,10,15};
        for(const auto order:{AirOrder::FrontFirst,AirOrder::RearFirst,AirOrder::AllFour})for(bool rise:{false,true}){
            const auto from=rise?low:high,to=rise?high:low;
            GeometryBinding binding;std::string error;check(bind_geometry(sleepy.observation,binding,error),"Sleepy physics binding");
            Profile profile=from;check(apply_geometry(binding,profile,error),"Sleepy physics baseline");sleepy.body_pose=from;
            AirVehicle air;air.loaded=true;air.config.order=order;air.transition.reset(stance_of(from));air.config.presets[0]={true,stance_of(to)};
            start_air_preset(air,profile,sleepy.observation,0,true);bool applied=true;
            for(int i=0;i<20;++i){tick_air_vehicle(air,binding,profile,sleepy.observation,applied,.05,false);sleepy.body_pose=sleepy.value;}
            const auto halfway=sleepy.body_pose;
            if(order==AirOrder::FrontFirst)check(halfway.front_height_mm==to.front_height_mm && halfway.rear_height_mm==from.rear_height_mm,"Front-first physical phase ordering changed");
            if(order==AirOrder::RearFirst)check(halfway.rear_height_mm==to.rear_height_mm && halfway.front_height_mm==from.front_height_mm,"Rear-first physical phase ordering changed");
            for(int i=0;i<22;++i)tick_air_vehicle(air,binding,profile,sleepy.observation,applied,.05,false);
            check(sleepy.value==to,"Programmed endpoint missed the preset");
            check(sleepy.body_pose==to,"Second axle physical pose stayed asleep despite correct preset values");
            for(int i=0;i<20;++i)tick_air_vehicle(air,binding,profile,sleepy.observation,applied,.05,false);
            const auto wakes=sleepy.wakes;
            for(int i=0;i<20;++i)tick_air_vehicle(air,binding,profile,sleepy.observation,applied,.05,false);
            check(sleepy.wakes==wakes,"Idle Airfit keeps physics awake after settling");
        }
        {
            GeometryBinding binding;std::string error;bind_geometry(sleepy.observation,binding,error);
            Profile profile=low;apply_geometry(binding,profile,error);sleepy.body_pose=low;
            AirVehicle air;air.loaded=true;air.transition.reset(stance_of(low));air.config.presets[0]={true,stance_of(high)};
            start_air_preset(air,profile,sleepy.observation,0,true);bool applied=true;sleepy.wake_available=false;
            tick_air_vehicle(air,binding,profile,sleepy.observation,applied,.05,false);
            check(!applied && air.transition.active() && air.transition.progress()==0,"Failed physics wake falsely advanced the transition");
            sleepy.wake_available=true;
            for(int i=0;i<42;++i)tick_air_vehicle(air,binding,profile,sleepy.observation,applied,.05,false);
            check(applied && sleepy.body_pose==high,"Transition did not recover from a temporary wake failure");
            sleepy.body_pose=low;start_air_preset(air,profile,sleepy.observation,0,true);
            check(!air.transition.active(),"Reapplying the same preset restarted its animation");
            tick_air_vehicle(air,binding,profile,sleepy.observation,applied,.05,false);
            check(sleepy.body_pose==high,"Same-preset apply could not wake a body stuck at an old pose");
        }
        for(const VehicleIdentity identity:std::array<VehicleIdentity,3>{{{123,"CAR A"},{456,"LATEIO"},{789,"LATERIG"}}})
            g.store->erase(identity);
        const auto test_directory=g.store->directory();
        check(std::filesystem::weakly_canonical(test_directory.parent_path())==std::filesystem::weakly_canonical(std::filesystem::temp_directory_path()) && test_directory.filename().string().starts_with("vi-stance-absent-"),"Unsafe test cleanup path");
        std::filesystem::remove_all(test_directory); // Verified exact test-owned temporary directory.
        g.host=nullptr;g.store.reset();
        std::cout<<"PASS: real tick exit/re-entry/switch persistence, 0.1-degree commands, reset, override recovery, despawn/recycled handles; simulated backend only\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}
}
