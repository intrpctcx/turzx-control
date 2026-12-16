#include "turzx_device.h"

#include <bcrypt.h>
#include <setupapi.h>
#include <winusb.h>

#include <cstdio>
#include <cstring>
#include <thread>

namespace {

// WinUSB interface declared by the screen (MS OS descriptor) and the generic USB interface.
const GUID kGuidWinUsbIf = {0x88BAE032, 0x5A81, 0x49F0, {0xBC, 0x3D, 0xA4, 0xFF, 0x13, 0x82, 0x16, 0xD6}};
const GUID kGuidUsbDevice = {0xA5DCBF10, 0x6530, 0x11D2, {0x90, 0x1F, 0x00, 0xC0, 0x4F, 0xB9, 0x51, 0xED}};

const uint16_t kVid = 0x1CBE;
const uint8_t kDesKey[8] = {'s', 'l', 'v', '3', 't', 'u', 'z', 'x'};

const TurzxModel kModels[] = {
    {0x0028, 480, 480, true, L"TURZX 2.8\" round"},
    {0x0046, 320, 960, false, L"TURZX 4.6\""},
    {0x0050, 720, 1280, false, L"TURZX 5.2\""},
    {0x0080, 800, 1280, false, L"TURZX 8\""},
    {0x0088, 480, 1920, false, L"TURZX 8.8\" V1.1"},
    {0x0092, 462, 1920, false, L"TURZX 9.2\""},
    {0x0123, 720, 1920, false, L"TURZX 12.3\""},
};

// DES-CBC through the Windows CNG API (no external dependency).
class DesCbc {
 public:
  static DesCbc& Get() {
    static DesCbc d;
    return d;
  }
  bool Encrypt(const uint8_t* in, uint8_t* out, ULONG len) {
    if (!key_) return false;
    uint8_t iv[8];
    memcpy(iv, kDesKey, 8);
    ULONG cb = 0;
    NTSTATUS st = BCryptEncrypt(key_, (PUCHAR)in, len, nullptr, iv, 8, out, len, &cb, 0);
    return BCRYPT_SUCCESS(st) && cb == len;
  }

 private:
  DesCbc() {
    if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&alg_, BCRYPT_DES_ALGORITHM, nullptr, 0))) return;
    BCryptSetProperty(alg_, BCRYPT_CHAINING_MODE, (PUCHAR)BCRYPT_CHAIN_MODE_CBC, sizeof(BCRYPT_CHAIN_MODE_CBC), 0);
    DWORD objLen = 0, cb = 0;
    BCryptGetProperty(alg_, BCRYPT_OBJECT_LENGTH, (PUCHAR)&objLen, sizeof(objLen), &cb, 0);
    obj_.resize(objLen);
    if (!BCRYPT_SUCCESS(BCryptGenerateSymmetricKey(alg_, &key_, obj_.data(), objLen, (PUCHAR)kDesKey, 8, 0)))
      key_ = nullptr;
  }
  ~DesCbc() {
    if (key_) BCryptDestroyKey(key_);
    if (alg_) BCryptCloseAlgorithmProvider(alg_, 0);
  }
  BCRYPT_ALG_HANDLE alg_ = nullptr;
  BCRYPT_KEY_HANDLE key_ = nullptr;
  std::vector<uint8_t> obj_;
};

}  // namespace

const TurzxModel* TurzxDevice::ModelForPid(uint16_t pid) {
  for (auto& m : kModels)
    if (m.pid == pid) return &m;
  return nullptr;
}

std::vector<TurzxDeviceInfo> TurzxDevice::Enumerate() {
  std::vector<TurzxDeviceInfo> out;
  const GUID* guids[] = {&kGuidWinUsbIf, &kGuidUsbDevice};
  for (const GUID* g : guids) {
    HDEVINFO h = SetupDiGetClassDevsW(g, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (h == INVALID_HANDLE_VALUE) continue;
    SP_DEVICE_INTERFACE_DATA ifd{};
    ifd.cbSize = sizeof(ifd);
    for (DWORD i = 0; SetupDiEnumDeviceInterfaces(h, nullptr, g, i, &ifd); ++i) {
      DWORD need = 0;
      SetupDiGetDeviceInterfaceDetailW(h, &ifd, nullptr, 0, &need, nullptr);
      if (need == 0) continue;
      std::vector<BYTE> buf(need + sizeof(wchar_t));
      auto* det = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(buf.data());
      det->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
      SP_DEVINFO_DATA dd{};
      dd.cbSize = sizeof(dd);
      if (!SetupDiGetDeviceInterfaceDetailW(h, &ifd, det, need, nullptr, &dd)) continue;
      std::wstring path = det->DevicePath;
      std::wstring lp = ToLower(path);
      size_t p = lp.find(L"vid_1cbe&pid_");
      if (p == std::wstring::npos || p + 17 > lp.size()) continue;
      uint16_t pid = (uint16_t)wcstoul(lp.substr(p + 13, 4).c_str(), nullptr, 16);
      if (!ModelForPid(pid)) continue;
      wchar_t inst[512] = {};
      SetupDiGetDeviceInstanceIdW(h, &dd, inst, 512, nullptr);
      bool dup = false;
      for (auto& e : out)
        if (_wcsicmp(e.instanceId.c_str(), inst) == 0) dup = true;
      if (dup) continue;
      wchar_t name[256] = {};
      if (!SetupDiGetDeviceRegistryPropertyW(h, &dd, SPDRP_FRIENDLYNAME, nullptr, (PBYTE)name, sizeof(name) - 2,
                                             nullptr))
        SetupDiGetDeviceRegistryPropertyW(h, &dd, SPDRP_DEVICEDESC, nullptr, (PBYTE)name, sizeof(name) - 2, nullptr);
      TurzxDeviceInfo info;
      info.path = path;
      info.instanceId = inst;
      info.friendlyName = name;
      info.vid = kVid;
      info.pid = pid;
      out.push_back(info);
    }
    SetupDiDestroyDeviceInfoList(h);
  }
  return out;
}

TurzxDevice::~TurzxDevice() { Close(); }

bool TurzxDevice::OpenFirst() {
  auto list = Enumerate();
  if (list.empty()) {
    lastError_ = L"No TURZX screen found (USB 1CBE)";
    return false;
  }
  for (auto& d : list)
    if (Open(d)) return true;
  return false;
}

bool TurzxDevice::Open(const TurzxDeviceInfo& info) {
  Close();
  file_ = CreateFileW(info.path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                      OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED, nullptr);
  if (file_ == INVALID_HANDLE_VALUE) {
    DWORD e = GetLastError();
    if (e == ERROR_ACCESS_DENIED || e == ERROR_SHARING_VIOLATION || e == ERROR_BUSY)
      lastError_ = L"The screen is already used by another program (official TURZX software, another instance...)";
    else
      lastError_ = FormatW(L"Could not open the screen (Windows error %lu)", e);
    return false;
  }
  WINUSB_INTERFACE_HANDLE h = nullptr;
  if (!WinUsb_Initialize(file_, &h)) {
    DWORD e = GetLastError();
    lastError_ = FormatW(L"WinUSB is not available for this screen (error %lu)", e);
    CloseHandle(file_);
    file_ = INVALID_HANDLE_VALUE;
    return false;
  }
  usb_ = h;
  USB_INTERFACE_DESCRIPTOR ifd{};
  if (WinUsb_QueryInterfaceSettings(h, 0, &ifd)) {
    for (UCHAR i = 0; i < ifd.bNumEndpoints; ++i) {
      WINUSB_PIPE_INFORMATION pi{};
      if (!WinUsb_QueryPipe(h, 0, i, &pi) || pi.PipeType != UsbdPipeTypeBulk) continue;
      if (USB_ENDPOINT_DIRECTION_IN(pi.PipeId)) epIn_ = pi.PipeId;
      else epOut_ = pi.PipeId;
    }
  }
  if (const TurzxModel* m = ModelForPid(info.pid)) model_ = *m;
  firmware_.clear();
  lastError_.clear();
  return true;
}

void TurzxDevice::Close() {
  if (usb_) {
    WinUsb_Free((WINUSB_INTERFACE_HANDLE)usb_);
    usb_ = nullptr;
  }
  if (file_ != INVALID_HANDLE_VALUE) {
    CloseHandle(file_);
    file_ = INVALID_HANDLE_VALUE;
  }
}

void TurzxDevice::BuildHeader(uint8_t h[500], uint8_t cmd) {
  memset(h, 0, 500);
  h[0] = cmd;
  h[2] = 0x1A;
  h[3] = 0x6D;
  SYSTEMTIME st;
  GetLocalTime(&st);
  uint32_t ms = (((uint32_t)st.wHour * 60u + st.wMinute) * 60u + st.wSecond) * 1000u + st.wMilliseconds;
  memcpy(h + 4, &ms, 4);  // little-endian
}

void TurzxDevice::Fail(const std::wstring& what, DWORD err) {
  lastError_ = FormatW(L"%s (Windows error %lu)", what.c_str(), err);
}

bool TurzxDevice::WritePipe(const uint8_t* p, size_t n, DWORD timeoutMs) {
  auto h = (WINUSB_INTERFACE_HANDLE)usb_;
  ULONG t = timeoutMs;
  WinUsb_SetPipePolicy(h, epOut_, PIPE_TRANSFER_TIMEOUT, sizeof(t), &t);
  ULONG written = 0;
  if (!WinUsb_WritePipe(h, epOut_, const_cast<PUCHAR>(p), (ULONG)n, &written, nullptr)) {
    Fail(L"USB write failed", GetLastError());
    return false;
  }
  if (written != n) {
    lastError_ = FormatW(L"Incomplete USB write (%lu/%zu bytes)", written, n);
    return false;
  }
  return true;
}

int TurzxDevice::ReadPipe(uint8_t* p, size_t n, DWORD timeoutMs) {
  auto h = (WINUSB_INTERFACE_HANDLE)usb_;
  ULONG t = timeoutMs;
  WinUsb_SetPipePolicy(h, epIn_, PIPE_TRANSFER_TIMEOUT, sizeof(t), &t);
  ULONG got = 0;
  if (!WinUsb_ReadPipe(h, epIn_, p, (ULONG)n, &got, nullptr)) return -1;
  return (int)got;
}

void TurzxDevice::Drain() {
  uint8_t buf[512];
  for (int i = 0; i < 4; ++i)
    if (ReadPipe(buf, sizeof(buf), 15) <= 0) break;
}

bool TurzxDevice::Transact(const uint8_t header[500], const uint8_t* data, size_t len, DWORD writeTimeoutMs) {
  lastResp_ = TurzxResponse{};
  if (!usb_) {
    lastError_ = L"Screen not connected";
    return false;
  }
  // Short minimum delay between two commands (the firmware dislikes bursts).
  auto now = std::chrono::steady_clock::now();
  auto gap = now - lastIo_;
  if (gap < std::chrono::milliseconds(4)) std::this_thread::sleep_for(std::chrono::milliseconds(4) - gap);

  uint8_t plain[504];
  memcpy(plain, header, 500);
  memset(plain + 500, 4, 4);  // PKCS7 padding (500 -> 504)
  std::vector<uint8_t> pkt(512 + len, 0);
  if (!DesCbc::Get().Encrypt(plain, pkt.data(), 504)) {
    lastError_ = L"DES encryption is not available (BCrypt)";
    return false;
  }
  pkt[510] = 0xA1;
  pkt[511] = 0x1A;
  if (len) memcpy(pkt.data() + 512, data, len);

  bool ok = WritePipe(pkt.data(), pkt.size(), writeTimeoutMs);
  if (ok) {
    uint8_t resp[512];
    int got = ReadPipe(resp, sizeof(resp), 2000);
    if (got > 0) {
      lastResp_.received = true;
      lastResp_.data.assign(resp, resp + got);
      lastResp_.ok = got >= 2 && resp[0] == header[0] && (resp[1] == 0xC8 || (got > 8 && resp[8] == 0xC8));
    }
    Drain();
  }
  lastIo_ = std::chrono::steady_clock::now();
  if (verbose) {
    fwprintf(stderr, L"  cmd %3u  %6zu B  -> %s", header[0], pkt.size(),
             !ok ? L"WRITE FAILED" : !lastResp_.received ? L"no answer" : lastResp_.ok ? L"OK (0xC8)" : L"answer");
    if (lastResp_.received) {
      fwprintf(stderr, L"  [");
      for (size_t i = 0; i < std::min<size_t>(16, lastResp_.data.size()); ++i) fwprintf(stderr, L"%02X ", lastResp_.data[i]);
      fwprintf(stderr, L"]");
    }
    fwprintf(stderr, L"\n");
  }
  return ok;
}

bool TurzxDevice::Simple(uint8_t cmd) {
  uint8_t h[500];
  BuildHeader(h, cmd);
  return Transact(h, nullptr, 0, 2000);
}

bool TurzxDevice::Query(std::string* firmware) {
  if (!Simple(CMD_QUERY)) return false;
  firmware_.clear();
  if (lastResp_.data.size() > 8) {
    for (size_t i = 8; i < lastResp_.data.size() && i < 72; ++i) {
      char c = (char)lastResp_.data[i];
      if (c == 0) break;
      if (c >= 32 && c < 127) firmware_ += c;
    }
  }
  if (firmware) *firmware = firmware_;
  return true;
}

bool TurzxDevice::SetDateTime(uint8_t mode) {
  uint8_t h[500];
  BuildHeader(h, CMD_SET_DATETIME);
  SYSTEMTIME st;
  GetLocalTime(&st);
  h[8] = (uint8_t)(st.wYear >> 8);
  h[9] = (uint8_t)(st.wYear & 0xFF);
  h[10] = (uint8_t)st.wMonth;
  h[11] = (uint8_t)st.wDay;
  h[12] = (uint8_t)st.wHour;
  h[13] = (uint8_t)st.wMinute;
  h[14] = (uint8_t)st.wSecond;
  h[15] = mode;
  return Transact(h, nullptr, 0, 2000);
}

bool TurzxDevice::StartSession() {
  using namespace std::chrono_literals;
  if (!SetDateTime(0)) return false;
  std::this_thread::sleep_for(100ms);
  if (!Simple(CMD_COMMIT)) return false;
  std::this_thread::sleep_for(100ms);
  if (!SetDateTime(2)) return false;
  std::this_thread::sleep_for(100ms);
  return true;
}

bool TurzxDevice::EndSession() {
  using namespace std::chrono_literals;
  if (!SetDateTime(0)) return false;
  std::this_thread::sleep_for(100ms);
  return Simple(CMD_COMMIT);
}

bool TurzxDevice::SetBrightness(int value) {
  uint8_t h[500];
  BuildHeader(h, CMD_BRIGHTNESS);
  h[8] = (uint8_t)std::clamp(value, 0, 255);
  return Transact(h, nullptr, 0, 2000);
}

bool TurzxDevice::SendJpeg(const std::vector<uint8_t>& jpeg, bool prepare) {
  uint8_t h[500];
  if (prepare) {
    BuildHeader(h, CMD_PREPARE);
    h[8] = 0;
    if (!Transact(h, nullptr, 0, 2000)) return false;
  }
  BuildHeader(h, CMD_SEND_JPEG);
  uint32_t n = (uint32_t)jpeg.size();
  h[8] = (uint8_t)(n >> 24);
  h[9] = (uint8_t)(n >> 16);
  h[10] = (uint8_t)(n >> 8);
  h[11] = (uint8_t)n;
  return Transact(h, jpeg.data(), jpeg.size(), 10000);
}

bool TurzxDevice::SendRaw(uint8_t cmd, const std::vector<uint8_t>& payload, TurzxResponse* resp) {
  uint8_t h[500];
  BuildHeader(h, cmd);
  for (size_t i = 0; i < payload.size() && 8 + i < 500; ++i) h[8 + i] = payload[i];
  bool ok = Transact(h, nullptr, 0, 2000);
  if (resp) *resp = lastResp_;
  return ok;
}
