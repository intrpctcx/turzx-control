// USB (WinUSB) driver for TURZX / Turing Smart Screen "USB" displays (VID 0x1CBE).
//
// Protocol (community reverse engineering: open-turzx, turing-smart-screen-python,
// turing-smart-screen-cli):
//   - every command = 500-byte header encrypted with DES-CBC (key = IV = "slv3tuzx",
//     PKCS7 padding -> 504 bytes) placed in a 512-byte block ending with A1 1A;
//   - the data (JPEG...) follows the block, unencrypted, in the same bulk write;
//   - the screen answers 512 bytes: [0] = command, [1] = 0xC8 if OK.
#pragma once
#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

#include "common.h"

struct TurzxModel {
  uint16_t pid;
  int width;   // native resolution (portrait)
  int height;
  bool round;
  const wchar_t* name;
};

struct TurzxDeviceInfo {
  std::wstring path;
  std::wstring instanceId;
  std::wstring friendlyName;
  uint16_t vid = 0;
  uint16_t pid = 0;
};

struct TurzxResponse {
  bool received = false;
  bool ok = false;
  std::vector<uint8_t> data;
};

class TurzxDevice {
 public:
  enum Cmd : uint8_t {
    CMD_QUERY = 10,
    CMD_BRIGHTNESS = 14,
    CMD_SET_DATETIME = 51,
    CMD_PREPARE = 52,
    CMD_SEND_JPEG = 101,
    CMD_COMMIT = 123,
  };

  static std::vector<TurzxDeviceInfo> Enumerate();
  static const TurzxModel* ModelForPid(uint16_t pid);

  TurzxDevice() = default;
  ~TurzxDevice();
  TurzxDevice(const TurzxDevice&) = delete;
  TurzxDevice& operator=(const TurzxDevice&) = delete;

  bool OpenFirst();
  bool Open(const TurzxDeviceInfo& info);
  void Close();
  bool IsOpen() const { return usb_ != nullptr; }

  // High-level commands
  bool Query(std::string* firmware);         // CMD 10
  bool StartSession();                       // SET_DATETIME(0) + COMMIT + SET_DATETIME(2)
  bool EndSession();                         // SET_DATETIME(0) + COMMIT
  bool SetBrightness(int deviceValue);       // CMD 14
  bool SendJpeg(const std::vector<uint8_t>& jpeg, bool prepare = true);  // CMD 52 + CMD 101
  // Raw command (debug): payload copied from byte 8 of the header
  bool SendRaw(uint8_t cmd, const std::vector<uint8_t>& payload, TurzxResponse* resp);

  int Width() const { return model_.width; }
  int Height() const { return model_.height; }
  bool Round() const { return model_.round; }
  std::wstring ModelName() const { return model_.name ? model_.name : L"TURZX"; }
  const std::string& Firmware() const { return firmware_; }
  const std::wstring& LastError() const { return lastError_; }
  bool LastResponseOk() const { return lastResp_.ok; }
  const TurzxResponse& LastResponse() const { return lastResp_; }
  bool verbose = false;

 private:
  static void BuildHeader(uint8_t h[500], uint8_t cmd);
  bool Transact(const uint8_t header[500], const uint8_t* data, size_t len, DWORD writeTimeoutMs);
  bool WritePipe(const uint8_t* p, size_t n, DWORD timeoutMs);
  int ReadPipe(uint8_t* p, size_t n, DWORD timeoutMs);
  void Drain();
  void Fail(const std::wstring& what, DWORD err);
  bool SetDateTime(uint8_t mode);
  bool Simple(uint8_t cmd);

  HANDLE file_ = INVALID_HANDLE_VALUE;
  void* usb_ = nullptr;  // WINUSB_INTERFACE_HANDLE
  uint8_t epOut_ = 0x01;
  uint8_t epIn_ = 0x81;
  TurzxModel model_{0x0028, 480, 480, true, L"TURZX"};
  std::string firmware_;
  std::wstring lastError_;
  TurzxResponse lastResp_;
  std::chrono::steady_clock::time_point lastIo_{};
};
