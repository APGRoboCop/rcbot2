// This is an open source non-commercial project. Dear PVS-Studio, please check it.
// PVS-Studio Static Code Analyzer for C, C++, C#, and Java: http://www.viva64.com
/*
 *    This file is part of RCBot.
 *
 *    RCBot by Paul Murphy adapted from Botman's HPB Bot 2 template.
 *
 *    RCBot is free software; you can redistribute it and/or modify it
 *    under the terms of the GNU General Public License as published by the
 *    Free Software Foundation; either version 2 of the License, or (at
 *    your option) any later version.
 *
 *    RCBot is distributed in the hope that it will be useful, but
 *    WITHOUT ANY WARRANTY; without even the implied warranty of
 *    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *    General Public License for more details.
 *
 *    You should have received a copy of the GNU General Public License
 *    along with RCBot; if not, write to the Free Software Foundation,
 *    Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 *
 *    In addition, as a special exception, the author gives permission to
 *    link the code of this program with the Half-Life Game Engine ("HL
 *    Engine") and Modified Game Libraries ("MODs") developed by Valve,
 *    L.L.C ("Valve").  You must obey the GNU General Public License in all
 *    respects for all of the code used other than the HL Engine and MODs
 *    from Valve.  If you modify this file, you may extend this exception
 *    to your version of the file, but you are not obligated to do so.  If
 *    you do not wish to do so, delete this exception statement from your
 *    version.
 *
 */

#include "in_buttons.h"
#include "vphysics_interface.h"
#include "vphysics/player_controller.h"
#include "bot.h"
#include "bot_cvars.h"
#include "bot_hldm_bot.h"
#include "bot_client.h"
#include "bot_buttons.h"
#include "bot_globals.h"
//#include "bot_profile.h"
#include "bot_navigator.h"
#include "bot_waypoint.h"
#include "bot_utility.h"
#include "bot_task.h"
#include "bot_schedule.h"
//#include "bot_waypoint.h"
#include "bot_weapons.h"
#include "bot_mtrand.h"
#include "bot_waypoint_locations.h"
#include "bot_getprop.h"
#include "rcbot/logging.h"

#include <cstring>

// initialise , i.e. set everything to a default value
void CHLDMBot :: init (const bool bVarInit)
{
	CBot::init(bVarInit);
}

// initialize structures and classes used be the bot
// i.e. create 'new' classes
void CHLDMBot :: setup ()
{
	CBot::setup();
}

void CHLDMBot :: runPlayerMove ()
{
	CBot::runPlayerMove();
	updatePhysicsBody();
}

// Ladders climb up or down by where the bot looks, so look at the way off instead of the route - [APG]RoboCop[CL]
void CHLDMBot :: getLookAtVector ()
{
	if ( CClassInterface::onLadder(m_pEdict) == nullptr || !m_pNavigator->hasNextPoint() || m_pNavigator->nextPointIsOnLadder() )
	{
		CBot::getLookAtVector();
		return;
	}

	const Vector vEye = getEyePosition();
	const Vector vNext = m_pNavigator->getNextPoint();

	// Waypoints sit 32 units above the feet - [APG]RoboCop[CL]
	const float fHeight = getOrigin().z - (vNext.z - 32.0f);

	Vector vLook = vNext - vEye;
	vLook.z = 0.0f;

	const float fLength = vLook.Length();

	if ( fLength > 1.0f )
		vLook = vLook / fLength * 64.0f;

	vLook.z = fHeight > 0.0f ? -54.0f : 54.0f;

	setLookAt(vEye + vLook);

	// USE lets go of the ladder once level with the next waypoint - [APG]RoboCop[CL]
	if ( fHeight > 0.0f && fHeight < 24.0f && m_pButtons->canPressButton(IN_USE) )
		m_pButtons->tap(IN_USE);
}

// RunPlayerMove leaves the physics body behind, so do the update the game does for humans - [APG]RoboCop[CL]
void CHLDMBot :: updatePhysicsBody () const
{
	static unsigned iBodyOffset = 0;
	static unsigned iOldOriginOffset = 0;
	static unsigned iPositionOffset = 0;
	static unsigned iVelocityOffset = 0;

	static bool bWarned = false;

	if ( bWarned || m_pEdict == nullptr || m_pEdict->IsFree() )
		return;

	IServerUnknown *pUnknown = m_pEdict->GetUnknown();
	CBaseEntity *pEntity = pUnknown != nullptr ? pUnknown->GetBaseEntity() : nullptr;

	if ( pEntity == nullptr )
		return;

	if ( iVelocityOffset == 0 )
	{
		const datamap_t *pDataMap = CBaseEntity_GetDataDescMap(pEntity);

		iBodyOffset = UTIL_FindInDataMap(pDataMap, "m_pPhysicsObject");
		iOldOriginOffset = UTIL_FindInDataMap(pDataMap, "m_oldOrigin");
		iPositionOffset = UTIL_FindInDataMap(pDataMap, "m_vNewVPhysicsPosition");
		iVelocityOffset = UTIL_FindInDataMap(pDataMap, "m_vNewVPhysicsVelocity");
	}

	if (iBodyOffset == 0 || iOldOriginOffset == 0 || iPositionOffset == 0 || iVelocityOffset == 0)
	{
		logger->Log(LogLevel::WARN, "HL2DM physics fields not found (check hookinfo.ini), thrown props may miss bots");
		bWarned = true;
		return;
	}

	char *pBase = reinterpret_cast<char*>(pEntity);

	//CBasePlayer keeps the controller, standing body and crouching body just before m_oldOrigin - [APG]RoboCop[CL]
	void **pPhysics = reinterpret_cast<void**>(pBase + iOldOriginOffset) - 3;
	void *pBody = *reinterpret_cast<void**>(pBase + iBodyOffset);

	if ( pPhysics[0] == nullptr || pBody == nullptr )
		return;

	// The active body is always one of those two, so anything else means the layout has changed - [APG]RoboCop[CL]
	if ( pBody != pPhysics[1] && pBody != pPhysics[2] )
	{
		logger->Log(LogLevel::WARN, "HL2DM player layout has changed, thrown props may miss bots");
		bWarned = true;
		return;
	}

	const bool bOnGround = (CClassInterface::getPlayerFlags(m_pEdict) & FL_ONGROUND) != 0;

	static_cast<IPhysicsPlayerController*>(pPhysics[0])->Update(
		*reinterpret_cast<Vector*>(pBase + iPositionOffset),
		*reinterpret_cast<Vector*>(pBase + iVelocityOffset),
		gpGlobals->interval_per_tick, bOnGround, nullptr);
}

// the bot doesn't need to do anything to start a game in HL2DM
bool CHLDMBot :: startGame ()
{
	return true;
}

// the bot killed pVictim
void CHLDMBot :: killed ( edict_t *pVictim, char *weapon )
{
    CBot::killed(pVictim, weapon);

	// update belief around this waypoint
    if (pVictim && CBotGlobals::entityIsValid(pVictim))
    {
        m_pNavigator->belief(CBotGlobals::entityOrigin(pVictim), getEyePosition(), bot_beliefmulti.GetFloat(), distanceFrom(pVictim), BELIEF_SAFETY);
	}
}

// the bot was killed by pKiller
void CHLDMBot :: died ( edict_t *pKiller, const char *pszWeapon )
{
	// re-initialize stuff per life
	CBot::died(pKiller, pszWeapon);

	//if ( randomInt(0,1) )
	m_pButtons->attack(); // respawn

	if ( pKiller )
	{
		if ( CBotGlobals::entityIsValid(pKiller) )
		{
			m_pNavigator->belief(CBotGlobals::entityOrigin(pKiller),getEyePosition(),bot_beliefmulti.GetFloat(),distanceFrom(pKiller),BELIEF_DANGER);
		}
	}
}

void CHLDMBot :: touchedWpt (CWaypoint* pWaypoint, const int iNextWaypoint, const int iPrevWaypoint)
{
	CBot::touchedWpt(pWaypoint, iNextWaypoint, iPrevWaypoint);

	if ( pWaypoint->hasFlag(CWaypointTypes::W_FL_LIFT) )
	{
		if ( m_fUseButtonTime < engine->Time() )
		{
			if ( edict_t *pButton = CHalfLifeDeathmatchMod::getButtonAtWaypoint(pWaypoint) )
			{
				m_fUseButtonTime = engine->Time() + randomFloat(5.0f,10.0f);

				m_pSchedules->addFront(new CBotSchedule(new CBotHL2DMUseButton(pButton)));

			}
		}
	}
}

// new life
void CHLDMBot :: spawnInit ()
{
	CBot::spawnInit();

	if ( m_pWeapons )
		m_pWeapons->clearWeapons();

	m_CurrentUtil = BOT_UTIL_MAX;
	// reset objects
	m_pNearbyWeapon = nullptr;
	m_FailedPhysObj = nullptr;
	m_fSprintTime = 0.0f;
	m_NearestPhysObj = nullptr;
	
	m_pBattery = nullptr;
	m_pHealthKit = nullptr;
	m_pAmmoKit = nullptr;
	m_pCurrentWeapon = nullptr;
	m_pCharger = nullptr;
	
	m_fFixWeaponTime = 0.0f;
	m_fUseButtonTime = 0.0f;
	m_fUseCrateTime = 0.0f;

	const ConVarRef hl2_normspeed("hl2_normspeed");

	if (!hl2_normspeed.IsValid())
	{
		logger->Log(LogLevel::ERROR, "Unable to find \"hl2_normspeed\" ConVar!");
		m_fCachedNormSpeed = 190.0f; // hl2_normspeed default value -caxanga334
	}
	else
	{
		m_fCachedNormSpeed = hl2_normspeed.GetFloat();
	}

	const ConVarRef hl2_sprintspeed("hl2_sprintspeed");

	if (!hl2_sprintspeed.IsValid())
	{
		logger->Log(LogLevel::ERROR, "Unable to find \"hl2_sprintspeed\" ConVar!");
		m_fCachedSprintSpeed = 320.0f; // hl2_sprintspeed default value - [APG]RoboCop[CL]
	}
	else
	{
		m_fCachedSprintSpeed = hl2_sprintspeed.GetFloat();
	}
}

// Is pEdict an enemy? return true if enemy / false if not
// if checkWeapons is true, check if current weapon can attack enemy 
//							return false if not 
bool CHLDMBot::isEnemy(edict_t* pEdict, bool bCheckWeapons)
{
	static int entity_index;

	entity_index = ENTINDEX(pEdict);

	// if no target on - listen sever player is a non target
	if (rcbot_notarget.GetBool() && entity_index == 1)
		return false;

	// not myself
	if (pEdict == m_pEdict)
		return false;

	// not a player - false
	if (!entity_index || entity_index > CBotGlobals::maxClients())
	{
		// Only break a prop that blocks the way, and never an explosive one - [APG]RoboCop[CL]
		if (m_pCarryingObject || !pEdict->GetUnknown() || pEdict != m_NearestBreakable)
			return false;

		const float fHealth = CClassInterface::getPlayerHealth(pEdict);

		return fHealth > 0.0f && fHealth < 1000.0f && !(CClassInterface::getPlayerFlags(pEdict) & FL_WORLDBRUSH) &&
			getBlastRadius(pEdict) <= 0.0f && isPropInTheWay(pEdict);
	}

	// not alive -- false
	if (!CBotGlobals::entityIsAlive(pEdict))
		return false;

	// team game?
	if (CBotGlobals::getTeamplayOn())
	{
		// same team ? false
		if (CBotGlobals::getTeam(pEdict) == getTeam())
			return false;
	}

	return true;
}

// Any visible player comes before a prop - [APG]RoboCop[CL]
float CHLDMBot :: getEnemyFactor (edict_t *pEnemy)
{
	const float fFactor = CBot::getEnemyFactor(pEnemy);

	return ENTINDEX(pEnemy) > CBotGlobals::maxClients() ? fFactor + 8192.0f : fFactor;
}

// Reach of the prop's explosion, or 0 if it doesn't explode. Maps can change it, so the model isn't enough - [APG]RoboCop[CL]
float CHLDMBot :: getBlastRadius (edict_t *pProp)
{
	static unsigned iDamageOffset = 0;
	static unsigned iRadiusOffset = 0;

	// Makes bots aware of explosive props, e.g. models/props_c17/oildrum001_explosive.mdl, gascan001a.mdl, propane_tank001a.mdl
	// No model list needed, the game gives each prop's blast radius, even for custom maps - [APG]RoboCop[CL]
	if ( pProp == nullptr || pProp->IsFree() || std::strncmp(pProp->GetClassName(),"prop_physics",12) != 0 )
		return 0.0f;

	IServerUnknown *pUnknown = pProp->GetUnknown();
	CBaseEntity *pEntity = pUnknown != nullptr ? pUnknown->GetBaseEntity() : nullptr;

	if ( pEntity == nullptr )
		return 0.0f;

	if ( iRadiusOffset == 0 )
	{
		const datamap_t *pDataMap = CBaseEntity_GetDataDescMap(pEntity);

		iDamageOffset = UTIL_FindInDataMap(pDataMap, "m_explodeDamage");
		iRadiusOffset = UTIL_FindInDataMap(pDataMap, "m_explodeRadius");
	}

	if ( iDamageOffset == 0 || iRadiusOffset == 0 )
		return 0.0f;

	char *pBase = reinterpret_cast<char*>(pEntity);

	const float fDamage = *reinterpret_cast<float*>(pBase + iDamageOffset);
	const float fRadius = *reinterpret_cast<float*>(pBase + iRadiusOffset);

	if ( fRadius > 0.0f )
		return fRadius;

	return fDamage > 0.0f ? fDamage * 2.5f : 0.0f; // the game's own default when no radius is set
}

// Would walking to the next waypoint bump into this prop? - [APG]RoboCop[CL]
bool CHLDMBot :: isPropInTheWay (edict_t *pProp) const
{
	if ( pProp == nullptr || pProp->IsFree() || pProp == m_pCarryingObject || !m_pNavigator->hasNextPoint() )
		return false;

	ICollideable *pCollide = pProp->GetCollideable();

	if ( pCollide == nullptr || (pCollide->GetSolidFlags() & FSOLID_NOT_SOLID) != 0 )
		return false;

	const float fReach = rcbot_jump_obst_dist.GetFloat();

	// Too far away to matter yet
	if ( distanceFrom(pProp) > fReach + (pCollide->OBBMaxs() - pCollide->OBBMins()).Length() )
		return false;

	const int iGroup = pCollide->GetCollisionGroup();

	// Players walk straight through these
	if ( iGroup == COLLISION_GROUP_DEBRIS || iGroup == COLLISION_GROUP_DEBRIS_TRIGGER || iGroup == COLLISION_GROUP_PUSHAWAY )
		return false;

	const Vector vStart = getOrigin();
	Vector vMove = m_pNavigator->getNextPoint() - Vector(0.0f, 0.0f, 32.0f) - vStart; // waypoints sit 32 units above the feet

	const float fLength = vMove.Length();

	if ( fLength < 1.0f )
		return false;

	if ( fLength > fReach )
		vMove = vMove * (fReach / fLength);

	const bool bDucking = (CClassInterface::getPlayerFlags(m_pEdict) & FL_DUCKING) != 0;

	Ray_t ray;
	trace_t tr;

	// The box starts at step height, as anything lower can be walked over
	ray.Init(vStart, vStart + vMove, Vector(-16.0f, -16.0f, 18.0f), Vector(16.0f, 16.0f, bDucking ? 36.0f : 72.0f));
	enginetrace->ClipRayToCollideable(ray, MASK_PLAYERSOLID, pCollide, &tr);

	return tr.startsolid || tr.fraction < 1.0f;
}

// from the bots UTILITIES , execute the given action
bool CHLDMBot :: executeAction (const eBotAction iAction)
{
	switch ( iAction )
	{
	case BOT_UTIL_HL2DM_USE_CRATE:
		// check if it is worth it first
		{
			/*
			possible models
			0000000000111111111122222222223333
			0123456789012345678901234567890123
			models/items/ammocrate_ar2.mdl
			models/items/ammocrate_grenade.mdl
			models/items/ammocrate_rockets.mdl
			models/items/ammocrate_smg1.mdl
			*/

			edict_t *pAmmoCrate = m_pAmmoCrate.get();
			IServerEntity *pAmmoServerEnt = pAmmoCrate != nullptr ? pAmmoCrate->GetIServerEntity() : nullptr;
			if (pAmmoServerEnt != nullptr)
			{
				const CBotWeapon *pWeapon = nullptr;
				const char* szModel = pAmmoServerEnt->GetModelName().ToCStr();
				const char type = szModel[23];

				if (type == 'a') // ar2
				{
					pWeapon = m_pWeapons->getWeapon(CWeapons::getWeapon(HL2DM_WEAPON_AR2));
				}
				else if (type == 'g') // grenade
				{
					pWeapon = m_pWeapons->getWeapon(CWeapons::getWeapon(HL2DM_WEAPON_FRAG));
				}
				else if (type == 'r') // rocket
				{
					pWeapon = m_pWeapons->getWeapon(CWeapons::getWeapon(HL2DM_WEAPON_RPG));
				}
				else if (type == 's') // smg
				{
					pWeapon = m_pWeapons->getWeapon(CWeapons::getWeapon(HL2DM_WEAPON_SMG1));
				}
				if (pWeapon && pWeapon->getAmmo(this) < 1)
				{
					CBotSchedule* pSched = new CBotSchedule();

					pSched->addTask(new CFindPathTask(m_pAmmoCrate));
					pSched->addTask(new CBotHL2DMUseButton(m_pAmmoCrate));

					m_pSchedules->add(pSched);

					m_fUtilTimes[iAction] = engine->Time() + randomFloat(5.0f, 10.0f);
					return true;
				}
			}
		}
		return false;
	case BOT_UTIL_PICKUP_WEAPON:
		m_pSchedules->add(new CBotPickupSched(m_pNearbyWeapon.get()));
		return true;
	case BOT_UTIL_FIND_NEAREST_HEALTH:
		m_pSchedules->add(new CBotPickupSched(m_pHealthKit.get()));
		return true;
	case BOT_UTIL_HL2DM_FIND_ARMOR:
		m_pSchedules->add(new CBotPickupSched(m_pBattery.get()));
		return true;
	case BOT_UTIL_FIND_NEAREST_AMMO:
		m_pSchedules->add(new CBotPickupSched(m_pAmmoKit.get()));
		m_fUtilTimes[iAction] = engine->Time() + randomFloat(5.0f,10.0f);
		return true;
	case BOT_UTIL_HL2DM_USE_HEALTH_CHARGER:
		{
			CBotSchedule *pSched = new CBotSchedule();
			
			pSched->addTask(new CFindPathTask(m_pHealthCharger));
			pSched->addTask(new CBotHL2DMUseCharger(m_pHealthCharger,CHARGER_HEALTH));

			m_pSchedules->add(pSched);

			m_fUtilTimes[BOT_UTIL_HL2DM_USE_HEALTH_CHARGER] = engine->Time() + randomFloat(5.0f,10.0f);
			return true;
		}
	case BOT_UTIL_HL2DM_USE_CHARGER:
		{
			CBotSchedule *pSched = new CBotSchedule();
			
			pSched->addTask(new CFindPathTask(m_pCharger));
			pSched->addTask(new CBotHL2DMUseCharger(m_pCharger,CHARGER_ARMOR));

			m_pSchedules->add(pSched);

			m_fUtilTimes[BOT_UTIL_HL2DM_USE_CHARGER] = engine->Time() + randomFloat(5.0f,10.0f);
			return true;
		}
	case BOT_UTIL_HL2DM_GRAVIGUN_PICKUP:
		{
			CBotSchedule *pSched = new CBotSchedule(new CBotGravGunPickup(m_pCurrentWeapon,m_NearestPhysObj));
			pSched->setID(SCHED_GRAVGUN_PICKUP);
			m_pSchedules->add(pSched);
			return true;
		}
	case BOT_UTIL_FIND_LAST_ENEMY:
		{
			Vector vVelocity = Vector(0,0,0);
			CClient *pClient = CClients::get(m_pLastEnemy);
			CBotSchedule *pSchedule = new CBotSchedule();
			
			CFindPathTask *pFindPath = new CFindPathTask(m_vLastSeeEnemy);	

			pFindPath->setCompleteInterrupt(CONDITION_SEE_CUR_ENEMY);
			
			assert(pClient != nullptr); // Ensure pClient is not null - [APG]RoboCop[CL]
			if (!CClassInterface::getVelocity(m_pLastEnemy, &vVelocity))
			{
				vVelocity = pClient->getVelocity();
			}

			pSchedule->addTask(pFindPath);
			pSchedule->addTask(new CFindLastEnemy(m_vLastSeeEnemy,vVelocity));

			//////////////
			pFindPath->setNoInterruptions();

			m_pSchedules->add(pSchedule);

			m_bLookedForEnemyLast = true;

			return true;
		}
	case BOT_UTIL_THROW_GRENADE:
		{
		// find hide waypoint

		if ( CWaypoint *pWaypoint = CWaypoints::getWaypoint(CWaypointLocations::GetCoverWaypoint(getOrigin(),m_vLastSeeEnemy, nullptr)) )
			{
				CBotSchedule *pSched = new CBotSchedule();
				pSched->addTask(new CThrowGrenadeTask(
					m_pWeapons->getWeapon(CWeapons::getWeapon(HL2DM_WEAPON_FRAG)),
					getAmmo(CWeapons::getWeapon(HL2DM_WEAPON_FRAG)->getAmmoIndex1()),
					m_vLastSeeEnemyBlastWaypoint
				));

				pSched->addTask(new CFindPathTask(pWaypoint->getOrigin())); // 2nd -- hide
				m_pSchedules->add(pSched);
				return true;
			}
		}
		break;
	case BOT_UTIL_SNIPE:
		{
			// roam

			if ( CWaypoint *pWaypoint = CWaypoints::randomWaypointGoal(CWaypointTypes::W_FL_SNIPER) )
			{
				CBotSchedule* snipe = new CBotSchedule();
				CBotTask *findpath = new CFindPathTask(CWaypoints::getWaypointIndex(pWaypoint));

				// use DOD task  //Unstable? [APG]RoboCop[CL]
				CBotTask* snipetask = new CBotHL2DMSnipe(m_pWeapons->getWeapon(CWeapons::getWeapon(HL2DM_WEAPON_CROSSBOW)),
				                                         pWaypoint->getOrigin(), pWaypoint->getAimYaw(), false, 0);

				findpath->setCompleteInterrupt(CONDITION_PUSH);
				snipetask->setCompleteInterrupt(CONDITION_PUSH);

				snipe->setID(SCHED_DEFENDPOINT);
				snipe->addTask(findpath);
				snipe->addTask(snipetask);
				
				m_pSchedules->add(snipe);

				return true;
			}

			break;
		}
	case BOT_UTIL_ROAM:
		// roam
		CWaypoint *pWaypoint = CWaypoints::getWaypoint(CWaypoints::randomFlaggedWaypoint(getTeam()));

		if ( pWaypoint )
		{
			m_pSchedules->add(new CBotGotoOriginSched(pWaypoint->getOrigin()));
			return true;
		}

		break;
	}

	return false;
}

// deal with attacking code here
// return false if it is impossible to shoot this enemy; i.e. change enemy
// return true: if it is possible to shoot this enemy
// decide whether or not the bot shoot attack by calling primaryAttack or secondaryAttack
bool CHLDMBot :: handleAttack ( CBotWeapon *pWeapon, edict_t *pEnemy )
{
	if ( pWeapon )
	{
		static float fDistance;

		fDistance = distanceFrom(pEnemy);

		clearFailedWeaponSelect();

		if ( pWeapon->isMelee() )
			setMoveTo(CBotGlobals::entityOrigin(pEnemy));

		// Ranged firefight: strafe to be a harder target - [APG]RoboCop[CL]

		if ( pWeapon->getID() == HL2DM_WEAPON_PHYSCANNON )
		{
			edict_t *pHeld = CClassInterface::gravityGunObject(INDEXENT(pWeapon->getWeaponIndex()));
			const float fBlast = getBlastRadius(pHeld);

			// Put an explosive down rather than throw it close enough to hurt the bot too - [APG]RoboCop[CL]
			if ( fBlast > 0.0f && fDistance < fBlast + 64.0f )
			{
				setFailedObject(pHeld);
				secondaryAttack();
				return true;
			}
		}

		if ( pWeapon->getID() == HL2DM_WEAPON_PHYSCANNON && DotProductFromOrigin(m_vAimVector) < rcbot_enemyshoot_gravgun_fov.GetFloat() ) 
			return true; // keep enemy / don't shoot : until angle between enemy is less than 20 degrees

		if ( pWeapon->canUseSecondary() && pWeapon->getAmmo(this,2) && pWeapon->secondaryInRange(fDistance) )
		{
			if ( randomInt(0,1) )
			{
				secondaryAttack();
				return true;
			}
		}

		// can use primary
		if ( pWeapon->canAttack() )
		{
			if ( pWeapon->mustHoldAttack() )
				primaryAttack(true);
			else
				primaryAttack();

			return true;
		}
	}
	else
	{
		primaryAttack();
		return true;
	}

	return false;
}
// time to think about something new to do
void CHLDMBot :: getTasks (unsigned iIgnore)
{
	static CBotUtilities utils;
	static CBotUtility *next;
	static CBotWeapon *gravgun;
	static CBotWeapon *crossbow;
	static bool bCheckCurrent;

	if ( !hasSomeConditions(CONDITION_CHANGED) && !m_pSchedules->isEmpty() )
		return;

	removeCondition(CONDITION_CHANGED);

	bCheckCurrent = true; // important for checking current schedule

	gravgun = m_pWeapons->getWeapon(CWeapons::getWeapon(HL2DM_WEAPON_PHYSCANNON));

	edict_t *pLastEnemy = m_pLastEnemy.get();
	const bool bLastEnemyIsPlayer = pLastEnemy != nullptr && ENTINDEX(pLastEnemy) <= CBotGlobals::maxClients();
	const bool bEnemyIsPlayer = m_pEnemy.get() != nullptr && ENTINDEX(m_pEnemy.get()) <= CBotGlobals::maxClients();
	const bool bFighting = bEnemyIsPlayer || (bLastEnemyIsPlayer && m_fLastSeeEnemy + 10.0f > engine->Time());

	// An explosive is no use against an enemy who is already too close - [APG]RoboCop[CL]
	const float fPropBlast = getBlastRadius(m_NearestPhysObj.get());
	const bool bTooClose = bEnemyIsPlayer && fPropBlast > 0.0f && distanceFrom(m_pEnemy.get()) < fPropBlast + 64.0f;

	// Grab props to throw in a fight or to clear the way, not while roaming - [APG]RoboCop[CL]
	if ( gravgun && !bTooClose && (bFighting || isPropInTheWay(m_NearestPhysObj.get())) )
	{
		edict_t *pent = INDEXENT(gravgun->getWeaponIndex());

		if (CBotGlobals::entityIsValid(pent))
		{
			ADD_UTILITY(BOT_UTIL_HL2DM_GRAVIGUN_PICKUP,
				(!m_pEnemy || (m_pCurrentWeapon && std::strcmp("weapon_physcannon", m_pCurrentWeapon->GetClassName()) == 0)) &&
				gravgun && gravgun->hasWeapon() && (m_NearestPhysObj.get() != nullptr) && gravgun->getWeaponIndex() > 0 &&
				(CClassInterface::gravityGunObject(INDEXENT(gravgun->getWeaponIndex())) == nullptr), 0.9f)
		}
	}

	if ( (crossbow = m_pWeapons->getWeapon(CWeapons::getWeapon(HL2DM_WEAPON_CROSSBOW))) != nullptr)
	{
		if ( crossbow->hasWeapon() && !crossbow->outOfAmmo(this) )
			ADD_UTILITY(BOT_UTIL_SNIPE,true,0.91f)
	}

	// low on health? Pick some up if there's any near by
	ADD_UTILITY(BOT_UTIL_HL2DM_USE_HEALTH_CHARGER,
	            (m_pHealthCharger.get() != nullptr) && CClassInterface::getAnimCycle(m_pHealthCharger)<1.0f &&
	            getHealthPercent()<1.0f, 1.0f-getHealthPercent())
	ADD_UTILITY(BOT_UTIL_FIND_NEAREST_HEALTH,(m_pHealthKit.get()!=nullptr) && getHealthPercent()<1.0f,1.0f-getHealthPercent())

	// low on armor?
	ADD_UTILITY(BOT_UTIL_HL2DM_FIND_ARMOR,(m_pBattery.get() !=nullptr) && getArmorPercent()<1.0f,(1.0f-getArmorPercent())*0.75f)
	ADD_UTILITY(BOT_UTIL_HL2DM_USE_CHARGER,
	            (m_pCharger.get() !=nullptr) && CClassInterface::getAnimCycle(m_pCharger)<1.0f && getArmorPercent()<1.0f,
	            (1.0f-getArmorPercent())*0.75f)

	ADD_UTILITY(BOT_UTIL_HL2DM_USE_CRATE,(m_pAmmoCrate.get()!=nullptr) && m_fUseCrateTime < engine->Time(),1.0f)
	// low on ammo? ammo nearby?
	ADD_UTILITY(BOT_UTIL_FIND_NEAREST_AMMO,(m_pAmmoKit.get() !=nullptr) && getAmmo(0)<5,0.01f*(100-getAmmo(0)))

	// always able to roam around
	ADD_UTILITY(BOT_UTIL_ROAM,true,0.01f)

	// I have an enemy 
	ADD_UTILITY(BOT_UTIL_FIND_LAST_ENEMY,
	            wantToFollowEnemy() && !m_bLookedForEnemyLast && bLastEnemyIsPlayer && CBotGlobals::entityIsValid(m_pLastEnemy
	            ) && CBotGlobals::entityIsAlive(m_pLastEnemy), getHealthPercent()*(getArmorPercent()+0.1f))

	if (!hasSomeConditions(CONDITION_SEE_CUR_ENEMY) && hasSomeConditions(CONDITION_SEE_LAST_ENEMY_POS) && m_pLastEnemy
		&& m_fLastSeeEnemy && m_fLastSeeEnemy + 10.0f > engine->Time() && m_pWeapons->hasWeapon(HL2DM_WEAPON_FRAG))
	{
		const float fDistance = distanceFrom(m_vLastSeeEnemyBlastWaypoint);

		if ( fDistance > BLAST_RADIUS && fDistance < 1500 )
		{
			const CWeapon *pWeapon = CWeapons::getWeapon(HL2DM_WEAPON_FRAG);
			const CBotWeapon *pBotWeapon = m_pWeapons->getWeapon(pWeapon);

			ADD_UTILITY(BOT_UTIL_THROW_GRENADE, pBotWeapon && pBotWeapon->getAmmo(this) > 0,1.0f- getHealthPercent()*0.2f)
		}
	}

	if (const edict_t *nearbyWeapon = m_pNearbyWeapon.get())
	{
		static CWeapon *pWeapon;
		pWeapon = CWeapons::getWeapon(nearbyWeapon->GetClassName());

		if (pWeapon && !m_pWeapons->hasWeapon(pWeapon->getID()))
		{
			ADD_UTILITY(BOT_UTIL_PICKUP_WEAPON, true, 0.6f + static_cast<float>(pWeapon->getPreference()) * 0.1f)
		}
	}

	utils.execute();

	while ( (next = utils.nextBest()) != nullptr)
	{
		if ( !m_pSchedules->isEmpty() && bCheckCurrent )
		{
			if ( m_CurrentUtil != next->getId() )
				m_pSchedules->freeMemory();
			else
				break;
		} 

		bCheckCurrent = false;

		if ( executeAction(next->getId()) )
		{
			m_CurrentUtil = next->getId();

			if ( m_fUtilTimes[next->getId()] < engine->Time() )
				m_fUtilTimes[next->getId()] = engine->Time() + randomFloat(0.1f,2.0f); // saves problems with consistent failing

			if ( CClients::clientsDebugging(BOT_DEBUG_UTIL) )
			{
				CClients::clientDebugMsg(BOT_DEBUG_UTIL,g_szUtils[next->getId()],this);
			}
			break;
		}
	}

	utils.freeMemory();
}

void CHLDMBot :: modThink ()
{
	m_fIdealMoveSpeed = m_fCachedNormSpeed;

	// update hitbox hull
	//m_pEdict->GetCollideable()->GetCollisionOrigin();

	if ( !CBotGlobals::entityIsValid(m_NearestPhysObj) )
		m_NearestPhysObj = nullptr;

	if ( !CBotGlobals::entityIsValid(m_FailedPhysObj) )
		m_FailedPhysObj = nullptr;

	m_pCurrentWeapon = CClassInterface::getCurrentWeapon(m_pEdict);


	if ( m_pCurrentWeapon )
		CClassInterface::getWeaponClip(m_pCurrentWeapon,&m_iClip1,&m_iClip2);

	if ( CClassInterface::onLadder(m_pEdict) != nullptr)
	{
		setMoveLookPriority(MOVELOOK_OVERRIDE);
		setLookAtTask(LOOK_WAYPOINT);
		m_pButtons->holdButton(IN_FORWARD,0,1,0);
		setMoveLookPriority(MOVELOOK_MODTHINK);
	}

	if ( (hasEnemy() || m_fCurrentDanger >= 20.0f) && CClassInterface::auxPower(m_pEdict) > 30.0f && m_fSprintTime < engine->Time())
	{
		m_pButtons->holdButton(IN_SPEED,0,1,0);
		m_fIdealMoveSpeed = m_fCachedSprintSpeed;
	}
	else if (m_fCurrentDanger < 1 || CClassInterface::auxPower(m_pEdict) < 5.0f)
	{
		m_fSprintTime = engine->Time() + randomFloat(5.0f,20.0f);
	}

	if ( m_fLastSeeEnemy && m_fLastSeeEnemy + 5.0f<engine->Time() )
	{
		const CBotWeapon *pWeapon = getCurrentWeapon();

		if ( pWeapon && pWeapon->getClip1(this)==0 && pWeapon->getAmmo(this) > 0 )
		{
			m_fLastSeeEnemy = 0.0f;
			m_pButtons->tap(IN_RELOAD);
		}
	}

	// Checked every time, so a dropped prop isn't remembered as still being held - [APG]RoboCop[CL]
	if ( m_pCurrentWeapon && !std::strcmp("weapon_physcannon",m_pCurrentWeapon->GetClassName()) )
		m_pCarryingObject = CClassInterface::gravityGunObject(m_pCurrentWeapon);
	else
		m_pCarryingObject = nullptr;

	if ( m_NearestPhysObj.get() )
	{
		edict_t *pEntity = m_NearestPhysObj.get();
		const bool bCarry = m_pCarryingObject == pEntity;

		if ( !bCarry && distanceFrom(pEntity) < rcbot_jump_obst_dist.GetFloat() )
		{
			bool bCanJump = false;
			float fTime = 0;

			if ( willCollide(pEntity,&bCanJump,&fTime) )
			{
				if ( bCanJump && fTime < 1.5f ) // one second to jump
				{
					if ( randomInt(0,1) )
						jump();
				}
			}
		}
	}
}

bool CHLDMBot::checkStuck()
{
	static bool bStuck;

	if ( (bStuck = CBot::checkStuck()) == true )
	{
		if ( m_pWeapons->hasWeapon(HL2DM_WEAPON_PHYSCANNON) )
		{// check stuck on object

			/*const CBotWeapon* currentWeapon = getCurrentWeapon(); //Unstable? [APG]RoboCop[CL]

			if (currentWeapon->getID() == HL2DM_WEAPON_PHYSCANNON && m_pCarryingObject)
			{
				primaryAttack();
			}
			else */if ( m_NearestPhysObj && distanceFrom(m_NearestPhysObj)<100 )
			{
				if ( !m_pSchedules->hasSchedule(SCHED_GRAVGUN_PICKUP) )
				{
					m_pSchedules->freeMemory();
					CBotSchedule* const pSched = new CBotSchedule(
						new CBotGravGunPickup(m_pCurrentWeapon, m_NearestPhysObj));
					pSched->setID(SCHED_GRAVGUN_PICKUP);
					m_pSchedules->add(pSched);
				}
			}
		}
	}

	return bStuck;
}

bool CHLDMBot :: willCollide ( edict_t *pEntity, bool *bCanJump, float *fTime ) const
{
	static Vector vel;

	if ( CClassInterface::getVelocity(m_pEdict,&vel) )
	{
		static Vector v_size;
		static float fDistance;
		static Vector vOrigin;

		static float fSpeed;
		static Vector v_min;
		static Vector v_max;

		v_min = pEntity->GetCollideable()->OBBMins();
		v_max = pEntity->GetCollideable()->OBBMaxs();
		v_size = v_max - v_min;

		fDistance = distanceFrom(pEntity);
		vOrigin = CBotGlobals::entityOrigin(pEntity);
		fSpeed = vel.Length();

		// speed = dist/time  --- time = dist/speed
		if ( fSpeed > 0 )
		{
			static Vector v_dest;
			*fTime = fDistance / fSpeed;

			vel = vel / fSpeed; // normalize
			v_dest = getOrigin() + vel*fDistance;

			if ( v_size.z <= 48 ) // jump height
				*bCanJump = true;

			return (vOrigin - v_dest).Length() < v_size.Length()/2;
		}
	}

	return false;
}

void CHLDMBot :: handleWeapons ()
{
	//
	// Handle attacking at this point
	//
	if ( m_pEnemy && !hasSomeConditions(CONDITION_ENEMY_DEAD) && 
		hasSomeConditions(CONDITION_SEE_CUR_ENEMY) && wantToShoot() && 
		isVisible(m_pEnemy) && isEnemy(m_pEnemy) )
	{
		CBotWeapon* pWeapon = getBestWeapon(m_pEnemy, true, true,
		                                    m_pEnemy == m_NearestBreakable && !rcbot_melee_only.GetBool());

		if ( m_bWantToChangeWeapon && pWeapon != nullptr && pWeapon != getCurrentWeapon() && pWeapon->getWeaponIndex() )
		{
			selectWeapon(pWeapon->getWeaponIndex());
		}

		setLookAtTask(LOOK_ENEMY);

		///battack = true;

		if ( !handleAttack ( pWeapon, m_pEnemy ) )
		{
			m_pEnemy = nullptr;
			m_pOldEnemy = nullptr;
			wantToShoot(false);
		}
	}
}

// update some edicts in my memory if I see them or not
bool CHLDMBot :: setVisible ( edict_t *pEntity, const bool bVisible )
{
	static float fDist;

	const bool bValid = CBot::setVisible(pEntity,bVisible);

	fDist = distanceFrom(pEntity);

	// if no draw effect it is invisible
	if ( bValid && bVisible && !(CClassInterface::getEffects(pEntity)&EF_NODRAW) ) 
	{
		const char* szClassname = pEntity->GetClassName();

		if ( std::strncmp(szClassname,"item_ammo",9) == 0 && 
			( !m_pAmmoKit.get() || fDist<distanceFrom(m_pAmmoKit.get()) ))
		{
			m_pAmmoKit = pEntity;
		}
		else if ( std::strncmp(szClassname,"item_health",11) == 0 && 
			( !m_pHealthKit.get() || fDist<distanceFrom(m_pHealthKit.get()) ))
		{
			//if ( getHealthPercent() < 1.0f )
			//	updateCondition(CONDITION_CHANGED);

			m_pHealthKit = pEntity;
		}
		else if ( std::strcmp(szClassname,"item_battery") == 0 && 
			( !m_pBattery.get() || fDist<distanceFrom(m_pBattery.get()) ))
		{
			m_pBattery = pEntity;
		}
		// Breakables that block the way, explosives are left for the gravity gun - [APG]RoboCop[CL]
		else if ( ( std::strcmp(szClassname,"func_breakable") == 0 || std::strncmp(szClassname,"prop_physics",12)==0 ) && CClassInterface::getPlayerHealth(pEntity)>0 &&
			getBlastRadius(pEntity) <= 0.0f && isPropInTheWay(pEntity) )
		{
			if ( !isPropInTheWay(m_NearestBreakable.get()) || fDist<distanceFrom(m_NearestBreakable.get()) )
				m_NearestBreakable = pEntity;
		}
		else if ( pEntity != m_pNearestButton && std::strcmp(szClassname,"func_button") == 0 )
		{
			if ( !m_pNearestButton.get() || fDist<distanceFrom(m_pNearestButton.get()) )
				m_pNearestButton = pEntity;
		}
		// covered above
		/*else if ( (pEntity != m_pNearestBreakable) && ( std::strcmp(szClassname,"func_breakable")==0 ) )
		{
			if ( !m_pNearestBreakable.get() || (fDist<distanceFrom(m_pNearestBreakable.get())) )
				m_pNearestBreakable = pEntity;
		}*/
		else if ( pEntity != m_pAmmoCrate && std::strcmp(szClassname,"item_ammo_crate") == 0 )
		{
			if ( !m_pAmmoCrate.get() || fDist<distanceFrom(m_pAmmoCrate.get()) )
				m_pAmmoCrate = pEntity;
		}
		else if ( pEntity != m_FailedPhysObj && std::strncmp(szClassname,"prop_physics",12) == 0 )
		{
			//if ( !m_bCarryingObject )
			//	updateCondition(CONDITION_CHANGED);

			edict_t *pCurrent = m_NearestPhysObj.get();
			const bool bBlocks = isPropInTheWay(pEntity);
			const bool bCurrentBlocks = isPropInTheWay(pCurrent);

			// A prop that blocks the way comes before the nearest one - [APG]RoboCop[CL]
			if ( pCurrent == nullptr || (bBlocks && !bCurrentBlocks) || (bBlocks == bCurrentBlocks && fDist<distanceFrom(pCurrent)) )
				m_NearestPhysObj = pEntity;
		}
		else if ( std::strncmp(szClassname,"item_suitcharger",16) == 0 && 
			( !m_pCharger.get() || fDist<distanceFrom(m_pCharger.get()) ))
		{
			if ( m_pCharger.get() )
			{
				// less juice than the current one I see
				if ( CClassInterface::getAnimCycle(m_pCharger) < CClassInterface::getAnimCycle(pEntity) )
				{
					return bValid;
				}
			}

			if ( m_pPlayerInfo->GetArmorValue() < 50 )
				updateCondition(CONDITION_CHANGED);

			m_pCharger = pEntity;
		}
		else if ( std::strncmp(szClassname,"item_healthcharger",18) == 0 && 
			( !m_pHealthCharger.get() || fDist<distanceFrom(m_pHealthCharger.get()) ))
		{
			if ( m_pHealthCharger.get() )
			{
				// less juice than the current one I see - forget it
				if ( CClassInterface::getAnimCycle(m_pHealthCharger) < CClassInterface::getAnimCycle(pEntity) )
				{
					return bValid;
				}
			}

			if ( getHealthPercent() < 1.0f )
				updateCondition(CONDITION_CHANGED); // update tasks

			m_pHealthCharger = pEntity;
		}
		else if ( std::strncmp(szClassname,"weapon_",7) == 0 && 
			( !m_pNearbyWeapon.get() || fDist<distanceFrom(m_pNearbyWeapon.get()) ))
		{
			/*static CWeapon *pWeapon;

			pWeapon = CWeapons::getWeapon(pEntity->GetClassName());

			if ( pWeapon && !m_pWeapons->hasWeapon(pWeapon->getID()) )
				updateCondition(CONDITION_CHANGED);*/

			m_pNearbyWeapon = pEntity;
		}
	}
	else
	{
		if ( m_pAmmoKit == pEntity )
			m_pAmmoKit = nullptr;
		else if ( m_pAmmoCrate == pEntity )
			m_pAmmoCrate = nullptr;
		else if ( m_pHealthKit == pEntity )
			m_pHealthKit = nullptr;
		else if ( m_pBattery == pEntity )
			m_pBattery = nullptr;
		else if ( m_NearestPhysObj == pEntity )
			m_NearestPhysObj = nullptr;
		else if ( m_pCharger == pEntity )
			m_pCharger = nullptr;
		else if ( m_pHealthCharger == pEntity )
			m_pHealthCharger = nullptr;
		else if ( m_NearestBreakable == pEntity )
			m_NearestBreakable = nullptr;
		else if ( m_pNearbyWeapon == pEntity )
			m_pNearbyWeapon = nullptr;
		else if ( m_pNearestButton == pEntity )
			m_pNearestButton = nullptr;
		//else if ( m_pNearestBreakable == pEntity )
		//	m_pNearestBreakable = nullptr;
	}

	return bValid;
}

// lost my enemy - rethink my next move by flushiing schedules
void CHLDMBot :: enemyLost (edict_t *pEnemy)
{
	updateCondition(CONDITION_CHANGED);
	//m_pSchedules->freeMemory();
}