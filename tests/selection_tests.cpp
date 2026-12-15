#include <vi_stance/profile.hpp>
#include <vi_stance/selection.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using namespace vi_stance;
enum class Action { Save, Erase, Adjust, Load };

void check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

struct TestDirectory {
    std::filesystem::path path;
    ~TestDirectory() {
        std::error_code error;
        const auto parent=std::filesystem::weakly_canonical(path.parent_path(),error);
        if (error) return;
        const auto temp=std::filesystem::weakly_canonical(std::filesystem::temp_directory_path(),error);
        if (error || parent!=temp || !path.filename().string().starts_with("vi-stance-selection-")) return;
        std::filesystem::remove_all(path,error);
    }
};
}

int main() {
    try {
        SelectionEpoch selection;
        selection.advance(); // Vehicle A was selected by the script thread.
        const auto old_save=selection.stamp(Action::Save);
        const auto old_erase=selection.stamp(Action::Erase);
        const auto old_adjust=selection.stamp(Action::Adjust);
        selection.advance(); // Refresh observes vehicle B before the UI batch runs.
        unsigned effects=0, errors=0;
        const auto record_error=[&](const char*) { ++errors; };
        for (const auto ticket : {old_save,old_erase,old_adjust}) {
            const auto result=execute_selected(selection,ticket,
                [&](Action) { ++effects; },record_error);
            check(result==CommandDisposition::Stale,"A's queued action must be rejected on B");
        }
        check(effects==0 && errors==0,"Stale Save/Erase/Adjust caused an effect");
        const auto current=selection.stamp(Action::Save);
        check(execute_selected(selection,current,[&](Action) { ++effects; },record_error)==
              CommandDisposition::Completed,"Current selection action must execute");
        check(effects==1,"Current action ran more than once");
        selection.advance(); // Selection was invalidated (left vehicle/unreadable identity).
        check(!selection.accepts(current),"Invalidation must cancel previous queued actions");
        selection.advance(); // Even returning to A starts a new selection lifetime.
        check(!selection.accepts(old_save),"Re-entering A must not revive its previous commands");

        const auto nonce=std::chrono::steady_clock::now().time_since_epoch().count();
        TestDirectory temporary{std::filesystem::temp_directory_path()/
            std::filesystem::path("vi-stance-selection-"+std::to_string(nonce))};
        std::filesystem::create_directories(temporary.path);
        const VehicleIdentity identity{0x1234,"ABC123"};
        Profile pending{-35,10,25,-20};
        const Profile prepared=pending;
        const auto selected=selection.stamp(Action::Save);
        // A real filesystem error, not a synthetic implementation-only exception:
        // the intended profile directory is blocked by an ordinary file.
        const auto blocked=temporary.path/"blocked";
        { std::ofstream out(blocked); out<<"not a directory"; }
        const ProfileStore failing_store(blocked);
        const auto save_result=execute_selected(selection,selected,
            [&](Action) { failing_store.save(identity,pending); },record_error);
        check(save_result==CommandDisposition::Failed && errors==1,"Save I/O failure was not reported");
        check(selection.accepts(selected),"Save failure must not invalidate a valid car selection");
        check(pending==prepared,"Save failure lost prepared height/width edits");

        ProfileStore store(temporary.path/"profiles");
        store.save(identity,Profile::symmetric(5,10));
        { std::ofstream out(store.path_for(identity),std::ios::trunc); out<<"schema=1\nheight_mm=5\n"; }
        const auto load_ticket=selection.stamp(Action::Load);
        const auto load_result=execute_selected(selection,load_ticket,
            [&](Action) {
                const auto loaded=store.load(identity); // Assign only on a successful read/parse.
                if (loaded) pending=*loaded;
            },record_error);
        check(load_result==CommandDisposition::Failed && errors==2,"Corrupt load must report an error");
        check(selection.accepts(load_ticket),"Corrupt load must not clear current car selection");
        check(pending==prepared,"Corrupt load replaced prepared values with defaults");
        check(!store.load({identity.model,"ABC124"}),"Missing car profile should remain absent");
        const auto missing=store.load({identity.model,"ABC124"});
        if (missing) pending=*missing;
        check(pending==prepared,"Missing profile must not replace prepared values");

        // An error-reporting sink must not throw a command's failure into the
        // observation boundary and invalidate the selection either.
        check(execute_selected(selection,load_ticket,[](Action) { throw 7; },
              [](const char*) { throw std::runtime_error("logger failed"); })==CommandDisposition::Failed,
              "Nonstandard command/logger failure escaped its boundary");
        check(selection.accepts(load_ticket) && pending==prepared,"Error reporting altered valid state");
        const auto good_save=selection.stamp(Action::Save);
        check(execute_selected(selection,good_save,[&](Action) { store.save(identity,pending); },record_error)==
              CommandDisposition::Completed,"A later explicit Save must still work");
        check(store.load(identity)==prepared,"Prepared edits were not saved after recovering from an I/O failure");
        // On foot the car just left stays selected while it is the last vehicle and near.
        check(keeps_selection_on_foot(true,true,0.0f),"The car just left must stay selected beside it");
        check(keeps_selection_on_foot(true,true,kOnFootSelectionRangeMeters),"The range must include its edge");
        check(!keeps_selection_on_foot(true,true,kOnFootSelectionRangeMeters+0.5f),"Walking away must end the selection");
        check(!keeps_selection_on_foot(true,false,1.0f),"Another last vehicle must not keep the selection");
        check(!keeps_selection_on_foot(false,true,1.0f),"No selection must not be created on foot");
        check(!keeps_selection_on_foot(true,true,-1.0f),"An unknown distance must end the selection");
        std::cout<<"PASS: stale cross-car Save/Erase/Adjust rejected; failed Save/Load retain selection and edits; no game/GPU\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr<<"FAIL: "<<error.what()<<'\n';
        return 1;
    }
}
