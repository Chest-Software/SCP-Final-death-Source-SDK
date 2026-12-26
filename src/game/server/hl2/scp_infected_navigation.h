// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once

#include "ai_pathfinder.h"
#include "ai_navigator.h"
#include "ai_moveprobe.h"
#include "ai_waypoint.h"
#include "ai_node.h"
#include "scp_infected_navmesh.h"

// Private pathfinder: other Source NPCs and their optimization settings are untouched.
// Fallback produces one complete native waypoint chain, never competing movement goals.
static ConVar scp_ai_nav_nodes( "scp_ai_nav_nodes", "192", FCVAR_NONE, "Maximum expanded cells per fallback route.", true, 32, true, 384 );
static ConVar scp_ai_nav_job_ms( "scp_ai_nav_job_ms", "2", FCVAR_NONE, "Fallback CPU budget per route, milliseconds.", true, 0.5f, true, 5 );
static ConVar scp_ai_nav_frame_ms( "scp_ai_nav_frame_ms", "4", FCVAR_NONE, "Shared fallback CPU budget per server frame, milliseconds.", true, 1, true, 8 );

class CSCPInfectedPathfinder : public CAI_Pathfinder
{
public:
    explicit CSCPInfectedPathfinder( CAI_BaseNPC *outer ) : CAI_Pathfinder( outer ),
        m_bDeferred( false ), m_iSearches( 0 ), m_iExpanded( 0 ), m_flLastMS( 0 ), m_flMaxMS( 0 ), m_bSearching( false ) {}
    AI_Waypoint_t *BuildLocalRoute( const Vector &start, const Vector &goal, const CBaseEntity *target,
        int endFlags, int nodeID, int flags, float tolerance ) override
    {
        AI_Waypoint_t *route = CAI_Pathfinder::BuildLocalRoute( start, goal, target, endFlags, nodeID, flags, tolerance );
        Vector from = start;
        for ( AI_Waypoint_t *point = route; point; point = point->GetNext() )
        {
            if ( point->NavType() == NAV_GROUND && fabsf( from.z - point->GetPos().z ) > 24 )
            {
                AIMoveTrace_t trace;
                GetOuter()->GetMoveProbe()->MoveLimit( NAV_GROUND, from, point->GetPos(), MASK_NPCSOLID,
                    target, 100, AIMLF_2D, &trace );
                // Stock local ground routing can accept matching XY on another
                // floor. Require its actual reachable floor to match the goal.
                if ( fabsf( trace.vEndPosition.z - point->GetPos().z ) > 24 )
                { DeleteAll( route ); return NULL; }
            }
            from = point->GetPos();
        }
        return route;
    }
    AI_Waypoint_t *BuildNodeRoute( const Vector &start, const Vector &goal, int flags, float tolerance ) override
    {
        m_bDeferred = false;
        if ( AI_Waypoint_t *route = CAI_Pathfinder::BuildNodeRoute( start, goal, flags, tolerance ) ) return route;
        if ( !( flags & bits_BUILD_GROUND ) || ( goal - start ).Length2D() > 4096 ) return NULL;
        static int budgetFrame = -1;
        static double frameMS = 0;
        if ( budgetFrame != gpGlobals->framecount ) { budgetFrame = gpGlobals->framecount; frameMS = 0; }
        if ( frameMS >= scp_ai_nav_frame_ms.GetFloat() ) { m_bDeferred = true; return NULL; }
        const double began = Plat_FloatTime();
        m_flDeadline = began + Min( double( scp_ai_nav_job_ms.GetFloat() ),
            scp_ai_nav_frame_ms.GetFloat() - frameMS ) / 1000;
        ++m_iSearches;
        AI_Waypoint_t *result = SCPBuildMeshRoute( GetOuter(), start, goal, m_flDeadline );
        if ( result ) ++m_iMeshRoutes;
        else result = Search( start, goal );
        m_flLastMS = ( Plat_FloatTime() - began ) * 1000;
        m_flMaxMS = Max( m_flMaxMS, m_flLastMS ); frameMS += m_flLastMS;
        return result;
    }
    bool m_bDeferred;
    int m_iSearches, m_iExpanded;
    double m_flLastMS, m_flMaxMS;
    int m_iMeshRoutes = 0;
private:
    enum { MAX_CELLS = 768, MAX_PROBES = 2048 };
    struct Cell { Vector pos; int x, y, parent; float g, h; bool closed; };
    Cell m_Cells[MAX_CELLS];
    int m_iCount, m_iProbes;
    int m_iCurrent, m_iDirection;
    bool m_bSearching;
    Vector m_vecSearchStart, m_vecSearchGoal;
    double m_flDeadline;
    bool Budget() const { return m_iProbes < MAX_PROBES && Plat_FloatTime() < m_flDeadline; }
    bool Walkable( const Vector &a, const Vector &b )
    {
        if ( !Budget() ) return false;
        ++m_iProbes;
        AIMoveTrace_t trace;
        GetOuter()->GetMoveProbe()->MoveLimit( NAV_GROUND, a, b, MASK_NPCSOLID,
            GetOuter()->GetNavigator()->GetGoalTarget(), 100, &trace );
        return !IsMoveBlocked( trace );
    }
    bool StepPoint( const Vector &start, const Vector &guess, Vector &point )
    {
        if ( !Budget() ) return false;
        ++m_iProbes;
        AIMoveTrace_t trace;
        // Discover reachable floor using Source's incremental step checks.
        // AIMLF_2D omits only the final height comparison; it still checks
        // the hull, floor, each physical step and ledges along this edge.
        GetOuter()->GetMoveProbe()->MoveLimit( NAV_GROUND, start, guess, MASK_NPCSOLID, NULL, 100, AIMLF_2D, &trace );
        if ( IsMoveBlocked( trace ) ) return false;
        point = trace.vEndPosition + Vector( 0, 0, 1 ); return true;
    }
    AI_Waypoint_t *Chain( int end, const Vector &goal )
    {
        int reverse[MAX_CELLS], count = 0;
        for ( int n = end; n > 0 && count < MAX_CELLS; n = m_Cells[n].parent ) reverse[count++] = n;
        AI_Waypoint_t *head = NULL, *tail = NULL;
        Vector from = m_Cells[0].pos;
        // String-pull verified edges: fewer corners, continuous native steering.
        while ( count > 0 )
        {
            if ( Walkable( from, goal ) ) break;
            int take = count - 1;
            for ( int i = Max( 0, count - 8 ); i < count - 1; ++i )
                if ( Walkable( from, m_Cells[reverse[i]].pos ) ) { take = i; break; }
            const Vector point = m_Cells[reverse[take]].pos;
            AI_Waypoint_t *next = new AI_Waypoint_t( point, 0, NAV_GROUND, bits_WP_TO_DETOUR, NO_NODE );
            if ( tail ) tail->SetNext( next ); else head = next;
            tail = next; from = point; count = take;
        }
        AI_Waypoint_t *last = new AI_Waypoint_t( goal, 0, NAV_GROUND, bits_WP_TO_GOAL, NO_NODE );
        if ( tail ) tail->SetNext( last ); else head = last;
        return head;
    }
    AI_Waypoint_t *Search( const Vector &start, const Vector &goal )
    {
        if ( !m_bSearching || ( start - m_vecSearchStart ).Length() > 64 || ( goal - m_vecSearchGoal ).Length() > 128 )
        {
            m_bSearching = true; m_vecSearchStart = start; m_vecSearchGoal = goal;
            m_iExpanded = m_iProbes = 0; m_iCount = 1; m_iCurrent = -1; m_iDirection = 0;
            m_Cells[0] = { start, 0, 0, -1, 0, ( goal - start ).Length(), false };
            if ( Walkable( start, goal ) ) { m_bSearching = false; return new AI_Waypoint_t( goal, 0, NAV_GROUND, bits_WP_TO_GOAL, NO_NODE ); }
        }
        const int offsets[8][2] = { {1,0},{0,1},{-1,0},{0,-1},{1,1},{-1,1},{-1,-1},{1,-1} };
        while ( ( m_iExpanded < scp_ai_nav_nodes.GetInt() || m_iCurrent >= 0 ) && Budget() )
        {
            if ( m_iCurrent < 0 )
            {
                int best = -1; float score = FLT_MAX;
                for ( int i = 0; i < m_iCount; ++i )
                    if ( !m_Cells[i].closed && m_Cells[i].g + m_Cells[i].h * 1.1f < score )
                    { score = m_Cells[i].g + m_Cells[i].h * 1.1f; best = i; }
                if ( best < 0 ) { m_bSearching = false; return NULL; }
                m_iCurrent = best; m_iDirection = -1; m_Cells[best].closed = true; ++m_iExpanded;
            }
            Cell &cur = m_Cells[m_iCurrent];
            if ( m_iDirection < 0 )
            {
                if ( cur.h < 512 && Walkable( cur.pos, m_vecSearchGoal ) )
                { m_bSearching = false; return Chain( m_iCurrent, m_vecSearchGoal ); }
                if ( !Budget() ) break;
                m_iDirection = 0;
            }
            for ( ; m_iDirection < 8 && Budget(); ++m_iDirection )
            {
                const int dir = m_iDirection;
                const int x = cur.x + offsets[dir][0], y = cur.y + offsets[dir][1];
                Vector point;
                if ( !StepPoint( cur.pos, Vector( m_vecSearchStart.x + x * 64, m_vecSearchStart.y + y * 64, cur.pos.z ), point ) )
                { if ( !Budget() ) break; continue; }
                int index = -1;
                for ( int i = 0; i < m_iCount; ++i )
                    if ( m_Cells[i].x == x && m_Cells[i].y == y && fabsf( m_Cells[i].pos.z - point.z ) < 32 ) { index = i; break; }
                const float g = cur.g + ( point - cur.pos ).Length();
                if ( index >= 0 && ( m_Cells[index].closed || g >= m_Cells[index].g ) ) continue;
                if ( index < 0 ) { if ( m_iCount == MAX_CELLS ) continue; index = m_iCount++; }
                m_Cells[index] = { point, x, y, m_iCurrent, g, ( m_vecSearchGoal - point ).Length(), false };
            }
            if ( m_iDirection >= 8 ) m_iCurrent = -1;
        }
        if ( m_iProbes < MAX_PROBES && ( m_iExpanded < scp_ai_nav_nodes.GetInt() || m_iCurrent >= 0 ) ) m_bDeferred = true;
        else m_bSearching = false;
        return NULL;
    }
};

