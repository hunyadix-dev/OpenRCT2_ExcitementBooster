/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ResearchTreeLayout.h"

#include "../ride/Ride.h"

#include <algorithm>

using namespace OpenRCT2;
using OpenRCT2::Research::EntryType;

// Missing entries of objects and rideTypes keep their defaults; kRideTypeNull never matches.
struct SlotRideTypes
{
    std::array<ride_type_t, 3> types{ kRideTypeNull, kRideTypeNull, kRideTypeNull };

    constexpr SlotRideTypes(std::initializer_list<ride_type_t> list)
    {
        std::copy(list.begin(), list.end(), types.begin());
    }
    constexpr operator std::array<ride_type_t, 3>() const
    {
        return types;
    }
};

struct SlotDefinition
{
    ResearchTab tab;
    uint8_t group;
    uint8_t tier;
    uint8_t column;
    std::array<int16_t, kResearchTreeMaxParents> parents;
    std::array<std::string_view, 3> objects;
    SlotRideTypes rideTypes;

    constexpr operator ResearchSlot() const
    {
        return { tab, group, tier, column, parents, objects, rideTypes };
    }
};

// Tab, group, tier, column, parents, objects, ride types.
// clang-format off
static constexpr SlotDefinition kDefinitions[] = {
// <slots>
    // Transport
    /*   0 */ { ResearchTab::transport, 0, 1, 1, { -1, -1 }, { "rct2.ride.mono1" }, { RIDE_TYPE_MONORAIL } },
    /*   1 */ { ResearchTab::transport, 0, 1, 3, { -1, -1 }, { "rct2.ride.smono" }, { RIDE_TYPE_SUSPENDED_MONORAIL } },
    /*   2 */ { ResearchTab::transport, 0, 0, 0, { -1, -1 }, { "rct2.ride.nrl" }, { RIDE_TYPE_MINIATURE_RAILWAY } },
    /*   3 */ { ResearchTab::transport, 0, 0, 2, { -1, -1 }, { "rct2.ride.clift1" }, { RIDE_TYPE_CHAIRLIFT } },
    /*   4 */ { ResearchTab::transport, 0, 0, 4, { -1, -1 }, { "rct2.ride.lift1" }, { RIDE_TYPE_LIFT } },
    // Roller coasters: Wooden
    /*   5 */ { ResearchTab::rollerCoasters, 0, 0, 3, { -1, -1 }, { "rct2.ride.ptct1" }, { RIDE_TYPE_WOODEN_ROLLER_COASTER, RIDE_TYPE_CLASSIC_WOODEN_ROLLER_COASTER, RIDE_TYPE_CLASSIC_WOODEN_TWISTER_ROLLER_COASTER } },
    /*   6 */ { ResearchTab::rollerCoasters, 0, 1, 0, { 5, -1 }, { "rct2.ride.sfric1" }, { RIDE_TYPE_SIDE_FRICTION_ROLLER_COASTER } },
    /*   7 */ { ResearchTab::rollerCoasters, 0, 1, 2, { 5, -1 }, { "rct2.ride.wmouse" }, { RIDE_TYPE_WOODEN_WILD_MOUSE } },
    /*   8 */ { ResearchTab::rollerCoasters, 0, 1, 4, { 5, -1 }, { "rct2.ride.amt1" }, { RIDE_TYPE_MINE_TRAIN_COASTER } },
    /*   9 */ { ResearchTab::rollerCoasters, 0, 2, 0, { 6, -1 }, { "rct2.ride.revcar" }, { RIDE_TYPE_REVERSER_ROLLER_COASTER } },
    /*  10 */ { ResearchTab::rollerCoasters, 0, 2, 2, { 7, -1 }, { "rct2.ride.vreel" }, { RIDE_TYPE_VIRGINIA_REEL } },
    /*  11 */ { ResearchTab::rollerCoasters, 0, 3, 3, { 5, -1 }, { "openrct2.ride.hybrid_coaster" }, { RIDE_TYPE_HYBRID_COASTER } },
    // Roller coasters: Family
    /*  12 */ { ResearchTab::rollerCoasters, 1, 1, 0, { 13, -1 }, { "rct2.ride.zldb" }, { RIDE_TYPE_JUNIOR_ROLLER_COASTER } },
    /*  13 */ { ResearchTab::rollerCoasters, 1, 0, 0, { -1, -1 }, { "rct2.ride.rckc" }, { RIDE_TYPE_MINI_ROLLER_COASTER, RIDE_TYPE_CLASSIC_MINI_ROLLER_COASTER } },
    /*  14 */ { ResearchTab::rollerCoasters, 1, 2, 2, { 15, -1 }, { "rct2.ride.pmt1" }, { RIDE_TYPE_MINE_RIDE } },
    /*  15 */ { ResearchTab::rollerCoasters, 1, 1, 2, { -1, -1 }, { "rct2.ride.spdrcr" }, { RIDE_TYPE_SPIRAL_ROLLER_COASTER } },
    /*  16 */ { ResearchTab::rollerCoasters, 1, 0, 4, { -1, -1 }, { "rct2.ride.steep1" }, { RIDE_TYPE_STEEPLECHASE } },
    // Roller coasters: Classic steel
    /*  17 */ { ResearchTab::rollerCoasters, 2, 0, 1, { -1, -1 }, { "rct2.ride.scht1" }, { RIDE_TYPE_LOOPING_ROLLER_COASTER } },
    /*  18 */ { ResearchTab::rollerCoasters, 2, 1, 0, { 17, -1 }, { "rct2.ride.arrt1" }, { RIDE_TYPE_CORKSCREW_ROLLER_COASTER } },
    /*  19 */ { ResearchTab::rollerCoasters, 2, 1, 2, { 17, -1 }, { "rct2.ride.togst" }, { RIDE_TYPE_STAND_UP_ROLLER_COASTER, RIDE_TYPE_CLASSIC_STAND_UP_ROLLER_COASTER } },
    /*  20 */ { ResearchTab::rollerCoasters, 2, 0, 5, { -1, -1 }, { "rct2.ride.smc1" }, { RIDE_TYPE_STEEL_WILD_MOUSE } },
    /*  21 */ { ResearchTab::rollerCoasters, 2, 2, 0, { 18, -1 }, { "rct2.ride.arrt2" }, { RIDE_TYPE_HYPERCOASTER } },
    /*  22 */ { ResearchTab::rollerCoasters, 2, 2, 3, { -1, -1 }, { "rct2.ride.utcar" }, { RIDE_TYPE_HEARTLINE_TWISTER_COASTER } },
    /*  23 */ { ResearchTab::rollerCoasters, 2, 1, 5, { 20, -1 }, { "rct2.ride.wmspin" }, { RIDE_TYPE_SPINNING_WILD_MOUSE } },
    // Roller coasters: Modern steel
    /*  24 */ { ResearchTab::rollerCoasters, 3, 1, 2, { -1, -1 }, { "rct2.ride.bmsd" }, { RIDE_TYPE_TWISTER_ROLLER_COASTER } },
    /*  25 */ { ResearchTab::rollerCoasters, 3, 1, 7, { -1, -1 }, { "rct2.ride.premt1" }, { RIDE_TYPE_LIM_LAUNCHED_ROLLER_COASTER } },
    /*  26 */ { ResearchTab::rollerCoasters, 3, 2, 0, { 24, -1 }, { "rct2.ride.vekst" }, { RIDE_TYPE_LAY_DOWN_ROLLER_COASTER } },
    /*  27 */ { ResearchTab::rollerCoasters, 3, 2, 2, { 24, -1 }, { "rct2.ride.bmvd" }, { RIDE_TYPE_VERTICAL_DROP_ROLLER_COASTER } },
    /*  28 */ { ResearchTab::rollerCoasters, 3, 2, 4, { 24, -1 }, { "rct2.ride.goltr" }, { RIDE_TYPE_HYPER_TWISTER } },
    /*  29 */ { ResearchTab::rollerCoasters, 3, 2, 6, { 25, -1 }, { "rct2.ride.revf1" }, { RIDE_TYPE_REVERSE_FREEFALL_COASTER } },
    /*  30 */ { ResearchTab::rollerCoasters, 3, 2, 8, { 25, -1 }, { "openrct2.ride.modern_twister" }, { RIDE_TYPE_LSM_LAUNCHED_ROLLER_COASTER } },
    /*  31 */ { ResearchTab::rollerCoasters, 3, 3, 0, { 26, -1 }, { "rct2.ride.bmair" }, { RIDE_TYPE_FLYING_ROLLER_COASTER } },
    /*  32 */ { ResearchTab::rollerCoasters, 3, 3, 4, { 28, -1 }, { "rct2.ride.intst" }, { RIDE_TYPE_GIGA_COASTER } },
    /*  33 */ { ResearchTab::rollerCoasters, 3, 3, 6, { 29, -1 }, { "rct2.ride.thcar" }, { RIDE_TYPE_AIR_POWERED_VERTICAL_COASTER } },
    /*  34 */ { ResearchTab::rollerCoasters, 3, 3, 8, { -1, -1 }, { "openrct2.ride.single_rail_coaster" }, { RIDE_TYPE_SINGLE_RAIL_ROLLER_COASTER } },
    /*  35 */ { ResearchTab::rollerCoasters, 3, 4, 0, { 31, -1 }, { "rct2.ride.arrx" }, { RIDE_TYPE_MULTI_DIMENSION_ROLLER_COASTER } },
    // Roller coasters: Suspended
    /*  36 */ { ResearchTab::rollerCoasters, 4, 0, 2, { -1, -1 }, { "rct2.ride.batfl" }, { RIDE_TYPE_MINI_SUSPENDED_COASTER } },
    /*  37 */ { ResearchTab::rollerCoasters, 4, 1, 1, { 36, -1 }, { "rct2.ride.arrsw1" }, { RIDE_TYPE_SUSPENDED_SWINGING_COASTER } },
    /*  38 */ { ResearchTab::rollerCoasters, 4, 1, 3, { 36, -1 }, { "rct2.ride.ivmc1" }, { RIDE_TYPE_INVERTED_HAIRPIN_COASTER } },
    /*  39 */ { ResearchTab::rollerCoasters, 4, 2, 0, { 37, -1 }, { "rct2.ride.slct" }, { RIDE_TYPE_COMPACT_INVERTED_COASTER } },
    /*  40 */ { ResearchTab::rollerCoasters, 4, 2, 2, { 37, -1 }, { "rct2.ride.nemt" }, { RIDE_TYPE_INVERTED_ROLLER_COASTER } },
    /*  41 */ { ResearchTab::rollerCoasters, 4, 4, 2, { 40, -1 }, { "rct2.ride.intinv" }, { RIDE_TYPE_INVERTED_IMPULSE_COASTER } },
    // Roller coasters: Sleds & Boats
    /*  42 */ { ResearchTab::rollerCoasters, 5, 1, 0, { -1, -1 }, { "rct2.ride.bob1" }, { RIDE_TYPE_BOBSLEIGH_COASTER } },
    /*  43 */ { ResearchTab::rollerCoasters, 5, 2, 0, { 42, -1 }, { "openrct2.ride.alpine_coaster" }, { RIDE_TYPE_ALPINE_COASTER } },
    /*  44 */ { ResearchTab::rollerCoasters, 5, 2, 2, { -1, -1 }, { "rct2.ride.cstboat" }, { RIDE_TYPE_WATER_COASTER } },
    // Gentle
    /*  45 */ { ResearchTab::gentle, 0, 0, 0, { -1, -1 }, { "rct2.ride.mgr1" }, { RIDE_TYPE_MERRY_GO_ROUND } },
    /*  46 */ { ResearchTab::gentle, 0, 0, 3, { -1, -1 }, { "rct2.ride.chbuild" }, { RIDE_TYPE_CROOKED_HOUSE } },
    /*  47 */ { ResearchTab::gentle, 0, 0, 6, { -1, -1 }, { "rct2.ride.srings" }, { RIDE_TYPE_SPACE_RINGS } },
    /*  48 */ { ResearchTab::gentle, 0, 0, 11, { -1, -1 }, { "rct2.ride.spcar" }, { RIDE_TYPE_CAR_RIDE } },
    /*  49 */ { ResearchTab::gentle, 0, 0, 13, { -1, -1 }, { "rct2.ride.monbk" }, { RIDE_TYPE_MONORAIL_CYCLES } },
    /*  50 */ { ResearchTab::gentle, 0, 1, 8, { -1, -1 }, { "rct2.ride.hskelt" }, { RIDE_TYPE_SPIRAL_SLIDE } },
    /*  51 */ { ResearchTab::gentle, 0, 1, 0, { 45, -1 }, { "rct2.ride.fwh1" }, { RIDE_TYPE_FERRIS_WHEEL } },
    /*  52 */ { ResearchTab::gentle, 0, 1, 2, { 46, -1 }, { "rct2.ride.hhbuild" }, { RIDE_TYPE_HAUNTED_HOUSE } },
    /*  53 */ { ResearchTab::gentle, 0, 1, 4, { 46, -1 }, { "rct2.ride.circus1" }, { RIDE_TYPE_CIRCUS } },
    /*  54 */ { ResearchTab::gentle, 0, 1, 10, { 48, -1 }, { "rct2.ride.4x4" }, { RIDE_TYPE_MONSTER_TRUCKS } },
    /*  55 */ { ResearchTab::gentle, 0, 1, 6, { -1, -1 }, { "rct2.ride.golf1" }, { RIDE_TYPE_MINI_GOLF } },
    /*  56 */ { ResearchTab::gentle, 0, 2, 12, { 49, -1 }, { "rct2.ride.helicar" }, { RIDE_TYPE_MINI_HELICOPTERS } },
    /*  57 */ { ResearchTab::gentle, 0, 3, 0, { 51, -1 }, { "rct2.ride.obs1" }, { RIDE_TYPE_OBSERVATION_TOWER } },
    /*  58 */ { ResearchTab::gentle, 0, 3, 6, { 55, -1 }, { "rct2.ride.hmaze" }, { RIDE_TYPE_MAZE } },
    /*  59 */ { ResearchTab::gentle, 0, 3, 10, { 48, -1 }, { "rct2.ride.dodg1" }, { RIDE_TYPE_DODGEMS } },
    /*  60 */ { ResearchTab::gentle, 0, 3, 12, { 49, -1 }, { "rct2.ride.gtc" }, { RIDE_TYPE_GHOST_TRAIN } },
    /*  61 */ { ResearchTab::gentle, 0, 4, 9, { 50, 59 }, { "rct2.ride.fsauc" }, { RIDE_TYPE_FLYING_SAUCERS } },
    // Thrill
    /*  62 */ { ResearchTab::thrill, 0, 0, 0, { -1, -1 }, { "rct2.ride.twist1" }, { RIDE_TYPE_TWIST } },
    /*  63 */ { ResearchTab::thrill, 0, 0, 3, { -1, -1 }, { "rct2.ride.swsh1" }, { RIDE_TYPE_SWINGING_SHIP } },
    /*  64 */ { ResearchTab::thrill, 0, 4, 4, { -1, -1 }, { "rct2.ride.kart1" }, { RIDE_TYPE_GO_KARTS } },
    /*  65 */ { ResearchTab::thrill, 0, 2, 2, { 63, -1 }, { "rct2.ride.swsh2" }, { RIDE_TYPE_SWINGING_INVERTER_SHIP } },
    /*  66 */ { ResearchTab::thrill, 0, 3, 1, { 65, -1 }, { "rct2.ride.enterp" }, { RIDE_TYPE_ENTERPRISE } },
    /*  67 */ { ResearchTab::thrill, 0, 1, 6, { -1, -1 }, { "rct2.ride.c3d" }, { RIDE_TYPE_3D_CINEMA } },
    /*  68 */ { ResearchTab::thrill, 0, 1, 4, { 63, -1 }, { "rct2.ride.mcarpet1" }, { RIDE_TYPE_MAGIC_CARPET } },
    /*  69 */ { ResearchTab::thrill, 0, 3, 3, { 68, -1 }, { "rct2.ride.topsp1" }, { RIDE_TYPE_TOP_SPIN } },
    /*  70 */ { ResearchTab::thrill, 0, 3, 5, { 68, 67 }, { "rct2.ride.simpod" }, { RIDE_TYPE_MOTION_SIMULATOR } },
    /*  71 */ { ResearchTab::thrill, 0, 4, 6, { -1, -1 }, { "rct2.ride.ssc1" }, { RIDE_TYPE_LAUNCHED_FREEFALL } },
    /*  72 */ { ResearchTab::thrill, 0, 4, 2, { 65, -1 }, { "rct2.ride.gdrop1" }, { RIDE_TYPE_ROTO_DROP } },
    // Water
    /*  73 */ { ResearchTab::water, 0, 0, 2, { -1, -1 }, { "rct2.ride.rboat" }, { RIDE_TYPE_BOAT_HIRE } },
    /*  74 */ { ResearchTab::water, 0, 1, 0, { 73, -1 }, { "rct2.ride.submar" }, { RIDE_TYPE_SUBMARINE_RIDE } },
    /*  75 */ { ResearchTab::water, 0, 1, 2, { 73, -1 }, { "rct2.ride.ding1" }, { RIDE_TYPE_DINGHY_SLIDE } },
    /*  76 */ { ResearchTab::water, 0, 1, 4, { 73, -1 }, { "rct2.ride.rftboat" }, { RIDE_TYPE_RIVER_RAFTS } },
    /*  77 */ { ResearchTab::water, 0, 2, 4, { 76, -1 }, { "rct2.ride.lfb1" }, { RIDE_TYPE_LOG_FLUME } },
    /*  78 */ { ResearchTab::water, 0, 4, 3, { 77, -1 }, { "rct2.ride.rapboat" }, { RIDE_TYPE_RIVER_RAPIDS } },
    /*  79 */ { ResearchTab::water, 0, 4, 5, { 77, -1 }, { "rct2.ride.spboat" }, { RIDE_TYPE_SPLASH_BOATS } },
    // Shops: Facilities
    /*  80 */ { ResearchTab::shops, 0, 0, 0, { -1, -1 }, { "rct2.ride.tlt1" }, { RIDE_TYPE_TOILETS } },
    /*  81 */ { ResearchTab::shops, 0, 2, 0, { 80, -1 }, { "rct2.ride.faid1" }, { RIDE_TYPE_FIRST_AID } },
    /*  82 */ { ResearchTab::shops, 0, 2, 2, { -1, -1 }, { "rct2.ride.infok" }, { RIDE_TYPE_INFORMATION_KIOSK } },
    /*  83 */ { ResearchTab::shops, 0, 3, 2, { 82, -1 }, { "rct2.ride.atm1" }, { RIDE_TYPE_CASH_MACHINE } },
    // Shops: Souvenirs
    /*  84 */ { ResearchTab::shops, 1, 0, 2, { -1, -1 }, { "rct2.ride.balln" }, {  } },
    /*  85 */ { ResearchTab::shops, 1, 1, 2, { 84, -1 }, { "rct2.ride.souvs", "rct2tt.ride.softoyst" }, { RIDE_TYPE_SHOP } },
    /*  86 */ { ResearchTab::shops, 1, 2, 0, { -1, -1 }, { "rct2.ride.hatst" }, {  } },
    /*  87 */ { ResearchTab::shops, 1, 3, 2, { -1, -1 }, { "rct2.ride.tshrt", "rct2tt.ride.1960tsrt" }, {  } },
    /*  88 */ { ResearchTab::shops, 1, 3, 4, { -1, -1 }, { "rct2.ride.sungst" }, {  } },
    // Shops: Drinks
    /*  89 */ { ResearchTab::shops, 2, 0, 0, { -1, -1 }, { "rct2.ride.drnks", "rct2tt.ride.moonjuce" }, { RIDE_TYPE_DRINK_STALL } },
    /*  90 */ { ResearchTab::shops, 2, 1, 0, { 89, -1 }, { "rct2.ride.lemst", "rct2tt.ride.mktstal2" }, {  } },
    /*  91 */ { ResearchTab::shops, 2, 2, 0, { 90, -1 }, { "rct2.ride.icetst" }, {  } },
    /*  92 */ { ResearchTab::shops, 2, 2, 2, { -1, -1 }, { "rct2.ride.hchoc" }, {  } },
    /*  93 */ { ResearchTab::shops, 2, 3, 2, { 92, -1 }, { "rct2.ride.coffs" }, {  } },
    // Shops: Sweets
    /*  94 */ { ResearchTab::shops, 3, 0, 0, { -1, -1 }, { "rct2.ride.icecr1", "rct1.ride.fruity_ices_stall" }, {  } },
    /*  95 */ { ResearchTab::shops, 3, 1, 2, { -1, -1 }, { "rct2.ride.cndyf" }, {  } },
    /*  96 */ { ResearchTab::shops, 3, 2, 0, { 94, -1 }, { "rct2.ride.icecr2" }, {  } },
    /*  97 */ { ResearchTab::shops, 3, 3, 2, { 95, -1 }, { "rct2.ride.toffs", "rct2tt.ride.mktstal1" }, {  } },
    // Shops: Bakery
    /*  98 */ { ResearchTab::shops, 4, 1, 0, { -1, -1 }, { "rct2.ride.dough" }, {  } },
    /*  99 */ { ResearchTab::shops, 4, 2, 0, { 98, -1 }, { "rct2.ride.cookst" }, {  } },
    /* 100 */ { ResearchTab::shops, 4, 3, 2, { -1, -1 }, { "rct2.ride.pretst" }, {  } },
    /* 101 */ { ResearchTab::shops, 4, 3, 0, { 99, -1 }, { "rct2.ride.funcake" }, {  } },
    // Shops: Fast food
    /* 102 */ { ResearchTab::shops, 5, 0, 1, { -1, -1 }, { "rct2.ride.chpsh", "rct2.ride.chpsh2" }, {  } },
    /* 103 */ { ResearchTab::shops, 5, 1, 0, { 102, -1 }, { "rct2.ride.hotds" }, {  } },
    /* 104 */ { ResearchTab::shops, 5, 2, 2, { 102, -1 }, { "rct2.ride.chcks" }, {  } },
    /* 105 */ { ResearchTab::shops, 5, 3, 0, { 102, -1 }, { "rct2.ride.burgb", "rct2tt.ride.1920sand" }, { RIDE_TYPE_FOOD_STALL } },
    /* 106 */ { ResearchTab::shops, 5, 3, 2, { 104, -1 }, { "rct2.ride.chknug" }, {  } },
    /* 107 */ { ResearchTab::shops, 5, 3, 6, { -1, -1 }, { "rct2.ride.rsaus" }, {  } },
    /* 108 */ { ResearchTab::shops, 5, 3, 4, { 110, -1 }, { "rct2.ride.pizzs" }, {  } },
    /* 109 */ { ResearchTab::shops, 5, 0, 4, { -1, -1 }, { "rct2.ride.popcs" }, {  } },
    /* 110 */ { ResearchTab::shops, 5, 2, 4, { -1, -1 }, { "rct2.ride.substl" }, {  } },
    // Shops: Asian
    /* 111 */ { ResearchTab::shops, 6, 1, 2, { -1, -1 }, { "rct2.ride.mbsoup", "rct2tt.ride.medisoup" }, {  } },
    /* 112 */ { ResearchTab::shops, 6, 2, 2, { 114, 111 }, { "rct2.ride.wonton" }, {  } },
    /* 113 */ { ResearchTab::shops, 6, 2, 0, { 114, 111 }, { "rct2.ride.bnoodles" }, {  } },
    /* 114 */ { ResearchTab::shops, 6, 1, 0, { -1, -1 }, { "rct2.ride.frnood" }, {  } },
    /* 115 */ { ResearchTab::shops, 6, 0, 4, { -1, -1 }, { "rct2.ride.soybean" }, {  } },
    /* 116 */ { ResearchTab::shops, 6, 3, 4, { 117, -1 }, { "rct2.ride.cindr" }, {  } },
    /* 117 */ { ResearchTab::shops, 6, 2, 4, { -1, -1 }, { "rct2.ride.starfrdr" }, {  } },
    /* 118 */ { ResearchTab::shops, 6, 3, 6, { -1, -1 }, { "rct2.ride.sqdst", "rct2tt.ride.mythosea" }, {  } },
    // Scenery: Nature
    /* 119 */ { ResearchTab::scenery, 0, 0, 2, { -1, -1 }, { "rct2.scenery_group.scgjungl" }, {  } },
    /* 120 */ { ResearchTab::scenery, 0, 0, 4, { -1, -1 }, { "rct2.scenery_group.scgjuras" }, {  } },
    /* 121 */ { ResearchTab::scenery, 0, 1, 0, { -1, -1 }, { "rct2.scenery_group.scgwater" }, {  } },
    /* 122 */ { ResearchTab::scenery, 0, 1, 2, { -1, -1 }, { "rct2.scenery_group.scgsnow" }, {  } },
    /* 123 */ { ResearchTab::scenery, 0, 1, 4, { -1, -1 }, { "rct2tt.scenery_group.scgjurra" }, {  } },
    /* 124 */ { ResearchTab::scenery, 0, 1, 6, { -1, -1 }, { "rct2dlc.scenery_group.scgpanda" }, {  } },
    // Scenery: History & Adventure
    /* 125 */ { ResearchTab::scenery, 1, 0, 1, { -1, -1 }, { "rct2.scenery_group.scgmine" }, {  } },
    /* 126 */ { ResearchTab::scenery, 1, 0, 3, { -1, -1 }, { "rct2.scenery_group.scgclass" }, {  } },
    /* 127 */ { ResearchTab::scenery, 1, 0, 5, { -1, -1 }, { "rct2.scenery_group.scgegypt" }, {  } },
    /* 128 */ { ResearchTab::scenery, 1, 0, 7, { -1, -1 }, { "rct2.scenery_group.scgmedie" }, {  } },
    /* 129 */ { ResearchTab::scenery, 1, 1, 0, { -1, -1 }, { "rct2.scenery_group.scgorien" }, {  } },
    /* 130 */ { ResearchTab::scenery, 1, 1, 2, { -1, -1 }, { "rct2.scenery_group.scgwwest" }, {  } },
    /* 131 */ { ResearchTab::scenery, 1, 1, 4, { -1, -1 }, { "rct2.scenery_group.scgpirat" }, {  } },
    /* 132 */ { ResearchTab::scenery, 1, 1, 6, { -1, -1 }, { "rct2tt.scenery_group.scgmediv" }, {  } },
    /* 133 */ { ResearchTab::scenery, 1, 1, 8, { -1, -1 }, { "rct2tt.scenery_group.scgmytho" }, {  } },
    // Scenery: Fantasy & Space
    /* 134 */ { ResearchTab::scenery, 2, 0, 1, { -1, -1 }, { "rct2.scenery_group.scgabstr" }, {  } },
    /* 135 */ { ResearchTab::scenery, 2, 0, 3, { -1, -1 }, { "rct2.scenery_group.scgwond" }, {  } },
    /* 136 */ { ResearchTab::scenery, 2, 0, 5, { -1, -1 }, { "rct2.scenery_group.scgspook" }, {  } },
    /* 137 */ { ResearchTab::scenery, 2, 0, 7, { -1, -1 }, { "rct2.scenery_group.scgmart" }, {  } },
    /* 138 */ { ResearchTab::scenery, 2, 1, 0, { -1, -1 }, { "rct2.scenery_group.scghallo" }, {  } },
    /* 139 */ { ResearchTab::scenery, 2, 1, 2, { -1, -1 }, { "rct2.scenery_group.scgspace" }, {  } },
    /* 140 */ { ResearchTab::scenery, 2, 1, 4, { -1, -1 }, { "rct2.scenery_group.scggiant" }, {  } },
    /* 141 */ { ResearchTab::scenery, 2, 1, 6, { -1, -1 }, { "rct2.scenery_group.scgcandy" }, {  } },
    /* 142 */ { ResearchTab::scenery, 2, 1, 8, { -1, -1 }, { "rct2tt.scenery_group.scgfutur" }, {  } },
    // Scenery: Other
    /* 143 */ { ResearchTab::scenery, 3, 0, 0, { -1, -1 }, { "rct2.scenery_group.scgurban" }, {  } },
    /* 144 */ { ResearchTab::scenery, 3, 1, 1, { -1, -1 }, { "rct2.scenery_group.scgindus" }, {  } },
    /* 145 */ { ResearchTab::scenery, 3, 1, 3, { -1, -1 }, { "rct2.scenery_group.scgsixfl" }, {  } },
    /* 146 */ { ResearchTab::scenery, 3, 0, 6, { -1, -1 }, { "rct2.scenery_group.scgsport" }, {  } },
    /* 147 */ { ResearchTab::scenery, 3, 0, 2, { -1, -1 }, { "rct2tt.scenery_group.scg1920s" }, {  } },
    /* 148 */ { ResearchTab::scenery, 3, 0, 4, { -1, -1 }, { "rct2tt.scenery_group.scg1920w" }, {  } },
    /* 149 */ { ResearchTab::scenery, 3, 1, 5, { -1, -1 }, { "rct2tt.scenery_group.scg1960s" }, {  } },
    // Scenery: World
    /* 150 */ { ResearchTab::scenery, 4, 0, 0, { -1, -1 }, { "rct2ww.scenery_group.scgafric" }, {  } },
    /* 151 */ { ResearchTab::scenery, 4, 0, 2, { -1, -1 }, { "rct2ww.scenery_group.scgasia" }, {  } },
    /* 152 */ { ResearchTab::scenery, 4, 0, 4, { -1, -1 }, { "rct2ww.scenery_group.scgnamrc" }, {  } },
    /* 153 */ { ResearchTab::scenery, 4, 0, 6, { -1, -1 }, { "rct2ww.scenery_group.scgsamer" }, {  } },
    /* 154 */ { ResearchTab::scenery, 4, 1, 1, { -1, -1 }, { "rct2ww.scenery_group.scgaustr" }, {  } },
    /* 155 */ { ResearchTab::scenery, 4, 1, 3, { -1, -1 }, { "rct2ww.scenery_group.scgeurop" }, {  } },
    /* 156 */ { ResearchTab::scenery, 4, 1, 5, { -1, -1 }, { "rct2ww.scenery_group.scgartic" }, {  } },
    // </slots>
};
// clang-format on

static constexpr std::string_view kAlwaysOwned[] = {
    "rct2.scenery_group.scgtrees", "rct2.scenery_group.scgshrub", "rct2.scenery_group.scggardn",
    "rct2.scenery_group.scgpathx", "rct2.scenery_group.scgfence", "rct2.scenery_group.scgwalls",
};

static constexpr auto kSlots = [] {
    std::array<ResearchSlot, std::size(kDefinitions)> slots{};
    std::copy(std::begin(kDefinitions), std::end(kDefinitions), slots.begin());
    return slots;
}();

std::span<const ResearchSlot> ResearchLayoutSlots()
{
    return kSlots;
}

uint8_t ResearchLayoutGroupCount(ResearchTab tab)
{
    uint8_t count = 1;
    for (const auto& slot : kSlots)
    {
        if (slot.tab == tab)
            count = std::max<uint8_t>(count, slot.group + 1);
    }
    return count;
}

int16_t ResearchLayoutFindSlot(EntryType type, ride_type_t rideType, std::string_view objectId)
{
    if (!objectId.empty())
    {
        if (std::find(std::begin(kAlwaysOwned), std::end(kAlwaysOwned), objectId) != std::end(kAlwaysOwned))
            return kResearchSlotAlwaysOwned;
        for (size_t i = 0; i < kSlots.size(); i++)
        {
            if (std::find(kSlots[i].objects.begin(), kSlots[i].objects.end(), objectId) != kSlots[i].objects.end())
                return static_cast<int16_t>(i);
        }
    }
    if (type == EntryType::ride && rideType != kRideTypeNull)
    {
        for (size_t i = 0; i < kSlots.size(); i++)
        {
            if (std::find(kSlots[i].rideTypes.begin(), kSlots[i].rideTypes.end(), rideType) != kSlots[i].rideTypes.end())
                return static_cast<int16_t>(i);
        }
    }
    return kResearchSlotNone;
}
