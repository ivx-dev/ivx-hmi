#pragma once

#include "Settings.h"

#include <sys/stat.h>

#include <cstdint>
#include <memory>
#include <string>

namespace ivx::plugin {

// The settings of the person whose profile it is (IVX-INF 4.6): "For a profile preference, set(key, value,
// expectedRevision) confirms only after validated, atomic persistence. On storage failure retain the previous value. On
// profile switch invalidate old requests and rebuild the permitted catalogue." One file a profile,
// state/<plugin>/profiles/<profile>/settings, written as Settings writes its own. A request carries the revision it was
// made at: after a profile is chosen, or another set, it is stale and changes nothing anywhere.
//
// No plugin uses it yet: who chooses the profile, and how a plugin is told, is not decided (ivx s-fd30baf8).
template <class Message> class ProfileSettings {
public:
    enum class Set { Done, Wrong, NotKept, Stale };  // only Done changes anything

    ProfileSettings(std::string plugin, const std::string& profile) : plugin_(std::move(plugin)) { choose(profile); }

    // Its profile's values are read, and every request made before is stale. A name that is not one changes nothing.
    bool choose(const std::string& profile) {
        if (!named(profile)) return false;
        const std::string base = folder(Folder::State, plugin_), where = base + "/profiles", own = where + "/" + profile;
        for (const auto& f : {base, where, own}) ::mkdir(f.c_str(), 0700);  // its own folder: the plugin's state is its
        settings_ = std::make_unique<Settings<Message>>(plugin_ + "/profiles/" + profile);
        profile_ = profile;
        ++revision_;
        return true;
    }

    const std::string& profile() const { return profile_; }
    uint64_t revision() const { return revision_; }  // one more at each set and each choice: never the same twice
    const Message& now() const { return settings_->now(); }
    const std::string& wrong() const { return settings_->wrong(); }

    Set set(const Message& next, uint64_t expected) {
        if (expected != revision_) return Set::Stale;
        using Own = typename Settings<Message>::Set;
        const auto done = settings_->set(next);
        if (done != Own::Done) return done == Own::Wrong ? Set::Wrong : Set::NotKept;
        ++revision_;
        return Set::Done;
    }

    static bool named(const std::string& p) {  // a folder's name, and no way out of it
        if (p.empty() || p.size() > 32) return false;
        for (const char c : p)
            if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) return false;
        return true;
    }

private:
    const std::string plugin_;
    std::string profile_;
    uint64_t revision_ = 0;
    std::unique_ptr<Settings<Message>> settings_;
};

}  // namespace ivx::plugin
