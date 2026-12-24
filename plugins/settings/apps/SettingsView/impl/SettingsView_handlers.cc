#include "lib/SettingsView.hh"

namespace system_nina_settings {

void SettingsView::init(SettingsViewState& s) { s.view.init(*this); }
void SettingsView::handle_cast(const PageState& m, SettingsViewState& s) { s.view.event(m); }
void SettingsView::handle_cast(const PageEvent& m, SettingsViewState& s) { s.view.event(m); }
void SettingsView::handle_info(const char* info, SettingsViewState& s) { s.view.info(*this, info); }

}  // namespace system_nina_settings
