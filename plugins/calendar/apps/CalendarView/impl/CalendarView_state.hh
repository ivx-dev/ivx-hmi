#pragma once
#include "lib/CalendarView_netgraph.hh"

#include "PageView.h"

namespace system_nina_calendar {

struct CalendarViewState {
    ivx::PageView<netgraph::CalendarPluginRef> view;
};

}  // namespace system_nina_calendar
