#include <vi_stance/ui_transport.hpp>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <chrono>
using namespace vi_stance;
namespace {
void check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
template<class Fn>void rejected(Fn fn){bool failed=false;try{fn();}catch(const std::exception&){failed=true;}check(failed,"Malformed UI request was accepted");}
std::string request(unsigned id,const std::string& session,const std::string& command="front_camber_up") {
    return "{\"id\":"+std::to_string(id)+",\"session\":\""+session+"\",\"generation\":\"0123456789abcdef\",\"command\":\""+command+"\"}";
}
struct Fixture {
    std::filesystem::path path;
    ~Fixture(){std::error_code e;if(path.filename().string().starts_with("vi-stance-wire-") && path.parent_path()==std::filesystem::temp_directory_path())std::filesystem::remove_all(path,e);}
};
}
int main(){
    try {
        const auto valid="{\"commands\":["+request(1,"0123456789abcdef")+","+request(2,"0123456789abcdef","save")+"]}";
        const auto parsed=parse_ui_requests(valid);
        check(parsed.size()==2 && parsed[0].generation==0x0123456789abcdefULL && parsed[1].command=="save","Valid UI command schema/64-bit epoch");
        check(parse_ui_requests("{}\n").empty() && parse_ui_requests("{\"commands\":[]}").empty(),"Empty acknowledged store");
        for(const auto& bad:std::array<std::string,9>{"",valid+"x",valid+std::string("\0",1), "{\"unknown\":[]}",
            "{\"commands\":["+request(0,"0123456789abcdef")+"]}",
            "{\"commands\":["+request(1,"wrong")+"]}",
            "{\"commands\":["+request(2,"0123456789abcdef")+","+request(1,"0123456789abcdef")+"]}",
            "{\"commands\":[{\"id\":1,\"id\":2}]}",std::string(16385,' ')}) {
            rejected([&]{(void)parse_ui_requests(bad);});
        }
        Fixture fixture{std::filesystem::temp_directory_path()/("vi-stance-wire-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))};
        const auto home=fixture.path/"bin/plugins/vi-stance";
        std::filesystem::create_directories(home/"ui");
        {std::ofstream f(home/"ui/vi_stance.luau");f<<"local address='@STANCE_ADDRESS@'\nlocal session='@STANCE_SESSION@'\n";}
        UiTransport wire;wire.start(home);
        check(wire.session().size()==16 && std::filesystem::exists(fixture.path/"bin/scripts/vi_stance.luau"),"Script/session initialization");
        UiState state;state.selected=true;state.loaded=true;state.applied=true;state.generation=0x0123456789abcdefULL;
        state.values={-50,10,20,40,-1,15,112,95,123,88};state.plate="WIRE 123";state.feedback="Saved";
        state.air.automatic=true;state.air.order=AirOrder::FrontFirst;state.air.presets[2]={true,{-25,-15,50,10,5,-20}};state.bindings[1]={66,3};state.air_capture=2;
        state.pointer={3,7,7,120,240,1920,1080,110,230,-120};state.air.parked=2;state.air_motion=3;wire.publish(state);
        const auto read=[&](unsigned offset){std::uint32_t value{};std::memcpy(&value,wire.snapshot.body.data()+offset-4,4);return value;};
        check(!(wire.snapshot.revision.load()&1) && read(4)==0x56535436 && read(8)==4 && read(12)==15,"Snapshot framing/flags");
        check(read(224)==112 && read(228)==123 && read(232)==95 && read(236)==88,"Independent wheel dimensions wire fields/order");
        check((read(256)&1) && read(260)==1 && read(280)==4 && read(284)==2 && read(376)==66 && read(380)==3,"Airfit controls/bindings wire layout mismatch");
        check(static_cast<std::int32_t>(read(344))==-25 && static_cast<std::int32_t>(read(364))==-20,"Airfit preset six-value wire mapping mismatch");
        check(read(44)==0x89abcdef && read(48)==0x01234567,"Exact 64-bit generation halves");
        check(read(432)==3 && read(436)==3,"Parked slot and actual automatic state wire mapping mismatch");
        check(read(392)==3 && read(396)==120 && read(408)==1080 && read(412)==7 && read(424)==230 && static_cast<int>(read(428))==-120,"Independent HUD pointer wire fields");
        check(static_cast<std::int32_t>(read(24))==-1,"Camber tenths wire units");
        const auto data=fixture.path/"bin/scripts/.data";std::filesystem::create_directories(data);
        unsigned writes=0;
        const auto store=[&](const std::string& json){
            const auto file=data/"vi_stance.json";{std::ofstream f(file);f<<json;}
            std::filesystem::last_write_time(file,std::filesystem::file_time_type::clock::now()+std::chrono::seconds(++writes));
        };
        store("{\"commands\":["+request(1,wire.session())+"]}");check(wire.poll().size()==1,"Matching session request delivery");
        wire.acknowledge(1);store("{\"commands\":["+request(1,wire.session())+","+request(2,wire.session())+"]}");
        const auto fresh=wire.poll();check(fresh.size()==1 && fresh[0].id==2,"Acknowledged request replay");
        wire.acknowledge(2);
        const auto old_time=std::filesystem::last_write_time(data/"vi_stance.json");
        store("{\"commands\":["+request(3,wire.session())+"]}");
        std::filesystem::last_write_time(data/"vi_stance.json",old_time);
        const auto same_time=wire.poll();check(same_time.size()==1 && same_time[0].id==3,"Same-timestamp atomic replacement lost a UI command");
        wire.acknowledge(3);
        auto other=wire.session();other[0]=other[0]=='0'?'1':'0';store("{\"commands\":["+request(3,other)+"]}");
        check(wire.poll().empty(),"Old backend session replay");
        check(!std::filesystem::exists(home/"profiles"),"UI transport touched vehicle profiles");
        std::cout<<"PASS: strict command schema, snapshot units/epoch, atomic script bootstrap, id/session replay protection; no game/GPU\n";
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}
}
