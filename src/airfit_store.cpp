#include <vi_stance/airfit.hpp>
#include <charconv>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>
namespace vi_stance {namespace {
using Fields=std::map<std::string,std::string>;
std::optional<Fields> read_fields(const std::filesystem::path& path) {
    std::error_code e;auto status=std::filesystem::symlink_status(path,e);
    if(e==std::errc::no_such_file_or_directory || (!e && !std::filesystem::exists(status)))return {};
    if(e || !std::filesystem::is_regular_file(status) || std::filesystem::file_size(path)>4096)throw std::runtime_error("Invalid Airfit settings file");
    std::ifstream in(path,std::ios::binary);if(!in)throw std::runtime_error("Cannot read Airfit settings");
    std::string text(4097,'\0');in.read(text.data(),static_cast<std::streamsize>(text.size()));text.resize(static_cast<std::size_t>(in.gcount()));
    if(in.bad() || text.empty() || text.size()>4096 || text.back()!='\n' || text.find('\0')!=text.npos)throw std::runtime_error("Truncated Airfit settings");
    Fields f;std::istringstream lines(text);std::string line;
    while(std::getline(lines,line)){if(!line.empty() && line.back()=='\r')line.pop_back();if(line.empty())continue;const auto at=line.find('=');
        if(at==line.npos || at==0 || !f.emplace(line.substr(0,at),line.substr(at+1)).second)throw std::runtime_error("Malformed Airfit settings");}
    return f;
}
int number(const Fields& f,const std::string& key){const auto& text=f.at(key);int n{};auto [end,ec]=std::from_chars(text.data(),text.data()+text.size(),n);if(ec!=std::errc{} || end!=text.data()+text.size())throw std::runtime_error("Invalid Airfit integer");return n;}
bool boolean(const Fields& f,const char* key){const int n=number(f,key);if(n!=0 && n!=1)throw std::runtime_error("Invalid Airfit boolean");return n!=0;}
ProfileStore preset_store(const std::filesystem::path& home,int slot){if(slot<0 || slot>2)throw std::invalid_argument("Invalid preset slot");return ProfileStore(home/"presets"/std::to_string(slot+1));}
}
AirConfig AirfitStore::load(const VehicleIdentity& identity) const {
    AirConfig c;const auto key=profile_key(identity);const auto f=read_fields(home_/"vehicles"/key);
    if(f){const bool reference=f->contains("reference_set"),legacy_sound=f->contains("sound"),parked=f->contains("parked");
        if(f->size()!=7u+(reference?3u:0u)+(legacy_sound?1u:0u)+(parked?1u:0u) || f->at("schema")!="1" || f->at("identity")!=key)throw std::runtime_error("Airfit settings identity/schema mismatch");
        c.automatic=boolean(*f,"automatic");if(legacy_sound)(void)boolean(*f,"sound");
        if(parked){const int slot=number(*f,"parked");if(slot<0 || slot>3)throw std::runtime_error("Invalid Parked preset");c.parked=slot-1;}
        c.moving=number(*f,"moving")-1;c.stopped=number(*f,"stopped")-1;c.duration_ms=number(*f,"duration_ms");c.order=static_cast<AirOrder>(number(*f,"order"));
        if(reference){c.reference_set=boolean(*f,"reference_set");c.native_reference_mm={number(*f,"native_front_mm"),number(*f,"native_rear_mm")};}}
    for(int i=0;i<3;++i)if(const auto p=preset_store(home_,i).load(identity))c.presets[i]={true,stance_of(*p)};
    validate_airfit(c);return c;
}
void AirfitStore::save_preset(const VehicleIdentity& identity,int slot,const Stance& s) const {
    AirConfig validate;validate.presets.at(slot)={true,s};validate_airfit(validate);preset_store(home_,slot).save(identity,with_stance({},s));
}
void AirfitStore::save_settings(const VehicleIdentity& identity,const AirConfig& c) const {
    validate_airfit(c);const auto key=profile_key(identity);
    atomic_write_configuration(home_/"vehicles"/key,"schema=1\nidentity="+key+"\nautomatic="+std::to_string(c.automatic)+"\nmoving="+std::to_string(c.moving+1)+"\nstopped="+std::to_string(c.stopped+1)+"\nparked="+std::to_string(c.parked+1)+"\nduration_ms="+std::to_string(c.duration_ms)+"\norder="+std::to_string(int(c.order))+"\nreference_set="+std::to_string(c.reference_set)+"\nnative_front_mm="+std::to_string(c.native_reference_mm[0])+"\nnative_rear_mm="+std::to_string(c.native_reference_mm[1])+"\n");
}
AirBindings AirfitStore::load_bindings() const {
    AirBindings result{};const auto f=read_fields(home_/"bindings.ini");if(!f)return result;
    if(f->size()!=7 || f->at("schema")!="1")throw std::runtime_error("Invalid Airfit bindings schema");
    for(int i=0;i<3;++i)result[i]={number(*f,"key_"+std::to_string(i+1)),number(*f,"mod_"+std::to_string(i+1))};
    validate_air_bindings(result);return result;
}
void AirfitStore::save_bindings(const AirBindings& binds) const {
    validate_air_bindings(binds);std::string text="schema=1\n";
    for(int i=0;i<3;++i)text+="key_"+std::to_string(i+1)+"="+std::to_string(binds[i].key)+"\nmod_"+std::to_string(i+1)+"="+std::to_string(binds[i].modifiers)+"\n";
    atomic_write_configuration(home_/"bindings.ini",text);
}
void AirfitStore::erase(const VehicleIdentity& identity) const {
    for(int i=0;i<3;++i)(void)preset_store(home_,i).erase(identity);
    const auto path=home_/"vehicles"/profile_key(identity);std::error_code e;const auto status=std::filesystem::symlink_status(path,e);
    if(e==std::errc::no_such_file_or_directory || (!e && !std::filesystem::exists(status)))return;
    if(e || !std::filesystem::is_regular_file(status))throw std::runtime_error("Invalid Airfit settings path");
    std::filesystem::remove(path); // Allow explicit deletion of malformed settings.
}
}
