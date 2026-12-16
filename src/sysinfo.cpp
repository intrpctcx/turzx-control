#include "sysinfo.h"

#include <ws2def.h>
#include <ws2ipdef.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <tlhelp32.h>

#include <cmath>

namespace {

struct NvUtil {
  unsigned int gpu, memory;
};
struct NvMem {
  unsigned long long total, free, used;
};

using nvInit_t = int (*)();
using nvShutdown_t = int (*)();
using nvHandle_t = int (*)(unsigned, void**);
using nvTemp_t = int (*)(void*, int, unsigned*);
using nvUtil_t = int (*)(void*, NvUtil*);
using nvMem_t = int (*)(void*, NvMem*);
using nvUint_t = int (*)(void*, unsigned*);
using nvClock_t = int (*)(void*, int, unsigned*);
using nvName_t = int (*)(void*, char*, unsigned);

ULONGLONG FtToU64(const FILETIME& f) { return ((ULONGLONG)f.dwHighDateTime << 32) | f.dwLowDateTime; }

bool PdhValue(PDH_HCOUNTER c, double* v) {
  if (!c) return false;
  PDH_FMT_COUNTERVALUE fv{};
  if (PdhGetFormattedCounterValue(c, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, nullptr, &fv) != ERROR_SUCCESS) return false;
  if (fv.CStatus != PDH_CSTATUS_VALID_DATA && fv.CStatus != PDH_CSTATUS_NEW_DATA) return false;
  *v = fv.doubleValue;
  return true;
}

bool PdhArray(PDH_HCOUNTER c, double* sum, double* maxv) {
  if (!c) return false;
  DWORD size = 0, count = 0;
  PDH_STATUS st = PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &size, &count, nullptr);
  if (st != PDH_MORE_DATA || size == 0) return false;
  std::vector<BYTE> buf(size);
  auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buf.data());
  st = PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &size, &count, items);
  if (st != ERROR_SUCCESS) return false;
  double s = 0, m = -1e30;
  bool any = false;
  for (DWORD i = 0; i < count; ++i) {
    if (items[i].FmtValue.CStatus != PDH_CSTATUS_VALID_DATA && items[i].FmtValue.CStatus != PDH_CSTATUS_NEW_DATA)
      continue;
    s += items[i].FmtValue.doubleValue;
    m = std::max(m, items[i].FmtValue.doubleValue);
    any = true;
  }
  if (!any) return false;
  if (sum) *sum = s;
  if (maxv) *maxv = m;
  return true;
}

// Per-instance values sorted by instance name "0,0", "0,1"... (skips _Total entries).
bool PdhCores(PDH_HCOUNTER c, std::vector<double>* out) {
  if (!c) return false;
  DWORD size = 0, count = 0;
  PDH_STATUS st = PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &size, &count, nullptr);
  if (st != PDH_MORE_DATA || size == 0) return false;
  std::vector<BYTE> buf(size);
  auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buf.data());
  st = PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &size, &count, items);
  if (st != ERROR_SUCCESS) return false;
  std::vector<std::pair<std::pair<int, int>, double>> v;
  for (DWORD i = 0; i < count; ++i) {
    const wchar_t* name = items[i].szName;
    if (!name || wcsstr(name, L"_Total")) continue;
    int a = 0, b = 0;
    if (swscanf_s(name, L"%d,%d", &a, &b) != 2) continue;
    double val = items[i].FmtValue.CStatus == PDH_CSTATUS_VALID_DATA || items[i].FmtValue.CStatus == PDH_CSTATUS_NEW_DATA
                     ? items[i].FmtValue.doubleValue
                     : 0;
    v.push_back({{a, b}, std::clamp(val, 0.0, 100.0)});
  }
  if (v.empty()) return false;
  std::sort(v.begin(), v.end());
  out->clear();
  for (auto& x : v) out->push_back(x.second);
  return true;
}

std::wstring RegString(HKEY root, const wchar_t* key, const wchar_t* val) {
  wchar_t buf[512] = {};
  DWORD cb = sizeof(buf) - sizeof(wchar_t);
  if (RegGetValueW(root, key, val, RRF_RT_REG_SZ, nullptr, buf, &cb) != ERROR_SUCCESS) return L"";
  return Trim(buf);
}

}  // namespace

struct SysMonitor::Impl {
  ULONGLONG prevIdle = 0, prevKernel = 0, prevUser = 0;
  bool haveCpu = false;

  PDH_HQUERY q = nullptr;
  PDH_HCOUNTER cUtil = nullptr, cPerf = nullptr, cFreq = nullptr, cGpu = nullptr, cTherm = nullptr;
  PDH_HCOUNTER cCores = nullptr, cDiskR = nullptr, cDiskW = nullptr;

  ULONG64 prevIn = 0, prevOut = 0;
  ULONGLONG prevNetTick = 0;
  bool haveNet = false;

  ULONGLONG lastSlowTick = 0;

  HMODULE nvml = nullptr;
  void* nvDev = nullptr;
  nvShutdown_t nvShutdown = nullptr;
  nvTemp_t nvTemp = nullptr;
  nvUtil_t nvUtil = nullptr;
  nvMem_t nvMem = nullptr;
  nvUint_t nvPower = nullptr, nvFan = nullptr;
  nvClock_t nvClock = nullptr;

  Impl() {
    if (PdhOpenQueryW(nullptr, 0, &q) == ERROR_SUCCESS) {
      auto add = [&](const wchar_t* path, PDH_HCOUNTER* c) {
        if (PdhAddEnglishCounterW(q, path, 0, c) != ERROR_SUCCESS) *c = nullptr;
      };
      add(L"\\Processor Information(_Total)\\% Processor Utility", &cUtil);
      add(L"\\Processor Information(_Total)\\% Processor Performance", &cPerf);
      add(L"\\Processor Information(_Total)\\Processor Frequency", &cFreq);
      add(L"\\GPU Engine(*engtype_3D)\\Utilization Percentage", &cGpu);
      add(L"\\Thermal Zone Information(*)\\Temperature", &cTherm);
      add(L"\\Processor Information(*)\\% Processor Utility", &cCores);
      add(L"\\PhysicalDisk(_Total)\\Disk Read Bytes/sec", &cDiskR);
      add(L"\\PhysicalDisk(_Total)\\Disk Write Bytes/sec", &cDiskW);
      PdhCollectQueryData(q);
    }
    InitNvml();
  }

  ~Impl() {
    if (q) PdhCloseQuery(q);
    if (nvml) {
      if (nvShutdown) nvShutdown();
      FreeLibrary(nvml);
    }
  }

  void InitNvml() {
    nvml = LoadLibraryExW(L"nvml.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!nvml) return;
    auto init = (nvInit_t)GetProcAddress(nvml, "nvmlInit_v2");
    auto handle = (nvHandle_t)GetProcAddress(nvml, "nvmlDeviceGetHandleByIndex_v2");
    nvShutdown = (nvShutdown_t)GetProcAddress(nvml, "nvmlShutdown");
    nvTemp = (nvTemp_t)GetProcAddress(nvml, "nvmlDeviceGetTemperature");
    nvUtil = (nvUtil_t)GetProcAddress(nvml, "nvmlDeviceGetUtilizationRates");
    nvMem = (nvMem_t)GetProcAddress(nvml, "nvmlDeviceGetMemoryInfo");
    nvPower = (nvUint_t)GetProcAddress(nvml, "nvmlDeviceGetPowerUsage");
    nvFan = (nvUint_t)GetProcAddress(nvml, "nvmlDeviceGetFanSpeed");
    nvClock = (nvClock_t)GetProcAddress(nvml, "nvmlDeviceGetClockInfo");
    if (!init || !handle || init() != 0 || handle(0, &nvDev) != 0) {
      nvDev = nullptr;
      if (init && nvShutdown) nvShutdown();
      nvShutdown = nullptr;
      FreeLibrary(nvml);
      nvml = nullptr;
    }
  }

  std::string NvName() {
    if (!nvml || !nvDev) return {};
    auto name = (nvName_t)GetProcAddress(nvml, "nvmlDeviceGetName");
    char buf[128] = {};
    if (name && name(nvDev, buf, sizeof(buf)) == 0) return buf;
    return {};
  }
};

SysMonitor::SysMonitor() : p_(std::make_unique<Impl>()) {
  wchar_t buf[256];
  DWORD n = 256;
  if (GetComputerNameExW(ComputerNameDnsHostname, buf, &n)) s_.hostname = buf;
  n = 256;
  if (GetUserNameW(buf, &n)) s_.userName = buf;
  s_.cpuName = RegString(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"ProcessorNameString");
  std::string nv = p_->NvName();
  if (!nv.empty()) {
    s_.gpuName = Utf8ToWide(nv);
  } else {
    DISPLAY_DEVICEW dd{};
    dd.cb = sizeof(dd);
    if (EnumDisplayDevicesW(nullptr, 0, &dd, 0)) s_.gpuName = dd.DeviceString;
  }
  Update();
}

SysMonitor::~SysMonitor() = default;

void SysMonitor::Update() {
  Impl& p = *p_;
  ULONGLONG now = GetTickCount64();
  s_.version++;

  // --- CPU ---
  FILETIME fi, fk, fu;
  double cpuTimes = -1;
  if (GetSystemTimes(&fi, &fk, &fu)) {
    ULONGLONG i = FtToU64(fi), k = FtToU64(fk), u = FtToU64(fu);
    if (p.haveCpu) {
      ULONGLONG di = i - p.prevIdle, dk = k - p.prevKernel, du = u - p.prevUser;
      ULONGLONG tot = dk + du;
      if (tot > 0) cpuTimes = 100.0 * (1.0 - (double)di / (double)tot);
    }
    p.prevIdle = i;
    p.prevKernel = k;
    p.prevUser = u;
    p.haveCpu = true;
  }
  if (p.q) PdhCollectQueryData(p.q);
  double util;
  if (PdhValue(p.cUtil, &util)) s_.cpu = std::clamp(util, 0.0, 100.0);
  else if (cpuTimes >= 0) s_.cpu = std::clamp(cpuTimes, 0.0, 100.0);
  double perf, freq;
  if (PdhValue(p.cPerf, &perf) && PdhValue(p.cFreq, &freq)) s_.cpuMhz = freq * perf / 100.0;
  double tmax;
  if (PdhArray(p.cTherm, nullptr, &tmax) && tmax > 200 && tmax < 420) s_.acpiTemp = tmax - 273.15;
  PdhCores(p.cCores, &s_.cores);
  double dr, dw;
  if (PdhValue(p.cDiskR, &dr)) s_.diskReadBps = std::max(0.0, dr);
  if (PdhValue(p.cDiskW, &dw)) s_.diskWriteBps = std::max(0.0, dw);
  SYSTEM_POWER_STATUS ps{};
  if (GetSystemPowerStatus(&ps) && ps.BatteryLifePercent <= 100 && !(ps.BatteryFlag & 128))
    s_.battery = ps.BatteryLifePercent;
  else
    s_.battery = -1;

  // --- RAM ---
  MEMORYSTATUSEX ms{};
  ms.dwLength = sizeof(ms);
  if (GlobalMemoryStatusEx(&ms)) {
    s_.ramTotalGB = ms.ullTotalPhys / 1073741824.0;
    s_.ramUsedGB = (ms.ullTotalPhys - ms.ullAvailPhys) / 1073741824.0;
    s_.ramPct = ms.ullTotalPhys ? 100.0 * (double)(ms.ullTotalPhys - ms.ullAvailPhys) / (double)ms.ullTotalPhys : 0;
  }

  // --- GPU ---
  bool gpuDone = false;
  if (p.nvDev) {
    NvUtil u{};
    if (p.nvUtil && p.nvUtil(p.nvDev, &u) == 0) {
      s_.gpu = u.gpu;
      gpuDone = true;
    }
    unsigned t = 0;
    if (p.nvTemp && p.nvTemp(p.nvDev, 0, &t) == 0) s_.gpuTemp = t;
    NvMem m{};
    if (p.nvMem && p.nvMem(p.nvDev, &m) == 0 && m.total) {
      s_.gpuMemTotalGB = m.total / 1073741824.0;
      s_.gpuMemUsedGB = m.used / 1073741824.0;
      s_.gpuMemPct = 100.0 * (double)m.used / (double)m.total;
    }
    unsigned v = 0;
    if (p.nvPower && p.nvPower(p.nvDev, &v) == 0) s_.gpuPowerW = v / 1000.0;
    if (p.nvFan && p.nvFan(p.nvDev, &v) == 0) s_.gpuFan = v;
    if (p.nvClock && p.nvClock(p.nvDev, 0, &v) == 0) s_.gpuClock = v;
  }
  if (!gpuDone) {
    double sum;
    if (PdhArray(p.cGpu, &sum, nullptr)) s_.gpu = std::clamp(sum, 0.0, 100.0);
  }

  // --- Network ---
  PMIB_IF_TABLE2 table = nullptr;
  if (GetIfTable2(&table) == NO_ERROR && table) {
    ULONG64 in = 0, out = 0;
    for (ULONG i = 0; i < table->NumEntries; ++i) {
      const MIB_IF_ROW2& r = table->Table[i];
      if (r.Type == IF_TYPE_SOFTWARE_LOOPBACK) continue;
      if (!r.InterfaceAndOperStatusFlags.HardwareInterface) continue;
      if (r.InterfaceAndOperStatusFlags.FilterInterface) continue;
      if (r.OperStatus != IfOperStatusUp) continue;
      in += r.InOctets;
      out += r.OutOctets;
    }
    FreeMibTable(table);
    if (p.haveNet && now > p.prevNetTick) {
      double dt = (now - p.prevNetTick) / 1000.0;
      s_.netDownBps = in >= p.prevIn ? (in - p.prevIn) / dt : 0;
      s_.netUpBps = out >= p.prevOut ? (out - p.prevOut) / dt : 0;
    }
    p.prevIn = in;
    p.prevOut = out;
    p.prevNetTick = now;
    p.haveNet = true;
  }

  // --- Slow measurements (every 5 s) ---
  if (p.lastSlowTick == 0 || now - p.lastSlowTick >= 5000) {
    p.lastSlowTick = now;
    s_.disks.clear();
    DWORD mask = GetLogicalDrives();
    for (int i = 0; i < 26; ++i) {
      if (!(mask & (1u << i))) continue;
      wchar_t root[4] = {(wchar_t)(L'A' + i), L':', L'\\', 0};
      if (GetDriveTypeW(root) != DRIVE_FIXED) continue;
      ULARGE_INTEGER freeUser, total, freeAll;
      if (!GetDiskFreeSpaceExW(root, &freeUser, &total, &freeAll) || total.QuadPart == 0) continue;
      DiskInfo d;
      d.letter = root[0];
      d.totalGB = total.QuadPart / 1073741824.0;
      d.freeGB = freeAll.QuadPart / 1073741824.0;
      d.usedPct = 100.0 * (1.0 - (double)freeAll.QuadPart / (double)total.QuadPart);
      s_.disks.push_back(d);
    }
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE) {
      PROCESSENTRY32W pe{};
      pe.dwSize = sizeof(pe);
      int n = 0;
      if (Process32FirstW(snap, &pe))
        do ++n;
        while (Process32NextW(snap, &pe));
      CloseHandle(snap);
      s_.processes = n;
    }
  }
  s_.uptimeSec = now / 1000;
}
