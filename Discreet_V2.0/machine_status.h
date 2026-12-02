// ============================================================================
//  machine_status.h  -  one snapshot of the whole machine
//
//  Collects the values from every module into one MachineStatus. Both web
//  interfaces are built from it, so they always agree.
// ============================================================================
#pragma once

#include "types.h"

namespace machine_status {

void collect(MachineStatus& out);

}  // namespace machine_status
