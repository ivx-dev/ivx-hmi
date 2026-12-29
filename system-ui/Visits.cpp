#include "Visits.h"

#include <utility>

namespace ivx::ui {

Visits::Visits(Registry& core, PresentationHost& host, FeatureModel& features) : core_(core), host_(host), features_(features) {
    connect(&host_, &PresentationHost::changed, this, &Visits::look);
    connect(&features_, &FeatureModel::revisionChanged, this, &Visits::look);
    connect(&clock_, &QTimer::timeout, this, &Visits::look);  // for a finger, the keyboard, and L8's times
    clock_.start(1000);
}

void Visits::look() {
    if (std::exchange(looking_, true)) return;  // what is asked of the host here is told at once
    const auto now = host_.up();
    if (now && *now != up_) {
        const auto was = std::exchange(up_, *now);
        if (const auto one = all_.find(up_); one != all_.end() && one->number) one->before = was;
    }
    for (const auto& app : features_.snapshot().applications) {
        const auto visit = core_.visit(app.id);
        if (!visit) continue;
        auto& one = all_[app.id];
        if (one.number && (!visit->number || visit->number != one.number || visit->start != one.start)) {
            host_.claim(app.id, claimOf(app.id, one), true);
            if (visit->number) one = {visit->start, 0, false, one.before};  // the next is there already: its page stays, if it is up
        }
        if (!visit->number) {
            if (one.number) qInfo("ivx-system-ui: visit: %s has gone", qPrintable(app.id));
            one.number = 0, one.came = false;
            // Whatever is on its way is not disturbed. Should the way back fail, the next is to Home.
            if (now && (up_ == app.id || host_.isOpen(app.id))) host_.back(app.id, std::exchange(one.before, {}));
            continue;
        }
        one.start = visit->start;
        one.number = visit->number;
        if (!one.came && up_ == app.id) one.came = true;
        if (!one.came && now && host_.mayCome() && !typing()) {
            one.came = true;
            qInfo("ivx-system-ui: visit: %s comes up", qPrintable(app.id));
            host_.claim(app.id, claimOf(app.id, one), false);
        }
        // Seen, it is used, whether or not a finger comes to it: L8 takes no page away that shows what goes on.
        if (up_ == app.id && core_.available(app.id)) host_.usedBy(app.id);
    }
    looking_ = false;
}

}  // namespace ivx::ui
