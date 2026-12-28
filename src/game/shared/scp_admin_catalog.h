// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#ifndef SCP_ADMIN_CATALOG_H
#define SCP_ADMIN_CATALOG_H
#ifdef _WIN32
#pragma once
#endif

// Shared built-in catalog and identifier check. Custom classes also require
// a successful server-side lookup in the active Lua weapon registry.
inline bool SCPAdminWeaponClassname(const char *name)
{
    if (!name || !*name) return false;
    int length = 0;
    for (; *name; ++name)
    {
        if (++length >= 80 || !((*name >= 'a' && *name <= 'z') ||
            (*name >= '0' && *name <= '9') || *name == '_')) return false;
    }
    return true;
}

struct SCPAdminSpawn
{
    const char *classname;
    const char *model;
    const char *name;
    const char *equipment;
};

static const SCPAdminSpawn SCPAdminNPCs[] =
{
    { "npc_headcrab", "models/headcrabclassic.mdl", "#SCPAdmin_Headcrab", "" },
    { "npc_antlion", "models/antlion.mdl", "#SCPAdmin_Antlion", "" },
    { "npc_manhack", "models/manhack.mdl", "#SCPAdmin_Manhack", "" },
    { "npc_scp_infected_classd", "models/scp/infected/class_d_art.mdl", "Infected Class-D (random)", "" },
    { "npc_scp_infected_classd_masked", "models/scp/infected/class_d_art_masked.mdl", "Infected Class-D - bandaged", "" },
    { "npc_scp_infected_staff", "models/scp/infected/staff_01.mdl", "Infected staff (random)", "" },
    { "npc_scp_infected_staff_masked", "models/scp/infected/staff_01_masked.mdl", "Infected staff - bandaged", "" },
    { "npc_scp049", "models/scp/049/doctor.mdl", "SCP-049", "" },
    { "npc_scp096", "models/scp/096/shy.mdl", "SCP-096", "" },

};

static const SCPAdminSpawn SCPAdminWeapons[] =
{
    { "weapon_crowbar", "models/weapons/w_crowbar.mdl", "#SCPAdmin_Crowbar", "" },
    { "weapon_pistol", "models/weapons/w_pistol.mdl", "#SCPAdmin_Pistol", "" },
    { "weapon_357", "models/weapons/w_357.mdl", "#SCPAdmin_Revolver", "" },
    { "weapon_smg1", "models/weapons/w_smg1.mdl", "SMG", "" },
    { "weapon_ar2", "models/weapons/w_irifle.mdl", "AR2", "" },
    { "weapon_shotgun", "models/weapons/w_shotgun.mdl", "#SCPAdmin_Shotgun", "" },
    { "weapon_crossbow", "models/weapons/w_crossbow.mdl", "#SCPAdmin_Crossbow", "" },
    { "weapon_rpg", "models/weapons/w_rocket_launcher.mdl", "RPG", "" },
    { "weapon_frag", "models/weapons/w_grenade.mdl", "#SCPAdmin_Grenade", "" },
    { "weapon_physcannon", "models/weapons/w_physics.mdl", "#SCPAdmin_GravityGun", "" },
};

#endif
