// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
#include "nav_mesh.h"
#include "nav_pathfind.h"

// Use Valve's persistent map topology (also used by NextBot), retaining the
// Source NPC motor, models, combat and information-limited destination.
static ConVar scp_ai_navmesh( "scp_ai_navmesh", "1", FCVAR_NONE, "Use a prepared Valve navigation mesh when the AI node route is unavailable." );

class CSCPMeshPathCost
{
public:
    CSCPMeshPathCost( double deadline, float step ) : m_Deadline( deadline ), m_Step( step ), m_Calls( 0 ) {}
    float operator()( CNavArea *area, CNavArea *from, const CNavLadder *ladder, const CFuncElevator *elevator, float length )
    {
        if ( !from ) return 0;
        if ( ++m_Calls > 2048 || Plat_FloatTime() > m_Deadline || ladder || elevator ||
            area->HasAttributes( NAV_MESH_CROUCH | NAV_MESH_JUMP ) ) return -1;
        // Area centres may differ by a full flight. Check the shared edge,
        // rather than rejecting a sloped staircase based on centre height.
        if ( fabsf( from->ComputeAdjacentConnectionHeightChange( area ) ) > m_Step + 1 ) return -1;
        return from->GetCostSoFar() + ( length > 0 ? length : ( area->GetCenter() - from->GetCenter() ).Length() );
    }
private:
    double m_Deadline;
    float m_Step;
    int m_Calls;
};

inline AI_Waypoint_t *SCPBuildMeshRoute( CAI_BaseNPC *npc, const Vector &start, const Vector &goal, double deadline )
{
    if ( !scp_ai_navmesh.GetBool() || !TheNavMesh || TheNavMesh->IsGenerating() || !TheNavMesh->GetNavAreaCount() ) return NULL;
    CNavArea *first = TheNavMesh->GetNearestNavArea( start, false, 96, true, true );
    CNavArea *last = TheNavMesh->GetNearestNavArea( goal, false, 96, true, true );
    if ( !first || !last || first == last ) return NULL;
    Vector close;
    first->GetClosestPointOnArea( start, &close );
    if ( fabsf( close.z - start.z ) > 24 ) return NULL;
    last->GetClosestPointOnArea( goal, &close );
    if ( fabsf( close.z - goal.z ) > 24 ) return NULL;
    CSCPMeshPathCost cost( deadline, npc->StepHeight() );
    if ( !NavAreaBuildPath( first, last, &goal, cost, NULL, 12000, TEAM_ANY ) ) return NULL;
    CNavArea *reverse[512]; int count = 0;
    for ( CNavArea *area = last; area && area != first && count < ARRAYSIZE( reverse ); area = area->GetParent() ) reverse[count++] = area;
    if ( count == ARRAYSIZE( reverse ) || !count ) return NULL;
    AI_Waypoint_t *head = NULL, *tail = NULL;
    for ( int i = count - 1; i >= 0; --i )
    {
        CNavArea *to = reverse[i], *from = to->GetParent();
        if ( !from || to->GetParentHow() > GO_WEST ) { DeleteAll( head ); return NULL; }
        Vector portal; float halfWidth;
        from->ComputePortal( to, (NavDirType)to->GetParentHow(), &portal, &halfWidth );
        portal.z = Max( from->GetZ( portal ), to->GetZ( portal ) ) + 1;
        if ( !head )
        {
            // Check entry against current props; later segments retain native
            // local avoidance and are checked by the motor while traversing.
            AIMoveTrace_t trace;
            npc->GetMoveProbe()->MoveLimit( NAV_GROUND, start, portal, MASK_NPCSOLID, NULL, 100, &trace );
            if ( IsMoveBlocked( trace ) ) return NULL;
        }
        int flags = bits_WP_TO_DETOUR;
        if ( fabsf( from->GetCenter().z - to->GetCenter().z ) > npc->StepHeight() ) flags |= bits_WP_DONT_SIMPLIFY;
        AI_Waypoint_t *point = new AI_Waypoint_t( portal, 0, NAV_GROUND, flags, NO_NODE );
        if ( tail ) tail->SetNext( point ); else head = point;
        tail = point;
    }
    tail->SetNext( new AI_Waypoint_t( goal, 0, NAV_GROUND, bits_WP_TO_GOAL, NO_NODE ) );
    return head;
}
