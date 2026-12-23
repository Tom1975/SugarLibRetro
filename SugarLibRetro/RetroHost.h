#pragma once

// What CPCCore asks of its host, for libretro : a display that keeps the last frame, a sound output that
// queues the samples until retro_run hands them to the frontend, the base directory of the files.

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "IDirectories.h"
#include "ILog.h"
#include "ISound.h"
#include "Screen.h"

class RetroDisplay : public IDisplay
{
public:
   // The emulated monitor draws lines of 1024 pixels ; the visible part is the one of the SDL frontend
   // (SugarboxSDL/SDLDisplay.h) : 768 x 272 from (145, 25).
   static const int kBufferWidth = 1024;
   static const int kBufferHeight = 1024;
   static const int kOriginX = 145;
   static const int kOriginY = 25;
   static const int kWidth = 768;
   static const int kHeight = 272;

   RetroDisplay();

   // Frame handed to the frontend : XRGB8888, kWidth x kHeight, pitch kWidth * 4
   const uint32_t* GetFrame() const { return frame_.data(); }
   // True once a VSync gave a new frame since the last call
   bool TakeNewFrame();

   // IDisplay
   void SetScanlines(int) override {}
   bool AFrameIsReady() override { return true; }
   void Display() override {}
   void Config() override {}
   const char* GetInformations() override { return "libretro"; }
   int GetWidth() override { return kWidth; }
   int GetHeight() override { return kHeight; }
   void SetSize(SizeEnum) override {}
   SizeEnum GetSize() override { return S_STANDARD; }
   void VSync(bool dbg = false) override;
   void SyncOnFrame(bool) override {}
   void StartSync() override {}
   void WaitVbl() override {}
   int* GetVideoBuffer(int y) override;
   void Reset() override;
   void FullScreenToggle() override {}
   void ForceFullScreen(bool) override {}
   void Screenshot(const char*) override {}
   void ScreenshotEveryFrame(int) override {}
   bool IsEveryFrameScreened() override { return false; }
   bool SetSyncWithVbl(int) override { return false; }
   bool IsWaitHandled() override { return false; }
   bool IsDisplayed() override { return true; }
   bool GetBlackScreenInterval() override { return false; }
   void SetBlackScreenInterval(bool) override {}
   void WindowChanged(int, int, int, int) override {}
   void ResetLoadingMedia() override {}
   void SetLoadingMedia() override {}
   void ResetDragnDropDisplay() override {}
   void SetDragnDropDisplay(int) override {}
   void SetCurrentPart(int, int) override {}
   int GetDnDPart() override { return 0; }

protected:
   std::vector<int> buffer_;        // drawn by the emulated monitor
   std::vector<uint32_t> frame_;    // visible part of the last finished frame
   bool new_frame_ = false;
};

class RetroSound : public ISound
{
public:
   static const int kSampleRate = 44100;
   static const int kBufferFrames = 1024;
   static const int kNbBuffers = 16;

   RetroSound();
   virtual ~RetroSound();

   // Takes the stereo samples queued since the last call (interleaved L, R)
   void TakeSamples(std::vector<int16_t>& out);
   void Clear();

   // ICfg
   void SetDefaultConfiguration() override {}
   void SaveConfiguration(const char*, const char*) override {}
   bool LoadConfiguration(const char*, const char*) override { return true; }

   // ISound
   bool Init(int sample_rate, int sample_bits, int nb_channels) override;
   void Reinit() override;
   unsigned int GetMaxValue() override { return 65535; }
   unsigned int GetMinValue() override { return 0; }
   unsigned int GetSampleRate() override { return kSampleRate; }
   unsigned int GetBitDepth() override { return 16; }
   unsigned int GetNbChannels() override { return 2; }
   void CheckBuffersStatus() override {}
   IWaveHDR* GetFreeBuffer() override;
   void AddBufferToPlay(IWaveHDR* buffer) override;
   void SyncOnSound(bool) override {}

protected:
   // The mixer of CPCCore runs in its own thread : the queue is shared with retro_run
   std::mutex mutex_;
   IWaveHDR buffers_[kNbBuffers];
   std::vector<int16_t> queue_;
};

class RetroDirectories : public IDirectories
{
public:
   void SetBaseDirectory(const std::string& base) { base_ = base; }
   const char* GetBaseDirectory() override { return base_.c_str(); }

protected:
   std::string base_;
};

class RetroLog : public ILog
{
public:
   void WriteLog(const char*) override {}
   void WriteLogByte(unsigned char) override {}
   void WriteLogShort(unsigned short) override {}
   void WriteLog(unsigned int) override {}
   void EndOfLine() override {}
};
