#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>
#include "vi_stance/profile.hpp"
#include "vi_stance/airfit.hpp"
#include "vi_stance/input_guard.hpp"
namespace vi_stance {
struct UiRequest {
    std::uint32_t id{};
    std::uint64_t generation{};
    std::string session,command;
};
// Small, deliberately restricted JSON schema written by our own Luau UI's
// official vise.storage store. No arbitrary paths, code or native calls.
std::vector<UiRequest> parse_ui_requests(std::string_view json);
struct UiState {
    bool online=true,selected{},loaded{},applied{},input_locked{};
    std::uint64_t generation{},model{};
    Profile values{};
    std::string plate,feedback;
    std::array<std::uint32_t,4> visual_stats{};
    AirConfig air{};AirBindings bindings{};
    bool air_transition{},air_manual{};
    int air_selected{},air_capture{},air_progress{},air_speed{},air_motion{};
    UiPointer pointer{};
};
class UiTransport {
public:
    static constexpr std::size_t snapshot_size=512;
    // Revision (offset 0) surrounds writes to the fixed byte-format body.
    // Luau uses two checked vise.memory reads and accepts only even, equal
    // revisions plus this backend session's magic/version/nonce.
    struct alignas(4) Snapshot {
        std::atomic<std::uint32_t> revision{0};
        std::array<std::byte,snapshot_size-4> body{};
    } snapshot;
    void start(const std::filesystem::path& home);
    void publish(const UiState&) noexcept;
    std::vector<UiRequest> poll();
    const std::string& session() const noexcept {return session_;}
    std::uint32_t acknowledged() const noexcept {return acknowledged_;}
    void acknowledge(std::uint32_t id) noexcept {if(id>acknowledged_) acknowledged_=id;}
    std::string render_script(std::string source) const;
private:
    std::string session_;
    std::filesystem::path requests_;
    std::string last_requests_;
    std::uint32_t acknowledged_{};
};
static_assert(sizeof(UiTransport::Snapshot)==UiTransport::snapshot_size);
static_assert(offsetof(UiTransport::Snapshot,body)==4);
}
