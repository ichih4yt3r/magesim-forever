#pragma once

#include "unit.h"
#include "talents.h"
#include "config.h"

#include <vector>

namespace unit
{
class Player : public Unit
{
private:
    std::vector<bool> used_timings;
    const Timing* getNextTiming(const std::string& name) const;
    void useTiming(const Timing* timing);
    double heatingUpRemaining(double t) const;
    int arcaneWrathStackHold() const;
    int arcaneMissileStackHold() const;
    bool needsArcaneBlast(const State& state) const;
    bool holdingMissilesForCooldown(const State& state) const;
    action::Action missileBarrageCooldownWait(const State& state) const;
    std::shared_ptr<spell::Spell> spellFromId(int id) const;
    std::shared_ptr<spell::Spell> fillerSpell(const State& state);
    bool shouldMaintainImpScorch(const State& state, std::shared_ptr<target::Target> target) const;

public:
    const Talents talents;
    const Glyphs glyphs;

    Race race = RACE_UNDEAD;

    int combustion;
    int fingers_of_frost;
    bool heating_up;
    int heating_up_crits;
    int heating_up_hits;
    int heating_up_stacks;
    double t_flamestrike;
    double t_flamestrike_dr;
    double t_scorch;
    double t_brain_freeze;
    double t_incanters_absorption;
    double t_pushing_the_limit;
    double t_mana_spent;
    double t_slammer;
    double t_revelation_wave = -1;
    int revelation_wave_spell = 0;
    int revelation_wave_tick = -1;
    double t_fingers_wave = -1;
    int fingers_wave_tick = -1;
    double fire_ward;
    double frost_ward;
    double ice_barrier_absorb;
    double mana_shield;
    int mana_ruby;
    int mana_jade;
    int mana_agate;
    int mana_citrine;
    int mana_sapphire;
    int ab_streak;
    int arcane_wrath_casts = 0;
    int arcane_missiles_casts = 0;
    double ab_spell_power;
    int ab_sp_stacks;
    bool ice_lance_empowered;
    bool used_dark_rune;
    bool black_magic;
    bool has_pre_cast;
    bool has_pre_pom = false;
    bool pending_ptl;

    Player(const Config& config, const Stats& stats, const Talents& talents, const Glyphs& glyphs);

    void reset();

    Stats getStats();

    void setStats(Stats _stats);

    Stats getSummonStats();

    void setSummonStats(Stats _stats);

    Talents getTalents();

    void setTalents(Talents _talents);

    Glyphs getGlyphs();

    void setGlyphs(Glyphs _glyphs);

    Faction faction() const;

    bool hasTrinket(Trinket trinket) const;
    bool hasTrinkets(Trinket trinket1, Trinket trinket2) const;

    void applyMana(const State& state, double _mana);

    double manaPerSecond(const State& state) const;

    double maxMana() const;

    double baseCastTime(std::shared_ptr<spell::Spell> spell) const;

    double castHaste() const;

    double hitChance(std::shared_ptr<spell::Spell> spell, double dlevel = 3) const;

    double critChance(std::shared_ptr<spell::Spell> spell) const;

    bool canCrit(std::shared_ptr<spell::Spell> spell) const;

    double baseCritMultiplier(std::shared_ptr<spell::Spell> spell) const;

    double critMultiplierMod(std::shared_ptr<spell::Spell> spell) const;

    double spellCoeffMod(std::shared_ptr<spell::Spell> spell) const;

    double buffDmgMultiplier(std::shared_ptr<spell::Spell> spell, const State& state) const;

    double firePowerMultiplier(std::shared_ptr<spell::Spell> spell, std::shared_ptr<target::Target> target, double t) const;

    double baseManaCost(std::shared_ptr<spell::Spell> spell) const;

    double manaCostMod(std::shared_ptr<spell::Spell> spell, double mana_cost) const;

    double manaCostMultiplier(std::shared_ptr<spell::Spell> spell) const;

    double getSpellPower(School school = SCHOOL_NONE) const;

    bool shouldConsumeClearcast(std::shared_ptr<spell::Spell>  spell) const;

    double cooldownMod(const cooldown::Cooldown& cooldown) const;

    bool isFrozen() const;

    bool hasChillEffect(std::shared_ptr<spell::Spell> spell) const;

    double frostboltCastTime() const;

    void swapWeapons();

    std::vector<action::Action> onBuffGain(const State& state, std::shared_ptr<buff::Buff> buff);

    std::vector<action::Action> onBuffExpire(const State& state, std::shared_ptr<buff::Buff> buff);

    std::vector<action::Action> onCastStartProc(const State& state, std::shared_ptr<spell::Spell> spell, std::shared_ptr<target::Target> target);

    std::vector<action::Action> onCastSuccessProc(const State& state, std::shared_ptr<spell::Spell> spell, std::shared_ptr<target::Target> target);

    std::vector<action::Action> onProcSuccess(const State& state, std::shared_ptr<spell::Spell> spell, std::shared_ptr<target::Target> target);

    std::vector<action::Action> onSelfDmg(const State& state, double dmg, School school = SCHOOL_NONE);

    std::vector<action::Action> onSpellImpactProc(const State& state, const spell::SpellInstance &instance, std::shared_ptr<target::Target> target);

    std::vector<action::Action> onSpellTickProc(const State& state, std::shared_ptr<spell::Spell> spell, std::shared_ptr<target::Target> target, int tick);

    std::vector<action::Action> onCastOrTick(const State& state, std::shared_ptr<spell::Spell> spell, std::shared_ptr<target::Target> target, int tick = 0);

    bool hasManaGem() const;

    double manaGemMax() const;

    bool shouldUseManaGem(const State& state);

    bool shouldUseManaPotion(const State& state);

    bool shouldEvocate(const State& state);

    bool shouldSlammer(const State& state);

    std::vector<action::Action> useManaGem();

    std::vector<action::Action> useConjured(const State& state, Conjured conjured);

    std::vector<action::Action> usePotion(Potion potion, bool in_combat);

    bool isTrinketOnSharedCD(Trinket trinket) const;

    bool trinketSharesCD(Trinket trinket) const;

    bool isUseTrinket(Trinket trinket) const;

    bool isTimingReady(const Timing* timing, const State& state) const;

    bool useTimingIfPossible(const std::string& name, const State& state, bool expl = false);

    bool isTimingReadySoon(const std::string& name, const State& state, double t = 5);

    std::vector<action::Action> useTrinket(Trinket trinket, std::shared_ptr<cooldown::Cooldown> cooldown);

    int evocationTicks() const;

    action::Action useCooldown(const State& state);

    int fireBlastRange() const;

    bool canFireBlast() const;

    int iceLanceRange() const;

    bool canIceLance() const;

    bool canBlast(const State& state) const;

    bool shouldUseMissileBarrage(const State& state);

    bool shouldPreCast() const;

    std::shared_ptr<spell::Spell> preCastSpell();

    double preCombatDuration(const State& state);

    action::Action preCombat(const State& state);

    action::Action nextAction(const State& state);
};
}