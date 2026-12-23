#include "RetroHost.h"

#include <algorithm>
#include <cstring>

///////////////////////////////////////////////////
// Display

RetroDisplay::RetroDisplay() :
   buffer_(kBufferWidth * kBufferHeight, 0xFF000000),
   frame_(kWidth * kHeight, 0)
{
}

int* RetroDisplay::GetVideoBuffer(int y)
{
   // The monitor never draws past the buffer, but a line number out of it would : keep it inside
   y = std::clamp(y, 0, kBufferHeight - 1);
   return &buffer_[static_cast<size_t>(kBufferWidth) * y];
}

void RetroDisplay::Reset()
{
   std::fill(buffer_.begin(), buffer_.end(), 0xFF000000);
}

void RetroDisplay::VSync(bool)
{
   // The next frame is drawn in the same buffer : the visible part of this one is kept
   for (int y = 0; y < kHeight; y++)
   {
      const int* line = &buffer_[static_cast<size_t>(kOriginY + y) * kBufferWidth + kOriginX];
      memcpy(&frame_[static_cast<size_t>(y) * kWidth], line, kWidth * sizeof(uint32_t));
   }
   new_frame_ = true;
}

bool RetroDisplay::TakeNewFrame()
{
   const bool new_frame = new_frame_;
   new_frame_ = false;
   return new_frame;
}

///////////////////////////////////////////////////
// Sound

RetroSound::RetroSound()
{
   for (auto& buffer : buffers_)
   {
      buffer.buffer_length_ = kBufferFrames * 2 * sizeof(int16_t);
      buffer.data_ = new char[buffer.buffer_length_];
      buffer.status_ = IWaveHDR::UNUSED;
   }
}

RetroSound::~RetroSound()
{
   for (auto& buffer : buffers_)
   {
      delete[] buffer.data_;
   }
}

bool RetroSound::Init(int, int, int)
{
   // Always 44100 Hz, 16 bits, stereo : what retro_get_system_av_info announces
   return true;
}

void RetroSound::Reinit()
{
   std::lock_guard<std::mutex> lock(mutex_);
   for (auto& buffer : buffers_)
   {
      buffer.status_ = IWaveHDR::UNUSED;
   }
   queue_.clear();
}

IWaveHDR* RetroSound::GetFreeBuffer()
{
   std::lock_guard<std::mutex> lock(mutex_);
   for (auto& buffer : buffers_)
   {
      if (buffer.status_ == IWaveHDR::UNUSED)
      {
         buffer.status_ = IWaveHDR::USED;
         return &buffer;
      }
   }
   return nullptr;
}

void RetroSound::AddBufferToPlay(IWaveHDR* buffer)
{
   std::lock_guard<std::mutex> lock(mutex_);
   const int16_t* samples = reinterpret_cast<const int16_t*>(buffer->data_);
   const size_t count = buffer->buffer_length_ / sizeof(int16_t);
   // Never more than about a second behind : a frontend that stopped taking the samples must not
   // make the queue grow without end
   if (queue_.size() < static_cast<size_t>(kSampleRate) * 2)
   {
      queue_.insert(queue_.end(), samples, samples + count);
   }
   buffer->status_ = IWaveHDR::UNUSED;
}

void RetroSound::TakeSamples(std::vector<int16_t>& out)
{
   std::lock_guard<std::mutex> lock(mutex_);
   out.swap(queue_);
   queue_.clear();
}

void RetroSound::Clear()
{
   std::lock_guard<std::mutex> lock(mutex_);
   queue_.clear();
}
