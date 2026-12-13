#pragma once
#include <cstdint>
#include <vector>
namespace vi_stance {
struct UiPointer {
    std::uint32_t flags{},press{},release{};
    int x{},y{},width{},height{},press_x{},press_y{},wheel{};
};
// Host-import filtering follows VISE's menu approach, extended to mouse and
// XInput actions (right-stick motion allowed under Ctrl). Only process-local
// host imports and the game window message chain are changed in memory;
// the official VISE/Luau modules keep their own unfiltered imports.
class GameInputGuard {
public:
    enum : std::uint32_t { AsyncKeys=1,KeyboardState=2,KeyState=4,RawInput=8,XInput=16,DispatchW=32,DispatchA=64 };
    static constexpr std::uint64_t lease_ms=1250;
    ~GameInputGuard();
    std::uint32_t install(void* module=nullptr) noexcept;
    bool attach_window(void* window) noexcept;
    void uninstall() noexcept;
    void renew(std::uint64_t now_ms) noexcept;
    void release() noexcept;
    bool active(std::uint64_t now_ms) const noexcept;
    void camera(bool enabled) noexcept;
    UiPointer pointer() noexcept;
    std::uint32_t coverage() const noexcept {return coverage_;}
    bool installed() const noexcept {return (coverage_&(AsyncKeys|RawInput|XInput))==(AsyncKeys|RawInput|XInput);}
private:
    struct Patch {void** slot;void* original;void* replacement;};
    std::vector<Patch> patches_;
    std::uint32_t coverage_{};
    UiPointer pointer_{};
    bool pointer_down_{};
    bool pointer_ignore_{};
};
}
