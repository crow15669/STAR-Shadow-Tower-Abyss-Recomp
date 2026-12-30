#include "star/texture_pack.h"

#include "runtime/gs/gs_pcsx2_backend.h"

#include <algorithm>
#include <atomic>
#include <system_error>
#include <vector>

namespace star::texture_pack
{
    namespace
    {
        std::filesystem::path g_folder; // (set once, before any other thread runs)
        std::atomic<bool> g_installed{false};

        bool hexOnly(const std::string &text, size_t least, size_t most)
        {
            if (text.size() < least || text.size() > most)
                return false;
            return text.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos;
        }

        std::string utf8(const std::filesystem::path &path)
        {
            const std::u8string text = path.u8string();
            return std::string(text.begin(), text.end());
        }
    }

    // As the renderer's ParseReplacementName (GSTextureReplacements.cpp). A hash is 16 digits, rarely one or two fewer
    // (its leading zeros are left out); asking for 8 keeps files such as 12-24-2025.png from counting.
    bool isTextureName(const std::string &file)
    {
        const size_t dot = file.find('.');
        if (dot == std::string::npos)
            return false;
        std::string kind = file.substr(dot);
        for (char &c : kind)
            if (c >= 'A' && c <= 'Z')
                c = static_cast<char>(c - 'A' + 'a');
        if (kind != ".png" && kind != ".dds")
            return false;
        std::vector<std::string> parts;
        for (size_t at = 0; at <= dot;)
        {
            const size_t end = std::min(file.find('-', at), dot);
            parts.push_back(file.substr(at, end - at));
            at = end + 1;
        }
        if (parts.size() < 2 || parts.size() > 4 || !hexOnly(parts.front(), 8, 16) || !hexOnly(parts.back(), 1, 8))
            return false;
        for (size_t i = 1; i + 1 < parts.size(); ++i)
        {
            const bool region = i + 2 == parts.size() && parts[i].size() > 1 && parts[i][0] == 'r' &&
                                parts[i].find_first_not_of("0123456789abcdefABCDEFx", 1) == std::string::npos;
            if (!region && !(i == 1 && hexOnly(parts[i], 1, 16)))
                return false;
        }
        return true;
    }

    void setFolder(const std::filesystem::path &folder)
    {
        g_folder = folder;
        g_folder.make_preferred(); // (the renderer lists it by Windows' long-path form, which takes no '/')
        look();
    }

    bool look()
    {
        namespace fs = std::filesystem;
        bool found = false;
        std::error_code error;
        const auto how = fs::directory_options::skip_permission_denied;
        if (!g_folder.empty() && fs::is_directory(g_folder, error))
            for (fs::recursive_directory_iterator it(g_folder, how, error), end; !error && it != end && !found;
                 it.increment(error))
            {
                std::error_code ignored;
                found = it->is_regular_file(ignored) && isTextureName(utf8(it->path().filename()));
            }
        g_installed.store(found);
        return found;
    }

    bool installed()
    {
        return g_installed.load();
    }

    void show(bool on)
    {
        if (installed())
            GSPcsx2Backend::SetOption("texture_first", on ? utf8(g_folder).c_str() : "");
    }
}
