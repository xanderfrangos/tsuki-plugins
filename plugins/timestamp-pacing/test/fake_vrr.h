#pragma once
#include <stdint.h>
struct FakeVrr { int open, configured, reset, planned, proposed, prepared, committed; uint64_t submittedUs, scheduledUs; };
