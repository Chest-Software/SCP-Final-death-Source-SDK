// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "cbase.h"
#include "ai_basenpc.h"
#include "ai_blended_movement.h"
#include "ai_hull.h"
#include "ai_motor.h"
#include "ai_navigator.h"
#include "ai_memory.h"
#include "ai_senses.h"
#include "ai_network.h"
#include "player.h"
#include "ammodef.h"
#include "soundent.h"
#include "scp_infected_tuning.h"
#include "scp_infected_navigation.h"
#include "scp_infected_nav_bake.h"
#include "tier0/memdbgon.h"

enum { TASK_INFECTED_STRIKE = LAST_SHARED_TASK, TASK_INFECTED_TACTICS };
enum { SCHED_INFECTED_STRIKE = LAST_SHARED_SCHEDULE, SCHED_INFECTED_TACTICS };
enum InfectedOrder { ORDER_FREE, ORDER_GUARD, ORDER_ASSAULT, ORDER_RETURN, ORDER_FOLLOW, ORDER_DEFEND };
enum InfectedBehavior { BH_IDLE, BH_FOLLOW, BH_PURSUE, BH_SEARCH, BH_HOLD, BH_RETREAT, BH_PATROL, BH_HOME };
// Information expires from its observation time, not from its relay time.
static float ContactExpire() { return scp_ai_memory.GetFloat(); }
static float ContactChase() { return Min( scp_ai_chase_memory.GetFloat(), ContactExpire() - 1 ); }
static bool SCPNavReached( const Vector &from, const Vector &goal, float radius )
{
    return ( goal - from ).Length2D() <= radius && fabsf( goal.z - from.z ) <= 24;
}
static ConVar scp_infected_debug( "scp_infected_debug", "0", FCVAR_CHEAT );
static bool g_bSCPNavBakePending = false;

// Human infected: no headcrab, torso splitting, leaps or player restraint.
class CNPC_SCPInfected : public CAI_BlendedNPC
{
public:
    DECLARE_CLASS( CNPC_SCPInfected, CAI_BlendedNPC );
    DECLARE_DATADESC();
    void Precache() override;
    void Spawn() override;
    Class_T Classify() override { return CLASS_ZOMBIE; }
    // CAI_Motor uses degrees per tenth of a second, not per second.
    float MaxYawSpeed() override { return IsCurSchedule( SCHED_INFECTED_STRIKE ) ? 12.0f : ( IsDoctor() ? 12.0f : 15.0f ); }
    void OnChangeActivity( Activity activity ) override;
    CAI_Pathfinder *CreatePathfinder() override { return new CSCPInfectedPathfinder( this ); }
    bool IsCurTaskContinuousMove() override
    {
        const Task_t *task = GetTask();
        return task && task->iTask == TASK_INFECTED_TACTICS ? true : BaseClass::IsCurTaskContinuousMove();
    }
    float GetIdealSpeed() const override
    {
        CNPC_SCPInfected *self = const_cast<CNPC_SCPInfected *>( this );
        if ( self->GetActivity() == ACT_RUN ) return self->IsDoctor() ? scp_ai_doctor_run.GetFloat() : scp_ai_run_speed.GetFloat();
        if ( self->GetActivity() == ACT_WALK ) return self->IsDoctor() ? scp_ai_doctor_walk.GetFloat() : scp_ai_walk_speed.GetFloat();
        return BaseClass::GetIdealSpeed();
    }
    int MeleeAttack1Conditions( float dot, float distance ) override;
    int SelectSchedule() override;
    void StartTask( const Task_t *task ) override;
    void RunTask( const Task_t *task ) override;
    void PrescheduleThink() override;
    int OnTakeDamage_Alive( const CTakeDamageInfo &info ) override;
    bool IsValidEnemy( CBaseEntity *entity ) override
    {
        return entity && entity->IsPlayer() && entity->IsAlive() &&
            !ToBasePlayer( entity )->IsObserver() && !( entity->GetFlags() & FL_NOTARGET ) &&
            BaseClass::IsValidEnemy( entity );
    }
    bool ShouldProbeCollideAgainstEntity( CBaseEntity *entity ) override
    {
        if ( dynamic_cast<CNPC_SCPInfected *>( entity ) ) return false;
        return BaseClass::ShouldProbeCollideAgainstEntity( entity );
    }
    int SelectFailSchedule( int, int, AI_TaskFailureCode_t ) override { return SCHED_INFECTED_TACTICS; }
    bool IsDoctor() { return FClassnameIs( this, "npc_scp049" ); }
    bool MayFight()
    {
        if ( IsDoctor() ) return false;
        return !m_hCommander || !m_hCommander->IsAlive() ||
            m_iOrder == ORDER_ASSAULT || m_iOrder == ORDER_DEFEND;
    }
    void Report();
    void InputReport( inputdata_t& ) { Report(); }
    void InputRecall( inputdata_t& )
    {
        if ( IsDoctor() ) { m_flRecallUntil = gpGlobals->curtime + 8; CommandFollowers(); }
    }
    DEFINE_CUSTOM_AI;
private:
    void Strike();
    bool m_bStruck;
    float m_flNextAttack;
    float m_flAttackDeadline;
    void Observe();
    void RememberContact( CBaseEntity *target, const Vector &where, float when, bool firsthand = false );
    void CommandFollowers();
    void ThinkMovement();
    bool CanStrike();
    void ResetRoute();
    void ChangeOrder( int order );
    void SetBehavior( int behavior );
    void FaceContact();
    void Navigate( const Vector &goal, Activity activity, float tolerance );
    bool GroundPoint( const Vector &candidate, Vector &result );
    Vector CoverPoint();
    EHANDLE m_hCommander, m_hContact;
    Vector m_vecContact, m_vecHome, m_vecRequestedGoal, m_vecProgress, m_vecCover;
    Vector m_vecSearchGoal, m_vecPatrolGoal;
    float m_flSearchStamp;
    int m_iSearchStep;
    float m_flContactTime, m_flNextSense, m_flNextCommand, m_flNextMove, m_flNextPath;
    float m_flRecallUntil, m_flNextCover, m_flNextPatrol, m_flProgressTime;
    int m_iOrder, m_iSlot, m_iPatrol, m_iPathRequests;
    bool m_bSeesContact, m_bHasRequestedGoal, m_bCoverActive;
    bool m_bGuard, m_bDefending, m_bLeashReturn, m_bOutOfRange, m_bRoutePending, m_bPatrolTarget, m_bCatchup;
    int m_iFollowers, m_iBehavior, m_iNavFailures;
    float m_flDefendUntil, m_flRouteAttempt;
    Vector m_vecRouteGoal;
    bool m_bBlocked;
    Vector m_vecBlockedGoal;
};

LINK_ENTITY_TO_CLASS( npc_scp_infected, CNPC_SCPInfected );
LINK_ENTITY_TO_CLASS( npc_scp_infected_classd, CNPC_SCPInfected );
LINK_ENTITY_TO_CLASS( npc_scp_infected_classd_masked, CNPC_SCPInfected );
LINK_ENTITY_TO_CLASS( npc_scp_infected_staff, CNPC_SCPInfected );
LINK_ENTITY_TO_CLASS( npc_scp_infected_staff_masked, CNPC_SCPInfected );
LINK_ENTITY_TO_CLASS( npc_scp049, CNPC_SCPInfected );
BEGIN_DATADESC( CNPC_SCPInfected )
    DEFINE_INPUTFUNC( FIELD_VOID, "Recall", InputRecall ),
    DEFINE_INPUTFUNC( FIELD_VOID, "ReportState", InputReport ),
    DEFINE_FIELD( m_bStruck, FIELD_BOOLEAN ),
    DEFINE_FIELD( m_flNextAttack, FIELD_TIME ),
    DEFINE_FIELD( m_flAttackDeadline, FIELD_TIME ),
    DEFINE_FIELD( m_hCommander, FIELD_EHANDLE ),
    DEFINE_FIELD( m_hContact, FIELD_EHANDLE ),
    DEFINE_FIELD( m_vecContact, FIELD_POSITION_VECTOR ),
    DEFINE_FIELD( m_vecHome, FIELD_POSITION_VECTOR ),
    DEFINE_FIELD( m_vecRequestedGoal, FIELD_POSITION_VECTOR ),
    DEFINE_FIELD( m_vecProgress, FIELD_POSITION_VECTOR ),
    DEFINE_FIELD( m_vecCover, FIELD_POSITION_VECTOR ),
    DEFINE_FIELD( m_vecSearchGoal, FIELD_POSITION_VECTOR ),
    DEFINE_FIELD( m_vecPatrolGoal, FIELD_POSITION_VECTOR ),
    DEFINE_FIELD( m_flSearchStamp, FIELD_TIME ),
    DEFINE_FIELD( m_iSearchStep, FIELD_INTEGER ),
    DEFINE_FIELD( m_flContactTime, FIELD_TIME ),
    DEFINE_FIELD( m_flNextSense, FIELD_TIME ),
    DEFINE_FIELD( m_flNextCommand, FIELD_TIME ),
    DEFINE_FIELD( m_flNextMove, FIELD_TIME ),
    DEFINE_FIELD( m_flNextPath, FIELD_TIME ),
    DEFINE_FIELD( m_flRecallUntil, FIELD_TIME ),
    DEFINE_FIELD( m_flNextCover, FIELD_TIME ),
    DEFINE_FIELD( m_flNextPatrol, FIELD_TIME ),
    DEFINE_FIELD( m_flProgressTime, FIELD_TIME ),
    DEFINE_FIELD( m_iOrder, FIELD_INTEGER ),
    DEFINE_FIELD( m_iSlot, FIELD_INTEGER ),
    DEFINE_FIELD( m_iPatrol, FIELD_INTEGER ),
    DEFINE_FIELD( m_iPathRequests, FIELD_INTEGER ),
    DEFINE_FIELD( m_bSeesContact, FIELD_BOOLEAN ),
    DEFINE_FIELD( m_bHasRequestedGoal, FIELD_BOOLEAN ),
    DEFINE_FIELD( m_bCoverActive, FIELD_BOOLEAN ),
    DEFINE_FIELD( m_bGuard, FIELD_BOOLEAN ),
    DEFINE_FIELD( m_bDefending, FIELD_BOOLEAN ),
    DEFINE_FIELD( m_bLeashReturn, FIELD_BOOLEAN ),
    DEFINE_FIELD( m_bOutOfRange, FIELD_BOOLEAN ),
    DEFINE_FIELD( m_bRoutePending, FIELD_BOOLEAN ),
    DEFINE_FIELD( m_bPatrolTarget, FIELD_BOOLEAN ),
    DEFINE_FIELD( m_bCatchup, FIELD_BOOLEAN ),
    DEFINE_FIELD( m_iFollowers, FIELD_INTEGER ),
    DEFINE_FIELD( m_iBehavior, FIELD_INTEGER ),
    DEFINE_FIELD( m_iNavFailures, FIELD_INTEGER ),
    DEFINE_FIELD( m_flDefendUntil, FIELD_TIME ),
    DEFINE_FIELD( m_flRouteAttempt, FIELD_TIME ),
    DEFINE_FIELD( m_vecRouteGoal, FIELD_POSITION_VECTOR ),
    DEFINE_FIELD( m_bBlocked, FIELD_BOOLEAN ),
    DEFINE_FIELD( m_vecBlockedGoal, FIELD_POSITION_VECTOR ),
END_DATADESC()

void CNPC_SCPInfected::Precache()
{
    if ( !GetModelName() || !STRING( GetModelName() )[0] )
        SetModelName( AllocPooledString( "models/scp/infected/class_d_art.mdl" ) );
    PrecacheModel( STRING( GetModelName() ) );
    PrecacheScriptSound( "Zombie.Attack" );
    PrecacheScriptSound( "Zombie.AttackHit" );
    PrecacheScriptSound( "Zombie.AttackMiss" );
    BaseClass::Precache();
}

void CNPC_SCPInfected::Spawn()
{
    if ( IsDoctor() ) SetModelName( AllocPooledString( "models/scp/049/doctor.mdl" ) );
    else if ( !FClassnameIs( this, "npc_scp_infected" ) )
    {
        const bool masked = V_stristr( GetClassname(), "masked" ) != NULL;
        const bool staff = V_stristr( GetClassname(), "staff" ) != NULL;
        const char *faces[] = { "art", "erdim", "eric", "joe", "mike", "sandro", "ted", "vance" };
        const char *employees[] = { "01", "02", "04", "07", "08", "09" };
        char path[128];
        if ( staff ) V_snprintf( path, sizeof( path ), "models/scp/infected/staff_%s%s.mdl", employees[random->RandomInt( 0, 5 )], masked ? "_masked" : "" );
        else V_snprintf( path, sizeof( path ), "models/scp/infected/class_d_%s%s.mdl", faces[random->RandomInt( 0, ARRAYSIZE( faces ) - 1 )], masked ? "_masked" : "" );
        SetModelName( AllocPooledString( path ) );
    }
    Precache();
    SetModel( STRING( GetModelName() ) );
    SetHullType( HULL_HUMAN );
    SetHullSizeNormal();
    SetSolid( SOLID_BBOX );
    AddSolidFlags( FSOLID_NOT_STANDABLE );
    SetMoveType( MOVETYPE_STEP );
    m_bloodColor = BLOOD_COLOR_RED;
    m_iHealth = IsDoctor() ? 600 : 100;
    m_flFieldOfView = 0.0f;
    m_NPCState = NPC_STATE_NONE;
    m_bStruck = false; m_flNextAttack = 0;
    m_flAttackDeadline = 0;
    m_hCommander = m_hContact = NULL;
    m_vecHome = m_vecProgress = GetAbsOrigin();
    m_vecContact = m_vecRequestedGoal = m_vecCover = m_vecSearchGoal = m_vecPatrolGoal = GetAbsOrigin();
    m_flSearchStamp = 0; m_iSearchStep = -1;
    m_flContactTime = gpGlobals->curtime - ContactExpire() - 1;
    m_flNextSense = m_flNextCommand = gpGlobals->curtime + ( entindex() % 7 ) * 0.07f;
    m_flNextMove = m_flNextPath = m_flNextCover = m_flNextPatrol = m_flRecallUntil = 0;
    m_flProgressTime = gpGlobals->curtime;
    m_iOrder = ORDER_FREE; m_iSlot = m_iPatrol = m_iPathRequests = 0;
    m_bSeesContact = m_bHasRequestedGoal = m_bCoverActive = false;
    m_bGuard = m_bDefending = m_bLeashReturn = m_bOutOfRange = m_bRoutePending = m_bPatrolTarget = m_bCatchup = false;
    m_iFollowers = m_iNavFailures = 0; m_iBehavior = BH_IDLE; m_iSlot = -1;
    m_flDefendUntil = m_flRouteAttempt = 0; m_vecRouteGoal = GetAbsOrigin();
    m_bBlocked = false;
    m_vecBlockedGoal = GetAbsOrigin();
    // This group collides with the world/player but not with itself.
    SetCollisionGroup( COLLISION_GROUP_NPC_SCRIPTED );
    CapabilitiesAdd( bits_CAP_MOVE_GROUND | bits_CAP_OPEN_DOORS );
    if ( !IsDoctor() ) CapabilitiesAdd( bits_CAP_INNATE_MELEE_ATTACK1 );
    NPCInit();
    m_flDistTooFar = 2400.0f;
    SetDistLook( scp_ai_vision_range.GetFloat() );
    GetEnemies()->SetFreeKnowledgeDuration( 0 );
    GetEnemies()->SetEnemyDiscardTime( ContactExpire() );
    // Our own retry timer owns this budget; do not retry every AI tick inside Source.
    GetNavigator()->SetMaxRouteRebuildTime( 0 );
}

void CNPC_SCPInfected::OnChangeActivity( Activity activity )
{
    BaseClass::OnChangeActivity( activity );
    const bool moving = activity == ACT_RUN || activity == ACT_WALK;
    SetPoseParameter( "move_x", moving ? 1.0f : 0.0f ); SetPoseParameter( "move_y", 0.0f );
    m_flGroundSpeed = GetSequenceGroundSpeed( GetSequence() );
    // Source calls OnChangeActivity before storing the new activity. Querying
    // GetIdealSpeed here uses the previous gait and makes feet slide after transitions.
    const float speed = IsDoctor() ? ( activity == ACT_RUN ? scp_ai_doctor_run.GetFloat() : scp_ai_doctor_walk.GetFloat() ) :
        ( activity == ACT_RUN ? scp_ai_run_speed.GetFloat() : scp_ai_walk_speed.GetFloat() );
    SetPlaybackRate( moving && m_flGroundSpeed > 1 ? speed / m_flGroundSpeed : 1 );
}

int CNPC_SCPInfected::MeleeAttack1Conditions( float dot, float distance )
{
    if ( !MayFight() ) return COND_NONE;
    if ( distance > 76.0f ) return COND_TOO_FAR_TO_ATTACK;
    if ( dot < 0.65f ) return COND_NOT_FACING_ATTACK;
    return COND_CAN_MELEE_ATTACK1;
}

int CNPC_SCPInfected::SelectSchedule()
{
    if ( CanStrike() ) { SetEnemy( m_hContact, false ); return SCHED_INFECTED_STRIKE; }
    return SCHED_INFECTED_TACTICS;
}

void CNPC_SCPInfected::StartTask( const Task_t *task )
{
    if ( task->iTask == TASK_INFECTED_TACTICS )
    {
        m_flNextMove = 0;
        return;
    }
    if ( task->iTask == TASK_INFECTED_STRIKE )
    {
        ResetRoute();
        m_bStruck = false;
        ResetIdealActivity( ACT_MELEE_ATTACK1 );
        SetActivity( ACT_MELEE_ATTACK1 );
        SetCycle( 0.0f );
        m_flAttackDeadline = gpGlobals->curtime + MAX( 0.6f, SequenceDuration() ) + 0.2f;
        m_flNextAttack = gpGlobals->curtime + SequenceDuration() + scp_ai_attack_pause.GetFloat();
        EmitSound( "Zombie.Attack" );
        return;
    }
    BaseClass::StartTask( task );
}

void CNPC_SCPInfected::RunTask( const Task_t *task )
{
    if ( task->iTask == TASK_INFECTED_TACTICS )
    {
        if ( CanStrike() )
        {
            GetNavigator()->ClearGoal();
            TaskComplete();
            return;
        }
        if ( gpGlobals->curtime >= m_flNextMove )
        {
            m_flNextMove = gpGlobals->curtime + 0.15f;
            ThinkMovement();
        }
        FaceContact();
        return;
    }
    if ( task->iTask == TASK_INFECTED_STRIKE )
    {
        // TASK_FACE_ENEMY aligns before wind-up. Keep that heading for the
        // whole swing: moving around the NPC must not spin its body mid-hit.
        // The copied human attack clips have no damage events. Resolve once
        // during the swing, checking contact again rather than at wind-up.
        if ( !m_bStruck && GetCycle() >= 0.42f )
        {
            m_bStruck = true;
            Strike();
        }
        if ( IsActivityFinished() || gpGlobals->curtime >= m_flAttackDeadline )
        {
            TaskComplete();
            return;
        }
        return;
    }
    BaseClass::RunTask( task );
}

bool CNPC_SCPInfected::CanStrike()
{
    CBaseEntity *target = m_hContact.Get();
    return gpGlobals->curtime >= m_flNextAttack && MayFight() && m_bSeesContact && IsValidEnemy( target ) &&
        fabsf( AngleDiff( UTIL_VecToYaw( target->GetAbsOrigin() - GetAbsOrigin() ), GetAbsAngles().y ) ) < 45 &&
        ( target->GetAbsOrigin() - GetAbsOrigin() ).Length2D() <= 76 &&
        fabsf( target->GetAbsOrigin().z - GetAbsOrigin().z ) < 60 && FVisible( target );
}

void CNPC_SCPInfected::ResetRoute()
{
    GetNavigator()->ClearGoal();
    m_bHasRequestedGoal = m_bRoutePending = false;
    m_iNavFailures = 0; m_flNextPath = gpGlobals->curtime;
    m_vecProgress = GetAbsOrigin(); m_flProgressTime = gpGlobals->curtime;
    m_bBlocked = false;
}

void CNPC_SCPInfected::ChangeOrder( int order )
{
    if ( order == m_iOrder ) return;
    m_iOrder = order; ResetRoute();
    ClearSchedule( "SCP-049 order changed" );
    if ( scp_infected_debug.GetBool() ) DevMsg( "[SCP_ORDER] id=%d order=%d\n", entindex(), order );
}

void CNPC_SCPInfected::SetBehavior( int behavior )
{
    if ( m_iBehavior == behavior ) return;
    m_iBehavior = behavior; ResetRoute();
    if ( behavior == BH_PATROL )
    {
        // Patrol locally after a fight, rather than running back to the spawn.
        m_vecHome = m_vecPatrolGoal = GetAbsOrigin();
        m_bPatrolTarget = false; m_flNextPatrol = gpGlobals->curtime + 3;
    }
    if ( scp_infected_debug.GetBool() ) DevMsg( "[SCP_MODE] id=%d mode=%d\n", entindex(), behavior );
}

void CNPC_SCPInfected::RememberContact( CBaseEntity *target, const Vector &where, float when, bool firsthand )
{
    if ( !IsValidEnemy( target ) || when < m_flContactTime ) return;
    // A subordinate's report must not displace what this observer currently sees.
    if ( !firsthand && m_bSeesContact && gpGlobals->curtime - m_flContactTime < 0.75f ) return;
    // Reports from different observers must not alternate targets every tick.
    if ( target != m_hContact.Get() && m_hContact && m_hContact->IsAlive() &&
        !firsthand && gpGlobals->curtime - m_flContactTime < 2 ) return;
    if ( target != m_hContact.Get() ) m_bSeesContact = false;
    m_hContact = target; m_vecContact = where; m_flContactTime = when;
}

void CNPC_SCPInfected::Observe()
{
    SetDistLook( scp_ai_vision_range.GetFloat() );
    GetEnemies()->SetEnemyDiscardTime( ContactExpire() );
    m_bSeesContact = false;
    if ( m_hCommander && !m_hCommander->IsAlive() )
    {
        m_hCommander = NULL; m_bGuard = m_bDefending = m_bLeashReturn = false;
        ChangeOrder( ORDER_FREE );
    }
    if ( m_hContact && !IsValidEnemy( m_hContact ) )
    {
        GetEnemies()->ClearMemory( m_hContact ); SetEnemy( NULL ); m_hContact = NULL;
        m_flContactTime = gpGlobals->curtime - ContactExpire() - 1;
    }
    CBaseEntity *seenTarget = NULL;
    CBaseEntity *current = m_hContact.Get();
    if ( IsValidEnemy( current ) &&
        ( current->GetAbsOrigin() - GetAbsOrigin() ).LengthSqr() <= Square( scp_ai_vision_range.GetFloat() ) &&
        FInViewCone( current ) && FVisible( current ) ) seenTarget = current;
    if ( !seenTarget )
    {
        // Only the native cache of actually seen players; no whole-world scan.
        AISightIter_t it;
        for ( CBaseEntity *seen = GetSenses()->GetFirstSeenEntity( &it, SEEN_HIGH_PRIORITY );
              seen; seen = GetSenses()->GetNextSeenEntity( &it ) )
        {
            if ( IsValidEnemy( seen ) &&
                ( seen->GetAbsOrigin() - GetAbsOrigin() ).LengthSqr() <= Square( scp_ai_vision_range.GetFloat() ) &&
                FInViewCone( seen ) && FVisible( seen ) ) { seenTarget = seen; break; }
        }
    }
    if ( seenTarget )
    {
        RememberContact( seenTarget, seenTarget->GetAbsOrigin(), gpGlobals->curtime, true );
        m_bSeesContact = true;
        if ( GetEnemy() != seenTarget ) SetEnemy( seenTarget );
        UpdateEnemyMemory( seenTarget, m_vecContact );
        CNPC_SCPInfected *leader = dynamic_cast<CNPC_SCPInfected *>( m_hCommander.Get() );
        if ( leader && leader->IsAlive() ) leader->RememberContact( seenTarget, m_vecContact, m_flContactTime );
    }
    else
    {
        // Consume the native audible cache. A sound supplies its recorded
        // origin; never read the hidden owner's live position.
        CSound *best = NULL; float distance = FLT_MAX; int checked = 0;
        AISoundIter_t it;
        for ( CSound *sound = GetSenses()->GetFirstHeardSound( &it ); sound && checked++ < 16;
              sound = GetSenses()->GetNextHeardSound( &it ) )
        {
            if ( !sound->IsSoundType( SOUND_PLAYER | SOUND_COMBAT ) || sound->Volume() <= 0 || !IsValidEnemy( sound->m_hOwner ) ) continue;
            if ( sound->m_hOwner == m_hContact ) { best = sound; break; }
            const float d = ( sound->GetSoundOrigin() - GetAbsOrigin() ).LengthSqr();
            if ( d < distance ) { best = sound; distance = d; }
        }
        // Audible evidence is less precise than a fresh sighting or command.
        // In particular, footsteps on a neighbouring floor must not bounce
        // the squad between a visual destination and a stale sound origin.
        if ( best && gpGlobals->curtime - m_flContactTime > 0.75f )
        {
            RememberContact( best->m_hOwner, best->GetSoundOrigin(), gpGlobals->curtime );
            CNPC_SCPInfected *leader = dynamic_cast<CNPC_SCPInfected *>( m_hCommander.Get() );
            if ( leader && leader->IsAlive() ) leader->RememberContact( m_hContact, m_vecContact, m_flContactTime );
        }
    }
    if ( gpGlobals->curtime - m_flContactTime >= ContactExpire() )
    {
        if ( m_hContact ) GetEnemies()->ClearMemory( m_hContact );
        SetEnemy( NULL ); m_hContact = NULL;
    }
}

int CNPC_SCPInfected::OnTakeDamage_Alive( const CTakeDamageInfo &info )
{
    const int result = BaseClass::OnTakeDamage_Alive( info );
    CBaseEntity *attacker = info.GetAttacker();
    if ( !IsAlive() || !IsValidEnemy( attacker ) || info.GetDamage() <= 0 ) return result;
    Vector report = GetAbsOrigin();
    if ( FVisible( attacker ) ) report = attacker->GetAbsOrigin();
    else
    {
        // A hit conveys a direction, not the hidden shooter's live position.
        Vector direction = -info.GetDamageForce(); direction.z = 0;
        if ( VectorNormalize( direction ) > 0.01f ) report += direction * 160;
        else return result;
    }
    RememberContact( attacker, report, gpGlobals->curtime, true );
    m_bSeesContact = false;
    CNPC_SCPInfected *leader = dynamic_cast<CNPC_SCPInfected *>( m_hCommander.Get() );
    if ( leader && leader->IsAlive() ) leader->RememberContact( attacker, report, m_flContactTime );
    return result;
}

void CNPC_SCPInfected::PrescheduleThink()
{
    BaseClass::PrescheduleThink();
    if ( gpGlobals->curtime >= m_flNextSense )
    {
        // The blended motor owns playback during acceleration and turns.
        m_flNextSense = gpGlobals->curtime + 0.35f; Observe();
    }
    if ( IsDoctor() && gpGlobals->curtime >= m_flNextCommand )
    {
        m_flNextCommand = gpGlobals->curtime + 1; CommandFollowers();
    }
}

void CNPC_SCPInfected::CommandFollowers()
{
    CNPC_SCPInfected *followers[12]; int count = 0;
    CAI_BaseNPC **ais = g_AI_Manager.AccessAIs();
    for ( int pass = 0; pass < 2 && count < ARRAYSIZE( followers ); ++pass )
    for ( int i = 0; i < g_AI_Manager.NumAIs() && count < ARRAYSIZE( followers ); ++i )
    {
        CNPC_SCPInfected *npc = dynamic_cast<CNPC_SCPInfected *>( ais[i] );
        if ( !npc || npc == this || npc->IsDoctor() || !npc->IsAlive() ) continue;
        if ( npc->m_hCommander && !npc->m_hCommander->IsAlive() ) npc->m_hCommander = NULL;
        if ( pass == 0 && npc->m_hCommander != this ) continue;
        if ( pass == 1 && npc->m_hCommander ) continue;
        if ( !npc->m_hCommander )
        {
            if ( ( npc->GetAbsOrigin() - GetAbsOrigin() ).LengthSqr() > Square( 1500.0f ) ) continue;
            npc->m_bGuard = npc->m_bDefending = false; npc->m_iSlot = -1;
        }
        npc->m_hCommander = this; followers[count++] = npc;
    }
    m_iFollowers = count;
    // Keep existing guards and formation slots; the engine AI list can reorder.
    bool usedSlots[12] = {}; int kept = 0;
    const int guards = count <= 1 ? 0 : ( count >= 5 ? 2 : 1 );
    for ( int i = 0; i < count; ++i )
    {
        CNPC_SCPInfected *npc = followers[i];
        if ( npc->m_iSlot < 0 || npc->m_iSlot >= 12 || usedSlots[npc->m_iSlot] )
            for ( int j = 0; j < 12; ++j ) if ( !usedSlots[j] ) { npc->m_iSlot = j; break; }
        usedSlots[npc->m_iSlot] = true;
        if ( npc->m_bGuard && kept < guards ) ++kept;
        else npc->m_bGuard = false;
    }
    for ( ; kept < guards; ++kept )
    {
        CNPC_SCPInfected *best = NULL; float distance = FLT_MAX;
        for ( int i = 0; i < count; ++i ) if ( !followers[i]->m_bGuard )
        {
            const float d = ( followers[i]->GetAbsOrigin() - GetAbsOrigin() ).LengthSqr();
            if ( d < distance ) { distance = d; best = followers[i]; }
        }
        if ( best ) best->m_bGuard = true;
    }
    const float now = gpGlobals->curtime;
    const bool informed = IsValidEnemy( m_hContact ) && now - m_flContactTime < ContactExpire();
    const float threatDistance = informed ? ( m_vecContact - GetAbsOrigin() ).Length2D() : FLT_MAX;
    if ( !informed ) m_bOutOfRange = false;
    else if ( threatDistance > 2400 ) m_bOutOfRange = true;
    else if ( threatDistance < 1800 ) m_bOutOfRange = false;
    for ( int i = 0; i < count; ++i )
    {
        CNPC_SCPInfected *npc = followers[i];
        if ( informed ) npc->RememberContact( m_hContact, m_vecContact, m_flContactTime );
        const float distance = ( npc->GetAbsOrigin() - GetAbsOrigin() ).Length2D();
        if ( distance > 2400 ) npc->m_bLeashReturn = true;
        else if ( distance < 600 ) npc->m_bLeashReturn = false;
        const bool manualRecall = now < m_flRecallUntil || now < npc->m_flRecallUntil;
        const bool forced = manualRecall || m_bOutOfRange || npc->m_bLeashReturn;
        if ( !informed ) npc->m_bDefending = false;
        else if ( npc->m_bGuard || manualRecall )
        {
            if ( threatDistance < scp_ai_guard_range.GetFloat() ) { npc->m_bDefending = true; npc->m_flDefendUntil = now + 3; }
            else if ( now >= npc->m_flDefendUntil && threatDistance > scp_ai_guard_range.GetFloat() + 240 ) npc->m_bDefending = false;
        }
        else npc->m_bDefending = false;
        int order;
        if ( forced )
        {
            // Regroup first, then protect a threatened doctor. Do not oscillate
            // back to Return as soon as a defender steps away from the formation.
            const bool protect = manualRecall && !m_bOutOfRange && !npc->m_bLeashReturn && informed &&
                threatDistance < scp_ai_guard_range.GetFloat() + 240 && npc->m_bDefending && ( distance < 220 || npc->m_iOrder == ORDER_DEFEND );
            order = protect ? ORDER_DEFEND : ORDER_RETURN;
        }
        else if ( !informed ) order = ORDER_FOLLOW;
        else if ( npc->m_bGuard ) order = npc->m_bDefending ? ORDER_DEFEND : ORDER_GUARD;
        else order = ORDER_ASSAULT;
        npc->ChangeOrder( order );
    }
    // Armed commander holds his position. Retreat belongs only to the solo state.
    if ( count > 0 ) m_bCoverActive = false;
}

bool CNPC_SCPInfected::GroundPoint( const Vector &candidate, Vector &result )
{
    trace_t floor;
    UTIL_TraceLine( candidate + Vector( 0, 0, 48 ), candidate - Vector( 0, 0, 96 ),
        MASK_NPCSOLID_BRUSHONLY, this, COLLISION_GROUP_NPC_SCRIPTED, &floor );
    if ( floor.startsolid || floor.fraction >= 1 || floor.plane.normal.z < 0.65f ) return false;
    result = floor.endpos + Vector( 0, 0, 1 );
    trace_t hull;
    UTIL_TraceHull( result, result, GetHullMins(), GetHullMaxs(), MASK_NPCSOLID,
        this, COLLISION_GROUP_NPC_SCRIPTED, &hull );
    return !hull.startsolid && !hull.allsolid;
}

Vector CNPC_SCPInfected::CoverPoint()
{
    Vector away = GetAbsOrigin() - m_vecContact; away.z = 0;
    if ( VectorNormalize( away ) < 0.01f ) away = Vector( 1, 0, 0 );
    const Vector side( -away.y, away.x, 0 );
    Vector best = GetAbsOrigin(); float bestScore = -FLT_MAX;
    // Fixed candidate budget. No live player position is used through walls.
    const float forward[] = { 320, 224, 224, 64, 64, 0, 0 };
    const float lateral[] = { 0, 256, -256, 320, -320, 256, -256 };
    for ( int i = 0; i < ARRAYSIZE( forward ); ++i )
    {
        Vector point;
        if ( !GroundPoint( GetAbsOrigin() + away * forward[i] + side * lateral[i], point ) ) continue;
        trace_t sight;
        UTIL_TraceLine( m_vecContact + Vector( 0, 0, 60 ), point + Vector( 0, 0, 60 ),
            MASK_BLOCKLOS, this, COLLISION_GROUP_NPC_SCRIPTED, &sight );
        const float score = ( point - m_vecContact ).Length2D() + ( sight.fraction < 0.95f ? 800.0f : 0 );
        if ( score > bestScore ) { bestScore = score; best = point; }
    }
    return best;
}

void CNPC_SCPInfected::FaceContact()
{
    if ( !m_hContact || gpGlobals->curtime - m_flContactTime >= ContactExpire() ||
        GetNavigator()->IsGoalActive() || IsCurSchedule( SCHED_INFECTED_STRIKE ) ) return;
    // A snapshot, never the current hidden entity position. Formation positions
    // do not rotate when the doctor turns to watch the player.
    float yaw = UTIL_VecToYaw( m_vecContact - GetAbsOrigin() );
    const float lost = gpGlobals->curtime - m_flContactTime;
    if ( !m_bSeesContact && lost > 0.45f )
    {
        // Reaching an empty last-known point starts an actual look-around,
        // including behind the NPC, instead of staring at it for four seconds.
        const float width = ( m_vecContact - GetAbsOrigin() ).Length2D() < 192 ? 140 : 75;
        // Hold each look direction long enough for the motor to reach it.
        // A rapidly oscillating desired yaw used to reverse before the head
        // ever reached the back of the search arc.
        const int sweep = int( ( lost - 0.45f ) / 3.0f ) % 3;
        yaw += sweep == 0 ? width : ( sweep == 1 ? -width : 0 );
    }
    GetMotor()->SetIdealYawAndUpdate( yaw );
}

void CNPC_SCPInfected::ThinkMovement()
{
    const float now = gpGlobals->curtime, age = now - m_flContactTime;
    const bool informed = IsValidEnemy( m_hContact ) && age < ContactExpire();
    Vector goal = GetAbsOrigin(); Activity activity = ACT_WALK; float tolerance = 40;
    CNPC_SCPInfected *leader = dynamic_cast<CNPC_SCPInfected *>( m_hCommander.Get() );
    if ( IsDoctor() )
    {
        if ( informed && m_iFollowers > 0 ) SetBehavior( BH_HOLD );
        else if ( informed )
        {
            SetBehavior( BH_RETREAT );
            const bool arrived = !m_bCoverActive || SCPNavReached( GetAbsOrigin(), m_vecCover, 56 );
            if ( ( !m_bCoverActive || ( arrived && ( m_vecContact - GetAbsOrigin() ).Length2D() < 520 ) ) && now >= m_flNextCover )
            {
                m_vecCover = CoverPoint(); m_bCoverActive = true; m_flNextCover = now + 3;
            }
            goal = m_bCoverActive ? m_vecCover : GetAbsOrigin(); activity = ACT_RUN;
        }
        else
        {
            SetBehavior( BH_PATROL ); m_bCoverActive = false;
            if ( m_bPatrolTarget && ( SCPNavReached( GetAbsOrigin(), m_vecPatrolGoal, 48 ) || now >= m_flNextPatrol ) )
            {
                m_bPatrolTarget = false; m_vecPatrolGoal = GetAbsOrigin(); m_flNextPatrol = now + 3;
                ResetRoute();
            }
            if ( !m_bPatrolTarget && now >= m_flNextPatrol )
            {
                m_flNextPatrol = now + 5;
                for ( int i = 0; i < 4; ++i )
                {
                    const float angle = DEG2RAD( ( ++m_iPatrol % 4 ) * 90.0f ); Vector point;
                    if ( !GroundPoint( m_vecHome + Vector( cosf( angle ), sinf( angle ), 0 ) * 128, point ) ||
                        ( point - GetAbsOrigin() ).Length2D() < 64 ) continue;
                    trace_t trace;
                    UTIL_TraceHull( GetAbsOrigin() + Vector( 0, 0, 1 ), point, GetHullMins(), GetHullMaxs(),
                        MASK_NPCSOLID, this, COLLISION_GROUP_NPC_SCRIPTED, &trace );
                    if ( trace.startsolid || trace.fraction < 0.98f ) continue;
                    m_vecPatrolGoal = point; m_bPatrolTarget = true; m_flNextPatrol = now + 8; break;
                }
            }
            goal = m_vecPatrolGoal;
        }
    }
    else if ( leader && leader->IsAlive() && !MayFight() )
    {
        SetBehavior( BH_FOLLOW );
        const float angle = DEG2RAD( ( Max( 0, m_iSlot ) % 6 ) * 60.0f + 90 );
        const float radius = 96.0f + ( Max( 0, m_iSlot ) / 6 ) * 64;
        goal = leader->GetAbsOrigin() + Vector( cosf( angle ), sinf( angle ), 0 ) * radius;
        const float distance = ( goal - GetAbsOrigin() ).Length2D();
        if ( distance > 360 ) m_bCatchup = true; else if ( distance < 200 ) m_bCatchup = false;
        activity = m_bCatchup ? ACT_RUN : ACT_WALK; tolerance = 40;
    }
    else if ( informed )
    {
        SetBehavior( age <= ContactChase() ? BH_PURSUE : BH_SEARCH );
        // A target position plus a stopping radius, not a rotating offset around it.
        // The previous offset caused even a lone infected to orbit a stationary player.
        goal = m_vecContact; activity = ACT_RUN; tolerance = 56;
        if ( age > ContactChase() )
        {
            const int probe = Min( 2, int( ( age - ContactChase() ) / 2 ) );
            if ( probe != m_iSearchStep || m_flSearchStamp != m_flContactTime )
            {
                m_iSearchStep = probe; m_flSearchStamp = m_flContactTime;
                const float angle = DEG2RAD( ( entindex() % 4 ) * 90.0f + probe * 120 ); Vector point;
                m_vecSearchGoal = GroundPoint( m_vecContact + Vector( cosf( angle ), sinf( angle ), 0 ) * 128, point ) ? point : m_vecContact;
            }
            goal = m_vecSearchGoal; activity = ACT_WALK; tolerance = 40;
        }
    }
    else { SetBehavior( BH_HOME ); goal = m_vecHome; }
    Navigate( goal, activity, tolerance );
}

void CNPC_SCPInfected::Navigate( const Vector &goal, Activity activity, float tolerance )
{
    const float now = gpGlobals->curtime;
    CAI_Navigator *nav = GetNavigator();
    CSCPInfectedPathfinder *planner = static_cast<CSCPInfectedPathfinder *>( GetPathfinder() );
    bool active = nav->IsGoalActive();
    if ( m_bRoutePending && now - m_flRouteAttempt >= 0.15f )
    {
        m_bRoutePending = false;
        if ( !active && !SCPNavReached( GetAbsOrigin(), goal, tolerance + 8 ) )
        {
            if ( planner->m_bDeferred ) m_flNextPath = now + 0.2f + ( entindex() % 7 ) * 0.025f;
            else { ++m_iNavFailures; m_bBlocked = true; m_vecBlockedGoal = goal; m_flNextPath = now + scp_ai_retry.GetFloat(); }
        }
        else { m_iNavFailures = 0; m_bBlocked = false; }
    }
    if ( SCPNavReached( GetAbsOrigin(), goal, tolerance ) )
    {
        if ( active ) nav->StopMoving( true );
        if ( !nav->IsGoalActive() ) SetIdealActivity( ACT_IDLE );
        m_bHasRequestedGoal = false; return;
    }
    if ( active ) nav->SetMovementActivity( activity );
    if ( m_bBlocked && ( goal - m_vecBlockedGoal ).Length() > 128 ) { m_bBlocked = false; m_flNextPath = now; }
    if ( m_bRoutePending || now < m_flNextPath ) return;
    const bool changed = !m_bHasRequestedGoal || ( goal - m_vecRequestedGoal ).Length() > 48;
    const bool stuck = active && now - m_flProgressTime >= 1.5f && ( GetAbsOrigin() - m_vecProgress ).Length() < 8;
    if ( now - m_flProgressTime >= 1.5f ) { m_vecProgress = GetAbsOrigin(); m_flProgressTime = now; }
    if ( active && !stuck && ( !changed || ( !nav->CurWaypointIsGoal() && ( goal - m_vecRequestedGoal ).Length() < 384 ) ) ) return;
    if ( !active && m_bBlocked && ( goal - m_vecBlockedGoal ).Length() < 96 && now < m_flNextPath ) return;
    m_flNextPath = now + scp_ai_repath.GetFloat() + ( entindex() % 5 ) * 0.015f;
    m_vecRequestedGoal = m_vecRouteGoal = goal; m_bHasRequestedGoal = true;
    m_flRouteAttempt = now; ++m_iPathRequests;
    if ( active && !stuck )
    {
        // Updating a live location path preserves motor state and animation phase.
        m_bRoutePending = nav->UpdateGoalPos( goal );
    }
    else
    {
        if ( stuck ) nav->ClearGoal();
        m_bRoutePending = nav->SetGoal( AI_NavGoal_t( goal, activity, tolerance, AIN_DEF_FLAGS,
            m_bSeesContact && MayFight() && m_iBehavior == BH_PURSUE ? m_hContact.Get() : NULL ),
            AIN_NO_PATH_TASK_FAIL | AIN_DISCARD_IF_FAIL );
    }
    if ( !m_bRoutePending ) { m_bBlocked = true; m_vecBlockedGoal = goal; m_flNextPath = now + scp_ai_retry.GetFloat(); }
}

void CNPC_SCPInfected::Report()
{
    CSCPInfectedPathfinder *meshPlanner = static_cast<CSCPInfectedPathfinder *>( GetPathfinder() );
    Msg( "[SCP_MESH] id=%d areas=%u routes=%d\n", entindex(), TheNavMesh ? TheNavMesh->GetNavAreaCount() : 0, meshPlanner->m_iMeshRoutes );
    Msg( "[SCP_TASK] id=%d schedule=%s task=%d status=%d dead=%d new=%d cycle=%.2f\n", entindex(),
        GetCurSchedule() ? GetCurSchedule()->GetName() : "none", GetTask() ? GetTask()->iTask : -1,
        TaskIsComplete(), HasCondition( COND_ENEMY_DEAD ), HasCondition( COND_NEW_ENEMY ), GetCycle() );
    CSCPInfectedPathfinder *planner = static_cast<CSCPInfectedPathfinder *>( GetPathfinder() );
    Msg( "[SCP_NAV] id=%d searches=%d expanded=%d lastMS=%.3f maxMS=%.3f deferred=%d speed=%.1f rate=%.2f ground=%.1f\n", entindex(),
        planner->m_iSearches, planner->m_iExpanded, planner->m_flLastMS, planner->m_flMaxMS, planner->m_bDeferred, GetIdealSpeed(), GetPlaybackRate(), m_flGroundSpeed );
    const float faceError = m_hContact ? fabsf( AngleDiff( UTIL_VecToYaw( m_vecContact - GetAbsOrigin() ), GetAbsAngles().y ) ) : 0;
    Msg( "[SCP_STATE] id=%d doctor=%d mode=%d order=%d guard=%d defending=%d followers=%d seen=%d age=%.2f faceError=%.2f avoid=%d failures=%d blocked=%d\n",
        entindex(), IsDoctor(), m_iBehavior, m_iOrder, m_bGuard, m_bDefending, m_iFollowers,
        m_bSeesContact, gpGlobals->curtime - m_flContactTime, faceError, 0, m_iNavFailures, m_bBlocked );
    Msg( "[SCP_AI] id=%d doctor=%d leader=%d order=%d slot=%d age=%.2f seen=%d paths=%d nav=%d pos=(%.0f %.0f %.0f) last=(%.0f %.0f %.0f)\n",
        entindex(), IsDoctor(), m_hCommander ? m_hCommander->entindex() : -1, m_iOrder, m_iSlot,
        gpGlobals->curtime - m_flContactTime, m_bSeesContact, m_iPathRequests,
        GetNavigator()->IsGoalActive(), GetAbsOrigin().x, GetAbsOrigin().y, GetAbsOrigin().z,
        m_vecContact.x, m_vecContact.y, m_vecContact.z );
    if ( CBasePlayer *player = UTIL_GetLocalPlayer() )
        Msg( "[SCP_AI_SENSE] id=%d enemy=%d playerLOS=%d playerFOV=%d flags=%d\n", entindex(),
            GetEnemy() ? GetEnemy()->entindex() : -1, FVisible( player ), FInViewCone( player ), player->GetFlags() );
}

CON_COMMAND_F( scp_infected_report, "Report SCP-049/infected tactical state and path request count.", FCVAR_CHEAT )
{
    CAI_BaseNPC **ais = g_AI_Manager.AccessAIs();
    for ( int i = 0; i < g_AI_Manager.NumAIs(); ++i )
        if ( CNPC_SCPInfected *npc = dynamic_cast<CNPC_SCPInfected *>( ais[i] ) ) npc->Report();
}

CON_COMMAND_F( scp_ai_nav_generate, "Prepare and save a Valve navigation mesh for this map. Run during map preparation, not a live encounter.", FCVAR_CHEAT )
{
    if ( !UTIL_IsCommandIssuedByServerAdmin() || !TheNavMesh || TheNavMesh->IsGenerating() ) return;
    const char *spawns[] = { "info_player_start", "info_player_deathmatch", "info_player_teamspawn" };
    int seeds = 0;
    for ( int i = 0; i < ARRAYSIZE( spawns ); ++i )
    {
        CBaseEntity *spawn = NULL;
        while ( ( spawn = gEntList.FindEntityByClassname( spawn, spawns[i] ) ) != NULL )
        {
            trace_t ground;
            UTIL_TraceLine( spawn->GetAbsOrigin() + Vector( 0, 0, 32 ), spawn->GetAbsOrigin() - Vector( 0, 0, 256 ),
                MASK_NPCSOLID_BRUSHONLY, spawn, COLLISION_GROUP_NONE, &ground );
            if ( !ground.startsolid && ground.fraction < 1 && ground.plane.normal.z > 0.65f )
            { TheNavMesh->AddWalkableSeed( ground.endpos, ground.plane.normal ); ++seeds; }
        }
    }
    if ( CBasePlayer *player = UTIL_GetLocalPlayer() )
    {
        trace_t ground;
        UTIL_TraceLine( player->GetAbsOrigin() + Vector( 0, 0, 16 ), player->GetAbsOrigin() - Vector( 0, 0, 128 ),
            MASK_NPCSOLID_BRUSHONLY, player, COLLISION_GROUP_NONE, &ground );
        if ( !ground.startsolid && ground.fraction < 1 && ground.plane.normal.z > 0.65f )
        { TheNavMesh->AddWalkableSeed( ground.endpos, ground.plane.normal ); ++seeds; }
    }
    Msg( "[SCP_MESH] Preparing map navigation from %d floor seeds. This is a one-time generation.\n", seeds );
    g_bSCPNavBakePending = true;
    TheNavMesh->BeginGeneration();
}

static void SCPValidatePreparedMap()
{
    if ( !TheNavMesh || !TheNavMesh->GetNavAreaCount() || TheNavMesh->IsGenerating() ) return;
    CNPC_SCPInfected *probe = dynamic_cast<CNPC_SCPInfected *>( CreateEntityByName( "npc_scp_infected" ) );
    if ( !probe ) return;
    if ( CBasePlayer *player = UTIL_GetLocalPlayer() ) probe->SetAbsOrigin( player->GetAbsOrigin() + Vector( 0, 0, 4 ) );
    DispatchSpawn( probe ); probe->AddEffects( EF_NODRAW ); probe->SetNextThink( TICK_NEVER_THINK );
    const int stitched = SCPValidateMeshSteps( probe );
    UTIL_Remove( probe );
    if ( stitched ) TheNavMesh->Save();
}

class CSCPNavBakeCompletion : public CAutoGameSystemPerFrame
{
public:
    CSCPNavBakeCompletion() : CAutoGameSystemPerFrame( "SCP prepared navigation validation" ) {}
    void FrameUpdatePostEntityThink() override
    {
        if ( g_bSCPNavBakePending && TheNavMesh && !TheNavMesh->IsGenerating() )
        { g_bSCPNavBakePending = false; SCPValidatePreparedMap(); }
    }
};
static CSCPNavBakeCompletion g_SCPNavBakeCompletion;

CON_COMMAND_F( scp_ai_nav_validate, "Validate and save nearby walkable staircase/landing joins in a prepared navmesh. Preparation only.", FCVAR_CHEAT )
{
    if ( UTIL_IsCommandIssuedByServerAdmin() ) SCPValidatePreparedMap();
}

class CInfectedMeleeFilter : public CTraceFilterSimple
{
public:
    CInfectedMeleeFilter( CBaseEntity *self ) : CTraceFilterSimple( self, COLLISION_GROUP_NONE ) {}
    bool ShouldHitEntity( IHandleEntity *handle, int mask ) override
    {
        CBaseEntity *entity = EntityFromEntityHandle( handle );
        if ( entity && dynamic_cast<CNPC_SCPInfected *>( entity ) ) return false;
        return CTraceFilterSimple::ShouldHitEntity( handle, mask );
    }
};

void CNPC_SCPInfected::Strike()
{
    CBaseEntity *enemy = m_hContact.Get();
    if ( !MayFight() || !IsValidEnemy( enemy ) || !m_bSeesContact || !FVisible( enemy ) ) return;
    Vector delta = enemy->WorldSpaceCenter() - WorldSpaceCenter();
    if ( delta.Length() > 80.0f ) { EmitSound( "Zombie.AttackMiss" ); return; }
    Vector direction = delta;
    VectorNormalize( direction );
    Vector forward;
    AngleVectors( GetAbsAngles(), &forward );
    if ( DotProduct( direction, forward ) < 0.5f ) { EmitSound( "Zombie.AttackMiss" ); return; }
    trace_t hit;
    CInfectedMeleeFilter filter( this );
    UTIL_TraceHull( WorldSpaceCenter(), WorldSpaceCenter() + direction * 80.0f,
        Vector( -8, -8, -8 ), Vector( 8, 8, 8 ), MASK_SHOT_HULL, &filter, &hit );
    if ( hit.startsolid || hit.allsolid || hit.m_pEnt != enemy ) { EmitSound( "Zombie.AttackMiss" ); return; }
    CTakeDamageInfo damage( this, this, scp_ai_damage.GetFloat(), DMG_SLASH );
    CalculateMeleeDamageForce( &damage, direction, hit.endpos );
    enemy->TakeDamage( damage );
    EmitSound( "Zombie.AttackHit" );
    if ( enemy->IsPlayer() ) ToBasePlayer( enemy )->ViewPunch( QAngle( -3, 0, 0 ) );
}

AI_BEGIN_CUSTOM_NPC( npc_scp_infected, CNPC_SCPInfected )
    DECLARE_TASK( TASK_INFECTED_STRIKE )
    DECLARE_TASK( TASK_INFECTED_TACTICS )
    DEFINE_SCHEDULE
    (
        SCHED_INFECTED_TACTICS,
        " Tasks"
        "   TASK_INFECTED_TACTICS 0"
        " Interrupts"
        "   COND_NEW_ENEMY"
        "   COND_ENEMY_DEAD"
    )
    DEFINE_SCHEDULE
    (
        SCHED_INFECTED_STRIKE,
        " Tasks"
        "   TASK_STOP_MOVING 0"
        "   TASK_FACE_ENEMY 0"
        "   TASK_INFECTED_STRIKE 0"
        "   TASK_SET_ACTIVITY ACTIVITY:ACT_IDLE"
        "   TASK_WAIT 0.05"
        " Interrupts"
        "   COND_NEW_ENEMY"
        "   COND_ENEMY_DEAD"
        "   COND_HEAVY_DAMAGE"
    )
AI_END_CUSTOM_NPC()


