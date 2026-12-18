#pragma once
#include <QDate>
#include <QString>
#include <QVector>
#include <algorithm>
#include <cmath>

// The streak-save policy a day is judged by. Collected once so the per-day decision
// depends only on its own input.
struct StreakChainSettings {
    bool saveEnabled = false;
    bool autoEnabled = false;
    bool freezeEnabled = false;
    bool timeMode = true;
    double baseSeconds = 0.0;
    double multiplier = 1.0;
    double increment = 0.0;
    int maxConsecutive = 0;
    int freezeMaxStock = 0;
    bool freezeConsumeFirst = false;
    bool carryProgress = false;
};

struct StreakDayDecisionInput {
    bool baseMet = false;
    bool pendingDebt = false;
    bool pendingDebtMet = false;
    bool pendingUnitVideos = false;
    double pendingBase = 0.0;
    double pendingDebtAmount = 0.0;
    double pendingTarget = 0.0;
    bool gapCoverable = false;
    int autoConsecutive = 0;
    int freezeStock = 0;
    double watched = 0.0;
    int completed = 0;
    bool existingSave = false;
};

enum class StreakDayAction {
    None, DebtPaid, LapseDebt, FreezeForDebt, ChainAutoSave,
    Lapse, SkipExistingSave, FreezeDay, AutoSaveDay, BreakDebt, Break
};

struct StreakDayDecision {
    StreakDayAction action = StreakDayAction::None;
    double target = 0.0;
    double required = 0.0;
};

struct StreakGapCoverage {
    int daysToCover = 0;
    int slotsLeft = 0;
    int daysCoverable = 0;
    bool coverable = false;
};

inline StreakGapCoverage streakGapCoverage(int gapDays, bool openDebt,
    bool autoEnabled, int maxConsecutive, int autoConsecutive,
    bool freezeFirst, int freezeStock)
{
    StreakGapCoverage coverage;
    const bool chainSlotFree = autoEnabled
        && (maxConsecutive <= 0 || autoConsecutive < maxConsecutive);
    // A chain slot saves the current gap day and carries the pending debt; only a
    // freeze-first debt consumes a separate resource before that day is saved.
    const bool freezeTakesDebt = openDebt && freezeFirst && freezeStock > 0;
    const bool chainCarriesDebt = openDebt && chainSlotFree && !freezeTakesDebt;
    coverage.daysToCover = gapDays + (openDebt && !chainCarriesDebt ? 1 : 0);
    coverage.slotsLeft = autoEnabled
        ? (maxConsecutive <= 0 ? coverage.daysToCover
                               : std::max(0, maxConsecutive - autoConsecutive))
        : 0;
    coverage.daysCoverable = freezeStock + coverage.slotsLeft;
    coverage.coverable = coverage.daysToCover <= coverage.daysCoverable;
    return coverage;
}

inline StreakDayDecision decideStreakDay(const StreakChainSettings& settings, const StreakDayDecisionInput& in)
{
    auto slotFree = [&]() {
        return settings.autoEnabled
            && (settings.maxConsecutive <= 0 || in.autoConsecutive < settings.maxConsecutive);
    };
    auto freezeUsable = [&]() {
        return settings.freezeEnabled && settings.freezeMaxStock > 0 && in.freezeStock > 0;
    };

    // The normal auto save: target scaled by the multiplier and the chain position. Only the
    // day's own auto save credits its watch; a chained fallback starts from the full target.
    auto autoSave = [&](StreakDayAction action, bool creditWatch) {
        StreakDayDecision decision;
        decision.action = action;
        const double effectiveMultiplier = std::max(1.0,
            settings.multiplier + settings.increment * in.autoConsecutive);
        if (settings.timeMode) {
            decision.target = settings.baseSeconds * effectiveMultiplier;
            decision.required = std::max(settings.baseSeconds,
                decision.target - (creditWatch ? in.watched : 0.0));
        } else {
            decision.target = std::max(1.0, std::ceil(effectiveMultiplier));
            decision.required = std::max(1.0,
                decision.target - (creditWatch ? in.completed : 0));
        }
        return decision;
    };

    if (in.pendingDebt) {
        if (in.pendingDebtMet && in.baseMet)
            return { StreakDayAction::DebtPaid, 0.0, 0.0 };
        if (!settings.saveEnabled)
            return { StreakDayAction::LapseDebt, 0.0, 0.0 };
        const bool freezeForDebt = settings.freezeConsumeFirst && freezeUsable();
        if (in.gapCoverable && freezeForDebt)
            return { StreakDayAction::FreezeForDebt, 0.0, 0.0 };
        if (in.gapCoverable && slotFree()) {
            // A carried debt keeps its target, grows it by the increment, and takes off what
            // the debt day actually got. A unit change falls back to a plain auto save.
            const bool sameUnit = in.pendingUnitVideos == !settings.timeMode;
            if (settings.carryProgress && sameUnit) {
                const double outstanding = in.pendingBase + in.pendingDebtAmount;
                const double chainTarget = settings.timeMode
                    ? settings.baseSeconds * (settings.multiplier + settings.increment * std::max(0, in.autoConsecutive - 1))
                    : std::ceil(settings.multiplier + settings.increment * std::max(0, in.autoConsecutive - 1));
                const double previousTarget = in.pendingTarget > 0.0 ? in.pendingTarget : chainTarget;
                const double credit = std::max(0.0, previousTarget - outstanding);
                StreakDayDecision decision;
                decision.action = StreakDayAction::ChainAutoSave;
                if (settings.timeMode) {
                    decision.target = previousTarget + settings.baseSeconds * settings.increment;
                    decision.required = std::max(settings.baseSeconds,
                        decision.target - credit - in.watched);
                } else {
                    decision.target = std::ceil(previousTarget + settings.increment);
                    decision.required = std::max(1.0,
                        decision.target - credit - in.completed);
                }
                return decision;
            }
            return autoSave(StreakDayAction::ChainAutoSave, false);
        }
        if (in.gapCoverable && !freezeForDebt && freezeUsable())
            return { StreakDayAction::FreezeForDebt, 0.0, 0.0 };
        return { StreakDayAction::BreakDebt, 0.0, 0.0 };
    }

    if (in.baseMet)
        return { StreakDayAction::None, 0.0, 0.0 };
    if (!settings.saveEnabled)
        return { StreakDayAction::Lapse, 0.0, 0.0 };
    if (in.existingSave)
        return { StreakDayAction::SkipExistingSave, 0.0, 0.0 };
    if (in.gapCoverable && settings.freezeConsumeFirst && freezeUsable())
        return { StreakDayAction::FreezeDay, 0.0, 0.0 };
    if (in.gapCoverable && slotFree())
        return autoSave(StreakDayAction::AutoSaveDay, settings.carryProgress);
    if (in.gapCoverable && freezeUsable())
        return { StreakDayAction::FreezeDay, 0.0, 0.0 };
    return { StreakDayAction::Break, 0.0, 0.0 };
}

// Settings a projection runs with; the Settings dialog fills this from its live widgets.
struct StreakProjectionInputs {
    bool saveEnabled = true;
    bool autoEnabled = true;
    bool freezeEnabled = true;
    bool timeMode = true;
    double baseSeconds = 360.0;
    int baseVideos = 1;
    double multiplier = 3.0;
    double increment = 1.0;
    int maxConsecutive = 7;
    bool carryProgress = false;
    bool consumeFirst = true;
    int freezeMaxStock = 2;
    int freezeBasePrice = 30;
    int freezePriceIncrement = 10;
    int freezePriceResetDays = 7;
};

struct StreakProjectionStep {
    int index = 0;
    QDate day;
    enum class Action { Freeze, AutoSave, Break };
    Action action = Action::AutoSave;
    bool debtFreezeUsed = false;
    double target = 0.0;
    double required = 0.0;
    int freezeStockBefore = 0;
    int freezePrice = -1;
};

struct StreakProjection {
    bool ok = false;
    bool timeMode = true;
    bool startsToday = true;
    QString stateSummary;
    QString resultSummary;
    QVector<StreakProjectionStep> steps;
};
