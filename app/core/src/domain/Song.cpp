#include "gc/domain/Song.h"

#include <algorithm>
#include <set>

namespace gc
{
namespace
{
    std::string nextName (const std::string& prefix, const std::set<std::string>& used)
    {
        int n = 1;
        while (used.count (prefix + " " + std::to_string (n)) > 0)
            ++n;
        return prefix + " " + std::to_string (n);
    }

    template <typename Items>
    std::set<std::string> namesOf (const Items& items)
    {
        std::set<std::string> names;
        for (const auto& item : items)
            names.insert (item.name);
        return names;
    }

    /** NSString.deletingLastPathComponent for the relative paths stored in songs. */
    std::string deletingLastPathComponent (std::string path)
    {
        while (path.size() > 1 && path.back() == '/')
            path.pop_back();
        const auto slash = path.find_last_of ('/');
        if (slash == std::string::npos)
            return {};
        return slash == 0 ? std::string ("/") : path.substr (0, slash);
    }
} // namespace

std::vector<StemKind> Song::stemSummary() const
{
    std::vector<StemKind> kinds;
    for (const auto& [kind, path] : stems)
        kinds.push_back (kind);
    return kinds;
}

std::optional<std::string> Song::stemsFolder() const
{
    if (stems.empty())
        return std::nullopt;
    std::vector<std::string> paths;
    for (const auto& [kind, path] : stems)
        paths.push_back (path);
    return deletingLastPathComponent (*std::min_element (paths.begin(), paths.end()));
}

std::string Song::nextLoopName (const std::string& prefix) const { return nextName (prefix, namesOf (loops)); }
std::string Song::nextMixName (const std::string& prefix) const { return nextName (prefix, namesOf (mixes)); }
std::string Song::nextTakeName (const std::string& prefix) const { return nextName (prefix, namesOf (takes)); }
} // namespace gc
