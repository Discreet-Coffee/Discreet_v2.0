// A stand-in for the profile module's "which profile is selected", so the shot and
// temperature modules can be tested without an SD card. fakeProfile(nullptr) = Classic.
#include "profile.h"
namespace profile {
static const Profile* s_fakeActive = nullptr;
const Profile* active() { return s_fakeActive; }
const char* activeName() { return s_fakeActive ? s_fakeActive->name : ""; }
}
void fakeProfile(const profile::Profile* p) { profile::s_fakeActive = p; }
