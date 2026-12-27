//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose: Dynamic light.
//
// $NoKeywords: $
//=============================================================================//

#include "cbase.h"
#include "dlight.h"
// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
#include "igamesystem.h"
// ---> Chest-Software

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"


#define NUM_DL_EXPONENT_BITS	8
#define MIN_DL_EXPONENT_VALUE	-((1 << (NUM_DL_EXPONENT_BITS-1)) - 1)
#define MAX_DL_EXPONENT_VALUE	((1 << (NUM_DL_EXPONENT_BITS-1)) - 1)


class CDynamicLight : public CBaseEntity
{
public:
	DECLARE_CLASS( CDynamicLight, CBaseEntity );

	void Spawn( void );
	void DynamicLightThink( void );
	bool KeyValue( const char *szKeyName, const char *szValue );

	DECLARE_SERVERCLASS();
	DECLARE_DATADESC();

	// Turn on and off the light
	void InputTurnOn( inputdata_t &inputdata );
	void InputTurnOff( inputdata_t &inputdata );
	void InputToggle( inputdata_t &inputdata );

public:
	unsigned char m_ActualFlags;
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    string_t m_Circuit;
    bool m_Backup,m_GridActive,m_SavedOn;
    int m_Phase,m_GridMode;
    void SetCircuit(int mode);
    void GridThink();
    void Drive(bool on){m_On=on;m_Flags=on?m_ActualFlags:3;}
    // ---> Chest-Software
	CNetworkVar( unsigned char, m_Flags );
	CNetworkVar( unsigned char, m_LightStyle );
	bool	m_On;
	CNetworkVar( float, m_Radius );
	CNetworkVar( int, m_Exponent );
	CNetworkVar( float, m_InnerAngle );
	CNetworkVar( float, m_OuterAngle );
	CNetworkVar( float, m_SpotRadius );
};

LINK_ENTITY_TO_CLASS(light_dynamic, CDynamicLight);

BEGIN_DATADESC( CDynamicLight )

	// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
	DEFINE_KEYFIELD(m_Circuit,FIELD_STRING,"powergroup"),
    DEFINE_KEYFIELD(m_Backup,FIELD_BOOLEAN,"powerbackup"),
    DEFINE_FIELD(m_GridActive,FIELD_BOOLEAN),
    DEFINE_FIELD(m_SavedOn,FIELD_BOOLEAN),
    DEFINE_FIELD(m_Phase,FIELD_INTEGER),
    DEFINE_FIELD(m_GridMode,FIELD_INTEGER),
    DEFINE_THINKFUNC(GridThink),
	// ---> Chest-Software
    DEFINE_FIELD( m_ActualFlags, FIELD_CHARACTER ),
	DEFINE_FIELD( m_Flags, FIELD_CHARACTER ),
	DEFINE_FIELD( m_On, FIELD_BOOLEAN ),

	DEFINE_THINKFUNC( DynamicLightThink ),

	// Inputs
	DEFINE_INPUT( m_Radius,		FIELD_FLOAT,	"distance" ),
	DEFINE_INPUT( m_Exponent,	FIELD_INTEGER,	"brightness" ),
	DEFINE_INPUT( m_InnerAngle,	FIELD_FLOAT,	"_inner_cone" ),
	DEFINE_INPUT( m_OuterAngle,	FIELD_FLOAT,	"_cone" ),
	DEFINE_INPUT( m_SpotRadius,	FIELD_FLOAT,	"spotlight_radius" ),
	DEFINE_INPUT( m_LightStyle,	FIELD_CHARACTER,"style" ),
	
	// Input functions
	DEFINE_INPUTFUNC( FIELD_VOID, "TurnOn", InputTurnOn ),
	DEFINE_INPUTFUNC( FIELD_VOID, "TurnOff", InputTurnOff ),
	DEFINE_INPUTFUNC( FIELD_VOID, "Toggle", InputToggle ),

END_DATADESC()


IMPLEMENT_SERVERCLASS_ST(CDynamicLight, DT_DynamicLight)
	SendPropInt( SENDINFO(m_Flags), 4, SPROP_UNSIGNED ),
	SendPropInt( SENDINFO(m_LightStyle), 4, SPROP_UNSIGNED ),
	SendPropFloat( SENDINFO(m_Radius), 0, SPROP_NOSCALE),
	SendPropInt( SENDINFO(m_Exponent), NUM_DL_EXPONENT_BITS),
	SendPropFloat( SENDINFO(m_InnerAngle), 8, 0, 0.0, 360.0f ),
	SendPropFloat( SENDINFO(m_OuterAngle), 8, 0, 0.0, 360.0f ),
	SendPropFloat( SENDINFO(m_SpotRadius), 0, SPROP_NOSCALE),
END_SEND_TABLE()

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
bool CDynamicLight::KeyValue( const char *szKeyName, const char *szValue )
{
	if ( FStrEq( szKeyName, "_light" ) )
	{
		color32 tmp;
		UTIL_StringToColor32( &tmp, szValue );
		SetRenderColor( tmp.r, tmp.g, tmp.b );
	}
	else if ( FStrEq( szKeyName, "pitch" ) )
	{
		float angle = atof(szValue);
		if ( angle )
		{
			QAngle angles = GetAbsAngles();
			angles[PITCH] = -angle;
			SetAbsAngles( angles );
		}
	}
	else if ( FStrEq( szKeyName, "spawnflags" ) )
	{
		m_ActualFlags = m_Flags = atoi(szValue);
	}
	else
	{
		return BaseClass::KeyValue( szKeyName, szValue );
	}

	return true;
}

//------------------------------------------------------------------------------
// Turn on and off the light
//------------------------------------------------------------------------------
void CDynamicLight::InputTurnOn( inputdata_t &inputdata )
{
	// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
	if(m_GridActive){m_SavedOn=true;return;}
    Drive(true);
	// ---> Chest-Software
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : &inputdata - 
//-----------------------------------------------------------------------------
void CDynamicLight::InputTurnOff( inputdata_t &inputdata )
{
	// This basically shuts it off
	// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
	if(m_GridActive){m_SavedOn=false;return;}
    Drive(false);
	// ---> Chest-Software
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : &inputdata - 
//-----------------------------------------------------------------------------
void CDynamicLight::InputToggle( inputdata_t &inputdata )
{
	// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
	if (m_GridActive ? m_SavedOn : m_On)
	// ---> Chest-Software
	{
		InputTurnOff( inputdata );
	}
	else
	{
		InputTurnOn( inputdata );
	}
}

//------------------------------------------------------------------------------
// Purpose :
//------------------------------------------------------------------------------
void CDynamicLight::Spawn( void )
{
	Precache();
	SetSolid( SOLID_NONE );
	// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
	Drive(!m_Backup);
	// ---> Chest-Software
	UTIL_SetSize( this, vec3_origin, vec3_origin );
	AddEFlags( EFL_FORCE_CHECK_TRANSMIT );

	// If we have a target, think so we can orient towards it
	if ( m_target != NULL_STRING )
	{
		SetThink( &CDynamicLight::DynamicLightThink );
		SetNextThink( gpGlobals->curtime + 0.1 );
	}
	
	int clampedExponent = clamp( (int) m_Exponent, MIN_DL_EXPONENT_VALUE, MAX_DL_EXPONENT_VALUE );
	if ( m_Exponent != clampedExponent )
	{
		Warning( "light_dynamic at [%d %d %d] has invalid exponent value (%d must be between %d and %d).\n",
			(int)GetAbsOrigin().x, (int)GetAbsOrigin().x, (int)GetAbsOrigin().x, 
			m_Exponent.Get(),
			MIN_DL_EXPONENT_VALUE,
			MAX_DL_EXPONENT_VALUE );
		
		m_Exponent = clampedExponent;
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CDynamicLight::DynamicLightThink( void )
{
	if ( m_target == NULL_STRING )
		return;

	CBaseEntity *pEntity = GetNextTarget();
	if ( pEntity )
	{
		Vector vecToTarget = (pEntity->GetAbsOrigin() - GetAbsOrigin());
		QAngle vecAngles;
		VectorAngles( vecToTarget, vecAngles );
		SetAbsAngles( vecAngles );
	}
	
	SetNextThink( gpGlobals->curtime + 0.1 );
}

// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
// Grid overrides preserve normal map inputs while power is interrupted.
// 0 restore, 1 blackout, 2 emergency, 3 cascading outage.
void CDynamicLight::SetCircuit(int mode)
{
    SetContextThink(NULL,TICK_NEVER_THINK,"GridPower");
    if(!mode){
        if(m_GridActive)Drive(m_SavedOn);
        m_GridActive=false;
// ---> Chest-Software
        return;
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    }
    if(!m_GridActive)m_SavedOn=m_On;
    m_GridActive=true;m_Phase=0;m_GridMode=mode;
    if(mode==1){ Drive(false);return; }
    if(mode==2){ GridThink();return; }
    unsigned seed=0;
    for(const char *s=STRING(m_Circuit);*s;++s)seed=33u*seed+(unsigned char)*s;
    SetContextThink(&CDynamicLight::GridThink,gpGlobals->curtime+.3f*(seed%7)+.03f*(entindex()%4),"GridPower");
}
void CDynamicLight::GridThink()
{
    if(!m_GridActive)return;
    float delay=.5f;
    if(m_GridMode==3 && m_Phase<4){
        Drive(!m_Backup && m_SavedOn && m_Phase==1);
        delay=m_Phase==3?1.4f:.14f;
        ++m_Phase;
    }else{
        if(!m_Backup){ Drive(false);return; }
        Drive((m_Phase++&1)==0);
        delay=m_On?.68f:.42f;
    }
    SetContextThink(&CDynamicLight::GridThink,gpGlobals->curtime+delay,"GridPower");
}
// No new network tables: existing dynamic lamps synchronize via m_Flags.
// A replicated timestamp also drives compiled lamps on legacy maps.
static ConVar scp_grid_mode("scp_grid_mode","0",FCVAR_REPLICATED,"Global power mode");
static ConVar scp_grid_time("scp_grid_time","0",FCVAR_REPLICATED,"Power sequence start");
class CGridReset:public CAutoGameSystem {
    // ---> Chest-Software
public:
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    CGridReset():CAutoGameSystem("ScpGrid"){}
    void LevelInitPreEntity() override {scp_grid_mode.SetValue(0);scp_grid_time.SetValue(0);}
};
static CGridReset scpGridReset;
static void ControlGrid(const char *group,int mode)
{
    if(!Q_stricmp(group,"all")){
        scp_grid_time.SetValue(gpGlobals->curtime);
        scp_grid_mode.SetValue(mode);
    }
    int count=0;
    CBaseEntity *e=NULL;
    while((e=gEntList.FindEntityByClassname(e,"light_dynamic"))!=NULL){
        CDynamicLight *l=static_cast<CDynamicLight*>(e);
        if(Q_stricmp(group,"all") && Q_stricmp(group,STRING(l->m_Circuit)))continue;
        l->SetCircuit(mode);++count;
    }
    Msg("Power grid %s mode %d lights %d\n",group,mode,count);
}
CON_COMMAND(scp_power,"scp_power <group|all> <on|off|emergency|failure>")
{
    if(!UTIL_IsCommandIssuedByServerAdmin())return;
    const char *modes[]={"on","off","emergency","failure"};
    if(args.ArgC()==3)for(int i=0;i<4;++i)if(!Q_stricmp(args[2],modes[i])){
        ControlGrid(args[1],i);return;
    }
    Msg("scp_power <group|all> <on|off|emergency|failure>\n");
}
class CScpGrid:public CLogicalEntity
{
    // ---> Chest-Software
public:
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    DECLARE_CLASS(CScpGrid,CLogicalEntity);
    // ---> Chest-Software
    DECLARE_DATADESC();
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    string_t group;
    void Command(int m){ControlGrid(group==NULL_STRING?"all":STRING(group),m);}
    void OnGrid(inputdata_t &){Command(0);}
    void OffGrid(inputdata_t &){Command(1);}
    void Emergency(inputdata_t &){Command(2);}
    void Failure(inputdata_t &){Command(3);}
};
LINK_ENTITY_TO_CLASS(logic_scp_power,CScpGrid);
BEGIN_DATADESC(CScpGrid)
    DEFINE_KEYFIELD(group,FIELD_STRING,"powergroup"),
    DEFINE_INPUTFUNC(FIELD_VOID,"Restore",OnGrid),
    DEFINE_INPUTFUNC(FIELD_VOID,"Blackout",OffGrid),
    DEFINE_INPUTFUNC(FIELD_VOID,"Emergency",Emergency),
    DEFINE_INPUTFUNC(FIELD_VOID,"Failure",Failure),
    // ---> Chest-Software
END_DATADESC()
