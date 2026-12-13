#include "vi_stance/ui_transport.hpp"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <charconv>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <random>
#include <sstream>
#include <stdexcept>
namespace vi_stance {namespace {
struct Reader {
    std::string_view text;
    void space(){while(!text.empty() && (text.front()==' ' || text.front()=='\n' || text.front()=='\r' || text.front()=='\t')) text.remove_prefix(1);}
    bool take(char c){space();if(text.empty() || text.front()!=c)return false;text.remove_prefix(1);return true;}
    void need(char c){if(!take(c))throw std::runtime_error("Invalid UI command JSON");}
    std::string word(){
        need('"');const auto end=text.find('"');
        if(end==text.npos || end>64)throw std::runtime_error("Invalid UI command string");
        const auto value=text.substr(0,end);
        for(char c:value) if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'))throw std::runtime_error("Invalid UI command character");
        text.remove_prefix(end+1);return std::string(value);
    }
    std::uint32_t number(){
        space();std::uint32_t value{};
        const auto [end,error]=std::from_chars(text.data(),text.data()+text.size(),value);
        if(error!=std::errc{} || end==text.data() || (text.front()=='0' && end-text.data()>1))throw std::runtime_error("Invalid UI command id");
        text.remove_prefix(static_cast<std::size_t>(end-text.data()));return value;
    }
};
std::uint64_t hex_number(std::string_view text){
    std::uint64_t value{};const auto [end,error]=std::from_chars(text.data(),text.data()+text.size(),value,16);
    if(text.size()!=16 || error!=std::errc{} || end!=text.data()+text.size())throw std::runtime_error("Invalid UI session/generation");
    return value;
}
std::string hex(std::uint64_t value){std::ostringstream s;s<<std::hex<<std::setw(16)<<std::setfill('0')<<value;return s.str();}
void replace(std::string& text,std::string_view key,std::string_view value){
    const auto at=text.find(key);
    if(at==text.npos || text.find(key,at+key.size())!=text.npos)throw std::runtime_error("UI template placeholder missing/duplicated");
    text.replace(at,key.size(),value);
}
void ordinary_parent(const std::filesystem::path& path){
    std::error_code error;const auto status=std::filesystem::symlink_status(path,error);
    if(!error && std::filesystem::exists(status) && (!std::filesystem::is_directory(status)||std::filesystem::is_symlink(status)))
        throw std::runtime_error("UI directory must be an ordinary directory");
}
}
std::vector<UiRequest> parse_ui_requests(std::string_view text){
    if(text.size()>16384)throw std::runtime_error("UI command file exceeds 16 KiB");
    Reader r{text};std::vector<UiRequest> requests;r.need('{');
    if(!r.take('}')){
        if(r.word()!="commands")throw std::runtime_error("Unknown UI store field");
        r.need(':');r.need('[');
        if(!r.take(']'))do {
            if(requests.size()>=32)throw std::runtime_error("Too many UI commands");
            UiRequest request;unsigned fields=0;r.need('{');
            do {
                const auto key=r.word();r.need(':');unsigned bit{};
                if(key=="id"){bit=1;request.id=r.number();}
                else if(key=="generation"){bit=2;request.generation=hex_number(r.word());}
                else if(key=="session"){bit=4;request.session=r.word();(void)hex_number(request.session);}
                else if(key=="command"){bit=8;request.command=r.word();}
                else throw std::runtime_error("Unknown UI command field");
                if(fields&bit)throw std::runtime_error("Duplicate UI command field");fields|=bit;
            }while(r.take(','));
            r.need('}');
            if(fields!=15 || !request.id || (!requests.empty() && request.id<=requests.back().id))throw std::runtime_error("Incomplete/unordered UI command");
            requests.push_back(std::move(request));
        }while(r.take(','));
        if(!requests.empty())r.need(']');r.need('}');
    }
    r.space();if(!r.text.empty())throw std::runtime_error("Trailing UI command bytes");
    return requests;
}
void UiTransport::start(const std::filesystem::path& home){
    std::random_device random;
    session_=hex((static_cast<std::uint64_t>(random())<<32)^random());acknowledged_=0;last_requests_.clear();
    const auto scripts=home.parent_path().parent_path()/"scripts";
    ordinary_parent(scripts);ordinary_parent(scripts/".data");
    std::filesystem::create_directories(scripts);
    requests_=scripts/".data/vi_stance.json";
    const auto file=home/"ui/vi_stance.luau";
    std::ifstream input(file,std::ios::binary);
    if(!input)throw std::runtime_error("Install the VI-Stance UI template with the plugin");
    std::string source(32769,'\0');input.read(source.data(),static_cast<std::streamsize>(source.size()));
    source.resize(static_cast<std::size_t>(input.gcount()));
    if(source.size()>32768)throw std::runtime_error("UI template exceeds 32 KiB");
    const auto target=scripts/"vi_stance.luau";
    std::error_code error;const auto status=std::filesystem::symlink_status(target,error);
    if(!error && std::filesystem::exists(status) && !std::filesystem::is_regular_file(status))throw std::runtime_error("UI script is not an ordinary file");
    const auto temporary=scripts/("vi_stance."+session_+".tmp");
    {std::ofstream output(temporary,std::ios::binary|std::ios::trunc);output<<render_script(source);if(!output)throw std::runtime_error("Cannot write VI-Stance UI script");}
    if(!MoveFileExW(temporary.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){
        std::filesystem::remove(temporary,error);throw std::runtime_error("Cannot install VI-Stance UI script");
    }
}
std::string UiTransport::render_script(std::string source) const {
    std::ostringstream pointer;pointer<<"0x"<<std::hex<<reinterpret_cast<std::uintptr_t>(&snapshot);
    replace(source,"@STANCE_ADDRESS@",pointer.str());replace(source,"@STANCE_SESSION@",session_);return source;
}
void UiTransport::publish(const UiState& state) noexcept {
    snapshot.revision.fetch_add(1,std::memory_order_acq_rel);
    auto* bytes=snapshot.body.data();std::memset(bytes,0,snapshot.body.size());
    const auto put=[&](std::size_t offset,auto value){std::memcpy(bytes+offset-4,&value,sizeof(value));};
    const auto str=[&](std::size_t offset,std::string_view value,std::size_t max){std::memcpy(bytes+offset-4,value.data(),(std::min)(max,value.size()));};
    put(4,std::uint32_t{0x56535436});put(8,std::uint32_t{4});
    put(12,std::uint32_t{(state.online?1u:0u)|(state.selected?2u:0u)|(state.loaded?4u:0u)|(state.applied?8u:0u)|(state.input_locked?16u:0u)});
    put(16,acknowledged_);
    const std::array<int,6> values={state.values.front_height_mm,state.values.front_camber_tenths,state.values.front_track_width_mm,
        state.values.rear_height_mm,state.values.rear_camber_tenths,state.values.rear_track_width_mm};
    for(unsigned i=0;i<values.size();++i)put(20+i*4,static_cast<std::int32_t>(values[i]));
    put(44,static_cast<std::uint32_t>(state.generation));put(48,static_cast<std::uint32_t>(state.generation>>32));
    str(52,session_,16);str(68,state.plate,8);
    // Model bytes are informational only; never used as UI command identity.
    constexpr char digits[]="0123456789abcdef";
    for(unsigned i=0;i<16;++i)bytes[80-4+i]=static_cast<std::byte>(digits[(state.model>>(60-i*4))&15]);
    str(96,state.feedback,127);
    put(224,static_cast<std::int32_t>(state.values.front_wheel_diameter_percent));
    put(228,static_cast<std::int32_t>(state.values.front_wheel_width_percent));
    put(232,static_cast<std::int32_t>(state.values.rear_wheel_diameter_percent));
    put(236,static_cast<std::int32_t>(state.values.rear_wheel_width_percent));
    for(unsigned i=0;i<4;++i)put(240+i*4,state.visual_stats[i]);
    put(256,std::uint32_t{(state.air.automatic?1u:0u)|(state.air_transition?4u:0u)|(state.air_manual?8u:0u)});
    put(260,int(state.air.order));put(264,state.air.duration_ms);put(268,state.air.moving+1);put(272,state.air.stopped+1);
    put(276,state.air_selected);unsigned mask{};for(unsigned i=0;i<3;++i)if(state.air.presets[i].saved)mask|=1u<<i;
    put(280,mask);put(284,state.air_capture);put(288,state.air_progress);put(292,state.air_speed);
    for(unsigned i=0;i<3;++i)for(unsigned j=0;j<6;++j)put(296+i*24+j*4,static_cast<int>(state.air.presets[i].values[j]));
    for(unsigned i=0;i<3;++i){put(368+i*8,state.bindings[i].key);put(372+i*8,state.bindings[i].modifiers);}
    put(392,state.pointer.flags);put(396,state.pointer.x);put(400,state.pointer.y);
    put(404,state.pointer.width);put(408,state.pointer.height);
    put(412,state.pointer.press);put(416,state.pointer.release);put(420,state.pointer.press_x);put(424,state.pointer.press_y);
    put(428,state.pointer.wheel);
    put(432,state.air.parked+1);put(436,state.air_motion);
    snapshot.revision.fetch_add(1,std::memory_order_release);
}
std::vector<UiRequest> UiTransport::poll(){
    if(requests_.empty())return {};
    std::error_code error;const auto status=std::filesystem::symlink_status(requests_,error);
    if(error || !std::filesystem::exists(status))return {};
    if(!std::filesystem::is_regular_file(status))throw std::runtime_error("UI store is not an ordinary file");
    if(std::filesystem::file_size(requests_)>16384)throw std::runtime_error("UI command store too large");
    std::ifstream input(requests_,std::ios::binary);if(!input)return {};
    std::string text(16385,'\0');input.read(text.data(),static_cast<std::streamsize>(text.size()));text.resize(static_cast<std::size_t>(input.gcount()));
    // Atomic replacements can share the same NTFS timestamp (notably on
    // fast/virtualized hosts). Compare the bounded contents, not mtime, so a
    // final click is never silently lost until another UI action occurs.
    if(text==last_requests_)return {};
    auto requests=parse_ui_requests(text);last_requests_=std::move(text);
    std::erase_if(requests,[&](const UiRequest& request){return request.session!=session_ || request.id<=acknowledged_;});
    return requests;
}
}
