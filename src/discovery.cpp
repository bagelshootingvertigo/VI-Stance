// Managed nearby-array layout adapted from official VISE scarlett_runtime.cpp
// (MIT, letilav0/VISE; upstream credits ACDevkit/Kerosene). No raw world-pool walk.
#include "vi_stance/discovery.hpp"
#include <vise_game.hpp>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <charconv>
#include <limits>
#include <stdexcept>
namespace vi_stance {
SavedVehicleIndex read_saved_vehicle_index(std::span<const std::filesystem::path> directories){
    SavedVehicleIndex index;
    for(const auto& folder:directories){
        std::error_code e;const auto status=std::filesystem::symlink_status(folder,e);
        if(e==std::errc::no_such_file_or_directory || (!e && !std::filesystem::exists(status)))continue;
        if(e || !std::filesystem::is_directory(status))throw std::runtime_error("Saved-vehicle discovery directory unavailable");
        for(const auto& entry:std::filesystem::directory_iterator(folder)){
            if(!entry.is_regular_file() || entry.is_symlink() || entry.path().extension()!=".ini")continue;
            const auto key=entry.path().filename().string();
            if(key.size()<24 || key.size()>38 || key.substr(16,2)!="__" || (key.size()-22)%2)continue;
            const auto plate=std::string_view(key).substr(18,key.size()-22);
            if(plate.find_first_not_of("0123456789abcdef")!=std::string_view::npos)continue;
            std::uint64_t model{};const auto [end,error]=std::from_chars(key.data(),key.data()+16,model,16);
            if(error!=std::errc{} || end!=key.data()+16 || !model)continue;
            index.models.insert(model);index.keys.insert(key);
        }
    }return index;
}
bool sane_discovery_handle(vise::NativeHandle h) noexcept {
    return h.valid() && h.lo!=~0ULL && h.hi!=~0ULL &&
        static_cast<std::uint32_t>(h.lo)!=0xffffffffu && static_cast<std::uint32_t>(h.lo>>32)!=0xffffffffu &&
        static_cast<std::uint32_t>(h.hi)!=0xffffffffu && static_cast<std::uint32_t>(h.hi>>32)!=0xffffffffu;
}
std::vector<vise::NativeHandle> nearby_vehicle_handles(const vise_host_api_v1* host,vise::NativeHandle ped,bool* query_ready) noexcept {
    if(query_ready)*query_ready=false;
    try {
        if(!sane_discovery_handle(ped))return {};
        const vise::game::NativeInvoker inv(host);alignas(16) std::uint64_t out[8]{};
        // Verified GTA VI ABI: Ped = two cells, output scrArray** = one cell.
        if(!inv.invoke_void(vise::natives::PED::GET_PED_NEARBY_VEHICLES,ped,static_cast<void*>(out)))return {};
        const auto address=static_cast<std::uintptr_t>(out[0]);
        const auto read=[](std::uintptr_t p,void* data,std::size_t n){SIZE_T got{};return p>=0x10000 && n<=8192 && p<=std::numeric_limits<std::uintptr_t>::max()-n && ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(p),data,n,&got) && got==n;};
        std::array<std::uint64_t,5> header{};if(!read(address,header.data(),sizeof(header)))return {};
        const auto count=header[2];if(count>512)return {};if(!count){if(query_ready)*query_ready=true;return {};}
        static_assert(sizeof(vise::NativeHandle)==16);
        std::vector<vise::NativeHandle> raw(static_cast<std::size_t>(count));
        if(!read(address+0x28,raw.data(),raw.size()*sizeof(raw[0])))return {};
        std::vector<vise::NativeHandle> result;result.reserve(raw.size());
        for(const auto h:raw)if(sane_discovery_handle(h) && std::none_of(result.begin(),result.end(),[&](auto old){return vise::game::handles_equal(old,h);}))result.push_back(h);
        if(query_ready)*query_ready=true;return result;
    }catch(...){return {};}
}
}
