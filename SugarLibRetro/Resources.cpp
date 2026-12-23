#include "Resources.h"

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

bool ExtractResources(const std::string& base_directory, std::string& error)
{
   const fs::path base = fs::u8path(base_directory);
   for (const EmbeddedResource* resource = kResources; resource->path != nullptr; ++resource)
   {
      const fs::path target = base / fs::u8path(resource->path);
      std::error_code ec;
      if (fs::exists(target, ec)) continue;

      fs::create_directories(target.parent_path(), ec);
      std::ofstream out(target, std::ios::binary);
      if (!out)
      {
         error = "cannot write " + target.string();
         return false;
      }
      out.write(reinterpret_cast<const char*>(resource->data), resource->size);
      if (!out)
      {
         error = "cannot write " + target.string();
         return false;
      }
   }
   return true;
}
