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
// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
#include "source_npcs.h"
#include "mathlib/lvector.h"
// ---> Chest-Software
#include "tier0/memdbgon.h"

enum { TASK_INFECTED_STRIKE = LAST_SHARED_TASK, TASK_INFECTED_TACTICS };
enum { SCHED_INFECTED_STRIKE = LAST_SHARED_SCHEDULE, SCHED_INFECTED_TACTICS };
// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
// Allow conventional Lua booleans as well as existing numeric decisions.
namespace {
struct SCPCondition : SourceNPC::Call {
    using SourceNPC::Call::Call;
    bool Evaluate(bool fallback=false) {
        if(!Run()) return fallback;
        if(lua_isboolean(L,-1)) return lua_toboolean(L,-1)!=0;
        return lua_isnumber(L,-1) ? lua_tonumber(L,-1)!=0 : fallback;
    }
};
}
// ---> Chest-Software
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
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    float GaitSpeed(Activity activity) {
        if(activity==ACT_RUN)
            return m_flRunOverride>0 ? m_flRunOverride : (IsDoctor()?scp_ai_doctor_run.GetFloat():scp_ai_run_speed.GetFloat());
        return m_flWalkOverride>0 ? m_flWalkOverride : (IsDoctor()?scp_ai_doctor_walk.GetFloat():scp_ai_walk_speed.GetFloat());
    }
    float GetIdealSpeed() const override {
        auto self=const_cast<CNPC_SCPInfected*>(this);
        Activity gait=self->GetActivity();
        return (gait==ACT_RUN || gait==ACT_WALK) ? self->GaitSpeed(gait) : BaseClass::GetIdealSpeed();
    // ---> Chest-Software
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
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    bool IsDoctor() { return m_bCommanderRole; }
    bool m_bCommanderRole = false;
    // ---> Chest-Software
    bool MayFight()
    {
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        const bool assigned=m_hCommander && m_hCommander->IsAlive();
        SCPCondition decision(this,"MayFight");
        decision.Flag(assigned).Arg(m_iOrder);
        return decision.Evaluate();
        // ---> Chest-Software
    }
    void Report();
    void InputReport( inputdata_t& ) { Report(); }
    void InputRecall( inputdata_t& )
    {
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        if ( IsDoctor() ) { m_flRecallUntil = gpGlobals->curtime + clamp(SourceNPC::Call(this,"RecallTime").Number(8),0.f,120.f); CommandFollowers(); }
        // ---> Chest-Software
    }
    DEFINE_CUSTOM_AI;
private:
    void Strike();
    bool m_bStruck;
    float m_flNextAttack;
    float m_flAttackDeadline;
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    float m_flWalkOverride=0, m_flRunOverride=0;
    float m_flReach=76;
    float m_flHitCycle = 0.42f;
    // ---> Chest-Software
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
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    static int Probe(lua_State *vm);
    // ---> Chest-Software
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
BEGIN_DATADESC( CNPC_SCPInfected )
    DEFINE_INPUTFUNC( FIELD_VOID, "Recall", InputRecall ),
    DEFINE_INPUTFUNC( FIELD_VOID, "ReportState", InputReport ),
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    DEFINE_FIELD( m_bCommanderRole, FIELD_BOOLEAN ),
    // ---> Chest-Software
    DEFINE_FIELD( m_bStruck, FIELD_BOOLEAN ),
    DEFINE_FIELD( m_flNextAttack, FIELD_TIME ),
    DEFINE_FIELD( m_flAttackDeadline, FIELD_TIME ),
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    DEFINE_FIELD( m_flHitCycle, FIELD_FLOAT ),
    DEFINE_FIELD( m_flWalkOverride, FIELD_FLOAT ),
    DEFINE_FIELD( m_flRunOverride, FIELD_FLOAT ),
    DEFINE_FIELD( m_flReach, FIELD_FLOAT ),
    // ---> Chest-Software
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
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    m_iHealth=100;
    {
        SourceNPC::Call definition(this,"Setup");
        if(definition.Run(6)) {
            auto setting=[](int index,float def,float low,float high) {
                if(!lua_isnumber(L,index)) return def;
                float n=(float)lua_tonumber(L,index);
                return IsFinite(n) ? clamp(n,low,high) : def;
            };
            m_flWalkOverride=setting(-3,0,20,240);
            m_flRunOverride=setting(-2,0,40,480);
            m_flReach=setting(-1,76,24,180);
            lua_pop(L,3);
            const char *model=lua_tostring(L,-3);
            if(model && V_stristr(model,"models/")==model && V_striEndsWith(model,".mdl") && !V_strstr(model,".."))
                SetModelName(AllocPooledString(model));
            m_bCommanderRole=lua_toboolean(L,-2)!=0;
            if(lua_isnumber(L,-1)) m_iHealth=clamp((int)lua_tointeger(L,-1),1,1000000);
        }
    // ---> Chest-Software
    }
    Precache();
    SetModel( STRING( GetModelName() ) );
    SetHullType( HULL_HUMAN );
    SetHullSizeNormal();
    SetSolid( SOLID_BBOX );
    AddSolidFlags( FSOLID_NOT_STANDABLE );
    SetMoveType( MOVETYPE_STEP );
    m_bloodColor = BLOOD_COLOR_RED;
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    SetMaxHealth(m_iHealth);
    // ---> Chest-Software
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
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    if ( SCPCondition(this,"HasMelee").Evaluate(!IsDoctor()) ) CapabilitiesAdd( bits_CAP_INNATE_MELEE_ATTACK1 );
    // ---> Chest-Software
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
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    const float speed = GaitSpeed(activity);
    // ---> Chest-Software
    SetPlaybackRate( moving && m_flGroundSpeed > 1 ? speed / m_flGroundSpeed : 1 );
}

int CNPC_SCPInfected::MeleeAttack1Conditions( float dot, float distance )
{
    if ( !MayFight() ) return COND_NONE;
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    if ( distance > m_flReach ) return COND_TOO_FAR_TO_ATTACK;
    // ---> Chest-Software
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
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        m_flHitCycle=clamp(SourceNPC::Call(this,"HitCycle").Number(0.42f),0.f,0.98f);
        // ---> Chest-Software
        m_flAttackDeadline = gpGlobals->curtime + MAX( 0.6f, SequenceDuration() ) + 0.2f;
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        m_flNextAttack = gpGlobals->curtime + SequenceDuration() + clamp(SourceNPC::Call(this,"AttackPause").Arg(scp_ai_attack_pause.GetFloat()).Number(scp_ai_attack_pause.GetFloat()),0.f,60.f);
        // ---> Chest-Software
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
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        if ( !m_bStruck && GetCycle() >= m_flHitCycle )
        // ---> Chest-Software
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
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        ( target->GetAbsOrigin() - GetAbsOrigin() ).Length2D() <= m_flReach &&
        // ---> Chest-Software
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
    if ( scp_infected_debug.GetBool() ) DevMsg( "[SCP_MODE] id=%d mode=%d\n", entindex(), behavior );
}

void CNPC_SCPInfected::RememberContact( CBaseEntity *target, const Vector &where, float when, bool firsthand )
{
    if ( !IsValidEnemy( target ) || when < m_flContactTime ) return;
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    if(!firsthand) {
        SCPCondition accept(this,"AcceptReport");
        accept.Flag(m_bSeesContact).Flag(target!=m_hContact.Get() && m_hContact && m_hContact->IsAlive())
            .Arg(gpGlobals->curtime-m_flContactTime);
        if(!accept.Evaluate(true)) return;
    }
    // ---> Chest-Software
    if ( target != m_hContact.Get() ) m_bSeesContact = false;
    m_hContact = target; m_vecContact = where; m_flContactTime = when;
}

void CNPC_SCPInfected::Observe()
{
    SetDistLook( scp_ai_vision_range.GetFloat() );
    GetEnemies()->SetEnemyDiscardTime( ContactExpire() );
    m_bSeesContact = false;
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    if ( (m_hCommander && !m_hCommander->IsAlive()) || (!m_hCommander && m_iOrder!=ORDER_FREE) )
    // ---> Chest-Software
    {
        m_hCommander = NULL; m_bGuard = m_bDefending = m_bLeashReturn = false;
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        m_iSlot=-1; m_flDefendUntil=0; m_bCatchup=false;
        // ---> Chest-Software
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
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        if ( best )
        // ---> Chest-Software
        {
            // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
            SCPCondition accept(this,"AcceptSound");
            accept.Arg(gpGlobals->curtime-m_flContactTime);
            if(accept.Evaluate(true)) {
            // ---> Chest-Software
                RememberContact(best->m_hOwner,best->GetSoundOrigin(),gpGlobals->curtime);
                // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
                auto leader=dynamic_cast<CNPC_SCPInfected*>(m_hCommander.Get());
                // ---> Chest-Software
                if(leader && leader->IsAlive()) leader->RememberContact(m_hContact,m_vecContact,m_flContactTime);
            }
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

// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
namespace {
// All reads are raw and type checked. A script returning malformed data cannot
// raise an unprotected Lua error during the native portion of a think tick.
struct SCPDecision : SourceNPC::Call {
    SCPDecision(CBaseEntity *owner,const char *event):Call(owner,event) {
        if(active) lua_createtable(L,0,24);
    }
    void Put(const char *k,float n) { lua_pushnumber(L,n); lua_setfield(L,-2,k); }
    void FlagField(const char *k,bool b) { lua_pushboolean(L,b); lua_setfield(L,-2,k); }
    void Point(const char *k,Vector v) { lua_pushvector(L,v); lua_setfield(L,-2,k); }
    bool Result() { return Run() && lua_istable(L,-1); }
    void Field(const char *k) { lua_pushstring(L,k); lua_rawget(L,-2); }
    float Num(const char *k,float def,float lo,float hi) {
        Field(k);
        float v=lua_type(L,-1)==LUA_TNUMBER ? (float)lua_tonumber(L,-1) : def;
        lua_pop(L,1); return IsFinite(v) ? clamp(v,lo,hi) : def;
    }
    bool Bool(const char *k,bool def=false) {
        Field(k);
        bool value=lua_isboolean(L,-1) ? lua_toboolean(L,-1)!=0 : def;
        lua_pop(L,1); return value;
    }
    Vector Pos(const char *k,Vector def) {
        Field(k);
        if(lua_type(L,-1)==LUA_TUSERDATA && lua_objlen(L,-1)==sizeof(Vector) && lua_getmetatable(L,-1)) {
            luaL_getmetatable(L,"Vector");
            if(lua_rawequal(L,-1,-2)) {
                Vector v=*static_cast<Vector*>(lua_touserdata(L,-3));
                if(v.IsValid() && v.LengthSqr() < 1.0e10f) def=v;
            }
            lua_pop(L,2);
        }
        lua_pop(L,1); return def;
    }
};
}
// ---> Chest-Software

void CNPC_SCPInfected::CommandFollowers()
{
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    const float radius=clamp(SourceNPC::Call(this,"RecruitRadius").Number(1500),0.f,8192.f);
    // ---> Chest-Software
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
            // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
            if ( ( npc->GetAbsOrigin() - GetAbsOrigin() ).LengthSqr() > Square( radius ) ) continue;
            npc->m_bGuard=npc->m_bDefending=npc->m_bLeashReturn=npc->m_bCatchup=false;
            npc->m_flDefendUntil=0; npc->m_iSlot=-1;
            // ---> Chest-Software
        }
        npc->m_hCommander = this; followers[count++] = npc;
    }
    m_iFollowers = count;
    const float now=gpGlobals->curtime;
    const bool informed=IsValidEnemy(m_hContact) && now-m_flContactTime<ContactExpire();
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    SCPDecision d(this,"PlanSquad");
    if(!d.active) return;
    d.FlagField("known",informed);
    d.FlagField("outOfRange",m_bOutOfRange);
    d.Put("threat",informed ? (m_vecContact-GetAbsOrigin()).Length2D() : FLT_MAX);
    d.Put("range",scp_ai_guard_range.GetFloat());
    for(int i=0;i<count;i++) {
        auto npc=followers[i];
        lua_createtable(L,0,10);
        d.Put("slot",npc->m_iSlot); d.Put("order",npc->m_iOrder);
        d.Put("distance",(npc->GetAbsOrigin()-GetAbsOrigin()).Length2D());
        d.Put("distance3D",(npc->GetAbsOrigin()-GetAbsOrigin()).Length());
        d.FlagField("guard",npc->m_bGuard); d.FlagField("defending",npc->m_bDefending);
        d.FlagField("returning",npc->m_bLeashReturn);
        d.Put("remaining",Max(0.f,npc->m_flDefendUntil-now));
        d.FlagField("recall",now<m_flRecallUntil || now<npc->m_flRecallUntil);
        lua_rawseti(L,-2,i+1);
    }
    if(!d.Result()) return;
    m_bOutOfRange=d.Bool("outOfRange",m_bOutOfRange);
    for(int i=0;i<count;i++) {
        auto npc=followers[i];
        lua_rawgeti(L,-1,i+1);
        if(lua_istable(L,-1)) {
    // ---> Chest-Software
            if(informed) npc->RememberContact(m_hContact,m_vecContact,m_flContactTime);
            // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
            npc->m_iSlot=(int)d.Num("slot",i,0,11);
            npc->m_bGuard=d.Bool("guard");
            npc->m_bDefending=d.Bool("defending");
            npc->m_bLeashReturn=d.Bool("returning");
            npc->m_flDefendUntil=now+d.Num("remaining",0,0,60);
            npc->ChangeOrder((int)d.Num("order",ORDER_FOLLOW,ORDER_FREE,ORDER_DEFEND));
            // ---> Chest-Software
        }
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        lua_pop(L,1);
        // ---> Chest-Software
    }
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    if(count) m_bCoverActive=false;
    // ---> Chest-Software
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

// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
// Lua supplies the candidate, Source tests hull clearance and physical sight lines.
// No pointers are captured: even a retained function revalidates its entity.
int CNPC_SCPInfected::Probe(lua_State *vm)
// ---> Chest-Software
{
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    auto npc=dynamic_cast<CNPC_SCPInfected*>(luaL_checkentity(vm,1));
    if(!npc || !npc->IsAlive()) return 0;
    const Vector v=luaL_checkvector(vm,2);
    int mode=luaL_optint(vm,3,0);
    // ---> Chest-Software
    Vector point;
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    if(!v.IsValid() || v.LengthSqr()>=1.0e10f || !npc->GroundPoint(v,point)) return 0;
    trace_t tr;
    if(mode==1) {
        UTIL_TraceHull(npc->GetAbsOrigin()+Vector(0,0,1),point,npc->GetHullMins(),npc->GetHullMaxs(),
            MASK_NPCSOLID,npc,COLLISION_GROUP_NPC_SCRIPTED,&tr);
        if(tr.startsolid || tr.fraction<0.98f) return 0;
    }
    lua_pushvector(vm,point);
    if(mode!=2) return 1;
    UTIL_TraceLine(npc->m_vecContact+Vector(0,0,60),point+Vector(0,0,60),
        MASK_BLOCKLOS,npc,COLLISION_GROUP_NPC_SCRIPTED,&tr);
    lua_pushboolean(vm,tr.fraction<0.95f);
    return 2;
    // ---> Chest-Software
}

void CNPC_SCPInfected::FaceContact()
{
    if ( !m_hContact || gpGlobals->curtime - m_flContactTime >= ContactExpire() ||
        GetNavigator()->IsGoalActive() || IsCurSchedule( SCHED_INFECTED_STRIKE ) ) return;
    // A snapshot, never the current hidden entity position. Formation positions
    // do not rotate when the doctor turns to watch the player.
    float yaw = UTIL_VecToYaw( m_vecContact - GetAbsOrigin() );
    const float lost = gpGlobals->curtime - m_flContactTime;
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    if(!m_bSeesContact)
        yaw+=clamp(SourceNPC::Call(this,"LookAround").Arg(lost)
            .Arg((m_vecContact-GetAbsOrigin()).Length2D()).Number(0),-180.f,180.f);
    // ---> Chest-Software
    GetMotor()->SetIdealYawAndUpdate( yaw );
}

void CNPC_SCPInfected::ThinkMovement()
{
    const float now = gpGlobals->curtime, age = now - m_flContactTime;
    const bool informed = IsValidEnemy( m_hContact ) && age < ContactExpire();
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    auto leader=dynamic_cast<CNPC_SCPInfected*>(m_hCommander.Get());
    const bool following=leader && leader->IsAlive() && !MayFight();
    SCPDecision d(this,"PlanMovement");
    if(!d.active) return;
    d.FlagField("known",informed); d.Put("age",age); d.Put("chase",ContactChase());
    d.FlagField("following",following); d.Put("followers",m_iFollowers);
    d.Put("slot",Max(0,m_iSlot)); d.Put("previous",m_iBehavior); d.Put("index",entindex());
    d.Point("origin",GetAbsOrigin()); d.Point("home",m_vecHome);
    if(informed) d.Point("contact",m_vecContact);
    if(following) d.Point("leader",leader->GetAbsOrigin());
    d.FlagField("catchup",m_bCatchup);
    if(m_bCoverActive) d.Point("cover",m_vecCover);
    d.Put("coverDelay",Max(0.f,m_flNextCover-now));
    d.Put("patrolIndex",m_iPatrol);
    if(m_bPatrolTarget) d.Point("patrol",m_vecPatrolGoal);
    d.Put("patrolDelay",Max(0.f,m_flNextPatrol-now));
    if(m_flSearchStamp==m_flContactTime && m_iSearchStep>=0) {
        d.Put("searchStep",m_iSearchStep); d.Point("search",m_vecSearchGoal);
    }
    lua_pushcfunction(L,Probe); lua_setfield(L,-2,"probe");
    if(!d.Result()) { ResetRoute(); return; }
    const int plan=(int)d.Num("plan",BH_HOME,BH_IDLE,BH_HOME);
    if(d.Bool("reset") && plan==m_iBehavior) ResetRoute();
    SetBehavior(plan);
    m_vecHome=d.Pos("home",m_vecHome);
    m_bCatchup=d.Bool("catchup");
    m_flNextCover=now+d.Num("coverDelay",0,0,120);
    m_flNextPatrol=now+d.Num("patrolDelay",0,0,120);
    m_iPatrol=(int)d.Num("patrolIndex",0,0,1000000);
    m_vecPatrolGoal=d.Pos("patrol",vec3_origin);
    m_bPatrolTarget=d.Bool("hasPatrol");
    m_vecCover=d.Pos("cover",vec3_origin);
    m_bCoverActive=d.Bool("hasCover");
    m_iSearchStep=(int)d.Num("searchStep",-1,-1,100);
    m_flSearchStamp=m_flContactTime;
    m_vecSearchGoal=d.Pos("search",m_vecContact);
    Navigate(d.Pos("goal",GetAbsOrigin()),d.Bool("run") ? ACT_RUN : ACT_WALK,d.Num("tolerance",40,1,512));
    // ---> Chest-Software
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
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    if ( delta.Length() > m_flReach+4.f ) { EmitSound( "Zombie.AttackMiss" ); return; }
    // ---> Chest-Software
    Vector direction = delta;
    VectorNormalize( direction );
    Vector forward;
    AngleVectors( GetAbsAngles(), &forward );
    if ( DotProduct( direction, forward ) < 0.5f ) { EmitSound( "Zombie.AttackMiss" ); return; }
    trace_t hit;
    CInfectedMeleeFilter filter( this );
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    UTIL_TraceHull( WorldSpaceCenter(), WorldSpaceCenter() + direction * (m_flReach+4.f),
    // ---> Chest-Software
        Vector( -8, -8, -8 ), Vector( 8, 8, 8 ), MASK_SHOT_HULL, &filter, &hit );
    if ( hit.startsolid || hit.allsolid || hit.m_pEnt != enemy ) { EmitSound( "Zombie.AttackMiss" ); return; }
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    const float amount=SourceNPC::Call(this,"MeleeDamage").Arg(scp_ai_damage.GetFloat()).Number(scp_ai_damage.GetFloat());
    if(amount<=0) return;
    CTakeDamageInfo damage( this, this, amount, DMG_SLASH );
    // ---> Chest-Software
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


