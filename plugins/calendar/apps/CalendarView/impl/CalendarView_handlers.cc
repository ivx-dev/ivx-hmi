#include "lib/CalendarView.hh"

namespace system_nina_calendar {

void CalendarView::init(CalendarViewState& s) { s.view.init(*this); }
void CalendarView::handle_cast(const PageState& m, CalendarViewState& s) { s.view.event(m); }
void CalendarView::handle_cast(const PageEvent& m, CalendarViewState& s) { s.view.event(m); }
void CalendarView::handle_info(const char* info, CalendarViewState& s) { s.view.info(*this, info); }

}  // namespace system_nina_calendar
