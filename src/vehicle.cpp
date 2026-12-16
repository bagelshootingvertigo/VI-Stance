// Plate lookup adapted from VISE scarlett_runtime.cpp (MIT, letilav0/VISE).
// Geometry observations are not evidence that a field can safely be written.
#include "vi_stance/vehicle.hpp"
#include "vi_stance/visual_scale.hpp"
#include "vi_stance/geometry_math.hpp"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <stdexcept>

namespace vi_stance { namespace {
constexpr std::uintptr_t resolve_rva = 0x00d35050;
constexpr std::uintptr_t c16_rva = 0x04ec8c40;
constexpr std::uintptr_t plate_data_rva = 0x0037d880;
constexpr std::uintptr_t plate_text_rva = 0x012941f0;
constexpr std::uintptr_t c32_rva = 0x0515d910;
constexpr std::uintptr_t wheel_rva = 0x0552acc0;
constexpr std::uintptr_t height_set_rva = 0x024f1dd0;
constexpr std::uintptr_t visual_height_rva = 0x053d5cf0;

bool read_bytes(std::uintptr_t address, void* out, std::size_t count) noexcept {
    SIZE_T got{};
    return address >= 0x10000 && ReadProcessMemory(GetCurrentProcess(),
        reinterpret_cast<const void*>(address), out, count, &got) && got == count;
}
template<class T> bool read(std::uintptr_t address, T& out) noexcept {
    return read_bytes(address, &out, sizeof(out));
}
bool image_matches(std::uintptr_t base) noexcept {
    IMAGE_DOS_HEADER dos{}; IMAGE_NT_HEADERS64 nt{};
    return read(base, dos) && dos.e_magic == IMAGE_DOS_SIGNATURE && dos.e_lfanew > 0 &&
        dos.e_lfanew < 0x1000 && read(base + static_cast<std::uintptr_t>(dos.e_lfanew), nt) &&
        nt.Signature == IMAGE_NT_SIGNATURE && nt.FileHeader.Machine == IMAGE_FILE_MACHINE_AMD64 &&
        nt.OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC &&
        nt.OptionalHeader.SizeOfImage == 0x0b06d000 && nt.FileHeader.TimeDateStamp == 0x6af783d4;
}
bool guards_match(std::uintptr_t base) noexcept {
    struct Guard { std::uintptr_t rva; unsigned char bytes[12]; };
    constexpr Guard guards[] = {
        {resolve_rva, {0x56,0x48,0x83,0xec,0x20,0xe8,0x76,0x22,0x70,0xff,0x48,0x85}},
        {c16_rva, {0x89,0xc8,0x25,0x00,0x00,0x3e,0x00,0x3d,0x00,0x00,0x04,0x00}},
        {plate_data_rva, {0x48,0x83,0xe1,0xf0,0x48,0x8b,0x41,0x28,0x48,0x85,0xc0,0x74}},
        {plate_text_rva, {0x48,0x8b,0x81,0x88,0x00,0x00,0x00,0x48,0x8d,0x91,0x80,0x00}},
        {c32_rva, {0x89,0xc8,0x25,0x00,0x00,0x3e,0x00,0x3d,0x00,0x00,0x04,0x00}},
        {wheel_rva, {0x41,0x89,0xd0,0x41,0x8d,0x40,0xe2,0x83,0xf8,0x15,0x77,0x21}},
        {0x04e258a0, {0x56,0x48,0x83,0xec,0x20,0x48,0x89,0xce,0xe8,0x43,0x00,0x00}},
        // Cached slot 0 is consumed before steering/spin animation by these
        // exact-build rig functions. Camber never edits shared handling data.
        {0x05125b00, {0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x53,0x48}},
        {0x04f527c0, {0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53}},
    };
    for (const auto& guard : guards) {
        unsigned char actual[12]{};
        if (!read_bytes(base + guard.rva, actual, sizeof(actual)) ||
            std::memcmp(actual, guard.bytes, sizeof(actual)) != 0) return false;
    }
    constexpr unsigned char setter[] = {0xc5,0xfa,0x11,0x49,0x48,0xe9,0xe6,0xfc,0xd1,0x02};
    unsigned char actual_setter[sizeof(setter)]{};
    if (!read_bytes(base+height_set_rva,actual_setter,sizeof(setter)) ||
        std::memcmp(actual_setter,setter,sizeof(setter))!=0) return false;
    constexpr unsigned char visual[] = {0x56,0x48,0x83,0xec,0x40,0xc5,0xf8,0x29,0x7c,0x24,0x30,0xc5,0xf8,0x29,0x74,0x24};
    unsigned char actual_visual[sizeof(visual)]{};
    if (!read_bytes(base+visual_height_rva,actual_visual,sizeof(visual)) ||
        std::memcmp(actual_visual,visual,sizeof(visual))!=0) return false;
    std::string dimensions_error;
    return initialize_wheel_dimensions(base,dimensions_error);
}
std::uintptr_t image() noexcept {
    static std::uintptr_t cached{}; // Script tick owns access.
    if (cached && image_matches(cached)) return cached;
    for (std::uintptr_t cursor = 0x10000; cursor < 0x0000800000000000;) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (!VirtualQuery(reinterpret_cast<const void*>(cursor), &mbi, sizeof(mbi))) break;
        const auto base = reinterpret_cast<std::uintptr_t>(mbi.BaseAddress);
        if (mbi.State == MEM_COMMIT && mbi.AllocationBase == mbi.BaseAddress &&
            !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) &&
            image_matches(base) && guards_match(base)) return cached = base;
        const auto next = base + mbi.RegionSize;
        if (next <= cursor) break;
        cursor = next;
    }
    return 0;
}
struct RawObservation {
    std::uintptr_t address{};
    std::uintptr_t component{};
    std::uint64_t model{};
    char plate[9]{};
    std::uint32_t wheel_count{};
    std::uintptr_t wheels[4]{};
};
// POD-only SEH boundary: no C++ unwinding crosses an engine thunk.
bool observe_raw(std::uintptr_t base, const vise::NativeHandle* handle, RawObservation* out) noexcept {
    __try {
        const auto resolve = reinterpret_cast<std::uintptr_t (*)(const vise::NativeHandle*)>(base + resolve_rva);
        const auto c16 = reinterpret_cast<std::uintptr_t (*)(std::uint32_t)>(base + c16_rva);
        const auto plate_data = reinterpret_cast<std::uintptr_t (*)(void*)>(base + plate_data_rva);
        const auto plate_text = reinterpret_cast<const char* (*)(void*)>(base + plate_text_rva);
        const auto c32 = reinterpret_cast<std::uintptr_t (*)(std::uint32_t)>(base + c32_rva);
        const auto wheel = reinterpret_cast<std::uintptr_t (*)(void*, std::uint32_t)>(base + wheel_rva);
        out->address = resolve(handle);
        std::uintptr_t archetype{}; std::uint32_t entity{};
        if (!out->address || !read(out->address + 0x20, archetype) || !archetype ||
            !read(archetype + 0x60, out->model) || !out->model ||
            !read(out->address + 0x9c, entity) || !entity) return false;
        const auto visual = c16(entity);
        std::uintptr_t owner{};
        if (!visual || !read(visual + 8, owner) || !owner) return false;
        const auto component = c32(entity);
        out->component=component;
        if (component && !read(component + 0x94, out->wheel_count)) out->wheel_count = 0;
        const auto data = plate_data(reinterpret_cast<void*>(owner));
        const auto decoded = data ? plate_text(reinterpret_cast<void*>(data)) : nullptr;
        if (decoded) {
            if (!read_bytes(reinterpret_cast<std::uintptr_t>(decoded), out->plate, 8)) return false;
            out->plate[8] = 0;
        } else if (out->wheel_count == 2) {
            // A motorbike carries no plate: it is kept per model, under the plate BIKE.
            std::memcpy(out->plate, "BIKE", 5);
        } else return false;
        if (!component || !supported_wheel_count(out->wheel_count)) return true;
        constexpr std::uint32_t car[] = {30,31,32,33}, bike[] = {30,32};
        for (unsigned i = 0; i != out->wheel_count; ++i)
            out->wheels[i] = wheel(reinterpret_cast<void*>(component), out->wheel_count == 4 ? car[i] : bike[i]);
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
} // namespace


bool observe_vehicle(vise::NativeHandle handle, VehicleObservation& out, bool capture_wheels) noexcept {
    try {
        out = {};
        if (!handle.valid()) return false;
        const auto base = image();
        RawObservation raw{};
        if (!base || !observe_raw(base, &handle, &raw)) return false;
        out.handle = handle; out.address = raw.address; out.component=raw.component; out.model = raw.model;
        // A temporarily blank/undecodable plate is an observation failure,
        // not evidence that the tracked car has been replaced. Canonicalize
        // before any lifetime comparison, including retained cars on foot.
        out.plate = normalize_identity({raw.model,raw.plate}).plate;
        out.wheel_count = raw.wheel_count;
        constexpr std::uint32_t car[] = {30,31,32,33}, bike[] = {30,32,0,0};
        const auto* ids = raw.wheel_count==2 ? bike : car;
        for (unsigned i=0; i!=4; ++i) {
            auto& w = out.wheels[i]; w.hierarchy=ids[i]; w.address=raw.wheels[i];
            w.readable=capture_wheels && w.address && read_bytes(w.address, w.bytes.data(), w.bytes.size());
        }
        return true;
    } catch (...) { out={}; return false; }
}
bool geometry_bindings_verified() noexcept { return image()!=0; }
bool initialize_geometry_backend(std::string& error) noexcept {
    const auto base=image();
    if(!base){error="Supported game image unavailable";return false;}
    return initialize_wheel_dimensions(base,error);
}
namespace {
bool set_height(std::uintptr_t base, std::uintptr_t wheel, std::uintptr_t runtime, float value) noexcept {
    __try {
        reinterpret_cast<void(*)(std::uintptr_t,float)>(base+height_set_rva)(runtime,value);
        // A sleeping vehicle does not refresh its render rig every frame.
        // Use the game's own affine delta helper, not a guessed matrix Z write.
        std::uintptr_t info{};float authored{},secondary{};
        if(!read(runtime+8,info) || !info || !read(info+0x9c,authored) ||
            !read(runtime+0x4c,secondary) || !std::isfinite(authored+value+secondary)) return false;
        reinterpret_cast<void(*)(std::uintptr_t,float)>(base+visual_height_rva)(wheel+0xc00,authored+value+secondary);
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool set_scalar(std::uintptr_t address,float value) noexcept {
    __try { *reinterpret_cast<volatile float*>(address)=value; return true; }
    __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool set_basis(std::uintptr_t address,const WheelBasis& basis) noexcept {
    __try { std::memcpy(reinterpret_cast<void*>(address),basis.data(),sizeof(basis)); return true; }
    __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool dirty_rig(std::uintptr_t wheel) noexcept {
    // Same per-instance refresh bit set by the engine's cached-rig updater.
    __try {
        auto* flags=reinterpret_cast<volatile unsigned char*>(wheel+0x1199);
        *flags=static_cast<unsigned char>(*flags|8); return true;
    }
    __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool valid_basis(const WheelBasis& basis) noexcept {
    for (float v:basis) if (!std::isfinite(v) || std::abs(v)>5) return false;
    for (unsigned row=0;row<3;++row) {
        float length{};
        for(unsigned j=0;j<3;++j) length+=basis[row*4+j]*basis[row*4+j];
        if(length<0.0625f || length>16.0f) return false;
    }
    return true;
}
bool read_binding(const VehicleObservation& vehicle, unsigned index, WheelBinding& out) noexcept {
    out={}; out.wheel=vehicle.wheels[index].address;
    if (vehicle.wheel_count==2) {
        // Motorbike: tire size only; no suspension, track or camber binding.
        std::uintptr_t bike_owner{};
        return out.wheel && read(out.wheel+0x1160,bike_owner) && bike_owner==vehicle.address &&
            capture_wheel_dimensions(out.wheel,out.dimensions);
    }
    std::uintptr_t owner{},runtime_owner{},override_ptr{};
    std::uint32_t count{},capacity{},slot{},flags{};
    unsigned char override_flag{};
    float x{},secondary{},authored{};
    if (!out.wheel || !read(out.wheel+0x1160,owner) || owner!=vehicle.address ||
        !read(out.wheel+0x1180,out.runtime) || !out.runtime ||
        !read(out.runtime,runtime_owner) || runtime_owner!=vehicle.address ||
        !read(out.runtime+8,out.info) || !out.info ||
        !read(out.runtime+0x48,out.original_height) || !std::isfinite(out.original_height) ||
        std::abs(out.original_height)>1 || !read(out.runtime+0x4c,secondary) || !std::isfinite(secondary) ||
        !read(out.info+0x9c,authored) || !std::isfinite(authored) ||
        !read(out.wheel+0xc10,capacity) || capacity!=7 ||
        !read(out.wheel+0xc14,count) || count==0 || count>capacity ||
        !read(out.wheel+0x1010,slot) || slot>=count ||
        !read(out.wheel+0xc08,override_ptr) || !override_ptr ||
        !read(override_ptr+5,override_flag) || override_flag!=0 ||
        !read(out.wheel+0x1198,flags)) return false;
    out.root_x=out.wheel+0xc60+static_cast<std::uintptr_t>(slot)*0x90;
    if (!read(out.root_x,x) || !std::isfinite(x) || std::abs(x)>5) return false;
    out.original_x=x;
    out.applied_x=x;
    if (!read(out.root_x-0x30,out.original_basis) || !valid_basis(out.original_basis)) return false;
    out.applied_basis=out.original_basis;
    if(!capture_wheel_dimensions(out.wheel,out.dimensions))return false;
    out.left=(flags&2)!=0;
    if (out.left!=(index==0 || index==2)) return false;
    out.applied_height=out.original_height;
    return true;
}
bool validate_binding(GeometryBinding& binding,std::string& error) {
    VehicleObservation live;
    std::uint32_t mode{};
    if (!binding.bound || !observe_vehicle(binding.vehicle.handle,live) ||
        live.address!=binding.vehicle.address || live.component!=binding.vehicle.component ||
        live.model!=binding.vehicle.model || live.plate!=binding.vehicle.plate || live.wheel_count!=binding.vehicle.wheel_count) {
        error="Vehicle lifetime changed; geometry operation refused"; return false;
    }
    if (!read(live.component+0x10,mode) || (mode&1)!=0) {
        error="Native lowered-suspension mode active; VI-Stance yields"; return false;
    }
    for(unsigned i=0;i<binding.vehicle.wheel_count;++i) {
        WheelBinding now;
        if (!read_binding(live,i,now) || now.wheel!=binding.wheels[i].wheel ||
            now.runtime!=binding.wheels[i].runtime || now.info!=binding.wheels[i].info ||
            now.root_x!=binding.wheels[i].root_x ||
            // A native reset to the captured baseline may be repaired, but an
            // unrelated suspension override must not be overwritten blindly.
            (std::abs(now.original_height-binding.wheels[i].applied_height)>0.0001f &&
             std::abs(now.original_height-binding.wheels[i].original_height)>0.0001f)) {
            error="Wheel ownership, rig or suspension changed; geometry operation refused";return false;
        }
    }
    return true;
}
}
bool bind_geometry(const VehicleObservation& observation,GeometryBinding& out,std::string& error) noexcept {
    try {
        out={};
        if (!image() || !observation.component || !supported_wheel_count(observation.wheel_count)) {
            error="No supported four-wheel car or motorbike";return false;
        }
        out.vehicle=observation;
        for(unsigned i=0;i<observation.wheel_count;++i) {
            if (!read_binding(observation,i,out.wheels[i])) {error="Wheel binding could not be verified";out={};return false;}
            if (observation.wheel_count==4) for(unsigned j=0;j<i;++j) if(out.wheels[i].runtime==out.wheels[j].runtime) {
                error="Suspension runtime is shared between wheels";out={};return false;
            }
        }
        out.bound=true;
        if (!validate_binding(out,error)) {out={};return false;}
        return true;
    } catch(...) {out={};return false;}
}
static bool apply_geometry_frame(GeometryBinding& binding,Profile adjustment,const Stance* smooth,const std::array<int,2>* reference,bool continuous,std::string& error) noexcept {
    try {
        validate_profile(adjustment);
        const auto frame=smooth?*smooth:stance_of(adjustment);
        for(unsigned j=0;j<6;++j)if(!std::isfinite(frame[j]) || std::abs(frame[j])>(j%3==1?150:200)){error="Invalid continuous stance target";return false;}
        const auto base=image();
        if (!base || !validate_binding(binding,error)) return false;
        if(binding.vehicle.wheel_count==2) {
            // Motorbike: only tire diameter and width, front wheel (30) and rear wheel (32).
            if(continuous) return true;
            std::array<std::uintptr_t,4> bike_wheels{};std::array<WheelDimensionState,4> bike_states{};
            std::array<int,4> bike_diameters{100,100,100,100},bike_widths{100,100,100,100};
            for(unsigned i=0;i<2;++i) {
                bike_wheels[i]=binding.wheels[i].wheel;bike_states[i]=binding.wheels[i].dimensions;
                bike_diameters[i]=adjustment.diameter_for_wheel(i==0?0:2);bike_widths[i]=adjustment.width_for_wheel(i==0?0:2);
            }
            const bool bike_ok=apply_wheel_dimensions(wheel_dimension_natives(base),binding.vehicle.address,binding.vehicle.component,
                bike_wheels,bike_states,bike_diameters,bike_widths,error,false,2);
            for(unsigned i=0;i<2;++i)binding.wheels[i].dimensions=bike_states[i];
            return bike_ok;
        }
        std::array<float,4> target_x{},target_height{},target_shift{},current_height{};
        std::array<WheelBasis,4> target_basis{},current_basis{};
        for(unsigned i=0;i<4;++i) {
            const auto& w=binding.wheels[i];
            float current{};
            if(!read(w.root_x,current) || !std::isfinite(current)) {error="Invalid wheel translation";return false;}
            const unsigned axle=i<2?0:3;
            target_shift[i]=(w.left?-1.0f:1.0f)*static_cast<float>(frame[axle+2]/2000.0);
            target_x[i]=persistent_track_target(current,w.original_x,w.applied_width_shift,target_shift[i]);
            target_height[i]=w.original_height+static_cast<float>(frame[axle]/1000.0);
            if(reference){float secondary{};if(!read(w.runtime+0x4c,secondary) || !std::isfinite(secondary) || std::abs(secondary)>1){error="Native height offset unavailable";return false;}
                target_height[i]=airfit_height_target(w.original_height,frame[axle],(*reference)[i<2?0:1],secondary);}
            target_basis[i]=camber_target_precise(w.original_basis,w.left,frame[axle+1]);
            if(!valid_basis(target_basis[i])) {error="Physical wheel basis exceeds guarded limits";return false;}
            if(!read(w.root_x-0x30,current_basis[i]) || !valid_basis(current_basis[i]) ||
               !read(w.runtime+0x48,current_height[i])) {error="Invalid wheel basis/height";return false;}
            // Cached bind bases are static; accept only our last basis or a
            // native reset. Do not overwrite another mod's rotation/scale.
            for(unsigned j=0;j<12;++j) {
                if(std::abs(current_basis[i][j]-w.applied_basis[j])>0.00001f &&
                   std::abs(current_basis[i][j]-w.original_basis[j])>0.00001f) {
                    error="Wheel bind basis changed; geometry write refused";return false;
                }
            }
            if(!std::isfinite(target_x[i]) || std::abs(target_x[i])>5 || std::abs(target_height[i])>1) {
                error="Adjustment exceeds guarded runtime bounds";return false;
            }
        }
        std::array<std::uintptr_t,4> wheel_addresses{};
        std::array<WheelDimensionState,4> dimension_states{};
        std::array<int,4> diameters{},widths{};
        for(unsigned i=0;i<4;++i) {
            wheel_addresses[i]=binding.wheels[i].wheel;dimension_states[i]=binding.wheels[i].dimensions;
            diameters[i]=adjustment.diameter_for_wheel(i);widths[i]=adjustment.width_for_wheel(i);
        }
        const bool dimensions_ok=continuous || apply_wheel_dimensions(wheel_dimension_natives(base),binding.vehicle.address,binding.vehicle.component,
            wheel_addresses,dimension_states,diameters,widths,error,true);
        for(unsigned i=0;i<4;++i)binding.wheels[i].dimensions=dimension_states[i];
        if(!dimensions_ok)return false;
        for(unsigned i=0;i<4;++i) {
            auto& w=binding.wheels[i];
            float current_x{};
            if(!read(w.root_x,current_x)) {error="Wheel position read failed";return false;}
            bool rig_changed=false;
            if(std::abs(current_x-target_x[i])>0.0000001f) {
                if(!set_scalar(w.root_x,target_x[i])) {error="Wheel position write failed";return false;}
                w.applied_width_shift=target_shift[i];
                rig_changed=true;
            }
            w.applied_x=target_x[i];
            if(current_basis[i]!=target_basis[i]) {
                if(!set_basis(w.root_x-0x30,target_basis[i])) {error="Wheel basis write failed";return false;}
                w.applied_basis=target_basis[i];
                rig_changed=true;
            }
            if(rig_changed) {
                if(!continuous)w.dimensions.contact_pending=true;
                if(!dirty_rig(w.wheel)) {error="Wheel rig refresh failed";return false;}
            }
            if(binding.refresh_height || std::abs(current_height[i]-target_height[i])>0.0000001f) {
                if(!set_height(base,w.wheel,w.runtime,target_height[i])) {
                    float actual{};
                    if(read(w.runtime+0x48,actual) && std::isfinite(actual)) w.applied_height=actual;
                    error="Engine suspension setter failed";return false;
                }
                w.applied_height=target_height[i];
            }
        }
        binding.refresh_height=false;
        if(continuous)return true; // Native continuous rig/height updates; no spring reset per frame.
        // Refresh contacts only after physical support, track and suspension
        // changes, so the native cache observes the complete combined target.
        for(unsigned i=0;i<4;++i)dimension_states[i]=binding.wheels[i].dimensions;
        const bool contacts_ok=refresh_wheel_contacts(wheel_dimension_natives(base),binding.vehicle.address,
            binding.vehicle.component,wheel_addresses,dimension_states,error);
        for(unsigned i=0;i<4;++i)binding.wheels[i].dimensions=dimension_states[i];
        return contacts_ok;
    } catch(const std::exception& e) {error=e.what();return false;} catch(...) {return false;}
}
bool apply_geometry(GeometryBinding& b,Profile p,std::string& error) noexcept {return apply_geometry_frame(b,p,nullptr,nullptr,false,error);}
bool apply_airfit_geometry(GeometryBinding& b,Profile p,const Stance& s,std::string& error) noexcept {return apply_geometry_frame(b,p,&s,nullptr,true,error);}
bool apply_controlled_airfit_geometry(GeometryBinding& b,Profile p,const Stance& s,const std::array<int,2>& reference,bool maintain,std::string& error) noexcept {return apply_geometry_frame(b,p,&s,&reference,!maintain,error);}
bool read_suspension_sample(const GeometryBinding& binding,SuspensionSample& out) noexcept {
    if(!binding.bound || binding.vehicle.wheel_count!=4)return false;
    for(unsigned i=0;i<4;++i){
        const auto& w=binding.wheels[i];
        std::uintptr_t owner{},runtime{};
        if(!w.wheel || !w.runtime || !read(w.wheel+0x1180,runtime) || runtime!=w.runtime ||
           !read(runtime,owner) || owner!=binding.vehicle.address || !read(runtime+0x60,out[i]))return false;
        for(float v:out[i])if(!std::isfinite(v) || std::abs(v)>2.0f)return false;
    }
    return true;
}
bool capture_airfit_reference(const GeometryBinding& binding,std::array<int,2>& out,std::string& error) noexcept {
    if(!binding.bound){error="No suspension binding";return false;}
    if(binding.vehicle.wheel_count==2){error="Airfit needs a four-wheel car";return false;}
    std::array<float,4> secondary{};
    for(unsigned i=0;i<4;++i){std::uintptr_t owner{};
        if(!read(binding.wheels[i].runtime,owner) || owner!=binding.vehicle.address || !read(binding.wheels[i].runtime+0x4c,secondary[i]) || !std::isfinite(secondary[i]) || std::abs(secondary[i])>1){error="Native height reference unavailable";return false;}}
    if(std::abs(secondary[0]-secondary[1])>.001f || std::abs(secondary[2]-secondary[3])>.001f){error="Native left/right height references differ";return false;}
    out={static_cast<int>(std::lround((secondary[0]+secondary[1])*500)),static_cast<int>(std::lround((secondary[2]+secondary[3])*500))};return true;
}
bool reconcile_wheel(const WheelBinding& old,WheelBinding& now) noexcept {
    const auto close_scalar=[](float a,float b) {return std::abs(a-b)<0.00001f;};
    const auto same_basis=[&](const WheelBasis& a,const WheelBasis& b) {
        for(unsigned j=0;j<12;++j) if(!close_scalar(a[j],b[j])) return false;
        return true;
    };
    const bool same_runtime=old.runtime==now.runtime && old.info==now.info;
    const bool same_root=old.root_x==now.root_x;
    const float current_height=now.original_height;
    const bool known_height=close_scalar(current_height,old.original_height) || close_scalar(current_height,old.applied_height);
    const bool known_basis=same_basis(now.original_basis,old.original_basis) || same_basis(now.original_basis,old.applied_basis);
    if((same_runtime && !known_height) || (same_root && !known_basis)) return false;
    if(known_height) now.original_height=old.original_height;
    // now.applied_height and applied_basis remain the ACTUAL captured values
    // so the next guarded apply can reconcile a reset or carried-over offset.
    if(known_basis) now.original_basis=old.original_basis;
    if(close_scalar(now.original_x,old.original_x)) {
        now.original_x=old.original_x;now.applied_width_shift=0;
    } else if(close_scalar(now.original_x,old.applied_x) || same_root) {
        now.original_x=old.original_x;now.applied_width_shift=old.applied_width_shift;
    }
    return reconcile_wheel_dimensions(old.dimensions,now.dimensions);
}
bool recover_geometry(GeometryBinding& binding,const VehicleObservation& now,std::string& error) noexcept {
    try {
        const auto& old=binding.vehicle;
        if(!binding.bound || now.handle.lo!=old.handle.lo || now.handle.hi!=old.handle.hi ||
           now.address!=old.address || normalize_identity({now.model,now.plate})!=normalize_identity({old.model,old.plate})) {
            error="Cannot recover a replaced vehicle identity";return false;
        }
        GeometryBinding replacement;
        if(!bind_geometry(now,replacement,error)) return false;
        for(unsigned i=0;i<replacement.vehicle.wheel_count;++i) {
            if(!reconcile_wheel(binding.wheels[i],replacement.wheels[i])) {
                error="Unknown live suspension/orientation override; recovery deferred";return false;
            }
        }
        binding=std::move(replacement);
        return true;
    }catch(...) {return false;}
}
bool restore_geometry(GeometryBinding& binding,std::string& error) noexcept {
    return !binding.bound || apply_geometry(binding,{},error);
}
void write_observation(const std::filesystem::path& directory, const VehicleObservation& o) {
    std::filesystem::create_directories(directory);
    std::ofstream meta(directory/"observation.txt", std::ios::trunc);
    if (!meta) throw std::runtime_error("Cannot create diagnostic observation");
    meta << "Read-only wheel observation; no stance writes\nmodel=" << std::hex << o.model
         << "\nplate=" << o.plate << "\nhandle=" << o.handle.lo << ':' << o.handle.hi
         << "\nvehicle=" << o.address << std::dec << "\nwheel_count=" << o.wheel_count << '\n';
    for (const auto& w : o.wheels) {
        meta << "wheel_" << w.hierarchy << '=' << std::hex << w.address << std::dec << " readable=" << w.readable << '\n';
        if (!w.readable) continue;
        std::ofstream bytes(directory/("wheel_"+std::to_string(w.hierarchy)+".bin"), std::ios::binary|std::ios::trunc);
        bytes.write(reinterpret_cast<const char*>(w.bytes.data()), w.bytes.size());
        if (!bytes) throw std::runtime_error("Incomplete wheel diagnostic");
    }
    if (!meta) throw std::runtime_error("Incomplete observation metadata");
}
} // namespace vi_stance
