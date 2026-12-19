//
// The vehicle definition (Phase 7, issue #9). See game/vehicle.h.
//

#include "vehicle.h"

VehicleDef vehicle_stock(void)
{
    return (VehicleDef) {
        .thrust = 0.5, .takeoff_kick = 0.5, .max_speed = 12, .gear_factor = 0.75,
        .armor = 0,
        // ( what a sortie carried before the campaign: the default loadout's
        //   150 bombs, and ResetVars()' 5 missiles and 5 mega bombs )
        .bombs = 150, .missiles = 5, .megabombs = 5,
    };
}

static int16_t level(const int16_t levels[UPG_COUNT], int axis)
{
    int16_t l = levels[axis];
    return l < 0 ? 0 : l > UPGRADE_MAX_LEVEL ? UPGRADE_MAX_LEVEL : l;
}

VehicleDef vehicle_upgraded(const int16_t levels[UPG_COUNT])
{
    VehicleDef v = vehicle_stock();
    int16_t a = level(levels, UPG_ARMOR), c = level(levels, UPG_CAPACITY), e = level(levels, UPG_ENGINE);

    v.armor = a;                          // one plate per level
    v.bombs = (int16_t) (v.bombs + 50 * c);
    v.missiles = (int16_t) (v.missiles + 2 * c);
    v.megabombs = (int16_t) (v.megabombs + 2 * c);
    // Ten percent more thrust and one more unit of top speed per level. Level 0
    // leaves the stock values untouched, bit for bit.
    if (e > 0) {
        v.thrust = 0.5 * (1.0 + 0.1 * e);
        v.takeoff_kick = v.thrust;
        v.max_speed = 12 + e;
    }
    return v;
}

const char *upgrade_name(int axis)
{
    switch (axis) {
    case UPG_ARMOR:    return "ARMOR";
    case UPG_CAPACITY: return "CAPACITY";
    case UPG_ENGINE:   return "ENGINE";
    }
    return "?";
}

const char *upgrade_effect(int axis)
{
    switch (axis) {
    case UPG_ARMOR:    return "one more plate: soaks a shell";
    case UPG_CAPACITY: return "+50 bombs, +2 missiles, +2 megas";
    case UPG_ENGINE:   return "+10% thrust, +1 top speed";
    }
    return "";
}
