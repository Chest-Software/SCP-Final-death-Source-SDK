// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once

// Preparation-only repair. Valve's 25-unit sampling can leave a gap between
// a steep staircase and its landing. Verify the real sequence of steps with
// the same human MoveProbe used at runtime, then splice a persistent area.
inline int SCPValidateMeshSteps( CAI_BaseNPC *probe )
{
    if ( !TheNavMesh || TheNavMesh->IsGenerating() ) return 0;
    CUtlVector<CNavArea *> original;
    original.AddVectorToTail( TheNavAreas );
    int stitched = 0, tested = 0;
    for ( int i = 0; i < original.Count() && tested < 4096; ++i )
    {
        CNavArea *a = original[i];
        if ( a->HasAttributes( NAV_MESH_CROUCH | NAV_MESH_JUMP ) ) continue;
        Extent extent; a->GetExtent( &extent );
        extent.lo -= Vector( 64, 64, 64 ); extent.hi += Vector( 64, 64, 64 );
        CUtlVector<CNavArea *> nearby;
        TheNavMesh->CollectAreasOverlappingExtent( extent, &nearby );
        for ( int j = 0; j < nearby.Count() && tested < 4096; ++j )
        {
            CNavArea *b = nearby[j];
            if ( b->GetID() <= a->GetID() || b->HasAttributes( NAV_MESH_CROUCH | NAV_MESH_JUMP ) ) continue;
            const Vector &an = a->GetCorner( NORTH_WEST ), &as = a->GetCorner( SOUTH_EAST );
            const Vector &bn = b->GetCorner( NORTH_WEST ), &bs = b->GetCorner( SOUTH_EAST );
            Vector p, q;
            if ( as.x < bn.x || bs.x < an.x )
            {
                const float lo = Max( an.y, bn.y ), hi = Min( as.y, bs.y );
                if ( hi - lo < 8 ) continue;
                p = Vector( as.x < bn.x ? as.x : an.x, ( lo + hi ) * 0.5f, 0 );
                q = Vector( as.x < bn.x ? bn.x : bs.x, p.y, 0 );
            }
            else if ( as.y < bn.y || bs.y < an.y )
            {
                const float lo = Max( an.x, bn.x ), hi = Min( as.x, bs.x );
                if ( hi - lo < 8 ) continue;
                p = Vector( ( lo + hi ) * 0.5f, as.y < bn.y ? as.y : an.y, 0 );
                q = Vector( p.x, as.y < bn.y ? bn.y : bs.y, 0 );
            }
            else continue; // overlapping XY floors must not be joined vertically
            p.z = a->GetZ( p ); q.z = b->GetZ( q );
            if ( ( p - q ).Length2D() > 64 || fabsf( p.z - q.z ) > 64 ) continue;
            const Vector middle = ( p + q ) * 0.5f;
            if ( CNavArea *covered = TheNavMesh->GetNavArea( middle + Vector( 0, 0, 24 ), 48 ) )
                if ( covered != a && covered != b && fabsf( covered->GetZ( middle ) - middle.z ) < 24 ) continue;
            ++tested;
            AIMoveTrace_t there, back;
            probe->GetMoveProbe()->MoveLimit( NAV_GROUND, p + Vector( 0, 0, 1 ), q + Vector( 0, 0, 1 ),
                MASK_NPCSOLID_BRUSHONLY, NULL, 100, AIMLF_IGNORE_TRANSIENTS, &there );
            if ( IsMoveBlocked( there ) ) continue;
            probe->GetMoveProbe()->MoveLimit( NAV_GROUND, q + Vector( 0, 0, 1 ), p + Vector( 0, 0, 1 ),
                MASK_NPCSOLID_BRUSHONLY, NULL, 100, AIMLF_IGNORE_TRANSIENTS, &back );
            if ( IsMoveBlocked( back ) ) continue;
            if ( a->SpliceEdit( b ) ) ++stitched;
        }
    }
    Msg( "[SCP_MESH_BAKE] tested=%d stitched=%d areas=%u\n", tested, stitched, TheNavMesh->GetNavAreaCount() );
    return stitched;
}
