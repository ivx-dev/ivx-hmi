// The view's node in the System UI's process. It calls, and may wait; Qt's thread never does.
#pragma once
#include "TipcTopology.hh"
#include "lib/RadioView_netgraph.hh"

#include <memory>

class RadioModel;
namespace system_ivxlayer {
struct RadioViewState {
    RadioModel* model = nullptr;
    std::unique_ptr<netgraph::RadioPluginRef> radio;
    bool present = false;
    ::theia::runtime::TipcTopology topology;
};
}
