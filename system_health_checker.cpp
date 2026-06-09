// ============================================================
//  TASK MANAGER – System Health Monitor
//  Language : C++ (Procedural / Basic Style — No OOP)
//  Standard : C++17
// ============================================================
#undef UNICODE
#undef _UNICODE
#include <iostream>
#include <iomanip>
#include <string>
#include <cstdlib>
#include <ctime>
#include <cstring>
#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <conio.h>
#include <fstream>
#include <sstream>

using namespace std;

// ── Constants ──────────────────────────────────────────────
const int MAX_PROCESSES = 256;
const int REFRESH_SECS = 2;

// ── Simple Process Record (plain struct, no methods) ───────
struct ProcessInfo {
    int    pid;
    char   name[128];
    char   state;       // R=Running S=Sleeping Z=Zombie
    long   vmRSS_KB;    // Resident Set Size
    float  cpuPercent;
};

// ── Global arrays (procedural style) ───────────────────────
ProcessInfo g_processes[MAX_PROCESSES];
int         g_processCount = 0;

// ══════════════════════════════════════════════════════════
//  FUNCTION : clearScreen
// ══════════════════════════════════════════════════════════
void clearScreen() {
    system("cls");
}

// ══════════════════════════════════════════════════════════
//  FUNCTION : getSystemInfo
//  Reads Windows memory APIs and uptime.
// ══════════════════════════════════════════════════════════
void getSystemInfo(long& totalMem_KB,
    long& freeMem_KB,
    long& usedMem_KB,
    long& uptimeSecs) {
    MEMORYSTATUSEX memInfo;
    memInfo.dwLength = sizeof(memInfo);
    if (GlobalMemoryStatusEx(&memInfo)) {
        totalMem_KB = (long)(memInfo.ullTotalPhys / 1024);
        freeMem_KB = (long)(memInfo.ullAvailPhys / 1024);
        usedMem_KB = totalMem_KB - freeMem_KB;
    }
    else {
        totalMem_KB = freeMem_KB = usedMem_KB = 0;
    }
    uptimeSecs = (long)(GetTickCount64() / 1000);
}

// ══════════════════════════════════════════════════════════
//  FUNCTION : getCpuUsage
//  Uses Windows GetSystemTimes() to compute CPU % over one second.
// ══════════════════════════════════════════════════════════
float getCpuUsage() {
    FILETIME idle1, kernel1, user1;
    FILETIME idle2, kernel2, user2;

    if (!GetSystemTimes(&idle1, &kernel1, &user1))
        return 0.0f;

    Sleep(1000);

    if (!GetSystemTimes(&idle2, &kernel2, &user2))
        return 0.0f;

    ULONGLONG idleTime1 = ((ULONGLONG)idle1.dwHighDateTime << 32) | idle1.dwLowDateTime;
    ULONGLONG idleTime2 = ((ULONGLONG)idle2.dwHighDateTime << 32) | idle2.dwLowDateTime;
    ULONGLONG kernelTime1 = ((ULONGLONG)kernel1.dwHighDateTime << 32) | kernel1.dwLowDateTime;
    ULONGLONG kernelTime2 = ((ULONGLONG)kernel2.dwHighDateTime << 32) | kernel2.dwLowDateTime;
    ULONGLONG userTime1 = ((ULONGLONG)user1.dwHighDateTime << 32) | user1.dwLowDateTime;
    ULONGLONG userTime2 = ((ULONGLONG)user2.dwHighDateTime << 32) | user2.dwLowDateTime;

    ULONGLONG idleDiff = idleTime2 - idleTime1;
    ULONGLONG totalDiff = (kernelTime2 - kernelTime1) + (userTime2 - userTime1);

    if (totalDiff == 0) return 0.0f;
    return 100.0f * (float)(totalDiff - idleDiff) / (float)totalDiff;
}

// ══════════════════════════════════════════════════════════
//  FUNCTION : readProcessList
//  Enumerates Windows processes and reads memory usage.
// ══════════════════════════════════════════════════════════
void readProcessList() {
    g_processCount = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;

    PROCESSENTRY32 pe;
    pe.dwSize = sizeof(pe);
    if (!Process32First(snap, &pe)) {
        CloseHandle(snap);
        return;
    }

    do {
        if (g_processCount >= MAX_PROCESSES) break;

        ProcessInfo& p = g_processes[g_processCount];
        p.pid = pe.th32ProcessID;
        p.state = 'R';
        p.cpuPercent = 0.0f;
        p.vmRSS_KB = 0;
        strncpy_s(p.name, sizeof(p.name), pe.szExeFile, _TRUNCATE);

        HANDLE hProcess = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ,
            FALSE, p.pid);
        if (hProcess) {
            PROCESS_MEMORY_COUNTERS pmc;
            if (GetProcessMemoryInfo(hProcess, &pmc, sizeof(pmc))) {
                p.vmRSS_KB = (long)(pmc.WorkingSetSize / 1024);
            }
            CloseHandle(hProcess);
        }

        g_processCount++;
    } while (Process32Next(snap, &pe));

    CloseHandle(snap);
}

// ══════════════════════════════════════════════════════════
//  FUNCTION : drawProgressBar
//  Draws an ASCII progress bar for a given percentage
// ══════════════════════════════════════════════════════════
void drawProgressBar(float pct, int width) {
    int filled = (int)((pct / 100.0f) * width);
    cout << "[";
    for (int i = 0; i < width; i++)
        cout << (i < filled ? '#' : '-');
    cout << "] " << fixed << setprecision(1) << pct << "%";
}

// ══════════════════════════════════════════════════════════
//  FUNCTION : formatUptime
//  Converts seconds → "Xd Xh Xm Xs"
// ══════════════════════════════════════════════════════════
string formatUptime(long secs) {
    long d = secs / 86400; secs %= 86400;
    long h = secs / 3600;  secs %= 3600;
    long m = secs / 60;    secs %= 60;
    ostringstream oss;
    oss << d << "d " << h << "h " << m << "m " << secs << "s";
    return oss.str();
}

// ══════════════════════════════════════════════════════════
//  FUNCTION : printHeader
//  Shows system info + CPU/RAM bars
// ══════════════════════════════════════════════════════════
void printHeader(float cpuPct,
    long totalMem, long usedMem,
    long uptimeSecs) {
    float memPct = (totalMem > 0)
        ? 100.0f * usedMem / totalMem : 0.0f;

    SYSTEM_INFO sysInfo;
    GetNativeSystemInfo(&sysInfo);
    const char* arch = "Unknown";
    if (sysInfo.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_AMD64)
        arch = "x64";
    else if (sysInfo.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_INTEL)
        arch = "x86";
    else if (sysInfo.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_ARM64)
        arch = "ARM64";

    cout << "\033[1;36m"; // Cyan bold
    cout << "╔══════════════════════════════════════════════╗\n";
    cout << "║         C++ TASK MANAGER  v1.0               ║\n";
    cout << "╚══════════════════════════════════════════════╝\n";
    cout << "\033[0m";

    cout << "  OS      : Windows " << arch << "\n";
    cout << "  Uptime  : " << formatUptime(uptimeSecs) << "\n";
    cout << "  Tasks   : " << g_processCount << "\n\n";

    cout << "  \033[1;33mCPU Usage \033[0m";
    drawProgressBar(cpuPct, 30);
    cout << "\n";

    cout << "  \033[1;32mRAM Usage \033[0m";
    drawProgressBar(memPct, 30);
    cout << "  (" << usedMem / 1024 << " MB / "
        << totalMem / 1024 << " MB)\n\n";
}

// ══════════════════════════════════════════════════════════
//  FUNCTION : printProcessTable
//  Prints top-N processes sorted by memory (simple
//  selection-sort — no STL algorithms, no OOP)
// ══════════════════════════════════════════════════════════
void sortByMemory() {
    for (int i = 0; i < g_processCount - 1; i++) {
        int maxIdx = i;
        for (int j = i + 1; j < g_processCount; j++)
            if (g_processes[j].vmRSS_KB >
                g_processes[maxIdx].vmRSS_KB)
                maxIdx = j;
        // Swap
        ProcessInfo tmp = g_processes[i];
        g_processes[i] = g_processes[maxIdx];
        g_processes[maxIdx] = tmp;
    }
}

void printProcessTable(int topN) {
    sortByMemory();

    // Table header
    cout << "\033[1;37m";
    cout << left
        << setw(8) << "PID"
        << setw(20) << "NAME"
        << setw(8) << "STATE"
        << setw(14) << "MEM (KB)"
        << "\n";
    cout << string(52, '-') << "\n";
    cout << "\033[0m";

    int limit = (topN < g_processCount) ? topN : g_processCount;
    for (int i = 0; i < limit; i++) {
        ProcessInfo& p = g_processes[i];

        // Colour by state
        if (p.state == 'R') cout << "\033[1;32m"; // Green
        else if (p.state == 'Z') cout << "\033[1;31m"; // Red
        else                     cout << "\033[0m";

        cout << left
            << setw(8) << p.pid
            << setw(20) << p.name
            << setw(8) << p.state
            << setw(14) << p.vmRSS_KB
            << "\033[0m\n";
    }
}

// ══════════════════════════════════════════════════════════
//  FUNCTION : killProcess  (basic kill wrapper)
// ══════════════════════════════════════════════════════════
void killProcess(int pid) {
    char cmd[64];
    snprintf(cmd, sizeof(cmd), "taskkill /PID %d /F >nul 2>&1", pid);
    int ret = system(cmd);
    if (ret == 0)
        cout << "\033[1;32m[OK] Process " << pid
        << " terminated.\033[0m\n";
    else
        cout << "\033[1;31m[ERR] Could not kill "
        << pid << "\033[0m\n";
}

// ══════════════════════════════════════════════════════════
//  FUNCTION : showMenu  (procedural menu loop)
// ══════════════════════════════════════════════════════════
void showMenu() {
    cout << "\n\033[1;35m";
    cout << "  [R] Refresh   [K] Kill PID   [Q] Quit\n";
    cout << "  Press a key to refresh or quit.\033[0m\n";
}

char getMenuChoice() {
    while (true) {
        if (_kbhit()) {
            int ch = _getch();
            if (ch == 0 || ch == 224) {
                _getch();
                continue;
            }
            return (char)ch;
        }
        Sleep(50);
    }
}

// ══════════════════════════════════════════════════════════
//  MAIN FUNCTION  – program entry point
// ══════════════════════════════════════════════════════════
int main() {
    float  cpuPct = 0.0f;
    long   totalMem = 0, freeMem = 0, usedMem = 0;
    long   uptime = 0;
    char   choice;
    bool   running = true;

    while (running) {
        // 1. Gather data
        cpuPct = getCpuUsage();   // blocks ~1 sec
        getSystemInfo(totalMem, freeMem, usedMem, uptime);
        readProcessList();

        // 2. Render
        clearScreen();
        printHeader(cpuPct, totalMem, usedMem, uptime);
        printProcessTable(20);    // Show top 20
        showMenu();

        // 3. Wait for the user to request a refresh, quit, or kill a PID.
        choice = getMenuChoice();
        choice = (char)toupper((unsigned char)choice);

        if (choice == 'Q') {
            running = false;
        }
        else if (choice == 'K') {
            int pid;
            cout << "  Enter PID to kill: ";
            cin >> pid;
            killProcess(pid);
            Sleep(1000);
        }
        // 'R' or anything else → refresh loop
    }

    cout << "\n\033[1;36mTask Manager exited.\033[0m\n";
    return 0;
}