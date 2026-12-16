// Real official Luau VM + the real C++ plugin tick/commands + simulated car.
// Rendering is a headless C draw bridge; no game, hook or overlay is started.
#include "../src/plugin.cpp"
#include "luau_ui_abi.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>

namespace {
vise_tick_fn lua_tick{};void* lua_user{};
vise_handle_t lua_tick_handle{7,1};
std::vector<std::string> messages,labels;
std::string press;
unsigned windows{},buttons{},lines{};
int color_depth{};
std::map<std::string,std::pair<int,int>> drawn;
std::uint64_t occupied=1;
bool engine_running=true;
std::array<Profile,3> car_values{};
void check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
void VISE_CALL logger(void*,vise_log_level_t level,vise_str_view_t s){
    const std::string text(s.data,s.len);messages.push_back(text);
    if(level==VISE_LOG_ERROR)std::cerr<<text<<'\n';
}
vise_status_t VISE_CALL capability(void*,vise_str_view_t name,int32_t* yes){const std::string_view s(name.data,name.len);*yes=s=="script_tick" || s=="natives";return VISE_OK;}
vise_status_t VISE_CALL reg(void*,vise_tick_fn fn,void* user,vise_handle_t* out){lua_tick=fn;lua_user=user;*out=lua_tick_handle;return VISE_OK;}
vise_status_t VISE_CALL unreg(void*,vise_handle_t){return VISE_OK;}
vise_status_t VISE_CALL native(void*,uint64_t hash,vise_native_ctx_v1* ctx){
    ctx->return_count=2;ctx->returns[0]=ctx->returns[1]=0;
    if(hash==vise::natives::PLAYER::PLAYER_PED_ID || hash==vise::natives::PLAYER::GET_PLAYER_PED)ctx->returns[0]=999;
    else if(hash==vise::natives::PED::GET_VEHICLE_PED_IS_USING)ctx->returns[0]=occupied;
    else if(hash==vise::natives::VEHICLE::GET_IS_VEHICLE_ENGINE_RUNNING)ctx->returns[0]=engine_running;
    return VISE_OK;
}
int VISE_CALL begin(void*,const char* title,float,float,float,float,uint32_t){check(std::string(title)=="VI-Stance 0.8.3-alpha.1","Wrong window title");++windows;return 1;}
void VISE_CALL end(void*){}
void VISE_CALL text(void*,const char* value){labels.emplace_back(value);}
int VISE_CALL button(void*,const char* label){++buttons;if(press==label){press.clear();return 1;}return 0;}
int VISE_CALL checkbox(void*,const char* label,int* value){if(press==label){press.clear();*value=!*value;return 1;}return 0;}
int VISE_CALL sliderf(void*,const char*,float*,float,float){return 0;}
int VISE_CALL slideri(void*,const char*,int*,int,int){return 0;}
void VISE_CALL separator(void*){}
void VISE_CALL same_line(void*){++lines;}
void VISE_CALL color(void*,uint32_t,float,float,float,float){++color_depth;}
void VISE_CALL pop(void*,int count){color_depth-=count;check(color_depth>=0,"Color stack underflow");}
void VISE_CALL rect(void*,float,float,float,float,float,float,float,float,float){}
void VISE_CALL drawtext(void*,float x,float y,const char* text,float,float,float,float){drawn[text]={static_cast<int>(x),static_cast<int>(y)};}
void VISE_CALL line(void*,float,float,float,float,float,float,float,float,float){}
int VISE_CALL image(void*,const char*,float,float,float,float,float,float,float,float){return 0;}
struct TemporaryDirectory {
    std::filesystem::path path;
    ~TemporaryDirectory(){
        std::error_code e;
        if(path.filename().string().starts_with("vi-stance-ui-") && path.parent_path()==std::filesystem::temp_directory_path())std::filesystem::remove_all(path,e);
    }
};
}
namespace vi_stance {
bool initialize_geometry_backend(std::string&) noexcept {return false;}
bool observe_vehicle(vise::NativeHandle h,VehicleObservation& out,bool) noexcept {
    if(!h.lo || h.lo>2)return false;
    out={};out.handle=h;out.address=static_cast<std::uintptr_t>(h.lo*4096);out.component=out.address+100;
    out.model=123;out.plate=h.lo==1?"UI CAR A":"UI CAR B";out.wheel_count=4;return true;
}
bool geometry_bindings_verified() noexcept{return true;}
bool read_suspension_sample(const GeometryBinding&,SuspensionSample&) noexcept{return false;}
bool bind_geometry(const VehicleObservation& o,GeometryBinding& out,std::string&) noexcept{out={};out.vehicle=o;out.bound=true;return true;}
bool apply_geometry(GeometryBinding& b,Profile p,std::string&) noexcept{if(!b.bound)return false;car_values[b.vehicle.handle.lo]=p;return true;}
bool apply_airfit_geometry(GeometryBinding& b,Profile p,const Stance& s,std::string& e) noexcept {return apply_geometry(b,with_stance(p,s),e);}
bool capture_airfit_reference(const GeometryBinding&,std::array<int,2>& out,std::string&) noexcept {out={0,0};return true;}
bool apply_controlled_airfit_geometry(GeometryBinding& b,Profile p,const Stance& s,const std::array<int,2>&,bool,std::string& e) noexcept {return apply_airfit_geometry(b,p,s,e);}
bool recover_geometry(GeometryBinding&,const VehicleObservation&,std::string&) noexcept{return false;}
bool restore_geometry(GeometryBinding& b,std::string& e) noexcept{return apply_geometry(b,{},e);}
void write_observation(const std::filesystem::path&,const VehicleObservation&){}
}
int wmain(int argc,wchar_t** argv){
    try {
        const bool broken_phone=argc==4 && std::wstring_view(argv[3])==L"broken-phone";
        const bool with_phone=argc==5 && std::wstring_view(argv[3])==L"phone";
        check(argc==3 || broken_phone || with_phone,"Expected module, UI template and optionally broken-phone or phone <official UI-kit dir>");
        TemporaryDirectory fixture{std::filesystem::temp_directory_path()/("vi-stance-ui-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()))};
        const auto home=fixture.path/"bin/plugins/vi-stance";
        std::filesystem::create_directories(home/"ui");
        std::ifstream input(argv[2],std::ios::binary);
        std::string source{std::istreambuf_iterator<char>(input),{}};
        // Only force the initial panel visibility for headless automation;
        // all render/action/transport code is the actual shipped UI.
        const auto at=source.find("local visible = false");check(at!=source.npos,"UI visibility initializer missing");
        source.replace(at,21,"local visible = true");
        {std::ofstream output(home/"ui/vi_stance.luau");output<<source;}
        if(broken_phone || with_phone){
            const auto libs=fixture.path/"bin/scripts/lib";std::filesystem::create_directories(libs);
            if(broken_phone){std::ofstream f(libs/"vise_stance_app.luau");f<<"return {new=function() return {tick=function() error('intentional phone failure fixture') end,unload=function() end} end}";}
            else {
                check(std::wstring_view(argv[3])==L"phone","Unknown phone fixture");
                const auto phone=std::filesystem::path(argv[2]).parent_path().parent_path()/"phone-app/scripts/lib";
                for(const auto& entry:std::filesystem::directory_iterator(phone))if(entry.is_regular_file())std::filesystem::copy_file(entry.path(),libs/entry.path().filename());
                for(const auto* name:{L"ui_kit_draw.luau",L"ui_kit_font.luau"})std::filesystem::copy_file(std::filesystem::path(argv[4])/name,libs/name);
            }
        }
        g.home=home;g.store=std::make_unique<ProfileStore>(home/"profiles");g.air_store=std::make_unique<AirfitStore>(home/"airlift");g.ui.start(home);
        // Official VISE 0.5 extends ABI 1.x by appending optional callbacks.
        // Advertise a sufficiently sized, zero-initialized tail and only the
        // capabilities this headless host actually implements. Production SDK
        // stays ABI 1.1 so the plugin remains usable with older official hosts.
        struct HostFixture {vise_host_api_v1 api{};std::array<void*,64> optional{};} fixture_host;
        static_assert(offsetof(HostFixture,optional)==sizeof(vise_host_api_v1));
        auto& host=fixture_host.api;host.size=sizeof(fixture_host);host.abi_major=VISE_ABI_MAJOR;host.abi_minor=6;
        host.log=logger;host.query_capability=capability;host.register_tick=reg;host.unregister_tick=unreg;host.invoke_native=native;
        g.host=&host;on_tick(nullptr,0.5);check(g.identity.has_value(),"Initial C++ car selection");
        g.pending={-20,15,30,-10,-10,5};apply_pending();publish_ui();
        const auto module=LoadLibraryW(argv[1]);check(module!=nullptr,"Load unmodified official Luau module");
        const auto init=reinterpret_cast<vise_plugin_entry_fn>(GetProcAddress(module,"vise_plugin_init"));
        const auto shutdown=reinterpret_cast<vise_plugin_shutdown_fn>(GetProcAddress(module,"vise_plugin_shutdown"));
        const auto watch=reinterpret_cast<WatchDirectory>(GetProcAddress(module,"vise_luau_watch_directory"));
        const auto set_bridge=reinterpret_cast<SetUiBridge>(GetProcAddress(module,"vise_luau_set_ui_bridge"));
        const auto dispatch=reinterpret_cast<DispatchUi>(GetProcAddress(module,"vise_luau_dispatch_ui"));
        check(init && shutdown && watch && set_bridge && dispatch,"Official Lua ABI exports missing");
        vise_plugin_info_v1 info{};const auto lua_status=init(&host,&info);if(lua_status!=VISE_OK){std::cerr<<"Official Lua init status="<<lua_status<<" host_size="<<host.size<<" ABI="<<host.abi_major<<'.'<<host.abi_minor<<'\n';for(const auto& message:messages)std::cerr<<message<<'\n';}check(lua_status==VISE_OK,"Official Lua init failed");
        LuauUiBridge bridge{sizeof(LuauUiBridge),nullptr,begin,end,text,button,checkbox,sliderf,slideri,separator,same_line,color,pop,rect,drawtext,line,image};
        check(set_bridge(&bridge)==VISE_OK,"Bind headless official UI bridge");
        const auto directory=(fixture.path/"bin/scripts").u8string();
        check(watch({reinterpret_cast<const char*>(directory.data()),directory.size()})==VISE_OK,"Watch dedicated UI script");
        for(unsigned attempt=0;attempt<20 && windows==0;++attempt){
            lua_tick(lua_user,0.25);check(dispatch(0)==VISE_OK,"Dispatch dedicated HUD UI");
            if(!windows)Sleep(10);
        }
        if(windows!=1 || buttons<54){for(const auto& message:messages)std::cerr<<message<<'\n';std::cerr<<"windows="<<windows<<" buttons="<<buttons<<" lines="<<lines<<" colors="<<color_depth<<'\n';}
        check(windows==1 && buttons>=54 && lines>=30 && color_depth==0,"UI failed to render ten control rows and profile actions");
        on_tick(nullptr,0.05);check(g.input.active(GetTickCount64()),"Open UI did not acquire the gameplay lease");
        const auto contains=[&](const std::string& needle){for(const auto& l:labels)if(l.find(needle)!=std::string::npos)return true;return false;};
        check(contains("UI CAR A") && contains("-1.0 deg"),"UI did not read the backend snapshot");
        press="+##front_camber";dispatch(0);lua_tick(lua_user,0.05);on_tick(nullptr,0.05);
        check(car_values[1]==Profile{-20,15,30,-10,-9,5},"Actual UI button did not deliver an isolated 0.1-degree command");
        lua_tick(lua_user,0.05);labels.clear();dispatch(0);check(contains("-0.9 deg"),"Acknowledged value did not return to the UI");
        press="RESET##rear_width";dispatch(0);lua_tick(lua_user,0.05);on_tick(nullptr,0.05);
        check(car_values[1]==Profile{-20,15,30,0,-9,5},"UI row RESET changed another setting");
        lua_tick(lua_user,0.05);press="+##front_diameter";dispatch(0);lua_tick(lua_user,0.05);on_tick(nullptr,0.05);
        check(car_values[1]==Profile{-20,15,30,0,-9,5,101,100,100,100},"Front diameter UI step leaked across axles/fields");
        lua_tick(lua_user,0.05);press="-##rear_wheel_width";dispatch(0);lua_tick(lua_user,0.05);on_tick(nullptr,0.05);
        check(car_values[1]==Profile{-20,15,30,0,-9,5,101,100,100,99},"Rear tire-width UI step changed diameter or track");
        lua_tick(lua_user,0.05);press="RESET##front_diameter";dispatch(0);lua_tick(lua_user,0.05);on_tick(nullptr,0.05);
        check(car_values[1]==Profile{-20,15,30,0,-9,5,100,100,100,99},"Diameter RESET did not restore 100 percent in isolation");
        lua_tick(lua_user,0.05);labels.clear();dispatch(0);
        check(contains("Front diameter") && contains("Front wheel width") && contains("99%"),"UI dimension labels/percent values are missing");
        press="Save profile##action1";dispatch(0);lua_tick(lua_user,0.05);on_tick(nullptr,0.05);
        check(g.store->load({123,"UI CAR A"})==car_values[1],"UI Save did not persist wheel dimensions");
        lua_tick(lua_user,0.05);press="+##rear_wheel_width";dispatch(0);lua_tick(lua_user,0.05);on_tick(nullptr,0.05);
        check(car_values[1].rear_wheel_width_percent==100,"Wheel-width edit before reload failed");
        lua_tick(lua_user,0.05);press="Reload profile##action2";dispatch(0);lua_tick(lua_user,0.05);on_tick(nullptr,0.05);
        check(car_values[1].rear_wheel_width_percent==99,"UI Reload lost the saved wheel width");
        lua_tick(lua_user,0.05);press="Save Preset 1##air_save_1";dispatch(0);lua_tick(lua_user,.05);on_tick(nullptr,.05);
        check(g.air_store->load({123,"UI CAR A"}).presets[0].saved,"UI Save Preset did not persist");
        const auto air_saved=stance_of(car_values[1]);
        lua_tick(lua_user,.05);press="+##front_height";dispatch(0);lua_tick(lua_user,.05);on_tick(nullptr,.05);
        lua_tick(lua_user,.05);press="Apply 1##air_apply_1";dispatch(0);lua_tick(lua_user,.05);on_tick(nullptr,.05);
        for(int i=0;i<45;++i){lua_tick(lua_user,.05);on_tick(nullptr,.05);dispatch(0);}
        check(stance_of(car_values[1])==air_saved && !g.air.transition.active(),"UI Apply Preset failed to animate to its endpoint");
        lua_tick(lua_user,.05);press="[ ] Rear first##air_order_rear";dispatch(0);lua_tick(lua_user,.05);on_tick(nullptr,.05);
        check(g.air.config.order==AirOrder::RearFirst && g.air_store->load({123,"UI CAR A"}).order==AirOrder::RearFirst,"UI transition selector was not saved");
        lua_tick(lua_user,.05);press="Bind: Unbound##air_bind_1";dispatch(0);lua_tick(lua_user,.05);on_tick(nullptr,.05);
        check(g.air_capture==0,"UI did not start global key capture");
        air_command("air_bind_cancel");publish_ui();
        lua_tick(lua_user,.05);press="Save Preset 2##air_save_2";dispatch(0);lua_tick(lua_user,.05);on_tick(nullptr,.05);
        lua_tick(lua_user,.05);press="Automatic stop / moving / parked##air_auto";dispatch(0);lua_tick(lua_user,.05);on_tick(nullptr,.05);
        check(g.air.config.automatic && g.air_store->load({123,"UI CAR A"}).automatic,"Actual UI automatic checkbox did not persist");
        lua_tick(lua_user,.05);press="Parked: Off##air_parked";dispatch(0);lua_tick(lua_user,.05);on_tick(nullptr,.05);
        check(g.air.config.parked==0 && g.air_store->load({123,"UI CAR A"}).parked==0,"Actual UI Parked selector was not saved");
        engine_running=false;for(int i=0;i<11;++i)on_tick(nullptr,.05);
        lua_tick(lua_user,.05);labels.clear();dispatch(0);
        check(contains("State: Parked (engine off)"),"UI did not display the real engine-off automatic state");
        engine_running=true;on_tick(nullptr,.05);
        lua_tick(lua_user,0.05);
        press="-##front_height";dispatch(0);lua_tick(lua_user,0.05);occupied=2;on_tick(nullptr,0.5);
        check(car_values[2]==Profile{} && g.feedback.find("ignored")!=std::string::npos,"UI command leaked across a car change");
        lua_tick(lua_user,0.05);
        press="Save profile##action1";dispatch(0);lua_tick(lua_user,0.05);on_tick(nullptr,0.05);
        check(g.store->load({123,"UI CAR B"})==Profile{},"Dedicated UI Save failed");
        // Exercise the real independent HUD hitboxes with the official VM,
        // including hidden-overlay operation (dispatch(0)), no fake buttons.
        const auto pointer_frame=[&](unsigned flags,int x,int y,unsigned down,unsigned up,int px,int py,int wheel=0,int height=1200){
            auto& snap=g.ui.snapshot;snap.revision.fetch_add(1);
            const auto put=[&](unsigned at,auto value){std::memcpy(snap.body.data()+at-4,&value,4);};
            put(392,flags);put(396,x);put(400,y);put(404,1920);put(408,height);put(412,down);put(416,up);put(420,px);put(424,py);put(428,wheel);
            snap.revision.fetch_add(1);lua_tick(lua_user,.01);check(dispatch(0)==VISE_OK,"Independent pointer HUD dispatch failed");
        };
        g.pending.front_height_mm=25;apply_pending();publish_ui();drawn.clear();
        pointer_frame(3,0,0,0,0,0,0);
        check(drawn.contains("Save profile") && drawn.contains("VI-Stance 0.8.3-alpha.1"),"Independent HUD did not render buttons/title");
        const auto [sx,sy]=drawn.at("Save profile");
        pointer_frame(11,sx+2,sy+2,1,0,sx+2,sy+2);
        pointer_frame(3,sx+2,sy+2,1,1,sx+2,sy+2);
        dispatch(0);lua_tick(lua_user,.05);on_tick(nullptr,.05);
        check(g.store->load({123,"UI CAR B"})->front_height_mm==25,"Independent HUD mouse click did not save the profile");
        g.pending.front_height_mm=30;apply_pending();publish_ui();
        pointer_frame(7,sx+2,sy+2,2,2,sx+2,sy+2); // Ctrl: camera, never UI
        pointer_frame(3,sx+2,sy+2,2,2,sx+2,sy+2); // modifier released: no stale click
        pointer_frame(3,sx+2,sy+2,3,3,0,0); // drag in from outside: no click
        lua_tick(lua_user,.05);on_tick(nullptr,.05);
        check(g.store->load({123,"UI CAR B"})->front_height_mm==25,"Camera/drag click leaked into the panel");
        pointer_frame(3,sx+2,sy+2,4,4,sx+2,sy+2);
        lua_tick(lua_user,.05);on_tick(nullptr,.05);
        check(g.store->load({123,"UI CAR B"})->front_height_mm==30,"Pointer did not work after releasing Ctrl");
        pointer_frame(3,50,100,4,4,sx+2,sy+2,0,540);drawn.clear();
        pointer_frame(3,50,100,4,4,sx+2,sy+2,-2400,540);
        check(drawn.contains("Close"),"Wheel scrolling did not reach the bottom on a short window");
        publish_ui(); // return to the native-bridge headless fixture path
        lua_tick(lua_user,0.05);press="Close##stance";dispatch(0);lua_tick(lua_user,0.05);on_tick(nullptr,0.05);
        check(!g.input.active(GetTickCount64()),"UI Close did not release gameplay");
        // Hot-reload our real script open again, then keep script ticks alive
        // without rendering: a failed UI draw handler must not renew forever.
        const auto prior_windows=windows;
        {std::ofstream f(fixture.path/"bin/scripts/vi_stance.luau");f<<g.ui.render_script(source+"\n-- headless reopen\n");}
        for(unsigned i=0;i<20 && windows==prior_windows;++i){lua_tick(lua_user,0.25);on_tick(nullptr,0.25);dispatch(0);}
        check(windows>prior_windows,"UI hot reload did not reopen the panel");
        for(unsigned i=0;i<6;++i){lua_tick(lua_user,0.25);on_tick(nullptr,0.25);}
        check(!g.input.active(GetTickCount64()),"Missing render callbacks kept gameplay locked");
        // Backend shutdown also releases a lease independently of Lua cleanup.
        g.input.renew(GetTickCount64());
        publish_ui(false);lua_tick(lua_user,0.05);press="+##front_camber";dispatch(0);lua_tick(lua_user,0.05);
        check(g.ui.poll().empty(),"Offline backend accepted a UI command");
        shutdown(&host);FreeLibrary(module);g.input.uninstall();g.host=nullptr;g.store.reset();
        check(!g.input.active(GetTickCount64()),"Shutdown left gameplay input blocked");
        for(const auto& message:messages)check(message.find("Luau load failed")==std::string::npos && message.find("Luau UI failed")==std::string::npos,"Lua script/runtime reported an error");
        if(broken_phone)check(std::any_of(messages.begin(),messages.end(),[](const auto& text){return text.find("optional phone disabled; F6 remains available")!=std::string::npos;}),"Phone-failure isolation was not actually exercised");
        std::cout<<"PASS: unmodified VISE Lua + actual UI/backend; independent HUD mouse clicks, Ctrl/drag rejection, scroll, Airfit, ten controls, stale selection and leases; no game/GPU\n";
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}
}
