#include <vi_stance/visual_scale.hpp>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace vi_stance;
namespace {
void check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
void close_float(float a,float b){check(std::abs(a-b)<0.000001f,"Dimension mismatch");}
template<class T> void put(std::uintptr_t p,const T& v){std::memcpy(reinterpret_cast<void*>(p),&v,sizeof(v));}
template<class T> T get(std::uintptr_t p){T v{};std::memcpy(&v,reinterpret_cast<void*>(p),sizeof(v));return v;}
template<std::size_t N> using Buffer=std::array<std::byte,N>;
template<std::size_t N> std::uintptr_t ptr(Buffer<N>& b){return reinterpret_cast<std::uintptr_t>(b.data());}
std::array<std::uintptr_t,4> wheels{};unsigned radii_calls{},width_calls{},tire_calls{},rim_calls{};
unsigned contact_calls{};std::array<float,4> contact_radii{};
std::array<float,4> contact_support{};
std::uintptr_t collision_owner{},collision_rig_p{},collision_controller{},collision_table{};
std::array<Buffer<0x80>,4> shared_shapes{},private_shapes{};
constexpr std::array<unsigned,4> part_wheel{2,0,3,1};
unsigned clones{},shape_updates{},refits{};
bool fail_refit{};
std::uintptr_t rig_for_owner(std::uintptr_t owner){return owner==collision_owner?collision_rig_p:0;}
void unique_bound(std::uintptr_t c,std::uint32_t part) {
    check(c==collision_controller && part<4,"Bad collision clone owner/index");
    const unsigned wheel=part_wheel[part];const auto current=get<std::uintptr_t>(collision_table+part*8);
    if(current!=ptr(shared_shapes[wheel]))return;
    private_shapes[wheel]=shared_shapes[wheel];put(collision_table+part*8,ptr(private_shapes[wheel]));++clones;
}
void bound_radius(std::uintptr_t b,float inner) {
    check(std::any_of(private_shapes.begin(),private_shapes.end(),[&](auto& shape){return ptr(shape)==b;}),"Attempt to modify shared model shape");
    const float half=get<float>(b+0x2c),r=inner+half;++shape_updates;
    put(b+0x14,r);put(b+0x20,half);put(b+0x24,r);put(b+0x28,r);
    put(b+0x30,-half);put(b+0x34,-r);put(b+0x38,-r);
}
void refit(std::uintptr_t rig,std::uint32_t flags){check(rig==collision_rig_p && flags==0,"Invalid compound refit");++refits;if(fail_refit){fail_refit=false;RaiseException(0xe1234567,0,0,nullptr);}}
void contacts(std::uintptr_t,std::uintptr_t matrix) {
    check(matrix==0,"Contact refresh must use current transform");++contact_calls;
    for(unsigned i=0;i<4;++i){contact_radii[i]=get<float>(wheels[i]+0x1290);contact_support[i]=get<float>(wheels[i]+0xc58);}
}
void radii(std::uintptr_t w,float r,float rim){++radii_calls;put(w+0x1290,r);put(w+0x1294,rim);}
void width(std::uintptr_t w,float f,bool derive){check(!derive,"Rim width must preserve captured proportion");++width_calls;put(w+0x1298,f);}
void render(std::uintptr_t c,bool rim) {
    const auto table=get<std::uintptr_t>(c+0x70),reference=get<std::uintptr_t>(c+0x128);
    for(unsigned j=0;j<4;++j) {
        const auto e=get<std::uintptr_t>(table+8+j*8);const auto id=get<std::uint32_t>(e);
        for(auto w:wheels)if(get<std::uint32_t>(w+0x11a4)==id){
            const auto d=get<std::array<float,4>>(w+0x1290);
            put(reference+j*16+12,d[1]);
            put(e+0x20,std::array<float,4>{d[rim?3:2]*2,d[1]*2,d[1]*2,d[rim?3:2]*2});
        }
    }
}
void tires(std::uintptr_t c,std::uintptr_t,bool recalc){check(recalc,"Tire refresh omitted bounds");++tire_calls;render(c,false);}
void rims(std::uintptr_t c,std::uintptr_t,bool recalc){check(recalc,"Rim refresh omitted bounds");++rim_calls;render(c,true);}
}
int main(){try{
    Buffer<0x100> owner{};Buffer<0xc00> fragment{};std::array<Buffer<0x1400>,4> wheel_bytes{};
    Buffer<0xa0> component{};Buffer<32> wheel_list{},runtime_list{};std::array<Buffer<0xa0>,4> runtimes{};
    Buffer<0x240> physics_rig{};Buffer<0x180> physics_controller{};Buffer<0x100> physics_instance{},physics_model{};
    Buffer<0x30> physics_owner{};
    Buffer<0x280> records{};Buffer<24> mapping{};Buffer<32> bound_table{};
    Buffer<16> groups{};std::array<Buffer<0x30>,2> group{};std::array<Buffer<0x240>,2> controller{};
    std::array<Buffer<0x30>,2> table{};std::array<Buffer<0x40>,2> reference{};
    std::array<std::array<Buffer<0x90>,4>,2> entry{};
    const auto owner_p=ptr(owner),fragment_p=ptr(fragment),component_p=ptr(component);constexpr std::uintptr_t image=0x10000000;
    collision_owner=owner_p;collision_rig_p=ptr(physics_rig);collision_controller=ptr(physics_controller);collision_table=ptr(bound_table);
    put(collision_rig_p+8,ptr(physics_owner));put(ptr(physics_owner)+0x20,ptr(physics_instance));
    put(collision_rig_p+0x170,collision_controller);put(collision_rig_p+0x1a8,ptr(physics_model));put(ptr(physics_model)+0x28,ptr(records));
    put(collision_controller+0x100,collision_rig_p);put(collision_controller+0x108,ptr(physics_instance));put(collision_controller+0x168,ptr(mapping));
    put(ptr(physics_instance)+0x10,std::uint8_t{6});put(ptr(physics_instance)+0x9a,std::uint16_t{4});put(ptr(physics_instance)+0x70,collision_table);
    for(unsigned part=0;part<4;++part){const unsigned wheel=part_wheel[part];const auto shape=ptr(shared_shapes[wheel]);
        put(ptr(mapping)+part*6,std::uint16_t{static_cast<std::uint16_t>(wheel*2+1)});
        put(ptr(records)+(wheel*2+1)*0x50+0x30,shape);put(collision_table+part*8,shape);
        put(shape,image+0x667b440);put(shape+0x10,std::uint8_t{8});put(shape+0x14,0.433f);put(shape+0x2c,0.325f*0.5f);
    }
    const auto shared_original=shared_shapes;
    put(component_p+8,owner_p);put(component_p+0x94,std::uint32_t{4});put(component_p+0x98,ptr(wheel_list));
    put(component_p+0x64,std::uint32_t{4});put(component_p+0x68,ptr(runtime_list));
    put(owner_p+0x28,fragment_p);put(fragment_p+0x848,owner_p);put(fragment_p+0xb14,std::uint16_t{16});
    put(fragment_p+0x854,std::uint32_t{2});put(fragment_p+0x858,ptr(groups));
    std::array<WheelDimensionState,4> state{};
    for(unsigned i=0;i<4;++i){
        wheels[i]=ptr(wheel_bytes[i]);put(wheels[i]+0x1160,owner_p);put(wheels[i]+0x11a4,std::uint32_t{100+i});
        put(wheels[i]+0x11a8,static_cast<std::uint16_t>(i*2+1));put(wheels[i]+0xc58,1.0f);
        put(ptr(wheel_list)+i*8,wheels[i]);put(ptr(runtime_list)+i*8,ptr(runtimes[i]));
        put(wheels[i]+0x1180,ptr(runtimes[i]));put(ptr(runtimes[i]),owner_p);put(ptr(runtimes[i])+0x48,0.07f);
        put(wheels[i]+0x1290,std::array<float,4>{0.433f,0.2367f,0.325f,0.3f});
        put(wheels[i]+0x1284,0.433f);put(wheels[i]+0x1288,0.2367f);put(wheels[i]+0x128c,0.325f);put(wheels[i]+0x12a4,0.845357f);
        check(capture_wheel_dimensions(wheels[i],state[i]),"Capture failed");
    }
    for(unsigned j=0;j<2;++j){
        put(ptr(groups)+j*8,ptr(group[j]));put(ptr(group[j])+0x14,std::uint32_t{1});put(ptr(group[j])+0x18,ptr(controller[j]));
        put(ptr(controller[j]),image+(j?0x6515190:0x6514d80));put(ptr(controller[j])+0x54,std::int32_t{1});
        put(ptr(controller[j])+0x70,ptr(table[j]));put(ptr(controller[j])+0x124,std::uint32_t{4});put(ptr(controller[j])+0x128,ptr(reference[j]));
        put(ptr(table[j])+4,std::uint32_t{4});
        for(unsigned k=0;k<4;++k){put(ptr(table[j])+8+k*8,ptr(entry[j][k]));put(ptr(entry[j][k]),std::uint32_t{100+k});put(ptr(entry[j][k])+0x8c,std::uint8_t{2});}
    }
    WheelDimensionNatives natives{image,radii,width,tires,rims,contacts,{image,rig_for_owner,unique_bound,bound_radius,refit}};std::string error;
    const auto baseline=state;
    const std::array<int,4> diameter{120,120,100,100},thickness{135,135,100,100},neutral{100,100,100,100};
    check(apply_wheel_dimensions(natives,owner_p,component_p,wheels,state,diameter,thickness,error),error.c_str());
    close_float(get<float>(wheels[0]+0x1290),0.433f*1.2f);close_float(get<float>(wheels[0]+0x1294),0.2367f*1.2f);
    close_float(get<float>(wheels[0]+0x1298),0.325f*1.35f);close_float(get<float>(wheels[0]+0x129c),0.3f*1.35f);
    check(get<std::array<float,4>>(wheels[2]+0x1290)==baseline[2].original,"Front settings leaked to rear");
    check(radii_calls==2 && width_calls==2 && tire_calls==1 && rim_calls==1,"Native setter/renderer routing failed");
    check(contact_calls==1,"New wheel radius did not rebuild contact cache");
    check(clones==2 && shape_updates==2 && refits==1,"Real cylinder collision was not updated independently of suspension basis");
    close_float(get<float>(ptr(private_shapes[0])+0x14),0.433f*1.2f);close_float(get<float>(ptr(private_shapes[0])+0x2c),0.325f*1.35f*0.5f);
    check(shared_shapes==shared_original,"Shared model collision was modified");
    close_float(contact_radii[0],0.433f*1.2f);close_float(contact_radii[2],0.433f);
    auto shop_change=state[0];shop_change.original=state[0].applied;shop_change.source=state[0].applied_source;
    shop_change.original[2]=shop_change.original[3]=0.35f;shop_change.source[2]=0.35f;
    check(reconcile_wheel_dimensions(state[0],shop_change),"Partial Mod Shop update rejected");
    close_float(shop_change.original[0],baseline[0].original[0]);close_float(shop_change.original[1],baseline[0].original[1]);
    close_float(shop_change.original[2],0.35f);close_float(shop_change.source[3],baseline[0].source[3]);
    for(unsigned i=0;i<1000;++i)check(apply_wheel_dimensions(natives,owner_p,component_p,wheels,state,diameter,thickness,error),error.c_str());
    check(radii_calls==2 && tire_calls==1 && contact_calls==1 && clones==2 && shape_updates==2 && refits==1,"Repeated application accumulated/refreshed unnecessarily");
    // A native mesh rebuild must be repaired even if physical dimensions persist.
    put(ptr(entry[1][0])+0x24,0.2367f*2);
    check(apply_wheel_dimensions(natives,owner_p,component_p,wheels,state,diameter,thickness,error),error.c_str());
    check(radii_calls==2 && tire_calls==2 && rim_calls==2,"Render cache reset not repaired");
    check(contact_calls==1,"Visual-only reset rebuilt physics unnecessarily");
    // Foreign render ownership must refuse ALL writes, not leave physics-only resizing.
    put(ptr(entry[0][0]),std::uint32_t{999});const auto before=radii_calls;
    check(!apply_wheel_dimensions(natives,owner_p,component_p,wheels,state,neutral,neutral,error),"Foreign wheel mesh accepted");
    check(radii_calls==before,"Partial writes occurred before renderer validation");put(ptr(entry[0][0]),std::uint32_t{100});
    put(component_p+8,owner_p+16);
    check(!apply_wheel_dimensions(natives,owner_p,component_p,wheels,state,neutral,neutral,error),"Foreign suspension component accepted");
    check(radii_calls==before && contact_calls==1,"Contact ownership validation performed partial writes");put(component_p+8,owner_p);
    collision_owner=owner_p+16;
    check(!apply_wheel_dimensions(natives,owner_p,component_p,wheels,state,neutral,neutral,error),"Foreign collision owner accepted");
    check(radii_calls==before && shared_shapes==shared_original,"Foreign collision caused partial writes");collision_owner=owner_p;
    const auto mapped_geometry=get<std::uint16_t>(ptr(mapping)+6);put(ptr(mapping)+6,std::uint16_t{5});
    check(!apply_wheel_dimensions(natives,owner_p,component_p,wheels,state,neutral,neutral,error),"Ambiguous collision mapping accepted");
    check(radii_calls==before,"Collision mapping rejection performed size writes");put(ptr(mapping)+6,mapped_geometry);
    check(apply_wheel_dimensions(natives,owner_p,component_p,wheels,state,neutral,neutral,error),error.c_str());
    for(unsigned i=0;i<4;++i){check(get<std::array<float,4>>(wheels[i]+0x1290)==baseline[i].original,"RESET lost captured Mod Shop dimensions");close_float(get<float>(wheels[i]+0x12a4),baseline[i].source[3]);}
    check(contact_calls==2,"RESET left resized contact geometry");
    for(unsigned i=0;i<4;++i){close_float(contact_radii[i],baseline[i].original[0]);close_float(get<float>(ptr(runtimes[i])+0x48),0.07f);}
    const auto contact_count=contact_calls;
    check(apply_wheel_dimensions(natives,owner_p,component_p,wheels,state,diameter,thickness,error,true),error.c_str());
    check(contact_calls==contact_count && state[0].contact_pending,"Deferred contacts refreshed before support update");
    for(auto wheel:wheels)put(wheel+0xc58,1.0f);
    check(refresh_wheel_contacts(natives,owner_p,component_p,wheels,state,error),error.c_str());
    check(contact_calls==contact_count+1 && !state[0].contact_pending,"Deferred contact flush missing");
    close_float(contact_support[0],1.0f);close_float(contact_support[2],1.0f);
    close_float(get<float>(ptr(private_shapes[0])+0x14),contact_radii[0]);
    check(refresh_wheel_contacts(natives,owner_p,component_p,wheels,state,error),error.c_str());
    check(contact_calls==contact_count+1,"Deferred contact flush repeated unnecessarily");
    check(apply_wheel_dimensions(natives,owner_p,component_p,wheels,state,neutral,neutral,error,true),error.c_str());
    for(auto wheel:wheels)put(wheel+0xc58,1.0f);
    check(refresh_wheel_contacts(natives,owner_p,component_p,wheels,state,error),error.c_str());
    close_float(contact_support[0],1);close_float(contact_radii[0],baseline[0].original[0]);
    close_float(get<float>(ptr(private_shapes[0])+0x14),baseline[0].original[0]);
    close_float(get<float>(ptr(private_shapes[0])+0x2c),baseline[0].original[2]*0.5f);
    check(shared_shapes==shared_original,"RESET changed the shared model");
    check(apply_wheel_dimensions(natives,owner_p,component_p,wheels,state,diameter,thickness,error),error.c_str());
    const auto parameters_before=radii_calls,mesh_before=tire_calls,contact_before=contact_calls,refit_before=refits;
    put(ptr(private_shapes[0])+0x14,baseline[0].original[0]);fail_refit=true;
    check(!apply_wheel_dimensions(natives,owner_p,component_p,wheels,state,diameter,thickness,error),"Native refit fault was ignored");
    check(state[0].collision_refit_pending && state[0].contact_pending && contact_calls==contact_before,"Failed refit lost pending work");
    check(apply_wheel_dimensions(natives,owner_p,component_p,wheels,state,diameter,thickness,error),error.c_str());
    check(refits==refit_before+2 && contact_calls==contact_before+1 && !state[0].collision_refit_pending,"Native refit was not retried once");
    check(radii_calls==parameters_before && tire_calls==mesh_before,"Collision-only repair rewrote unrelated parameter/render caches");
    close_float(contact_support[0],1);close_float(get<float>(ptr(private_shapes[0])+0x14),contact_radii[0]);
    check(shared_shapes==shared_original,"Collision repair changed shared model geometry");
    std::array<float,4> d{},s{};check(!wheel_dimension_target(state[0],121,100,d,s),"Invalid percentage accepted");
    check(wheel_dimension_target(state[0],120,150,d,s),"Diameter cap accidentally restricted wheel width");
    auto invalid=state[0];invalid.original[0]=std::numeric_limits<float>::quiet_NaN();check(!wheel_dimension_target(invalid,100,100,d,s),"NaN accepted");
    auto carried=state[0];carried.original=baseline[0].original;check(reconcile_wheel_dimensions(baseline[0],carried),"Lifetime recovery failed");
    // Motorbike: the same world with two wheels (front = wheel 2, rear = wheel 0, as collision parts 0 and 1).
    check(apply_wheel_dimensions(natives,owner_p,component_p,wheels,state,neutral,neutral,error),error.c_str());
    put(component_p+0x94,std::uint32_t{2});put(component_p+0x64,std::uint32_t{2});
    put(ptr(wheel_list),wheels[2]);put(ptr(wheel_list)+8,wheels[0]);put(ptr(runtime_list),ptr(runtimes[2]));put(ptr(runtime_list)+8,ptr(runtimes[0]));
    put(ptr(physics_instance)+0x9a,std::uint16_t{2});
    for(unsigned j=0;j<2;++j){put(ptr(controller[j])+0x124,std::uint32_t{2});put(ptr(table[j])+4,std::uint32_t{2});
        put(ptr(entry[j][0]),std::uint32_t{102});put(ptr(entry[j][1]),std::uint32_t{100});}
    const std::array<std::uintptr_t,4> bike{wheels[2],wheels[0],0,0};
    std::array<WheelDimensionState,4> bike_state{};
    check(capture_wheel_dimensions(bike[0],bike_state[0]) && capture_wheel_dimensions(bike[1],bike_state[1]),"Motorbike capture failed");
    const auto untouched=get<std::array<float,4>>(wheels[1]+0x1290);
    const std::array<int,4> bike_diameter{110,100,100,100},bike_width{130,90,100,100};
    check(!apply_wheel_dimensions(natives,owner_p,component_p,bike,bike_state,bike_diameter,bike_width,error),"Two wheels accepted as a four-wheel car");
    check(apply_wheel_dimensions(natives,owner_p,component_p,bike,bike_state,bike_diameter,bike_width,error,false,2),error.c_str());
    const auto front=get<std::array<float,4>>(bike[0]+0x1290),rear=get<std::array<float,4>>(bike[1]+0x1290);
    close_float(front[0],bike_state[0].original[0]*1.1f);close_float(front[2],bike_state[0].original[2]*1.3f);
    close_float(rear[0],bike_state[1].original[0]);close_float(rear[2],bike_state[1].original[2]*0.9f);
    check(get<std::array<float,4>>(wheels[1]+0x1290)==untouched,"Motorbike change reached a wheel outside the bike");
    close_float(get<float>(ptr(private_shapes[2])+0x2c),front[2]*0.5f);close_float(get<float>(ptr(private_shapes[0])+0x2c),rear[2]*0.5f);
    check(apply_wheel_dimensions(natives,owner_p,component_p,bike,bike_state,neutral,neutral,error,false,2),error.c_str());
    check(get<std::array<float,4>>(bike[0]+0x1290)==bike_state[0].original && get<std::array<float,4>>(bike[1]+0x1290)==bike_state[1].original,"Motorbike RESET lost the original size");
    check(shared_shapes==shared_original,"Motorbike change touched the shared model");
    std::cout<<"PASS native dimension ABI routing, independent axles, mesh reset recovery, ownership refusal, 1000-tick idempotence, RESET and two-wheel motorbikes (CPU simulation, not game validation)\n";
}catch(const std::exception& e){std::cerr<<e.what();return 1;}}
