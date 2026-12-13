#include <vi_stance/profile.hpp>

#include <atomic>
#include <cerrno>
#include <charconv>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace vi_stance {
namespace {

constexpr std::size_t kMaxProfileBytes = 4096;
constexpr char kHex[] = "0123456789abcdef";

std::string model_hex(std::uint64_t model) {
    std::string result(16, '0');
    for (std::size_t i = 0; i < result.size(); ++i) {
        result[result.size() - 1 - i] = kHex[model & 15u];
        model >>= 4;
    }
    return result;
}

std::string plate_hex(std::string_view plate) {
    std::string result;
    result.reserve(plate.size() * 2);
    for (unsigned char c : plate) {
        result.push_back(kHex[c >> 4]);
        result.push_back(kHex[c & 15]);
    }
    return result;
}

std::string_view trim(std::string_view text) {
    const auto first = text.find_first_not_of(" \t\r");
    if (first == std::string_view::npos) return {};
    const auto last = text.find_last_not_of(" \t\r");
    return text.substr(first, last - first + 1);
}

int integer(std::string_view text, const char* field) {
    int value{};
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (text.empty() || error != std::errc{} || end != text.data() + text.size()) {
        throw std::runtime_error(std::string("Invalid integer field: ") + field);
    }
    return value;
}

bool ordinary_file_if_present(const std::filesystem::path& path) {
    std::error_code error;
    const auto status = std::filesystem::symlink_status(path, error);
    if (error == std::errc::no_such_file_or_directory ||
        (!error && status.type() == std::filesystem::file_type::not_found)) return false;
    if (error) throw std::system_error(error, "Cannot inspect profile");
    if (!std::filesystem::is_regular_file(status)) {
        throw std::runtime_error("Profile path is not a regular file");
    }
    return true;
}

std::string serialize(const VehicleIdentity& identity, const Profile& profile) {
    return "schema=4\nmodel=" + model_hex(identity.model) +
        "\nplate_hex=" + plate_hex(identity.plate) +
        "\nfront_height_mm=" + std::to_string(profile.front_height_mm) +
        "\nrear_height_mm=" + std::to_string(profile.rear_height_mm) +
        "\nfront_track_width_mm=" + std::to_string(profile.front_track_width_mm) +
        "\nrear_track_width_mm=" + std::to_string(profile.rear_track_width_mm) +
        "\nfront_camber_tenths=" + std::to_string(profile.front_camber_tenths) +
        "\nrear_camber_tenths=" + std::to_string(profile.rear_camber_tenths) +
        "\nfront_wheel_diameter_percent=" + std::to_string(profile.front_wheel_diameter_percent) +
        "\nrear_wheel_diameter_percent=" + std::to_string(profile.rear_wheel_diameter_percent) +
        "\nfront_wheel_width_percent=" + std::to_string(profile.front_wheel_width_percent) +
        "\nrear_wheel_width_percent=" + std::to_string(profile.rear_wheel_width_percent) + "\n";
}

Profile parse(std::string_view text, const VehicleIdentity& identity) {
    if (text.empty() || text.back() != '\n' || text.find('\0') != std::string_view::npos) {
        throw std::runtime_error("Empty, truncated or binary profile");
    }
    std::map<std::string, std::string> fields;
    while (!text.empty()) {
        const auto newline = text.find('\n');
        const auto line = trim(text.substr(0, newline));
        text.remove_prefix(newline + 1);
        if (line.empty()) continue;
        const auto equal = line.find('=');
        if (equal == std::string_view::npos) throw std::runtime_error("Malformed profile line");
        const std::string key(trim(line.substr(0, equal)));
        const std::string value(trim(line.substr(equal + 1)));
        if (key != "schema" && key != "model" && key != "plate_hex" &&
            key != "height_mm" && key != "track_width_mm" &&
            key != "front_height_mm" && key != "rear_height_mm" &&
            key != "front_track_width_mm" && key != "rear_track_width_mm" &&
            key != "front_camber_tenths" && key != "rear_camber_tenths" &&
            key != "front_wheel_diameter_percent" && key != "rear_wheel_diameter_percent" &&
            key != "front_wheel_width_percent" && key != "rear_wheel_width_percent") {
            throw std::runtime_error("Unknown profile field: " + key);
        }
        if (!fields.emplace(key, value).second) throw std::runtime_error("Duplicate profile field: " + key);
    }
    if (!fields.contains("schema") || !fields.contains("model") || !fields.contains("plate_hex"))
        throw std::runtime_error("Incomplete profile identity/schema");
    Profile profile;
    if (fields.at("schema")=="1") {
        if (fields.size()!=5 || !fields.contains("height_mm") || !fields.contains("track_width_mm"))
            throw std::runtime_error("Incomplete or mixed legacy profile");
        // Reading never rewrites old files; explicit Save upgrades to schema 4.
        profile=Profile::symmetric(integer(fields.at("height_mm"),"height_mm"),
                                   integer(fields.at("track_width_mm"),"track_width_mm"));
    } else if (fields.at("schema")=="2" || fields.at("schema")=="3" || fields.at("schema")=="4") {
        const bool dimensions=fields.at("schema")=="4";
        const bool camber=fields.at("schema")!="2";
        if (fields.size()!=(dimensions?13u:camber?9u:7u) || !fields.contains("front_height_mm") || !fields.contains("rear_height_mm") ||
            !fields.contains("front_track_width_mm") || !fields.contains("rear_track_width_mm"))
            throw std::runtime_error("Incomplete or mixed independent-axle profile");
        if (camber && (!fields.contains("front_camber_tenths") || !fields.contains("rear_camber_tenths")))
            throw std::runtime_error("Incomplete camber profile");
        profile={integer(fields.at("front_height_mm"),"front_height_mm"),
                 integer(fields.at("rear_height_mm"),"rear_height_mm"),
                 integer(fields.at("front_track_width_mm"),"front_track_width_mm"),
                 integer(fields.at("rear_track_width_mm"),"rear_track_width_mm")};
        if (camber) {
            profile.front_camber_tenths=integer(fields.at("front_camber_tenths"),"front_camber_tenths");
            profile.rear_camber_tenths=integer(fields.at("rear_camber_tenths"),"rear_camber_tenths");
        }
        if(dimensions) {
            for(const auto* key:{"front_wheel_diameter_percent","rear_wheel_diameter_percent","front_wheel_width_percent","rear_wheel_width_percent"})
                if(!fields.contains(key))throw std::runtime_error("Incomplete wheel dimensions profile");
            profile.front_wheel_diameter_percent=integer(fields.at("front_wheel_diameter_percent"),"front_wheel_diameter_percent");
            profile.rear_wheel_diameter_percent=integer(fields.at("rear_wheel_diameter_percent"),"rear_wheel_diameter_percent");
            profile.front_wheel_width_percent=integer(fields.at("front_wheel_width_percent"),"front_wheel_width_percent");
            profile.rear_wheel_width_percent=integer(fields.at("rear_wheel_width_percent"),"rear_wheel_width_percent");
        }
    } else throw std::runtime_error("Unsupported profile schema");
    if (fields.at("model") != model_hex(identity.model) ||
        fields.at("plate_hex") != plate_hex(identity.plate)) {
        throw std::runtime_error("Profile identity does not match model and plate");
    }
    // Earlier schema-4 development builds accepted diameter up to 150%.
    // Cap those formerly valid values in memory without rewriting user files;
    // malformed/out-of-range values are still rejected by strict validation.
    for(int* diameter:{&profile.front_wheel_diameter_percent,&profile.rear_wheel_diameter_percent})
        if(*diameter>kMaxWheelDiameterPercent && *diameter<=150)*diameter=kMaxWheelDiameterPercent;
    validate_profile(profile);
    return profile;
}

struct TemporaryFile {
    std::filesystem::path path;
    bool owned = false;
    ~TemporaryFile() {
        if (!owned) return;
        std::error_code ignored;
        std::filesystem::remove(path, ignored);
    }
};

// Exclusive creation avoids following any pre-existing temporary-file link.
void write_exclusive(const std::filesystem::path& path, const std::string& data, bool& owned) {
#ifdef _WIN32
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), "Cannot create temporary profile");
    }
    owned = true;
    DWORD written{};
    const bool success = WriteFile(file, data.data(), static_cast<DWORD>(data.size()), &written, nullptr) &&
                         written == data.size() && FlushFileBuffers(file);
    const DWORD error = success ? ERROR_SUCCESS : GetLastError();
    const bool closed = CloseHandle(file) != 0;
    if (!success || !closed) {
        throw std::system_error(static_cast<int>(error ? error : GetLastError()), std::system_category(), "Cannot finish temporary profile");
    }
#else
    const int file = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (file < 0) throw std::system_error(errno, std::generic_category(), "Cannot create temporary profile");
    owned = true;
    std::size_t offset = 0;
    int error = 0;
    while (offset != data.size()) {
        const auto count = ::write(file, data.data() + offset, data.size() - offset);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) { error = count == 0 ? EIO : errno; break; }
        offset += static_cast<std::size_t>(count);
    }
    if (error == 0 && ::fsync(file) != 0) error = errno;
    if (::close(file) != 0 && error == 0) error = errno;
    if (error) throw std::system_error(error, std::generic_category(), "Cannot finish temporary profile");
#endif
}

} // namespace

VehicleIdentity normalize_identity(const VehicleIdentity& identity) {
    if (identity.model == 0 || identity.plate.size() > 8) {
        throw std::invalid_argument("A profile needs a nonzero model and a plate of at most 8 ASCII characters");
    }
    std::string plate = identity.plate;
    for (char& c : plate) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ')) {
            throw std::invalid_argument("Plate contains unsupported characters");
        }
    }
    const auto first = plate.find_first_not_of(' ');
    if (first == std::string::npos) throw std::invalid_argument("Empty plate: no per-model fallback is permitted");
    plate = plate.substr(first, plate.find_last_not_of(' ') - first + 1);
    return {identity.model, std::move(plate)};
}

std::string profile_key(const VehicleIdentity& identity) {
    const auto normalized = normalize_identity(identity);
    return model_hex(normalized.model) + "__" + plate_hex(normalized.plate) + ".ini";
}

void validate_profile(const Profile& profile) {
    for (const int value : {profile.front_height_mm,profile.rear_height_mm,
                            profile.front_track_width_mm,profile.rear_track_width_mm})
        if (value<kMinAdjustmentMm || value>kMaxAdjustmentMm)
            throw std::invalid_argument("Profile axle adjustment outside -200..200 mm");
    for (const int value : {profile.front_camber_tenths,profile.rear_camber_tenths})
        if (value<kMinCamberTenths || value>kMaxCamberTenths)
            throw std::invalid_argument("Profile camber outside -15..15 degrees");
    for(const int value:{profile.front_wheel_diameter_percent,profile.rear_wheel_diameter_percent})
        if(value<kMinWheelScalePercent || value>kMaxWheelDiameterPercent)
            throw std::invalid_argument("Profile wheel diameter outside 75..120 percent");
    for(const int value:{profile.front_wheel_width_percent,profile.rear_wheel_width_percent})
        if(value<kMinWheelScalePercent || value>kMaxWheelWidthPercent)
            throw std::invalid_argument("Profile wheel width outside 75..150 percent");
}

ProfileStore::ProfileStore(std::filesystem::path directory) {
    if (directory.empty()) throw std::invalid_argument("Profile directory is empty");
    directory_ = std::filesystem::absolute(std::move(directory)).lexically_normal();
}

std::filesystem::path ProfileStore::path_for(const VehicleIdentity& identity) const {
    return directory_ / profile_key(identity);
}

std::optional<Profile> ProfileStore::load(const VehicleIdentity& identity) const {
    const auto normalized = normalize_identity(identity);
    const auto path = path_for(normalized);
    if (!ordinary_file_if_present(path)) return std::nullopt;
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("Cannot open profile for reading");
    std::string text(kMaxProfileBytes + 1, '\0');
    input.read(text.data(), static_cast<std::streamsize>(text.size()));
    if (input.bad()) throw std::runtime_error("Cannot read profile");
    text.resize(static_cast<std::size_t>(input.gcount()));
    if (text.size() > kMaxProfileBytes) throw std::runtime_error("Profile is too large");
    return parse(text, normalized);
}

void atomic_write_configuration(const std::filesystem::path& destination,const std::string& text) {
    std::filesystem::create_directories(destination.parent_path());
    (void)ordinary_file_if_present(destination);
    static std::atomic<std::uint64_t> sequence{0};
#ifdef _WIN32
    const auto process = GetCurrentProcessId();
#else
    const auto process = ::getpid();
#endif
    auto temporary = destination;
    temporary += ".tmp." + std::to_string(process) + "." + std::to_string(sequence.fetch_add(1));
    TemporaryFile cleanup{temporary};
    write_exclusive(temporary, text, cleanup.owned);
#ifdef _WIN32
    if (!MoveFileExW(temporary.c_str(), destination.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), "Cannot replace profile; previous file retained");
    }
#else
    std::filesystem::rename(temporary, destination);
#endif
}

void ProfileStore::save(const VehicleIdentity& identity,const Profile& profile) const {
    const auto normalized=normalize_identity(identity);validate_profile(profile);
    atomic_write_configuration(path_for(normalized),serialize(normalized,profile));
}

bool ProfileStore::erase(const VehicleIdentity& identity) const {
    const auto path = path_for(identity);
    if (!ordinary_file_if_present(path)) return false;
    return std::filesystem::remove(path);
}

} // namespace vi_stance
