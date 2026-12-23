#include "player.h"
#include "config.h"
#include "unit.h"
#include "talents.h"
#include "state.h"
#include "mirror_image.h"
#include "water_elemental.h"
#include "valkyr_protector.h"
#include "valkyr_guardian.h"

#include <algorithm>
#include <string>
#include <exception>

namespace unit
{

Player::Player(const Config& _config, const Stats& _stats, const Talents& _talents, const Glyphs& _glyphs)
    : Unit(_config, _stats), talents(_talents), glyphs(_glyphs)
{
    base_mana = 933;
    base_health = 1370;
    name = "Player";
    id = 1;
    used_timings.resize(_config.timings.size());
}

void Player::reset()
{
    Unit::reset();
    combustion = 0;
    fingers_of_frost = 0;
    heating_up = false;
    heating_up_crits = 0;
    heating_up_hits = 0;
    heating_up_stacks = 0;
    t_flamestrike = -20;
    t_flamestrike_dr = -20;
    t_scorch = -60;
    t_brain_freeze = 0;
    t_incanters_absorption = 0;
    t_pushing_the_limit = -20;
    t_mana_spent = 0;
    t_slammer = -20;
    t_revelation_wave = -1;
    revelation_wave_spell = 0;
    revelation_wave_tick = -1;
    t_fingers_wave = -1;
    fingers_wave_tick = -1;
    fire_ward = 0;
    frost_ward = 0;
    ice_barrier_absorb = 0;
    mana_shield = 0;
    mana_agate = 1;
    mana_citrine = 1;
    mana_jade = 1;
    mana_ruby = 1;
    // mana_sapphire = 3;
    ab_streak = 0;
    arcane_wrath_casts = 0;
    arcane_missiles_casts = 0;
    ab_spell_power = 0;
    ab_sp_stacks = 0;
    ice_lance_empowered = false;
    used_dark_rune = false;
    black_magic = false;
    has_pre_cast = false;
    has_pre_pom = false;
    pending_ptl = false;
    crit_suppression = true;

    if (config.rot_black_magic)
        swapWeapons();

    std::fill(used_timings.begin(), used_timings.end(), false);
}

Faction Player::faction() const
{
    if (race == RACE_GNOME || race == RACE_HUMAN || race == RACE_DRAENEI || race == RACE_SKYBORNE)
        return FACTION_ALLIANCE;
    return FACTION_HORDE;
}

bool Player::hasTrinket(Trinket trinket) const
{
    return config.trinket1 == trinket || config.trinket2 == trinket;
}

bool Player::hasTrinkets(Trinket trinket1, Trinket trinket2) const
{
    return hasTrinket(trinket1) || hasTrinket(trinket2);
}

void Player::applyMana(const State& state, double _mana)
{
    Unit::applyMana(state, _mana);

    if (_mana < 0)
        t_mana_spent = state.t;
}

double Player::manaPerSecond(const State& state) const
{
    double mps = staticManaPerSecond();
    double spi = spiritManaPerSecond();

    if (config.mana_replenishment)
        mps += maxMana() * 0.01 / 5.0;

    double while_casting = 0;
    if (hasBuff(buff::INNERVATE) || t_mana_spent + 5 <= state.t)
        while_casting = 1;
    if (talents.arcane_meditation) {
        if (talents.arcane_meditation == 1)
            while_casting += 0.17;
        else if (talents.arcane_meditation == 2)
            while_casting += 0.33;
        else if (talents.arcane_meditation == 3)
            while_casting += 0.5;
    }
    if (talents.pyromaniac) {
        if (talents.pyromaniac == 1)
            while_casting += 0.17;
        else if (talents.pyromaniac == 2)
            while_casting += 0.33;
        else if (talents.pyromaniac == 3)
            while_casting += 0.5;
    }
    if (config.mage_armor) {
        while_casting += 0.5;
        if (glyphs.mage_armor)
            while_casting += 0.2;
        if (config.t9_2set)
            while_casting += 0.1;
    }

    mps += std::min(1.0, while_casting) * spi;

    if (hasBuff(buff::READ_LEY_LINE))
        mps *= 1.5;

    return mps;
}

double Player::maxMana() const
{
    double mana = Unit::maxMana();
    
    if (config.meta_gem == META_BEAMING_EARTHSIEGE)
        mana *= 1.02;
    if (race == RACE_GNOME)
        mana *= 1.05;

    mana += stats.bonus_mana;

    return mana;
}

double Player::baseCastTime(std::shared_ptr<spell::Spell> spell) const
{
    double t = Unit::baseCastTime(spell);

    if ((spell->id == spell::FROSTBOLT || spell->id == spell::FROST_BLAST) && talents.imp_frostbolt)
        t -= talents.imp_frostbolt * 0.1;
    if (spell->id == spell::FROSTBOLT && talents.empowered_frostbolt)
        t -= talents.empowered_frostbolt * 0.1;

    if ((spell->id == spell::FIREBALL || spell->id == spell::FIREBALL_R1 || spell->id == spell::FROSTFIRE_BOLT || spell->id == spell::ARCANE_WRATH) && talents.imp_fireball) {
        int ranks = talents.imp_fireball > 5 ? 5 : talents.imp_fireball;
        t -= ranks * 0.1;
    }

    if (spell->id == spell::FIREBALL && glyphs.fireball)
        t -= 0.15;

    if (spell->id == spell::ARCANE_MISSILES && hasBuff(buff::MISSILE_BARRAGE))
        t -= 2.5;

    if (spell->id == spell::PYROBLAST && hasBuff(buff::HEATING_UP))
        t *= (1.0 - 0.25 * heating_up_stacks);
    
    if (spell->id == spell::FLAMESTRIKE && hasBuff(buff::FIRESTARTER))
        t = 0;
    if ((spell->id == spell::FIREBALL || spell->id == spell::FROSTFIRE_BOLT) && hasBuff(buff::BRAIN_FREEZE))
        t = 0;
    if (hasBuff(buff::PRESENCE_OF_MIND) && !spell->channeling)
        t = 0;

    return t;
}

double Player::castHaste() const
{
    double haste = 1.0 / Unit::castHaste();

    if (talents.netherwind_presence)
        haste *= 1 + talents.netherwind_presence * 0.02;

    if (hasBuff(buff::PUSHING_THE_LIMIT))
        haste *= 1.12;

    if (hasBuff(buff::HODIR_STARLIGHT))
        haste *= 1.5;

    return 1.0 / haste;
}

double Player::hitChance(std::shared_ptr<spell::Spell> spell, double dlevel) const
{
    double hit = Unit::hitChance(spell, dlevel);

    if (talents.precision) {
        int ranks = talents.precision > 3 ? 3 : talents.precision;
        hit += ranks * 2.0;
    }

    return hit;
}

double Player::critChance(std::shared_ptr<spell::Spell> spell) const
{
    double crit = Unit::critChance(spell);

    if (spell->proc)
        return crit;

    // Next non-periodic spell. A channel only gets it on the first tick.
    if (config.revelation && !spell->dot && hasBuff(buff::REVELATION)) {
        if (!spell->channeling || spell->tick <= 1)
            crit += 100.0;
    }

    if (talents.arcane_potency && hasBuff(buff::ARCANE_POTENCY))
        crit += talents.arcane_potency * 15.0;

    if (talents.incineration) {
        if (spell->id == spell::ARCANE_BLAST ||
            spell->id == spell::ICE_LANCE ||
            spell->id == spell::FIRE_BLAST ||
            spell->id == spell::SCORCH)
        {
            int ranks = talents.incineration > 5 ? 5 : talents.incineration;
            crit += ranks * 2.0;
        }
    }

    if (talents.world_in_flames) {
        if (spell->id == spell::ARCANE_EXPLOSION ||
            spell->id == spell::BLAST_WAVE ||
            spell->id == spell::DRAGONS_BREATH ||
            spell->id == spell::FLAMESTRIKE ||
            spell->id == spell::LIVING_BOMB_EXPLOSION ||
            spell->id == spell::PYROBLAST)
        {
            crit += talents.world_in_flames * 2.0;
        }
    }

    if (talents.critical_mass && (spell->school == SCHOOL_FIRE || spell->school == SCHOOL_FROSTFIRE)) {
        int ranks = talents.critical_mass > 3 ? 3 : talents.critical_mass;
        crit += ranks * 2.0;
    }

    if (spell->id == spell::FROSTFIRE_BOLT && glyphs.frostfire)
        crit += 2;

    if (hasBuff(buff::COMBUSTION) && (spell->school == SCHOOL_FIRE || spell->school == SCHOOL_FROSTFIRE))
        crit += buffStacks(buff::COMBUSTION) * 10.0;

    if (talents.shatter && isFrozen()) {
        crit += talents.shatter * 17;
        if (talents.shatter == 3)
            crit -= 1;
    }

    if (config.t9_4set) {
        if (spell->id == spell::ARCANE_BLAST ||
            spell->id == spell::ARCANE_MISSILES ||
            spell->id == spell::FIREBALL ||
            spell->id == spell::FROSTBOLT ||
            spell->id == spell::FROSTFIRE_BOLT)
        {
            crit += 5.0;
        }
    }

    return crit;
}

bool Player::canCrit(std::shared_ptr<spell::Spell> spell) const
{
    if (glyphs.living_bomb && spell->id == spell::LIVING_BOMB)
        return true;

    return Unit::canCrit(spell);
}

double Player::baseCritMultiplier(std::shared_ptr<spell::Spell> spell) const
{
    double base = 1;

    if (config.meta_gem == META_CHAOTIC_SKYFLARE)
        base *= 1.03;
    if (hasBuff(buff::HODIR_STORM_POWER))
        base *= 2.35;

    return base;
}

double Player::critMultiplierMod(std::shared_ptr<spell::Spell> spell) const
{
    double multi = Unit::critMultiplierMod(spell);

    if (spell->proc)
        return multi;

    if (talents.spell_power)
        multi += talents.spell_power * 0.25;
    if (talents.burnout)
        multi += talents.burnout * 0.1;
    if (config.t7_4set)
        multi += 0.05;

    if (spell->id == spell::ARCANE_MISSILES && glyphs.arcane_missiles)
        multi += 0.25;

    if ((spell->school == SCHOOL_FROST || spell->school == SCHOOL_FROSTFIRE) && talents.ice_shards) {
        if (talents.ice_shards == 5)
            multi += 1;
        else
            multi += talents.ice_shards * 0.2;
    }

    // 20% of the crit bonus per rank. Five ranks doubles the 50% bonus, same as Ice Shards.
    if (spell->school == SCHOOL_ARCANE && talents.arcane_mind)
        multi += talents.arcane_mind * 0.2;

    //if (hasBuff(buff::COMBUSTION) && (spell->school == SCHOOL_FIRE || spell->school == SCHOOL_FROSTFIRE))
      //  multi += 0.5;

    return multi;
}

double Player::spellCoeffMod(std::shared_ptr<spell::Spell> spell) const
{
    double coeff = Unit::spellCoeffMod(spell);

    if (talents.arcane_empowerment) {
        if (spell->id == spell::ARCANE_MISSILES)
            coeff += talents.arcane_empowerment * 0.15;
        if (spell->id == spell::ARCANE_BLAST)
            coeff += talents.arcane_empowerment * 0.03;
    }

    if (talents.empowered_fire) {
        if (spell->id == spell::FIREBALL ||
            spell->id == spell::FROSTFIRE_BOLT ||
            spell->id == spell::PYROBLAST_DOT ||
            spell->id == spell::PYROBLAST)
        {
            coeff += talents.empowered_fire * 0.05;
        }
    }

    if (talents.empowered_frostbolt && (spell->id == spell::FROSTBOLT || spell->id == spell::FROST_BLAST))
        coeff += talents.empowered_frostbolt * 0.05;

    return coeff;
}

double Player::buffDmgMultiplier(std::shared_ptr<spell::Spell> spell, const State& state) const
{
    double multi = Unit::buffDmgMultiplier(spell, state);
    double additive = 1;

    if (config.icc_buff)
        multi *= 1 + config.icc_buff * 0.01;
    if (talents.arcane_instability)
        multi *= 1 + talents.arcane_instability * 0.01;
    if (talents.playing_with_fire)
        multi *= 1 + talents.playing_with_fire * 0.01;
    if (hasBuff(buff::ICE_BARRIER) && (spell->school == SCHOOL_FROST || spell->school == SCHOOL_FROSTFIRE)) {
        double bonus = 0.15;
        if (ice_barrier_absorb > 0)
            bonus += 0.05;
        multi *= 1.0 + bonus;
    }
    if (talents.arctic_winds && (spell->school == SCHOOL_FROST || spell->school == SCHOOL_FROSTFIRE))
        multi *= 1 + talents.arctic_winds * 0.01;
    if (spell->id == spell::CONE_OF_COLD && talents.imp_cone_of_cold) {
        // Ranks are 12%, 23%, and 35%.
        double bonus = 0.35;
        if (talents.imp_cone_of_cold == 1)
            bonus = 0.12;
        else if (talents.imp_cone_of_cold == 2)
            bonus = 0.23;
        multi *= 1.0 + bonus;
    }
    if (hasBuff(buff::QUAD_CORE))
        multi *= 1.18;
    if (config.udc_2set)
        multi *= 1.01;
    if (config.udc_3set)
        multi *= 1.02;
    if (config.udc_4set)
        multi *= 1.03;
    if (config.cudc_3set)
        multi *= 1.02;

    if (hasBuff(buff::IRON_COUNCIL_SHIELD_OF_RUNES))
        multi *= 1.5;

    if (spell->proc)
        return multi;

    if (hasBuff(buff::EUREKA))
        multi *= 1.1;

    if (talents.torment_of_the_weak) {
        if (spell->id == spell::FROSTBOLT ||
            spell->id == spell::FIREBALL ||
            spell->id == spell::FIREBALL_DOT ||
            spell->id == spell::FROSTFIRE_BOLT ||
            spell->id == spell::FROSTFIRE_BOLT_DOT ||
            spell->id == spell::PYROBLAST ||
            spell->id == spell::PYROBLAST_DOT ||
            spell->id == spell::ARCANE_MISSILES ||
            spell->id == spell::ARCANE_BLAST ||
            spell->id == spell::ARCANE_BARRAGE)
        {
            multi *= 1 + (0.04 * talents.torment_of_the_weak);
        }
    }

    // Below 35% - We'll estimate that to last 35% of duration
    // Living Bomb dot is not affected by Molten Fury for some reason
    if (talents.molten_fury && state.hpRemain() <= 35.0 && spell->id != spell::LIVING_BOMB)
        multi *= 1 + (talents.molten_fury * 0.06);

    if (config.t5_2set && spell->id == spell::ARCANE_BLAST)
        multi *= 1.05;

    // "300% increased damage" to Frozen targets is a 4x hit, including spell power.
    if (spell->id == spell::ICE_LANCE && isFrozen())
        multi *= 4;

    // Additive category
    additive = 1;

    if (spell->id == spell::SCORCH && glyphs.scorch)
        additive += 0.2;
    if (spell->id == spell::FROSTFIRE_BOLT && glyphs.frostfire)
        additive += 0.02;
    if (config.t6_4set && (spell->id == spell::FIREBALL || spell->id == spell::FROSTBOLT || spell->id == spell::ARCANE_MISSILES))
        additive += 0.05;
    if (hasBuff(buff::ARCANE_POWER))
        additive += 0.3;

    if (talents.spell_impact) {
        if (spell->id == spell::ARCANE_BLAST ||
            spell->id == spell::ARCANE_EXPLOSION ||
            spell->id == spell::BLAST_WAVE ||
            spell->id == spell::CONE_OF_COLD ||
            spell->id == spell::FIREBALL ||
            spell->id == spell::FIREBALL_DOT ||
            spell->id == spell::FIRE_BLAST ||
            spell->id == spell::ICE_LANCE ||
            spell->id == spell::SCORCH)
        {
            additive += talents.spell_impact * 0.02;
        }
    }

    multi *= additive;

    // Additive category
    additive = 1;

    if (spell->id == spell::FROSTBOLT && glyphs.frostbolt)
        additive += 0.05;

    if (talents.chilled_to_the_bone) {
        if (spell->id == spell::FROSTBOLT ||
            spell->id == spell::FROSTFIRE_BOLT ||
            spell->id == spell::FROSTFIRE_BOLT_DOT ||
            spell->id == spell::ICE_LANCE)
        {
            additive += talents.chilled_to_the_bone * 0.01;
        }
    }

    multi *= additive;

    return multi;
}

double Player::firePowerMultiplier(std::shared_ptr<spell::Spell> spell, std::shared_ptr<target::Target> target, double t) const
{
    if (!talents.fire_power || !target)
        return 1;
    if (spell->school != SCHOOL_FIRE && spell->school != SCHOOL_FROSTFIRE)
        return 1;

    int effects = 0;
    if (target->hasDebuff(debuff::IMPROVED_SCORCH))
        effects++;
    if (t < target->t_ignite + 4.0)
        effects++;
    if (t < target->t_fireball + 8.0)
        effects++;
    if (t < target->t_pyro_dot + 12.0)
        effects++;

    double bonus = talents.fire_power * 0.01 * effects;
    if (bonus > 0.12)
        bonus = 0.12;
    return 1.0 + bonus;
}

double Player::baseManaCost(std::shared_ptr<spell::Spell> spell) const
{
    double cost = Unit::baseManaCost(spell);

    if (hasTrinket(TRINKET_SPARK_HOPE)) {
        cost -= 44;
        if (cost < 0)
            cost = 0;
    }

    return cost;
}

double Player::manaCostMultiplier(std::shared_ptr<spell::Spell> spell) const
{
    double multi = Unit::manaCostMultiplier(spell);

    if (hasBuff(buff::CLEARCAST))
        return 0;

    if (spell->id == spell::FLAMESTRIKE && hasBuff(buff::FIRESTARTER))
        return 0;

    if (spell->id == spell::ARCANE_MISSILES && hasBuff(buff::MISSILE_BARRAGE))
        return 0;

    if (talents.frost_channeling) {
        if (talents.frost_channeling == 1)
            multi*= 0.96;
        else if (talents.frost_channeling == 2)
            multi*= 0.93;
        else if (talents.frost_channeling == 3)
            multi*= 0.9;
    }

    if (hasBuff(buff::EUREKA))
        multi *= 0.9;

    return multi;
}

double Player::manaCostMod(std::shared_ptr<spell::Spell> spell, double mana_cost) const
{
    double mod = Unit::manaCostMod(spell, mana_cost);

    if (hasBuff(buff::ARCANE_POWER))
        mod+= 0.3 * mana_cost;

    if (spell->id == spell::ARCANE_BLAST) {
        double multi = 1.0 * buffStacks(buff::ARCANE_BLAST);
        if (config.t5_2set)
            multi += 0.05;
        mod+= ceil(mana_cost * multi - 0.5);
    }

    return mod;
}

double Player::getSpellPower(School school) const
{
    double sp = Unit::getSpellPower(school);

    if (hasBuff(buff::FLAME_CAP) && (school == SCHOOL_FIRE || school == SCHOOL_FROSTFIRE))
        sp += 80.0;

    sp += ab_spell_power;

    // Gear and consumes only. Proc, raid, and Arcane Blast spell power stay out.
    if (hasBuff(buff::BLOOD_FURY))
        sp += stats.spell_power * 0.1;

    return sp;
}

bool Player::shouldConsumeClearcast(std::shared_ptr<spell::Spell> spell) const
{
    if (spell->is_trigger || spell->tick)
        return false;

    if (spell->id == spell::ARCANE_MISSILES && hasBuff(buff::MISSILE_BARRAGE))
        return false;

    return true;
}

double Player::cooldownMod(const cooldown::Cooldown& cooldown) const
{
    if (cooldown.id == cooldown::ARCANE_POWER && cooldown.duration == 1.5)
        return 0;

    double mod = Unit::cooldownMod(cooldown);

    if (talents.arcane_floes) {
        if (cooldown.id == cooldown::PRESENCE_OF_MIND || cooldown.id == cooldown::ARCANE_POWER)
            mod -= cooldown.duration * 0.15 * talents.arcane_floes;
        if (cooldown.id == cooldown::EVOCATION)
            mod -= 60 * talents.arcane_floes;
    }

    if (talents.ice_floes) {
        if (cooldown.id == cooldown::CONE_OF_COLD || cooldown.id == cooldown::ICY_VEINS) {
            if (talents.ice_floes == 1)
                mod -= cooldown.duration * 0.07;
            else if (talents.ice_floes == 2)
                mod -= cooldown.duration * 0.14;
            else if (talents.ice_floes == 3)
                mod -= cooldown.duration * 0.2;
        }
    }

    if (cooldown.id == cooldown::WATER_ELEMENTAL && glyphs.water_elemental)
        mod -= 30;

    if (talents.cold_as_ice) {
        if (cooldown.id == cooldown::COLD_SNAP || cooldown.id == cooldown::WATER_ELEMENTAL)
            mod *= 1.0 - talents.cold_as_ice * 0.1;
    }

    if (cooldown.id == cooldown::EVOCATION && config.t3_2set)
        mod -= 60;

    return mod;
}

bool Player::isFrozen() const
{
    return hasBuff(buff::FINGERS_OF_FROST) || hasBuff(buff::GHOST_FINGERS);
}

bool Player::hasChillEffect(std::shared_ptr<spell::Spell> spell) const
{
    // Fingers of frost still seem to proc even with the glyph? unconfirmed
    // if (spell->id == spell::FROSTBOLT)
        // return !glyphs.frostbolt;
    if (spell->id == spell::CONE_OF_COLD || spell->id == spell::FROSTFIRE_BOLT || spell->id == spell::FROSTBOLT || spell->id == spell::FROST_BLAST)
        return true;

    return false;
}

double Player::frostboltCastTime() const
{
    // Rank 10 is the current max. Talent reductions apply; haste does not.
    double t = 3.0;
    if (talents.imp_frostbolt)
        t -= talents.imp_frostbolt * 0.1;
    if (talents.empowered_frostbolt)
        t -= talents.empowered_frostbolt * 0.1;
    return t;
}

void Player::swapWeapons()
{
    black_magic = !black_magic;

    if (config.rot_black_magic_ench != ENCHANT_NONE) {
        Stats ench_stats;
        if (config.rot_black_magic_ench == ENCHANT_WEAPON_GREATER_SPELLPOWER) {
            ench_stats.spell_power = 63;
        }
        else if (config.rot_black_magic_ench == ENCHANT_WEAPON_MIGHTY_SPELLPOWER) {
            ench_stats.spell_power = 81;
        }

        // Buff stats are reset every sim
        if (black_magic)
            removeBuffStats(ench_stats);
        else
            addBuffStats(ench_stats);
    }
}

static double frostShieldMod(int ranks)
{
    if (ranks < 0)
        ranks = 0;
    if (ranks > 2)
        ranks = 2;
    return 1.0 + ranks * 0.10;
}

std::vector<action::Action> Player::onBuffGain(const State& state, std::shared_ptr<buff::Buff> buff)
{
    auto actions = Unit::onBuffGain(state, buff);

    if (buff->id == buff::FIRE_WARD) {
        fire_ward = 1950.0 + getSpellPower(SCHOOL_FIRE) * 0.8053 * config.icc_buff;
    }
    else if (buff->id == buff::FROST_WARD) {
        // Level 60 rank 5. Rank 1 is 178, plus 10% of Frost spell power.
        frost_ward = (1004.0 + getSpellPower(SCHOOL_FROST) * 0.10) * frostShieldMod(talents.frost_warding);
    }
    else if (buff->id == buff::ICE_BARRIER) {
        // Level 60 rank 4. Rank 1 is 493. Frost Warding adds 10% or 20%.
        ice_barrier_absorb = 892.0 * frostShieldMod(talents.frost_warding);
    }
    else if (buff->id == buff::MANA_SHIELD) {
        mana_shield = 1330.0 + getSpellPower(SCHOOL_ARCANE) * 0.8053 * config.icc_buff;
    }
    else if ((buff->id == buff::CLEARCAST || buff->id == buff::PRESENCE_OF_MIND) && talents.arcane_potency) {
        actions.push_back(buffAction<buff::ArcanePotency>());
    }
    // else if (buff->id == buff::HYPERSPEED_ACCELERATION) {
        // actions.push_back(cooldownAction(make_shared<cooldown::TrinketShared>(buff->duration)));
    // }
    else if (buff->id == buff::ARCANE_BLAST) {
        ab_streak++;
        int stacks = buffStacks(buff::ARCANE_BLAST);
        if (stacks > ab_sp_stacks) {
            ab_spell_power += 0.12 * getIntellect() * (stacks - ab_sp_stacks);
            ab_sp_stacks = stacks;
        }
    }
    else if (buff->id == buff::BRAIN_FREEZE) {
        t_brain_freeze = state.t;
    }
    else if (buff->id == buff::HEATING_UP) {
        auto heating = buffs.find(buff::HEATING_UP);
        if (heating != buffs.end())
            heating->second->t_refreshed = state.t;
    }
    else if (buff->id == buff::INCANTERS_ABSORPTION) {
        t_incanters_absorption = state.t;
    }
    else if (buff->id == buff::PUSHING_THE_LIMIT) {
        t_pushing_the_limit = state.t;
    }
    else if (buff->id == buff::NEVERMELTING_ICE_CRYSTAL) {
        actions.push_back(buffAction<buff::DeadlyPrecision>());
    }

    return actions;
}

std::vector<action::Action> Player::onBuffExpire(const State& state, std::shared_ptr<buff::Buff> buff)
{
    std::vector<action::Action> actions = Unit::onBuffExpire(state, buff);

    if (buff->id == buff::VOLATILE_POWER_HC)
        actions.push_back(buffExpireAction<buff::VolatilityHc>());
    if (buff->id == buff::VOLATILE_POWER_NM)
        actions.push_back(buffExpireAction<buff::VolatilityNm>());
    if (buff->id == buff::NEVERMELTING_ICE_CRYSTAL)
        actions.push_back(buffExpireAction<buff::DeadlyPrecision>());
    if (buff->id == buff::FIRE_WARD)
        fire_ward = 0;
    if (buff->id == buff::FROST_WARD)
        frost_ward = 0;
    if (buff->id == buff::ICE_BARRIER)
        ice_barrier_absorb = 0;
    if (buff->id == buff::ARCANE_BLAST) {
        ab_streak = 0;
        ab_spell_power = 0;
        ab_sp_stacks = 0;
    }
    if (buff->id == buff::BRAIN_FREEZE)
        actions.push_back(cooldownAction<cooldown::BrainFreeze>());
    if (buff->id == buff::HEATING_UP)
        heating_up_stacks = 0;

    return actions;
}

std::vector<action::Action> Player::onCastStartProc(const State& state, std::shared_ptr<spell::Spell> spell, std::shared_ptr<target::Target> target)
{
    auto actions = Unit::onCastStartProc(state, spell, target);

    if (config.t10_2set) {
        if (spell->id == spell::PYROBLAST && hasBuff(buff::HEATING_UP))
            actions.push_back(buffAction<buff::PushingTheLimit>());
        else if ((spell->id == spell::FROSTFIRE_BOLT || spell->id == spell::FIREBALL) && hasBuff(buff::BRAIN_FREEZE) && spell->actual_cast_time == 0)
            actions.push_back(buffAction<buff::PushingTheLimit>());
    }

    return actions;
}

std::vector<action::Action> Player::onCastSuccessProc(const State& state, std::shared_ptr<spell::Spell> spell, std::shared_ptr<target::Target> target)
{
    auto actions = Unit::onCastSuccessProc(state, spell, target);

    if (spell->id == spell::MANA_GEM)
        return useManaGem();

    if (spell->id == spell::SAPPER_CHARGE)
        return actions;

    bool is_harmful = spell->max_dmg > 0;

    // Cooldowns
    if (spell->id == spell::FIRE_BLAST || spell->id == spell::ICE_LANCE) {
        // Fire Blast and Ice Lance share a cooldown. The spell just cast sets the length for both.
        auto fire_blast = std::make_shared<cooldown::FireBlast>(talents.imp_fire_blast);
        auto ice_lance = std::make_shared<cooldown::IceLance>();
        if (spell->id == spell::FIRE_BLAST)
            ice_lance->duration = fire_blast->duration;
        else
            fire_blast->duration = ice_lance->duration;
        actions.push_back(cooldownAction(fire_blast));
        actions.push_back(cooldownAction(ice_lance));
    }
    if (spell->id == spell::ARCANE_WRATH) {
        arcane_wrath_casts++;
        actions.push_back(cooldownAction<cooldown::ArcaneWrath>());
    }
    if (spell->id == spell::ARCANE_BARRAGE)
        actions.push_back(cooldownAction<cooldown::ArcaneBarrage>());
    if (spell->id == spell::BLAST_WAVE)
        actions.push_back(cooldownAction<cooldown::BlastWave>());
    if (spell->id == spell::CONE_OF_COLD)
        actions.push_back(cooldownAction<cooldown::ConeOfCold>());
    if (spell->id == spell::DRAGONS_BREATH)
        actions.push_back(cooldownAction<cooldown::DragonsBreath>());
    if (spell->id == spell::DEEP_FREEZE)
        actions.push_back(cooldownAction<cooldown::DeepFreeze>());
    if (spell->id == spell::MIRROR_IMAGE)
        actions.push_back(cooldownAction<cooldown::MirrorImage>());
    if (spell->id == spell::WATER_ELEMENTAL)
        actions.push_back(cooldownAction<cooldown::WaterElemental>());
    if (spell->id == spell::EVOCATION) {
        actions.push_back(cooldownAction<cooldown::Evocation>());
        actions.push_back(buffAction<buff::Evocation>(false, castHaste(), evocationTicks()));
    }
    if (spell->id == spell::COLD_SNAP) {
        actions.push_back(cooldownAction<cooldown::ColdSnap>());
        actions.push_back(cooldownExpireAction<cooldown::IcyVeins>());
        actions.push_back(cooldownExpireAction<cooldown::WaterElemental>());
        actions.push_back(cooldownExpireAction<cooldown::ConeOfCold>());
        actions.push_back(cooldownExpireAction<cooldown::DeepFreeze>());
        actions.push_back(cooldownExpireAction<cooldown::FrostWard>());
        actions.push_back(cooldownExpireAction<cooldown::IceBarrier>());
        actions.push_back(cooldownExpireAction<cooldown::IceLance>());
        actions.push_back(cooldownExpireAction<cooldown::FireBlast>());
    }
    if (spell->id == spell::FIRE_WARD) {
        actions.push_back(cooldownAction<cooldown::FireWard>());
        actions.push_back(buffAction<buff::FireWard>());
    }
    if (spell->id == spell::FROST_WARD) {
        actions.push_back(cooldownAction<cooldown::FrostWard>());
        actions.push_back(buffAction<buff::FrostWard>());
    }
    if (spell->id == spell::ICE_BARRIER) {
        actions.push_back(cooldownAction<cooldown::IceBarrier>());
        actions.push_back(buffAction<buff::IceBarrier>());
    }
    if (spell->id == spell::MANA_SHIELD) {
        actions.push_back(buffAction<buff::ManaShield>());
    }

    if (spell->id == spell::ARCANE_TORRENT) {
        actions.push_back(manaAction(maxMana()*0.06, "Arcane Torrent"));
        actions.push_back(cooldownAction<cooldown::ArcaneTorrent>());
    }

    if (hasBuff(buff::ARCANE_POTENCY) && !spell->channeling)
        actions.push_back(buffExpireAction<buff::ArcanePotency>());

    if (spell->id == spell::LIVING_BOMB)
        target->t_living_bomb = state.t;
    if (spell->id == spell::SCORCH)
        t_scorch = state.t;
    if (spell->id == spell::FLAMESTRIKE) {
        t_flamestrike = state.t;
        actions.push_back(spellAction<spell::FlamestrikeDot>());
    }

    if (hasBuff(buff::GHOST_FINGERS))
        actions.push_back(buffExpireAction<buff::GhostFingers>());

    bool presence = hasBuff(buff::PRESENCE_OF_MIND) && spell->cast_time && !spell->channeling;
    if (presence) {
        actions.push_back(buffExpireAction<buff::PresenceOfMind>());
        actions.push_back(cooldownAction<cooldown::ArcanePower>(1.5));
    }

    if (hasBuff(buff::CLEARCAST) && shouldConsumeClearcast(spell))
        actions.push_back(buffExpireAction<buff::Clearcast>());

    if (spell->id == spell::ARCANE_BLAST)
        actions.push_back(buffAction<buff::ArcaneBlast>());

    if (hasBuff(buff::BRAIN_FREEZE) && spell->actual_cast_time == 0 && (spell->id == spell::FROSTFIRE_BOLT || spell->id == spell::FIREBALL)) {
        // 20% chance - Sorta confirmed from elitist jerks
        if (!config.t8_4set || random<int>(0, 4) != 0) {
            actions.push_back(buffExpireAction<buff::BrainFreeze>());
        }
    }

    if (spell->id == spell::ARCANE_MISSILES && hasBuff(buff::MISSILE_BARRAGE)) {
        arcane_missiles_casts++;
        actions.push_back(buffExpireAction<buff::MissileBarrage>());
        if (config.t10_2set)
            pending_ptl = true;
    }
    if (spell->id == spell::ICE_LANCE)
        ice_lance_empowered = isFrozen();

    if (spell->id == spell::PYROBLAST && hasBuff(buff::HEATING_UP) && !presence) {
        // Consume every Heating Up stack. A second Pyroblast should not keep stacks minus 1.
        if (!config.t8_4set || random<int>(0, 4) != 0) {
            heating_up_stacks = 0;
            actions.push_back(buffExpireAction<buff::HeatingUp>());
        }
    }

    if (spell->id == spell::PYROBLAST)
        target->t_pyroblast = state.t;

    if (talents.firestarter && (spell->id == spell::BLAST_WAVE || spell->id == spell::DRAGONS_BREATH))
        actions.push_back(buffAction<buff::Firestarter>());

    if (talents.fingers_of_frost && hasBuff(buff::FINGERS_OF_FROST) && is_harmful) {
        fingers_of_frost--;
        if (fingers_of_frost <= 0) {
            actions.push_back(buffExpireAction<buff::FingersOfFrost>());
            actions.push_back(buffAction<buff::GhostFingers>());
        }
    }

    if (talents.missile_barrage) {
        // 2 points: 40% from Arcane Blast, 20% from Arcane Wrath and the bolt spells.
        int chance = 0;
        if (spell->id == spell::ARCANE_BLAST)
            chance = talents.missile_barrage * 20;
        else if (spell->id == spell::ARCANE_WRATH ||
            spell->id == spell::FIREBALL ||
            spell->id == spell::FIREBALL_R1 ||
            spell->id == spell::FROSTBOLT ||
            spell->id == spell::FROSTFIRE_BOLT)
            chance = talents.missile_barrage * 10;

        if (chance > 0 && random<int>(0, 99) < chance)
            actions.push_back(buffAction<buff::MissileBarrage>());
    }

    /* if (spell->id == spell::MIRROR_IMAGE) {
        int images = 3;
        if (glyphs.mirror_image)
            images++;
        for (int i = 0; i < images; i++) {
            action::Action action;
            action.type = action::TYPE_UNIT;
            action.unit = std::make_shared<unit::MirrorImage>(config, stats);
            action.unit->name += " #" + std::to_string(i + 1);
            actions.push_back(std::move(action));
        }
        if (config.t10_4set)
            actions.push_back(buffAction<buff::QuadCore>());
    }

    if (spell->id == spell::WATER_ELEMENTAL) {
        action::Action action{ action::TYPE_UNIT };
        action.unit = std::make_shared<unit::WaterElemental>(config, stats);
        if (glyphs.eternal_water)
            action.unit->duration = 0;
        else if (talents.enduring_winter)
            action.unit->duration += talents.enduring_winter * 5.0;
        actions.push_back(std::move(action));
    }*/

    if (config.t8_2set && !hasCooldown(cooldown::PRAXIS)) {
        if (spell->id == spell::ARCANE_BLAST ||
            spell->id == spell::FIREBALL ||
            spell->id == spell::FROSTBOLT ||
            spell->id == spell::FROSTFIRE_BOLT)
        {
            if (random<int>(0, 3) == 0) {
                actions.push_back(buffCooldownAction<buff::Praxis, cooldown::Praxis>());
            }
        }
    }

    if (spell->can_proc) {
        for (auto& i : onCastOrTick(state, spell, target))
            actions.push_back(std::move(i));

        // 35% on spell cast, 45s ICD. Doubles current spirit for 10s.
        if (config.insight && !spell->proc && !hasCooldown(cooldown::INSIGHT) && random<int>(0, 99) < 35) {
            actions.push_back(buffAction<buff::Insight>(false, getSpirit()));
            actions.push_back(cooldownAction<cooldown::Insight>());
        }

        // Confirmed - on harmful cast
        if (hasTrinket(TRINKET_FLARE_HEAVENS) && !hasCooldown(cooldown::FLARE_HEAVENS) && is_harmful && random<int>(0, 9) == 0) {
            actions.push_back(buffCooldownAction<buff::FlareHeavens, cooldown::FlareHeavens>());
        }

        // Confirmed - on spell impact and channeled harmful spell cast
        // Does not proc on blizzard(aoe?) cast start (only am?)
        if ((config.black_magic || black_magic) && !hasCooldown(cooldown::BLACK_MAGIC) && spell->channeling && is_harmful && spell->id != spell::BLIZZARD && random<int>(0, 99) < 35) {
            actions.push_back(buffCooldownAction<buff::BlackMagic, cooldown::BlackMagic>());
        }

        // Unconfirmed - on spell cast ?
        if (config.darkglow_embroidery && !hasCooldown(cooldown::DARKGLOW) && random<int>(0, 99) < 35) {
            auto action = manaAction(400, "Darkglow");
            action.cooldown = std::make_shared<cooldown::Darkglow>();
            actions.push_back(std::move(action));
        }

        // Unconfirmed - on spell cast ?
        if (hasTrinket(TRINKET_SIFS_REMEMBERANCE) && !hasCooldown(cooldown::MEMORIES_LOVE) && random<int>(0, 9) == 0) {
            actions.push_back(buffCooldownAction<buff::MemoriesLove, cooldown::MemoriesLove>());
        }

        // Unconfirmed - on spell cast ?
        if (hasTrinket(TRINKET_SHOW_FAITH) && !hasCooldown(cooldown::SHOW_FAITH) && random<int>(0, 9) == 0) {
            actions.push_back(buffCooldownAction<buff::ShowFaith, cooldown::ShowFaith>());
        }

        // Confirmed - on harmful spell cast
        // Also procs on ignite application and living bomb explosion
        if (hasTrinkets(TRINKET_FETISH_VOLATILE_POWER_HC, TRINKET_TALISMAN_VOLATILE_POWER_HC) && hasBuff(buff::VOLATILE_POWER_HC) && is_harmful)
            actions.push_back(buffAction<buff::VolatilityHc>());
        if (hasTrinkets(TRINKET_FETISH_VOLATILE_POWER_NM, TRINKET_TALISMAN_VOLATILE_POWER_NM) && hasBuff(buff::VOLATILE_POWER_NM) && is_harmful)
            actions.push_back(buffAction<buff::VolatilityNm>());

        // Confirmed - on harmful spell cast
        // Also procs on ignite application and living bomb explosion
        /*if (config.nibelung_hc && !hasCooldown(cooldown::NIBELUNG_HC) && random<int>(0, 49) == 0)
            actions.push_back(spellCooldownAction<spell::ValkyrProtector, cooldown::NibelungHc>());
        if (config.nibelung_nm && !hasCooldown(cooldown::NIBELUNG_NM) && random<int>(0, 49) == 0)
            actions.push_back(spellCooldownAction<spell::ValkyrGuardian, cooldown::NibelungNm>());
        */
        // Unconfirmed - on spell cast ?
        if (hasTrinkets(TRINKET_SOLACE_FALLEN_HC, TRINKET_SOLACE_DEFEATED_HC)) {
            actions.push_back(buffAction<buff::EnergizedHc>());
        }
        if (hasTrinkets(TRINKET_SOLACE_FALLEN_NM, TRINKET_SOLACE_DEFEATED_NM)) {
            actions.push_back(buffAction<buff::EnergizedNm>());
        }

        // Unconfirmed - on spell cast ?
        if (hasTrinket(TRINKET_PURIFIED_LUNAR_DUST) && !hasCooldown(cooldown::PURIFIED_LUNAR_DUST) && random<int>(0, 9) == 0) {
            actions.push_back(buffCooldownAction<buff::PurifiedLunarDust, cooldown::PurifiedLunarDust>());
        }

    }

    if (config.rot_black_magic && spell->actual_cast_time == 0 && is_harmful) {
        if (black_magic && canReactTo(cooldown::BLACK_MAGIC, state.t) || !black_magic && !hasCooldown(cooldown::BLACK_MAGIC)) {
            swapWeapons();
        }
    }

    return actions;
}

std::vector<action::Action> Player::onProcSuccess(const State& state, std::shared_ptr<spell::Spell> spell, std::shared_ptr<target::Target> target)
{
    auto actions = Unit::onProcSuccess(state, spell, target);

    /*if (spell->id == spell::VALKYR_PROTECTOR) {
        action::Action action{ action::TYPE_UNIT };
        action.unit = std::make_shared<unit::ValkyrProtector>(config, stats);
        actions.push_back(std::move(action));
    }
    if (spell->id == spell::VALKYR_GUARDIAN) {
        action::Action action{ action::TYPE_UNIT };
        action.unit = std::make_shared<unit::ValkyrGuardian>(config, stats);
        actions.push_back(std::move(action));
    }*/

    return actions;
}

std::vector<action::Action> Player::onSelfDmg(const State& state, double dmg, School school)
{
    std::vector<action::Action> actions;

    double absorb = 0;
    double abs;

    /**
        * Dark rune / Sapper scaling with amp magic
        * Currently disabled
    if (config.amplify_magic) {
        dmg+= 240.0;
        if (talents.magic_attunement)
            dmg+= talents.magic_attunement * 60.0;
    }
    */

    if (hasBuff(buff::FROST_WARD) && school == SCHOOL_FROST && talents.frost_warding > 0 && dmg > 0) {
        int ranks = talents.frost_warding > 2 ? 2 : talents.frost_warding;
        if (random<int>(0, 99) < ranks * 10) {
            dmg = 0;
        }
    }

    if (hasBuff(buff::FROST_WARD) && school == SCHOOL_FROST && dmg > 0) {
        abs = dmg;
        if (abs > frost_ward)
            abs = frost_ward;
        frost_ward -= abs;
        absorb += abs;
        dmg -= abs;

        if (frost_ward <= 0)
            actions.push_back(buffExpireAction<buff::FrostWard>());
    }

    if (hasBuff(buff::FIRE_WARD) && school == SCHOOL_FIRE) {
        abs = dmg;
        if (abs > fire_ward)
            abs = fire_ward;
        fire_ward -= abs;
        absorb += abs;
        dmg -= abs;

        if (fire_ward <= 0)
            actions.push_back(buffExpireAction<buff::FireWard>());
    }

    if (hasBuff(buff::ICE_BARRIER) && ice_barrier_absorb > 0 && dmg > 0) {
        abs = dmg;
        if (abs > ice_barrier_absorb)
            abs = ice_barrier_absorb;
        ice_barrier_absorb -= abs;
        absorb += abs;
        dmg -= abs;
    }

    if (hasBuff(buff::MANA_SHIELD)) {
        abs = dmg;
        if (abs > mana_shield)
            abs = mana_shield;
        mana_shield -= abs;
        absorb += abs;
        dmg -= abs;

        if (abs) {
            double mana_loss = -abs * 1.5;
            if (talents.arcane_shielding == 1)
                mana_loss *= 0.83;
            else if (talents.arcane_shielding == 2)
                mana_loss *= 0.67;
            actions.push_back(manaAction(mana_loss, "Mana Shield"));
        }

        if (mana_shield <= 0)
            actions.push_back(buffExpireAction<buff::ManaShield>());
    }

    if (absorb && talents.incanters_absorption) {
        absorb *= talents.incanters_absorption * 0.05;
        absorb = round(absorb);

        auto const i = buffs.find(buff::INCANTERS_ABSORPTION);
        if (i != buffs.end()) {
            absorb += (10.0 - (state.t - t_incanters_absorption)) / 10.0 * i->second->stats.spell_power;
            actions.push_back(buffExpireAction(i->second));
        }

        absorb = std::min(absorb, 1000.0); // Assume 20k health, 5% cap = 1000 sp
        actions.push_back(buffAction<buff::IncantersAbsorption>(false, absorb));
    }

    return actions;
}

std::vector<action::Action> Player::onSpellImpactProc(const State& state, const spell::SpellInstance &instance, std::shared_ptr<target::Target> target)
{
    std::vector<action::Action> actions = Unit::onSpellImpactProc(state, instance, target);

    // Special case for Sapper
    if (instance.spell->id == spell::SAPPER_CHARGE) {
        double dmg = random<double>(2188, 2812);
        for (auto &i : onSelfDmg(state, dmg, instance.spell->school))
            actions.push_back(std::move(i));
    }

    // Non-periodic only. One roll per wave. Channels use the first tick.
    // Client proc chance is 100 with no ICD. The tooltip mentions a crit curve, but the aura stores none.
    if (config.revelation && instance.spell->can_proc && !instance.spell->dot && !instance.spell->proc) {
        bool later_channel_tick = instance.spell->channeling && instance.tick > 1;
        bool same_wave = t_revelation_wave == state.t && revelation_wave_spell == instance.spell->id && revelation_wave_tick == instance.tick;
        if (!later_channel_tick && !same_wave) {
            t_revelation_wave = state.t;
            revelation_wave_spell = instance.spell->id;
            revelation_wave_tick = instance.tick;
            if (hasBuff(buff::REVELATION))
                actions.push_back(buffExpireAction<buff::Revelation>());
            else if (instance.result == spell::HIT)
                actions.push_back(buffAction<buff::Revelation>());
        }
    }

    if (instance.spell->id == spell::LIVING_BOMB && instance.tick == instance.spell->ticks) {
        actions.push_back(spellAction<spell::LivingBombExplosion>());

        if (hasTrinkets(TRINKET_FETISH_VOLATILE_POWER_HC, TRINKET_TALISMAN_VOLATILE_POWER_HC) && hasBuff(buff::VOLATILE_POWER_HC))
            actions.push_back(buffAction<buff::VolatilityHc>());
        if (hasTrinkets(TRINKET_FETISH_VOLATILE_POWER_NM, TRINKET_TALISMAN_VOLATILE_POWER_NM) && hasBuff(buff::VOLATILE_POWER_NM))
            actions.push_back(buffAction<buff::VolatilityNm>());

        /*if (config.nibelung_hc && !hasCooldown(cooldown::NIBELUNG_HC) && random<int>(0, 49) == 0)
            actions.push_back(spellCooldownAction<spell::ValkyrProtector, cooldown::NibelungHc>());
        if (config.nibelung_nm && !hasCooldown(cooldown::NIBELUNG_NM) && random<int>(0, 49) == 0)
            actions.push_back(spellCooldownAction<spell::ValkyrGuardian, cooldown::NibelungNm>());
            */
    }

    if (instance.result != spell::MISS) {
        if (race == RACE_UNDEAD && !hasCooldown(cooldown::TOUCH_OF_THE_GRAVE) && instance.spell->can_proc && instance.spell->coeff > 0 && random<int>(0, 99) < 10) {
            double drain = maxHealth() * 0.05;
            if (drain > 0) {
                auto action = spellAction<spell::TouchOfTheGrave>(target, drain);
                action.cooldown = std::make_shared<cooldown::TouchOfTheGrave>();
                actions.push_back(std::move(action));
            }
        }

        if (talents.imp_scorch && instance.spell->id == spell::SCORCH) {
            int chance = talents.imp_scorch >= 3 ? 100 : talents.imp_scorch * 33;
            if (chance >= 100 || random<int>(0, 99) < chance)
                actions.push_back(debuffAction<debuff::ImprovedScorch>(target));
        }

        if (instance.spell->id == spell::IGNITE && talents.empowered_fire) {
            double chance = talents.empowered_fire * 33;
            if (talents.empowered_fire > 1)
                chance += 1;
            if (chance == 100 || random<int>(0, 99) < chance)
                actions.push_back(manaAction(base_mana * 0.02, "Ignite"));
        }

        if (instance.spell->id == spell::FIREBALL && !glyphs.fireball)
            actions.push_back(spellAction<spell::FireballDot>(target));
        if (instance.spell->id == spell::FIREBALL_R1 && !glyphs.fireball)
            actions.push_back(spellAction<spell::FireballRank1Dot>(target));
        if (instance.spell->id == spell::PYROBLAST)
            actions.push_back(spellAction<spell::PyroblastDot>(target));
        if (instance.spell->id == spell::FROSTFIRE_BOLT)
            actions.push_back(spellAction<spell::FrostfireBoltDot>(target));

        if (instance.spell->dot) {
            if (hasTrinket(TRINKET_EXTRACT_NECROMANTIC_POWER) && !hasCooldown(cooldown::EXTRACT_NECROMANTIC_POWER) && random<int>(0, 9) == 0)
                actions.push_back(spellCooldownAction<spell::ExtractNecromanticPower, cooldown::ExtractNecromanticPower>(target));

            if (instance.spell->id != spell::IGNITE) {
                if (hasTrinket(TRINKET_NAMELESS_LICH_HC) && !hasCooldown(cooldown::NAMELESS_LICH_HC) && random<int>(0, 9) < 3)
                    actions.push_back(buffCooldownAction<buff::NamelessLichHc, cooldown::NamelessLichHc>());
                if (hasTrinket(TRINKET_NAMELESS_LICH_NM) && !hasCooldown(cooldown::NAMELESS_LICH_NM) && random<int>(0, 9) < 3)
                    actions.push_back(buffCooldownAction<buff::NamelessLichNm, cooldown::NamelessLichNm>());
            }
        }
        else {
            if (talents.clearcast && instance.spell->cast_in_combat && instance.spell->clearcast_rolled_tick != instance.tick) {
                instance.spell->clearcast_rolled_tick = instance.tick;
                double chance = talents.clearcast * 2.0;
                // Less chance per tick for channelled spells
                if (instance.spell->ticks)
                    chance /= instance.spell->ticks;
                // Max-rank Blizzard rolls once per wave. Channel start is not a damage tick.
                bool blizzard_start = instance.spell->id == spell::BLIZZARD && instance.tick <= 0;
                if (!blizzard_start && random<double>(0, 100) < chance)
                    actions.push_back(buffAction<buff::Clearcast>());
            }

            // 50% chance, no icd ? unconfirmed
            if (config.judgement_of_wisdom) {
                double chance = 25;
                if (instance.spell->actual_cast_time > 0)
                    chance*= instance.spell->actual_cast_time;
                else
                    chance*= 0.75;
                if (instance.spell->channeling)
                    chance/= (double) instance.spell->ticks;
                if (random<double>(0, 100) < chance)
                    actions.push_back(manaAction( 59, "Judgement of Wisdom"));
            }

            if (hasBuff(buff::COMBUSTION) && (instance.spell->school == SCHOOL_FIRE || instance.spell->school == SCHOOL_FROSTFIRE)) {
                if (instance.result == spell::CRIT)
                    combustion++;
                if (combustion == 3) {
                    actions.push_back(buffExpireAction<buff::Combustion>());
                    actions.push_back(cooldownAction<cooldown::Combustion>());
                }
                else {
                    actions.push_back(buffAction<buff::Combustion>());
                }
            }

            // Confirmed - on spell impact
            // Confirmed - does not proc on channeled spells
            // Unconfirmed - does it proc on resist?
           /* if (config.lightweave_embroidery && !instance.spell->channeling && !hasCooldown(cooldown::LIGHTWEAVE) && random<int>(0, 99) < 35) {
                actions.push_back(buffCooldownAction<buff::Lightweave, cooldown::Lightweave>());
            }

            // Confirmed - on spell impact and channeled cast success
            if ((config.black_magic || black_magic) && !hasCooldown(cooldown::BLACK_MAGIC) && random<int>(0, 99) < 35) {
                actions.push_back(buffCooldownAction<buff::BlackMagic, cooldown::BlackMagic>());
            }

            // Unconfirmed - on spell impact
            if (config.ashen_band && !hasCooldown(cooldown::ASHEN_BAND) && random<int>(0, 9) == 0) {
                actions.push_back(buffCooldownAction<buff::AshenBand, cooldown::AshenBand>());
            }*/
        }

        // Confirmed - on spell impact, dots included
        if (hasTrinket(TRINKET_CHARRED_TWILIGHT_SCALE_HC) && !hasCooldown(cooldown::CHARRED_TWILIGHT_SCALE_HC) && random<int>(0, 9) == 0)
            actions.push_back(buffCooldownAction<buff::CharredTwilightScaleHc, cooldown::CharredTwilightScaleHc>());
        if (hasTrinket(TRINKET_CHARRED_TWILIGHT_SCALE_NM) && !hasCooldown(cooldown::CHARRED_TWILIGHT_SCALE_NM) && random<int>(0, 9) == 0)
            actions.push_back(buffCooldownAction<buff::CharredTwilightScaleNm, cooldown::CharredTwilightScaleNm>());

        // Confirmed - on spell impact, dots included
        if (hasTrinket(TRINKET_EYE_BROODMOTHER))
            actions.push_back(buffAction<buff::EyeBroodmother>());

        if (hasTrinket(TRINKET_DARKMOON_DEATH) && !hasCooldown(cooldown::DARKMOON_DEATH) && random<int>(0, 19) < 3)
            actions.push_back(spellCooldownAction<spell::DarkmoonDeath, cooldown::DarkmoonDeath>(target));

        // Unconfirmed - on spell dmg ?
        if (hasTrinket(TRINKET_MURADINS_SPYGLASS_HC))
            actions.push_back(buffAction<buff::MuradinsSpyglassHc>());
        if (hasTrinket(TRINKET_MURADINS_SPYGLASS_NM))
            actions.push_back(buffAction<buff::MuradinsSpyglassNm>());
    }

    if (instance.result == spell::CRIT) {
        // Ignite
        if (talents.ignite && (instance.spell->school == SCHOOL_FIRE || instance.spell->school == SCHOOL_FROSTFIRE) && !instance.spell->proc) {
            // 8% of the crit per rank over 4 seconds. Two ticks, so each tick is 4% per rank.
            int ignite_ranks = talents.ignite > 5 ? 5 : talents.ignite;
            actions.push_back(spellAction<spell::Ignite>(target, round(instance.dmg * 0.04 * ignite_ranks)));

            if (hasTrinkets(TRINKET_FETISH_VOLATILE_POWER_HC, TRINKET_TALISMAN_VOLATILE_POWER_HC) && hasBuff(buff::VOLATILE_POWER_HC))
                actions.push_back(buffAction<buff::VolatilityHc>());
            if (hasTrinkets(TRINKET_FETISH_VOLATILE_POWER_NM, TRINKET_TALISMAN_VOLATILE_POWER_NM) && hasBuff(buff::VOLATILE_POWER_NM))
                actions.push_back(buffAction<buff::VolatilityNm>());

            if (config.nibelung_hc && !hasCooldown(cooldown::NIBELUNG_HC) && random<int>(0, 49) == 0)
                actions.push_back(spellCooldownAction<spell::ValkyrProtector, cooldown::NibelungHc>());
            if (config.nibelung_nm && !hasCooldown(cooldown::NIBELUNG_NM) && random<int>(0, 49) == 0)
                actions.push_back(spellCooldownAction<spell::ValkyrGuardian, cooldown::NibelungNm>());
        }

        if (!instance.spell->dot) {
            if (talents.master_of_elements &&
                (instance.spell->school == SCHOOL_FIRE ||
                 instance.spell->school == SCHOOL_FROST ||
                 instance.spell->school == SCHOOL_FROSTFIRE))
            {
                double mana = baseManaCost(instance.spell) * 0.1 * talents.master_of_elements;
                if ((instance.spell->channeling || instance.spell->dot) && instance.spell->ticks)
                    mana = mana / instance.spell->ticks;
                actions.push_back(manaAction(mana, "Master of Elements"));
            }

            if (talents.burnout && instance.spell->actual_cost)
                actions.push_back(manaAction(instance.spell->actual_cost * -0.01 * talents.burnout, "Burnout"));

            if (hasTrinket(TRINKET_SOUL_DEAD) && !hasCooldown(cooldown::SOUL_DEAD) && random<int>(0, 3) == 0) {
                auto action = manaAction(900, "Soul of the Dead");
                action.cooldown = std::make_shared<cooldown::SoulDead>();
                actions.push_back(std::move(action));
            }

            if (hasTrinket(TRINKET_ASHTONGUE_TALISMAN) && random<int>(0, 1))
                actions.push_back(buffAction<buff::AshtongueTalisman>());


            if (hasTrinkets(TRINKET_REIGN_DEAD_HC, TRINKET_REIGN_UNLIVING_HC) && !hasCooldown(cooldown::REIGN_UNLIVING_HC) && instance.spell->id != spell::PILLAR_OF_FLAME_HC) {
                if (buffStacks(buff::REIGN_UNLIVING_HC) == 2) {
                    actions.push_back(spellAction<spell::PillarOfFlameHc>(target));
                    actions.push_back(buffExpireAction<buff::ReignUnlivingHc>());
                    actions.push_back(cooldownAction<cooldown::ReignUnlivingHc>());
                }
                else {
                    actions.push_back(buffCooldownAction<buff::ReignUnlivingHc, cooldown::ReignUnlivingHc>());
                }
            }
            if (hasTrinkets(TRINKET_REIGN_DEAD_NM, TRINKET_REIGN_UNLIVING_NM) && !hasCooldown(cooldown::REIGN_UNLIVING_NM) && instance.spell->id != spell::PILLAR_OF_FLAME_NM) {
                if (buffStacks(buff::REIGN_UNLIVING_NM) == 2) {
                    actions.push_back(spellAction<spell::PillarOfFlameNm>(target));
                    actions.push_back(buffExpireAction<buff::ReignUnlivingNm>());
                    actions.push_back(cooldownAction<cooldown::ReignUnlivingNm>());
                }
                else {
                    actions.push_back(buffCooldownAction<buff::ReignUnlivingNm, cooldown::ReignUnlivingNm>());
                }
            }

            if (hasBuff(buff::NEVERMELTING_ICE_CRYSTAL))
                actions.push_back(buffAction<buff::DeadlyPrecision>());

            if (config.t5_4set)
                actions.push_back(buffAction<buff::ArcaneMadness>());
        }
    }

    if (talents.heating_up && !instance.spell->dot && instance.result != spell::MISS) {
        int charges = 0;
        if (instance.spell->id == spell::FIRE_BLAST)
            charges = instance.result == spell::CRIT ? 2 : 1;
        else if (instance.result == spell::CRIT && (
            instance.spell->id == spell::FIREBALL ||
            instance.spell->id == spell::FIREBALL_R1 ||
            instance.spell->id == spell::SCORCH ||
            instance.spell->id == spell::FROSTFIRE_BOLT))
        {
            charges = 1;
        }

        for (int i = 0; i < charges && heating_up_stacks < 3; ++i) {
            heating_up_stacks++;
            actions.push_back(buffAction<buff::HeatingUp>());
        }
    }

    if (instance.result != spell::MISS && talents.winters_chill) {
        bool apply_chill = instance.spell->id == spell::FROSTBOLT || instance.spell->id == spell::FROST_BLAST;
        if (instance.spell->id == spell::ICE_LANCE && ice_lance_empowered)
            apply_chill = true;
        if (apply_chill) {
            double chance = talents.winters_chill * 20.0;
            // Frostbolt chance scales with this rank's cast time versus max-rank Frostbolt.
            // The sim only casts Rank 10, the current max, so the scale is 1.
            if (instance.spell->id == spell::FROSTBOLT) {
                double max_cast = frostboltCastTime();
                if (max_cast > 0)
                    chance *= frostboltCastTime() / max_cast;
            }
            if (chance >= 100 || random<int>(0, 99) < chance)
                actions.push_back(debuffAction<debuff::WintersChill>(target));
        }
    }

    if (instance.spell->id == spell::ICE_LANCE)
        ice_lance_empowered = false;

    /* if (instance.result != spell::MISS && talents.missile_barrage && instance.spell->id == spell::ARCANE_MISSILES) {
        int chance = talents.missile_barrage * 20;
        if (random<int>(0, 99) < chance)
            actions.push_back(buffAction<buff::MissileBarrage>());
    } */

    if (talents.fingers_of_frost) {
        bool chill = hasChillEffect(instance.spell);
        bool blizzard_wave = instance.spell->id == spell::BLIZZARD;
        if (blizzard_wave) {
            // One roll per Blizzard wave, not once per target hit.
            if (t_fingers_wave == state.t && fingers_wave_tick == instance.tick)
                blizzard_wave = false;
            else {
                t_fingers_wave = state.t;
                fingers_wave_tick = instance.tick;
            }
        }
        if (chill || blizzard_wave) {
            // Both ranks are a 15% chance. Rank 1 stores 1 charge, rank 2 stores 2.
            if (random<int>(0, 99) < 15) {
                fingers_of_frost = talents.fingers_of_frost >= 2 ? 2 : 1;
                actions.push_back(buffAction<buff::FingersOfFrost>());
            }
        }
    }

    if (talents.brain_freeze) {
        if (hasChillEffect(instance.spell) && !hasCooldown(cooldown::BRAIN_FREEZE)) {
            int chance = 5 * talents.brain_freeze;
            if (random<int>(0, 99) < chance)
                actions.push_back(buffAction<buff::BrainFreeze>());
        }
    }

    return actions;
}

std::vector<action::Action> Player::onSpellTickProc(const State& state, std::shared_ptr<spell::Spell> spell, std::shared_ptr<target::Target> target, int tick)
{
    std::vector<action::Action> actions = Unit::onSpellTickProc(state, spell, target, tick);

    if (spell->id == spell::EVOCATION)
        actions.push_back(manaAction(spiritManaPerSecond() * 16.0, "Evocation"));

    if (hasBuff(buff::ARCANE_POTENCY)) {
        // Special case for blizzard (maybe all channeled aoe?)
        if (spell->min_dmg && (spell->id != spell::BLIZZARD || tick == spell->ticks))
            actions.push_back(buffExpireAction<buff::ArcanePotency>());
    }

    if (spell->can_proc) {
        for (auto &i : onCastOrTick(state, spell, target, tick))
            actions.push_back(std::move(i));
    }

    if (spell->id == spell::ARCANE_MISSILES && tick == spell->ticks && pending_ptl) {
        pending_ptl = false;
        actions.push_back(buffAction<buff::PushingTheLimit>());
    }

    return actions;
}

std::vector<action::Action> Player::onCastOrTick(const State& state, std::shared_ptr<spell::Spell> spell, std::shared_ptr<target::Target> target, int tick)
{
    std::vector<action::Action> actions;

    // Confirmed - on cast/tick
    if (hasTrinket(TRINKET_EMBRACE_SPIDER) && !hasCooldown(cooldown::EMBRACE_SPIDER) && random<int>(0, 9) == 0) {
        actions.push_back(buffCooldownAction<buff::EmbraceSpider, cooldown::EmbraceSpider>());
    }

    // Confirmed - on cast/tick
    // Exception for blizzard ticks (maybe all channeled aoe?)
    if (hasTrinket(TRINKET_ILLUSTRATION_DRAGON_SOUL) && (spell->id != spell::BLIZZARD || !tick)) {
        actions.push_back(buffAction<buff::IllustrationDragonSoul>());
    }

    // Confirmed - on cast/tick
    if (hasTrinket(TRINKET_DYING_CURSE) && !hasCooldown(cooldown::DYING_CURSE) && random<int>(0, 19) < 3) {
        actions.push_back(buffCooldownAction<buff::DyingCurse, cooldown::DyingCurse>());
    }

    // Unconfirmed - on cast/tick ?
    if (hasTrinket(TRINKET_PANDORAS_PLEA) && !hasCooldown(cooldown::PANDORAS_PLEA) && random<int>(0, 9) == 0) {
        actions.push_back(buffCooldownAction<buff::PandorasPlea, cooldown::PandorasPlea>());
    }

    // Harmful spells
    if (spell->max_dmg > 0) {

        // Confirmed - on harmful
        if (hasTrinket(TRINKET_FORGE_EMBER) && !hasCooldown(cooldown::FORGE_EMBER) && random<int>(0, 9) == 0) {
            actions.push_back(buffCooldownAction<buff::ForgeEmber, cooldown::ForgeEmber>());
        }

        // Confirmed - on harmful
        if (hasTrinket(TRINKET_SUNDIAL_EXILED) && !hasCooldown(cooldown::NOW_IS_THE_TIME) && random<int>(0, 9) == 0) {
            actions.push_back(buffCooldownAction<buff::NowIsTheTime, cooldown::NowIsTheTime>());
        }

        // Unconfirmed - on harmful ?
        if (hasTrinket(TRINKET_ABYSSAL_RUNE) && !hasCooldown(cooldown::ELUSIVE_POWER) && random<int>(0, 4) == 0) {
            actions.push_back(buffCooldownAction<buff::ElusivePower, cooldown::ElusivePower>());
        }

        // Unconfirmed - on harmful ?
        if (hasTrinket(TRINKET_PENDULUM_TELLURIC_CURRENTS) && !hasCooldown(cooldown::PENDULUM_TELLURIC_CURRENTS) && random<int>(0, 19) < 3) {
            if (target == NULL)
                target = state.targets[random<int>(0, state.targets.size()-1)];
            actions.push_back(spellCooldownAction<spell::PendulumTelluricCurrents, cooldown::PendulumTelluricCurrents>(target));
        }

        // Unconfirmed - on harmful ?
        if (hasTrinket(TRINKET_ELEMENTAL_FOCUS_STONE) && !hasCooldown(cooldown::ALACRITY_ELEMENTS) && random<int>(0, 9) == 0) {
            actions.push_back(buffCooldownAction<buff::AlacrityElements, cooldown::AlacrityElements>());
        }

        // Unconfirmed - on harmful ?
        if (hasTrinket(TRINKET_DISLODGED_OBJECT_HC) && !hasCooldown(cooldown::DISLODGED_OBJECT_HC) && random<int>(0, 9) == 0) {
            actions.push_back(buffCooldownAction<buff::DislodgedObjectHc, cooldown::DislodgedObjectHc>());
        }
        if (hasTrinket(TRINKET_DISLODGED_OBJECT_NM) && !hasCooldown(cooldown::DISLODGED_OBJECT_NM) && random<int>(0, 9) == 0) {
            actions.push_back(buffCooldownAction<buff::DislodgedObjectNm, cooldown::DislodgedObjectNm>());
        }
    }

    return actions;
}

bool Player::hasManaGem() const
{
    return mana_ruby > 0  || mana_jade > 0 || mana_agate > 0 || mana_citrine > 0; //mana_sapphire is not used
}

double Player::manaGemMax() const
{
    double max = 0;
    if (mana_ruby > 0)
        max = 1200;
    else if (mana_jade > 0)
        max = 925;
    else if (mana_citrine > 0)
        max = 650;
    else if (mana_agate > 0)
        max = 425;

    /* if (mana_sapphire > 0)
        max = 3500;
    else
        return 0;
    */

    double imp = 1;
    if (config.t7_2set)
        imp += 0.25;
    if (hasTrinket(TRINKET_SERPENT_COIL))
        imp += 0.25;
    max *= imp;

    if (glyphs.mana_gem)
        max *= 1.4;

    return max;
}

bool Player::shouldUseManaGem(const State& state)
{
    if (hasCooldown(cooldown::MANA_GEM) || !hasManaGem())
        return false;

    // Check for planned mana gem timings
    auto timing = getNextTiming("mana_gem");
    if (timing && timing->t < state.t + 120)
        return false;

    double max = manaGemMax();

    // If tide is running, add a tick as buffer
    if (hasBuff(buff::MANA_TIDE))
        max += maxMana() * 0.06;

    return maxMana() - mana >= max;
}

bool Player::shouldUseManaPotion(const State& state)
{
    if (config.potion != POTION_MANA || hasCooldown(cooldown::POTION))
        return false;

    // Check for planned potions timings
    auto timing = getNextTiming("potion");
    if (timing)
        return false;

    if (hasBuff(buff::INNERVATE))
        return false;

    double max = 4400;

    if (hasTrinket(TRINKET_MERCURIAL_ALCHEMIST_STONE))
        max *= 1.4;
    if (config.prof_engineer)
        max *= 1.25;

    // If tide is running, add a tick as buffer
    if (hasBuff(buff::MANA_TIDE))
        max += maxMana() * 0.06;

    // If gem is configured to be used within 10 sec, count with the mana gain to avoid overcapping
    if (!hasCooldown(cooldown::MANA_GEM) && hasManaGem()) {
        bool gem_soon = false;
        auto timing = getNextTiming("mana_gem");
        if (timing != NULL && timing->t - state.t < 10)
            max += manaGemMax();
    }

    return maxMana() - mana >= max;
}

bool Player::shouldEvocate(const State& state)
{
    if (hasCooldown(cooldown::EVOCATION))
        return false;

    // Check for planned evocation timings
    auto timing = getNextTiming("evocation");
    if (timing) {
        if (isTimingReady(timing, state)) {
            useTiming(timing);
            return true;
        }
        if (timing->t < state.t + 480)
            return false;
    }

    if (hasBuff(buff::INNERVATE) || hasBuff(buff::MANA_TIDE))
        return false;

    if (manaPercent() > 20.0)
        return false;

    if (hasBuff(buff::BLOODLUST) && manaPercent() > 10.0)
        return false;

    if (hasBuff(buff::POWER_INFUSION) && manaPercent() > 10.0)
        return false;

    if (state.duration - state.t < 12)
        return false;

    return true;
}

bool Player::shouldSlammer(const State& state)
{
    if (t_slammer + 6.0 >= state.t)
        return false;
    if (hasTrinket(TRINKET_NAMELESS_LICH_HC) && !hasCooldown(cooldown::NAMELESS_LICH_HC))
        return true;
    if (hasTrinket(TRINKET_NAMELESS_LICH_NM) && !hasCooldown(cooldown::NAMELESS_LICH_NM))
        return true;
    return false;
}

std::vector<action::Action> Player::useManaGem()
{
    std::vector<action::Action> actions;

    double mana = 0;

    if (mana_ruby > 0) {
        mana_ruby--;
        mana = random<int>(1000, 1200);
    }
    else if (mana_jade > 0) {
        mana_jade--;
        mana = random<int>(775, 925);
    }
    else if (mana_citrine > 0) {
        mana_citrine--;
        mana = random<int>(375, 425);
    }
    else if (mana_agate > 0) {
        mana_agate--;
        mana = random<int>(775, 925);
    }


    double imp = 1;
    if (config.t7_2set)
        imp += 0.25;
    if (hasTrinket(TRINKET_SERPENT_COIL))
        imp += 0.25;
    mana *= imp;

    if (glyphs.mana_gem)
        mana *= 1.4;

    actions.push_back(manaAction(mana, "Mana Gem"));

    if (config.t7_2set)
        actions.push_back(buffAction<buff::ManaSurges>());
    if (hasTrinket(TRINKET_SERPENT_COIL))
        actions.push_back(buffAction<buff::ManaSurge>());

    actions.push_back(cooldownAction<cooldown::ManaGem>());

    return actions;
}

std::vector<action::Action> Player::useConjured(const State& state, Conjured conjured)
{
    std::vector<action::Action> actions = Unit::useConjured(state, conjured);

    double cd = 120;

    if (conjured == CONJURED_DARK_RUNE) {
        if (used_dark_rune) {
            cd = 900;
        }
        else {
            cd = 120;
            used_dark_rune = true;
        }
        double dmg = random<double>(600, 1000);
        double mana_gain = random<double>(900, 1500);
        for (auto &i : onSelfDmg(state, dmg, SCHOOL_SHADOW))
            actions.push_back(std::move(i));
        actions.push_back(manaAction(mana_gain, "Dark Rune"));
    }
    else {
        return actions;
    }

    actions.push_back(cooldownAction<cooldown::Conjured>(cd));

    return actions;
}

std::vector<action::Action> Player::usePotion(Potion potion, bool in_combat)
{
    std::vector<action::Action> actions = Unit::usePotion(potion, in_combat);

    double duration = 60;
    if (potion == POTION_MANA) {
        double mana = round(random<double>(1350, 2250));

        if (hasTrinket(TRINKET_MERCURIAL_ALCHEMIST_STONE))
            mana *= 1.4;
        // not sure if eng will have this
        // if (config.prof_engineer) 
            //mana *= 1.25;

        actions.push_back(manaAction(mana, "Mana Potion"));
    }
    else if (potion == POTION_SPEED) {
        actions.push_back(buffAction<buff::Speed>());
    }
    else if (potion == POTION_WILD_MAGIC) {
        actions.push_back(buffAction<buff::WildMagic>());
    }
    else if (potion == POTION_FLAME_CAP) {
        actions.push_back(buffAction<buff::FlameCap>());
        duration = 180;
    }
    else {
        return actions;
    }

    actions.push_back(cooldownAction<cooldown::Potion>(in_combat, duration));

    return actions;
}

bool Player::isTrinketOnSharedCD(Trinket trinket) const
{
    if (!trinketSharesCD(trinket))
        return false;
    return hasCooldown(cooldown::TRINKET_SHARED);
}

bool Player::trinketSharesCD(Trinket trinket) const
{
    return true;
}

bool Player::isUseTrinket(Trinket trinket) const
{
    if (trinket == TRINKET_MISGUIDED_QUILL)
        return true;
    if (trinket == TRINKET_NEVERMELTING_ICE_CRYSTAL)
        return true;
    if (trinket == TRINKET_SLIVER_PURE_ICE_HC)
        return true;
    if (trinket == TRINKET_SLIVER_PURE_ICE_NM)
        return true;
    if (trinket == TRINKET_FETISH_VOLATILE_POWER_HC || trinket == TRINKET_FETISH_VOLATILE_POWER_NM)
        return true;
    if (trinket == TRINKET_TALISMAN_VOLATILE_POWER_HC || trinket == TRINKET_TALISMAN_VOLATILE_POWER_NM)
        return true;
    if (trinket == TRINKET_SHARD_CRYSTAL_HEART)
        return true;
    if (trinket == TRINKET_TALISMAN_RESURGENCE)
        return true;
    if (trinket == TRINKET_SCALE_FATES)
        return true;
    if (trinket == TRINKET_LIVING_FLAME)
        return true;
    if (trinket == TRINKET_MARK_WAR_PRISONER)
        return true;
    if (trinket == TRINKET_CANNONEERS_FUSELIGHTER)
        return true;
    if (trinket == TRINKET_TOME_ARCANE_PHENOMENA)
        return true;
    if (trinket == TRINKET_TWILIGHT_SERPENT)
        return true;
    if (trinket == TRINKET_RUNE_INFINITE_POWER)
        return true;

    // TBC
    if (trinket == TRINKET_NAARU_SLIVER)
        return true;
    if (trinket == TRINKET_SKULL_GULDAN)
        return true;
    if (trinket == TRINKET_SHRUNKEN_HEAD)
        return true;
    if (trinket == TRINKET_MQG)
        return true;

    return false;
}

const Timing* Player::getNextTiming(const std::string& name) const
{
    for (int i = 0; i < config.timings.size(); ++i) {
        if (!used_timings[i] && config.timings[i].name == name)
            return &config.timings[i];
    }

    return nullptr;
}

void Player::useTiming(const Timing* timing)
{
    for (auto i = 0; i < config.timings.size(); ++i)
        if (&config.timings[i] == timing)
            used_timings[i] = true;
}

bool Player::isTimingReady(const Timing* timing, const State& state) const
{
    if (timing->t > state.t)
        return false;

    for (auto i = 0; i < config.timings.size(); ++i)
        if (&config.timings[i] == timing && used_timings[i])
            return false;

    if (timing->wait_for_buff != 0 && timing->wait_t + timing->t > state.t) {
        auto buff_id = static_cast<buff::ID>(timing->wait_for_buff);
        if (buff_id == buff::MOLTEN_FURY)
            return state.t / state.duration >= 0.65;
        if (!canReactTo(buff_id, state.t))
            return false;
    }

    return true;
}

bool Player::useTimingIfPossible(const std::string& name, const State& state, bool expl)
{
    auto timing = getNextTiming(name);

    if (timing == NULL && !expl)
        return true;

    if (timing != NULL && isTimingReady(timing, state)) {
        useTiming(timing);
        return true;
    }

    return false;
}

bool Player::isTimingReadySoon(const std::string& name, const State& state, double t)
{
    auto timing = getNextTiming(name);

    if (timing != NULL && timing->t - state.t < t)
        return true;

    return false;
}

bool Player::holdingMissilesForCooldown(const State& state) const
{
    if (!hasBuff(buff::MISSILE_BARRAGE))
        return false;

    for (int i = 0; i < config.timings.size(); ++i) {
        if (used_timings[i])
            continue;

        auto const& timing = config.timings[i];
        if (timing.wait_for_buff != buff::MISSILE_BARRAGE)
            continue;
        if (timing.t > state.t)
            continue;
        if (timing.t + timing.wait_t <= state.t)
            continue;

        return true;
    }

    return false;
}

action::Action Player::missileBarrageCooldownWait(const State& state) const
{
    double remain = config.reaction_time / 1000.0;
    auto it = buffs.find(buff::MISSILE_BARRAGE);
    if (it != buffs.end())
        remain = it->second->t_gained + config.reaction_time / 1000.0 - state.t;
    if (remain < 0.001)
        remain = 0.001;

    action::Action action{ action::TYPE_WAIT };
    action.value = remain;
    action.str = "Missile Barrage";
    return action;
}

std::vector<action::Action> Player::useTrinket(Trinket trinket, std::shared_ptr<cooldown::Cooldown> cooldown)
{
    std::vector<action::Action> actions = Unit::useTrinket(trinket, cooldown);
    std::shared_ptr<buff::Buff> buff;

    cooldown->duration = 120;

    if (trinket == TRINKET_TWILIGHT_SERPENT) {
        buff = std::make_shared<buff::TwilightSerpent>();
    }
    else if (trinket == TRINKET_NEVERMELTING_ICE_CRYSTAL) {
        buff = std::make_shared<buff::NevermeltingIceCrystal>();
        cooldown->duration = 180;
    }
    else if (trinket == TRINKET_MISGUIDED_QUILL) {
        buff = std::make_shared<buff::MisguidedQuill>();
    }
    else if (trinket == TRINKET_RUNE_INFINITE_POWER) {
        buff = std::make_shared<buff::InfinitePower>();
    }
    else if (trinket == TRINKET_SLIVER_PURE_ICE_HC) {
        actions.push_back(manaAction(1830, "Sliver of Pure Ice"));
        actions.push_back(cooldownAction(cooldown));
    }
    else if (trinket == TRINKET_SLIVER_PURE_ICE_NM) {
        actions.push_back(manaAction(1625, "Sliver of Pure Ice"));
        actions.push_back(cooldownAction(cooldown));
    }
    else if (trinket == TRINKET_FETISH_VOLATILE_POWER_HC || trinket == TRINKET_TALISMAN_VOLATILE_POWER_HC) {
        buff = std::make_shared<buff::VolatilePowerHc>();
    }
    else if (trinket == TRINKET_FETISH_VOLATILE_POWER_NM || trinket == TRINKET_TALISMAN_VOLATILE_POWER_NM) {
        buff = std::make_shared<buff::VolatilePowerNm>();
    }
    else if (trinket == TRINKET_SHARD_CRYSTAL_HEART) {
        buff = std::make_shared<buff::ShardCrystalHeart>();
    }
    else if (trinket == TRINKET_TALISMAN_RESURGENCE) {
        buff = std::make_shared<buff::TalismanResurgence>();
    }
    else if (trinket == TRINKET_SCALE_FATES) {
        buff = std::make_shared<buff::ScaleFates>();
    }
    else if (trinket == TRINKET_LIVING_FLAME) {
        buff = std::make_shared<buff::LivingFlame>();
    }
    else if (trinket == TRINKET_TOME_ARCANE_PHENOMENA) {
        buff = std::make_shared<buff::TomeArcanePhenomena>();
    }
    else if (trinket == TRINKET_CANNONEERS_FUSELIGHTER) {
        buff = std::make_shared<buff::ArgentValor>();
    }
    else if (trinket == TRINKET_MARK_WAR_PRISONER) {
        buff = std::make_shared<buff::MarkWarPrisoner>();
    }
    else if (trinket == TRINKET_NAARU_SLIVER) {
        buff = std::make_shared<buff::NaaruSliver>();
        cooldown->duration = 90;
    }
    else if (trinket == TRINKET_SKULL_GULDAN) {
        buff = std::make_shared<buff::SkullGuldan>();
    }
    else if (trinket == TRINKET_SHRUNKEN_HEAD) {
        buff = std::make_shared<buff::ShrunkenHead>();
    }
    else if (trinket == TRINKET_MQG) {
        buff = std::make_shared<buff::MindQuickening>();
        cooldown->duration = 300;
    }

    if (buff != nullptr)
        actions.push_back(buffAction(buff));

    if (actions.size() > 0) {
        actions.push_back(cooldownAction(cooldown));
        if (trinketSharesCD(trinket))
            actions.push_back(cooldownAction<cooldown::TrinketShared>(buff->duration));
    }

    return actions;
}

int Player::evocationTicks() const
{
    int ticks = 4;

    if (config.t6_2set)
        ++ticks;

    if (config.evo_ticks && config.evo_ticks <= ticks)
        ticks = config.evo_ticks;

    return ticks;
}

action::Action Player::useCooldown(const State& state)
{
    if (state.isMoving()) {
        if (talents.presence_of_mind && !hasCooldown(cooldown::PRESENCE_OF_MIND) && !hasBuff(buff::ARCANE_POWER) && useTimingIfPossible("presence_of_mind", state)) {
            return buffCooldownAction<buff::PresenceOfMind, cooldown::PresenceOfMind>(true);
        }
        /*else if (!hasCooldown(cooldown::MIRROR_IMAGE) && useTimingIfPossible("mirror_image", state, true)) {
            return spellCooldownAction<spell::MirrorImage, cooldown::MirrorImage>();
        }*/
        return { action::TYPE_NONE };
    }

    /*if (config.t10_4set && !hasCooldown(cooldown::MIRROR_IMAGE) && useTimingIfPossible("mirror_image", state) && state.duration - state.t >= 10.0) {
        return spellCooldownAction<spell::MirrorImage, cooldown::MirrorImage>();
    }
    else*/ 
    if (talents.arcane_power && !hasCooldown(cooldown::ARCANE_POWER) && !hasBuff(buff::PRESENCE_OF_MIND) && useTimingIfPossible("arcane_power", state)) {
        auto action = buffAction<buff::ArcanePower>(true, glyphs.arcane_power);
        action.cooldown = std::make_shared<cooldown::ArcanePower>();
        return action;
    }
    else if (talents.combustion && !hasCooldown(cooldown::COMBUSTION) && !hasBuff(buff::COMBUSTION) && useTimingIfPossible("combustion", state)) {
        combustion = 0;
        return buffAction<buff::Combustion>(true);
    }
    else if (race == RACE_ORC && !hasCooldown(cooldown::BLOOD_FURY) && useTimingIfPossible("blood_fury", state)) {
        return buffCooldownAction<buff::BloodFury, cooldown::BloodFury>(true);
    }
    else if (race == RACE_SKYBORNE && !hasCooldown(cooldown::READ_LEY_LINE) && useTimingIfPossible("read_ley_line", state)) {  
        return buffCooldownAction<buff::ReadLeyLine, cooldown::ReadLeyLine>(true);
    }
    else if (race == RACE_GNOME && !hasCooldown(cooldown::EUREKA) && useTimingIfPossible("eureka", state)) {
        return buffCooldownAction<buff::Eureka, cooldown::Eureka>(true);
    }
    else if (talents.presence_of_mind && !hasCooldown(cooldown::PRESENCE_OF_MIND) && !hasBuff(buff::ARCANE_POWER) && useTimingIfPossible("presence_of_mind", state)) {
        return buffCooldownAction<buff::PresenceOfMind, cooldown::PresenceOfMind>(true);
    }
    else if (talents.icy_veins && !hasCooldown(cooldown::ICY_VEINS) && useTimingIfPossible("icy_veins", state)) {
        return buffCooldownAction<buff::IcyVeins, cooldown::IcyVeins>(true);
    }
    else if (talents.cold_snap && !hasCooldown(cooldown::COLD_SNAP) && useTimingIfPossible("cold_snap", state, true)) {
        return spellCooldownAction<spell::ColdSnap, cooldown::ColdSnap>();
    }
    else if (talents.ice_barrier && !hasCooldown(cooldown::ICE_BARRIER) && useTimingIfPossible("ice_barrier", state, true)) {
        return spellAction<spell::IceBarrier>();
    }
    else if (!hasCooldown(cooldown::FROST_WARD) && useTimingIfPossible("frost_ward", state, true)) {
        return spellAction<spell::FrostWard>();
    }
    else if (race == RACE_TROLL && !hasCooldown(cooldown::BERSERKING) && useTimingIfPossible("berserking", state)) {
        return buffCooldownAction<buff::Berserking, cooldown::Berserking>(true);
    }
    
    else if (race == RACE_BLOOD_ELF && !hasCooldown(cooldown::ARCANE_TORRENT) && manaPercent() <= 94.0 && useTimingIfPossible("arcane_torrent", state)) {
        return spellAction<spell::ArcaneTorrent>();
    }
    /* else if (config.hyperspeed_accelerators && !hasCooldown(cooldown::HYPERSPEED_ACCELERATION) && useTimingIfPossible("hyperspeed_accelerators", state)) {
        return buffCooldownAction<buff::HyperspeedAcceleration, cooldown::HyperspeedAcceleration>(true);
    } */
    else if (config.potion != POTION_NONE && config.potion != POTION_MANA && !hasCooldown(cooldown::POTION) && useTimingIfPossible("potion", state)) {
        action::Action action { action::TYPE_POTION };
        action.potion = config.potion;
        action.primary_action = true;
        return action;
    }
    else if (config.potion == POTION_MANA && !hasCooldown(cooldown::POTION) && useTimingIfPossible("potion", state, true)) {
        action::Action action { action::TYPE_POTION };
        action.potion = config.potion;
        action.primary_action = true;
        return action;
    }
    else if (config.conjured == CONJURED_DARK_RUNE && !hasCooldown(cooldown::CONJURED) && (
        useTimingIfPossible("conjured", state, true) ||
        (talents.incanters_absorption && config.pre_incanters_absorption && config.pre_mana_incanters_absorption && hasBuff(buff::MANA_SHIELD) && hasBuff(buff::ARCANE_POWER) && getNextTiming("conjured") == NULL) ||
        ((!talents.incanters_absorption || !config.pre_incanters_absorption || !config.pre_mana_incanters_absorption) && maxMana() - mana > 1500 && useTimingIfPossible("conjured", state))))
    {
        action::Action action{ action::TYPE_CONJURED };
        action.conjured = config.conjured;
        action.primary_action = true;
        return action;
    }
    else if (!hasCooldown(cooldown::MANA_GEM) && useTimingIfPossible("mana_gem", state, true)) {
        return spellAction<spell::ManaGem>();
    }
    else if (!hasCooldown(cooldown::SAPPER_CHARGE) && (
        useTimingIfPossible("sapper_charge", state, true) ||
        (talents.incanters_absorption && config.pre_incanters_absorption && (hasBuff(buff::FIRE_WARD) || hasBuff(buff::MANA_SHIELD)) && hasBuff(buff::ARCANE_POWER) && getNextTiming("sapper_charge") == NULL)))
    {
        return spellCooldownAction<spell::SapperCharge, cooldown::SapperCharge>();
    }
    else if (isUseTrinket(config.trinket1) && !hasCooldown(cooldown::TRINKET1) && !isTrinketOnSharedCD(config.trinket1) && useTimingIfPossible("trinket1", state)) {
        action::Action action{ action::TYPE_TRINKET };
        action.cooldown = std::make_shared<cooldown::Cooldown>(cooldown::TRINKET1);
        action.trinket = config.trinket1;
        action.primary_action = true;
        return action;
    }
    else if (isUseTrinket(config.trinket2) && !hasCooldown(cooldown::TRINKET2) && !isTrinketOnSharedCD(config.trinket2) && useTimingIfPossible("trinket2", state)) {
        action::Action action{ action::TYPE_TRINKET };
        action.cooldown = std::make_shared<cooldown::Cooldown>(cooldown::TRINKET2);
        action.trinket = config.trinket2;
        action.primary_action = true;
        return action;
    }
    else if (!hasCooldown(cooldown::EVOCATION) && useTimingIfPossible("evocation", state, true)) {
        return spellAction<spell::Evocation>(evocationTicks());
    }
    /*else if (talents.water_elemental && !hasCooldown(cooldown::WATER_ELEMENTAL) && !state.hasUnit(unit::WATER_ELEMENTAL) && useTimingIfPossible("water_elemental", state)) {
        return spellCooldownAction<spell::WaterElemental, cooldown::WaterElemental>();
    }
    else if (!hasCooldown(cooldown::MIRROR_IMAGE) && useTimingIfPossible("mirror_image", state, true)) {
        return spellCooldownAction<spell::MirrorImage, cooldown::MirrorImage>();
    }*/

    return { action::TYPE_NONE };
}

int Player::fireBlastRange() const
{
    // Base Fire Blast is 20 yards. Improved Fire Blast adds 8 yards, then 15.
    if (talents.imp_fire_blast >= 2)
        return 35;
    if (talents.imp_fire_blast == 1)
        return 28;
    return 20;
}

bool Player::canFireBlast() const
{
    return !hasCooldown(cooldown::FIRE_BLAST) && config.distance <= fireBlastRange();
}

int Player::iceLanceRange() const
{
    int ranks = talents.arctic_reach;
    if (ranks < 0)
        ranks = 0;
    if (ranks > 2)
        ranks = 2;
    return 30 + ranks * 3;
}

bool Player::canIceLance() const
{
    return talents.ice_lance && !hasCooldown(cooldown::ICE_LANCE) && config.distance <= iceLanceRange();
}

bool Player::canBlast(const State& state) const
{
    // Lets assume we cant blast for 30+ seconds to save computing time
    if (state.timeRemain() > 30)
        return false;

    auto ab = std::make_shared<spell::ArcaneBlast>();
    auto const cast_time = 1.5 * castHaste();
    auto const base_cost = baseManaCost(ab);

    double cur_mana = mana;
    int stacks = buffStacks(buff::ARCANE_BLAST);

    for (auto t = state.t; t <= state.duration; t += cast_time) {
        if (stacks < 4)
            stacks++;
        cur_mana -= base_cost * (1.0 + 1.0 * stacks);
        if (cur_mana < 0)
            return false;
    }

    return true;
}

int Player::arcaneWrathStackHold() const
{
    int stacks = arcane_wrath_casts > 0 ? config.rot_arcane_wrath_ab_after : config.rot_arcane_wrath_ab;
    if (stacks < 0)
        return 0;
    return stacks;
}

int Player::arcaneMissileStackHold() const
{
    int stacks = arcane_missiles_casts > 0 ? config.rot_am_ab_after : config.rot_am_ab;
    if (stacks < 0)
        return 0;
    return stacks;
}

bool Player::needsArcaneBlast(const State& state) const
{
    int stacks = buffStacks(buff::ARCANE_BLAST);
    if (canReactTo(buff::MISSILE_BARRAGE, state.t) && stacks < arcaneMissileStackHold())
        return true;
    if (config.rot_arcane_wrath && stacks < arcaneWrathStackHold())
        return true;
    return false;
}

std::shared_ptr<spell::Spell> Player::fillerSpell(const State& state)
{
    if (!config.rot_filler || state.targets.empty())
        return nullptr;

    std::shared_ptr<spell::Spell> spell;
    switch (config.rot_filler) {
        case spell::FIREBALL:
            spell = std::make_shared<spell::Fireball>();
            break;
        case spell::FIREBALL_R1:
            spell = std::make_shared<spell::FireballRank1>();
            break;
        case spell::ARCANE_BLAST:
            if (!talents.arcane_blast)
                return nullptr;
            spell = std::make_shared<spell::ArcaneBlast>();
            break;
        case spell::FROSTBOLT:
            spell = std::make_shared<spell::Frostbolt>();
            break;
        case spell::FROSTFIRE_BOLT:
            spell = std::make_shared<spell::FrostfireBolt>();
            break;
        case spell::SCORCH:
            spell = std::make_shared<spell::Scorch>();
            break;
        case spell::PYROBLAST:
            spell = std::make_shared<spell::Pyroblast>();
            break;
        case spell::FIRE_BLAST:
            if (!canFireBlast())
                return nullptr;
            spell = std::make_shared<spell::FireBlast>();
            break;
        case spell::ARCANE_EXPLOSION:
            spell = std::make_shared<spell::ArcaneExplosion>();
            break;
        case spell::ARCANE_BARRAGE:
            if (!talents.arcane_barrage || hasCooldown(cooldown::ARCANE_BARRAGE))
                return nullptr;
            spell = std::make_shared<spell::ArcaneBarrage>();
            break;
        case spell::ICE_LANCE:
            if (!canIceLance())
                return nullptr;
            spell = std::make_shared<spell::IceLance>();
            break;
        default:
            return nullptr;
    }

    if (state.isMoving() && !hasBuff(buff::PRESENCE_OF_MIND) && castTime(spell) > 0)
        return nullptr;
    if (castTime(spell) > state.duration - state.t)
        return nullptr;
    return spell;
}

bool Player::shouldUseMissileBarrage(const State& state)
{
    if (holdingMissilesForCooldown(state))
        return false;

    if (!canReactTo(buff::MISSILE_BARRAGE, state.t))
        return false;

    if (buffStacks(buff::ARCANE_BLAST) < arcaneMissileStackHold())
        return false;

    // Arcane Missiles is a channel. Presence of Mind does not apply.
    if (state.isMoving())
        return false;

    if (state.targets.empty())
        return false;

    auto am = std::make_shared<spell::ArcaneMissiles>();
    double first_missile = castTime(am) / am->ticks + travelTime(am);
    if (state.timeRemain() < first_missile)
        return false;

    return true;
}

std::shared_ptr<spell::Spell> Player::spellFromId(int id) const
{
    switch (static_cast<spell::ID>(id)) {
        case spell::ARCANE_WRATH:
            if (!talents.arcane_wrath)
                return nullptr;
            return std::make_shared<spell::ArcaneWrath>();
        case spell::ARCANE_BLAST:
            if (!talents.arcane_blast)
                return nullptr;
            return std::make_shared<spell::ArcaneBlast>();
        case spell::ARCANE_MISSILES:
            return std::make_shared<spell::ArcaneMissiles>();
        case spell::PYROBLAST:
            if (!talents.pyroblast)
                return nullptr;
            return std::make_shared<spell::Pyroblast>();
        case spell::FIREBALL:
            return std::make_shared<spell::Fireball>();
        case spell::FIREBALL_R1:
            return std::make_shared<spell::FireballRank1>();
        case spell::SCORCH:
            return std::make_shared<spell::Scorch>();
        case spell::FIRE_BLAST:
            return std::make_shared<spell::FireBlast>();
        case spell::FROSTBOLT:
            return std::make_shared<spell::Frostbolt>();
        case spell::FROST_BLAST:
            return nullptr;
        case spell::FROSTFIRE_BOLT:
            return std::make_shared<spell::FrostfireBolt>();
        case spell::CONE_OF_COLD:
            return std::make_shared<spell::ConeOfCold>();
        case spell::FROST_WARD:
            return std::make_shared<spell::FrostWard>();
        case spell::ICE_BARRIER:
            if (!talents.ice_barrier)
                return nullptr;
            return std::make_shared<spell::IceBarrier>();
        default:
            return nullptr;
    }
}

bool Player::shouldPreCast() const
{
    if (config.pre_cast_spell != 0)
        return spellFromId(config.pre_cast_spell) != nullptr;
    return config.pre_cast && config.rotation < ROTATION_AOE_AE;
}

std::shared_ptr<spell::Spell> Player::preCastSpell()
{
    if (auto chosen = spellFromId(config.pre_cast_spell))
        return chosen;

    if (config.rotation == ROTATION_ST_FIRE)
        return std::make_shared<spell::Fireball>();
    if (config.rotation == ROTATION_ST_FROSTFIRE)
        return std::make_shared<spell::FrostfireBolt>();
    if ((config.rotation == ROTATION_ST_AB_AM || config.rotation == ROTATION_ST_AB_AM_BARRAGE || config.rotation == ROTATION_ST_ARCFIRE) && talents.arcane_blast)
        return std::make_shared<spell::ArcaneBlast>();
    if (config.rotation == ROTATION_ST_FROST)
        return std::make_shared<spell::Frostbolt>();
    if (config.rotation == ROTATION_ST_FIRE_SC)
        return std::make_shared<spell::Scorch>();

    return std::make_shared<spell::Fireball>();
}

double Player::preCombatDuration(const State& state)
{
    double t = 0;
    double _gcd = gcd();

    /* if (config.pre_mirror_image)
        t += _gcd;
    
    if (talents.water_elemental && config.pre_water_elemental)
        t += _gcd;

    if (talents.incanters_absorption && config.pre_incanters_absorption) {
        t += _gcd;
        if (config.pre_mana_incanters_absorption)
            t += _gcd;
    }*/

    if (shouldPreCast()) {
        auto spell = preCastSpell();
        bool pom = config.pre_presence_of_mind && talents.presence_of_mind && spell->cast_time > 0 && !spell->channeling;
        double ct = 0;

        if (!pom) {
            if (config.pre_potion == POTION_SPEED) {
                buff_stats.haste_rating += 500;
                ct = castTime(spell);
                buff_stats.haste_rating -= 500;
            }
            else {
                ct = castTime(spell);
            }
        }

        // Instants, including a Presence of Mind cast, finish just before pull.
        if (ct > 0.1)
            t += ct - 0.1;
        else
            t += 0.1;
    }

    return t;
}

action::Action Player::preCombat(const State& state)
{
    if (talents.incanters_absorption && config.pre_incanters_absorption && config.pre_mana_incanters_absorption && !hasBuff(buff::MANA_SHIELD)) {
        return spellAction<spell::ManaShield>();
    }
    else if (talents.incanters_absorption && config.pre_incanters_absorption && !hasBuff(buff::FIRE_WARD)) {
        return spellAction<spell::FireWard>();
    }
    else if (config.pre_mirror_image && !hasCooldown(cooldown::MIRROR_IMAGE)) {
        return spellCooldownAction<spell::MirrorImage, cooldown::MirrorImage>();
    }
    else if (talents.water_elemental && config.pre_water_elemental && !state.hasUnit(unit::WATER_ELEMENTAL)) {
        return spellCooldownAction<spell::WaterElemental, cooldown::WaterElemental>();
    }

    if (shouldPreCast()) {
        if (config.pre_potion && !hasCooldown(cooldown::POTION)) {
            action::Action action{ action::TYPE_POTION };
            action.potion = config.pre_potion;
            return action;
        }
        else if (config.pre_presence_of_mind && talents.presence_of_mind && !has_pre_pom && !hasCooldown(cooldown::PRESENCE_OF_MIND) && !hasBuff(buff::PRESENCE_OF_MIND)) {
            has_pre_pom = true;
            auto timing = getNextTiming("presence_of_mind");
            if (timing && timing->t <= 0)
                useTiming(timing);
            return buffCooldownAction<buff::PresenceOfMind, cooldown::PresenceOfMind>(true);
        }
        else if (!has_pre_cast) {
            has_pre_cast = true;
            return spellAction(preCastSpell(), state.targets[0]);
        }
    }

    return { action::TYPE_NONE };
}

double Player::heatingUpRemaining(double t) const
{
    auto heating = buffs.find(buff::HEATING_UP);
    if (heating == buffs.end())
        return 0;

    return heating->second->duration - (t - heating->second->t_refreshed);
}

bool Player::shouldMaintainImpScorch(const State& state, std::shared_ptr<target::Target> target) const
{
    if (!config.maintain_imp_scorch || !talents.imp_scorch || !target)
        return false;

    int stacks = target->debuffStacks(debuff::IMPROVED_SCORCH);
    double expire = stacks > 0 ? target->t_imp_scorch : state.t;

    // No travel time: the impact is still queued, so count this Scorch before it lands.
    if (t_scorch == state.t && talents.imp_scorch >= 3) {
        if (stacks < 5)
            stacks++;
        expire = state.t + debuff::ImprovedScorch().duration;
    }

    if (stacks < 5)
        return true;

    auto scorch = std::make_shared<spell::Scorch>();
    double remain = expire - state.t;
    // 30s debuff, applied when the 1.5s cast finishes. Include the filler so it cannot run out the window.
    double window = castTime(scorch);

    if (config.rotation == ROTATION_ST_FIRE)
        window += castTime(std::make_shared<spell::Fireball>());
    else if (config.rotation == ROTATION_ST_FROSTFIRE)
        window += castTime(std::make_shared<spell::FrostfireBolt>());

    return remain <= window;
}

action::Action Player::nextAction(const State& state)
{
    if (!state.inCombat())
        return preCombat(state);

    auto gcd = gcdAction(state.t);

    if (gcd.type != action::TYPE_NONE)
        return gcd;

    auto cd = useCooldown(state);

    if (cd.type != action::TYPE_NONE)
        return cd;

    // Missile Barrage makes the channel free, so it is used even with no mana.
    // ArcFire handles Barrage itself, after Pyroblast and Fire Blast.
    if (config.rotation != ROTATION_ST_ARCFIRE && shouldUseMissileBarrage(state))
        return spellAction<spell::ArcaneMissiles>(state.targets[0]);

    // Mana consumes
    if (shouldUseManaGem(state)) {
        return spellAction<spell::ManaGem>();
    }
    else if (shouldUseManaPotion(state)) {
        action::Action action{ action::TYPE_POTION };
        action.potion = config.potion;
        action.primary_action = true;
        return action;
    }
    else if (shouldEvocate(state)) {
        return spellAction<spell::Evocation>(evocationTicks());
    }

    // Epic slammer
    if (config.sulfuron_slammer && shouldSlammer(state)) {
        t_slammer = state.t;
        action::Action action{ action::TYPE_SULFURON_SLAMMER };
        action.primary_action = true;
        return action;
    }

    // Default target
    auto target = state.targets[0];

    if (config.rotation != ROTATION_ST_ARCFIRE && shouldMaintainImpScorch(state, target))
        return spellAction<spell::Scorch>(target);

    // Fire rotations
    if (config.rotation == ROTATION_ST_FIRE || config.rotation == ROTATION_ST_FROSTFIRE || config.rotation == ROTATION_ST_FIRE_SC) {

        bool has_heating_up = canReactTo(buff::HEATING_UP, state.t) && talents.pyroblast;
        bool multi_target = config.targets > 1;
        auto pyroblast = std::make_shared<spell::Pyroblast>();
        bool pyro_will_land = travelTime(pyroblast) <= state.duration - state.t;
        int pyro_at = config.rot_heating_up_stacks;
        if (pyro_at < 1)
            pyro_at = 1;
        else if (pyro_at > 3)
            pyro_at = 3;
        double heating_remain = heatingUpRemaining(state.t);
        double pyro_cast = castTime(pyroblast);
        bool stacks_ready = has_heating_up && pyro_will_land && heating_up_stacks >= pyro_at;
        
        // Start below the stack goal only when this Pyroblast would not finish before Heating Up falls off.
        bool pyro_would_miss_buff = has_heating_up && pyro_will_land && heating_up_stacks < pyro_at && heating_remain <= pyro_cast;

        // A long Pyroblast can run out the 30s debuff. Refresh first when this cast would.
        if (config.maintain_imp_scorch && talents.imp_scorch && (pyro_would_miss_buff || stacks_ready)) {
            int scorch_stacks = target->debuffStacks(debuff::IMPROVED_SCORCH);
            double scorch_remain = scorch_stacks > 0 ? target->t_imp_scorch - state.t : 0;
            if (scorch_stacks >= 5 && scorch_remain <= pyro_cast + castTime(std::make_shared<spell::Scorch>()))
                return spellAction<spell::Scorch>(target);
        }

        if (pyro_would_miss_buff || (stacks_ready && multi_target)) {
            if (multi_target && !config.only_main_dmg) {
                for (auto const& tar : state.targets) {
                    if (tar->t_pyroblast + 12.0 < state.t)
                        return spellAction<spell::Pyroblast>(tar);
                }
            }
            return spellAction(pyroblast, target);
        }

        // Check for Living Bomb targets
        if (talents.living_bomb && state.t + 12.0 < state.duration) {
            for (auto const& tar : state.targets) {
                if (tar->t_living_bomb + 12.0 < state.t && tar->id <= config.dot_targets)
                    return spellAction<spell::LivingBomb>(tar);
            }
        }

        std::shared_ptr<spell::Spell> main_spell;
        if (config.rotation == ROTATION_ST_FIRE)
            main_spell = std::make_shared<spell::Fireball>();
        else if (config.rotation == ROTATION_ST_FROSTFIRE)
            main_spell = std::make_shared<spell::FrostfireBolt>();
        else
            main_spell = std::make_shared<spell::Scorch>();

        // Pyroblast once the chosen stack count is reached.
        if (stacks_ready) {
            if (!hasBuff(buff::PUSHING_THE_LIMIT) ||
                state.duration - state.t < castTime(main_spell) + travelTime(main_spell) ||
                target->t_living_bomb + 12.0 < state.t + Unit::gcd())
            {
                return spellAction(pyroblast, target);
            }
        }

        if (!hasBuff(buff::PRESENCE_OF_MIND)) {
            // Last second finishers
            auto scorch = std::make_shared<spell::Scorch>();
            if (state.duration - state.t < castTime(scorch) && canFireBlast())
                return spellAction<spell::FireBlast>(target);
            if (state.duration - state.t < castTime(main_spell) + travelTime(main_spell))
                return spellAction<spell::Scorch>(target);

            // Moving
            if (state.isMoving()) {
                if (config.targets > 2 && config.distance <= 10) {
                    return spellAction<spell::ArcaneExplosion>();
                }
                else if (canFireBlast()) {
                    return spellAction<spell::FireBlast>(target);
                }
                else {
                    action::Action action{ action::TYPE_WAIT };
                    action.value = state.interruptedFor();
                    if (action.value > 0.1)
                        action.value = 0.1;
                    return action;
                }
            }
        }

        if (config.rot_fire_blast_heating_up && talents.heating_up && heating_up_stacks < pyro_at && canFireBlast())
            return spellAction<spell::FireBlast>(target);

        return spellAction(main_spell, target);
    }

    // Arcane rotations
    else if (config.rotation == ROTATION_ST_AB_AM || config.rotation == ROTATION_ST_AB_AM_BARRAGE) {
        int ab_stacks = 4;
        if (config.rot_ab3_mana > 0 && manaPercent() < config.rot_ab3_mana)
            ab_stacks = 3;

        bool has_mb = canReactTo(buff::MISSILE_BARRAGE, state.t);
        auto ab = std::make_shared<spell::ArcaneBlast>();

        if (config.rot_arcane_wrath && !hasCooldown(cooldown::ARCANE_WRATH) &&
            buffStacks(buff::ARCANE_BLAST) >= arcaneWrathStackHold()) {
            auto wrath = std::make_shared<spell::ArcaneWrath>();
            double ct = castTime(wrath);
            if ((ct == 0 || !state.isMoving()) && ct <= state.duration - state.t)
                return spellAction(wrath, target);
        }

        if (state.isMoving() && !hasBuff(buff::PRESENCE_OF_MIND)) {
            if (auto filler = fillerSpell(state))
                return spellAction(filler, target);
            if (config.targets > 2 && config.distance <= 10) {
                return spellAction<spell::ArcaneExplosion>();
            }
            else if (talents.arcane_barrage && !hasCooldown(cooldown::ARCANE_BARRAGE)) {
                return spellAction<spell::ArcaneBarrage>(target);
            }
            else if (canFireBlast()) {
                return spellAction<spell::FireBlast>(target);
            }
            else {
                action::Action action{ action::TYPE_WAIT };
                action.value = state.interruptedFor();
                if (action.value > 0.1)
                    action.value = 0.1;
                return action;
            }
        }
        else if (state.duration - state.t < castTime(ab) && canFireBlast())
            return spellAction<spell::FireBlast>(target);
        // AB until the end
        else if (canBlast(state))
            return spellAction(ab, target);
        // Extra ABs before first AP
        else if (!hasBuff(buff::ARCANE_POWER) && isTimingReadySoon("arcane_power", state, 5) && state.t < 10)
            return spellAction(ab, target);
        // Extra ABs during AP
        else if (hasBuff(buff::ARCANE_POWER) && config.rot_abs_ap + 4 > ab_streak && state.t < 60)
            return spellAction(ab, target);
        // AB if we don't have barrage and over mana %
        else if (!has_mb && config.rot_ab_no_mb_mana < manaPercent())
            return spellAction(ab, target);
        // AM / Abarr if we have AB stacks
        else if (buffStacks(buff::ARCANE_BLAST) >= ab_stacks && !has_mb && config.rotation == ROTATION_ST_AB_AM_BARRAGE)
            return spellAction<spell::ArcaneBarrage>(target);
        else if (buffStacks(buff::ARCANE_BLAST) >= ab_stacks && (has_mb || arcaneMissileStackHold() == 0)) {
            // The proc is already on the player. Hold the channel until the waiting cooldown is used.
            if (holdingMissilesForCooldown(state)) {
                if (!has_mb)
                    return missileBarrageCooldownWait(state);
                return spellAction(ab, target);
            }
            return spellAction<spell::ArcaneMissiles>(target);
        }
        else {
            if (!needsArcaneBlast(state)) {
                if (auto filler = fillerSpell(state))
                    return spellAction(filler, target);
            }
            return spellAction(ab, target);
        }
    }

    // ArcFire
    // Each GCD walks this list from the top and casts the first spell that is ready.
    else if (config.rotation == ROTATION_ST_ARCFIRE) {
        bool moving = state.isMoving() && !hasBuff(buff::PRESENCE_OF_MIND);
        int pyro_at = config.rot_heating_up_stacks;
        if (pyro_at < 1)
            pyro_at = 1;
        else if (pyro_at > 3)
            pyro_at = 3;

        int ab_stacks = 4;
        if (config.rot_ab3_mana > 0 && manaPercent() < config.rot_ab3_mana)
            ab_stacks = 3;

        bool has_mb = canReactTo(buff::MISSILE_BARRAGE, state.t);
        auto ab = std::make_shared<spell::ArcaneBlast>();

        // 1. Pyroblast once Heating Up reaches the chosen stack count.
        if (talents.pyroblast && canReactTo(buff::HEATING_UP, state.t) && heating_up_stacks >= pyro_at) {
            auto pyroblast = std::make_shared<spell::Pyroblast>();
            if (!moving && travelTime(pyroblast) <= state.duration - state.t)
                return spellAction(pyroblast, target);
        }

        // 2. Fire Blast on cooldown, if that option is on. Instant, so it also works while moving.
        if (config.rot_fire_blast_heating_up && canFireBlast())
            return spellAction<spell::FireBlast>(target);

        // 3. Arcane Missiles if Missile Barrage is up and the Arcane Blast stack hold is met.
        if (!moving && has_mb && buffStacks(buff::ARCANE_BLAST) >= arcaneMissileStackHold()) {
            auto missiles = std::make_shared<spell::ArcaneMissiles>();
            double first_missile = castTime(missiles) / missiles->ticks + travelTime(missiles);
            if (state.timeRemain() >= first_missile)
                return spellAction(missiles, target);
        }

        if (moving) {
            action::Action action{ action::TYPE_WAIT };
            action.value = state.interruptedFor();
            if (action.value > 0.1)
                action.value = 0.1;
            return action;
        }

        // 4. Arcane Blast until the stack goal.
        if (buffStacks(buff::ARCANE_BLAST) < ab_stacks)
            return spellAction(ab, target);
        if (canBlast(state))
            return spellAction(ab, target);
        if (!hasBuff(buff::ARCANE_POWER) && isTimingReadySoon("arcane_power", state, 5) && state.t < 10)
            return spellAction(ab, target);
        if (hasBuff(buff::ARCANE_POWER) && config.rot_abs_ap + 4 > ab_streak && state.t < 60)
            return spellAction(ab, target);
        if (!has_mb && config.rot_ab_no_mb_mana < manaPercent())
            return spellAction(ab, target);

        // 5. Arcane Wrath if that option is on and the stack hold is met.
        if (config.rot_arcane_wrath && talents.arcane_wrath && !hasCooldown(cooldown::ARCANE_WRATH) &&
            buffStacks(buff::ARCANE_BLAST) >= arcaneWrathStackHold()) {
            auto wrath = std::make_shared<spell::ArcaneWrath>();
            if (castTime(wrath) <= state.duration - state.t)
                return spellAction(wrath, target);
        }

        // 6. Filler. 0 or Rank 1 Fireball is the cheap default.
        if (config.rot_filler && config.rot_filler != spell::FIREBALL_R1) {
            if (auto filler = fillerSpell(state))
                return spellAction(filler, target);
        }
        return spellAction<spell::FireballRank1>(target);
    }

    // Frost
    else if (config.rotation == ROTATION_ST_FROST) {
        if (hasBuff(buff::GHOST_FINGERS)) {
            if (talents.deep_freeze && !hasCooldown(cooldown::DEEP_FREEZE)) {
                return spellAction<spell::DeepFreeze>(target);
            }
            else if (canReactTo(buff::BRAIN_FREEZE, state.t)) {
                if (config.rot_brain_freeze_fireball)
                    return spellAction<spell::Fireball>(target);
                return spellAction<spell::FrostfireBolt>(target);
            }
            else if (config.rot_ice_lance && canIceLance()) {
                return spellAction<spell::IceLance>(target);
            }
        }
        else if (canReactTo(buff::BRAIN_FREEZE, state.t) && 15.0 - (state.t - t_brain_freeze) <= config.rot_brain_freeze_hold) {
            if (config.rot_brain_freeze_fireball)
                return spellAction<spell::Fireball>(target);
            return spellAction<spell::FrostfireBolt>(target);
        }
        else if (config.rot_winters_chill && talents.winters_chill) {
            int stacks = target->debuffStacks(debuff::WINTERS_CHILL);
            double remain = stacks ? target->t_winters_chill - state.t : 0;
            auto bolt = std::make_shared<spell::Frostbolt>();
            bool expire_before_bolt = stacks > 0 && remain <= castTime(bolt) + travelTime(bolt);
            if ((stacks >= 5 || expire_before_bolt) && !hasCooldown(cooldown::CONE_OF_COLD))
                return spellAction<spell::ConeOfCold>(target);
            if (state.isMoving() && !hasBuff(buff::PRESENCE_OF_MIND)) {
                if (canIceLance())
                    return spellAction<spell::IceLance>(target);
                if (canFireBlast())
                    return spellAction<spell::FireBlast>(target);
                action::Action action{ action::TYPE_WAIT };
                action.value = state.interruptedFor();
                if (action.value > 0.1)
                    action.value = 0.1;
                return action;
            }
            return spellAction(bolt, target);
        }
        else if (state.isMoving() && !hasBuff(buff::PRESENCE_OF_MIND)) {
            if (config.targets > 2 && config.distance <= 10) {
                return spellAction<spell::ArcaneExplosion>();
            }
            else if (canFireBlast()) {
                return spellAction<spell::FireBlast>(target);
            }
            else {
                action::Action action{ action::TYPE_WAIT };
                action.value = state.interruptedFor();
                if (action.value > 0.1)
                    action.value = 0.1;
                return action;
            }
        }

        return spellAction<spell::Frostbolt>(target);
    }

    // Arcane Explosion
    else if (config.rotation == ROTATION_AOE_AE) {
        return spellAction<spell::ArcaneExplosion>();
    }

    // Arcane Explosion + Flamestrike
    else if (config.rotation == ROTATION_AOE_AE_FS) {
        auto fs = std::make_shared<spell::Flamestrike>();
        if (state.isMoving())
            return spellAction<spell::ArcaneExplosion>();
        else if (t_flamestrike + 8.0 - castTime(fs) <= state.t)
            return spellAction(fs);
        else
            return spellAction<spell::ArcaneExplosion>();
    }

    // Blizzard
    else if (config.rotation == ROTATION_AOE_BLIZZ) {
        if (state.isMoving())
            return spellAction<spell::ArcaneExplosion>();
        return spellAction<spell::Blizzard>();
    }

    // Blizzard + Flamestrike
    else if (config.rotation == ROTATION_AOE_BLIZZ_FS) {
        auto fs = std::make_shared<spell::Flamestrike>();
        if (state.isMoving())
            return spellAction<spell::ArcaneExplosion>();
        else if (t_flamestrike + 8.0 - castTime(fs) <= state.t)
            return spellAction(fs);
        else
            return spellAction<spell::Blizzard>();
    }

    // Flamestrike
    else if (config.rotation == ROTATION_AOE_FS) {
        auto fs = std::make_shared<spell::Flamestrike>();
        return spellAction(fs);
    }

    // Fire
    else if (config.rotation == ROTATION_AOE_FIRE) {
        auto fs = std::make_shared<spell::Flamestrike>();

        // Above aoe cap
        if (config.targets > 12 && !state.isMoving()) {
            if (t_flamestrike + 8.0 - castTime(fs) <= state.t && state.t + 8.0 < state.duration)
                return spellAction(fs);
        }

        // Check for Living Bomb targets
        if (talents.living_bomb && state.t + 12.0 < state.duration) {
            for (auto const& tar : state.targets) {
                if (tar->t_living_bomb + 12.0 < state.t && tar->id <= config.dot_targets)
                    return spellAction<spell::LivingBomb>(tar);
            }
        }

        if (state.isMoving())
            return spellAction<spell::ArcaneExplosion>();
        else if (t_flamestrike + 8.0 - castTime(fs) <= state.t && state.t + 8.0 < state.duration)
            return spellAction(fs);
        else
            return spellAction(fs);
    }

    // Undefined rotation
    else {
        return spellAction<spell::Fireball>(target);
    }

    throw std::runtime_error("Player::nextAction failed to decide");
}

}