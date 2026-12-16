#include <vi_stance/airfit.hpp>
#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <stdexcept>
using namespace vi_stance;
namespace {
void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
void close(double a,double b){check(std::abs(a-b)<1e-6,"Airfit numeric mismatch");}
template<class F> void reject(F f){bool failed=false;try{f();}catch(const std::exception&){failed=true;}check(failed,"Invalid Airfit data accepted");}
struct Temp {
    std::filesystem::path p;
    ~Temp(){if(p.parent_path()==std::filesystem::temp_directory_path() && p.filename().string().starts_with("vi-stance-airfit-")){std::error_code e;std::filesystem::remove_all(p,e);}}
};
}
int main(){try{
    const Stance from={0,0,0,0,0,0},target={-100,-40,70,-50,-15,30};
    for(auto order:{AirOrder::AllFour,AirOrder::FrontFirst,AirOrder::RearFirst}){
        AirTransition t;t.start(from,target,2000,order);
        check(t.current()==from && t.active(),"Transition starts with a jump");
        for(int i=0;i<10;++i)t.advance(.1);
        if(order==AirOrder::FrontFirst){for(int j=0;j<3;++j){close(t.current()[j],target[j]);close(t.current()[j+3],0);}}
        if(order==AirOrder::RearFirst){for(int j=0;j<3;++j){close(t.current()[j],0);close(t.current()[j+3],target[j+3]);}}
        if(order==AirOrder::AllFour){for(int j=0;j<6;++j)close(t.current()[j],target[j]*.5);}
        const auto middle=t.current();t.start(middle,from,2000,order);check(t.current()==middle,"Retarget reset to an old preset");
        check(!t.advance(std::numeric_limits<double>::quiet_NaN()),"NaN delta advanced transition");
        for(int i=0;i<21;++i)t.advance(.1);check(!t.active() && t.current()==from,"Transition missed exact endpoint");
    }
    Profile base{-10,-20,40,50,-5,-10,110,115,130,140};auto pose=with_stance(base,target);
    check(pose.front_wheel_diameter_percent==110 && pose.rear_wheel_width_percent==140,"Preset changed wheel sizes");
    AirAutomatic automatic;for(int i=0;i<19;++i)check(!automatic.update(0,.1),"Stop delay was skipped");
    check(automatic.update(0,.1)==AirMotion::Stopped,"Stopped preset was not selected");
    automatic.manual_override();for(int i=0;i<30;++i)check(!automatic.update(0,.1),"Auto immediately defeated manual preset");
    check(automatic.update(1,.1)==AirMotion::Moving && !automatic.manual(),"Movement did not release manual override");
    for(int i=0;i<30;++i)check(!automatic.update(.3,.1),"Hysteresis flapped at low speed");
    automatic.reset();automatic.manual_override();for(int i=0;i<30;++i)check(!automatic.update(0,.1),"Initial classification defeated manual preset");
    automatic.reset();check(automatic.update(2,.05)==AirMotion::Moving,"Moving setup failed");
    automatic.manual_override();
    check(!automatic.update(2,.05,false) && !automatic.update(2,.49,false),"Early engine-off animation");
    check(!automatic.update(2,.05,true) && automatic.manual(),"Brief ignition glitch defeated manual preset");
    check(!automatic.update(2,.05,false) && !automatic.update(2,.49,false),"Cancelled engine delay was reused");
    check(automatic.update(2,.01,false)==AirMotion::Parked && !automatic.manual(),"Engine off did not take priority after 0.5 seconds");
    check(!automatic.update(0,.05,false),"Parked state restarted every frame");
    automatic.manual_override();check(!automatic.update(0,.05,false) && automatic.manual(),"Parked defeated a later manual choice");
    check(!automatic.update(.3,.05,true) && !automatic.update(.3,.49,true),"Early engine restart animation");
    check(automatic.update(.3,.01,true)==AirMotion::Stopped && !automatic.manual(),"Engine restart left Parked stuck in the speed dead band");
    const double unknown=std::numeric_limits<double>::quiet_NaN();
    check(!automatic.update(unknown,.05,false) && automatic.update(unknown,.5,false)==AirMotion::Parked,"Engine-off detection wrongly required speed");
    check(!automatic.update(0,.05,true) && automatic.update(2,.5,true)==AirMotion::Moving,"Restart did not use speed at the end of the delay");
    check(!automatic.update(0,.05,false),"Shutdown did not wait");
    automatic.manual_override();
    check(!automatic.update(0,.5,false) && automatic.manual() && automatic.state()==AirMotion::Parked,"Delayed automatic action replaced a newer manual preset");
    automatic.reset();check(automatic.update(0,.01,false)==AirMotion::Parked,"Initial parked spawn was delayed");
    Temp temp{std::filesystem::temp_directory_path()/("vi-stance-airfit-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))};
    AirfitStore store(temp.p);VehicleIdentity a{123,"AIR A"},b{123,"AIR B"};
    check(!store.load(a).presets[0].saved && !std::filesystem::exists(temp.p),"Default load wrote files");
    store.save_preset(a,0,target);auto c=store.load(a);check(c.presets[0].saved && c.presets[0].values==target && !c.presets[1].saved,"Three-slot storage lost preset identity");
    c.automatic=true;c.order=AirOrder::RearFirst;c.duration_ms=3500;c.reference_set=true;c.native_reference_mm={40,25};c.parked=2;store.save_settings(a,c);
    const auto loaded=store.load(a);check(loaded.automatic && loaded.duration_ms==3500 && loaded.order==AirOrder::RearFirst && !store.load(b).presets[0].saved,"Per-car settings leaked");
    check(loaded.reference_set && loaded.native_reference_mm==c.native_reference_mm,"Native suspension reference was not persisted");
    check(loaded.parked==2 && store.load(b).parked==-1,"Parked slot persistence/default mismatch");
    const auto settings=temp.p/"vehicles"/profile_key(a);
    std::ifstream legacy_in(settings,std::ios::binary);std::string legacy{std::istreambuf_iterator<char>(legacy_in),{}};legacy_in.close();
    legacy.erase(legacy.find("parked=3\n"),9);
    {std::ofstream old(settings,std::ios::binary);old<<legacy;}
    const auto old=store.load(a);check(old.parked==-1 && old.automatic && old.presets[0].saved && old.native_reference_mm==c.native_reference_mm,"Pre-Parked config failed compatibility load");
    store.save_settings(a,c);
    AirBindings bindings={AirBinding{65,1},AirBinding{66,2},AirBinding{67,4}};store.save_bindings(bindings);check(store.load_bindings()==bindings,"Binding round trip failed");
    bindings[1]=bindings[0];reject([&]{store.save_bindings(bindings);});bindings[1]={0x75,0};reject([&]{store.save_bindings(bindings);});
    check(store.load_bindings()[1]==AirBinding{66,2},"Rejected binding overwrote valid file");
    auto invalid=c;invalid.duration_ms=0;reject([&]{store.save_settings(a,invalid);});invalid=c;invalid.presets[0].values[1]=151;reject([&]{store.save_settings(a,invalid);});
    invalid=c;invalid.parked=3;reject([&]{store.save_settings(a,invalid);});
    store.erase(a);check(!store.load(a).presets[0].saved && !store.load(a).automatic,"Delete left Airfit state active");
    check(store.load_bindings()[0]==AirBinding{65,1},"Deleting a car erased global bindings");
    std::cout<<"PASS: six-value presets, sequence/retarget/endpoints, auto delay/hysteresis/manual override, atomic per-car presets and global binds\n";
}catch(const std::exception& e){std::cerr<<e.what();return 1;}}
