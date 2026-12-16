// System information collection (CPU, RAM, GPU, network, disks...)
#pragma once
#include <memory>

#include "common.h"

struct DiskInfo {
  wchar_t letter = L'C';
  double totalGB = 0, freeGB = 0, usedPct = 0;
};

struct SysStats {
  uint64_t version = 0;  // incremented on every update
  double cpu = 0;        // %
  double cpuMhz = -1;
  double acpiTemp = -1;          // ACPI thermal zone (often approximate)
  std::vector<double> cores;     // per logical processor, %
  double ramPct = 0, ramUsedGB = 0, ramTotalGB = 0;
  double gpu = -1;  // % (-1 = unavailable)
  double gpuTemp = -1, gpuMemPct = -1, gpuMemUsedGB = -1, gpuMemTotalGB = -1;
  double gpuPowerW = -1, gpuFan = -1, gpuClock = -1;
  double netDownBps = 0, netUpBps = 0;
  double diskReadBps = 0, diskWriteBps = 0;
  double battery = -1;  // % (-1 = no battery)
  std::vector<DiskInfo> disks;
  uint64_t uptimeSec = 0;
  int processes = 0;
  std::wstring hostname, cpuName, gpuName, userName;
};

class SysMonitor {
 public:
  SysMonitor();
  ~SysMonitor();
  void Update();
  const SysStats& Stats() const { return s_; }

 private:
  struct Impl;
  std::unique_ptr<Impl> p_;
  SysStats s_;
};
