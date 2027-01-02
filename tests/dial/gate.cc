// VAL-IT28 and VAL-IT32 at the provider that a dial's request reaches (ivx//sitl/native, the M0 host composition of
// README.md): the parts of the two cases that ivx's own stack_test does not run.
// IT28: "clock mismatch, stale revision": refused before dispatch, and recovery by snapshot. Wrong scope, changed
// content and an identical retry are stack_test's (retry_while_pending, retry_each_field, and its scope case).
// IT32: "Lose callback after dispatch, fill outcome slots, refresh provider state and retry an evicted ID. Busy before
// overflow, deadline produces unconfirmed, no duplicate effect, old outcome stays closed."
#include "rig.hh"

namespace {

using R = system_ivxapi_Reason;
constexpr auto kOk = system_ivxapi_Reason_Reason_OK;
constexpr auto kStale = system_ivxapi_Reason_Reason_STALE;
constexpr auto kUnconfirmed = system_ivxapi_Phase_Phase_UNCONFIRMED;

// A request put to the provider past the shell, and the provider's one answer to it.
TuneOutcome submit(Rig& rig, const TuneStep& t) {
  const auto before = read(rig.radio).sent_count;
  rt::cast(rig.refs.radio, wire(t));
  const auto r = read(rig.radio);
  check(r.sent_count > before, "no answer");
  return r.sent[(before) % r.sent.size()];
}

// Another request of the same shape: a new ID and the next turn of the dial.
TuneStep next(const TuneStep& t, uint64_t nth) {
  TuneStep out = t;
  out.request_id += nth;
  out.first_sequence += nth;
  out.last_sequence = out.first_sequence;
  return out;
}

void set_clock(Rig& rig, uint64_t now) {
  inspect(rig.radio, [now](auto& state) { return state.now = now; });
}

// IT28: a sender whose clock is behind, or ahead of what it was granted, and one that has not seen the last change.
void refused_before_dispatch() {
  Rig rig;
  rig.turn(11);
  const auto first = read(rig.radio).last;
  check(read(rig.radio).applied == 1, "the first turn");
  const auto now = read(rig.radio).now;
  const auto grant = read(rig.radio).grants[right];

  TuneStep late = next(first, 1);
  late.expected_state_revision = rig.readback().state_revision;
  late.deadline_ns = now;  // its time is over when it arrives
  auto o = submit(rig, late);
  check(o.reason == system_ivxapi_Reason_Reason_EXPIRED, "a deadline that has passed");
  TuneStep far = next(first, 2);
  far.expected_state_revision = late.expected_state_revision;
  far.deadline_ns = grant.valid_until_ns + 1;  // past the grant's own time
  o = submit(rig, far);
  check(o.reason == kStale, "a deadline past the grant");
  TuneStep old = next(first, 3);  // the revision the first turn was made at
  o = submit(rig, old);
  check(o.reason == kStale, "an old revision");
  check(read(rig.radio).applied == 1 && read(rig.radio).kept == 1, "a refused request was dispatched");
  std::puts("PASS VAL-IT28 a passed deadline, one past the grant and an old revision: refused, nothing dispatched");

  TuneStep again = next(first, 4);
  again.expected_state_revision = rig.readback().state_revision;  // the snapshot
  o = submit(rig, again);
  check(o.reason == kOk && read(rig.radio).applied == 2, "no recovery from the snapshot");
  std::puts("PASS VAL-IT28 recovery: a request made from a fresh snapshot is done, once");
}

// IT32: the tuner takes every step and no effect is ever seen.
void slots() {
  Rig rig;
  inspect(rig.radio, [](auto& state) { return state.withhold = true; });
  const auto before = rig.readback();
  rig.turn(11);
  const auto first = read(rig.radio).last;
  const auto room = read(rig.radio).outcomes.size();
  for (uint64_t i = 1; i < room; ++i) check(submit(rig, next(first, i)).reason == kOk, "a slot");
  check(read(rig.radio).kept == room, "not full");
  const TuneStep over = next(first, room);
  check(submit(rig, over).reason == system_ivxapi_Reason_Reason_BUSY, "not BUSY when full");
  check(read(rig.radio).kept == room && !read(rig.radio).applied, "overflow");
  std::puts("PASS VAL-IT32 every slot open: the next request is BUSY, and no record is lost for it");

  set_clock(rig, first.deadline_ns);
  rt::post_info(rig.radio, "deadline");
  read(rig.radio);
  for (uint64_t i = 0; i < room; ++i)
    check(rig.lookup(first.request_id + i).phase == kUnconfirmed, "not closed UNCONFIRMED");
  // The state is read anew, and the first request is tried again, the tuner now whole.
  inspect(rig.radio, [](auto& state) { return state.withhold = false; });
  check(rig.readback().state_revision == before.state_revision, "the state moved");
  auto o = submit(rig, first);
  check(o.phase == kUnconfirmed && o.outcome_revision == 2 && !read(rig.radio).applied,
        "a retry reopened a closed outcome");
  std::puts("PASS VAL-IT32 at the deadline each is UNCONFIRMED; a retry gets that and nothing is done");

  // Refusals push the BUSY one out of the provider's memory: tried again, it is below the mark.
  for (uint64_t i = 1; i <= 4; ++i) {
    TuneStep more = next(first, room + i);
    more.deadline_ns = first.deadline_ns + 1;
    submit(rig, more);
  }
  check(rig.lookup(over.request_id).reason == system_ivxapi_Reason_Reason_NOT_FOUND, "not evicted");
  TuneStep evicted = over;
  evicted.deadline_ns = first.deadline_ns + 1;
  o = submit(rig, evicted);
  check(o.reason == kStale && !read(rig.radio).applied, "an evicted ID was done");
  check(rig.readback().frequency_hz == before.frequency_hz, "something was done");
  std::puts("PASS VAL-IT32 an ID that was refused and forgotten is STALE, not done");
}

}  // namespace

int main() {
  refused_before_dispatch();
  slots();
  return 0;
}
