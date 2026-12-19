#pragma once
//
// The vehicle definition (Phase 7, issue #9): the flight constants, in one
// struct, so invariant I-1 has a structural home.
//
// I-1: pilot attributes must never touch the flight model. Everything that
// changes how the chopper *feels* lives here, and nothing here knows a pilot
// exists. This header includes nothing from the campaign or the roster, and
// tests/pilots.sh checks that the flight code (Input, MoveHeli, GearDown,
// CheckGround) never names a pilot, then replays goldens with a rookie and with
// a maxed-out veteran and asserts identical sim digests.
//
// What may change a VehicleDef: the vehicle itself, and the chopper upgrades
// bought in the campaign (vehicle_upgraded). The engine upgrade is the only one
// that touches handling, and it is a property of the airframe, not of whoever
// flies it -- exactly I-1's carve-out.
//
// The stock values are the original's literals (0.5 thrust per key press,
// MaxSpeed 12, three quarters of that with the gear down, a 0.5 kick on take
// off). The golden suite proves they still give byte-identical sim digests.

#include <stdint.h>

typedef enum {
    UPG_ARMOR,          // plates that each soak one enemy shell (no handling change)
    UPG_CAPACITY,       // more of each munition carried (no handling change)
    UPG_ENGINE,         // more thrust per key press, higher top speed (handling)
    UPG_COUNT
} UpgradeAxis;

#define UPGRADE_MAX_LEVEL 3

typedef struct {
    double  thrust;        // velocity added per arrow-key press, every direction
    double  takeoff_kick;  // extra climb on the press that lifts off a pad
    double  max_speed;     // horizontal speed cap, gear up
    double  gear_factor;   // with the gear down the cap is max_speed * this
    int16_t armor;         // shells soaked before the chopper takes damage
    int16_t bombs, missiles, megabombs;   // most of each it can carry
} VehicleDef;

// The chopper as Mark Currie built it.
VehicleDef vehicle_stock(void);

// The stock chopper with these upgrade levels (0..UPGRADE_MAX_LEVEL each).
VehicleDef vehicle_upgraded(const int16_t levels[UPG_COUNT]);

// Short name of an axis ("armor", "capacity", "engine"), and one line on what
// the next level does.
const char *upgrade_name(int axis);
const char *upgrade_effect(int axis);
