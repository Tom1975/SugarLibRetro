#include "Resources.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

namespace fs = std::filesystem;

bool ExtractResources(const std::string& base_directory, std::string& error)
{
   const fs::path base = fs::u8path(base_directory);
   for (const EmbeddedResource* resource = kResources; resource->path != nullptr; ++resource)
   {
      const fs::path target = base / fs::u8path(resource->path);
      std::error_code ec;
      // A file of the same content is kept ; another one (older core) is replaced
      if (fs::exists(target, ec) && fs::file_size(target, ec) == resource->size)
      {
         std::ifstream in(target, std::ios::binary);
         std::vector<char> present((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
         if (present.size() == resource->size && std::equal(present.begin(), present.end(), reinterpret_cast<const char*>(resource->data))) continue;
      }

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
