#pragma once
#include <QString>
#include <QStringList>
#include <QMetaType>
#include <QDate>
#include <QDateTime>
#include <QList>
#include <QTreeWidgetItem>

extern std::map<QString, int> ListColumns;
extern std::map<int, QString> ListColumns_reversed;
extern std::map<QString, int> sortingDict;
extern std::map<int, QString> sortingDict_reversed;
extern QStringList videoTypes;
extern QStringList svTypes;
extern const QStringList counterBonusMessages;

struct VideoWeightedData {
	int id;
	QString path;
	double views;
	double rating;
	double tagsWeight;
	double bpm;
	qint64 lastWatched = -1;   // Unix seconds; date_created when never watched, -1 = neither
	qint64 lastSkipped = -1;   // Unix seconds, -1 = never skipped / not picked
	// Staleness score in [0,1] when the caller already aggregated it (author pseudo-items
	// average their videos and leave the timestamps above at -1); -1 scores from the timestamps.
	double stalenessScore = -1.0;
};

struct NextVideoChoice {
	int id = -1;
	QString path;
	QString name;
	QString author;
	QString tags;
	QString type;
	QString lastWatched;
	int views = 0;
	double rating = 0.0;
	double probability = -1.0; // percent, -1 when not available
	double bpm = -1.0;
	int rarity = -1;            // 0=N, 1=R, 2=SR, 3=SSR, -1=disabled
	double rarityScore = 0.0;   // raw weighted score for potential debug/tooltip
	bool resetProgress = true;
};

struct AuthorVideoData {
	QString author;
	QList<VideoWeightedData> videos;
	QTreeWidgetItem* firstItem;
};

struct WatchStreak {
    int currentStreak = 0;
    int longestStreak = 0;
    QDate streakStartDate;         // first day of the current streak
    QDate lastWatchedDate;         // most recent watch date
    QDate longestStreakStartDate;  // earliest date of the longest streak
    QDate longestStreakEndDate;    // latest date of the longest streak
};

// Pending auto-save debt: the requirement on the day after a missed day.
// unit is "seconds" (time-target mode) or "videos" (completed-video mode).
struct StreakPendingDebt {
    bool valid = false;
    QDate savedDate;
    QString unit;
    double baseAmount = 0.0;
    double debtAmount = 0.0;
    double target = 0.0;   // normal target the debt is carried against
};

// Aggregated streak-save state used by the Stats panel and the at-risk checks.
struct StreakSaveInfo {
    bool enabled = false;
    bool autoSaveEnabled = false;
    bool freezeEnabled = false;
    bool timeMode = true;              // current base mode
    int freezeStock = 0;
    int freezeMaxStock = 0;
    int freezePrice = 0;
    int freezeConsecutive = 0;
    int counterPoints = 0;
    int autoSaveConsecutive = 0;
    int autoSaveMaxConsecutive = 0;
    double baseTargetSeconds = 0.0;    // time mode
    int baseTargetVideos = 1;          // video mode
    QString debtUnit;                  // "seconds" | "videos"; empty if no pending debt
    double debtBaseAmount = 0.0;       // base requirement captured when the debt was created
    double debtAmount = 0.0;
    double debtTarget = 0.0;           // normal escalated target, progress shown against it
    double debtCredited = 0.0;         // part of that target already banked (carry mode)
    double storedRequired = 0.0;       // base_amount + debt_amount
    QDate debtFromDate;
    double effectiveTargetSeconds = 0.0;
    int effectiveTargetVideos = 0;
    bool debtPaidToday = false;
    bool canBuyFreeze = false;
};

// The streak requirement in force on a day. Only the target named by timeMode decides
// the day, but both are kept so a logged day records a complete rule.
struct StreakRule {
    bool timeMode = true;
    double targetSeconds = 0.0;
    int targetVideos = 1;
};

// Rule equality is tolerated so a target typed as 5.000001 is still the same rule.
inline bool sameStreakRule(const StreakRule& a, const StreakRule& b)
{
    return a.timeMode == b.timeMode
        && a.targetVideos == b.targetVideos
        && qAbs(a.targetSeconds - b.targetSeconds) <= 1e-6;
}

// One row of the streak day log. The rule fields record the rule that was in force on
// that day when it was first logged and are never rewritten, so a later target change
// cannot re-judge a past day; the aggregate fields follow the watch history.
struct StreakDayRow {
    QDate day;
    bool timeMode = true;
    double targetSeconds = 0.0;
    int targetVideos = 1;
    double watchedSeconds = 0.0;
    int completedVideos = 0;
};

struct StreakRepairReport {
    bool ok = false;
    int scanned = 0;
    int corrected = 0;
    int inserted = 0;
    QString error;
};

// Personal Records
struct DayRecord {
    QDate date;
    int count = 0;
};
struct DayTimeRecord {
    QDate date;
    double seconds = 0.0;
};
struct SessionRecord {
    double sessionTime = 0.0;
    QString date;
    int videoCount = 0;
};
struct VideoRecord {
    QString name;
    QString author;
    int views = 0;
};
struct VideoTimeRecord {
    QString name;
    QString author;
    double totalTime = 0.0;
};
struct DiverseDayRecord {
    QDate date;
    int authorCount = 0;
};
// Library Health
struct NeglectedVideo {
    QString name;
    QString author;
    QDateTime dateCreated;
    int views = 0;
};

// Session History
struct SessionEntry {
    QDate date;
    QString videoName;
    QString author;
    double watchedTime = 0.0;
    double sessionTime = 0.0;
    bool completed = false;
};

// Session-level aggregate for two-level sessions table
struct SessionSummary {
    QDate date;
    double sessionTime = 0.0;
    int videoCount = 0;
    int sessionId = 0;
    QStringList categories;
};

// Heatmap configuration — single source of truth for month options
constexpr int kHeatmapMonthOptions[] = {3, 6, 12, 18, 24};
constexpr int kHeatmapMonthOptionCount = sizeof(kHeatmapMonthOptions) / sizeof(kHeatmapMonthOptions[0]);

inline int heatmapMonthsToComboIndex(int months) {
    int idx = 1; // default to 6 months
    for (int i = 0; i < kHeatmapMonthOptionCount; ++i) {
        if (kHeatmapMonthOptions[i] >= months) { idx = i; break; }
    }
    return idx;
}

struct WeightedBiasSettings {
	bool weighted_random_enabled = false;
	double bias_general = 0;
	double bias_views = 0;
	double bias_rating = 0;
	double bias_tags = 0;
	double bias_bpm = 0;
	double bias_staleness = 0;
	double staleness_skip_weight = 1.0; // 0 = ignore skips; a skip cancels up to this share of the bonus, scaled by the staleness bias
	double no_views_weight = 0;
	double no_rating_weight = 0;
	double no_tags_weight = 0;
};

namespace RandomModes {
	enum Mode {
		All = 0,
		Normal = 1,
		Filtered = 2,
	};
}

namespace NextVideoModes {
	enum Mode {
		Sequential = 0,
		Random = 1,
		SeriesRandom = 2,
	};
}

struct NextVideoSettings {
	RandomModes::Mode random_mode = RandomModes::Filtered;
	bool ignore_filters_and_defaults = false;
	QStringList vid_type_include = {};
	QStringList vid_type_exclude = {};
	bool next_video_is_sv = false;
	bool sv_is_available = false;
};

struct Tag {
	int id;
	QString name;
	int display_priority = 100;
	auto operator<=>(const Tag&) const = default;
};
Q_DECLARE_METATYPE(Tag);

uint qHash(const Tag& key);

struct TagRelation {
    int id;
    int video_id;
    int tag_id;
    auto operator<=>(const TagRelation&) const = default;
};

namespace CustomRoles {
    enum roles {
        id = Qt::UserRole,
        rating = Qt::UserRole+1,
        bpm = Qt::UserRole+2,
    };
}

//Database Paths
constexpr auto DATABASE_PATH = "res/database.db";
constexpr auto DATABASE_BACKUPS_PATH = "res/backups";

//Icons Paths
constexpr auto ICONS_PATH = "res/icons";
constexpr auto ANIMATED_ICONS_PATH = "res/icons/animated_icons";
constexpr auto NORMAL_ICONS_PATH = "res/icons/normal_icons";

//Cache Paths
constexpr auto ANIMATED_ICONS_CACHE_PATH = "res/cache/aicons_cache";
constexpr auto BEATS_CACHE_PATH = "res/cache/beats_cache";
constexpr auto THUMBNAILS_CACHE_PATH = "res/cache/thumbs_cache";

//Tools Paths
constexpr auto UTILS_PATH = "res/utils";
constexpr auto THUMBNAILS_PROGRAM_PATH = "res/utils/mtn-win64/bin/mtn.exe";

//Mascots Paths
constexpr auto MASCOTS_PATH = "res/mascots";
constexpr auto MODELS_PATH = "res/models";

//Sound Paths
constexpr auto SOUND_EFFECTS_PATH = "res/sound/effects";
constexpr auto SOUND_EFFECTS_SPECIAL_PATH = "res/sound/special";
constexpr auto SOUND_EFFECTS_INTRO_PATH = "res/sound/intro";
constexpr auto SOUND_EFFECTS_END_PATH = "res/sound/end";
