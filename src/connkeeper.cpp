#include <windows.h>
#include <wininet.h>
#include <fstream>
#include <sstream>
#include <thread>
#include <chrono>
#include <iomanip>
#include <atomic>
#include <iostream>
#include <vector>
#include <string>
#include <mutex>
#include "resource.h"

const char* INI_FILE_CHAR = "ConnKeeper.ini";
const char* LOG_FILE_CHAR = "ConnKeeper.log";
const char* SECTION_CHAR = "Settings";

std::string iniFilePath; 
std::atomic<bool> isKeepAliveRunning(false);

HWND hMainDlg = NULL; 

const size_t MAX_LOG_LINES = 1000;
std::vector<std::string> logBuffer;
std::mutex logMutex;

struct Config {
    int timeoutSeconds = 20;
    std::string address = "https://ifconfig.me";
    bool enableLogging = false;
};
Config currentConfig;

void Log(const std::string& message) {
    auto now = std::chrono::system_clock::now();
    std::time_t timer = std::chrono::system_clock::to_time_t(now);
    std::tm bt;
    if (localtime_s(&bt, &timer) != 0) return; 
    std::stringstream ss;
    ss << std::put_time(&bt, "%Y-%m-%d %H:%M:%S");
    std::string fullMessage = "[" + ss.str() + "] " + message;
    std::lock_guard<std::mutex> lock(logMutex);
    logBuffer.push_back(fullMessage);
    if (logBuffer.size() > MAX_LOG_LINES) {
        logBuffer.erase(logBuffer.begin());
    }
    if (currentConfig.enableLogging) {
        std::ofstream logfile(LOG_FILE_CHAR, std::ios_base::app);
        if (logfile.is_open()) {
            logfile << fullMessage << std::endl;
        }
    }
    if (hMainDlg) {
        HWND hEdit = GetDlgItem(hMainDlg, IDC_MONITOR_LOG); 
        if (hEdit) {
            int len = GetWindowTextLength(hEdit);
            SendMessageA(hEdit, EM_SETSEL, (WPARAM)len, (LPARAM)len);
            std::string lineWithCRLF = fullMessage + "\r\n";
            SendMessageA(hEdit, EM_REPLACESEL, 0, (LPARAM)lineWithCRLF.c_str()); 
            SendMessageA(hEdit, EM_SCROLLCARET, 0, 0);
        }
    }
}

void GetIniFilePath() {
    char path[MAX_PATH]; 
    DWORD length = GetModuleFileNameA(NULL, path, MAX_PATH);
    if (length > 0) {
        std::string s(path);
        size_t last_slash = s.find_last_of("\\/");
        if (last_slash != std::string::npos) {
            iniFilePath = s.substr(0, last_slash + 1) + INI_FILE_CHAR;
        } else {
            iniFilePath = INI_FILE_CHAR;
        }
    } else {
        iniFilePath = INI_FILE_CHAR;
    }
}

void LoadConfig() {
    GetIniFilePath(); 
    char szTimeout[16];
    char szAddress[512]; 
    char szEnableLog[8];
    GetPrivateProfileStringA(SECTION_CHAR, "timeout", "30", szTimeout, sizeof(szTimeout), iniFilePath.c_str());
    currentConfig.timeoutSeconds = atoi(szTimeout);
    if (currentConfig.timeoutSeconds < 5) {
        currentConfig.timeoutSeconds = 5; 
        Log("Timeout < 5s. Settato a 5s.");
    }
    GetPrivateProfileStringA(SECTION_CHAR, "address", "https://ifconfig.me", szAddress, sizeof(szAddress), iniFilePath.c_str());
    currentConfig.address = szAddress;
    GetPrivateProfileStringA(SECTION_CHAR, "enableLog", "1", szEnableLog, sizeof(szEnableLog), iniFilePath.c_str());
    currentConfig.enableLogging = (atoi(szEnableLog) != 0);
    Log("Configurazione caricata [Timeout: " + std::to_string(currentConfig.timeoutSeconds) + "s, Indirizzo: " + currentConfig.address + 
        ", Logging: " + (currentConfig.enableLogging ? "Attivo" : "Disattivo") + "]");
}

void SaveConfig() {
    if (currentConfig.timeoutSeconds < 5) { currentConfig.timeoutSeconds = 5; }
    std::string timeoutStr = std::to_string(currentConfig.timeoutSeconds);
    std::string enableLogStr = currentConfig.enableLogging ? "1" : "0";
    WritePrivateProfileStringA(SECTION_CHAR, "timeout", timeoutStr.c_str(), iniFilePath.c_str());
    WritePrivateProfileStringA(SECTION_CHAR, "address", currentConfig.address.c_str(), iniFilePath.c_str());
    WritePrivateProfileStringA(SECTION_CHAR, "EnableLog", enableLogStr.c_str(), iniFilePath.c_str());
    Log("Configurazione salvata [Timeout: " + std::to_string(currentConfig.timeoutSeconds) + "s, Indirizzo: " + currentConfig.address + 
        ", Logging: " + (currentConfig.enableLogging ? "Attivo" : "Disattivo") + "]");
}

void PerformKeepAlive() {
    if (isKeepAliveRunning.exchange(true)) {
        Log("ConnKeeper SKIPPED: Operazione precedente ancora in corso.");
        return;
    }
    std::thread([&]() {
        HINTERNET hInternet = NULL;
        HINTERNET hConnect = NULL;
        std::string logStatus;
        DWORD dwStatusCode = 0;
        struct WinInetCleanup {
            HINTERNET* hInternet;
            HINTERNET* hConnect;
            std::atomic<bool>* isRunning;
            ~WinInetCleanup() {
                if (*hConnect) InternetCloseHandle(*hConnect);
                if (*hInternet) InternetCloseHandle(*hInternet);
                *isRunning = false; 
            }
        } cleanup{&hInternet, &hConnect, &isKeepAliveRunning};
        hInternet = InternetOpenA("ConnKeeper-Agent", INTERNET_OPEN_TYPE_DIRECT, NULL, NULL, 0);
        if (hInternet) {
            hConnect = InternetOpenUrlA(hInternet, currentConfig.address.c_str(), NULL, 0, INTERNET_FLAG_RELOAD | INTERNET_FLAG_PRAGMA_NOCACHE | INTERNET_FLAG_SECURE, 0);
            if (hConnect) {
                DWORD dwSize = sizeof(dwStatusCode);
                if (HttpQueryInfo(hConnect, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &dwStatusCode, &dwSize, NULL)) {
                    logStatus = "Call " + currentConfig.address + ". Stato HTTP: " + std::to_string(dwStatusCode);
                } else {
                    logStatus = "ConnKeeper KO. Impossibile ottenere lo stato. Errore: " + std::to_string(GetLastError());
                }
            } else {
                DWORD error = GetLastError();
                logStatus = "ConnKeeper KO. Errore WinINet InternetOpenUrl: " + std::to_string(error) + " (URL formattato correttamente? es. https://google.com/)";
            }
        } else {
            DWORD error = GetLastError();
            logStatus = "ConnKeeper KO. Errore WinINet InternetOpen: " + std::to_string(error);
        }
        Log(logStatus);
    }).detach(); 
}

void UpdateKeepAliveTimer(HWND hWnd) {
    KillTimer(hWnd, IDT_KEEPALIVE_TIMER);
    if (currentConfig.timeoutSeconds > 0) {
        SetTimer(hWnd, IDT_KEEPALIVE_TIMER, currentConfig.timeoutSeconds * 1000U, NULL);
    }
}

void AddTrayIcon(HWND hWnd) {
    NOTIFYICONDATAA nid = {}; 
    nid.cbSize = sizeof(NOTIFYICONDATAA);
    nid.hWnd = hWnd;
    nid.uID = ID_TRAY_ICON;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = WM_USER_SHELLICON;
    nid.hIcon = LoadIcon(GetModuleHandle(NULL), MAKEINTRESOURCE(IDI_MYICON)); 
    strcpy(nid.szTip, "ConnKeeper"); 
    Shell_NotifyIconA(NIM_ADD, &nid); 
}

void RemoveTrayIcon(HWND hWnd) {
    NOTIFYICONDATAA nid = {}; 
    nid.cbSize = sizeof(NOTIFYICONDATAA);
    nid.hWnd = hWnd;
    nid.uID = ID_TRAY_ICON;
    Shell_NotifyIconA(NIM_DELETE, &nid); 
}

void ShowContextMenu(HWND hWnd) {
    POINT pt;
    GetCursorPos(&pt);
    HMENU hMenu = CreatePopupMenu();
    InsertMenuA(hMenu, 0, MF_BYPOSITION | MF_STRING, IDM_SHOW_UI, "Config/Monitor"); 
    InsertMenuA(hMenu, 1, MF_BYPOSITION | MF_SEPARATOR, 0, NULL);
    InsertMenuA(hMenu, 2, MF_BYPOSITION | MF_STRING, IDM_EXIT, "Esci");
    SetForegroundWindow(hWnd);
    TrackPopupMenu(hMenu, TPM_LEFTALIGN | TPM_BOTTOMALIGN | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hWnd, NULL);
    DestroyMenu(hMenu);
}

INT_PTR CALLBACK MainDlgProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam) {
    static HWND hMainWindow = NULL; 
    switch (message) {
        case WM_INITDIALOG: {
            hMainDlg = hDlg;
            hMainWindow = (HWND)lParam;
            SetDlgItemInt(hDlg, IDC_TIMEOUT_EDIT, currentConfig.timeoutSeconds, FALSE);
            SetDlgItemTextA(hDlg, IDC_ADDRESS_EDIT, currentConfig.address.c_str());
            CheckDlgButton(hDlg, IDC_ENABLE_LOG_CHECKBOX, currentConfig.enableLogging ? BST_CHECKED : BST_UNCHECKED);
            HWND hEdit = GetDlgItem(hDlg, IDC_MONITOR_LOG);
            if (hEdit) {
                std::stringstream buffer;
                std::lock_guard<std::mutex> lock(logMutex);
                for (const auto& line : logBuffer) {
                    buffer << line << "\r\n";
                }
                std::string logContent = buffer.str();
                SetWindowTextA(hEdit, logContent.c_str());
                int len = GetWindowTextLength(hEdit);
                SendMessageA(hEdit, EM_SETSEL, (WPARAM)len, (LPARAM)len); 
                SendMessageA(hEdit, EM_SCROLLCARET, 0, 0); 
            }
            return TRUE;
        }
        case WM_COMMAND:
            switch (LOWORD(wParam)) {
                case IDC_SAVE_CONFIG: {
                    BOOL success;
                    int newTimeout = GetDlgItemInt(hDlg, IDC_TIMEOUT_EDIT, &success, FALSE);
                    char newAddress[512];
                    GetDlgItemTextA(hDlg, IDC_ADDRESS_EDIT, newAddress, sizeof(newAddress));
                    bool newEnableLog = IsDlgButtonChecked(hDlg, IDC_ENABLE_LOG_CHECKBOX) == BST_CHECKED;
                    if (success && newTimeout >= 5) {
                        currentConfig.timeoutSeconds = newTimeout;
                        currentConfig.address = newAddress;
                        currentConfig.enableLogging = newEnableLog;
                        SaveConfig();
                        if (hMainWindow) {
                            UpdateKeepAliveTimer(hMainWindow);
                        }
                    } else {
                        MessageBoxA(hDlg, "Timeout non valido. Deve essere un intero >= 5.", "Errore di Configurazione", MB_OK | MB_ICONERROR);
                    }
                    return TRUE;
                }
                case IDCANCEL: 
                    DestroyWindow(hDlg);
                    hMainDlg = NULL;
                    return TRUE;
            }
            break;
        case WM_CLOSE:
            DestroyWindow(hDlg);
            hMainDlg = NULL;
            return TRUE;
    }
    return FALSE;
}

LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_CREATE:
            LoadConfig(); 
            AddTrayIcon(hWnd);
            UpdateKeepAliveTimer(hWnd);
            break;
        case WM_USER_SHELLICON:
            switch (LOWORD(lParam)) {
                case WM_RBUTTONDOWN: 
                    ShowContextMenu(hWnd);
                    break;
                case WM_LBUTTONDBLCLK:
                case WM_LBUTTONDOWN:
                    PostMessage(hWnd, WM_COMMAND, IDM_SHOW_UI, 0); 
                    break;
            }
            break;
        case WM_COMMAND:
            switch (LOWORD(wParam)) {
                case IDM_SHOW_UI:
                    if (hMainDlg == NULL) {
                        hMainDlg = CreateDialogParam(GetModuleHandle(NULL), MAKEINTRESOURCE(IDD_MAIN_UI), hWnd, MainDlgProc, (LPARAM)hWnd);
                        if (hMainDlg) {
                            ShowWindow(hMainDlg, SW_SHOW);
                            SetForegroundWindow(hMainDlg); 
                        } else {
                            DWORD error = GetLastError();
                            Log("ERRORE: Impossibile creare la finestra di dialogo. Codice errore GetLastError(): " + std::to_string(error) + 
                                " (Verifica la compilazione del file .rc)");
                        }
                    } else {
                        SetForegroundWindow(hMainDlg); // Porta in primo piano se è già aperta
                    }
                    break;
                case IDM_EXIT:
                    PostMessage(hWnd, WM_CLOSE, 0, 0); 
                    break;
            }
            break;
        case WM_TIMER:
            if (wParam == IDT_KEEPALIVE_TIMER) {
                PerformKeepAlive();
            }
            break;
        case WM_CLOSE:
            if (hMainDlg) DestroyWindow(hMainDlg);
            RemoveTrayIcon(hWnd); 
            DestroyWindow(hWnd);
            break;
        case WM_DESTROY:
            PostQuitMessage(0);
            break;
    }
    return DefWindowProc(hWnd, message, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    const char CLASS_NAME[] = "ConnKeeperClass";
    WNDCLASSEXA wc = {};
    wc.cbSize = sizeof(WNDCLASSEXA);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = CLASS_NAME;
    if (!RegisterClassExA(&wc)) {
        return 0;
    }
    HWND hMainWnd = CreateWindowExA(0, CLASS_NAME, "ConnKeeper", 0, CW_USEDEFAULT, CW_USEDEFAULT, 0, 0, NULL, NULL, hInstance, NULL);
    if (!hMainWnd) {
        return 0;
    }
    MSG Msg;
    while (GetMessageA(&Msg, NULL, 0, 0) > 0) {
        if (!IsDialogMessage(hMainDlg, &Msg)) { 
            TranslateMessage(&Msg);
            DispatchMessage(&Msg);
        }
    }
    return (int)Msg.wParam;
}
