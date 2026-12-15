#include <vi_stance/visual_scale.hpp>
#include <vi_stance/profile.hpp>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstring>
namespace vi_stance { namespace {
VisualScaleStats stats{}; // Script tick only. No animation hook or registry.
bool read_memory(std::uintptr_t p,void* out,std::size_t size) noexcept {
    SIZE_T got{};return p>=0x10000 && ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(p),out,size,&got) && got==size;
}
template<class T> bool read(std::uintptr_t p,T& out) noexcept {
    return read_memory(p,&out,sizeof(out));
}
struct CollisionPart {std::uint32_t index{};std::uintptr_t bound{},shared{};float radius{},half_width{};bool change{};};
struct CollisionPlan {std::uintptr_t rig{},controller{},instance{};std::array<CollisionPart,4> parts{};};
std::uintptr_t collision_rig(const WheelCollisionNatives& n,std::uintptr_t owner) noexcept {
    __try {return n.rig?n.rig(owner):0;} __except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
bool cylinder(std::uintptr_t image,std::uintptr_t bound,float& radius,float& half_width) noexcept {
    std::uintptr_t vt{};unsigned char type{};
    return read(bound,vt) && vt==image+0x667b440 && read(bound+0x10,type) && type==8 &&
        read(bound+0x14,radius) && read(bound+0x2c,half_width) &&
        std::isfinite(radius) && std::isfinite(half_width) && radius>0.025f && radius<2 && half_width>0.005f && half_width<radius;
}
bool collision_plan(const WheelCollisionNatives& n,std::uintptr_t owner,const std::array<std::uintptr_t,4>& wheels,
                    const std::array<std::array<float,4>,4>& desired,CollisionPlan& p,unsigned wheel_total) noexcept {
    p={};p.rig=collision_rig(n,owner);
    std::uintptr_t owner_rig{},physics_owner{},refit_root{},model{},records{},mapping{},table{};unsigned char type{};std::uint16_t count{};
    if(!p.rig || !read(p.rig+0x170,p.controller) || !p.controller ||
       !read(p.controller+0x100,owner_rig) || owner_rig!=p.rig || !read(p.controller+0x108,p.instance) ||
       !read(p.rig+8,physics_owner) || !read(physics_owner+0x20,refit_root) || refit_root!=p.instance ||
       !read(p.instance+0x10,type) || type!=6 || !read(p.instance+0x9a,count) || !count || count>2048 ||
       !read(p.controller+0x168,mapping) || !mapping || !read(p.instance+0x70,table) || !table ||
       !read(p.rig+0x1a8,model) || !read(model+0x28,records) || !records)return false;
    std::array<std::array<std::uint16_t,3>,2048> map{};std::array<std::uintptr_t,2048> shapes{};
    if(!read_memory(mapping,map.data(),count*6) || !read_memory(table,shapes.data(),count*8))return false;
    for(unsigned i=0;i<wheel_total;++i) {
        std::uintptr_t wheel_owner{};std::uint16_t geometry{};
        if(!read(wheels[i]+0x1160,wheel_owner) || wheel_owner!=owner ||
           !read(wheels[i]+0x11a8,geometry) || geometry==0xffff || geometry>=4096 ||
           !valid_wheel_dimensions(desired[i]))return false;
        const float half_width=desired[i][2]*0.5f;
        if(half_width<=0.005f || desired[i][0]-half_width<0.005f)return false;
        unsigned matches{};auto& part=p.parts[i];
        for(unsigned j=0;j<count;++j)if(map[j][0]==geometry){part.index=j;++matches;}
        if(matches!=1 || !read(records+geometry*0x50+0x30,part.shared) || !part.shared)return false;
        part.bound=shapes[part.index];float shared_radius{},shared_width{};
        if(!cylinder(n.image,part.shared,shared_radius,shared_width) ||
           !cylinder(n.image,part.bound,part.radius,part.half_width))return false;
        // A private bound must belong to this physical part only, never another
        // wheel/part; shared model bounds must be cloned by the engine first.
        if(part.bound!=part.shared)for(unsigned j=0;j<count;++j)if(j!=part.index && shapes[j]==part.bound)return false;
        for(unsigned j=0;j<i;++j)if(p.parts[j].index==part.index)return false;
        part.change=std::abs(part.radius-desired[i][0])>0.000001f || std::abs(part.half_width-half_width)>0.000001f;
    }
    return true;
}
bool unique_collision(const WheelCollisionNatives& n,const CollisionPlan& p,const CollisionPart& part) noexcept {
    __try {n.make_unique(p.controller,part.index);return true;} __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool set_collision(const WheelCollisionNatives& n,const CollisionPart& part,float radius,float full_width) noexcept {
    __try {
        const float half_width=full_width*0.5f;
        *reinterpret_cast<float*>(part.bound+0x2c)=half_width;
        // Native cylinder recomputation refreshes AABB, volume and inertia.
        n.radius(part.bound,radius-half_width);return true;
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool refit_collision(const WheelCollisionNatives& n,const CollisionPlan& p) noexcept {
    __try {
        *reinterpret_cast<unsigned char*>(p.instance+0x9c)|=4;
        n.refit(p.rig,0);return true;
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool close(const std::array<float,4>& a,const std::array<float,4>& b) noexcept {
    for(unsigned i=0;i<4;++i)if(std::abs(a[i]-b[i])>0.000001f)return false;
    return true;
}
bool source_valid(const std::array<float,4>& a) noexcept {
    for(float f:a)if(!std::isfinite(f) || f<=0 || f>4)return false;
    return true;
}
bool capture_source(std::uintptr_t p,std::array<float,4>& out) noexcept {
    return read(p+0x1284,out[0]) && read(p+0x1288,out[1]) && read(p+0x128c,out[2]) && read(p+0x12a4,out[3]) && source_valid(out);
}
struct Controller {std::uintptr_t address{},table{},reference{};bool rim{},refresh{};};
bool contact_owner(std::uintptr_t component,std::uintptr_t owner,const std::array<std::uintptr_t,4>& wheels,unsigned wanted) noexcept {
    std::uintptr_t actual_owner{},wheel_list{},suspensions{};std::uint32_t count{},suspension_count{};
    if(!read(component+8,actual_owner) || (actual_owner&~std::uintptr_t{15})!=owner ||
       !read(component+0x94,count) || count!=wanted || !read(component+0x98,wheel_list) || !wheel_list ||
       !read(component+0x64,suspension_count) || !suspension_count || suspension_count>32 ||
       !read(component+0x68,suspensions) || !suspensions)return false;
    std::array<std::uintptr_t,32> runtimes{};
    for(unsigned i=0;i<suspension_count;++i) {
        if(!read(suspensions+i*8,runtimes[i]) || !read(runtimes[i],actual_owner) || actual_owner!=owner)return false;
    }
    for(unsigned i=0;i<wanted;++i) {
        std::uintptr_t wheel{},runtime{};
        if(!read(wheel_list+i*8,wheel) || wheel!=wheels[i] || !read(wheel+0x1180,runtime) ||
           std::find(runtimes.begin(),runtimes.begin()+suspension_count,runtime)==runtimes.begin()+suspension_count)return false;
    }
    return true;
}
bool controllers(std::uintptr_t base,std::uintptr_t owner,const std::array<std::uintptr_t,4>& wheels,
                 const std::array<std::array<float,4>,4>& desired,std::array<Controller,2>& found,
                 std::uintptr_t& fragment,unsigned wheel_total) noexcept {
    std::uintptr_t actual_owner{},list{};std::uint32_t count{};std::uint16_t kind{};
    if(!read(owner+0x28,fragment) || !fragment || !read(fragment+0x848,actual_owner) || actual_owner!=owner ||
       !read(fragment+0xb14,kind) || kind!=0x10 || !read(fragment+0x854,count) || count>128 ||
       !read(fragment+0x858,list) || !list)return false;
    std::array<std::uint32_t,4> ids{};
    for(unsigned i=0;i<wheel_total;++i)if(!read(wheels[i]+0x11a4,ids[i]))return false;
    unsigned mask{};
    for(unsigned i=0;i<count;++i) {
        std::uintptr_t group{};std::uint32_t n{};
        if(!read(list+i*8,group) || !read(group+0x14,n) || n>256)return false;
        for(unsigned j=0;j<n;++j) {
            std::uintptr_t p{},vt{};std::int32_t enabled{};
            if(!read(group+0x18+j*8,p) || !read(p,vt) || !read(p+0x54,enabled))return false;
            if(enabled<0 || (vt!=base+0x6514d80 && vt!=base+0x6515190))continue;
            const bool rim=vt==base+0x6515190;const unsigned slot=rim?1:0;
            if(mask&(1u<<slot))return false;
            Controller c{};c.address=p;c.rim=rim;
            std::uint32_t entries{},cached{};
            if(!read(p+0x70,c.table) || !read(c.table+4,entries) || entries!=wheel_total ||
               !read(p+0x124,cached) || cached!=wheel_total || !read(p+0x128,c.reference) || !c.reference)return false;
            unsigned seen{};
            for(unsigned k=0;k<wheel_total;++k) {
                std::uintptr_t entry{};std::uint32_t id{};unsigned char flags{};
                if(!read(c.table+8+k*8,entry) || !read(entry,id) || !read(entry+0x8c,flags) || (flags&7)!=2)return false;
                const auto it=std::find(ids.begin(),ids.end(),id);
                if(it==ids.end())return false;
                const unsigned wheel=static_cast<unsigned>(it-ids.begin());
                if(seen&(1u<<wheel))return false;
                seen|=1u<<wheel;
                std::array<float,4> live{};float reference{};
                if(!read(entry+0x20,live) || !read(c.reference+k*16+12,reference))return false;
                const float half_width=desired[wheel][rim && desired[wheel][3]>0?3:2];
                c.refresh|=std::abs(live[0]-half_width*2)>0.000001f ||
                           std::abs(reference-desired[wheel][1])>0.000001f ||
                           (rim && std::abs(live[1]-desired[wheel][1]*2)>0.000001f);
            }
            if(seen!=(1u<<wheel_total)-1u)return false;
            found[slot]=c;mask|=1u<<slot;
        }
    }
    return mask==3;
}
bool mutate(const WheelDimensionNatives& n,std::uintptr_t wheel,const std::array<float,4>& d,
            const std::array<float,4>& source) noexcept {
    __try {
        n.radii(wheel,d[0],d[1]);n.width(wheel,d[2],false);
        *reinterpret_cast<float*>(wheel+0x129c)=d[3];
        *reinterpret_cast<float*>(wheel+0x1284)=source[0];
        *reinterpret_cast<float*>(wheel+0x1288)=source[1];
        *reinterpret_cast<float*>(wheel+0x128c)=source[2];
        *reinterpret_cast<float*>(wheel+0x12a4)=source[3];
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool refresh(const WheelDimensionNatives& n,const std::array<Controller,2>& c,std::uintptr_t fragment) noexcept {
    __try {n.tires(c[0].address,fragment,true);n.rims(c[1].address,fragment,true);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool refresh_contacts(const WheelDimensionNatives& n,std::uintptr_t component) noexcept {
    // Same targeted suspension/contact invalidation used by the Mod Shop's
    // C32 rebuild. A null transform requests the current vehicle transform;
    // this is NOT a ride-height write or a teleport/ground-placement native.
    __try {n.contacts(component,0);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
}
bool resize_wheel_collisions(const WheelCollisionNatives& n,std::uintptr_t owner,
    const std::array<std::uintptr_t,4>& wheels,const std::array<std::array<float,4>,4>& desired,
    bool validate_only,bool& changed,std::string& error,bool force_refit,unsigned count) noexcept {
    changed=false;CollisionPlan p{};
    if(!n.make_unique || !n.radius || !n.refit || !collision_plan(n,owner,wheels,desired,p,count)) {
        error="Owned wheel cylinder collision unavailable";return false;
    }
    if(validate_only)return true;
    const auto initial=p;
    // Clone every affected shared shape BEFORE changing any dimension. The
    // engine owns these copies; never mutate the original model geometry.
    for(const auto& part:initial.parts)if(part.change && part.bound==part.shared)
        if(!unique_collision(n,initial,part)){error="Native wheel collision clone failed";return false;}
    if(!collision_plan(n,owner,wheels,desired,p,count) || p.rig!=initial.rig || p.controller!=initial.controller || p.instance!=initial.instance) {
        error="Wheel collision lifetime changed";return false;
    }
    for(const auto& part:p.parts)if(part.change && part.bound==part.shared){error="Shared wheel collision clone refused";return false;}
    for(unsigned i=0;i<4;++i)if(p.parts[i].change) {
        if(!set_collision(n,p.parts[i],desired[i][0],desired[i][2])) {error="Native wheel collision resize failed";return false;}
        changed=true;++stats.collision_updates;
    }
    if((changed || force_refit) && !refit_collision(n,p)){error="Native wheel collision compound refit failed";return false;}
    CollisionPlan check{};
    if(!collision_plan(n,owner,wheels,desired,check,count) || check.rig!=p.rig || check.controller!=p.controller || check.instance!=p.instance ||
       std::any_of(check.parts.begin(),check.parts.end(),[](const auto& part){return part.change;})) {
        error="Wheel collision dimensions did not match requested size";return false;
    }
    return true;
}
bool valid_wheel_dimensions(const std::array<float,4>& d) noexcept {
    for(float f:d)if(!std::isfinite(f))return false;
    return d[0]>0.05f && d[0]<2 && d[1]>0.025f && d[1]<=d[0] && d[2]>0.01f && d[2]<2 && d[3]>=0 && d[3]<2;
}
bool capture_wheel_dimensions(std::uintptr_t wheel,WheelDimensionState& s) noexcept {
    if(!read(wheel+0x1290,s.original) || !valid_wheel_dimensions(s.original) || !capture_source(wheel,s.source))return false;
    s.applied=s.original;s.applied_source=s.source;s.contact_pending=false;s.collision_refit_pending=false;return true;
}
bool wheel_dimension_target(const WheelDimensionState& s,int diameter,int width,std::array<float,4>& d,std::array<float,4>& source) noexcept {
    if(diameter<kMinWheelScalePercent || diameter>kMaxWheelDiameterPercent ||
       width<kMinWheelScalePercent || width>kMaxWheelWidthPercent ||
       !valid_wheel_dimensions(s.original) || !source_valid(s.source))return false;
    d=s.original;source=s.source;
    for(unsigned i=0;i<4;++i)d[i]*=static_cast<float>(i<2?diameter:width)/100;
    source[0]*=static_cast<float>(diameter)/100;source[1]*=static_cast<float>(diameter)/100;
    source[2]*=static_cast<float>(width)/100;source[3]*=static_cast<float>(diameter)/100;
    return valid_wheel_dimensions(d) && source_valid(source);
}
WheelDimensionNatives wheel_dimension_natives(std::uintptr_t base) noexcept {
    return {base,reinterpret_cast<void(*)(std::uintptr_t,float,float)>(base+0x5ef6f0),
        reinterpret_cast<void(*)(std::uintptr_t,float,bool)>(base+0x5ef6c0),
        reinterpret_cast<void(*)(std::uintptr_t,std::uintptr_t,bool)>(base+0xafe9c0),
        reinterpret_cast<void(*)(std::uintptr_t,std::uintptr_t,bool)>(base+0x275d10),
        reinterpret_cast<void(*)(std::uintptr_t,std::uintptr_t)>(base+0x5ed160),
        {base,reinterpret_cast<std::uintptr_t(*)(std::uintptr_t)>(base+0x4e258f0),
         reinterpret_cast<void(*)(std::uintptr_t,std::uint32_t)>(base+0x274ee0),
         reinterpret_cast<void(*)(std::uintptr_t,float)>(base+0x101e710),
         reinterpret_cast<void(*)(std::uintptr_t,std::uint32_t)>(base+0x2b3bd0)}};
}
bool initialize_wheel_dimensions(std::uintptr_t base,std::string& error) noexcept {
    struct Guard {std::uintptr_t offset;std::array<unsigned char,12> bytes;};
    constexpr Guard guards[]={
        {0x5ef6f0,{0xc5,0xf8,0x57,0xc0,0xc5,0xf8,0x2e,0xc8,0x76,0x2e,0xc5,0xf8}},
        {0x5ef6c0,{0xc5,0xfa,0x11,0x89,0x98,0x12,0x00,0x00,0x45,0x84,0xc0,0x74}},
        {0xafe9c0,{0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53}},
        {0x275d10,{0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53}},
        {0x5ed160,{0x83,0x79,0x64,0x00,0x0f,0x8e,0x76,0x54,0xb2,0xff,0x31,0xc0}},
        {0x4e258f0,{0x56,0x48,0x83,0xec,0x20,0x0f,0xb6,0x41,0x30,0x48,0x89,0xce}},
        {0x274ee0,{0x56,0x57,0x48,0x83,0xec,0x28,0x48,0x8b,0x81,0x08,0x01,0x00}},
        {0x101e710,{0x48,0x83,0xec,0x38,0x48,0x8d,0x54,0x24,0x20,0xc4,0xe2,0x79}},
        {0x2b3bd0,{0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53}},
    };
    for(const auto& guard:guards) {std::array<unsigned char,12> actual{};
        if(!read(base+guard.offset,actual) || actual!=guard.bytes){error="Native wheel dimension entry guard mismatch";return false;}}
    return true;
}
bool apply_wheel_dimensions(const WheelDimensionNatives& n,std::uintptr_t owner,std::uintptr_t component,const std::array<std::uintptr_t,4>& wheels,
    std::span<WheelDimensionState,4> states,const std::array<int,4>& diameter,const std::array<int,4>& width,std::string& error,bool defer_contacts,unsigned count) noexcept {
    ++stats.calls;
    std::array<std::array<float,4>,4> desired{},sources{},current{},live_sources{};bool changed=false,nonneutral=false,contact_pending=false,previously_scaled=false;
    for(unsigned i=0;i<count;++i) {
        std::uintptr_t actual_owner{};
        if(!read(wheels[i]+0x1160,actual_owner) || actual_owner!=owner || !read(wheels[i]+0x1290,current[i]) ||
           !valid_wheel_dimensions(current[i]) || !capture_source(wheels[i],live_sources[i]) ||
           !wheel_dimension_target(states[i],diameter[i],width[i],desired[i],sources[i])) {++stats.invalid;error="Invalid wheel dimensions/owner";return false;}
        if((!close(current[i],states[i].original) && !close(current[i],states[i].applied)) ||
           (!close(live_sources[i],states[i].source) && !close(live_sources[i],states[i].applied_source))) {
            error="Mod Shop wheel dimensions changed; rebinding required";return false;
        }
        changed|=!close(current[i],desired[i]) || !close(live_sources[i],sources[i]);
        nonneutral|=diameter[i]!=100 || width[i]!=100;
        contact_pending|=states[i].contact_pending;
        previously_scaled|=!close(states[i].applied,states[i].original);
    }
    std::uintptr_t fragment{};std::array<Controller,2> render{};
    const bool ready=controllers(n.image,owner,wheels,desired,render,fragment,count);
    if(!ready && (changed || nonneutral)){error="Waiting for native tire/rim render controllers";return false;}
    if((changed || contact_pending) && (!n.contacts || !contact_owner(component,owner,wheels,count))) {
        ++stats.invalid;error="Wheel contact/suspension ownership unavailable";return false;
    }
    const bool needs_refresh=changed || (ready && nonneutral && (render[0].refresh || render[1].refresh));
    const bool pending_refit=std::any_of(states.begin(),states.begin()+count,[](const auto& state){return state.collision_refit_pending;});
    const bool check_collision=changed || nonneutral || contact_pending || previously_scaled || pending_refit;
    bool collision_changed{};
    if(check_collision && !resize_wheel_collisions(n.collision,owner,wheels,desired,true,collision_changed,error,false,count))return false;
    for(unsigned i=0;i<count;++i)if(!close(current[i],desired[i]) || !close(live_sources[i],sources[i])) {
        states[i].contact_pending=true;
        if(!mutate(n,wheels[i],desired[i],sources[i])) {++stats.invalid;error="Native dimension setter failed";return false;}
        if(!read(wheels[i]+0x1290,states[i].applied) || !capture_source(wheels[i],states[i].applied_source) ||
           !valid_wheel_dimensions(states[i].applied) || !close(states[i].applied,desired[i])) {
            ++stats.invalid;error="Native dimension readback differs from requested dimensions";return false;
        }
        ++stats.commands;
    }
    const bool collision_ok=!check_collision || resize_wheel_collisions(n.collision,owner,wheels,desired,false,collision_changed,error,pending_refit,count);
    if(collision_changed)for(unsigned i=0;i<count;++i)states[i].contact_pending=true;
    for(unsigned i=0;i<count;++i)states[i].collision_refit_pending=!collision_ok && (collision_changed || pending_refit);
    if(!collision_ok)return false;
    for(unsigned i=0;i<count;++i){states[i].applied=desired[i];states[i].applied_source=sources[i];}
    if(!defer_contacts && !refresh_wheel_contacts(n,owner,component,wheels,states,error,count))return false;
    if(needs_refresh) {
        if(!refresh(n,render,fragment)){++stats.invalid;error="Native tire/rim mesh refresh failed";return false;}
        ++stats.scaled;stats.matched+=2;
    }
    return true;
}
bool refresh_wheel_contacts(const WheelDimensionNatives& n,std::uintptr_t owner,std::uintptr_t component,
    const std::array<std::uintptr_t,4>& wheels,std::span<WheelDimensionState,4> states,std::string& error,unsigned count) noexcept {
    const bool pending=std::any_of(states.begin(),states.begin()+count,[](const auto& state){return state.contact_pending;});
    if(!pending)return true;
    if(!n.contacts || !contact_owner(component,owner,wheels,count)) {
        ++stats.invalid;error="Wheel contact/suspension ownership unavailable";return false;
    }
    if(!refresh_contacts(n,component)){++stats.invalid;error="Native wheel contact refresh failed";return false;}
    for(unsigned i=0;i<count;++i)states[i].contact_pending=false;
    ++stats.contact_refreshes;return true;
}
bool reconcile_wheel_dimensions(const WheelDimensionState& old,WheelDimensionState& now) noexcept {
    if(!valid_wheel_dimensions(now.original) || !source_valid(now.source))return false;
    for(unsigned i=0;i<4;++i) {
        if(std::abs(now.original[i]-old.original[i])<0.000001f || std::abs(now.original[i]-old.applied[i])<0.000001f)
            now.original[i]=old.original[i];
        if(std::abs(now.source[i]-old.source[i])<0.000001f || std::abs(now.source[i]-old.applied_source[i])<0.000001f)
            now.source[i]=old.source[i];
    }
    now.contact_pending=old.contact_pending || !close(now.original,now.applied) || !close(now.source,now.applied_source);
    now.collision_refit_pending=old.collision_refit_pending;
    return valid_wheel_dimensions(now.original) && source_valid(now.source);
}
VisualScaleStats wheel_visual_stats() noexcept {return stats;}
void clear_wheel_visual_scales() noexcept {stats={};}
}
