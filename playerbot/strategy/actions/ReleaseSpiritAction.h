#pragma once

#include "playerbot/ServerFacade.h"
#include "playerbot/strategy/Action.h"
#include "MovementActions.h"
#include "playerbot/strategy/values/LastMovementValue.h"
#include "ReviveFromCorpseAction.h"
#include "playerbot/TravelMgr.h"
#include "Maps/InstanceData.h"

namespace ai
{
    class ReleaseSpiritAction : public ChatCommandAction
    {
    public:
        ReleaseSpiritAction(PlayerbotAI* ai, std::string name = "release") : ChatCommandAction(ai, name) {}

    public:
        virtual bool Execute(Event& event) override
        {
            Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
            if (sServerFacade.IsAlive(bot))
                return false;

            if (bot->GetCorpse() && bot->HasFlag(PLAYER_FLAGS, PLAYER_FLAGS_GHOST))
            {
                ai->TellPlayerNoFacing(requester, "I am already a spirit", PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, false);
                return false;
            }

            WorldPacket& p = event.getPacket();
            if (!p.empty() && p.GetOpcode() == CMSG_REPOP_REQUEST)
                ai->TellPlayerNoFacing(requester, "Releasing...", PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, false);
            else
                ai->TellPlayerNoFacing(requester, "Meet me at the graveyard", PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, false);

            sLog.outDetail("Bot #%d %s:%d <%s> released", bot->GetGUIDLow(), bot->GetTeam() == ALLIANCE ? "A" : "H", bot->GetLevel(), bot->GetName());

            WorldPacket packet(CMSG_REPOP_REQUEST);
            packet << uint8(0);
            bot->GetSession()->HandleRepopRequestOpcode(packet);

            // add waiting for ress aura
            if (bot->InBattleGround() && !ai->HasAura(2584, bot))
            {
                // cast Waiting for Resurrect
                bot->CastSpell(bot, 2584, TRIGGERED_OLD_TRIGGERED);
            }

            return true;
        }
    };

    class AutoReleaseSpiritAction : public ReleaseSpiritAction 
    {
    public:
        AutoReleaseSpiritAction(PlayerbotAI* ai, std::string name = "auto release") : ReleaseSpiritAction(ai, name) {}

        virtual bool Execute(Event& event) override
        {
            sLog.outDetail("Bot #%d %s:%d <%s> auto released", bot->GetGUIDLow(), bot->GetTeam() == ALLIANCE ? "A" : "H", bot->GetLevel(), bot->GetName());

            WorldPacket packet(CMSG_REPOP_REQUEST);
            packet << uint8(0);
            bot->GetSession()->HandleRepopRequestOpcode(packet);

            // add waiting for ress aura
            if (bot->InBattleGround() && !ai->HasAura(2584, bot))
            {
                // cast Waiting for Resurrect
                bot->CastSpell(bot, 2584, TRIGGERED_OLD_TRIGGERED);
            }

            sPlayerbotAIConfig.logEvent(ai, "AutoReleaseSpiritAction");

            return true;
        }

        virtual bool isUseful() override
        {
            if (!sServerFacade.UnitIsDead(bot))
                return false;

            if (bot->GetCorpse())
                return false;

#ifndef MANGOSBOT_ZERO
            if (bot->InArena())
                return false;
#endif

            if (bot->InBattleGround())
                return !bot->GetCorpse() || !bot->HasFlag(PLAYER_FLAGS, PLAYER_FLAGS_GHOST);

            if (bot->HasFlag(PLAYER_FLAGS, PLAYER_FLAGS_GHOST))
                return false;

            if (bot->GetGroup() && bot->GetMap() && (bot->GetMap()->IsDungeon() || bot->GetMap()->IsRaid()))
            {
                if (ai->HasActivePlayerMaster())
                {
                    Player* master = ai->GetGroupMaster();
                    if (master && (master->GetMapId() != bot->GetMapId() || master->HasFlag(PLAYER_FLAGS, PLAYER_FLAGS_GHOST)))
                        return true;
                }

                time_t now = time(0);
                uint32 currentDeathCount = AI_VALUE(uint32, "death count");
                if (!deadSince || (now - lastCheckTime) > 10 || trackedDeathCount != currentDeathCount)
                {
                    deadSince = now;
                    trackedDeathCount = currentDeathCount;
                }
                lastCheckTime = now;

                InstanceData* inst = bot->GetMap()->GetInstanceData();
                if (inst && inst->IsEncounterInProgress())
                    return false;

                uint32 aliveInInstance = 0;
                uint32 aliveInCombat = 0;
                uint32 aliveRezzer = 0;
                bool pendingSelfRes = false;

                for (GroupReference* ref = bot->GetGroup()->GetFirstMember(); ref; ref = ref->next())
                {
                    Player* member = ref->getSource();
                    if (!member || !member->IsInWorld() || member->GetMapId() != bot->GetMapId())
                        continue;

                    if (sServerFacade.IsAlive(member))
                    {
                        ++aliveInInstance;
                        if (member->IsInCombat())
                            ++aliveInCombat;

                        uint8 cls = member->getClass();
                        if ((cls == CLASS_PRIEST && member->GetLevel() >= 10) ||
                            ((cls == CLASS_PALADIN || cls == CLASS_SHAMAN) && member->GetLevel() >= 12))
                        {
                            ++aliveRezzer;
                        }
                    }
                    else if (!member->HasFlag(PLAYER_FLAGS, PLAYER_FLAGS_GHOST) && member->GetUInt32Value(PLAYER_SELF_RES_SPELL))
                    {
                        pendingSelfRes = true;
                    }
                }

                if (aliveInInstance > 0)
                {
                    if (aliveInCombat > 0)
                        return false;

                    if (aliveRezzer == 0 && (now - deadSince) >= 20)
                        return true;

                    if ((now - deadSince) >= 180)
                        return true;

                    return false;
                }

                if (pendingSelfRes && (now - deadSince) < 20)
                    return false;

                return true;
            }

            if (!bot->GetGroup())
                return true;

            if (!ai->GetGroupMaster())
                return true;

            if (ai->GetGroupMaster() == bot)
                return true;

            if (!ai->HasActivePlayerMaster())
                return true;

            if (sServerFacade.UnitIsDead(ai->GetGroupMaster()))
                return true;

            if (sServerFacade.IsDistanceGreaterThan(AI_VALUE2(float, "distance", "master target"), sPlayerbotAIConfig.sightDistance))
                return true;

            return false;
        }

    private:
        time_t deadSince = 0;
        time_t lastCheckTime = 0;
        uint32 trackedDeathCount = 0;
    };

    class RepopAction : public SpiritHealerAction 
    {
    public:
        RepopAction(PlayerbotAI* ai, std::string name = "repop") : SpiritHealerAction(ai, name) {}

    public:
        virtual bool Execute(Event& event) override
        {
            Player* requester = event.getOwner() ? event.getOwner() : GetMaster();

            sLog.outDetail("Repop bot #%d %s:%d <%s>", bot->GetGUIDLow(), bot->GetTeam() == ALLIANCE ? "A" : "H", bot->GetLevel(), bot->GetName());

            uint32 const priorDeaths = AI_VALUE(uint32, "death count");
            SET_AI_VALUE(uint32, "death count", 0);

            if (bot->IsDead())
            {
                bot->ResurrectPlayer(1.0f, false);
                bot->SpawnCorpseBones();
                bot->SaveToDB();
            }

            bool const keepDungeonGroup = sPlayerbotAIConfig.capitalDungeonLfmEnabled &&
                priorDeaths <= 8 &&
                sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().HasActiveDungeonCommitment(bot);

            bool const keepRaidGroup = sPlayerbotAIConfig.capitalRaidLfmEnabled &&
                priorDeaths <= 12 &&
                sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(bot);

            bool leaveGroup = !ai->HasRealPlayerMaster() && bot->GetGroup() && !keepDungeonGroup && !keepRaidGroup;
            if (leaveGroup)
                sLog.outDetail("Repop: Removing bot #%d %s:%d <%s> from group", bot->GetGUIDLow(), bot->GetTeam() == ALLIANCE ? "A" : "H", bot->GetLevel(), bot->GetName());

            RESET_AI_VALUE(ObjectGuid, "old target");
            RESET_AI_VALUE(ObjectGuid, "current target");
            RESET_AI_VALUE(ObjectGuid, "pull target");
            RESET_AI_VALUE(bool, "combat::self target");
            RESET_AI_VALUE(WorldPosition, "current position");

            bot->SetSelectionGuid(ObjectGuid());
            ai->TellPlayer(requester, BOT_TEXT("hello"), PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, false);

            TravelTarget* travelTarget = AI_VALUE(TravelTarget*, "travel target");
            sTravelMgr.SetNullTravelTarget(travelTarget);
            travelTarget->SetStatus(TravelStatus::TRAVEL_STATUS_EXPIRED);
            travelTarget->SetExpireIn(1000);

            uint32 mapId = 0;
            float x = 0.0f, y = 0.0f, z = 0.0f, o = 0.0f;
            bool heartBeat = true;

            float homeX = 0.0f, homeY = 0.0f, homeZ = 0.0f;
            uint32 homeMap = 0;
            bot->GetHomebindLocation(homeX, homeY, homeZ, homeMap);

            WorldSafeLocsEntry const* closestGrave = (!sPlayerbotAIConfig.enableRandomTeleports && bot->GetLevel() >= 10 && bot->GetMap() && !bot->GetMap()->Instanceable())
                ? bot->GetMap()->GetGraveyardManager().GetClosestGraveYard(bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ(), bot->GetMapId(), bot->GetTeam())
                : nullptr;

            if (closestGrave && sPlayerbotAIConfig.avoidOppositeFactionHomeZones)
            {
                bool const urgentBrokenInEnemyHome = sPlayerbotAIConfig.livingEconomyOverhaul &&
                    !ai->HasRealPlayerMaster() &&
                    !AI_VALUE(bool, "can fight equal");
                uint32 const botParentZoneId = sTerrainMgr.GetZoneId(bot->GetMapId(), bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ());
                if (TravelMgr::IsOppositeFactionHomeZone(WorldPosition(bot), bot->GetTeam()) ||
                    (urgentBrokenInEnemyHome && botParentZoneId && TravelMgr::IsOppositeFactionHomeZone(botParentZoneId, bot->GetTeam())))
                {
                    closestGrave = nullptr;
                }
                else
                {
                    uint32 const graveZoneId = sTerrainMgr.GetZoneId(closestGrave->map_id, closestGrave->x, closestGrave->y, closestGrave->z);
                    int32 const graveLevel = graveZoneId ? sTravelMgr.GetAreaLevel(graveZoneId) : 0;
                    if (TravelMgr::IsOppositeFactionHomeZone(graveZoneId, bot->GetTeam()) ||
                        (graveLevel > 0 && static_cast<int32>(bot->GetLevel()) + 5 < graveLevel))
                    {
                        closestGrave = nullptr;
                    }
                }
            }

            if (closestGrave)
            {
                sLog.outDetail("Repop: Teleporting bot #%d %s:%d <%s> to closest graveyard", bot->GetGUIDLow(), bot->GetTeam() == ALLIANCE ? "A" : "H", bot->GetLevel(), bot->GetName());
                mapId = closestGrave->map_id;
                x = closestGrave->x;
                y = closestGrave->y;
                z = closestGrave->z;
                o = bot->GetOrientation();
                heartBeat = bot->isRealPlayer();
            }
            else if (!sPlayerbotAIConfig.enableRandomTeleports && bot->GetLevel() >= 10 && sMapStore.LookupEntry(homeMap) && (homeX != 0.0f || homeY != 0.0f))
            {
                sLog.outDetail("Repop: Teleporting bot #%d %s:%d <%s> to homebind", bot->GetGUIDLow(), bot->GetTeam() == ALLIANCE ? "A" : "H", bot->GetLevel(), bot->GetName());
                mapId = homeMap;
                x = homeX;
                y = homeY;
                z = homeZ;
                o = bot->GetOrientation();
            }
            else if (PlayerInfo const* defaultPlayerInfo = sObjectMgr.GetPlayerInfo(bot->getRace(), bot->getClass()))
            {
                sLog.outDetail("Repop: Teleporting bot #%d %s:%d <%s> to spawn", bot->GetGUIDLow(), bot->GetTeam() == ALLIANCE ? "A" : "H", bot->GetLevel(), bot->GetName());
                //teleport bot to spawn
                mapId = defaultPlayerInfo->mapId;
                x = defaultPlayerInfo->positionX;
                y = defaultPlayerInfo->positionY;
                z = defaultPlayerInfo->positionZ;
                o = defaultPlayerInfo->orientation;
                heartBeat = bot->isRealPlayer();
            }
            else
            {
                sLog.outDetail("Repop: Teleporting bot #%d %s:%d <%s> to homebind", bot->GetGUIDLow(), bot->GetTeam() == ALLIANCE ? "A" : "H", bot->GetLevel(), bot->GetName());
                //teleport bot to homebind
                mapId = homeMap;
                x = homeX;
                y = homeY;
                z = homeZ;
                o = bot->GetOrientation();
            }

            if (leaveGroup)
            {
                // The group is shared with players of other maps: the world thread takes
                // the bot out of it while the bot is in the world, then teleports it
                ai->RunInWorldThread([mapId, x, y, z, o, heartBeat](Player* bot)
                {
                    if (!bot->IsInWorld())
                        return;

                    if (Group* group = bot->GetGroup())
                        group->RemoveMember(bot->GetObjectGuid(), 0);

                    PlayerbotAI::TeleportSafe(bot, mapId, x, y, z, o);
                    if (heartBeat)
                        bot->SendHeartBeat();
                });
            }
            else
            {
                PlayerbotAI::TeleportSafe(bot, mapId, x, y, z, o);
                if (heartBeat)
                    bot->SendHeartBeat();
            }

            sPlayerbotAIConfig.logEvent(ai, "RepopAction");

            return true;
        }

        virtual bool isUseful() override
        {
            if (bot->InBattleGround())
                return false;

            if (ai->HasActivePlayerMaster())
                return false;

            return true;
        }
    };

    class SelfResurrectAction : public ChatCommandAction
    {
    public:
        SelfResurrectAction(PlayerbotAI* ai, std::string name = "self resurrect") : ChatCommandAction(ai, name) {}

    public:
        bool Execute(Event& event) override
        {
            WorldPacket packet(CMSG_SELF_RES);
            bot->GetSession()->HandleSelfResOpcode(packet);
            return true;
        }

        bool isPossible() override
        {
            return ai->IsStateActive(BotState::BOT_STATE_DEAD) && bot->GetUInt32Value(PLAYER_SELF_RES_SPELL);
        }

        bool isUseful() override
        {
            if (bot->GetGroup() && bot->GetMap() && (bot->GetMap()->IsDungeon() || bot->GetMap()->IsRaid()))
            {
                bool livingTank = false;
                bool anyMemberInCombat = false;

                for (GroupReference* ref = bot->GetGroup()->GetFirstMember(); ref; ref = ref->next())
                {
                    Player* member = ref->getSource();
                    if (!member || !member->IsInWorld() || member->GetMapId() != bot->GetMapId() || !sServerFacade.IsAlive(member))
                        continue;

                    if (PlayerbotAI::IsTank(member))
                        livingTank = true;

                    if (member->IsInCombat())
                        anyMemberInCombat = true;
                }

                // If a tank is still alive in the instance, pop Soulstone/Ankh immediately to recover the pull.
                if (livingTank)
                    return true;

                // Tank is dead: wait out the wipe before using Soulstone/Ankh so we don't die instantly on spawn.
                if (anyMemberInCombat)
                    return false;

                InstanceData* inst = bot->GetMap()->GetInstanceData();
                if (inst && inst->IsEncounterInProgress())
                    return false;

                std::list<ObjectGuid> possibleTargets = AI_VALUE(std::list<ObjectGuid>, "possible attack targets");
                for (const ObjectGuid& guid : possibleTargets)
                {
                    Unit* unit = ai->GetUnit(guid);
                    if (unit && unit->IsInCombat() && sServerFacade.IsAlive(unit) &&
                        !sServerFacade.IsFriendlyTo(unit, bot) &&
                        sServerFacade.IsDistanceLessOrEqualThan(sServerFacade.GetDistance2d(bot, unit), 35.0f))
                    {
                        return false;
                    }
                }
            }

            return true;
        }
    };
}
