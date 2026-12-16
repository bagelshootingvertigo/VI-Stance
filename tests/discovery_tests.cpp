#include "vi_stance/discovery.hpp"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <vise_natives.hpp>
#include <iostream>
#include <stdexcept>
#include <fstream>
namespace {
std::vector<std::uint64_t> managed;
std::uintptr_t output_address{};bool available=true,abi_seen{};
void check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
vise_status_t VISE_CALL capability(void*,vise_str_view_t,int32_t* yes){*yes=1;return VISE_OK;}
vise_status_t VISE_CALL invoke(void*,std::uint64_t hash,vise_native_ctx_v1* ctx){
    if(hash!=vise::natives::PED::GET_PED_NEARBY_VEHICLES || !available)return VISE_ERR_UNAVAILABLE;
    abi_seen=ctx->arg_count==3 && ctx->args[0]==999 && ctx->args[1]==0 && ctx->args[2]!=0;
    if(!abi_seen)return VISE_ERR_INVALID_ARG;
    auto* out=reinterpret_cast<std::uint64_t*>(ctx->args[2]);out[0]=output_address;return VISE_OK;
}
struct Temp {
    std::filesystem::path path=std::filesystem::temp_directory_path()/("vi-stance-discovery-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
    ~Temp(){std::error_code e;const auto parent=std::filesystem::weakly_canonical(path.parent_path(),e);if(!e && parent==std::filesystem::weakly_canonical(std::filesystem::temp_directory_path()) && path.filename().string().starts_with("vi-stance-discovery-"))std::filesystem::remove_all(path,e);}
};
}
int main(){try{
    vise_host_api_v1 host{};host.size=sizeof(host);host.abi_major=VISE_ABI_MAJOR;host.abi_minor=VISE_ABI_MINOR;host.invoke_native=invoke;host.query_capability=capability;
    managed.assign(5+6*2,0);managed[2]=6;
    const std::array<vise::NativeHandle,6> handles={vise::NativeHandle{1,2},{1,2},{},{~0ULL,2},{3,0xffffffffULL},{4,5}};
    for(unsigned i=0;i<handles.size();++i){managed[5+i*2]=handles[i].lo;managed[6+i*2]=handles[i].hi;}
    output_address=reinterpret_cast<std::uintptr_t>(managed.data());
    bool ready=false;const auto list=vi_stance::nearby_vehicle_handles(&host,{999,0},&ready);
    check(abi_seen && ready,"Nearby native did not receive the verified three-cell ABI");
    check(list.size()==2 && list[0].lo==1 && list[1].lo==4,"Managed handles were not copied/deduplicated/sanitized");
    managed[5]=77;check(list[0].lo==1,"Discovery retained borrowed game-array memory");
    managed[2]=513;check(vi_stance::nearby_vehicle_handles(&host,{999,0},&ready).empty() && !ready,"Oversized managed array accepted");
    managed[2]=0;check(vi_stance::nearby_vehicle_handles(&host,{999,0},&ready).empty() && ready,"Empty managed array fabricated a vehicle or looked unavailable");
    output_address=1;check(vi_stance::nearby_vehicle_handles(&host,{999,0}).empty(),"Bad array pointer was dereferenced");
    available=false;check(vi_stance::nearby_vehicle_handles(&host,{999,0}).empty(),"Unavailable native fabricated candidates");
    check(vi_stance::nearby_vehicle_handles(&host,{}).empty(),"Invalid player handle was queried");
    Temp temp;const auto profiles=temp.path/"profiles",air=temp.path/"airlift";
    const std::array<std::filesystem::path,5> roots={profiles,air/"vehicles",air/"presets/1",air/"presets/2",air/"presets/3"};
    auto index=vi_stance::read_saved_vehicle_index(roots);check(index.keys.empty() && !std::filesystem::exists(temp.path),"Indexing an empty save directory created files");
    vi_stance::ProfileStore(profiles).save({123,"CAR"},{});
    vi_stance::ProfileStore(air/"presets/1").save({456,"AIR"},{});
    vi_stance::ProfileStore(air/"presets/2").save({456,"AIR"},{});
    {std::ofstream f(profiles/"not-a-profile.ini");f<<"schema=4\n";}
    {std::ofstream f(air/"bindings.ini");f<<"schema=1\n";}
    index=vi_stance::read_saved_vehicle_index(roots);
    check(index.models.size()==2 && index.keys.size()==2 && index.models.contains(123) && index.models.contains(456),"Index failed to include base/Airfit-only identities or duplicate directories");
    std::cout<<"PASS: verified nearby ABI, bounded managed-array reads, copied/sane handles, saved-model/key index; no game/GPU\n";
}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
