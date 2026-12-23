// Minimal libretro frontend to check the core without RetroArch : loads the core, runs frames, writes the
// last frame as a PPM picture and says how many audio samples came.
//
// retro_probe <core.so> <system dir> <frames> <out.ppm> [content] [options] [key=frame,...] [swap=frame:index]
//   options : "key=value;key=value" (a value alone : sugarbox_machine)
//   key=frame : the key (a, b..., or "space" "return" "comma"), or the joypad button ("start" "select" "padx"),
//               pressed during 3 frames from that frame
//   swap=frame:index : at that frame, ejects the disk, selects the image index and inserts it

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <map>
#include <string>
#include <vector>

#include "../SugarLibRetro/libretro.h"

static std::string system_dir;
static std::map<std::string, std::string> options;
static retro_disk_control_ext_callback disk_control = {};
static bool has_disk_control = false;
static std::vector<uint32_t> frame;
static unsigned frame_w = 0, frame_h = 0;
static size_t nb_samples = 0;
static long long sample_energy = 0;
static int frames_with_picture = 0;
static int current_frame = 0;
static std::map<int, unsigned> key_presses;   // frame -> RETROK, or kPad + joypad button
static const unsigned kPad = 0x10000;

static void Log(enum retro_log_level, const char* fmt, ...)
{
   va_list va;
   va_start(va, fmt);
   vfprintf(stderr, fmt, va);
   va_end(va);
}

static bool Environment(unsigned cmd, void* data)
{
   switch (cmd)
   {
   case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
      static_cast<retro_log_callback*>(data)->log = Log;
      return true;
   case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
      *static_cast<const char**>(data) = system_dir.c_str();
      return true;
   case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
      return *static_cast<retro_pixel_format*>(data) == RETRO_PIXEL_FORMAT_XRGB8888;
   case RETRO_ENVIRONMENT_GET_VARIABLE:
   {
      auto* var = static_cast<retro_variable*>(data);
      auto it = options.find(var->key);
      if (it == options.end()) return false;
      var->value = it->second.c_str();
      return true;
   }
   case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION:
      *static_cast<unsigned*>(data) = 2;
      return true;
   case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2:
   {
      for (auto* def = static_cast<retro_core_options_v2*>(data)->definitions; def->key != nullptr; def++)
      {
         int n = 0;
         while (def->values[n].value != nullptr) n++;
         printf("option %s (%s) : %d values, default %s\n", def->key, def->category_key, n, def->default_value);
      }
      return true;
   }
   case RETRO_ENVIRONMENT_GET_DISK_CONTROL_INTERFACE_VERSION:
      *static_cast<unsigned*>(data) = 1;
      return true;
   case RETRO_ENVIRONMENT_SET_DISK_CONTROL_EXT_INTERFACE:
      disk_control = *static_cast<const retro_disk_control_ext_callback*>(data);
      has_disk_control = true;
      return true;
   case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
      *static_cast<bool*>(data) = false;
      return true;
   default:
      return false;
   }
}

static void Video(const void* data, unsigned w, unsigned h, size_t pitch)
{
   if (data == nullptr) return;
   frames_with_picture++;
   frame_w = w;
   frame_h = h;
   frame.resize(static_cast<size_t>(w) * h);
   for (unsigned y = 0; y < h; y++)
      memcpy(&frame[static_cast<size_t>(y) * w], static_cast<const char*>(data) + y * pitch, w * 4);
}

static size_t AudioBatch(const int16_t* data, size_t frames)
{
   nb_samples += frames;
   for (size_t i = 0; i < frames * 2; i++) sample_energy += std::abs(data[i]);
   return frames;
}

static void InputPoll() {}

static int16_t InputState(unsigned port, unsigned device, unsigned, unsigned id)
{
   if (port != 0 || (device != RETRO_DEVICE_KEYBOARD && device != RETRO_DEVICE_JOYPAD)) return 0;
   // Joypad buttons are kept with kPad added to their id
   if (device == RETRO_DEVICE_JOYPAD) id += kPad;
   for (const auto& press : key_presses)
   {
      if (press.second == id && current_frame >= press.first && current_frame < press.first + 3) return 1;
   }
   return 0;
}

template <typename T> static T Sym(void* lib, const char* name)
{
   void* sym = dlsym(lib, name);
   if (sym == nullptr)
   {
      fprintf(stderr, "missing %s\n", name);
      exit(1);
   }
   return reinterpret_cast<T>(sym);
}

int main(int argc, char** argv)
{
   if (argc < 5)
   {
      fprintf(stderr, "usage: %s core.so system_dir frames out.ppm [content] [machine] [key=frame,...]\n", argv[0]);
      return 1;
   }
   system_dir = argv[2];
   const int nb_frames = atoi(argv[3]);
   const char* content = (argc > 5 && argv[5][0] != 0) ? argv[5] : nullptr;
   if (argc > 6 && argv[6][0] != 0)
   {
      std::string list = argv[6];
      if (list.find('=') == std::string::npos) list = "sugarbox_machine=" + list;
      size_t start = 0;
      while (start < list.size())
      {
         size_t end = list.find(';', start);
         if (end == std::string::npos) end = list.size();
         const std::string item = list.substr(start, end - start);
         const size_t eq = item.find('=');
         options[item.substr(0, eq)] = item.substr(eq + 1);
         start = end + 1;
      }
   }
   int swap_frame = -1;
   unsigned swap_index = 0;
   if (argc > 8) sscanf(argv[8], "swap=%d:%u", &swap_frame, &swap_index);
   if (argc > 7)
   {
      std::string list = argv[7];
      size_t start = 0;
      while (start < list.size())
      {
         size_t end = list.find(',', start);
         if (end == std::string::npos) end = list.size();
         const std::string item = list.substr(start, end - start);
         const size_t eq = item.find('=');
         std::string key = item.substr(0, eq);
         unsigned code = key == "space" ? RETROK_SPACE : key == "return" ? RETROK_RETURN : key == "comma" ? RETROK_COMMA :
            key == "start" ? kPad + RETRO_DEVICE_ID_JOYPAD_START : key == "select" ? kPad + RETRO_DEVICE_ID_JOYPAD_SELECT :
            key == "padx" ? kPad + RETRO_DEVICE_ID_JOYPAD_X : static_cast<unsigned>(key[0]);
         key_presses[atoi(item.c_str() + eq + 1)] = code;
         start = end + 1;
      }
   }

   void* lib = dlopen(argv[1], RTLD_NOW);
   if (lib == nullptr)
   {
      fprintf(stderr, "%s\n", dlerror());
      return 1;
   }
   Sym<void (*)(retro_environment_t)>(lib, "retro_set_environment")(Environment);
   Sym<void (*)(retro_video_refresh_t)>(lib, "retro_set_video_refresh")(Video);
   Sym<void (*)(retro_audio_sample_batch_t)>(lib, "retro_set_audio_sample_batch")(AudioBatch);
   Sym<void (*)(retro_input_poll_t)>(lib, "retro_set_input_poll")(InputPoll);
   Sym<void (*)(retro_input_state_t)>(lib, "retro_set_input_state")(InputState);
   Sym<void (*)()>(lib, "retro_init")();

   retro_system_av_info av;
   retro_game_info game = { content, nullptr, 0, nullptr };
   if (!Sym<bool (*)(const retro_game_info*)>(lib, "retro_load_game")(content != nullptr ? &game : nullptr))
   {
      fprintf(stderr, "retro_load_game failed\n");
      return 1;
   }
   Sym<void (*)(retro_system_av_info*)>(lib, "retro_get_system_av_info")(&av);
   printf("av: %ux%u, %.3f fps, %.0f Hz\n", av.geometry.base_width, av.geometry.base_height, av.timing.fps, av.timing.sample_rate);

   if (has_disk_control)
   {
      printf("disk control : %u image(s)", disk_control.get_num_images());
      for (unsigned i = 0; i < disk_control.get_num_images(); i++)
      {
         char label[256] = { 0 };
         if (disk_control.get_image_label(i, label, sizeof(label))) printf(" [%u] %s", i, label);
      }
      printf("\n");
   }

   auto run = Sym<void (*)()>(lib, "retro_run");
   for (current_frame = 0; current_frame < nb_frames; current_frame++)
   {
      if (current_frame == swap_frame && has_disk_control)
      {
         const bool ok = disk_control.set_eject_state(true) && disk_control.set_image_index(swap_index)
            && disk_control.set_eject_state(false);
         printf("swap to image %u at frame %d : %s (index %u, ejected %d)\n", swap_index, swap_frame, ok ? "ok" : "FAILED",
            disk_control.get_image_index(), disk_control.get_eject_state());
      }
      run();
   }

   // Picture before the save state round trip
   const std::vector<uint32_t> before = frame;

   // Save state round trip
   auto size = Sym<size_t (*)()>(lib, "retro_serialize_size")();
   std::vector<unsigned char> state(size);
   const bool saved = Sym<bool (*)(void*, size_t)>(lib, "retro_serialize")(state.data(), size);
   const bool loaded = saved && Sym<bool (*)(const void*, size_t)>(lib, "retro_unserialize")(state.data(), size);
   run();

   printf("frames run: %d, with picture: %d, audio frames: %zu (%.1f per video frame), mean level %lld\n", nb_frames + 1,
      frames_with_picture, nb_samples, static_cast<double>(nb_samples) / (nb_frames + 1),
      nb_samples ? sample_energy / static_cast<long long>(nb_samples * 2) : 0);
   printf("serialize: %zu bytes, save %s, load %s\n", size, saved ? "ok" : "FAILED", loaded ? "ok" : "FAILED");

   // <out>.ppm : the last frame before the save state ; <out>.after.ppm : the frame after loading it
   auto write = [](const std::string& path, const std::vector<uint32_t>& picture)
   {
      FILE* f = fopen(path.c_str(), "wb");
      fprintf(f, "P6\n%u %u\n255\n", frame_w, frame_h);
      for (uint32_t pixel : picture)
      {
         const unsigned char rgb[3] = { static_cast<unsigned char>(pixel >> 16), static_cast<unsigned char>(pixel >> 8), static_cast<unsigned char>(pixel) };
         fwrite(rgb, 1, 3, f);
      }
      fclose(f);
   };
   write(argv[4], before);
   write(std::string(argv[4]) + ".after.ppm", frame);

   Sym<void (*)()>(lib, "retro_unload_game")();
   Sym<void (*)()>(lib, "retro_deinit")();
   dlclose(lib);
   return 0;
}
