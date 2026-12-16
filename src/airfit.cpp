#include <vi_stance/airfit.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace vi_stance {
Stance stance_of(const Profile& p) noexcept {return {double(p.front_height_mm),double(p.front_camber_tenths),double(p.front_track_width_mm),double(p.rear_height_mm),double(p.rear_camber_tenths),double(p.rear_track_width_mm)};}
Profile with_stance(Profile p,const Stance& s) noexcept {
    int* fields[]={&p.front_height_mm,&p.front_camber_tenths,&p.front_track_width_mm,&p.rear_height_mm,&p.rear_camber_tenths,&p.rear_track_width_mm};
    for(unsigned i=0;i<6;++i)*fields[i]=std::isfinite(s[i])?static_cast<int>(std::lround(std::clamp(s[i],i%3==1?-150.0:-200.0,i%3==1?150.0:200.0))):0;
    return p;
}
void validate_airfit(const AirConfig& c) {
    if(c.duration_ms<250 || c.duration_ms>10000 || c.moving<0 || c.moving>2 || c.stopped<0 || c.stopped>2 || c.parked<-1 || c.parked>2 || int(c.order)<0 || int(c.order)>2)throw std::invalid_argument("Invalid Airfit settings");
    for(const auto& p:c.presets)for(unsigned i=0;i<6;++i)if(!std::isfinite(p.values[i]) || std::abs(p.values[i])>(i%3==1?150:200))throw std::invalid_argument("Airfit preset outside stance bounds");
    for(int reference:c.native_reference_mm)if(reference<-1000 || reference>1000)throw std::invalid_argument("Invalid native height reference");
}
void validate_air_bindings(const AirBindings& binds) {
    for(unsigned i=0;i<3;++i){const auto& b=binds[i];
        if(b.key<0 || b.key>254 || b.modifiers<0 || b.modifiers>7 || (!b.key && b.modifiers) || (b.key && (b.key<8 || b.key==0x75 || b.key==0x10 || b.key==0x11 || b.key==0x12 || (b.key>=0xa0 && b.key<=0xa5))))throw std::invalid_argument("Invalid or reserved preset key");
        for(unsigned j=0;j<i;++j)if(b.key && b==binds[j])throw std::invalid_argument("Preset keys must be different");
    }
}
void AirTransition::reset(const Stance& s) noexcept {from_=target_=current_=s;time_=0;active_=false;}
void AirTransition::start(const Stance& current,const Stance& target,int ms,AirOrder order) noexcept {
    from_=current_=current;target_=target;time_=0;duration_=std::clamp(ms,250,10000)/1000.0;order_=order;front_=rear_=false;
    for(unsigned i=0;i<3;++i){front_|=std::abs(from_[i]-target_[i])>1e-8;rear_|=std::abs(from_[i+3]-target_[i+3])>1e-8;}
    active_=front_ || rear_;if(!active_)current_=target_;
}
double AirTransition::progress() const noexcept {return active_?std::clamp(time_/duration_,0.0,1.0):1;}
bool AirTransition::advance(double dt) noexcept {
    if(!active_ || !std::isfinite(dt) || dt<=0)return false;
    time_=std::min(duration_,time_+std::min(dt,0.1));const double t=time_/duration_;
    for(unsigned i=0;i<6;++i){double u=t;
        if(front_ && rear_ && order_!=AirOrder::AllFour){const bool first=(i<3)==(order_==AirOrder::FrontFirst);u=std::clamp(t*2-(first?0:1),0.0,1.0);}
        const double ease=u*u*u*(10+u*(-15+6*u));current_[i]=from_[i]+(target_[i]-from_[i])*ease;
    }
    if(time_>=duration_){active_=false;current_=target_;}return true;
}
std::optional<AirMotion> AirAutomatic::update(double speed,double dt,bool engine_running) noexcept {
    if(!std::isfinite(dt) || dt<0 || (engine_running && (!std::isfinite(speed) || speed<0)))return {};
    // First observation is a spawn, not an ignition event. Count only time
    // after the first changed sample, and discard short off/on glitches.
    if(!engine_running_)engine_running_=engine_running;
    const bool engine_changed=engine_running!=*engine_running_;
    if(engine_changed){
        if(!engine_delay_){engine_delay_=0.5;return {};}
        *engine_delay_-=dt;
        if(*engine_delay_>1e-9)return {};
        engine_running_=engine_running;
    }
    const bool keep_manual=engine_changed && manual_during_delay_;
    engine_delay_.reset();manual_during_delay_=false;
    AirMotion next=state_;
    if(!engine_running){next=AirMotion::Parked;stopped_time_=0;}
    // Restart must leave Parked even inside the normal speed dead band.
    else if(state_==AirMotion::Parked){next=speed>2.0/3.6?AirMotion::Moving:AirMotion::Stopped;stopped_time_=0;}
    else if(speed>2.0/3.6){next=AirMotion::Moving;stopped_time_=0;}
    else if(speed<0.5/3.6){stopped_time_+=std::min(dt,0.1);if(stopped_time_>=2.0)next=AirMotion::Stopped;}
    else stopped_time_=0;
    if(next==state_)return {};
    const auto previous=state_;state_=next;
    if(!keep_manual && (engine_changed || previous!=AirMotion::Unknown))manual_=false;
    return manual_?std::optional<AirMotion>{}:next;
}
}
