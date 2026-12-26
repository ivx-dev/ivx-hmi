#pragma once

#include <string>

namespace ivx::plugin {

// A folder of the plugin's own, if its plugin.yaml names it in `system.folders`; the image
// makes it for the process's user. Run is empty after the car's start, State stays.
//   /run/ivx-plugins/NAME     /var/lib/ivx-plugin-state/NAME
// IVX_PLUGIN_RUN and IVX_PLUGIN_STATE: other places for the part before NAME, for tests.
enum class Folder { Run, State };
std::string folder(Folder which, const std::string& plugin);

// What goes on after a crash, as one text: a crash of a plugin is nothing that a person should
// notice. Needs the folder `run`. The text is gone after the car's start and after an orderly
// end of the process, which is what this object's own end stands for.
//
// With `over`: an orderly end keeps it too, for so many seconds: what a person is in the middle of (a drive they are guided on)
// goes on when the process is only started anew, and not when the plugin is turned on again later.
//
// What is taken up again is written down only once it held(): if that is what kills the
// process, the next one begins with nothing.
class Kept {
public:
    explicit Kept(const std::string& plugin, int over = 0);  // takes what the process before left, and leaves nothing
    ~Kept();
    Kept(const Kept&) = delete;

    const std::string& before() const { return before_; }  // empty: nothing goes on

    // This is what would go on; empty: nothing. False: it could not be written, so nothing
    // will, and the plugin says so in its log.
    bool keep(const std::string& what);
    bool held();  // what was taken up works again

private:
    bool write(const std::string& what);

    const std::string file_, ended_;
    const int over_;
    std::string before_, now_, written_;
    bool unproven_ = false;
};

}  // namespace ivx::plugin
