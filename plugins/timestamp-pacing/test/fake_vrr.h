#pragma once
#include <stdint.h>
struct FakeVrr { int open, configured, reset, planned, proposed, prepared, committed, feedback, displayed, fixed, strangers; uint64_t submittedUs, scheduledUs; };
