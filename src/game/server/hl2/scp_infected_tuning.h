// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
#include "igamesystem.h"

class CSCPAIConfiguration : public CAutoGameSystem
{
public:
    CSCPAIConfiguration() : CAutoGameSystem( "SCP AI tuning" ) {}
    void LevelInitPostEntity() override { engine->ServerCommand( "exec scp_ai.cfg\n" ); }
};
static CSCPAIConfiguration g_SCPAIConfiguration;

// Server-side tuning. Values are bounded; no script polling or configuration I/O in Think.
static ConVar scp_ai_run_speed( "scp_ai_run_speed", "195", FCVAR_NONE, "Infected chase speed.", true, 80, true, 300 );
static ConVar scp_ai_walk_speed( "scp_ai_walk_speed", "90", FCVAR_NONE, "Infected search/formation speed.", true, 40, true, 160 );
static ConVar scp_ai_doctor_run( "scp_ai_doctor_run", "175", FCVAR_NONE, "Solo doctor retreat speed.", true, 80, true, 260 );
static ConVar scp_ai_doctor_walk( "scp_ai_doctor_walk", "80", FCVAR_NONE, "Doctor patrol speed.", true, 40, true, 140 );
static ConVar scp_ai_vision_range( "scp_ai_vision_range", "2200", FCVAR_NONE, "Maximum visual acquisition range.", true, 256, true, 4096 );
static ConVar scp_ai_memory( "scp_ai_memory", "10", FCVAR_NONE, "Observation expiry, seconds including search.", true, 4, true, 30 );
static ConVar scp_ai_chase_memory( "scp_ai_chase_memory", "4", FCVAR_NONE, "Time before last-known pursuit becomes search.", true, 1, true, 10 );
static ConVar scp_ai_repath( "scp_ai_repath", "0.45", FCVAR_NONE, "Minimum interval for updating a changed route.", true, 0.2f, true, 2 );
static ConVar scp_ai_retry( "scp_ai_retry", "3", FCVAR_NONE, "Retry delay for a failed route.", true, 1, true, 10 );
static ConVar scp_ai_damage( "scp_ai_damage", "12", FCVAR_NONE, "Damage for one confirmed melee hit.", true, 1, true, 100 );
static ConVar scp_ai_attack_pause( "scp_ai_attack_pause", "0.55", FCVAR_NONE, "Recovery between melee swings, seconds.", true, 0.2f, true, 3 );
static ConVar scp_ai_guard_range( "scp_ai_guard_range", "480", FCVAR_NONE, "Threat distance for guard engagement; release adds 240.", true, 180, true, 900 );

