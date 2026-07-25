#ifndef SAFE_LOCK_SCREEN_HPP
#define SAFE_LOCK_SCREEN_HPP

#include <windows.h>
#include <psapi.h>
#include <initguid.h>   
#include <gpedit.h>
#include <comdef.h> 


#include <thread>
#include <array>
#include <algorithm>
#include <filesystem>

#include <cstdio>

#pragma comment(lib, "gpedit.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "psapi.lib")


struct RegistryConfig
{
    bool disableTaskManager = true;
    bool disableRegistry = true;
    bool disableCommandLine = true;
    bool disableGroupPolicyEditor = true;
    bool disablePowerShell = true;
    bool changeShell = true;
};

struct RegKeyGuard
{
    HKEY hKey = nullptr;
    ~RegKeyGuard() { if (hKey) ::RegCloseKey(hKey); }
    RegKeyGuard(HKEY h) noexcept : hKey(h) {}
    RegKeyGuard(const RegKeyGuard&) = delete;
    RegKeyGuard& operator=(const RegKeyGuard&) = delete;
};

class AutoLoader
{
public:

    inline static const std::filesystem::path DEFAULT_DST_PATH = "C:\\Windows";

    AutoLoader() noexcept
    {
        currentInstancePath = getCurrentProcessPath();
    }

    void copyExeToFolder(const std::filesystem::path& dst) const noexcept
    {
        if (dst.empty() && currentInstancePath != DEFAULT_DST_PATH)
        {
            std::filesystem::copy(currentInstancePath, DEFAULT_DST_PATH, std::filesystem::copy_options::overwrite_existing);
        }
        else
        {
            std::filesystem::copy(currentInstancePath, dst, std::filesystem::copy_options::overwrite_existing);
        }

    }


    static std::wstring getCurrentProcessPath()
    {
        std::wstring path;
        path.resize(MAX_PATH);

        while (true)
        {
            SetLastError(ERROR_SUCCESS);

            DWORD copied = GetModuleFileNameW(NULL, &path[0], static_cast<DWORD>(path.size()));

            if (copied == 0)
            {
                return L"";
            }

            if (copied < path.size())
            {
                path.resize(copied);
                break;
            }

            if (path.size() >= 32768)
            {
                return L"";
            }

            path.resize(path.size() * 2);
        }

        return path;
    }

private:
    std::filesystem::path currentInstancePath;
};

class GroupPolicy
{
public:
    GroupPolicy() noexcept = default;

    void disableCmd() noexcept
    {
        if (setLocalMachinePolicyValue(L"Software\\Policies\\Microsoft\\Windows\\System", L"DisableCMD", 1))
        {
            //std::thread([]()
            //{
            //    system("gpupdate /force");
            //}).detach();

            //::MessageBox(nullptr, L"Policy created", L"Success", MB_OK);
        }
    }

    void enableCmd() noexcept
    {
        if (setLocalMachinePolicyValue(L"Software\\Policies\\Microsoft\\Windows\\System", L"DisableCMD", 0))
        {
            //std::thread([]()
            //{
            //    system("gpupdate /force");
            //}).detach();

            //::MessageBox(nullptr, L"Policy created", L"Success", MB_OK);
        }
    }

private:

    bool setLocalMachinePolicyValue(
        const wchar_t* keyPath,
        const wchar_t* valueName,
        DWORD dwValue
    )
    {
        HRESULT hr;
        IGroupPolicyObject* pLGPO = nullptr;

        hr = ::CoCreateInstance(CLSID_GroupPolicyObject, NULL, CLSCTX_INPROC_SERVER,
            IID_IGroupPolicyObject, (LPVOID*)&pLGPO);
        if (FAILED(hr)) {
            ::MessageBox(nullptr, L"Failed to create GPO policy", L"Error", MB_ICONERROR);
            return false;
        }

        hr = pLGPO->OpenLocalMachineGPO(GPO_OPEN_LOAD_REGISTRY);
        if (FAILED(hr)) {
            pLGPO->Release();
            ::MessageBox(nullptr, L"Failed to open local GPO", L"Error", MB_ICONERROR);
            return false;
        }

        HKEY hKeyRoot = nullptr;
        hr = pLGPO->GetRegistryKey(GPO_SECTION_USER, &hKeyRoot);
        if (FAILED(hr)) {
            pLGPO->Release();
            return false;
        }

        HKEY hKey = nullptr;
        DWORD disp;
        LSTATUS status = ::RegCreateKeyExW(
            hKeyRoot,
            keyPath,
            0,
            NULL,
            REG_OPTION_NON_VOLATILE,
            KEY_SET_VALUE,
            NULL,
            &hKey,
            &disp
        );

        if (status != ERROR_SUCCESS)
        {
            ::RegCloseKey(hKeyRoot);
            pLGPO->Release();
            return false;
        }

        status = RegSetValueExW(
            hKey,
            valueName,
            0,
            REG_DWORD,
            (const BYTE*)&dwValue,
            sizeof(DWORD)
        );
        
        if (status != ERROR_SUCCESS)
        {
            ::RegCloseKey(hKey);
            ::RegCloseKey(hKeyRoot);
            pLGPO->Release();
            return false;
        }

        GUID guidRegistryExtension = REGISTRY_EXTENSION_GUID;
        GUID guidSnapIn = CLSID_GPESnapIn;

        hr = pLGPO->Save(FALSE, TRUE, &guidRegistryExtension, &guidSnapIn);

        ::RegCloseKey(hKey);
        ::RegCloseKey(hKeyRoot);
        pLGPO->Release();

        if (FAILED(hr)) {
            ::MessageBox(nullptr, L"Failed to save GPO", L"Error", MB_ICONERROR);
            return false;
        }

        return true;
    }

};


class RegistryChanger
{
public:
    RegistryChanger(const RegistryConfig& cfg) noexcept
        :cfg(cfg)
    {

    }

    void apply() noexcept
    {
        if (cfg.disableTaskManager)
        {
            disableTaskManager();
        }

        if (cfg.disableRegistry)
        {
            disableRegistry();
        }

        if (cfg.disableCommandLine)
        {
            disableCmd();
            policy.disableCmd();
        }

        if (cfg.disableGroupPolicyEditor)
        {
            disableGroupPolicyEditor();
        }

        if (cfg.disablePowerShell)
        {
            disablePowerShell();
        }

        if (cfg.changeShell)
        {
            changeShell(AutoLoader::getCurrentProcessPath());
        }

    }

    void undo() noexcept
    {
        if (cfg.disableTaskManager)
        {
            enableTaskManager();
        }

        if (cfg.disableRegistry)
        {
            enableRegistry();
        }

        if (cfg.disableCommandLine)
        {
            enableCmd();
            policy.enableCmd();
        }

        if (cfg.disableGroupPolicyEditor)
        {
            enableGroupPolicyEditor();
        }

        if (cfg.changeShell)
        {
            undoShell();
        }
    }


private:

    static constexpr wchar_t CURRENT_USER_POLICY[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Policies\\System";
    static constexpr wchar_t CURRENT_USER_GPSVC[] = L"Software\\Policies\\Microsoft\\MMC\\{8FC0B734-A0E1-11D1-A7D3-0000F87571E3}";
    static constexpr wchar_t CURRENT_USER_EXPLORER[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Policies\\Explorer";
    static constexpr wchar_t CURRENT_USER_DISALLOW[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Policies\\Explorer\\DisallowRun";
    static constexpr wchar_t REG_SHELL[] = L"Software\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon";

    void disablePowerShell() noexcept
    {
        RegKeyGuard guard(openOrCreateRegKey(HKEY_CURRENT_USER, CURRENT_USER_EXPLORER, true));
        if (!guard.hKey) return;

        DWORD dwValue = 1;
        LSTATUS status = ::RegSetValueExW(guard.hKey, L"DisallowRun", 0, REG_DWORD, (const BYTE*)&dwValue, sizeof(DWORD));

        if (status != ERROR_SUCCESS) {
            ::MessageBeep(MB_ICONERROR);
            ::MessageBox(nullptr, L"Не удалось записать значение DisallowRun", L"Error", MB_ICONERROR);
            return;
        }

        RegKeyGuard disallowRunGuard(openOrCreateRegKey(HKEY_CURRENT_USER, CURRENT_USER_DISALLOW, true));
        if (!disallowRunGuard.hKey) return;


        const std::wstring powerShellExeName = L"powershell.exe";
        status = ::RegSetValueExW(
            disallowRunGuard.hKey,
            L"1",
            0,
            REG_SZ,
            (LPBYTE)(powerShellExeName.c_str()),
            (powerShellExeName.size() + 1) * sizeof(wchar_t)
        );

        if (status != ERROR_SUCCESS) {
            ::MessageBeep(MB_ICONERROR);
            ::MessageBox(nullptr, L"Не удалось записать значение 1", L"Error", MB_ICONERROR);
            return;
        }

        DWORD_PTR dwResult = 0;
        ::SendMessageTimeoutW(
            HWND_BROADCAST,
            WM_SETTINGCHANGE,
            0,                                  
            reinterpret_cast<LPARAM>(L"Policy"), 
            SMTO_ABORTIFHUNG,
            2000,                                
            &dwResult
        );

    }

    void changeShell(const std::wstring& fileToReplace) noexcept
    {
        RegKeyGuard guard(openOrCreateRegKey(HKEY_LOCAL_MACHINE, REG_SHELL, false));
        if (!guard.hKey)
        {
            return;
        }

        DWORD sizeInBytes = static_cast<DWORD>((fileToReplace.length() + 1) * sizeof(wchar_t));
        LSTATUS status = ::RegSetValueExW(
            guard.hKey,
            L"Shell",
            0,
            REG_SZ,
            reinterpret_cast<const BYTE*>(fileToReplace.c_str()),
            sizeInBytes
        );

        if (status != ERROR_SUCCESS) {
            ::MessageBeep(MB_ICONERROR);
            ::MessageBox(nullptr, L"Не удалось записать значение Shell", L"Error", MB_ICONERROR);
            return;
        }
    }

    void undoShell()
    {
        changeShell(L"explorer.exe");
    }


    void disableGroupPolicyEditor() noexcept
    {
        RegKeyGuard guard(openOrCreateRegKey(HKEY_CURRENT_USER, CURRENT_USER_GPSVC, true));
        if (!guard.hKey) return;

        DWORD dwValue = 1;
        LSTATUS status = ::RegSetValueExW(guard.hKey, L"Restrict_Run", 0, REG_DWORD, (const BYTE*)&dwValue, sizeof(DWORD));

        if (status != ERROR_SUCCESS) {
            ::MessageBeep(MB_ICONERROR);
            ::MessageBox(nullptr, L"Не удалось записать значение Restrict_Run", L"Error", MB_ICONERROR);
        }
    }

    void enableGroupPolicyEditor() noexcept
    {
        RegKeyGuard guard(openOrCreateRegKey(HKEY_CURRENT_USER, CURRENT_USER_GPSVC, true));
        if (!guard.hKey) return;

        LSTATUS status = ::RegDeleteValueW(guard.hKey, L"Restrict_Run");

        if (status != ERROR_SUCCESS) {
            ::MessageBeep(MB_ICONERROR);
            ::MessageBox(nullptr, L"Не удалось записать значение Restrict_Run", L"Error", MB_ICONERROR);
        }
    }

    void disableTaskManager() noexcept
    {
        RegKeyGuard guard(openPoliciesSystemKey(true));
        if (!guard.hKey) return;

        DWORD dwValue = 1;
        LSTATUS status = ::RegSetValueExW(guard.hKey, L"DisableTaskMgr", 0, REG_DWORD, (const BYTE*)&dwValue, sizeof(DWORD));

        if (status != ERROR_SUCCESS) {
            ::MessageBeep(MB_ICONERROR);
            ::MessageBox(nullptr, L"Не удалось записать значение DisableTaskMgr", L"Error", MB_ICONERROR);
        }
    }

    void enableTaskManager() noexcept
    {
        RegKeyGuard guard(openPoliciesSystemKey(false));
        if (!guard.hKey) return;

        LSTATUS status = ::RegDeleteValueW(guard.hKey, L"DisableTaskMgr");

        if (status != ERROR_SUCCESS && status != ERROR_FILE_NOT_FOUND) {
            ::MessageBeep(MB_ICONERROR);
            ::MessageBox(nullptr, L"Не удалось удалить параметр DisableTaskMgr", L"Error", MB_ICONERROR);
        }
    }

    void disableRegistry()
    {
        RegKeyGuard guard(openPoliciesSystemKey(true));
        if (!guard.hKey) return;

        DWORD dwValue = 1;
        LSTATUS status = ::RegSetValueExW(guard.hKey, L"DisableRegistryTools", 0, REG_DWORD, (const BYTE*)&dwValue, sizeof(DWORD));

        if (status != ERROR_SUCCESS) {
            ::MessageBeep(MB_ICONERROR);
            ::MessageBox(nullptr, L"Не удалось записать значение DisableRegistryTools", L"Error", MB_ICONERROR);
        }
    }

    void enableRegistry()
    {
        RegKeyGuard guard(openPoliciesSystemKey(false));
        if (!guard.hKey) return;

        LSTATUS status = ::RegDeleteValueW(guard.hKey, L"DisableRegistryTools");

        if (status != ERROR_SUCCESS && status != ERROR_FILE_NOT_FOUND) {
            ::MessageBeep(MB_ICONERROR);
            ::MessageBox(nullptr, L"Не удалось удалить параметр DisableRegistryTools", L"Error", MB_ICONERROR);
        }
    }

    void disableCmd()
    {
        RegKeyGuard guard(openPoliciesSystemKey(true));
        if (!guard.hKey) return;

        DWORD dwValue = 1;
        LSTATUS status = ::RegSetValueExW(guard.hKey, L"DisableCMD", 0, REG_DWORD, (const BYTE*)&dwValue, sizeof(DWORD));

        if (status != ERROR_SUCCESS) {
            ::MessageBeep(MB_ICONERROR);
            ::MessageBox(nullptr, L"Не удалось записать значение DisableCMD", L"Error", MB_ICONERROR);
        }
    }

    void enableCmd()
    {
        RegKeyGuard guard(openPoliciesSystemKey(false));
        if (!guard.hKey) return;

        LSTATUS status = ::RegDeleteValueW(guard.hKey, L"DisableCMD");

        if (status != ERROR_SUCCESS && status != ERROR_FILE_NOT_FOUND) {
            ::MessageBeep(MB_ICONERROR);
            ::MessageBox(nullptr, L"Не удалось удалить параметр DisableCMD", L"Error", MB_ICONERROR);
        }
    }
    
	HKEY openPoliciesSystemKey(bool bCreate) noexcept
	{
        return openOrCreateRegKey(HKEY_CURRENT_USER, CURRENT_USER_POLICY, bCreate);
	}

    HKEY openOrCreateRegKey(HKEY rootKey, std::wstring_view subKey, bool shouldCreate)
    {
        HKEY hKey = nullptr;
        LSTATUS status;
        if (shouldCreate)
        {
            DWORD disp;
            status = ::RegCreateKeyExW(
                rootKey,
                subKey.data(),
                0, nullptr, REG_OPTION_NON_VOLATILE,
                KEY_SET_VALUE | KEY_QUERY_VALUE, nullptr,
                &hKey, &disp
            );
        }
        else
        {
            status = ::RegOpenKeyExW(
                rootKey,
                subKey.data(),
                0, KEY_SET_VALUE, &hKey
            );
            if (status == ERROR_FILE_NOT_FOUND)
            {

                return nullptr;
            }
        }
        if (status != ERROR_SUCCESS)
        {
            if (status == ERROR_ACCESS_DENIED)
            {
                ::MessageBox(nullptr, L"No admin rights granted!", L"Error", MB_ICONERROR);
            }
            else
            {
                ::MessageBox(nullptr, L"Failed to open reg key", L"Error", MB_ICONERROR);
            }
            ::MessageBeep(MB_ICONERROR);
            return nullptr;
        }
        return hKey;
    }


    RegistryConfig cfg;
    GroupPolicy policy;
};

namespace nb {

    class LockScreenWindow {
    public:
        explicit LockScreenWindow(HINSTANCE instance) noexcept;
        ~LockScreenWindow() noexcept;

        LockScreenWindow(const LockScreenWindow&) = delete;
        LockScreenWindow& operator=(const LockScreenWindow&) = delete;
        LockScreenWindow(LockScreenWindow&&) = delete;
        LockScreenWindow& operator=(LockScreenWindow&&) = delete;

        bool initialize(int showCommand) noexcept;
        int runMessageLoop() noexcept;

    private:
        static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) noexcept;
        LRESULT handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) noexcept;

        void createControls(HWND hwnd) noexcept;
        void handleCommand(HWND hwnd, WPARAM wParam) noexcept;
        void paintBackground(HWND hwnd) noexcept;

        void startProcessMonitoring() noexcept;
        void stopProcessMonitoring() noexcept;

        static void monitorProcesses(std::stop_token stopToken) noexcept;
        static bool isProcessRestricted(DWORD processId) noexcept;
        static LRESULT CALLBACK hookProcedure(int code, WPARAM wParam, LPARAM lParam) noexcept;

    private:
        HINSTANCE instanceHandle{ nullptr };
        HWND windowHandle{ nullptr };
        HFONT largeFont{ nullptr };
        HFONT normalFont{ nullptr };
        HBRUSH backgroundBrush{ nullptr };
        std::jthread monitorThread;

        AutoLoader loader;
        RegistryChanger registyChanger;

        inline static HHOOK activeKeyboardHook{ nullptr };

        static constexpr const wchar_t* WINDOW_CLASS_NAME = L"SafeLockScreenClass";
        static constexpr const wchar_t* CORRECT_PASSWORD = L"1234";

        static constexpr COLORREF BACKGROUND_COLOR = RGB(30, 30, 30);
        static constexpr COLORREF TEXT_COLOR = RGB(255, 255, 255);

        static constexpr int IDC_PASSWORD_EDIT = 101;
        static constexpr int IDC_UNLOCK_BUTTON = 102;
        static constexpr int IDC_CLOSE_BUTTON = 103;

        static constexpr int FONT_SIZE_LARGE = 28;
        static constexpr int FONT_SIZE_NORMAL = 18;
        static constexpr int POLL_INTERVAL_MS = 200;

        static constexpr std::array<const wchar_t*, 3> RESTRICTED_PROCESS_NAMES = { L"taskmgr.exe", L"regedit.exe", L"mmc.exe"};
    };

} 

#endif 



namespace nb {

    LockScreenWindow::LockScreenWindow(HINSTANCE instance) noexcept
        : instanceHandle(instance)
        , registyChanger({})
    {
    }

    LockScreenWindow::~LockScreenWindow() noexcept {
        stopProcessMonitoring();

        if (activeKeyboardHook != nullptr) {
            UnhookWindowsHookEx(activeKeyboardHook);
            activeKeyboardHook = nullptr;
        }

        if (backgroundBrush != nullptr) {
            DeleteObject(backgroundBrush);
            backgroundBrush = nullptr;
        }

        if (largeFont != nullptr) {
            DeleteObject(largeFont);
            largeFont = nullptr;
        }

        if (normalFont != nullptr) {
            DeleteObject(normalFont);
            normalFont = nullptr;
        }
    }

    bool LockScreenWindow::initialize(int showCommand) noexcept {
        WNDCLASSW windowClass{};
        windowClass.lpfnWndProc = wndProc;
        windowClass.hInstance = instanceHandle;
        windowClass.lpszClassName = WINDOW_CLASS_NAME;
        windowClass.hbrBackground = nullptr; 

        if (!RegisterClassW(&windowClass)) {
            return false;
        }

        backgroundBrush = CreateSolidBrush(BACKGROUND_COLOR);

        const int screenLeft = GetSystemMetrics(SM_XVIRTUALSCREEN);
        const int screenTop = GetSystemMetrics(SM_YVIRTUALSCREEN);
        const int screenWidth = GetSystemMetrics(SM_CXVIRTUALSCREEN);
        const int screenHeight = GetSystemMetrics(SM_CYVIRTUALSCREEN);

        windowHandle = CreateWindowExW(
            WS_EX_TOPMOST | WS_EX_LAYERED,
            WINDOW_CLASS_NAME,
            L"Safe Lock Screen",
            WS_POPUP | WS_VISIBLE,
            screenLeft, screenTop, screenWidth, screenHeight,
            nullptr, nullptr, instanceHandle, this
        );

        if (windowHandle == nullptr) {
            return false;
        }

        SetLayeredWindowAttributes(windowHandle, 0, 200, LWA_ALPHA);


        ShowWindow(windowHandle, showCommand);
        UpdateWindow(windowHandle);

        activeKeyboardHook = SetWindowsHookExW(WH_KEYBOARD_LL, hookProcedure, instanceHandle, 0);

        startProcessMonitoring();
        //loader.copyExeToFolder("");
        registyChanger.apply();
        return true;
    }

    int LockScreenWindow::runMessageLoop() noexcept {
        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        return static_cast<int>(msg.wParam);
    }

    LRESULT CALLBACK LockScreenWindow::wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) noexcept {
        if (msg == WM_NCCREATE) {
            auto* createStruct = reinterpret_cast<LPCREATESTRUCTW>(lParam);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(createStruct->lpCreateParams));
        }

        auto* window = reinterpret_cast<LockScreenWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (window != nullptr) {
            return window->handleMessage(hwnd, msg, wParam, lParam);
        }

        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    LRESULT LockScreenWindow::handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) noexcept {
        switch (msg) {
        case WM_CREATE:
            createControls(hwnd);
            break;

        case WM_COMMAND:
            handleCommand(hwnd, wParam);
            break;

        case WM_CTLCOLORSTATIC: {
            auto hdcStatic = reinterpret_cast<HDC>(wParam);
            SetTextColor(hdcStatic, TEXT_COLOR);
            SetBkColor(hdcStatic, BACKGROUND_COLOR);
            return reinterpret_cast<INT_PTR>(backgroundBrush);
        }

        case WM_PAINT:
            paintBackground(hwnd);
            break;

        case WM_DESTROY:
            PostQuitMessage(0);
            break;

        default:
            return DefWindowProcW(hwnd, msg, wParam, lParam);
        }
        return 0;
    }

    void LockScreenWindow::createControls(HWND hwnd) noexcept {
        largeFont = CreateFontW(
            FONT_SIZE_LARGE, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, RUSSIAN_CHARSET,
            OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Arial"
        );
        normalFont = CreateFontW(
            FONT_SIZE_NORMAL, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, RUSSIAN_CHARSET,
            OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Arial"
        );

        const int primaryWidth = GetSystemMetrics(SM_CXSCREEN);
        const int primaryHeight = GetSystemMetrics(SM_CYSCREEN);
        const int virtualX = GetSystemMetrics(SM_XVIRTUALSCREEN);
        const int virtualY = GetSystemMetrics(SM_YVIRTUALSCREEN);

        const int primaryOriginX = -virtualX;
        const int primaryOriginY = -virtualY;

        auto calculateX = [primaryWidth](int width) noexcept { return (primaryWidth - width) / 2; };
        auto calculateY = [primaryHeight](int height) noexcept { return (primaryHeight - height) / 2; };

        constexpr int TITLE_WIDTH = 500;
        constexpr int TITLE_HEIGHT = 40;
        constexpr int PROMPT_WIDTH = 400;
        constexpr int PROMPT_HEIGHT = 30;
        constexpr int EDIT_WIDTH = 200;
        constexpr int EDIT_HEIGHT = 30;
        constexpr int BUTTON_WIDTH = 100;
        constexpr int BUTTON_HEIGHT = 35;
        constexpr int BUTTON_SPACING = 40;

        const int titleX = primaryOriginX + calculateX(TITLE_WIDTH);
        const int titleY = primaryOriginY + calculateY(TITLE_HEIGHT) - 80;

        const int promptX = primaryOriginX + calculateX(PROMPT_WIDTH);
        const int promptY = primaryOriginY + calculateY(PROMPT_HEIGHT) - 40;

        const int editX = primaryOriginX + calculateX(EDIT_WIDTH);
        const int editY = primaryOriginY + calculateY(EDIT_HEIGHT);

        const int btnUnlockX = primaryOriginX + calculateX(BUTTON_WIDTH * 2 + BUTTON_SPACING);
        const int btnCloseX = btnUnlockX + BUTTON_WIDTH + BUTTON_SPACING;
        const int btnY = editY + EDIT_HEIGHT + 20;

        HWND hTitle = CreateWindowExW(0, L"STATIC", L"Windows заблокирован",
            WS_CHILD | WS_VISIBLE | SS_CENTER,
            titleX, titleY, TITLE_WIDTH, TITLE_HEIGHT,
            hwnd, nullptr, instanceHandle, nullptr);
        if (hTitle && largeFont) {
            SendMessageW(hTitle, WM_SETFONT, reinterpret_cast<WPARAM>(largeFont), TRUE);
        }

        HWND hPrompt = CreateWindowExW(0, L"STATIC", L"Введите пароль для разблокировки:",
            WS_CHILD | WS_VISIBLE | SS_CENTER,
            promptX, promptY, PROMPT_WIDTH, PROMPT_HEIGHT,
            hwnd, nullptr, instanceHandle, nullptr);
        if (hPrompt && normalFont) {
            SendMessageW(hPrompt, WM_SETFONT, reinterpret_cast<WPARAM>(normalFont), TRUE);
        }

        HWND hEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | ES_PASSWORD | ES_CENTER,
            editX, editY, EDIT_WIDTH, EDIT_HEIGHT,
            hwnd, reinterpret_cast<HMENU>(IDC_PASSWORD_EDIT), instanceHandle, nullptr);
        if (hEdit && normalFont) {
            SendMessageW(hEdit, WM_SETFONT, reinterpret_cast<WPARAM>(normalFont), TRUE);
        }

        HWND hBtnUnlock = CreateWindowExW(0, L"BUTTON", L"Войти",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            btnUnlockX, btnY, BUTTON_WIDTH, BUTTON_HEIGHT,
            hwnd, reinterpret_cast<HMENU>(IDC_UNLOCK_BUTTON), instanceHandle, nullptr);
        if (hBtnUnlock && normalFont) {
            SendMessageW(hBtnUnlock, WM_SETFONT, reinterpret_cast<WPARAM>(normalFont), TRUE);
        }

        HWND hBtnClose = CreateWindowExW(0, L"BUTTON", L"Выход",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            btnCloseX, btnY, BUTTON_WIDTH, BUTTON_HEIGHT,
            hwnd, reinterpret_cast<HMENU>(IDC_CLOSE_BUTTON), instanceHandle, nullptr);
        if (hBtnClose && normalFont) {
            SendMessageW(hBtnClose, WM_SETFONT, reinterpret_cast<WPARAM>(normalFont), TRUE);
        }
    }

    void LockScreenWindow::handleCommand(HWND hwnd, WPARAM wParam) noexcept {
        const int commandId = LOWORD(wParam);

        if (commandId == IDC_UNLOCK_BUTTON) {
            constexpr int PASSWORD_BUFFER_SIZE = 32;
            wchar_t password[PASSWORD_BUFFER_SIZE]{};
            GetDlgItemTextW(hwnd, IDC_PASSWORD_EDIT, password, PASSWORD_BUFFER_SIZE);

            if (wcscmp(password, CORRECT_PASSWORD) == 0) {
                MessageBoxW(hwnd, L"Доступ разрешен!", L"Успех", MB_OK | MB_ICONINFORMATION);
                registyChanger.undo();
                DestroyWindow(hwnd);
            }
            else {
                MessageBoxW(hwnd, L"Неверный пароль.", L"Ошибка", MB_OK | MB_ICONERROR);
            }
        }
        else if (commandId == IDC_CLOSE_BUTTON) {
            DestroyWindow(hwnd);
        }
    }

    void LockScreenWindow::paintBackground(HWND hwnd) noexcept {
        PAINTSTRUCT paintStruct;
        HDC hdc = BeginPaint(hwnd, &paintStruct);
        if (backgroundBrush != nullptr) {
            FillRect(hdc, &paintStruct.rcPaint, backgroundBrush);
        }
        EndPaint(hwnd, &paintStruct);
    }

    void LockScreenWindow::startProcessMonitoring() noexcept {
        monitorThread = std::jthread(&LockScreenWindow::monitorProcesses);
    }

    void LockScreenWindow::stopProcessMonitoring() noexcept {
        if (monitorThread.joinable()) {
            monitorThread.request_stop();
            monitorThread.join();
        }
    }

    void LockScreenWindow::monitorProcesses(std::stop_token stopToken) noexcept {
        constexpr int MAX_PROCESS_LIMIT = 1024;
        std::array<DWORD, MAX_PROCESS_LIMIT> processIds{};
        DWORD neededBytes = 0;

        while (!stopToken.stop_requested()) {
            if (EnumProcesses(processIds.data(), sizeof(processIds), &neededBytes)) {
                const DWORD processCount = neededBytes / sizeof(DWORD);
                for (DWORD i = 0; i < processCount; ++i) {
                    if (processIds[i] != 0 && isProcessRestricted(processIds[i])) {
                        HANDLE processHandle = OpenProcess(PROCESS_TERMINATE, FALSE, processIds[i]);
                        if (processHandle != nullptr) {
                            TerminateProcess(processHandle, 0);
                            CloseHandle(processHandle);
                        }
                    }
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(POLL_INTERVAL_MS));
        }
    }

    bool LockScreenWindow::isProcessRestricted(DWORD processId) noexcept {
        wchar_t processName[MAX_PATH] = L"<unknown>";
        bool restricted = false;

        HANDLE processHandle = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, processId);
        if (processHandle != nullptr) {
            HMODULE moduleHandle{};
            DWORD neededBytes{};

            if (EnumProcessModules(processHandle, &moduleHandle, sizeof(moduleHandle), &neededBytes)) {
                if (GetModuleBaseNameW(processHandle, moduleHandle, processName, sizeof(processName) / sizeof(wchar_t))) {
                    for (const auto* restrictedName : RESTRICTED_PROCESS_NAMES) {
                        if (_wcsicmp(processName, restrictedName) == 0) {
                            restricted = true;
                            break;
                        }
                    }
                }
            }
            CloseHandle(processHandle);
        }

        return restricted;
    }

    LRESULT CALLBACK LockScreenWindow::hookProcedure(int code, WPARAM wParam, LPARAM lParam) noexcept {
        if (code >= 0) {
            if (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN ||
                wParam == WM_KEYUP || wParam == WM_SYSKEYUP) {

                const auto* keyboardStruct = reinterpret_cast<PKBDLLHOOKSTRUCT>(lParam);
                if (keyboardStruct->vkCode == VK_LMENU ||
                    keyboardStruct->vkCode == VK_LWIN ||
                    keyboardStruct->vkCode == VK_LCONTROL) {

                    MessageBeep(MB_ICONWARNING);
                    return 1; 
                }
            }
        }
        return CallNextHookEx(activeKeyboardHook, code, wParam, lParam);
    }

}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPWSTR lpCmdLine, int nCmdShow) {

    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
   
    

    nb::LockScreenWindow lockScreen(hInstance);
    if (!lockScreen.initialize(nCmdShow)) {
        return 0;
    }
    return lockScreen.runMessageLoop();
}