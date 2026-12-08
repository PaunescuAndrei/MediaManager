#pragma once
#include <string>
#include <QSqlDatabase>
#include <QTreeWidget>
#include <QSet>
#include "VideoData.h"
#include "sqlite3.h"
#include <tuple>
#include "definitions.h"

class sqliteDB {
public:
    QSqlDatabase db;
    QString location;
    sqliteDB(QString location, std::string conname = "");
    void enableForeignKeys();
    ~sqliteDB();
    void createTables();
    QList<QTreeWidgetItem*> getVideos(QString category);
    QVector<VideoData> getVideosData(QString category);
    VideoData getVideoData(QString path, QString category);
    QSet<Tag> getAllTags();
    QSet<Tag> getTags(int video_id);
    void insertTag(int video_id, int tag_id);
    void deleteExtraTags(int video_id, QSet<int> tags_id);
    QStringList getAuthors(QString category);
    QStringList getUniqueNames(QString category);
    QStringList getUniqueTags(QString category);
    QStringList getTypes(QString category);
    void setFilterSettings(QString value, QString category);
    QJsonObject getFilterSettings(QString category);
    QString getMainInfoValue(QString name, QString category, QString fallback = "");
    std::tuple<int, QString, QString, QString, QString> getCurrentVideo(QString category, std::tuple<int, QString, QString, QString, QString> fallback = { -1,"","","","" });
    QString getVideoProgress(int video_id, QString fallback = "");
    QString getVideoType(int video_id, QString fallback = "");
    int getVideoId(QString path, QString category);
    bool checkIfVideoInDB(QString path, QString category);
    int getVideosWatched(QString category, int fallback);
    double getAverageRating(QString category, double fallback);
    double getAverageRatingAuthor(QString author, QString category, double fallback = 0);
    int loadOrSaveDb(QSqlDatabase db, const char* zFilename, bool backup);
    void setMainInfoValue(QString name, QString category, QString value);
    void deleteVideo(int video_id);
    void updateWatchedState(int video_id, QString watched, bool increment = false, bool update_last_watched = false);
    void updateWatchedState(int video_id, double progress, QString watched, bool increment = false, bool update_last_watched = false);
    void incrementVideoViews(int video_id, int value, bool update_last_watched = false);
    void updateType(int video_id, QString type_val);
    void updateAuthor(int video_id, QString author);
    void updateName(int video_id, QString name);
    void updateRating(int video_id, double rating);
    void updateBpm(int video_id, double bpm);
    void setViews(int video_id, int value);
    void insertVideo(QString path, QString category, QString name, QString author = "", QString type = "");
    void updateVideoProgress(int video_id, double progress);
    void updateItem(int video_id, QString new_path = "", QString new_author = "", QString new_name = "", QString new_type = "", QString new_category = "", QString new_progress = "", QString new_watched = "", QString new_views = "", QString new_rating = "");
    QList<VideoWeightedData> getVideos(QString category, QJsonObject settings, bool firstOnly = false);
    void resetDB(QString category = "ALL");
    void resetWatched(QString category, double progress = 0, QString watched = "No");
    void resetWatched(QString category, QJsonObject settings, double progress = 0, QString watched = "No");
    int getVideoCount(QString category);
    int getTotalViews(const QString& category);
    QMap<double, int> getRatingDistribution();
    int getUnratedVideoCount();
    int getUniqueVideosWatched(QString category);
    int insertWatchHistory(int video_id, const QString& category, const QString& video_path,
        double watched_start, double watched_end, double watched_time,
        int session_id, bool completed = false);
    int upsertWatchHistory(int& ioRowId, int video_id, const QString& category, const QString& video_path,
        double watched_start, double watched_end, double watched_time,
        int session_id, bool completed = false);
    // Staleness-bias skip tracking: marks the given videos as skipped/not picked now by
    // writing videodetails.last_skipped with CURRENT_TIMESTAMP, exactly like last_watched.
    // One batched UPDATE per call.
    void recordChoiceSkipped(const QList<int>& videoIds);
    double getTotalWatchedTime();
    double getTotalWatchedTimeToday();
    double getTotalSessionTime();
    double getTotalSessionTimeToday();
    int getVideosWatchedToday(const QString& category);
    QVector<QPair<QDate, double>> getDailyWatchedHistory(int days);
    QVector<QPair<int, double>> getHourlyWatchedDistribution(int days = -1);
    QVector<QPair<QDate, int>> getDailyWatchedCount(int days);
    QVector<QPair<int, int>> getHourlyWatchedCount(int days = -1);
    QVector<QPair<int, double>> getDayOfWeekDistribution(int days = -1);
    QVector<QPair<int, int>> getDayOfWeekCount(int days = -1);
    WatchStreak getWatchStreak(const StreakRule& todayRule);
    int getStreakRunEndingAt(QDate endDate, const StreakRule& todayRule);

    // Streak saves (freezes bought with counter points, and auto time/video debt)
    int getStreakFreezeStock();
    QSet<QDate> getStreakSavedDates();
    StreakPendingDebt getPendingStreakDebt(QDate today);
    bool insertStreakFreezeStock(int pricePaid);
    bool consumeStreakFreeze(QDate savedDate);
    bool insertStreakAutoSave(QDate savedDate, const QString& unit, double baseAmount, double debtAmount,
        double target = 0.0);
    bool applyStreakAutoSave(QDate savedDate);
    bool resolveStreakAutoSave(QDate savedDate, bool paid);
    bool hasStreakSave(QDate savedDate);
    bool isStreakDaySaved(QDate savedDate);
    QPair<QString, QString> getStreakSaveKindStatus(QDate savedDate);
    double getWatchedSecondsOn(QDate date);
    int getCompletedVideosOn(QDate date);

    // Streak day log: the rule in force on each past day plus what was watched then.
    bool stampStreakDays(const QDate& from, const QDate& to, const StreakRule& rule);
    bool refreshStreakDayAggregates(const QDate& from, const QDate& to);
    bool backfillStreakDays(const StreakRule& currentRule);
    StreakRepairReport repairStreakDays(const StreakRule& currentRule);
    bool checkStreakDaysDensity(QString* warning);
    QVector<QPair<QString, int>> getTopAuthors(int limit, const QString& category);
    QVector<QPair<QString, double>> getTopAuthorsByRating(int limit, const QString& category);
    QVector<QPair<QString, double>> getAuthorCompletion(const QString& category);
    struct TopRatedUnwatched {
        QString author;
        int count = 0;
        double avgRating = 0.0;
    };
    QVector<TopRatedUnwatched> getTopRatedUnwatched(int limit, const QString& category);

    // Personal Records
    DayRecord getMostVideosInDay();
    DayTimeRecord getMostTimeInDay();
    SessionRecord getLongestSession();
    VideoRecord getMostViewedVideo();
    VideoTimeRecord getMostTimeSpentVideo();
    DiverseDayRecord getMostDiverseDay();

    // Library Health
    int getVideosAddedSince(int days);
    int getRatedVideoCount();
    int getDistinctAuthorCount(const QString& category);
    int getDistinctTypeCount(const QString& category);
    int getDistinctTagCount();
    QVector<NeglectedVideo> getMostNeglectedOldest(int limit, const QString& category);

    // Tags
    QVector<QPair<QString, int>> getTopTagsByViews(int limit, const QString& category);
    QVector<QPair<QString, double>> getTopTagsByWatchTime(int limit, const QString& category);
    QVector<QPair<QString, double>> getTagCompletion(const QString& category);
    QVector<QPair<QString, double>> getAverageRatingByTag(int limit, const QString& category);
    QStringList getUntappedTags(const QString& category);

    // Session management
    int insertSession(const QString& sessionStart);
    bool updateSessionEnd(int sessionId, const QString& sessionEnd, double sessionTime);
    void bumpSessionTime(int sessionId, double sessionTime);  // update session_time mid-session (checkpoint)
    void closeOrphanedSessions();  // close sessions left open by ungraceful exit

    // Session History
    QVector<SessionSummary> getRecentSessions(int limit = 50);
    QVector<SessionEntry> getSessionVideos(int sessionId);
    double getAverageSessionTime();
    double getAverageWatchedTime();
    double getAverageSessionsPerDay();
    double getAverageWatchTimePerDay();
    double getAverageSessionTimePerDay();
    double getAverageCompletedPerDay();
    std::tuple<int, int, double, double> getSessionSummaryStats(int sessionId, double minWatchSeconds = 0.0);
    QStringList getSessionCategories(int sessionId);  // distinct categories watched in this session

    int getTotalWatchDays();
    QDateTime getFirstWatchDate();
    qint64 vacuumDB();

private:
    QVector<StreakDayRow> loadStreakDays();
    // A day is qualified when a save covers it or when the rule logged for that day was met.
    static bool isStreakDayQualified(const StreakDayRow& row, const QSet<QDate>& savedDates);
    // Every day that counts for the streak, including today judged live against todayRule.
    QSet<QDate> qualifiedStreakDates(const StreakRule& todayRule, const QDate& today);
    // The rule columns are only set when the row is created.
    bool upsertStreakDay(const QDate& day, const StreakRule& rule, double watchedSeconds,
        int completedVideos, QString* error);
};

