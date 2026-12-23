// Sugarbox libretro core : CPCCore (Amstrad CPC 464, 664, 6128, 6128 Plus) for RetroArch and the other
// libretro frontends.

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "Machine.h"

#include "ConfigurationManager.h"
#include "Resources.h"
#include "RetroHost.h"
#include "libretro.h"

namespace fs = std::filesystem;

#ifndef SUGARBOX_CORE_VERSION
#define SUGARBOX_CORE_VERSION "0.2.0"
#endif

namespace
{
   retro_environment_t environ_cb = nullptr;
   retro_video_refresh_t video_cb = nullptr;
   retro_audio_sample_batch_t audio_batch_cb = nullptr;
   retro_input_poll_t input_poll_cb = nullptr;
   retro_input_state_t input_state_cb = nullptr;
   retro_log_printf_t log_cb = nullptr;

   void FallbackLog(enum retro_log_level, const char* fmt, ...)
   {
      va_list va;
      va_start(va, fmt);
      vfprintf(stderr, fmt, va);
      va_end(va);
   }

   // A PAL CPC frame : 312 lines of 64 us
   const double kFps = 1000000.0 / (312.0 * 64.0);

   ///////////////////////////////////////////////////
   // Machines : the files of resources/CONF

   struct MachineEntry
   {
      const char* option;     // value of the core option
      const char* cfg;        // CONF/<cfg>
      bool plus;
      bool has_disk;          // AMSDOS in ROM 7 : |TAPE before RUN" for a tape
   };

   const MachineEntry kMachines[] = {
      { "CPC 6128 (UK)", "CPC6128UK.cfg", false, true },
      { "CPC 6128 (FR)", "CPC6128FR.cfg", false, true },
      { "CPC 6128 (SP)", "CPC6128SP.cfg", false, true },
      { "CPC 464 (UK)", "CPC464UK.cfg", false, false },
      { "CPC 464 (FR)", "CPC464FR.cfg", false, false },
      { "CPC 664 (UK)", "CPC664UK.cfg", false, true },
      { "CPC 6128 Plus (EN)", "CPC6128PLUSEN.cfg", true, true },
      { "CPC 6128 Plus (FR)", "CPC6128PLUSFR.cfg", true, true },
   };

   ///////////////////////////////////////////////////
   // Keyboard : the keys of the frontend on the CPC matrix, by position (UK layout)

   struct KeyEntry
   {
      unsigned int retro_key;
      unsigned char line;
      unsigned char bit;
   };

   const KeyEntry kKeys[] = {
      { RETROK_UP, 0, 0 }, { RETROK_RIGHT, 0, 1 }, { RETROK_DOWN, 0, 2 }, { RETROK_KP9, 0, 3 },
      { RETROK_KP6, 0, 4 }, { RETROK_KP3, 0, 5 }, { RETROK_KP_ENTER, 0, 6 }, { RETROK_KP_PERIOD, 0, 7 },
      { RETROK_LEFT, 1, 0 }, { RETROK_LALT, 1, 1 }, { RETROK_KP7, 1, 2 }, { RETROK_KP8, 1, 3 },
      { RETROK_KP5, 1, 4 }, { RETROK_KP1, 1, 5 }, { RETROK_KP2, 1, 6 }, { RETROK_KP0, 1, 7 },
      { RETROK_DELETE, 2, 0 }, { RETROK_LEFTBRACKET, 2, 1 }, { RETROK_RETURN, 2, 2 }, { RETROK_RIGHTBRACKET, 2, 3 },
      { RETROK_KP4, 2, 4 }, { RETROK_LSHIFT, 2, 5 }, { RETROK_RSHIFT, 2, 5 }, { RETROK_BACKSLASH, 2, 6 },
      { RETROK_LCTRL, 2, 7 }, { RETROK_RCTRL, 2, 7 },
      { RETROK_EQUALS, 3, 0 }, { RETROK_MINUS, 3, 1 }, { RETROK_BACKQUOTE, 3, 2 }, { RETROK_p, 3, 3 },
      { RETROK_QUOTE, 3, 4 }, { RETROK_SEMICOLON, 3, 5 }, { RETROK_SLASH, 3, 6 }, { RETROK_PERIOD, 3, 7 },
      { RETROK_0, 4, 0 }, { RETROK_9, 4, 1 }, { RETROK_o, 4, 2 }, { RETROK_i, 4, 3 },
      { RETROK_l, 4, 4 }, { RETROK_k, 4, 5 }, { RETROK_m, 4, 6 }, { RETROK_COMMA, 4, 7 },
      { RETROK_8, 5, 0 }, { RETROK_7, 5, 1 }, { RETROK_u, 5, 2 }, { RETROK_y, 5, 3 },
      { RETROK_h, 5, 4 }, { RETROK_j, 5, 5 }, { RETROK_n, 5, 6 }, { RETROK_SPACE, 5, 7 },
      { RETROK_6, 6, 0 }, { RETROK_5, 6, 1 }, { RETROK_r, 6, 2 }, { RETROK_t, 6, 3 },
      { RETROK_g, 6, 4 }, { RETROK_f, 6, 5 }, { RETROK_b, 6, 6 }, { RETROK_v, 6, 7 },
      { RETROK_4, 7, 0 }, { RETROK_3, 7, 1 }, { RETROK_e, 7, 2 }, { RETROK_w, 7, 3 },
      { RETROK_s, 7, 4 }, { RETROK_d, 7, 5 }, { RETROK_c, 7, 6 }, { RETROK_x, 7, 7 },
      { RETROK_1, 8, 0 }, { RETROK_2, 8, 1 }, { RETROK_ESCAPE, 8, 2 }, { RETROK_q, 8, 3 },
      { RETROK_TAB, 8, 4 }, { RETROK_a, 8, 5 }, { RETROK_CAPSLOCK, 8, 6 }, { RETROK_z, 8, 7 },
      { RETROK_BACKSPACE, 9, 7 },
   };

   // Keys on the free buttons of joypad 1, to answer the menus of the games without a keyboard
   const KeyEntry kPadKeys[] = {
      { RETRO_DEVICE_ID_JOYPAD_START, 2, 2 },   // RETURN
      { RETRO_DEVICE_ID_JOYPAD_SELECT, 5, 7 },  // SPACE
      { RETRO_DEVICE_ID_JOYPAD_X, 8, 0 },       // 1
      { RETRO_DEVICE_ID_JOYPAD_L, 8, 1 },       // 2
      { RETRO_DEVICE_ID_JOYPAD_R, 7, 1 },       // 3
   };

   ///////////////////////////////////////////////////
   // State

   RetroDisplay display_;
   RetroSound sound_;
   RetroDirectories directories_;
   RetroLog log_;
   ConfigurationManager configuration_;
   EmulatorEngine* engine_ = nullptr;

   std::string base_directory_;
   std::string content_path_;
   const MachineEntry* machine_ = &kMachines[0];
   bool autorun_ = true;
   // CRTC type forced by the core option, -1 : the one of the machine
   int crtc_type_ = -1;

   // Disks of the content (one disk, or the list of a .m3u), for the disk control interface of the frontend
   std::vector<std::string> images_;
   unsigned int image_index_ = 0;
   bool ejected_ = false;
   unsigned int initial_index_ = 0;
   std::string initial_path_;

   // The first frame after a state is loaded is drawn from the middle of the screen : it is not shown
   bool skip_frame_ = false;

   // Matrix keys pressed by the frontend (keyboard or joypad), as last sent to CPCCore
   bool matrix_down_[10][8] = {};
   unsigned int joy_sent_[2] = {};
   std::vector<int16_t> samples_;
   size_t serialize_size_ = 0;

   ///////////////////////////////////////////////////

   const char* GetVariable(const char* key)
   {
      retro_variable var = { key, nullptr };
      if (environ_cb != nullptr && environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var)) return var.value;
      return nullptr;
   }

   void ReadOptions()
   {
      if (const char* value = GetVariable("sugarbox_machine"))
      {
         for (const auto& machine : kMachines)
         {
            if (strcmp(value, machine.option) == 0) machine_ = &machine;
         }
      }
      if (const char* value = GetVariable("sugarbox_autorun"))
      {
         autorun_ = strcmp(value, "enabled") == 0;
      }
      if (const char* value = GetVariable("sugarbox_crtc"))
      {
         crtc_type_ = (value[0] >= '0' && value[0] <= '4') ? value[0] - '0' : -1;
      }
   }

   std::string Extension(const std::string& path)
   {
      std::string ext = fs::u8path(path).extension().string();
      std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
      return ext;
   }

   bool IsTape(const std::string& ext)
   {
      return ext == ".cdt" || ext == ".tzx" || ext == ".wav" || ext == ".voc" || ext == ".csw";
   }

   bool IsDisk(const std::string& ext)
   {
      return ext == ".dsk" || ext == ".edsk" || ext == ".hfe" || ext == ".ipf" || ext == ".scp" || ext == ".raw";
   }

   // The disks of a .m3u : one path a line, relative to the .m3u, # starts a comment
   std::vector<std::string> ReadM3u(const std::string& path)
   {
      std::vector<std::string> list;
      std::ifstream in(fs::u8path(path));
      const fs::path dir = fs::u8path(path).parent_path();
      std::string line;
      while (std::getline(in, line))
      {
         while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.pop_back();
         size_t start = line.find_first_not_of(" \t");
         if (start == std::string::npos || line[start] == '#') continue;
         fs::path entry = fs::u8path(line.substr(start));
         if (entry.is_relative()) entry = dir / entry;
         list.push_back(entry.string());
      }
      return list;
   }

   void InsertImage(bool run)
   {
      if (image_index_ >= images_.size() || images_[image_index_].empty())
      {
         engine_->GetFDC()->EjectDisk(0);
         ejected_ = true;
         return;
      }
      ejected_ = engine_->LoadDisk(images_[image_index_].c_str(), 0, false) != 0;
      if (ejected_ || !run || !autorun_) return;

      char file[16] = { 0 };
      switch (engine_->GetFDC()->GetAutorun(0, file, sizeof(file)))
      {
      case IDisk::AUTO_CPM:
         engine_->Paste("|CPM\r");
         break;
      case IDisk::AUTO_FILE:
      {
         const std::string command = std::string("RUN\"") + file + "\r";
         engine_->Paste(command.c_str());
         break;
      }
      default:
         break;
      }
   }

   void CreateEngine()
   {
      delete engine_;
      engine_ = new EmulatorEngine();
      engine_->SetLog(&log_);
      engine_->SetDirectories(&directories_);
      engine_->SetConfigurationManager(&configuration_);
      engine_->Init(&display_, nullptr);
      engine_->InitSound(&sound_);

      const fs::path cfg = fs::u8path(base_directory_) / "CONF" / machine_->cfg;
      engine_->LoadConfiguration(cfg.string().c_str());
      engine_->GetMem()->Initialisation();
      engine_->Reinit();
      if (crtc_type_ >= 0) engine_->GetCRTC()->DefinirTypeCRTC(static_cast<CRTC::TypeCRTC>(crtc_type_));

      // The frontend paces the frames : CPCCore never waits
      engine_->SetSpeedLimit(EmulatorEngine::E_FULL);
   }

   // Loads the content, and types what runs it
   bool LoadContent()
   {
      if (content_path_.empty() && images_.empty()) return true;

      const std::string ext = Extension(content_path_);
      const char* path = content_path_.c_str();
      if (ext == ".sna")
      {
         return engine_->LoadSnapshotNow(path);
      }
      if (ext == ".cpr")
      {
         return engine_->LoadCpr(path) == 0;
      }
      if (IsTape(ext))
      {
         if (engine_->LoadTape(path) != 0) return false;
         if (autorun_)
         {
            // PLAY is pressed at once
            if (machine_->has_disk) engine_->Paste("|TAPE\r");
            // RUN" then the key that answers "Press PLAY then any key"
            engine_->Paste("RUN\"\r\r");
            engine_->GetTape()->Play();
         }
         return true;
      }

      // A disk image (dsk, edsk, hfe, ipf, scp, raw...) or a list of them (.m3u)
      if (images_.empty()) return true;
      InsertImage(true);
      return !ejected_;
   }

   void UpdateInput()
   {
      input_poll_cb();

      KeyboardHandler* keyboard = engine_->GetKeyboardHandler();
      // A matrix key is down when one of its keyboard keys or joypad buttons is
      bool down[10][8] = {};
      for (const auto& key : kKeys)
      {
         if (input_state_cb(0, RETRO_DEVICE_KEYBOARD, 0, key.retro_key) != 0) down[key.line][key.bit] = true;
      }
      for (const auto& key : kPadKeys)
      {
         if (input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, key.retro_key) != 0) down[key.line][key.bit] = true;
      }
      for (unsigned int line = 0; line < 10; line++)
      {
         for (unsigned int bit = 0; bit < 8; bit++)
         {
            if (down[line][bit] != matrix_down_[line][bit])
            {
               keyboard->KeyAction(line, bit, down[line][bit]);
               matrix_down_[line][bit] = down[line][bit];
            }
         }
      }

      for (unsigned int joy = 0; joy < 2; joy++)
      {
         unsigned int state = 0;
         auto pressed = [joy](unsigned int id) { return input_state_cb(joy, RETRO_DEVICE_JOYPAD, 0, id) != 0; };
         if (pressed(RETRO_DEVICE_ID_JOYPAD_UP)) state |= IKeyboardHandler::joy_up;
         if (pressed(RETRO_DEVICE_ID_JOYPAD_DOWN)) state |= IKeyboardHandler::joy_down;
         if (pressed(RETRO_DEVICE_ID_JOYPAD_LEFT)) state |= IKeyboardHandler::joy_left;
         if (pressed(RETRO_DEVICE_ID_JOYPAD_RIGHT)) state |= IKeyboardHandler::joy_right;
         if (pressed(RETRO_DEVICE_ID_JOYPAD_B)) state |= IKeyboardHandler::joy_but1;
         if (pressed(RETRO_DEVICE_ID_JOYPAD_A)) state |= IKeyboardHandler::joy_but2;
         if (pressed(RETRO_DEVICE_ID_JOYPAD_Y)) state |= IKeyboardHandler::joy_but3;
         if (state != joy_sent_[joy])
         {
            keyboard->JoystickAction(joy, state);
            joy_sent_[joy] = state;
         }
      }
   }
}

///////////////////////////////////////////////////
// Disk control : the frontend ejects, changes and inserts the disks of drive A

namespace
{
   bool RETRO_CALLCONV SetEjectState(bool ejected)
   {
      if (engine_ == nullptr) return false;
      if (ejected)
      {
         engine_->GetFDC()->EjectDisk(0);
         ejected_ = true;
      }
      else
      {
         InsertImage(false);
      }
      return true;
   }

   bool RETRO_CALLCONV GetEjectState(void) { return ejected_; }
   unsigned RETRO_CALLCONV GetImageIndex(void) { return image_index_; }

   bool RETRO_CALLCONV SetImageIndex(unsigned index)
   {
      // Only with the drive empty ; index == count : no disk
      if (!ejected_ || index > images_.size()) return false;
      image_index_ = index;
      return true;
   }

   unsigned RETRO_CALLCONV GetNumImages(void) { return static_cast<unsigned>(images_.size()); }

   bool RETRO_CALLCONV ReplaceImageIndex(unsigned index, const struct retro_game_info* info)
   {
      if (index >= images_.size()) return false;
      if (info == nullptr || info->path == nullptr)
      {
         images_.erase(images_.begin() + index);
         if (image_index_ > index || image_index_ >= images_.size()) image_index_ = images_.empty() ? 0 : image_index_ - (image_index_ > index ? 1 : 0);
      }
      else
      {
         images_[index] = info->path;
      }
      return true;
   }

   bool RETRO_CALLCONV AddImageIndex(void)
   {
      images_.emplace_back();
      return true;
   }

   bool RETRO_CALLCONV SetInitialImage(unsigned index, const char* path)
   {
      initial_index_ = index;
      initial_path_ = (path != nullptr) ? path : "";
      return true;
   }

   bool RETRO_CALLCONV GetImagePath(unsigned index, char* s, size_t len)
   {
      if (index >= images_.size() || images_[index].empty() || len == 0) return false;
      snprintf(s, len, "%s", images_[index].c_str());
      return true;
   }

   bool RETRO_CALLCONV GetImageLabel(unsigned index, char* s, size_t len)
   {
      if (index >= images_.size() || images_[index].empty() || len == 0) return false;
      snprintf(s, len, "%s", fs::u8path(images_[index]).stem().string().c_str());
      return true;
   }

   retro_disk_control_ext_callback disk_control_ext_ = {
      SetEjectState, GetEjectState, GetImageIndex, SetImageIndex, GetNumImages,
      ReplaceImageIndex, AddImageIndex, SetInitialImage, GetImagePath, GetImageLabel,
   };
   retro_disk_control_callback disk_control_ = {
      SetEjectState, GetEjectState, GetImageIndex, SetImageIndex, GetNumImages,
      ReplaceImageIndex, AddImageIndex,
   };
}

///////////////////////////////////////////////////
// libretro API

RETRO_API void retro_set_environment(retro_environment_t cb)
{
   environ_cb = cb;

   retro_log_callback logging;
   log_cb = cb(RETRO_ENVIRONMENT_GET_LOG_INTERFACE, &logging) ? logging.log : FallbackLog;

   // Options : version 2 (categories, labels) if the frontend has it, else the plain variables
   static retro_core_option_v2_category categories[] = {
      { "system", "System", "Machine and chips." },
      { "media", "Media", "Disks and tapes." },
      { nullptr, nullptr, nullptr },
   };
   static retro_core_option_v2_definition definitions[] = {
      { "sugarbox_machine", "Machine", nullptr,
        "Computer emulated. A cartridge (.cpr) always starts a 6128 Plus. Changing it restarts the machine.", nullptr,
        "system", {}, "CPC 6128 (UK)" },
      { "sugarbox_crtc", "CRTC type", nullptr,
        "CRTC of the machine, or another one : the type changes what some demos show. Changing it restarts the machine.",
        nullptr, "system",
        { { "machine", "Machine default" }, { "0", "0 - HD6845S / UM6845" }, { "1", "1 - UM6845R" },
          { "2", "2 - MC6845" }, { "3", "3 - AMS40489 (Plus)" }, { "4", "4 - AMS40226 (Plus)" }, { nullptr, nullptr } },
        "machine" },
      { "sugarbox_autorun", "Run the disk or tape at start", nullptr,
        "Types RUN\" (or |CPM) for the content loaded.", nullptr, "media",
        { { "enabled", nullptr }, { "disabled", nullptr }, { nullptr, nullptr } }, "enabled" },
      { nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, {}, nullptr },
   };
   for (size_t i = 0; i < sizeof(kMachines) / sizeof(kMachines[0]); i++)
   {
      definitions[0].values[i] = { kMachines[i].option, nullptr };
   }
   static retro_core_options_v2 options_v2 = { categories, definitions };

   unsigned options_version = 0;
   if (cb(RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION, &options_version) && options_version >= 2)
   {
      cb(RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2, &options_v2);
   }
   else
   {
      static std::string machine_option;
      if (machine_option.empty())
      {
         machine_option = "Machine; ";
         for (size_t i = 0; i < sizeof(kMachines) / sizeof(kMachines[0]); i++)
         {
            if (i != 0) machine_option += "|";
            machine_option += kMachines[i].option;
         }
      }
      static const retro_variable vars[] = {
         { "sugarbox_machine", machine_option.c_str() },
         { "sugarbox_crtc", "CRTC type; machine|0|1|2|3|4" },
         { "sugarbox_autorun", "Run the disk or tape at start; enabled|disabled" },
         { nullptr, nullptr },
      };
      cb(RETRO_ENVIRONMENT_SET_VARIABLES, const_cast<retro_variable*>(vars));
   }

   unsigned disk_control_version = 0;
   if (cb(RETRO_ENVIRONMENT_GET_DISK_CONTROL_INTERFACE_VERSION, &disk_control_version) && disk_control_version >= 1)
      cb(RETRO_ENVIRONMENT_SET_DISK_CONTROL_EXT_INTERFACE, &disk_control_ext_);
   else
      cb(RETRO_ENVIRONMENT_SET_DISK_CONTROL_INTERFACE, &disk_control_);

   bool no_game = true;
   cb(RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME, &no_game);

   static const retro_controller_description joypads[] = {
      { "Amstrad joystick", RETRO_DEVICE_JOYPAD },
   };
   static const retro_controller_info ports[] = {
      { joypads, 1 },
      { joypads, 1 },
      { nullptr, 0 },
   };
   cb(RETRO_ENVIRONMENT_SET_CONTROLLER_INFO, const_cast<retro_controller_info*>(ports));
}

RETRO_API void retro_set_video_refresh(retro_video_refresh_t cb) { video_cb = cb; }
RETRO_API void retro_set_audio_sample(retro_audio_sample_t) {}
RETRO_API void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb) { audio_batch_cb = cb; }
RETRO_API void retro_set_input_poll(retro_input_poll_t cb) { input_poll_cb = cb; }
RETRO_API void retro_set_input_state(retro_input_state_t cb) { input_state_cb = cb; }

RETRO_API unsigned retro_api_version(void) { return RETRO_API_VERSION; }

RETRO_API void retro_init(void)
{
}

RETRO_API void retro_deinit(void)
{
   delete engine_;
   engine_ = nullptr;
}

RETRO_API void retro_get_system_info(struct retro_system_info* info)
{
   memset(info, 0, sizeof(*info));
   info->library_name = "Sugarbox";
   info->library_version = SUGARBOX_CORE_VERSION;
   info->valid_extensions = "dsk|edsk|hfe|ipf|scp|raw|m3u|cdt|tzx|wav|voc|csw|sna|cpr";
   info->need_fullpath = true;
   info->block_extract = false;
}

RETRO_API void retro_get_system_av_info(struct retro_system_av_info* info)
{
   memset(info, 0, sizeof(*info));
   info->timing.fps = kFps;
   info->timing.sample_rate = RetroSound::kSampleRate;
   info->geometry.base_width = RetroDisplay::kWidth;
   info->geometry.base_height = RetroDisplay::kHeight;
   info->geometry.max_width = RetroDisplay::kWidth;
   info->geometry.max_height = RetroDisplay::kHeight;
   info->geometry.aspect_ratio = 4.0f / 3.0f;
}

RETRO_API void retro_set_controller_port_device(unsigned, unsigned) {}

RETRO_API bool retro_load_game(const struct retro_game_info* game)
{
   retro_pixel_format format = RETRO_PIXEL_FORMAT_XRGB8888;
   if (!environ_cb(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &format))
   {
      log_cb(RETRO_LOG_ERROR, "[Sugarbox] XRGB8888 is not supported\n");
      return false;
   }

   static const retro_input_descriptor descriptors[] = {
      { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_UP, "Up" },
      { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_DOWN, "Down" },
      { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_LEFT, "Left" },
      { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_RIGHT, "Right" },
      { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_B, "Fire 1" },
      { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_A, "Fire 2" },
      { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_START, "RETURN" },
      { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_SELECT, "SPACE" },
      { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_X, "Key 1" },
      { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_L, "Key 2" },
      { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_R, "Key 3" },
      { 1, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_UP, "Up" },
      { 1, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_DOWN, "Down" },
      { 1, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_LEFT, "Left" },
      { 1, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_RIGHT, "Right" },
      { 1, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_B, "Fire 1" },
      { 1, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_A, "Fire 2" },
      { 0, 0, 0, 0, nullptr },
   };
   environ_cb(RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS, const_cast<retro_input_descriptor*>(descriptors));

   // The files of the machines are in <system>/Sugarbox, written from the ones built into the core
   const char* system_dir = nullptr;
   if (!environ_cb(RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY, &system_dir) || system_dir == nullptr) system_dir = ".";
   base_directory_ = (fs::u8path(system_dir) / "Sugarbox").string();
   std::string error;
   if (!ExtractResources(base_directory_, error))
   {
      log_cb(RETRO_LOG_ERROR, "[Sugarbox] %s\n", error.c_str());
      return false;
   }
   directories_.SetBaseDirectory(base_directory_);

   ReadOptions();
   content_path_ = (game != nullptr && game->path != nullptr) ? game->path : "";
   images_.clear();
   image_index_ = 0;
   ejected_ = false;
   const std::string content_ext = Extension(content_path_);
   if (content_ext == ".m3u")
   {
      images_ = ReadM3u(content_path_);
      if (images_.empty())
      {
         log_cb(RETRO_LOG_ERROR, "[Sugarbox] no disk in %s\n", content_path_.c_str());
         return false;
      }
   }
   else if (IsDisk(content_ext))
   {
      images_.push_back(content_path_);
   }
   // The disk of a saved state of the frontend (set_initial_image), if it is still the same
   if (initial_index_ < images_.size() && images_[initial_index_] == initial_path_) image_index_ = initial_index_;
   // A cartridge runs on a Plus only
   if (Extension(content_path_) == ".cpr" && !machine_->plus)
   {
      for (const auto& machine : kMachines)
      {
         if (machine.plus)
         {
            machine_ = &machine;
            break;
         }
      }
   }

   CreateEngine();
   if (!LoadContent())
   {
      log_cb(RETRO_LOG_ERROR, "[Sugarbox] cannot load %s\n", content_path_.c_str());
      return false;
   }

   std::vector<unsigned char> state;
   engine_->SaveSnapshotNow(state);
   // Room for what a snapshot can grow by (memory expansions, Plus pages)
   serialize_size_ = state.size() + 1024 * 1024;
   return true;
}

RETRO_API bool retro_load_game_special(unsigned, const struct retro_game_info*, size_t) { return false; }

RETRO_API void retro_unload_game(void)
{
   delete engine_;
   engine_ = nullptr;
   sound_.Clear();
}

RETRO_API unsigned retro_get_region(void) { return RETRO_REGION_PAL; }

RETRO_API void retro_reset(void)
{
   if (engine_ != nullptr) engine_->Reset();
}

RETRO_API void retro_run(void)
{
   bool updated = false;
   if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE, &updated) && updated)
   {
      const MachineEntry* old_machine = machine_;
      const int old_crtc = crtc_type_;
      ReadOptions();
      // A cartridge stays on a Plus
      if (Extension(content_path_) == ".cpr" && !machine_->plus) machine_ = old_machine;
      if (machine_ != old_machine || crtc_type_ != old_crtc)
      {
         CreateEngine();
         LoadContent();
      }
   }

   UpdateInput();

   // One time slice of CPCCore is 20 ms : about one frame
   engine_->RunTimeSlice(false);

   const bool new_frame = display_.TakeNewFrame();
   if (new_frame && !skip_frame_)
   {
      video_cb(display_.GetFrame(), RetroDisplay::kWidth, RetroDisplay::kHeight, RetroDisplay::kWidth * sizeof(uint32_t));
   }
   else
   {
      // Same picture as before : no frame finished, or the first one after a state load
      if (new_frame) skip_frame_ = false;
      video_cb(nullptr, RetroDisplay::kWidth, RetroDisplay::kHeight, RetroDisplay::kWidth * sizeof(uint32_t));
   }

   sound_.TakeSamples(samples_);
   size_t frames = samples_.size() / 2;
   const int16_t* data = samples_.data();
   while (frames > 0)
   {
      const size_t written = audio_batch_cb(data, frames);
      if (written == 0) break;
      frames -= std::min(written, frames);
      data += written * 2;
   }
}

RETRO_API size_t retro_serialize_size(void) { return serialize_size_; }

RETRO_API bool retro_serialize(void* data, size_t size)
{
   if (engine_ == nullptr) return false;
   std::vector<unsigned char> state;
   if (!engine_->SaveSnapshotNow(state)) return false;
   // The size of the snapshot first : the frontend gives back the whole buffer
   if (state.size() + sizeof(uint32_t) > size) return false;
   const uint32_t length = static_cast<uint32_t>(state.size());
   memcpy(data, &length, sizeof(length));
   memcpy(static_cast<unsigned char*>(data) + sizeof(length), state.data(), state.size());
   return true;
}

RETRO_API bool retro_unserialize(const void* data, size_t size)
{
   if (engine_ == nullptr || size < sizeof(uint32_t)) return false;
   uint32_t length = 0;
   memcpy(&length, data, sizeof(length));
   if (length + sizeof(length) > size) return false;
   if (!engine_->LoadSnapshotNow(static_cast<const unsigned char*>(data) + sizeof(length), length)) return false;
   skip_frame_ = true;
   return true;
}

RETRO_API void* retro_get_memory_data(unsigned) { return nullptr; }
RETRO_API size_t retro_get_memory_size(unsigned) { return 0; }

RETRO_API void retro_cheat_reset(void) {}
RETRO_API void retro_cheat_set(unsigned, bool, const char*) {}
