#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <xinput.h>
#include <vi_stance/input_guard.hpp>
#include <array>
#include <cstring>
#include <iostream>
#include <stdexcept>
namespace {
void check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
SHORT key_value=static_cast<SHORT>(0x8001);
bool prior_menu{},keyboard_failure{},raw_failure{};
DWORD pad_result=ERROR_SUCCESS;
RAWINPUT raw_value{};
XINPUT_STATE pad_value{};
SHORT WINAPI unfiltered_keys(int key){return key<0?0x1234:key_value;}
SHORT WINAPI prior_keys(int key){return prior_menu && key==VK_RETURN?0:unfiltered_keys(key);}
BOOL WINAPI original_keyboard(PBYTE state){if(keyboard_failure)return FALSE;std::memset(state,0x80,256);return TRUE;}
SHORT WINAPI original_key(int){return key_value;}
UINT WINAPI original_raw(HRAWINPUT,UINT,void* data,UINT* size,UINT){
    if(raw_failure)return static_cast<UINT>(-1);
    if(!data){*size=sizeof(raw_value);return 0;}
    std::memcpy(data,&raw_value,sizeof(raw_value));return sizeof(raw_value);
}
DWORD WINAPI original_pad(DWORD,XINPUT_STATE* out){if(pad_result==ERROR_SUCCESS)*out=pad_value;return pad_result;}
unsigned dispatched{};
unsigned window_keys{},window_clicks{},window_motion{};
LRESULT CALLBACK original_window(HWND window,UINT message,WPARAM key,LPARAM detail){
    if(message==WM_KEYDOWN || message==WM_KEYUP || message==WM_SYSKEYDOWN || message==WM_SYSKEYUP){++window_keys;return 703;}
    if(message==WM_LBUTTONDOWN){++window_clicks;return 703;}
    if(message==WM_MOUSEMOVE){++window_motion;return 703;}
    return DefWindowProcW(window,message,key,detail);
}
WNDPROC later_window_next{};
LRESULT CALLBACK later_window(HWND window,UINT message,WPARAM key,LPARAM detail){return CallWindowProcW(later_window_next,window,message,key,detail);}
struct WindowFixture {
    HINSTANCE instance=GetModuleHandleW(nullptr);HWND window{};
    WindowFixture(){
        WNDCLASSW cls{};cls.hInstance=instance;cls.lpfnWndProc=original_window;cls.lpszClassName=L"VIStanceInputFixture";
        check(RegisterClassW(&cls)!=0,"Register window input fixture");
        window=CreateWindowExW(0,cls.lpszClassName,L"Offline input test",0,0,0,0,0,HWND_MESSAGE,nullptr,instance,nullptr);
        check(window!=nullptr,"Create message-only input fixture");
    }
    ~WindowFixture(){DestroyWindow(window);UnregisterClassW(L"VIStanceInputFixture",instance);}
};
unsigned warped{};
BOOL WINAPI original_cursor(int,int){++warped;return TRUE;}
LRESULT WINAPI original_dispatch(const MSG*){++dispatched;return 123;}
using KeyFn=SHORT(WINAPI*)(int);
KeyFn later_next{};
SHORT WINAPI later_hook(int key){return later_next(key);}
using DispatchFn=LRESULT(WINAPI*)(const MSG*);
DispatchFn later_dispatch_next{};
LRESULT WINAPI later_dispatch(const MSG* message){return later_dispatch_next(message);}
struct Fixture {
    unsigned char* base=static_cast<unsigned char*>(VirtualAlloc(nullptr,0x10000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
    std::array<void**,8> slots{};
    std::array<void*,8> original={reinterpret_cast<void*>(&prior_keys),reinterpret_cast<void*>(&original_keyboard),
        reinterpret_cast<void*>(&original_key),reinterpret_cast<void*>(&original_raw),reinterpret_cast<void*>(&original_pad),
        reinterpret_cast<void*>(&original_dispatch),reinterpret_cast<void*>(&original_dispatch),reinterpret_cast<void*>(&original_cursor)};
    Fixture(){
        check(base!=nullptr,"Allocate import fixture");
        auto* dos=reinterpret_cast<IMAGE_DOS_HEADER*>(base);dos->e_magic=IMAGE_DOS_SIGNATURE;dos->e_lfanew=0x100;
        auto* nt=reinterpret_cast<IMAGE_NT_HEADERS64*>(base+0x100);nt->Signature=IMAGE_NT_SIGNATURE;
        nt->OptionalHeader.Magic=IMAGE_NT_OPTIONAL_HDR64_MAGIC;nt->OptionalHeader.SizeOfImage=0x10000;
        nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT]={0x400,3*sizeof(IMAGE_IMPORT_DESCRIPTOR)};
        auto* desc=reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base+0x400);
        desc[0].Name=0x600;desc[0].OriginalFirstThunk=0x1000;desc[0].FirstThunk=0x2000;
        desc[1].Name=0x700;desc[1].OriginalFirstThunk=0x1100;desc[1].FirstThunk=0x2100;
        std::memcpy(base+0x600,"USER32.dll",sizeof("USER32.dll"));
        std::memcpy(base+0x700,"xinput1_4.dll",sizeof("xinput1_4.dll"));
        constexpr std::array<const char*,8> names={"GetAsyncKeyState","GetKeyboardState","GetKeyState","GetRawInputData","XInputGetState","DispatchMessageW","DispatchMessageA","SetCursorPos"};
        for(unsigned api=0;api<names.size();++api){
            const auto group=api==4?1u:0u;const auto index=api==4?0u:api>4?api-1:api;
            auto* lookup=reinterpret_cast<IMAGE_THUNK_DATA64*>(base+desc[group].OriginalFirstThunk);
            auto* iat=reinterpret_cast<IMAGE_THUNK_DATA64*>(base+desc[group].FirstThunk);
            lookup[index].u1.AddressOfData=0x3000+api*0x100;
            auto* name=reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base+lookup[index].u1.AddressOfData);
            std::memcpy(name->Name,names[api],std::strlen(names[api])+1);
            slots[api]=reinterpret_cast<void**>(&iat[index].u1.Function);*slots[api]=original[api];
        }
        DWORD old{};check(VirtualProtect(base+0x2000,0x1000,PAGE_READONLY,&old)!=0,"Protect fixture import slots");
    }
    ~Fixture(){VirtualFree(base,0,MEM_RELEASE);}
    void put(unsigned api,void* value){DWORD old{};VirtualProtect(slots[api],8,PAGE_READWRITE,&old);*slots[api]=value;DWORD unused{};VirtualProtect(slots[api],8,old,&unused);}
};
}
int main(){
    try {
        Fixture fixture;WindowFixture window;vi_stance::GameInputGuard guard;
        check(guard.install(fixture.base)==255 && guard.installed(),"Install eight host-only import filters");
        check(guard.attach_window(window.window),"Attach actual window filter");
        // Simulates a pump/provider bypassing the host's USER32 import:
        // these direct window messages never enter our DispatchMessage fixture.
        for(const UINT message:{WM_KEYDOWN,WM_KEYUP,WM_SYSKEYDOWN,WM_SYSKEYUP})
            check(SendMessageW(window.window,message,VK_F6,0)==0 && !window_keys,"DLL-pumped F6 toggled runner capture");
        check(SendMessageW(window.window,WM_KEYDOWN,VK_F4,0)==703 && window_keys==1,"Window guard swallowed the trainer key");
        check(SendMessageW(window.window,WM_MOUSEMOVE,0,0)==703 && window_motion==1,"Window guard stopped mouse motion");
        const auto key=[&](int vk){return reinterpret_cast<SHORT(WINAPI*)(int)>(*fixture.slots[0])(vk);};
        const auto keyboard=[&](PBYTE out){return reinterpret_cast<BOOL(WINAPI*)(PBYTE)>(*fixture.slots[1])(out);};
        const auto raw=[&](RAWINPUT* out){UINT size=sizeof(RAWINPUT);return reinterpret_cast<UINT(WINAPI*)(HRAWINPUT,UINT,void*,UINT*,UINT)>(*fixture.slots[3])(nullptr,RID_INPUT,out,&size,sizeof(RAWINPUTHEADER));};
        const auto pad=[&](XINPUT_STATE* out){return reinterpret_cast<DWORD(WINAPI*)(DWORD,XINPUT_STATE*)>(*fixture.slots[4])(0,out);};
        check(key('W')==key_value,"Closed panel changed keyboard input");
        for(unsigned api:{5u,6u}){
            const auto dispatch=reinterpret_cast<LRESULT(WINAPI*)(const MSG*)>(*fixture.slots[api]);
            MSG message{};message.message=WM_KEYDOWN;message.wParam=VK_F6;
            check(dispatch(&message)==0 && dispatched==0,"F6 changed runner mouse capture");
            message.wParam=VK_F4;check(dispatch(&message)==123,"Stock VISE hotkey message was swallowed");
            dispatched=0;
        }
        prior_menu=true;check(key(VK_RETURN)==0,"Existing VISE-like filter was bypassed");prior_menu=false;
        guard.renew(GetTickCount64());check(guard.active(GetTickCount64()),"Visibility lease inactive");
        check(SendMessageW(window.window,WM_LBUTTONDOWN,0,0)==0 && !window_clicks,"DLL-pumped click leaked into runner actions");
        MSG click{};click.message=WM_LBUTTONDOWN;
        check(reinterpret_cast<DispatchFn>(*fixture.slots[5])(&click)==0,"Window-message click leaked into runner native actions");
        for(int vk:std::array<int,8>{'W','A','S','D',VK_RETURN,VK_LEFT,VK_LBUTTON,VK_RBUTTON})check(key(vk)==0,"Gameplay key/mouse button leaked");
        check(key(-1)==0x1234,"Invalid-key API semantics changed");
        check(unfiltered_keys('W')==key_value,"UI's separate unfiltered provider was changed");
        std::array<BYTE,256> state{};check(keyboard(state.data())!=0,"Keyboard query status changed");
        for(BYTE value:state)check(value==0,"Keyboard-state path leaked");
        check(reinterpret_cast<SHORT(WINAPI*)(int)>(*fixture.slots[2])('W')==0,"GetKeyState path leaked");
        keyboard_failure=true;state.fill(0xAA);check(!keyboard(state.data()) && state[0]==0xAA,"Failed keyboard read was rewritten");keyboard_failure=false;
        raw_value.header.dwType=RIM_TYPEMOUSE;raw_value.data.mouse.lLastX=80;raw_value.data.mouse.lLastY=-40;
        raw_value.data.mouse.usButtonFlags=RI_MOUSE_LEFT_BUTTON_DOWN|RI_MOUSE_WHEEL;raw_value.data.mouse.usButtonData=120;
        raw_value.data.mouse.ulRawButtons=3;
        RAWINPUT mouse{};check(raw(&mouse)==sizeof(RAWINPUT),"Raw mouse return changed");
        check(mouse.data.mouse.lLastX==0 && mouse.data.mouse.lLastY==0,"UI cursor moved the game camera");
        check(!mouse.data.mouse.usButtonFlags && !mouse.data.mouse.usButtonData && !mouse.data.mouse.ulRawButtons,"Gameplay mouse buttons/wheel leaked");
        const auto warp=reinterpret_cast<BOOL(WINAPI*)(int,int)>(*fixture.slots[7]);
        check(warp(50,60) && warped==0,"Runner recentered the UI pointer");
        guard.camera(true);raw(&mouse);
        check(mouse.data.mouse.lLastX==80 && mouse.data.mouse.lLastY==-40,"Ctrl did not release camera motion");
        check(warp(50,60) && warped==1,"Ctrl did not restore camera recentering");
        raw_value.data.mouse.usFlags=MOUSE_MOVE_ABSOLUTE;raw(&mouse);
        check(mouse.data.mouse.lLastX==80 && mouse.data.mouse.lLastY==-40 && !mouse.data.mouse.ulRawButtons,"Absolute camera coordinates warped or mouse buttons leaked");
        raw_failure=true;check(raw(&mouse)==static_cast<UINT>(-1),"Raw input error changed");raw_failure=false;
        pad_value.dwPacketNumber=7;pad_value.Gamepad.wButtons=XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_B|XINPUT_GAMEPAD_DPAD_RIGHT;
        pad_value.Gamepad.bLeftTrigger=255;pad_value.Gamepad.bRightTrigger=200;pad_value.Gamepad.sThumbLX=17000;pad_value.Gamepad.sThumbRY=-12000;
        guard.camera(false);
        XINPUT_STATE output{};check(pad(&output)==ERROR_SUCCESS,"Connected-pad return changed");
        const XINPUT_GAMEPAD neutral{};
        check(!std::memcmp(&output.Gamepad,&neutral,sizeof(neutral)) && output.dwPacketNumber!=pad_value.dwPacketNumber,"Pad state/cache transition leaked");
        guard.camera(true);pad(&output);
        check(output.Gamepad.sThumbRY==-12000 && !output.Gamepad.sThumbLX && !output.Gamepad.wButtons && !output.Gamepad.bRightTrigger,"Ctrl failed to allow only the right-stick camera");
        guard.camera(false);pad(&output);check(!output.Gamepad.sThumbRY,"Releasing Ctrl left camera movement enabled");
        pad_result=ERROR_DEVICE_NOT_CONNECTED;check(pad(&output)==ERROR_DEVICE_NOT_CONNECTED,"Disconnected controller fabricated");pad_result=ERROR_SUCCESS;
        guard.release();check(!guard.active(GetTickCount64()) && key('W')==key_value,"Close failed to restore movement");
        check(SendMessageW(window.window,WM_LBUTTONDOWN,0,0)==703 && window_clicks==1,"Close failed to restore window button routing");
        check(key(VK_LBUTTON)==0,"Held UI click fired a gameplay action after closing");
        key_value=0;key(VK_LBUTTON);key_value=static_cast<SHORT>(0x8001);
        check(key(VK_LBUTTON)==key_value,"New gameplay click stayed blocked after release");
        check(warp(50,60) && warped==2,"Close did not restore runner recentering");
        raw_value.data.mouse.usFlags=0;raw(&mouse);
        check(mouse.data.mouse.lLastX==80 && mouse.data.mouse.lLastY==-40 && mouse.data.mouse.usButtonFlags==raw_value.data.mouse.usButtonFlags && mouse.data.mouse.ulRawButtons==3,"Close did not restore mouse movement/buttons");
        check(key(VK_ESCAPE)==0,"Close key leaked into game");key_value=0;key(VK_ESCAPE);key_value=static_cast<SHORT>(0x8001);
        check(key(VK_ESCAPE)==key_value,"Exit key stayed blocked after release");
        pad(&output);check(!(output.Gamepad.wButtons&(XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_B)) && output.Gamepad.sThumbLX==17000,"Exit button leaked or analog input stayed blocked");
        pad_value.Gamepad.wButtons=0;pad(&output);pad_value.Gamepad.wButtons=XINPUT_GAMEPAD_A;pad(&output);
        check(output.Gamepad.wButtons==XINPUT_GAMEPAD_A,"New A press stayed blocked");
        const auto pad_at=reinterpret_cast<DWORD(WINAPI*)(DWORD,XINPUT_STATE*)>(*fixture.slots[4]);
        pad_at(1,&output);check(!output.Gamepad.wButtons,"Another controller's release cleared this controller's close barrier");
        pad_value.Gamepad.wButtons=0;pad_at(1,&output);pad_value.Gamepad.wButtons=XINPUT_GAMEPAD_A;pad_at(1,&output);
        check(output.Gamepad.wButtons==XINPUT_GAMEPAD_A,"Second controller remained blocked after release");
        guard.renew(GetTickCount64()-vi_stance::GameInputGuard::lease_ms-1);
        check(!guard.active(GetTickCount64()) && key('W')==key_value,"Stalled UI did not fail open without ticks");
        raw(&mouse);check(mouse.data.mouse.lLastX==80 && mouse.data.mouse.usButtonFlags==raw_value.data.mouse.usButtonFlags,"Expired lease kept raw camera/buttons blocked");
        check(warp(50,60) && warped==3,"Expired lease kept pointer recentering blocked");
        guard.uninstall();for(unsigned i=0;i<fixture.slots.size();++i)check(*fixture.slots[i]==fixture.original[i],"Uninstall did not restore original import");
        check(reinterpret_cast<WNDPROC>(GetWindowLongPtrW(window.window,GWLP_WNDPROC))==original_window,"Uninstall did not restore the window procedure");
        check(guard.install(fixture.base)==255,"Reinstall failed");guard.renew(GetTickCount64());
        check(guard.attach_window(window.window),"Reattach window failed");
        later_window_next=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(window.window,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(&later_window)));
        check(SendMessageW(window.window,WM_KEYDOWN,VK_F6,0)==0,"Later overlay lost F6 reservation");
        later_next=reinterpret_cast<KeyFn>(*fixture.slots[0]);fixture.put(0,reinterpret_cast<void*>(&later_hook));
        later_dispatch_next=reinterpret_cast<DispatchFn>(*fixture.slots[5]);fixture.put(5,reinterpret_cast<void*>(&later_dispatch));
        check(key('W')==0,"Later hook lost our active lock");
        guard.uninstall();check(*fixture.slots[0]==reinterpret_cast<void*>(&later_hook),"Uninstall overwrote another menu's hook");
        check(reinterpret_cast<WNDPROC>(GetWindowLongPtrW(window.window,GWLP_WNDPROC))==later_window,"Uninstall overwrote a later overlay window hook");
        check(SendMessageW(window.window,WM_KEYDOWN,VK_F6,0)==703,"Chained window kept F6 blocked after unload");
        SetWindowLongPtrW(window.window,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(&original_window));
        check(key('W')==key_value,"Chained hook retained lock after unload");
        MSG f6{};f6.message=WM_KEYDOWN;f6.wParam=VK_F6;
        check(reinterpret_cast<DispatchFn>(*fixture.slots[5])(&f6)==123,"Chained dispatch kept F6 reserved after unload");
        prior_menu=true;check(key(VK_RETURN)==0,"Uninstall disabled the prior VISE-like menu lock");
        fixture.put(0,fixture.original[0]);
        fixture.put(5,fixture.original[5]);
        std::cout<<"PASS: UI cursor vs Ctrl raw/right-stick camera, recenter policy, gameplay lock, close click drain, unload/expiry, errors and hook chaining; no game/GPU\n";
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}
}
