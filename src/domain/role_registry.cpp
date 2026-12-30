#include "domain/role_registry.hpp"

#include <algorithm>

namespace sarp::domain
{

const std::vector<std::string> &GetAll41SkillColumns()
{
    static const std::vector<std::string> kSkills = {
        // Weapon skills (18)
        "melee_blunt", "melee_bladed", "heavy_tools",
        "pistol", "pistol_silenced", "desert_eagle",
        "shotgun", "sawnoff_shotgun", "spas12_shotgun",
        "micro_uzi", "tec9_skill", "mp5",
        "ak47", "m4", "country_rifle", "sniper_rifle",
        "heavy_ordnance", "throwables",
        // Physical and vehicle skills (7)
        "stamina", "muscle", "driving_skill", "bike_skill",
        "cycling_skill", "flying_skill", "lung_capacity",
        // Criminal skills (6)
        "lockpicking", "hotwiring", "safe_cracking",
        "pickpocketing", "demolitions", "stealth",
        // Crafting and industrial skills (5)
        "mechanics", "gunsmithing", "chemistry",
        "mining_logging", "metallurgy",
        // Medical and survival skills (5)
        "first_aid", "surgery", "survivalism",
        "forensics", "charisma_barter"
    };
    return kSkills;
}

bool IsValidSkillColumn(const std::string &skillName)
{
    const auto &all = GetAll41SkillColumns();
    return std::find(all.begin(), all.end(), skillName) != all.end();
}

const std::vector<InteriorPreset> &GetInteriorPresets()
{
    static const std::vector<InteriorPreset> kPresets = {
        // RESIDENTIAL (Trailers, Apartments, Safehouses, Houses, Mansions)
        {"INT_TRAILER_BASIC",        "Rusty Desert Trailer",             "TRAILER",    "RESIDENTIAL", 1,  244.41,   305.03,   999.14,  270.0, "INT_TRAILER_BASIC"},
        {"INT_TRAILER_CLEAN",        "Renovated Mobile Home",            "TRAILER",    "RESIDENTIAL", 2,  226.30,  1240.00,  1082.14,   90.0, "INT_TRAILER_CLEAN"},
        {"INT_APT_STUDIO",           "Economy Studio Apartment",         "APARTMENT",  "RESIDENTIAL", 5, 2233.69, -1115.26,  1050.88,    0.0, "INT_APT_STUDIO"},
        {"INT_APT_LOW",              "Ganton Low-Rise Apartment",        "APARTMENT",  "RESIDENTIAL", 8, 2365.22, -1135.59,  1050.88,    0.0, "INT_APT_LOW"},
        {"INT_APT_MEDIUM",           "Downtown Two-Bedroom Suite",       "APARTMENT",  "RESIDENTIAL", 10,2260.76, -1210.45,  1049.02,   90.0, "INT_APT_MEDIUM"},
        {"INT_APT_LUXURY",           "Temple Luxury Penthouse",          "APARTMENT",  "RESIDENTIAL", 6, 2317.82, -1026.75,  1050.21,    0.0, "INT_APT_LUXURY"},
        {"INT_HOUSE_RYDER",          "Ganton Bungalow (Ryder)",          "HOUSE",      "RESIDENTIAL", 2, 2468.84, -1698.36,  1013.51,   90.0, "INT_HOUSE_RYDER"},
        {"INT_HOUSE_SWEET",          "Grove Family House (Sweet)",       "HOUSE",      "RESIDENTIAL", 1, 2527.02, -1679.21,  1015.50,  270.0, "INT_HOUSE_SWEET"},
        {"INT_HOUSE_CJ",             "Johnson Family House",             "HOUSE",      "RESIDENTIAL", 3, 2496.05, -1692.92,  1014.74,  180.0, "INT_HOUSE_CJ"},
        {"INT_HOUSE_SUBURBAN",       "Suburban Family Residence",        "HOUSE",      "RESIDENTIAL", 6, 2196.79, -1204.35,  1049.02,   90.0, "INT_HOUSE_SUBURBAN"},
        {"INT_HOUSE_COLONEL",        "Colonel Fuhrberger Residence",     "HOUSE",      "RESIDENTIAL", 8, 2807.62, -1174.10,  1025.57,    0.0, "INT_HOUSE_COLONEL"},
        {"INT_HOUSE_VICTORIAN",      "San Fierro Victorian Townhouse",   "HOUSE",      "RESIDENTIAL", 5, 2308.79, -1212.88,  1049.02,    0.0, "INT_HOUSE_VICTORIAN"},
        {"INT_HOUSE_SAFEHOUSE_1",    "Hashbury Safehouse",               "HOUSE",      "RESIDENTIAL", 1,  223.04,  1287.08,  1082.14,    0.0, "INT_HOUSE_SAFEHOUSE_1"},
        {"INT_HOUSE_SAFEHOUSE_2",    "Redsands West Safehouse",          "HOUSE",      "RESIDENTIAL", 4,  260.98,  1284.30,  1080.26,    0.0, "INT_HOUSE_SAFEHOUSE_2"},
        {"INT_HOUSE_SAFEHOUSE_3",    "Prickle Pine Safehouse",           "HOUSE",      "RESIDENTIAL", 5,  226.78,  1114.29,  1080.99,  270.0, "INT_HOUSE_SAFEHOUSE_3"},
        {"INT_HOUSE_SAFEHOUSE_4",    "Verdant Bluffs Safehouse",         "HOUSE",      "RESIDENTIAL", 15, 295.14,  1472.26,  1080.26,    0.0, "INT_HOUSE_SAFEHOUSE_4"},
        {"INT_HOUSE_SAFEHOUSE_5",    "El Corona Safehouse",              "HOUSE",      "RESIDENTIAL", 15, 328.05,  1477.73,  1084.44,    0.0, "INT_HOUSE_SAFEHOUSE_5"},
        {"INT_HOUSE_SAFEHOUSE_6",    "Willowfield Safehouse",            "HOUSE",      "RESIDENTIAL", 15, 387.22,  1471.73,  1080.19,   90.0, "INT_HOUSE_SAFEHOUSE_6"},
        {"INT_HOUSE_DENISE",         "Denise Bedroom Suite",             "HOUSE",      "RESIDENTIAL", 1,  245.23,   304.76,   999.15,  270.0, "INT_HOUSE_DENISE"},
        {"INT_HOUSE_MILLIE",         "Millie Luxury Suite",              "HOUSE",      "RESIDENTIAL", 6,  346.87,   309.26,   999.16,  270.0, "INT_HOUSE_MILLIE"},
        {"INT_HOUSE_KATIE",          "Katie San Fierro House",           "HOUSE",      "RESIDENTIAL", 2,  266.50,   305.00,   999.15,  270.0, "INT_HOUSE_KATIE"},
        {"INT_HOUSE_JEFFERSON_MOTEL","Jefferson Motel Interior",         "APARTMENT",  "RESIDENTIAL", 15,2216.12, -1150.51,  1025.80,  270.0, "INT_HOUSE_JEFFERSON_MOTEL"},
        {"INT_MANSION_MADD_DOGG",    "Madd Dogg Vinewood Mansion",       "MANSION",    "RESIDENTIAL", 5, 1261.11,  -785.40,  1091.91,  270.0, "INT_MANSION_MADD_DOGG"},
        {"INT_MANSION_EXECUTIVE",    "Mulholland Executive Estate",      "MANSION",    "RESIDENTIAL", 12,2324.42, -1149.55,  1050.71,    0.0, "INT_MANSION_EXECUTIVE"},
        {"INT_MANSION_HOTEL_SUITE",  "V-Rock Luxury Hotel Suite",        "MANSION",    "RESIDENTIAL", 1, 2233.80,  1712.23,  1011.76,  180.0, "INT_MANSION_HOTEL_SUITE"},

        // COMMERCIAL (24/7, Bars, Clubs, Restaurants, Shops, Casinos, Offices)
        {"INT_COMM_247_STORE",       "24/7 Retail Storefront #1",        "COMMERCIAL", "COMMERCIAL",  18, -25.88,  -185.87,  1003.55,    0.0, "INT_COMM_247_STORE"},
        {"INT_COMM_247_SUPER",       "24/7 Supermarket #2",              "COMMERCIAL", "COMMERCIAL",  17, -25.13,  -139.07,  1003.55,    0.0, "INT_COMM_247_SUPER"},
        {"INT_COMM_247_MINI",        "24/7 Mini Mart #3",                "COMMERCIAL", "COMMERCIAL",  16, -25.88,  -139.07,  1003.55,    0.0, "INT_COMM_247_MINI"},
        {"INT_COMM_247_LARGE",       "24/7 Hypermarket #4",              "COMMERCIAL", "COMMERCIAL",  10,   6.09,   -29.27,  1003.55,    0.0, "INT_COMM_247_LARGE"},
        {"INT_COMM_BAR_LOUNGE",      "Ten Green Bottles Bar",            "COMMERCIAL", "COMMERCIAL",  11, 501.98,   -69.15,   998.76,  180.0, "INT_COMM_BAR_LOUNGE"},
        {"INT_COMM_ALHAMBRA_CLUB",   "Alhambra Nightclub",               "COMMERCIAL", "COMMERCIAL",  17, 493.39,   -22.72,  1000.68,    0.0, "INT_COMM_ALHAMBRA_CLUB"},
        {"INT_COMM_PIG_PEN",         "Pig Pen Strip Lounge",             "COMMERCIAL", "COMMERCIAL",  2, 1204.81,   -11.59,  1000.92,    0.0, "INT_COMM_PIG_PEN"},
        {"INT_COMM_JIZZY_CLUB",      "Jizzy Pleasure Domes",             "COMMERCIAL", "COMMERCIAL",  3,-2636.69,  1402.42,   906.46,    0.0, "INT_COMM_JIZZY_CLUB"},
        {"INT_COMM_BURGER_SHOT",     "Burger Shot Diner",                "COMMERCIAL", "COMMERCIAL",  10, 363.41,   -74.57,  1001.51,  315.0, "INT_COMM_BURGER_SHOT"},
        {"INT_COMM_CLUCKIN_BELL",    "Cluckin Bell Restaurant",          "COMMERCIAL", "COMMERCIAL",  9,  365.67,   -11.61,  1001.85,    0.0, "INT_COMM_CLUCKIN_BELL"},
        {"INT_COMM_PIZZA_STACK",     "Well Stacked Pizza Co",            "COMMERCIAL", "COMMERCIAL",  5,  372.35,  -133.55,  1001.49,    0.0, "INT_COMM_PIZZA_STACK"},
        {"INT_COMM_DONUT_SHOP",      "Rusty Browns Donut Shop",          "COMMERCIAL", "COMMERCIAL",  17, 377.15,  -193.30,  1000.64,    0.0, "INT_COMM_DONUT_SHOP"},
        {"INT_COMM_BINCO",           "Binco Clothing Store",             "COMMERCIAL", "COMMERCIAL",  15, 207.74,  -109.02,  1005.13,    0.0, "INT_COMM_BINCO"},
        {"INT_COMM_SUBURBAN",        "SubUrban Apparel",                 "COMMERCIAL", "COMMERCIAL",  1,  203.78,   -48.49,  1001.80,    0.0, "INT_COMM_SUBURBAN"},
        {"INT_COMM_ZIP",             "ZIP Fashion Store",                "COMMERCIAL", "COMMERCIAL",  18, 161.39,   -93.16,  1001.80,    0.0, "INT_COMM_ZIP"},
        {"INT_COMM_DIDIER_SACHS",    "Didier Sachs Luxury Boutique",     "COMMERCIAL", "COMMERCIAL",  14, 204.33,  -166.69,  1000.52,    0.0, "INT_COMM_DIDIER_SACHS"},
        {"INT_COMM_VICTIM",          "Victim Designer Store",            "COMMERCIAL", "COMMERCIAL",  5,  226.29,    -7.43,  1002.21,   90.0, "INT_COMM_VICTIM"},
        {"INT_COMM_PROLAPS",         "ProLaps Sporting Goods",           "COMMERCIAL", "COMMERCIAL",  3,  207.06,  -138.80,  1003.51,    0.0, "INT_COMM_PROLAPS"},
        {"INT_COMM_AMMUNATION_1",    "Ammu-Nation Standard",             "COMMERCIAL", "COMMERCIAL",  1,  286.15,   -40.64,  1001.52,    0.0, "INT_COMM_AMMUNATION_1"},
        {"INT_COMM_AMMUNATION_2",    "Ammu-Nation Firing Range",         "COMMERCIAL", "COMMERCIAL",  4,  285.80,   -84.55,  1001.52,    0.0, "INT_COMM_AMMUNATION_2"},
        {"INT_COMM_AMMUNATION_3",    "Ammu-Nation Compact",              "COMMERCIAL", "COMMERCIAL",  6,  296.92,  -108.07,  1001.52,    0.0, "INT_COMM_AMMUNATION_3"},
        {"INT_COMM_BARBER",          "Old Reece Barber Shop",            "COMMERCIAL", "COMMERCIAL",  2,  411.63,   -21.43,  1001.80,    0.0, "INT_COMM_BARBER"},
        {"INT_COMM_TATTOO",          "Hemlock Tattoo Parlor",            "COMMERCIAL", "COMMERCIAL",  16,-204.44,   -26.45,  1002.27,    0.0, "INT_COMM_TATTOO"},
        {"INT_COMM_SEX_SHOP",        "Adult Novelty Store",              "COMMERCIAL", "COMMERCIAL",  3, -100.37,   -24.93,  1000.72,    0.0, "INT_COMM_SEX_SHOP"},
        {"INT_COMM_OFFICE_SUITE",    "Corporate Executive Office",       "COMMERCIAL", "COMMERCIAL",  3, 1494.33,  1304.94,  1093.29,  270.0, "INT_COMM_OFFICE_SUITE"},
        {"INT_COMM_BETTING_SHOP",    "Inside Track Betting Shop",        "COMMERCIAL", "COMMERCIAL",  3,  834.60,     7.38,  1004.18,   90.0, "INT_COMM_BETTING_SHOP"},
        {"INT_COMM_CASINO_DRAGONS",  "Four Dragons Casino",              "COMMERCIAL", "COMMERCIAL",  10,2016.27,  1017.78,   996.88,   90.0, "INT_COMM_CASINO_DRAGONS"},
        {"INT_COMM_CASINO_CALIGULA", "Caligulas Palace Casino",          "COMMERCIAL", "COMMERCIAL",  1, 2233.80,  1712.23,  1011.76,  180.0, "INT_COMM_CASINO_CALIGULA"},

        // INDUSTRIAL (Warehouses, Factories, Labs)
        {"INT_WAREHOUSE_SMALL",      "Small Storage Depot",              "WAREHOUSE",  "INDUSTRIAL",  1, 1412.64,    -1.79,  1000.92,   90.0, "INT_WAREHOUSE_SMALL"},
        {"INT_WAREHOUSE_INDUSTRIAL", "Heavy Freight Warehouse",          "WAREHOUSE",  "INDUSTRIAL",  18,1302.52,    -1.79,  1001.03,   90.0, "INT_WAREHOUSE_INDUSTRIAL"},
        {"INT_IND_MEAT_FACTORY",     "Sindacco Abattoir Meat Factory",   "WAREHOUSE",  "INDUSTRIAL",  1,  965.00,  2160.00,  1011.03,   90.0, "INT_IND_MEAT_FACTORY"},
        {"INT_IND_CRACK_PALACE",     "Big Smoke Crack Palace",           "WAREHOUSE",  "INDUSTRIAL",  2, 2543.46, -1308.38,  1026.73,    0.0, "INT_IND_CRACK_PALACE"},
        {"INT_IND_RC_SHOP",          "Zero RC Electronics Lab",         "WAREHOUSE",  "INDUSTRIAL",  6,-2240.47,   137.06,  1035.41,  270.0, "INT_IND_RC_SHOP"},
        {"INT_IND_SHERMAN_DAM",      "Sherman Dam Generator Hall",       "WAREHOUSE",  "INDUSTRIAL",  17,-959.50,  1952.80,     9.00,  180.0, "INT_IND_SHERMAN_DAM"},

        // GARAGE (Dedicated Garage Interiors)
        {"INT_GARAGE_SMALL",         "Small 2-Car Private Garage",       "GARAGE",     "GARAGE",      3,  617.53,  -124.21,   997.99,   90.0, "INT_GARAGE_SMALL"},
        {"INT_GARAGE_PRIVATE",       "Private 4-Car Garage Bay",         "GARAGE",     "GARAGE",      3,  617.53,  -124.21,   997.99,   90.0, "INT_GARAGE_PRIVATE"},
        {"INT_GARAGE_TRANSFENDER",   "TransFender Auto Workshop",        "GARAGE",     "GARAGE",      1,  617.54,    -1.99,  1000.68,   90.0, "INT_GARAGE_TRANSFENDER"},
        {"INT_GARAGE_LOCO_LOW",      "Loco Low Co Lowrider Bay",         "GARAGE",     "GARAGE",      2,  615.28,   -74.29,   997.99,   90.0, "INT_GARAGE_LOCO_LOW"},
        {"INT_GARAGE_WHEEL_ARCH",    "Wheel Arch Angels Tuning Bay",     "GARAGE",     "GARAGE",      1,  616.78,  -124.40,   997.99,   90.0, "INT_GARAGE_WHEEL_ARCH"},
        {"INT_GARAGE_DOHERTY",       "Doherty Heavy Service Hangar",     "GARAGE",     "GARAGE",      18,1302.51,    -1.78,  1001.02,   90.0, "INT_GARAGE_DOHERTY"},

        // GOVERNMENT (Police, FBI, City Hall, Military, Driving School)
        {"INT_LSPD_HQ",              "LSPD Central Precinct Command",    "ORG_HQ",     "GOVERNMENT",  6,  246.78,    63.90,  1003.64,    0.0, "INT_LSPD_HQ"},
        {"INT_SFPD_HQ",              "SFPD Metropolitan Headquarters",   "ORG_HQ",     "GOVERNMENT",  10, 246.37,   109.25,  1003.22,    0.0, "INT_SFPD_HQ"},
        {"INT_LVPD_HQ",              "LVPD Tactical Precinct",           "ORG_HQ",     "GOVERNMENT",  3,  288.74,   169.35,  1007.17,    0.0, "INT_LVPD_HQ"},
        {"INT_FBI_COMMAND",          "Federal Command & Operations Hub", "ORG_HQ",     "GOVERNMENT",  3,  238.66,   139.35,  1003.02,    0.0, "INT_FBI_COMMAND"},
        {"INT_GOV_PLANNING",         "City Hall Planning Department",    "ORG_HQ",     "GOVERNMENT",  3,  384.81,   173.80,  1008.38,   90.0, "INT_GOV_PLANNING"},
        {"INT_GOV_DRIVING_SCHOOL",   "San Fierro Driving School",        "ORG_HQ",     "GOVERNMENT",  3,-2029.80,  -106.68,  1035.17,    0.0, "INT_GOV_DRIVING_SCHOOL"},
        {"INT_GOV_FLIGHT_SCHOOL",    "Verdant Meadows Flight Briefing",  "ORG_HQ",     "GOVERNMENT",  3,  414.29,  2536.60,    10.00,  180.0, "INT_GOV_FLIGHT_SCHOOL"},
        {"INT_GOV_AREA69",           "Area 69 Underground Command",      "ORG_HQ",     "GOVERNMENT",  0,  268.57,  1883.99,   -30.09,  270.0, "INT_GOV_AREA69"},

        // SPECIAL (Gyms, Stadiums, Jet, Liberty City, Caligula Vault)
        {"INT_SPEC_GYM_LS",          "Ganton Boxing Gym",                "COMMERCIAL", "SPECIAL",     5,  772.11,    -3.89,  1000.73,    0.0, "INT_SPEC_GYM_LS"},
        {"INT_SPEC_GYM_SF",          "Cobra Marital Arts Gym",           "COMMERCIAL", "SPECIAL",     6,  774.21,   -48.92,  1000.59,    0.0, "INT_SPEC_GYM_SF"},
        {"INT_SPEC_GYM_LV",          "Below The Belt Gym",               "COMMERCIAL", "SPECIAL",     7,  773.58,   -77.09,  1000.66,    0.0, "INT_SPEC_GYM_LV"},
        {"INT_SPEC_SHAMAL_CABIN",    "Shamal Private Jet Cabin",         "MANSION",    "SPECIAL",     1,    1.81,    32.38,  1199.59,    0.0, "INT_SPEC_SHAMAL_CABIN"},
        {"INT_SPEC_ANDROMADA",       "Andromada Cargo Hold",             "WAREHOUSE",  "SPECIAL",     9,  315.85,  1024.50,  1949.79,    0.0, "INT_SPEC_ANDROMADA"},
        {"INT_SPEC_BLOODBOWL",       "Bloodbowl Arena Stadium",          "COMMERCIAL", "SPECIAL",     15,-1394.20,  987.62,  1023.96,    0.0, "INT_SPEC_BLOODBOWL"},
        {"INT_SPEC_DIRTTRACK",       "Dirtring Motocross Stadium",       "COMMERCIAL", "SPECIAL",     4,-1424.93, -664.59,  1059.86,    0.0, "INT_SPEC_DIRTTRACK"},
        {"INT_SPEC_8TRACK",          "8-Track Racing Stadium",           "COMMERCIAL", "SPECIAL",     7,-1395.96, -208.20,  1051.17,    0.0, "INT_SPEC_8TRACK"},
        {"INT_SPEC_KICKSTART",       "Kickstart Stunt Arena",            "COMMERCIAL", "SPECIAL",     14,-1410.72, 1591.16,  1052.53,    0.0, "INT_SPEC_KICKSTART"}
    };
    return kPresets;
}

const InteriorPreset *FindInteriorPreset(const std::string &presetCode)
{
    for (const auto &p : GetInteriorPresets())
    {
        if (p.presetCode == presetCode)
        {
            return &p;
        }
    }
    return nullptr;
}

std::string GetLocalizedRoleDisplayName(int32_t roleId)
{
    switch (roleId)
    {
        case 1:  return "Бомж";
        case 2:  return "Вуличний залежний";
        case 3:  return "Проститутка";
        case 4:  return "Психопат";
        case 5:  return "Звичайний громадянин";
        case 6:  return "Ветеран бойових дій";
        case 7:  return "Бойовик Аль Каїди";
        case 8:  return "Автомеханік";
        case 9:  return "Вуличний хуліган";
        case 10: return "Олігарх у вигнанні";
        case 11: return "Минулий детектив";
        case 12: return "Підпільний хірург";
        case 13: return "Портовий контрабандист";
        case 14: return "Далекобійник";
        case 15: return "Наркохімік із Мексики";
        case 16: return "Зброяр-нелегал";
        case 17: return "Байкер 1%";
        case 18: return "Пілот-контрабандист";
        case 19: return "Болотний браконьєр";
        case 20: return "Шахтар-стахановець";
        case 21: return "Викидайло-атлет";
        case 22: return "Кишеньковий злодій";
        case 23: return "Сектант-піроман";
        case 24: return "Колишній боєць SWAT";
        case 25: return "Син депутата";
        default: break;
    }
    if (const auto *r = FindRoleTemplate(roleId))
    {
        return r->displayName;
    }
    return "Невідома роль";
}

namespace
{
Json::Value makeOutfitMeta(const std::string &outfitCode, bool equipped = true)
{
    Json::Value m(Json::objectValue);
    m["outfit_code"] = outfitCode;
    m["equipped"] = equipped;
    return m;
}
} // namespace

const std::vector<RoleTemplate> &GetAllRoleTemplates()
{
    static const std::vector<RoleTemplate> kRoles = {
        // 1. The Gutter Rat
        {
            1, "ROLE_GUTTER_RAT", "The Gutter Rat (Gutter Survivor)", "CITIZEN",
            10, 0, 0, 0, 0,
            "OUTFIT_GUTTER_RAT", "STYLE_NORMAL",
            PERK_NO_POISON,
            1758.5, -1895.2, 13.5, 270.0,
            {{"stamina", 700}, {"survivalism", 850}, {"stealth", 600}, {"muscle", 100}},
            {},
            {
                {"FOOD_WATER_BOTTLE", 1, 0, false, Json::objectValue},
                {"FOOD_LIQUOR_BOTTLE", 1, 0, false, Json::objectValue},
                {"FOOD_CIGARETTE_PACK", 1, 0, true, Json::objectValue},
                {"GEAR_CLOTHING_OUTFIT", 1, 0, true, makeOutfitMeta("OUTFIT_GUTTER_RAT", true)}
            }
        },
        // 2. The Tweaker
        {
            2, "ROLE_TWEAKER", "The Tweaker (Street Addict)", "CITIZEN",
            45, 0, 0, 0, 0,
            "OUTFIT_TWEAKER", "STYLE_NORMAL",
            PERK_DRUG_BOOST,
            2140.4, -1664.2, 15.1, 90.0,
            {{"stamina", 800}, {"stealth", 500}, {"muscle", 100}},
            {},
            {
                {"ILLEGAL_HARD_DRUG", 3, 0, false, Json::objectValue},
                {"ILLEGAL_WEED_PACK", 2, 0, false, Json::objectValue},
                {"MELEE_KNIFE", 1, 0, false, Json::objectValue},
                {"GEAR_CLOTHING_OUTFIT", 1, 0, true, makeOutfitMeta("OUTFIT_TWEAKER", true)}
            }
        },
        // 3. The Streetwalker
        {
            3, "ROLE_STREETWALKER", "The Streetwalker", "CITIZEN",
            350, 0, 0, 0, 0,
            "OUTFIT_STREETWALKER", "STYLE_NORMAL",
            PERK_DOUBLE_LAYER2,
            1834.0, -1682.5, 13.4, 180.0,
            {{"charisma_barter", 750}, {"pickpocketing", 500}, {"pistol", 250}, {"muscle", 100}},
            {{"muscle", 300}},
            {
                {"ELEC_MOBILE_PHONE", 1, 0, true, Json::objectValue},
                {"FOOD_CIGARETTE_PACK", 1, 0, true, Json::objectValue},
                {"WEAPON_PISTOL_9MM", 1, 15, false, Json::objectValue},
                {"AMMO_9X19_PARABELLUM", 15, 0, false, Json::objectValue},
                {"GEAR_CLOTHING_OUTFIT", 1, 0, true, makeOutfitMeta("OUTFIT_STREETWALKER", true)}
            }
        },
        // 4. The Unhinged Psycho
        {
            4, "ROLE_UNHINGED_PSYCHO", "The Unhinged Psycho", "CITIZEN",
            150, 0, 0, 0, 0,
            "OUTFIT_PSYCHO", "STYLE_KNEEHEAD",
            PERK_NO_WEAPON_LIC,
            -86.2, -1168.4, 2.2, 0.0,
            {{"muscle", 1000}, {"stealth", 700}, {"melee_blunt", 850}},
            {},
            {
                {"MELEE_SHOVEL", 1, 0, false, Json::objectValue},
                {"MELEE_BRASS_KNUCKLES", 1, 0, true, Json::objectValue},
                {"GEAR_BALACLAVA", 1, 0, true, Json::objectValue},
                {"GEAR_CLOTHING_OUTFIT", 1, 0, true, makeOutfitMeta("OUTFIT_PSYCHO", true)}
            }
        },
        // 5. The Average Joe
        {
            5, "ROLE_AVERAGE_JOE", "The Average Joe (Law-Abiding Civilian)", "CITIZEN",
            1500, 0, 0, 0, 0,
            "OUTFIT_CASUAL_MALE", "STYLE_NORMAL",
            PERK_TAX_DISCOUNT_20,
            1481.2, -1740.6, 13.5, 0.0,
            {{"charisma_barter", 500}, {"driving_skill", 500}, {"stamina", 300}, {"muscle", 250}},
            {},
            {
                {"ELEC_MOBILE_PHONE", 1, 0, true, Json::objectValue},
                {"DOC_BANK_CARD", 1, 0, true, Json::objectValue},
                {"GEAR_BACKPACK", 1, 0, false, Json::objectValue},
                {"FOOD_FASTFOOD_BURGER", 2, 0, false, Json::objectValue},
                {"FOOD_WATER_BOTTLE", 1, 0, false, Json::objectValue},
                {"GEAR_CLOTHING_OUTFIT", 1, 0, true, makeOutfitMeta("OUTFIT_CASUAL_MALE", true)}
            }
        },
        // 6. The Shell-Shocked Veteran
        {
            6, "ROLE_VETERAN", "The Shell-Shocked Veteran (Combat Veteran)", "CITIZEN",
            400, 0, 0, 0, 0,
            "OUTFIT_VETERAN", "STYLE_BOXING",
            PERK_RIFLE_WEAR_REDUCE,
            2728.5, -2451.4, 17.6, 90.0,
            {{"m4", 900}, {"pistol", 700}, {"stamina", 850}, {"survivalism", 600}, {"muscle", 600}},
            {},
            {
                {"WEAPON_M4", 1, 200, false, Json::objectValue},
                {"AMMO_556X45_NATO", 200, 0, false, Json::objectValue},
                {"DOC_WEAPON_LICENSE", 1, 0, true, Json::objectValue},
                {"MELEE_KNIFE", 1, 0, true, Json::objectValue},
                {"FOOD_MRE_RATION", 1, 0, false, Json::objectValue},
                {"GEAR_CLOTHING_OUTFIT", 1, 0, true, makeOutfitMeta("OUTFIT_VETERAN", true)}
            }
        },
        // 7. The Desert Radical
        {
            7, "ROLE_DESERT_RADICAL", "The Desert Radical (Insurgent Demolitions Expert)", "IMMIGRANT",
            100, 0, 0, 5, 0,
            "OUTFIT_INSURGENT", "STYLE_NORMAL",
            PERK_FAST_DEMOLITION,
            -287.5, 2608.4, 62.8, 180.0,
            {{"ak47", 950}, {"demolitions", 1000}, {"gunsmithing", 650}, {"survivalism", 600}},
            {},
            {
                {"WEAPON_AK47", 1, 150, false, Json::objectValue},
                {"AMMO_762X39_SOVIET", 150, 0, false, Json::objectValue},
                {"GEAR_BALACLAVA", 1, 0, true, Json::objectValue},
                {"HEAVY_SATCHEL_CHARGE", 1, 0, false, Json::objectValue},
                {"TOOL_BOLT_CUTTERS", 1, 0, false, Json::objectValue},
                {"GEAR_CLOTHING_OUTFIT", 1, 0, true, makeOutfitMeta("OUTFIT_INSURGENT", true)}
            }
        },
        // 8. The Grease Monkey
        {
            8, "ROLE_GREASE_MONKEY", "The Grease Monkey (Underground Mechanic)", "CITIZEN",
            650, 0, 0, 0, 0,
            "OUTFIT_MECHANIC", "STYLE_NORMAL",
            PERK_SPEED_BONUS_10,
            2403.5, -1406.2, 24.0, 90.0,
            {{"mechanics", 1000}, {"driving_skill", 1000}, {"hotwiring", 800}, {"stamina", 300}},
            {{"stamina", 400}},
            {
                {"TOOL_WRENCH_KIT", 1, 0, false, Json::objectValue},
                {"TOOL_FUEL_CANISTER", 1, 0, false, Json::objectValue},
                {"TOOL_LOCKPICK_SET", 1, 0, true, Json::objectValue},
                {"GEAR_CLOTHING_OUTFIT", 1, 0, true, makeOutfitMeta("OUTFIT_MECHANIC", true)}
            }
        },
        // 9. The Hoodlum
        {
            9, "ROLE_HOODLUM", "The Hoodlum (Street Thug)", "CITIZEN",
            120, 0, 0, 0, 0,
            "OUTFIT_GANGSTER", "STYLE_BOXING",
            PERK_LOCKPICK_BONUS_35,
            2495.3, -1690.7, 14.8, 0.0,
            {{"lockpicking", 750}, {"hotwiring", 650}, {"pistol", 450}, {"melee_blunt", 600}},
            {},
            {
                {"MELEE_BASEBALL_BAT", 1, 0, false, Json::objectValue},
                {"MELEE_KNIFE", 1, 0, true, Json::objectValue},
                {"TOOL_LOCKPICK_SET", 1, 0, true, Json::objectValue},
                {"ILLEGAL_WEED_PACK", 1, 0, false, Json::objectValue},
                {"GEAR_CLOTHING_OUTFIT", 1, 0, true, makeOutfitMeta("OUTFIT_GANGSTER", true)}
            }
        },
        // 10. The Oligarch Exile
        {
            10, "ROLE_OLIGARCH_EXILE", "The Oligarch Exile (Foreign Oligarch)", "IMMIGRANT",
            20000, 0, 0, 0, 0,
            "OUTFIT_OLIGARCH_SUIT", "STYLE_NORMAL",
            PERK_CORP_DISCOUNT_25,
            1685.2, -2241.5, 13.5, 180.0,
            {{"charisma_barter", 950}, {"driving_skill", 600}},
            {},
            {
                {"ELEC_MOBILE_PHONE", 1, 0, true, Json::objectValue},
                {"GEAR_DUFFLE_BAG", 1, 0, false, Json::objectValue},
                {"GEAR_CLOTHING_OUTFIT", 1, 0, true, makeOutfitMeta("OUTFIT_OLIGARCH_SUIT", true)}
            }
        },
        // 11. The Burned Detective
        {
            11, "ROLE_BURNED_DETECTIVE", "The Burned Detective (Retired Cop)", "CITIZEN",
            1200, 0, 0, 0, 0,
            "OUTFIT_DETECTIVE", "STYLE_BOXING",
            PERK_COP_SENSE,
            1554.9, -1675.6, 16.2, 90.0,
            {{"pistol", 850}, {"shotgun", 700}, {"forensics", 850}, {"driving_skill", 600}},
            {},
            {
                {"WEAPON_PISTOL_9MM", 1, 60, false, Json::objectValue},
                {"AMMO_9X19_PARABELLUM", 60, 0, false, Json::objectValue},
                {"DOC_WEAPON_LICENSE", 1, 0, true, Json::objectValue},
                {"GEAR_HANDCUFFS", 1, 0, false, Json::objectValue},
                {"ELEC_WALKIE_TALKIE", 1, 0, false, Json::objectValue},
                {"GEAR_CLOTHING_OUTFIT", 1, 0, true, makeOutfitMeta("OUTFIT_DETECTIVE", true)}
            }
        },
        // 12. The Disbarred Surgeon
        {
            12, "ROLE_DISBARRED_SURGEON", "The Disbarred Surgeon (Back-Alley Butcher)", "CITIZEN",
            3000, 0, 0, 0, -10000,
            "OUTFIT_SURGEON", "STYLE_NORMAL",
            PERK_FAST_REVIVE,
            1172.8, -1323.4, 15.4, 270.0,
            {{"surgery", 1000}, {"first_aid", 1000}, {"chemistry", 600}, {"muscle", 150}},
            {},
            {
                {"MED_SURGICAL_KIT", 1, 0, false, Json::objectValue},
                {"MED_FIRST_AID_KIT", 2, 0, false, Json::objectValue},
                {"MED_BANDAGE", 5, 0, true, Json::objectValue},
                {"MED_TOURNIQUET", 3, 0, true, Json::objectValue},
                {"MED_MORPHINE_SYRINGE", 3, 0, true, Json::objectValue},
                {"MELEE_KNIFE", 1, 0, true, Json::objectValue},
                {"GEAR_CLOTHING_OUTFIT", 1, 0, true, makeOutfitMeta("OUTFIT_SURGEON", true)}
            }
        },
        // 13. The Dock Rat
        {
            13, "ROLE_DOCK_RAT", "The Dock Rat (Port Smuggler)", "CITIZEN",
            250, 0, 0, 0, 0,
            "OUTFIT_DOCKWORKER", "STYLE_NORMAL",
            PERK_PORT_SMUGGLER,
            2746.1, -2437.2, 13.6, 0.0,
            {{"muscle", 750}, {"stealth", 600}, {"lockpicking", 500}},
            {},
            {
                {"TOOL_BOLT_CUTTERS", 1, 0, false, Json::objectValue},
                {"FOOD_WATER_BOTTLE", 1, 0, false, Json::objectValue},
                {"GEAR_CLOTHING_OUTFIT", 1, 0, true, makeOutfitMeta("OUTFIT_DOCKWORKER", true)}
            }
        },
        // 14. The Long-Haul Trucker
        {
            14, "ROLE_LONG_HAUL_TRUCKER", "The Long-Haul Trucker (King of the Road)", "CITIZEN",
            2000, 0, 0, 0, 0,
            "OUTFIT_TRUCKER", "STYLE_NORMAL",
            PERK_TRUCKER_BONUS_20,
            -50.2, -1136.8, 1.1, 90.0,
            {{"driving_skill", 950}, {"mechanics", 500}, {"stamina", 600}, {"muscle", 500}},
            {},
            {
                {"ELEC_WALKIE_TALKIE", 1, 0, false, Json::objectValue},
                {"TOOL_FUEL_CANISTER", 1, 0, false, Json::objectValue},
                {"FOOD_CIGARETTE_PACK", 1, 0, true, Json::objectValue},
                {"FOOD_MRE_RATION", 1, 0, false, Json::objectValue},
                {"GEAR_CLOTHING_OUTFIT", 1, 0, true, makeOutfitMeta("OUTFIT_TRUCKER", true)}
            }
        },
        // 15. The Trailer Park Chemist
        {
            15, "ROLE_TRAILER_CHEMIST", "The Trailer Park Chemist (Meth Cook)", "CITIZEN",
            1800, 0, 0, 0, 0,
            "OUTFIT_CHEMIST", "STYLE_NORMAL",
            PERK_CHEM_YIELD_40,
            248.4, 1396.2, 10.6, 0.0,
            {{"chemistry", 1000}, {"sawnoff_shotgun", 500}, {"survivalism", 400}},
            {},
            {
                {"RAW_CHEM_PRECURSORS", 2, 0, false, Json::objectValue},
                {"ILLEGAL_HARD_DRUG", 2, 0, false, Json::objectValue},
                {"WEAPON_SAWNOFF", 1, 14, false, Json::objectValue},
                {"AMMO_12_GAUGE_BUCKSHOT", 14, 0, false, Json::objectValue},
                {"GEAR_CLOTHING_OUTFIT", 1, 0, true, makeOutfitMeta("OUTFIT_CHEMIST", true)}
            }
        },
        // 16. The Gunrunner
        {
            16, "ROLE_GUNRUNNER", "The Gunrunner (Underground Arms Dealer)", "CITIZEN",
            3500, 0, 0, 0, 0,
            "OUTFIT_GUNRUNNER", "STYLE_NORMAL",
            PERK_GUNRUNNER_STEEL_25,
            2180.5, -2253.8, 13.5, 90.0,
            {{"gunsmithing", 1000}, {"pistol_silenced", 800}, {"metallurgy", 600}},
            {},
            {
                {"WEAPON_SILENCED_9MM", 1, 45, false, Json::objectValue},
                {"AMMO_9X19_PARABELLUM", 45, 0, false, Json::objectValue},
                {"TOOL_GUNSMITH_KIT", 1, 0, false, Json::objectValue},
                {"GEAR_BALACLAVA", 1, 0, true, Json::objectValue},
                {"GEAR_CLOTHING_OUTFIT", 1, 0, true, makeOutfitMeta("OUTFIT_GUNRUNNER", true)}
            }
        },
        // 17. The 1% Outlaw Biker
        {
            17, "ROLE_OUTLAW_BIKER", "The 1% Outlaw Biker", "CITIZEN",
            350, 0, 0, 0, 0,
            "OUTFIT_BIKER", "STYLE_GRABKICK",
            PERK_NO_BIKE_FALL,
            681.5, -473.2, 16.3, 180.0,
            {{"bike_skill", 1000}, {"sawnoff_shotgun", 750}, {"mechanics", 550}, {"muscle", 650}},
            {{"driving_skill", 400}},
            {
                {"WEAPON_SAWNOFF", 1, 20, false, Json::objectValue},
                {"AMMO_12_GAUGE_BUCKSHOT", 20, 0, false, Json::objectValue},
                {"FOOD_LIQUOR_BOTTLE", 1, 0, false, Json::objectValue},
                {"MELEE_BRASS_KNUCKLES", 1, 0, true, Json::objectValue},
                {"GEAR_CLOTHING_OUTFIT", 1, 0, true, makeOutfitMeta("OUTFIT_BIKER", true)}
            }
        },
        // 18. The Smuggler Pilot
        {
            18, "ROLE_SMUGGLER_PILOT", "The Smuggler Pilot (Disgraced Cartel Pilot)", "CITIZEN",
            1500, 0, 10000, 0, 0,
            "OUTFIT_PILOT", "STYLE_NORMAL",
            PERK_STEALTH_RADAR_50,
            413.8, 2536.4, 19.1, 180.0,
            {{"flying_skill", 1000}, {"survivalism", 650}, {"mechanics", 400}},
            {},
            {
                {"SPEC_PARACHUTE", 1, 0, false, Json::objectValue},
                {"ELEC_WALKIE_TALKIE", 1, 0, false, Json::objectValue},
                {"ILLEGAL_WEED_PACK", 2, 0, false, Json::objectValue},
                {"GEAR_CLOTHING_OUTFIT", 1, 0, true, makeOutfitMeta("OUTFIT_PILOT", true)}
            }
        },
        // 19. The Swamp Redneck
        {
            19, "ROLE_SWAMP_REDNECK", "The Swamp Redneck (Backwoods Poacher)", "CITIZEN",
            600, 0, 0, 0, 0,
            "OUTFIT_REDNECK", "STYLE_NORMAL",
            PERK_FOREST_YIELD_20,
            -533.8, -179.4, 78.4, 0.0,
            {{"shotgun", 850}, {"sniper_rifle", 650}, {"survivalism", 900}, {"stealth", 750}},
            {},
            {
                {"WEAPON_PUMP_SHOTGUN", 1, 30, false, Json::objectValue},
                {"AMMO_12_GAUGE_BUCKSHOT", 30, 0, false, Json::objectValue},
                {"MELEE_KNIFE", 1, 0, true, Json::objectValue},
                {"TOOL_FUEL_CANISTER", 1, 0, false, Json::objectValue},
                {"GEAR_CLOTHING_OUTFIT", 1, 0, true, makeOutfitMeta("OUTFIT_REDNECK", true)}
            }
        },
        // 20. The Coal Miner
        {
            20, "ROLE_COAL_MINER", "The Coal Miner (Stakhanovite Miner)", "CITIZEN",
            400, 0, 0, 0, 15000,
            "OUTFIT_MINER", "STYLE_NORMAL",
            PERK_MINER_YIELD_35,
            595.4, 872.6, -42.5, 0.0,
            {{"mining_logging", 1000}, {"muscle", 900}, {"metallurgy", 500}, {"heavy_tools", 800}},
            {},
            {
                {"TOOL_MINING_PICKAXE", 1, 0, false, Json::objectValue},
                {"MELEE_SHOVEL", 1, 0, false, Json::objectValue},
                {"FOOD_MRE_RATION", 1, 0, false, Json::objectValue},
                {"GEAR_CLOTHING_OUTFIT", 1, 0, true, makeOutfitMeta("OUTFIT_MINER", true)}
            }
        },
        // 21. The Steroid Gym-Bro
        {
            21, "ROLE_STEROID_GYMBRO", "The Steroid Gym-Bro (Bouncer)", "CITIZEN",
            500, 0, 0, 0, 25000,
            "OUTFIT_GYMBRO", "STYLE_BOXING",
            PERK_HIGH_METABOLISM,
            1968.5, -1722.4, 13.5, 90.0,
            {{"muscle", 1000}, {"stamina", 850}, {"melee_blunt", 900}},
            {},
            {
                {"MELEE_BRASS_KNUCKLES", 1, 0, true, Json::objectValue},
                {"MELEE_BASEBALL_BAT", 1, 0, false, Json::objectValue},
                {"FOOD_WATER_BOTTLE", 3, 0, false, Json::objectValue},
                {"GEAR_CLOTHING_OUTFIT", 1, 0, true, makeOutfitMeta("OUTFIT_GYMBRO", true)}
            }
        },
        // 22. The Street Urchin
        {
            22, "ROLE_STREET_URCHIN", "The Street Urchin (Runaway Pickpocket)", "CITIZEN",
            80, 0, 0, 0, 0,
            "OUTFIT_URCHIN", "STYLE_NORMAL",
            PERK_SILENT_PICKPOCKET,
            2225.4, -1159.8, 25.8, 0.0,
            {{"pickpocketing", 950}, {"lockpicking", 800}, {"cycling_skill", 1000}, {"stamina", 950}},
            {},
            {
                {"TOOL_LOCKPICK_SET", 1, 0, true, Json::objectValue},
                {"SPEC_SPRAYCAN", 1, 0, false, Json::objectValue},
                {"GEAR_CLOTHING_OUTFIT", 1, 0, true, makeOutfitMeta("OUTFIT_URCHIN", true)}
            }
        },
        // 23. The Doomsday Cultist
        {
            23, "ROLE_DOOMSDAY_CULTIST", "The Doomsday Cultist (Pyromaniac Zealot)", "CITIZEN",
            200, 0, 0, 0, 0,
            "OUTFIT_CULTIST", "STYLE_NORMAL",
            PERK_NO_BANK_ACCOUNT,
            -1102.4, -1621.8, 76.4, 0.0,
            {{"survivalism", 850}, {"demolitions", 600}, {"throwables", 800}},
            {},
            {
                {"HEAVY_MOLOTOV", 2, 0, false, Json::objectValue},
                {"MELEE_SHOVEL", 1, 0, false, Json::objectValue},
                {"GEAR_BALACLAVA", 1, 0, true, Json::objectValue},
                {"GEAR_CLOTHING_OUTFIT", 1, 0, true, makeOutfitMeta("OUTFIT_CULTIST", true)}
            }
        },
        // 24. The Ex-SWAT Breacher
        {
            24, "ROLE_EX_SWAT_BREACHER", "The Ex-SWAT Breacher", "CITIZEN",
            900, 0, 0, 0, 0,
            "OUTFIT_SWAT_BREACHER", "STYLE_KUNG_FU",
            PERK_SWAT_DOOR_BREACH,
            2287.0, 2431.8, 10.8, 180.0,
            {{"mp5", 950}, {"spas12_shotgun", 800}, {"first_aid", 600}, {"muscle", 700}},
            {},
            {
                {"WEAPON_MP5", 1, 120, false, Json::objectValue},
                {"AMMO_9X19_PARABELLUM", 120, 0, false, Json::objectValue},
                {"GEAR_BODY_ARMOR", 1, 0, false, Json::objectValue},
                {"GEAR_BALACLAVA", 1, 0, true, Json::objectValue},
                {"GEAR_CLOTHING_OUTFIT", 1, 0, true, makeOutfitMeta("OUTFIT_SWAT_BREACHER", true)}
            }
        },
        // 25. The Spoiled Trust-Fund Kid
        {
            25, "ROLE_TRUST_FUND_KID", "The Spoiled Trust-Fund Kid (Politician's Scion)", "CITIZEN",
            500, 12000, 0, 0, 0,
            "OUTFIT_LUXURY_SCION", "STYLE_NORMAL",
            PERK_VIP_LENIENCY,
            1481.0, -1771.0, 18.8, 0.0,
            {{"charisma_barter", 900}, {"driving_skill", 700}, {"muscle", 100}},
            {},
            {
                {"DOC_BANK_CARD", 1, 0, true, Json::objectValue},
                {"ELEC_MOBILE_PHONE", 1, 0, true, Json::objectValue},
                {"FOOD_CIGARETTE_PACK", 1, 0, true, Json::objectValue},
                {"GEAR_CLOTHING_OUTFIT", 1, 0, true, makeOutfitMeta("OUTFIT_LUXURY_SCION", true)}
            }
        }
    };
    return kRoles;
}

const RoleTemplate *FindRoleTemplate(int32_t roleId)
{
    for (const auto &r : GetAllRoleTemplates())
    {
        if (r.roleId == roleId)
        {
            return &r;
        }
    }
    return nullptr;
}

int64_t CalculateMaxCarryWeightG(int32_t muscleSkill, int32_t roleId)
{
    int32_t clampedMuscle = std::clamp(muscleSkill, 0, 1000);
    int64_t bonusG = 0;
    if (const auto *role = FindRoleTemplate(roleId))
    {
        bonusG = role->carryWeightBonusG;
    }
    return 25000LL + (static_cast<int64_t>(clampedMuscle) * 35LL) + bonusG;
}

int32_t CalculateCharacterAge(int32_t level)
{
    return 17 + std::max(1, level);
}

} // namespace sarp::domain
