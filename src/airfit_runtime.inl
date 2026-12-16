// Included inside plugin.cpp's anonymous namespace; all vehicle writes stay on
// script ticks. No game inputs or geometry calls from render callbacks.
void ensure_airfit(AirVehicle& air,const Profile& profile,const VehicleIdentity& identity) {
    if(air.loaded)return;
    if(g.air_store)air.config=g.air_store->load(identity);
    air.transition.reset(stance_of(profile));air.loaded=true;
}
Stance current_air_stance() {return g.air.transition.active()?g.air.transition.current():stance_of(g.pending);}
Profile current_air_profile() {return with_stance(g.pending,current_air_stance());}
bool air_height_owned(const AirVehicle& air) {
    return air.loaded && air.config.reference_set && std::any_of(air.config.presets.begin(),air.config.presets.end(),[](const auto& preset){return preset.saved;});
}
void ensure_air_reference(AirVehicle& air,const GeometryBinding& geometry) {
    if(air.config.reference_set)return;std::string error;std::array<int,2> reference{};
    if(!capture_airfit_reference(geometry,reference,error))throw std::runtime_error(error);
    air.config.native_reference_mm=reference;air.config.reference_set=true;
}
bool apply_air_frame(const AirVehicle& air,GeometryBinding& geometry,Profile profile,const Stance& frame,bool maintain,std::string& error) {
    if(air_height_owned(air))return apply_controlled_airfit_geometry(geometry,profile,frame,air.config.native_reference_mm,maintain,error);
    return maintain?apply_geometry(geometry,profile,error):apply_airfit_geometry(geometry,profile,frame,error);
}
void start_air_preset(AirVehicle& air,Profile& profile,const VehicleObservation& observation,int slot,bool manual) {
    if(slot<0 || slot>2 || !air.config.presets[slot].saved)throw std::runtime_error("Save this Airfit preset first");
    const auto current=air.transition.active()?air.transition.current():stance_of(profile);
    const auto target=air.config.presets[slot].values;
    air.transition.start(current,target,air.config.duration_ms,air.config.order);air.selected=slot;
    air.physics_settle_remaining=0.5;
    profile=with_stance(profile,target);if(manual)air.automatic.manual_override();
    if(air.transition.active())(void)vise::game::NativeInvoker(g.host).invoke_void(vise::natives::PHYSICS::ACTIVATE_PHYSICS,observation.handle);
    // Audio is deliberately excluded from this Airfit build.
}
void cancel_air_to_current() {
    if(g.air.transition.active())g.pending=with_stance(g.pending,g.air.transition.current());
    g.air.transition.reset(stance_of(g.pending));g.air.selected=-1;g.air.automatic.manual_override();
    g.air.physics_settle_remaining=0;
}
bool air_command(const std::string& command) {
    if(command=="air_bind_cancel"){g.air_capture=-1;g.feedback="Binding capture cancelled.";return true;}
    for(int i=0;i<3;++i) {
        const auto suffix=std::to_string(i+1);
        if(command=="air_bind_"+suffix){g.air_capture=i;g.feedback="Press a preset key (Ctrl/Shift/Alt allowed); Esc cancels.";return true;}
        if(command=="air_unbind_"+suffix) {
            auto next=g.air_bindings;next[i]={};if(g.air_store)g.air_store->save_bindings(next);
            g.air_bindings=next;g.air_capture=-1;g.feedback="Preset key cleared.";return true;
        }
    }
    if(!g.identity || !g.profile_loaded)throw std::runtime_error("Enter a supported vehicle first");
    ensure_airfit(g.air,g.pending,*g.identity);
    for(int i=0;i<3;++i){const auto suffix=std::to_string(i+1);
        if(command=="air_save_"+suffix){
            if(!g.geometry_applied)throw std::runtime_error("Geometry not applied; preset was not saved");
            ensure_air_reference(g.air,g.geometry);
            const auto s=stance_of(with_stance({},current_air_stance()));
            if(g.air_store){g.air_store->save_settings(*g.identity,g.air.config);g.air_store->save_preset(*g.identity,i,s);}
            g.discovery_dirty=true;
            g.air.config.presets[i]={true,s};g.feedback="Airfit preset "+suffix+" saved.";return true;
        }
        if(command=="air_apply_"+suffix){ensure_air_reference(g.air,g.geometry);start_air_preset(g.air,g.pending,g.observation,i,true);g.feedback="Moving to Airfit preset "+suffix+".";return true;}
    }
    auto next=g.air.config;bool reset_auto=false;
    if(command=="air_auto"){
        next.automatic=!next.automatic;
        if(next.automatic && (!next.presets[next.moving].saved || !next.presets[next.stopped].saved || (next.parked>=0 && !next.presets[next.parked].saved)))throw std::runtime_error("Save the selected moving, stopped and Parked presets first");
        reset_auto=true;
    }else if(command=="air_moving"){for(int i=0;i<3;++i){next.moving=(next.moving+1)%3;if(!next.automatic || next.presets[next.moving].saved)break;}reset_auto=true;}
    else if(command=="air_stopped"){for(int i=0;i<3;++i){next.stopped=(next.stopped+1)%3;if(!next.automatic || next.presets[next.stopped].saved)break;}reset_auto=true;}
    else if(command=="air_parked"){for(int i=0;i<4;++i){next.parked=(next.parked+2)%4-1;if(next.parked<0 || !next.automatic || next.presets[next.parked].saved)break;}reset_auto=true;}
    else if(command=="air_order_all")next.order=AirOrder::AllFour;
    else if(command=="air_order_front")next.order=AirOrder::FrontFirst;
    else if(command=="air_order_rear")next.order=AirOrder::RearFirst;
    else if(command=="air_slower")next.duration_ms=std::min(10000,next.duration_ms+250);
    else if(command=="air_faster")next.duration_ms=std::max(250,next.duration_ms-250);
    else return false;
    validate_airfit(next);if(g.air_store)g.air_store->save_settings(*g.identity,next);
    g.air.config=next;g.discovery_dirty=true;if(reset_auto)g.air.automatic.reset();
    g.feedback="Airfit settings saved.";return true;
}
void poll_air_keys() {
    DWORD process{};const auto window=GetForegroundWindow();if(!window || !GetWindowThreadProcessId(window,&process) || process!=GetCurrentProcessId()){g.air_keys.fill(false);return;}
    std::array<bool,256> keys{};for(int k=8;k<255;++k)keys[k]=(GetAsyncKeyState(k)&0x8000)!=0;
    const auto pressed=[&](int k){return keys[k] && !g.air_keys[k];};
    const int modifiers=(keys[VK_CONTROL]?1:0)|(keys[VK_SHIFT]?2:0)|(keys[VK_MENU]?4:0);
    if(g.air_capture>=0) {
        if(pressed(VK_ESCAPE)){g.air_capture=-1;g.feedback="Binding capture cancelled.";}
        else for(int k=8;k<255;++k)if(pressed(k) && k!=VK_CONTROL && k!=VK_SHIFT && k!=VK_MENU && !(k>=VK_LSHIFT && k<=VK_RMENU)) {
            try {auto next=g.air_bindings;next[g.air_capture]={k,modifiers};validate_air_bindings(next);
                if(g.air_store)g.air_store->save_bindings(next);g.air_bindings=next;g.air_capture=-1;g.feedback="Airfit preset key saved.";
            }catch(const std::exception& e){g.feedback=e.what();}break;
        }
    } else if(!g.input.active(GetTickCount64()) && g.identity) {
        for(int i=0;i<3;++i)if(g.air_bindings[i].key && pressed(g.air_bindings[i].key) && modifiers==g.air_bindings[i].modifiers){
            if(g.air_queue.size()<32)g.air_queue.push_back(g.selection.stamp("air_apply_"+std::to_string(i+1)));break;
        }
    }
    g.air_keys=keys;
}
void tick_air_vehicle(AirVehicle& air,GeometryBinding& geometry,Profile& profile,const VehicleObservation& observation,bool& applied,double dt,bool selected) {
    if(!air.loaded || !geometry.bound)return;
    if(!air.config.reference_set && std::any_of(air.config.presets.begin(),air.config.presets.end(),[](const auto& p){return p.saved;})){
        try{ensure_air_reference(air,geometry);}catch(const std::exception& e){if(selected)g.feedback=e.what();return;}}
    const vise::game::NativeInvoker inv(g.host);
    if(air.config.automatic && applied){
        const auto speed=inv.try_call<float>(vise::natives::ENTITY::GET_ENTITY_SPEED,observation.handle);
        const auto engine=air.config.parked>=0?inv.try_call<bool>(vise::natives::VEHICLE::GET_IS_VEHICLE_ENGINE_RUNNING,observation.handle):std::optional<bool>{true};
        if(speed && std::isfinite(*speed) && *speed>=0)air.speed=*speed;
        // Missing native results are unknown, never an engine-off signal.
        if(engine && ((!*engine && air.config.parked>=0) || (speed && std::isfinite(*speed) && *speed>=0))){
            if(const auto state=air.automatic.update(speed?*speed:std::numeric_limits<double>::quiet_NaN(),dt,*engine)) {
                const int slot=*state==AirMotion::Parked?air.config.parked:*state==AirMotion::Moving?air.config.moving:air.config.stopped;
                if(slot>=0 && air.config.presets[slot].saved)start_air_preset(air,profile,observation,slot,false);
            }
        }
    }
    const bool was_active=air.transition.active();
    const bool settling=air.physics_settle_remaining>0;
    if(!was_active && !air_height_owned(air) && !settling)return;
    auto candidate=air.transition;if(was_active && !candidate.advance(dt))return;
    const auto frame=was_active?candidate.current():stance_of(profile);
    std::string error;bool success=apply_air_frame(air,geometry,profile,frame,false,error);
    if(!success && recover_geometry(geometry,observation,error))success=apply_air_frame(air,geometry,profile,frame,false,error);
    // The target can be correct while the physical body has gone to sleep.
    // Wake after a validated frame, throughout BOTH axle phases and briefly
    // at the endpoint. Do not reset contacts/springs or change velocity.
    if(success && (was_active || settling) && !inv.invoke_void(vise::natives::PHYSICS::ACTIVATE_PHYSICS,observation.handle)){
        success=false;error="Could not wake suspension physics; transition paused";
    }
    applied=success;
    if(success){
        air.transition=candidate;
        if(was_active && !candidate.active())air.physics_settle_remaining=0.5;
        else if(!was_active && settling)air.physics_settle_remaining=std::max(0.0,air.physics_settle_remaining-std::min(dt,0.1));
        if(selected && was_active && !candidate.active())g.feedback="Airfit preset reached.";
    }
    else if(selected){const auto message="Airfit paused: "+error;if(g.feedback!=message)log(VISE_LOG_WARN,message);g.feedback=message;}
}
void tick_airfit(double dt) {
    const auto switching=vise::game::NativeInvoker(g.host).try_call<bool>(vise::natives::STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS);
    if(switching && *switching)return;
    if(g.identity)tick_air_vehicle(g.air,g.geometry,g.pending,g.observation,g.geometry_applied,dt,true);
    for(auto& car:g.retained)tick_air_vehicle(car.air,car.geometry,car.pending,car.observation,car.geometry_applied,dt,false);
}
