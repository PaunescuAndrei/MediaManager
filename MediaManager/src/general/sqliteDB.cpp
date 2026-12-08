#include "stdafx.h"
#include "sqliteDB.h"
#include <QSqlDatabase>
#include <QSqlQuery>
#include "utils.h"
#include <QSqlError>
#include <QSqlDriver>
#include <algorithm>
#include "TreeWidgetItem.h"
#include "MainApp.h"
#include <QJsonObject>
#include <QJsonDocument>
#include "VideoData.h"

sqliteDB::sqliteDB(QString location, std::string conname) {
    // In the constructor or initialization function of that object      
    this->db = QSqlDatabase::addDatabase("QSQLITE", conname.c_str());
    this->location = location;
    this->db.setDatabaseName(location);
    if (!this->db.open())  // open it and keep it opened
    {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Error opening database at: %1 with connection: %2").arg(location, QString::fromStdString(conname)), "Database", location);
            qMainApp->showErrorMessage("Error oppening database.");
        }
    }

    this->enableForeignKeys();
    // WAL mode disabled — needs proper checkpointing and -wal/-shm cleanup before enabling
    //QSqlQuery walQuery = QSqlQuery(QStringLiteral("PRAGMA journal_mode = WAL;"), this->db);
    //walQuery.exec();
    this->createTables();

    // Close any sessions left open by an ungraceful prior exit
    this->closeOrphanedSessions();
}

void sqliteDB::enableForeignKeys()
{
    QSqlQuery query(this->db);
    query.prepare("PRAGMA foreign_keys = ON;");
    query.exec();
}

QList<QTreeWidgetItem*> sqliteDB::getVideos(QString category) {
    QSqlQuery query = QSqlQuery(this->db);

    QString query_string = "SELECT v.id,v.path,GROUP_CONCAT(t.name, ', ' ORDER BY t.display_priority ASC, t.id) AS tags,v.type,v.watched,v.views,v.rating,v.author,v.name, datetime(v.date_created, 'localtime'), datetime(v.last_watched, 'localtime'), v.bpm from videodetails v "
        "LEFT JOIN tags_relations tr ON v.id = tr.video_id "
        "LEFT JOIN tags t ON tr.tag_id = t.id WHERE v.category = :category "
        "GROUP BY v.id; ";

    query.prepare(query_string);
    query.bindValue(":category", category);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at getVideos (%1): %2").arg(category, query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("getVideos " + category + " " + query.lastError().text());
        }
    }
    QList<QTreeWidgetItem*> itemlist = QList<QTreeWidgetItem*>();
    while (query.next()) {
        int id = query.value(0).toInt();
        QString path = query.value(1).toString();
        QString tags = query.value(2).toString();
        QString type = query.value(3).toString();
        if (type.isEmpty()) {
            type = "None";
        }
        QString watched = query.value(4).toString();
        QString views = query.value(5).toString();
        double rating = query.value(6).toDouble();
        QString author = query.value(7).toString();
        QString name = query.value(8).toString();
        QDateTime date_created = query.value(9).toDateTime();
        QDateTime last_watched = query.value(10).toDateTime();
        double bpm = -1.0;
        if (!query.value(11).isNull()) {
            bpm = query.value(11).toDouble();
        }

        TreeWidgetItem* item = new TreeWidgetItem(nullptr);
        item->setData(ListColumns["AUTHOR_COLUMN"], Qt::DisplayRole, author);
        item->setData(ListColumns["NAME_COLUMN"], Qt::DisplayRole, name);
        item->setData(ListColumns["PATH_COLUMN"], Qt::DisplayRole, path);
        item->setData(ListColumns["TAGS_COLUMN"], Qt::DisplayRole, tags);
        item->setData(ListColumns["TYPE_COLUMN"], Qt::DisplayRole, type);
        item->setData(ListColumns["WATCHED_COLUMN"], Qt::DisplayRole, watched);
        item->setData(ListColumns["VIEWS_COLUMN"], Qt::DisplayRole, views);
        item->setData(ListColumns["DATE_CREATED_COLUMN"], Qt::DisplayRole, date_created);
        item->setData(ListColumns["LAST_WATCHED_COLUMN"], Qt::DisplayRole, last_watched);
        item->setData(ListColumns["PATH_COLUMN"], CustomRoles::id, id);
        item->setData(ListColumns["RATING_COLUMN"], CustomRoles::rating, rating);
        if (bpm >= 0) {
            item->setData(ListColumns["BPM_COLUMN"], Qt::DisplayRole, QString::number(static_cast<int>(std::round(bpm))));
            item->setData(ListColumns["BPM_COLUMN"], CustomRoles::bpm, bpm);
        } else {
            item->setData(ListColumns["BPM_COLUMN"], Qt::DisplayRole, QVariant());
            item->setData(ListColumns["BPM_COLUMN"], CustomRoles::bpm, -1.0);
        }
        itemlist.append(item);
    }
    return itemlist;
}

QVector<VideoData> sqliteDB::getVideosData(QString category) {
    QSqlQuery query = QSqlQuery(this->db);

    QString query_string = "SELECT v.id,v.path,GROUP_CONCAT(t.name, ', ' ORDER BY t.display_priority ASC, t.id) AS tags,v.type,v.watched,v.views,v.rating,v.author,v.name, datetime(v.date_created, 'localtime'), datetime(v.last_watched, 'localtime'), v.bpm from videodetails v "
        "LEFT JOIN tags_relations tr ON v.id = tr.video_id "
        "LEFT JOIN tags t ON tr.tag_id = t.id WHERE v.category = :category "
        "GROUP BY v.id; ";

    query.prepare(query_string);
    query.bindValue(":category", category);
    QVector<VideoData> result;
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at getVideosData (%1): %2").arg(category, query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("getVideosData " + category + " " + query.lastError().text());
        }
        return result;
    }

    result.reserve(query.size() > 0 ? query.size() : 0);
    while (query.next()) {
        VideoData row;
        row.id = query.value(0).toInt();
        row.path = query.value(1).toString();
        row.tags = query.value(2).toString();
        row.type = query.value(3).toString();
        if (row.type.isEmpty()) {
            row.type = "None";
        }
        row.watched = query.value(4).toString();
        row.views = query.value(5).toString();
        row.rating = query.value(6).toDouble();
        row.author = query.value(7).toString();
        row.name = query.value(8).toString();
        row.dateCreated = query.value(9).toDateTime();
        row.lastWatched = query.value(10).toDateTime();
        if (!query.value(11).isNull()) {
            row.bpm = query.value(11).toDouble();
        } else {
            row.bpm = -1.0;
        }
        result.push_back(std::move(row));
    }
    return result;
}

VideoData sqliteDB::getVideoData(QString path, QString category)
{
    VideoData video = VideoData();
    QSqlQuery query = QSqlQuery(this->db);

    QString query_string = "SELECT v.id,v.path,GROUP_CONCAT(t.name, ', ' ORDER BY t.display_priority ASC, t.id) AS tags,v.type,v.watched,v.views,v.rating,v.author,v.name, datetime(v.date_created, 'localtime'), datetime(v.last_watched, 'localtime'), v.bpm from videodetails v "
        "LEFT JOIN tags_relations tr ON v.id = tr.video_id "
        "LEFT JOIN tags t ON tr.tag_id = t.id WHERE v.path = :path and v.category = :category"
        "GROUP BY v.id; ";

    query.prepare(query_string);
    query.bindValue(":path", path);
    query.bindValue(":category", category);

    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at getVideoData (%1, %2): %3").arg(path, category, query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("getVideoData " + path + category + " " + query.lastError().text());
        }
    }
    bool found = query.first();
    if (found == true) {
        video.id = query.value(0).toInt();
        video.path = query.value(1).toString();
        video.tags = query.value(2).toString();
        video.type = query.value(3).toString();
        if (video.type.isEmpty()) {
            video.type = "None";
        }
        video.watched = query.value(4).toString();
        video.views = query.value(5).toString();
        video.rating = query.value(6).toDouble();
        video.author = query.value(7).toString();
        video.name = query.value(8).toString();
        video.dateCreated = query.value(9).toDateTime();
        video.lastWatched = query.value(10).toDateTime();
        if (!query.value(11).isNull()) {
            video.bpm = query.value(11).toDouble();
        } else {
            video.bpm = -1.0;
        }
    }
    return video;
}

QSet<Tag> sqliteDB::getAllTags() {
    QSqlQuery query = QSqlQuery(this->db);
    QString query_string = "SELECT id, name, display_priority from tags";
    QSet<Tag> tags = QSet<Tag>();

    query.prepare(query_string);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at getAllTags: %1").arg(query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("getAllTags " + query.lastError().text());
        }
    }
    while (query.next())
    {
        int id = query.value(0).toInt();
        QString name = query.value(1).toString();
        int display_priority = query.value(2).toInt();
        tags.insert({ id,name,display_priority });
    }
    return tags;
}

QSet<Tag> sqliteDB::getTags(int video_id) {
    QSqlQuery query = QSqlQuery(this->db);
    QString query_string = "SELECT t.id, t.name, t.display_priority from tags t JOIN tags_relations tr ON t.id = tr.tag_id AND tr.video_id = :video_id ;";
    //QString query_string_excluded = "SELECT t.id, t.name, t.display_priority from tags t LEFT JOIN tags_relations tr ON t.id = tr.tag_id AND tr.video_id = :video_id WHERE tr.video_id IS NULL; ";
    QSet<Tag> tags = QSet<Tag>();

    query.prepare(query_string);
    query.bindValue(":video_id", video_id);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at getTags (%1): %2").arg(QString::number(video_id), query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("getTags " + QString::number(video_id) + " " + query.lastError().text());
        }
    }
    while (query.next())
    {
        int id = query.value(0).toInt();
        QString name = query.value(1).toString();
        int display_priority = query.value(2).toInt();
        tags.insert({ id,name,display_priority });
    }
    return tags;
}

void sqliteDB::insertTag(int video_id, int tag_id) {
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral("INSERT OR IGNORE INTO tags_relations(video_id,tag_id) VALUES(?, ?)"));
    query.addBindValue(video_id);
    query.addBindValue(tag_id);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at insertTag (%1, %2): %3").arg(QString::number(video_id), QString::number(tag_id), query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("insertTag " + QString::number(video_id) + QString::number(tag_id) + " " + query.lastError().text());
        }
    }
}

void sqliteDB::deleteExtraTags(int video_id, QSet<int> tags_id) {
    QSqlQuery query = QSqlQuery(this->db);
    QStringList tags_id_stringlist = QStringList();
    for (auto& tag_id : tags_id) {
        tags_id_stringlist << QStringLiteral("\'%1\'").arg(QString::number(tag_id));
    }
    query.prepare(QStringLiteral("DELETE FROM tags_relations WHERE video_id = ? AND tag_id NOT IN (%1)").arg(tags_id_stringlist.join(",")));
    query.addBindValue(video_id);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at deleteExtraTags (%1): %2").arg(QString::number(video_id), query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("deleteExtraTags " + QString::number(video_id) + " " + query.lastError().text());
        }
    }
}

QStringList sqliteDB::getAuthors(QString category) {
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral("SELECT DISTINCT author from videodetails where category = ? ORDER BY author"));
    query.addBindValue(category);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at getAuthors (%1): %2").arg(category, query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("getAuthors " + category + " " + query.lastError().text());
        }
    }
    QStringList itemlist = QStringList();
    while (query.next()) {
        QString author = query.value(0).toString();
        itemlist.append(author);
    }
    return itemlist;
}

QStringList sqliteDB::getUniqueNames(QString category) {
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral("SELECT DISTINCT name from videodetails where category = ? ORDER BY name"));
    query.addBindValue(category);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at getUniqueNames (%1): %2").arg(category, query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("getUniqueNames " + category + " " + query.lastError().text());
        }
    }
    QStringList itemlist = QStringList();
    while (query.next()) {
        QString name = query.value(0).toString();
        itemlist.append(name);
    }
    return itemlist;
}

QStringList sqliteDB::getUniqueTags(QString category) {
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral("SELECT DISTINCT name from tags"));
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at getUniqueTags (%1): %2").arg(category, query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("getUniqueTags " + category + " " + query.lastError().text());
        }
    }
    QStringList itemlist = QStringList();
    while (query.next()) {
        QString name = query.value(0).toString();
        itemlist.append(name);
    }
    return itemlist;
}

QStringList sqliteDB::getTypes(QString category) {
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral("SELECT DISTINCT type from videodetails where category = ? ORDER BY type"));
    query.addBindValue(category);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at getTypes (%1): %2").arg(category, query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("getTypes " + category + " " + query.lastError().text());
        }
    }
    QStringList itemlist = QStringList();
    while (query.next()) {
        QString type = query.value(0).toString();
        itemlist.append(type);
    }
    return itemlist;
}

void sqliteDB::setFilterSettings(QString value, QString category) {
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral("INSERT OR REPLACE INTO maininfo(name, value, category) VALUES(\"FilterSettings\",?,?)"));
    if (value.isEmpty())
        query.addBindValue(QVariant(QVariant::String));
    else
        query.addBindValue(value);
    query.addBindValue(category);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at setFilterSettings (%2, %3): %1").arg(query.lastError().text(), category, value), "Database", query.lastError().text());
            qMainApp->showErrorMessage("setFilterSettings " + category + value + " " + query.lastError().text());
        }
    }
}

QJsonObject sqliteDB::getFilterSettings(QString category) {
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral("SELECT value from maininfo WHERE name == \"FilterSettings\" AND category == ?"));
    query.addBindValue(category);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at getFilterSettings (%1): %2").arg(category, query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("getFilterSettings " + category + " " + query.lastError().text());
        }
    }
    bool found = query.first();
    if (found == true)
        return QJsonDocument::fromJson(query.value(0).toString().toUtf8()).object();
    else
        return QJsonObject();
}

QString sqliteDB::getVideoProgress(int video_id, QString fallback) {
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral("SELECT progress from videodetails WHERE id = ?"));
    query.addBindValue(video_id);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at getVideoProgress (%1): %2").arg(QString::number(video_id), query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("getVideoProgress " + QString::number(video_id) + " " + query.lastError().text());
        }
    }
    bool found = query.first();
    if (found == true)
        return query.value(0).toString();
    else
        return fallback;
}

QString sqliteDB::getVideoType(int video_id, QString fallback) {
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral("SELECT type from videodetails WHERE id = ?"));
    query.addBindValue(video_id);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at getVideoType (%1): %2").arg(QString::number(video_id), query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("getVideoType " + QString::number(video_id) + " " + query.lastError().text());
        }
    }
    if (query.first())
        return query.value(0).toString();
    else
        return fallback;
}

int sqliteDB::getVideoId(QString path, QString category) {
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral("SELECT id from videodetails WHERE path = ? and category = ?"));
    query.addBindValue(path);
    query.addBindValue(category);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at getVideoId (%1, %2): %3").arg(path, category, query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("getVideoId " + path + category + " " + query.lastError().text());
        }
    }
    bool found = query.first();
    if (found == true)
        return query.value(0).toInt();
    else
        return -1;
}

bool sqliteDB::checkIfVideoInDB(QString path, QString category) {
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral("SELECT path from videodetails WHERE path = ? and category = ?"));
    query.addBindValue(path);
    query.addBindValue(category);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at checkIfVideoInDB (%1, %2): %3").arg(path, category, query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("checkIfVideoInDB " + path + category + " " + query.lastError().text());
        }
    }
    bool found = query.first();
    if (found == true)
        return true;
    else
        return false;

}

int sqliteDB::getVideosWatched(QString category, int fallback) {
    QSqlQuery query = QSqlQuery(this->db);
    if (category == "ALL")
        query.prepare(QStringLiteral("SELECT SUM(views) FROM videodetails;"));
    else {
        query.prepare(QStringLiteral("SELECT SUM(views) FROM videodetails where category = ?;"));
        query.addBindValue(category);
    }
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at getVideosWatched (%1): %2").arg(category, query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("getVideosWatched " + category + " " + query.lastError().text());
        }
    }
    bool found = query.first();
    if (found == true)
        return query.value(0).toInt();
    else
        return fallback;
}

double sqliteDB::getAverageRating(QString category, double fallback) {
    QSqlQuery query = QSqlQuery(this->db);
    if (category == "ALL")
        query.prepare(QStringLiteral("SELECT AVG(NULLIF(rating, 0)) FROM videodetails;"));
    else {
        query.prepare(QStringLiteral("SELECT AVG(NULLIF(rating, 0)) FROM videodetails where category = ?;"));
        query.addBindValue(category);
    }
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at getAverageRating (%1): %2").arg(category, query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("getAverageRating " + category + " " + query.lastError().text());
        }
    }
    bool found = query.first();
    if (found == true)
        return query.value(0).toDouble();
    else
        return fallback;
}

double sqliteDB::getAverageRatingAuthor(QString author, QString category, double fallback) {
    QSqlQuery query = QSqlQuery(this->db);
    if (category == "ALL")
        query.prepare(QStringLiteral("SELECT AVG(NULLIF(rating, 0)) FROM videodetails where rating > 0 and author = ?;"));
    else {
        query.prepare(QStringLiteral("SELECT AVG(NULLIF(rating, 0)) FROM videodetails where rating > 0 and category = ? and author = ?;"));
        query.addBindValue(category);
    }
    query.addBindValue(author);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at getAverageRatingAuthor (%1, %2): %3").arg(author, category, query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("getAverageRatingAuthor " + author + category + " " + query.lastError().text());
        }
    }
    bool found = query.first();
    if (found == true)
        return query.value(0).toDouble();
    else
        return fallback;
}

void sqliteDB::setMainInfoValue(QString name, QString category, QString value) {
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral("INSERT OR REPLACE INTO maininfo(name, category, value) VALUES(?, ?, ?)"));
    query.addBindValue(name);
    query.addBindValue(category);
    if (value.isEmpty())
        query.addBindValue(QVariant(QVariant::String));
    else
        query.addBindValue(value);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at setMainInfoValue (%1, %2, %3): %4").arg(name, category, value, query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("setMainInfoValue " + name + category + value + " " + query.lastError().text());
        }
    }
}

void sqliteDB::deleteVideo(int video_id) {
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral("DELETE FROM videodetails WHERE id = ?"));
    query.addBindValue(video_id);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at deleteVideo (%1): %2").arg(QString::number(video_id), query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("deleteVideo " + QString::number(video_id) + " " + query.lastError().text());
        }
    }
}

void sqliteDB::updateWatchedState(int video_id, double progress, QString watched, bool increment, bool update_last_watched) {
    QSqlQuery query = QSqlQuery(this->db);
    QString main_query_string = "UPDATE videodetails SET progress=?, watched=?";
    QString views_increment_string = increment ? ", views = views + 1" : "";
    QString update_last_watched_string = (update_last_watched) ? ", last_watched = CURRENT_TIMESTAMP" : "";
    QString end_query_string = " WHERE id = ?";
    QString final_string = main_query_string % views_increment_string % update_last_watched_string % end_query_string;
    query.prepare(final_string);
    query.addBindValue(QString::number(progress, 'f', 4));
    query.addBindValue(watched);
    query.addBindValue(video_id);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at updateWatchedState (%1, %2, %3, %4): %5").arg(QString::number(video_id), QString::number(progress), QString::number(increment), QString::number(update_last_watched), query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("updateWatchedState " + QString::number(video_id) + QString::number(progress) + QString::number(increment) + QString::number(update_last_watched) + " " + query.lastError().text());
        }
    }
}

void sqliteDB::updateWatchedState(int video_id, QString watched, bool increment, bool update_last_watched) {
    QSqlQuery query = QSqlQuery(this->db);
    QString main_query_string = "UPDATE videodetails SET watched=?";
    QString views_increment_string = increment ? ", views = views + 1" : "";
    QString update_last_watched_string = (update_last_watched) ? ", last_watched = CURRENT_TIMESTAMP" : "";
    QString end_query_string = " WHERE id = ?";
    QString final_string = main_query_string % views_increment_string % update_last_watched_string % end_query_string;
    query.prepare(final_string);
    query.addBindValue(watched);
    query.addBindValue(video_id);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at updateWatchedState (%1, %2, %3): %4").arg(QString::number(video_id), QString::number(increment), QString::number(update_last_watched), query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("updateWatchedState " + QString::number(video_id) + QString::number(increment) + QString::number(update_last_watched) + " " + query.lastError().text());
        }
    }
}

void sqliteDB::updateType(int video_id, QString type_val) {
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral("UPDATE videodetails SET type=? WHERE id = ?"));
    query.addBindValue(type_val);
    query.addBindValue(video_id);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at updateType (%1, %2): %3").arg(QString::number(video_id), type_val, query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("updateType " + QString::number(video_id) + type_val + " " + query.lastError().text());
        }
    }
}

void sqliteDB::updateAuthor(int video_id, QString author) {
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral("UPDATE videodetails SET author=? WHERE id = ?"));
    query.addBindValue(author);
    query.addBindValue(video_id);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at updateAuthor (%1, %2): %3").arg(QString::number(video_id), author, query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("updateAuthor " + QString::number(video_id) + author + " " + query.lastError().text());
        }
    }
}

void sqliteDB::updateName(int video_id, QString name) {
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral("UPDATE videodetails SET name=? WHERE id = ?"));
    query.addBindValue(name);
    query.addBindValue(video_id);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at updateName (%1, %2): %3").arg(QString::number(video_id), name, query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("updateName " + QString::number(video_id) + name + " " + query.lastError().text());
        }
    }
}

void sqliteDB::updateRating(int video_id, double rating) {
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral("UPDATE videodetails SET rating=? WHERE id = ?"));
    query.addBindValue(QString::number(rating));
    query.addBindValue(video_id);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at updateRating (%1, %2): %3").arg(QString::number(video_id), QString::number(rating), query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("updateRating " + QString::number(video_id) + QString::number(rating) + " " + query.lastError().text());
        }
    }
}

void sqliteDB::updateBpm(int video_id, double bpm) {
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral("UPDATE videodetails SET bpm=? WHERE id = ?"));
    if (bpm < 0) {
        query.addBindValue(QVariant(QVariant::Double));
    } else {
        query.addBindValue(QString::number(bpm));
    }
    query.addBindValue(video_id);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at updateBpm (%1, %2): %3").arg(QString::number(video_id), QString::number(bpm), query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("updateBpm " + QString::number(video_id) + QString::number(bpm) + " " + query.lastError().text());
        }
    }
}

void sqliteDB::setViews(int video_id, int value) {
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral("UPDATE videodetails SET views = ? WHERE id = ?"));
    query.addBindValue(QString::number(value));
    query.addBindValue(video_id);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at setViews (%1, %2): %3").arg(QString::number(video_id), QString::number(value), query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("setViews " + QString::number(video_id) + QString::number(value) + " " + query.lastError().text());
        }
    }
}

void sqliteDB::incrementVideoViews(int video_id, int value, bool update_last_watched) {
    QSqlQuery query = QSqlQuery(this->db);
    QString main_query_string = "UPDATE videodetails SET views = views + ?";
    QString update_last_watched_string = (update_last_watched) ? ", last_watched = CURRENT_TIMESTAMP" : "";
    QString end_query_string = " WHERE id = ?";
    QString final_string = main_query_string % update_last_watched_string % end_query_string;
    query.prepare(final_string);

    query.addBindValue(QString::number(value));
    query.addBindValue(video_id);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at incrementVideoViews (%1, %2, %3): %4").arg(QString::number(video_id), QString::number(value), QString::number(update_last_watched), query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("incrementVideoViews " + QString::number(video_id) + QString::number(value) + QString::number(update_last_watched) + " " + query.lastError().text());
        }
    }
}

// No explicit transaction here: the skipped-current-video call site runs inside NextVideo's
// open transaction, where a nested db.transaction() would fail; the dialog-session call sites
// run outside any transaction. One statement per batch is atomic on its own.
// last_skipped stores CURRENT_TIMESTAMP (UTC) exactly like last_watched; the pool query renders
// it with 'localtime' like every other timestamp column.
void sqliteDB::recordChoiceSkipped(const QList<int>& videoIds) {
    if (videoIds.isEmpty()) return;
    QSqlQuery query = QSqlQuery(this->db);
    QString placeholders;
    for (int i = 0; i < videoIds.size(); ++i) {
        if (i > 0) placeholders += QStringLiteral(", ");
        placeholders += '?';
    }
    query.prepare(QStringLiteral("UPDATE videodetails SET last_skipped = CURRENT_TIMESTAMP WHERE id IN (%1)").arg(placeholders));
    // addBindValue advances the bind counter; bindValue(int) does not, so mixing the two
    // mis-binds the statement — the first id would overwrite the placeholder bound before it.
    for (int videoId : videoIds) {
        query.addBindValue(videoId);
    }
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at recordChoiceSkipped (%1 ids): %2")
                .arg(videoIds.size()).arg(query.lastError().text()), "Database", query.lastError().text());
        }
    }
}

void sqliteDB::insertVideo(QString path, QString category, QString name, QString author, QString type) {
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral("INSERT OR IGNORE INTO videodetails(path, category, type, author, name) VALUES(?, ?, ?, ?, ?)"));
    query.addBindValue(path);
    query.addBindValue(category);
    query.addBindValue(type);
    query.addBindValue(author);
    query.addBindValue(name);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at insertVideo (%1, %2, %3, %4, %5): %6").arg(path, category, name, author, type, query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("insertVideo " + path + category + name + author + type + " " + query.lastError().text());
        }
    }
}

QString sqliteDB::getMainInfoValue(QString name, QString category, QString fallback) {
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral("SELECT value from maininfo WHERE name = ? AND category = ?"));
    query.addBindValue(name);
    query.addBindValue(category);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at getMainInfoValue (%1, %2): %3").arg(name, category, query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("getMainInfoValue " + name + category + " " + query.lastError().text());
        }
    }
    bool found = query.first();
    if (found == true)
        return query.value(0).toString();
    else
        return fallback;
}

std::tuple<int, QString, QString, QString, QString> sqliteDB::getCurrentVideo(QString category, std::tuple<int, QString, QString, QString, QString> fallback) {
    QSqlQuery query = QSqlQuery(this->db);

    QString query_string = "SELECT vd.id, mi.value, vd.name, vd.author, GROUP_CONCAT(t.name, ', ' ORDER BY t.display_priority ASC, t.id) AS tags FROM maininfo mi "
        "LEFT JOIN videodetails vd ON mi.value = vd.path "
        "LEFT JOIN tags_relations tr ON vd.id = tr.video_id "
        "LEFT JOIN tags t ON tr.tag_id = t.id "
        "WHERE mi.category = ? and mi.name = \'current\';";

    query.prepare(query_string);
    query.addBindValue(category);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at getCurrentVideo (%1): %2").arg(category, query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("getCurrentVideo " + category + " " + query.lastError().text());
        }
    }
    bool found = query.first();
    if (found == true)
        return std::tuple<int, QString, QString, QString, QString>{query.value(0).toInt(), query.value(1).toString(), query.value(2).toString(), query.value(3).toString(), query.value(4).toString()};
    else
        return fallback;
}

// Unix seconds come straight out of SQLite, -1 for NULL/unparseable. last_watched falls back
// to date_created, so a never-watched video is aged from when it was added instead of being
// scored as maximally stale. QDateTime::fromString costs ~48 us per call, which made this
// query take 50-70 ms for a 1.1-1.4k-video pool; strftime avoids that and the 'localtime'
// round trip. COALESCE evaluates the fallback only for the rows that lack a watch date.
QList<VideoWeightedData> sqliteDB::getVideos(QString category, QJsonObject settings, bool firstOnly) {
    QSqlQuery query = QSqlQuery(this->db);
    QString main_query_string = "SELECT v.id, v.path,SUM(t.weight) AS tags, v.views, v.rating, v.bpm,"
        " COALESCE(strftime('%s', v.last_watched), strftime('%s', v.date_created)) AS last_watched,"
        " strftime('%s', v.last_skipped) AS last_skipped"
        " FROM videodetails v";
    QString join_query_string = " LEFT JOIN tags_relations tr ON v.id = tr.video_id "
        "LEFT JOIN tags t ON tr.tag_id = t.id";
    QString category_query_string = " WHERE v.category == :cat_bound_value";
    QString rating_query_string = QStringLiteral(" AND (v.rating %1 %2 %3)").arg(settings.value("rating_mode").toString(), settings.value("rating").toString(), utils::text_to_bool(settings.value("include_unrated").toString().toStdString()) ? "OR rating == 0" : "");
    QString views_query_string = QStringLiteral(" AND v.views %1 %2").arg(settings.value("views_mode").toString(), settings.value("views").toString());
    // LIMIT 1 lets callers that only need "is the pool non-empty" stop after the first
    // group: 0.03 ms instead of 1.5 ms.
    QString end_query_string = firstOnly ? " GROUP BY v.id LIMIT 1; " : " GROUP BY v.id; ";

    QString authors_query_string;
    QJsonArray authors_values = settings.value("authors").toArray();
    QStringList authors;
    for (QJsonValue value : authors_values) {
        if (value == "All") {
            authors.clear();
            break;
        }
        authors << QStringLiteral("\'%1\'").arg(value.toString());
    }
    if (authors.isEmpty())
        authors_query_string = "";
    else
        authors_query_string = QStringLiteral(" AND v.author in (%1)").arg(authors.join(","));

    QString tags_query_string_join;
    QString tags_query_string_where;
    QJsonArray tags_values = settings.value("tags").toArray();
    QStringList tags;
    bool no_tags = false;
    for (QJsonValue value : tags_values) {
        if (value == "All") {
            tags.clear();
            break;
        }
        if (value == "None") {
            no_tags = true;
            continue;
        }
        tags << QStringLiteral("\'%1\'").arg(value.toString());
    }
    if (tags.isEmpty()) {
        tags_query_string_join = "";
        tags_query_string_where = "";

    }
    else {
        //tags_query_string_join = " LEFT JOIN tags_relations tr ON v.id = tr.video_id";
        QString no_tags_query = (no_tags) ? "OR tr.tag_id IS NULL" : "";
        tags_query_string_where = QStringLiteral(" AND (tr.tag_id in (%1) %2)").arg(tags.join(","), no_tags_query);
    }

    QString types_query_string;
    QJsonArray types_include_values = settings.value("types_include").toArray();
    QJsonArray types_exclude_values = settings.value("types_exclude").toArray();
    QStringList types_include;
    QStringList types_exclude;
    for (QJsonValue value : types_include_values) {
        if (value == "All") {
            types_include.clear();
            break;
        }
        types_include << QStringLiteral("\'%1\'").arg(value.toString());
    }
    for (QJsonValue value : types_exclude_values) {
        types_exclude << QStringLiteral("\'%1\'").arg(value.toString());
    }
    if (types_include.isEmpty())
        types_query_string = "";
    else
        types_query_string = QStringLiteral(" AND v.type in (%1)").arg(types_include.join(","));
    if (not types_exclude.isEmpty()) {
        types_query_string += QStringLiteral(" AND v.type not in (%1)").arg(types_exclude.join(","));
    }

    QString watched_query_string;
    QJsonArray watched_values = settings.value("watched").toArray();
    QStringList watched;
    for (QJsonValue value : watched_values) {
        if (value == "All") {
            watched.clear();
            break;
        }
        watched << QStringLiteral("\'%1\'").arg(value.toString());
    }
    if (watched.isEmpty())
        watched_query_string = "";
    else
        watched_query_string = QStringLiteral(" AND v.watched in (%1)").arg(watched.join(","));

    QString final_query_string = main_query_string % join_query_string % tags_query_string_join % category_query_string % tags_query_string_where % authors_query_string % types_query_string % watched_query_string % rating_query_string % views_query_string % end_query_string;
    query.prepare(final_query_string);
    query.bindValue(":cat_bound_value", category);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at getVideos (%1): %2").arg(category, query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("getVideos " + category + " " + query.lastError().text());
        }
    }
    QList<VideoWeightedData> videolist = QList<VideoWeightedData>();
    while (query.next()) {
        VideoWeightedData video;
        video.id = query.value(0).toInt();
        video.path = query.value(1).toString();
        video.views = query.value(3).toDouble();
        video.rating = query.value(4).toDouble();
        video.tagsWeight = query.value(2).toDouble();
        video.bpm = query.value(5).toDouble();
        const QVariant lastWatched = query.value(6);
        const QVariant lastSkipped = query.value(7);
        video.lastWatched = lastWatched.isNull() ? -1 : lastWatched.toLongLong();
        video.lastSkipped = lastSkipped.isNull() ? -1 : lastSkipped.toLongLong();
        videolist.append(video);
    }
    return videolist;
}

void sqliteDB::updateVideoProgress(int video_id, double progress)
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral("UPDATE videodetails SET progress=? WHERE id = ?"));
    query.addBindValue(QString::number(progress, 'f', 4));
    query.addBindValue(video_id);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at updateVideoProgress (%1): %2").arg(QString::number(video_id), query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("updateVideoProgress " + QString::number(video_id) + " " + query.lastError().text());
        }
    }
}

void sqliteDB::updateItem(int video_id, QString new_path, QString new_author, QString new_name, QString new_type, QString new_category, QString new_progress, QString new_watched, QString new_views, QString new_rating) {
    QSqlQuery query = QSqlQuery(this->db);
    QString main_query_string = "UPDATE videodetails SET";
    QStringList mid_string_list = QStringList();

    if (!new_path.isEmpty()) mid_string_list.append(" path=(:new_path_)");
    if (!new_author.isEmpty()) mid_string_list.append(" author=(:new_author_)");
    if (!new_name.isEmpty()) mid_string_list.append(" name=(:new_name_)");
    if (!new_type.isEmpty()) mid_string_list.append(" type=(:new_type_)");
    if (!new_category.isEmpty()) mid_string_list.append(" category=(:new_category_)");
    if (!new_progress.isEmpty()) mid_string_list.append(" progress=(:new_progress_)");
    if (!new_watched.isEmpty()) mid_string_list.append(" watched=(:new_watched_)");
    if (!new_views.isEmpty()) mid_string_list.append(" views=(:new_views_)");
    if (!new_rating.isEmpty()) mid_string_list.append(" rating=(:new_rating_)");
    QString end_query_string = " WHERE id = (:video_id_)";

    QString mid_string = mid_string_list.join(",");
    if (mid_string.isEmpty())
        return;
    QString final_query_string = main_query_string % mid_string % end_query_string;
    query.prepare(final_query_string);
    query.bindValue(":video_id_", video_id);
    if (!new_path.isEmpty()) query.bindValue(":new_path_", new_path);
    if (!new_author.isEmpty()) query.bindValue(":new_author_", new_author);
    if (!new_name.isEmpty()) query.bindValue(":new_name_", new_name);
    if (!new_type.isEmpty()) query.bindValue(":new_type_", new_type);
    if (!new_category.isEmpty()) query.bindValue(":new_category_", new_category);
    if (!new_progress.isEmpty()) query.bindValue(":new_progress_", new_progress);
    if (!new_watched.isEmpty()) query.bindValue(":new_watched_", new_watched);
    if (!new_views.isEmpty()) query.bindValue(":new_views_", new_views);
    if (!new_rating.isEmpty()) query.bindValue(":new_rating_", new_rating);

    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at updateItem (%1): %2").arg(QString::number(video_id), query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("updateItem " + QString::number(video_id) + " " + query.lastError().text());
        }
    }
}

void sqliteDB::resetWatched(QString category, double progress, QString watched) {
    QSqlQuery query = QSqlQuery(this->db);
    QString query_string = QStringLiteral("UPDATE videodetails SET %1 watched = ? WHERE category = ?").arg(progress >= 0 ? "progress = ? ," : "");
    query.prepare(query_string);
    if (progress >= 0)
        query.addBindValue(progress);
    query.addBindValue(watched);
    query.addBindValue(category);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at resetWatched (%1, %2, %3): %4").arg(category, QString::number(progress), watched, query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("resetWatched " + category + QString::number(progress) + watched + " " + query.lastError().text());
        }
    }
}

void sqliteDB::resetWatched(QString category, QJsonObject settings, double progress, QString watched_set_value) {
    QSqlQuery query = QSqlQuery(this->db);
    QString main_query_string = "UPDATE videodetails SET progress = 0, watched = \"No\" WHERE id IN (%1);";
    QString sub_query_string = "SELECT v.id FROM videodetails v";
    QString category_query_string = " WHERE v.category == :cat_bound_value";
    QString rating_query_string = QStringLiteral(" AND (v.rating %1 %2 %3)").arg(settings.value("rating_mode").toString(), settings.value("rating").toString(), utils::text_to_bool(settings.value("include_unrated").toString().toStdString()) ? "OR rating == 0" : "");
    QString views_query_string = QStringLiteral(" AND v.views %1 %2").arg(settings.value("views_mode").toString(), settings.value("views").toString());

    QString authors_query_string;
    QJsonArray authors_values = settings.value("authors").toArray();
    QStringList authors;
    for (QJsonValue value : authors_values) {
        if (value == "All") {
            authors.clear();
            break;
        }
        authors << QStringLiteral("\'%1\'").arg(value.toString());
    }
    if (authors.isEmpty())
        authors_query_string = "";
    else
        authors_query_string = QStringLiteral(" AND v.author in (%1)").arg(authors.join(","));

    QString tags_query_string_join;
    QString tags_query_string_where;
    QJsonArray tags_values = settings.value("tags").toArray();
    QStringList tags;
    bool no_tags = false;
    for (QJsonValue value : tags_values) {
        if (value == "All") {
            tags.clear();
            break;
        }
        if (value == "None") {
            no_tags = true;
            continue;
        }
        tags << QStringLiteral("\'%1\'").arg(value.toString());
    }
    if (tags.isEmpty()) {
        tags_query_string_join = "";
        tags_query_string_where = "";

    }
    else {
        tags_query_string_join = " LEFT JOIN tags_relations tr ON v.id = tr.video_id";
        QString no_tags_query = (no_tags) ? "OR tr.tag_id IS NULL" : "";
        tags_query_string_where = QStringLiteral(" AND (tr.tag_id in (%1) %2)").arg(tags.join(","), no_tags_query);
    }

    QString types_query_string;
    QJsonArray types_include_values = settings.value("types_include").toArray();
    QStringList types_include;
    for (QJsonValue value : types_include_values) {
        if (value == "All") {
            types_include.clear();
            break;
        }
        types_include << QStringLiteral("\'%1\'").arg(value.toString());
    }
    if (types_include.isEmpty())
        types_query_string = "";
    else
        types_query_string = QStringLiteral(" AND v.type in (%1)").arg(types_include.join(","));

    QString watched_query_string;
    QJsonArray watched_values = settings.value("watched").toArray();
    QStringList watched;
    for (QJsonValue value : watched_values) {
        if (value == "All") {
            watched.clear();
            break;
        }
        watched << QStringLiteral("\'%1\'").arg(value.toString());
    }
    if (watched.isEmpty())
        watched_query_string = "";
    else
        watched_query_string = QStringLiteral(" AND v.watched in (%1)").arg(watched.join(","));

    QString final_sub_query_string = sub_query_string % tags_query_string_join % category_query_string % tags_query_string_where % authors_query_string % types_query_string % watched_query_string % rating_query_string % views_query_string;
    QString final_query_string = main_query_string.arg(final_sub_query_string);

    query.prepare(final_query_string);
    query.bindValue(":cat_bound_value", category);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at resetWatched (%1, %2, %3): %4").arg(category, QString::number(progress), watched_set_value, query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("resetWatched " + category + QString::number(progress) + watched_set_value + " " + query.lastError().text());
        }
    }
}

int sqliteDB::getVideoCount(QString category) {
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare("SELECT COUNT(*) FROM videodetails WHERE category = ?");
    query.bindValue(0, category);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at getVideoCount (%1): %2").arg(category, query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("getVideoCount " + category + " " + query.lastError().text());
        }
        return 0;
    }
    return query.first() ? query.value(0).toInt() : 0;
}

int sqliteDB::getTotalViews(const QString& category) {
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare("SELECT COALESCE(SUM(views), 0) FROM videodetails WHERE category = ?");
    query.bindValue(0, category);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at getTotalViews (%1): %2").arg(category, query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("getTotalViews " + category + " " + query.lastError().text());
        }
        return 0;
    }
    return query.first() ? query.value(0).toInt() : 0;
}

QMap<double, int> sqliteDB::getRatingDistribution() {
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare("SELECT rating, COUNT(*) FROM videodetails WHERE rating > 0 GROUP BY rating ORDER BY rating");
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at getRatingDistribution: %1").arg(query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("getRatingDistribution " + query.lastError().text());
        }
        return QMap<double, int>();
    }

    QMap<double, int> ratingCounts;
    while (query.next()) {
        double rating = query.value(0).toDouble();
        int count = query.value(1).toInt();
        ratingCounts[rating] = count;
    }
    return ratingCounts;
}

int sqliteDB::getUnratedVideoCount() {
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare("SELECT COUNT(*) FROM videodetails WHERE rating = 0 OR rating IS NULL");
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at getUnratedVideoCount: %1").arg(query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("getUnratedVideoCount " + query.lastError().text());
        }
        return 0;
    }
    return query.first() ? query.value(0).toInt() : 0;
}

int sqliteDB::getUniqueVideosWatched(QString category) {
    QSqlQuery query = QSqlQuery(this->db);
    if (category == "ALL")
        query.prepare("SELECT COUNT(*) FROM videodetails WHERE views > 0");
    else {
        query.prepare("SELECT COUNT(*) FROM videodetails WHERE category = ? AND views > 0");
        query.bindValue(0, category);
    }
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at getUniqueVideosWatched (%1): %2").arg(category, query.lastError().text()), "Database", query.lastError().text());
            qMainApp->showErrorMessage("getUniqueVideosWatched " + category + " " + query.lastError().text());
        }
        return 0;
    }
    return query.first() ? query.value(0).toInt() : 0;
}

int sqliteDB::insertWatchHistory(int video_id, const QString& category, const QString& video_path,
    double watched_start, double watched_end, double watched_time,
    int session_id, bool completed)
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "INSERT INTO watch_history (video_id, category, video_path, watched_start, watched_end, watched_time, session_id, completed, watched_at) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, datetime('now', 'localtime'))"));
    query.addBindValue(video_id);
    query.addBindValue(category);
    query.addBindValue(video_path);
    query.addBindValue(watched_start);
    query.addBindValue(watched_end);
    query.addBindValue(watched_time);
    query.addBindValue(session_id > 0 ? session_id : QVariant(QVariant::Int));
    query.addBindValue(completed ? 1 : 0);

    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at insertWatchHistory: %1").arg(query.lastError().text()), "Database", query.lastError().text());
        }
        return 0;
    }
    return query.lastInsertId().toInt();
}

int sqliteDB::upsertWatchHistory(int& ioRowId, int video_id, const QString& category, const QString& video_path,
    double watched_start, double watched_end, double watched_time,
    int session_id, bool completed)
{
    QSqlQuery query = QSqlQuery(this->db);
    if (ioRowId > 0) {
        query.prepare(QStringLiteral(
            "UPDATE watch_history SET video_id = ?, category = ?, video_path = ?, watched_start = ?, watched_end = ?, "
            "watched_time = ?, session_id = ?, completed = ? "
            "WHERE id = ?"));
        if (video_id >= 0)
            query.addBindValue(video_id);
        else
            query.addBindValue(QVariant(QVariant::Int));
        query.addBindValue(category);
        query.addBindValue(video_path);
        query.addBindValue(watched_start);
        query.addBindValue(watched_end);
        query.addBindValue(watched_time);
        query.addBindValue(session_id > 0 ? session_id : QVariant(QVariant::Int));
        query.addBindValue(completed ? 1 : 0);
        query.addBindValue(ioRowId);
        if (!query.exec()) {
            if (qMainApp) {
                qMainApp->logger->log(QStringLiteral("Database Error at upsertWatchHistory (UPDATE): %1").arg(query.lastError().text()), "Database", query.lastError().text());
            }
            return 0;
        }
        return ioRowId;
    }

    query.prepare(QStringLiteral(
        "INSERT INTO watch_history (video_id, category, video_path, watched_start, watched_end, watched_time, session_id, completed, watched_at) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, datetime('now', 'localtime'))"));
    if (video_id >= 0)
        query.addBindValue(video_id);
    else
        query.addBindValue(QVariant(QVariant::Int));
    query.addBindValue(category);
    query.addBindValue(video_path);
    query.addBindValue(watched_start);
    query.addBindValue(watched_end);
    query.addBindValue(watched_time);
    query.addBindValue(session_id > 0 ? session_id : QVariant(QVariant::Int));
    query.addBindValue(completed ? 1 : 0);

    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at upsertWatchHistory (INSERT): %1").arg(query.lastError().text()), "Database", query.lastError().text());
        }
        return 0;
    }
    ioRowId = query.lastInsertId().toInt();
    return ioRowId;
}

double sqliteDB::getTotalWatchedTime()
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral("SELECT COALESCE(SUM(watched_time), 0) FROM watch_history"));
    if (!query.exec()) { return 0.0; }
    return query.first() ? query.value(0).toDouble() : 0.0;
}

double sqliteDB::getTotalWatchedTimeToday()
{
    QSqlQuery query = QSqlQuery(this->db);
    // Day attribution is per watch row (watched_at), not per session start, so a
    // session that crosses midnight splits its time across the two days.
    query.prepare(QStringLiteral(
        "SELECT COALESCE(SUM(watched_time), 0) FROM watch_history "
        "WHERE watched_at >= ? AND watched_at < ?"));
    query.addBindValue(QDate::currentDate().toString(QStringLiteral("yyyy-MM-dd")));
    query.addBindValue(QDate::currentDate().addDays(1).toString(QStringLiteral("yyyy-MM-dd")));
    if (!query.exec()) { return 0.0; }
    return query.first() ? query.value(0).toDouble() : 0.0;
}

double sqliteDB::getTotalSessionTime()
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral("SELECT COALESCE(SUM(session_time), 0) FROM session_history"));
    if (!query.exec()) { return 0.0; }
    return query.first() ? query.value(0).toDouble() : 0.0;
}

double sqliteDB::getTotalSessionTimeToday()
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral("SELECT COALESCE(SUM(session_time), 0) FROM session_history WHERE date(session_start) = ?"));
    query.addBindValue(QDate::currentDate().toString(QStringLiteral("yyyy-MM-dd")));
    if (!query.exec()) { return 0.0; }
    return query.first() ? query.value(0).toDouble() : 0.0;
}

int sqliteDB::getVideosWatchedToday(const QString& category)
{
    QSqlQuery query = QSqlQuery(this->db);
    const QString todayStr = QDate::currentDate().toString(QStringLiteral("yyyy-MM-dd"));
    const QString tomorrowStr = QDate::currentDate().addDays(1).toString(QStringLiteral("yyyy-MM-dd"));
    if (category == QStringLiteral("ALL")) {
        query.prepare(QStringLiteral(
            "SELECT COUNT(*) FROM watch_history WHERE completed = 1 "
            "AND watched_at >= ? AND watched_at < ?"));
        query.addBindValue(todayStr);
        query.addBindValue(tomorrowStr);
    } else {
        query.prepare(QStringLiteral(
            "SELECT COUNT(*) FROM watch_history WHERE category = ? AND completed = 1 "
            "AND watched_at >= ? AND watched_at < ?"));
        query.addBindValue(category);
        query.addBindValue(todayStr);
        query.addBindValue(tomorrowStr);
    }
    if (!query.exec()) { return 0; }
    return query.first() ? query.value(0).toInt() : 0;
}

QVector<QPair<QDate, double>> sqliteDB::getDailyWatchedHistory(int days)
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "SELECT date(watched_at) as day, SUM(watched_time) as total_time "
        "FROM watch_history "
        "WHERE watched_at >= ? "
        "GROUP BY day ORDER BY day"));
    query.addBindValue(QDate::currentDate().addDays(-days).toString(QStringLiteral("yyyy-MM-dd")));
    QVector<QPair<QDate, double>> results;
    if (!query.exec()) { return results; }
    while (query.next()) {
        results.append({QDate::fromString(query.value(0).toString(), QStringLiteral("yyyy-MM-dd")),
                        query.value(1).toDouble()});
    }
    return results;
}

QVector<QPair<int, double>> sqliteDB::getHourlyWatchedDistribution(int days)
{
    QSqlQuery query = QSqlQuery(this->db);
    if (days > 0) {
        query.prepare(QStringLiteral(
            "SELECT CAST(strftime('%H', wh.watched_at) AS INTEGER) as hour, SUM(wh.watched_time) as total_time "
            "FROM watch_history wh "
            "WHERE wh.watched_at >= ? "
            "GROUP BY hour ORDER BY hour"));
        query.addBindValue(QDate::currentDate().addDays(-days).toString(QStringLiteral("yyyy-MM-dd")));
    } else {
        query.prepare(QStringLiteral(
            "SELECT CAST(strftime('%H', wh.watched_at) AS INTEGER) as hour, SUM(wh.watched_time) as total_time "
            "FROM watch_history wh "
            "GROUP BY hour ORDER BY hour"));
    }
    QVector<QPair<int, double>> results;
    if (!query.exec()) { return results; }
    while (query.next()) {
        results.append({query.value(0).toInt(), query.value(1).toDouble()});
    }
    return results;
}

QVector<QPair<QDate, int>> sqliteDB::getDailyWatchedCount(int days)
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "SELECT date(watched_at) as day, COUNT(*) as cnt "
        "FROM watch_history "
        "WHERE completed = 1 AND watched_at >= ? "
        "GROUP BY day ORDER BY day"));
    query.addBindValue(QDate::currentDate().addDays(-days).toString(QStringLiteral("yyyy-MM-dd")));
    QVector<QPair<QDate, int>> results;
    if (!query.exec()) { return results; }
    while (query.next()) {
        results.append({QDate::fromString(query.value(0).toString(), QStringLiteral("yyyy-MM-dd")),
                        query.value(1).toInt()});
    }
    return results;
}

QVector<QPair<int, int>> sqliteDB::getHourlyWatchedCount(int days)
{
    QSqlQuery query = QSqlQuery(this->db);
    if (days > 0) {
        query.prepare(QStringLiteral(
            "SELECT CAST(strftime('%H', wh.watched_at) AS INTEGER) as hour, COUNT(*) as cnt "
            "FROM watch_history wh "
            "WHERE wh.completed = 1 AND wh.watched_at >= ? "
            "GROUP BY hour ORDER BY hour"));
        query.addBindValue(QDate::currentDate().addDays(-days).toString(QStringLiteral("yyyy-MM-dd")));
    } else {
        query.prepare(QStringLiteral(
            "SELECT CAST(strftime('%H', wh.watched_at) AS INTEGER) as hour, COUNT(*) as cnt "
            "FROM watch_history wh "
            "WHERE wh.completed = 1 "
            "GROUP BY hour ORDER BY hour"));
    }
    QVector<QPair<int, int>> results;
    if (!query.exec()) { return results; }
    while (query.next()) {
        results.append({query.value(0).toInt(), query.value(1).toInt()});
    }
    return results;
}

QVector<QPair<int, double>> sqliteDB::getDayOfWeekDistribution(int days)
{
    QSqlQuery query = QSqlQuery(this->db);
    if (days > 0) {
        query.prepare(QStringLiteral(
            "SELECT CAST(strftime('%w', wh.watched_at) AS INTEGER) as dow, SUM(wh.watched_time) as total_time "
            "FROM watch_history wh "
            "WHERE wh.watched_at >= ? "
            "GROUP BY dow ORDER BY dow"));
        query.addBindValue(QDate::currentDate().addDays(-days).toString(QStringLiteral("yyyy-MM-dd")));
    } else {
        query.prepare(QStringLiteral(
            "SELECT CAST(strftime('%w', wh.watched_at) AS INTEGER) as dow, SUM(wh.watched_time) as total_time "
            "FROM watch_history wh "
            "GROUP BY dow ORDER BY dow"));
    }
    QVector<QPair<int, double>> results;
    if (!query.exec()) { return results; }
    while (query.next()) {
        results.append({query.value(0).toInt(), query.value(1).toDouble()});
    }
    return results;
}

QVector<QPair<int, int>> sqliteDB::getDayOfWeekCount(int days)
{
    QSqlQuery query = QSqlQuery(this->db);
    if (days > 0) {
        query.prepare(QStringLiteral(
            "SELECT CAST(strftime('%w', wh.watched_at) AS INTEGER) as dow, COUNT(*) as cnt "
            "FROM watch_history wh "
            "WHERE wh.completed = 1 AND wh.watched_at >= ? "
            "GROUP BY dow ORDER BY dow"));
        query.addBindValue(QDate::currentDate().addDays(-days).toString(QStringLiteral("yyyy-MM-dd")));
    } else {
        query.prepare(QStringLiteral(
            "SELECT CAST(strftime('%w', wh.watched_at) AS INTEGER) as dow, COUNT(*) as cnt "
            "FROM watch_history wh "
            "WHERE wh.completed = 1 "
            "GROUP BY dow ORDER BY dow"));
    }
    QVector<QPair<int, int>> results;
    if (!query.exec()) { return results; }
    while (query.next()) {
        results.append({query.value(0).toInt(), query.value(1).toInt()});
    }
    return results;
}

WatchStreak sqliteDB::getWatchStreak(const StreakRule& todayRule)
{
    WatchStreak streak;
    const QDate today = QDate::currentDate();

    QList<QDate> dates = this->qualifiedStreakDates(todayRule, today).values();
    std::sort(dates.begin(), dates.end(), [](const QDate& a, const QDate& b) {
        return a > b;
    });

    if (dates.isEmpty()) return streak;

    // Current streak: consecutive days from today (or yesterday) going backwards
    int currentStreak = 0;
    if (dates.first() == today || dates.first() == today.addDays(-1)) {
        currentStreak = 1;
        for (int i = 1; i < dates.size(); i++) {
            if (dates[i] == dates[i - 1].addDays(-1)) {
                currentStreak++;
            } else {
                break;
            }
        }
    }

    // Longest streak: find the longest consecutive run
    int longestStreak = 1;
    int runLength = 1;
    int runStartIdx = 0;
    int bestStartIdx = 0;
    int bestEndIdx = 0;
    for (int i = 1; i < dates.size(); i++) {
        if (dates[i] == dates[i - 1].addDays(-1)) {
            runLength++;
        } else {
            if (runLength > longestStreak) {
                longestStreak = runLength;
                bestStartIdx = runStartIdx;
                bestEndIdx = i - 1;
            }
            runLength = 1;
            runStartIdx = i;
        }
    }
    if (runLength > longestStreak) {
        longestStreak = runLength;
        bestStartIdx = runStartIdx;
        bestEndIdx = dates.size() - 1;
    }

    streak.currentStreak = currentStreak;
    streak.longestStreak = longestStreak;

    // Last watched date is the most recent date in the list
    streak.lastWatchedDate = dates.first();

    // Compute streak start date
    if (currentStreak > 0) {
        // The streak end is the most recent date in the current run
        QDate streakEnd = dates.first();
        // Streak start = streakEnd minus (currentStreak - 1) days
        streak.streakStartDate = streakEnd.addDays(-(currentStreak - 1));
    }

    // Longest streak date range (dates are descending: bestStartIdx = newest, bestEndIdx = oldest)
    if (longestStreak > 0 && bestEndIdx >= bestStartIdx && bestEndIdx < dates.size()) {
        streak.longestStreakEndDate = dates[bestStartIdx];     // chronologically latest
        streak.longestStreakStartDate = dates[bestEndIdx];      // chronologically earliest
    }

    return streak;
}

int sqliteDB::getStreakRunEndingAt(QDate endDate, const StreakRule& todayRule)
{
    // getWatchStreak() anchors the run at today or yesterday; a notification that
    // reports a broken streak needs the run ending at the day that actually failed,
    // which may be several days back.
    if (!endDate.isValid()) return 0;

    const QDate today = QDate::currentDate();
    if (endDate > today) return 0;

    const QSet<QDate> qualified = this->qualifiedStreakDates(todayRule, today);
    int days = 0;
    for (QDate day = endDate; qualified.contains(day); day = day.addDays(-1))
        days++;
    return days;
}

int sqliteDB::getStreakFreezeStock()
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "SELECT COUNT(*) FROM streak_saves WHERE kind = 'freeze' AND status = 'stock'"));
    if (!query.exec()) return 0;
    return query.first() ? query.value(0).toInt() : 0;
}

QSet<QDate> sqliteDB::getStreakSavedDates()
{
    QSet<QDate> result;
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "SELECT DISTINCT saved_date FROM streak_saves "
        "WHERE saved_date IS NOT NULL AND status IN ('applied','pending','paid') "
        "AND saved_date <= ?"));
    query.addBindValue(QDate::currentDate().toString(QStringLiteral("yyyy-MM-dd")));
    if (!query.exec()) return result;
    while (query.next()) {
        QDate date = QDate::fromString(query.value(0).toString(), QStringLiteral("yyyy-MM-dd"));
        if (date.isValid()) result.insert(date);
    }
    return result;
}

StreakPendingDebt sqliteDB::getPendingStreakDebt(QDate today)
{
    StreakPendingDebt debt;
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "SELECT saved_date, debt_unit, base_amount, debt_amount, debt_target FROM streak_saves "
        "WHERE kind = 'auto' AND status = 'pending' AND saved_date = ? "
        "ORDER BY id DESC LIMIT 1"));
    query.addBindValue(today.addDays(-1).toString(QStringLiteral("yyyy-MM-dd")));
    if (!query.exec() || !query.first()) return debt;
    debt.valid = true;
    debt.savedDate = QDate::fromString(query.value(0).toString(), QStringLiteral("yyyy-MM-dd"));
    debt.unit = query.value(1).toString();
    debt.baseAmount = query.value(2).toDouble();
    debt.debtAmount = query.value(3).toDouble();
    debt.target = query.value(4).toDouble();
    return debt;
}

bool sqliteDB::insertStreakFreezeStock(int pricePaid)
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "INSERT INTO streak_saves(saved_date, kind, status, debt_unit, base_amount, debt_amount, price_paid) "
        "VALUES(NULL, 'freeze', 'stock', 'seconds', 0, 0, ?)"));
    query.addBindValue(pricePaid);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at insertStreakFreezeStock: %1").arg(query.lastError().text()), "Database", query.lastError().text());
        }
        return false;
    }
    return true;
}

bool sqliteDB::consumeStreakFreeze(QDate savedDate)
{
    QSqlQuery pick = QSqlQuery(this->db);
    pick.prepare(QStringLiteral(
        "SELECT id FROM streak_saves WHERE kind = 'freeze' AND status = 'stock' ORDER BY id ASC LIMIT 1"));
    if (!pick.exec() || !pick.first()) return false;
    const int id = pick.value(0).toInt();

    // idx_streak_saves_unique_day allows one save row per day, so a day that already
    // carries a debt record must give it up before the freeze can take the day over.
    QSqlQuery replace = QSqlQuery(this->db);
    replace.prepare(QStringLiteral("DELETE FROM streak_saves WHERE saved_date = ?"));
    replace.addBindValue(savedDate.toString(QStringLiteral("yyyy-MM-dd")));
    if (!replace.exec()) return false;

    QSqlQuery update = QSqlQuery(this->db);
    update.prepare(QStringLiteral(
        "UPDATE streak_saves SET saved_date = ?, status = 'applied', "
        "resolved_at = datetime('now','localtime') WHERE id = ? AND status = 'stock'"));
    update.addBindValue(savedDate.toString(QStringLiteral("yyyy-MM-dd")));
    update.addBindValue(id);
    if (!update.exec() || update.numRowsAffected() <= 0) return false;
    return true;
}

bool sqliteDB::insertStreakAutoSave(QDate savedDate, const QString& unit, double baseAmount, double debtAmount,
    double target)
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "INSERT OR IGNORE INTO streak_saves(saved_date, kind, status, debt_unit, base_amount, debt_amount, debt_target) "
        "VALUES(?, 'auto', 'pending', ?, ?, ?, ?)"));
    query.addBindValue(savedDate.toString(QStringLiteral("yyyy-MM-dd")));
    query.addBindValue(unit);
    query.addBindValue(baseAmount);
    query.addBindValue(debtAmount);
    query.addBindValue(target);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at insertStreakAutoSave: %1").arg(query.lastError().text()), "Database", query.lastError().text());
        }
        return false;
    }
    return query.numRowsAffected() > 0;
}

bool sqliteDB::isStreakDaySaved(QDate savedDate)
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "SELECT 1 FROM streak_saves WHERE saved_date = ? "
        "AND status IN ('applied','pending','paid') LIMIT 1"));
    query.addBindValue(savedDate.toString(QStringLiteral("yyyy-MM-dd")));
    if (!query.exec()) return false;
    return query.first();
}

QPair<QString, QString> sqliteDB::getStreakSaveKindStatus(QDate savedDate)
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "SELECT kind, status FROM streak_saves WHERE saved_date = ? "
        "AND status IN ('applied','pending','paid') ORDER BY id DESC LIMIT 1"));
    query.addBindValue(savedDate.toString(QStringLiteral("yyyy-MM-dd")));
    if (!query.exec() || !query.first()) return {};
    return { query.value(0).toString(), query.value(1).toString() };
}

bool sqliteDB::applyStreakAutoSave(QDate savedDate)
{
    // A chained auto save hands its debt to the next day's row; this day stays a
    // saved streak day without carrying a requirement of its own.
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "UPDATE streak_saves SET status = 'applied', resolved_at = datetime('now','localtime') "
        "WHERE kind = 'auto' AND status = 'pending' AND saved_date = ?"));
    query.addBindValue(savedDate.toString(QStringLiteral("yyyy-MM-dd")));
    return query.exec() && query.numRowsAffected() > 0;
}

bool sqliteDB::resolveStreakAutoSave(QDate savedDate, bool paid)
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "UPDATE streak_saves SET status = ?, resolved_at = datetime('now','localtime') "
        "WHERE kind = 'auto' AND status = 'pending' AND saved_date = ?"));
    query.addBindValue(paid ? QStringLiteral("paid") : QStringLiteral("failed"));
    query.addBindValue(savedDate.toString(QStringLiteral("yyyy-MM-dd")));
    return query.exec() && query.numRowsAffected() > 0;
}

bool sqliteDB::hasStreakSave(QDate savedDate)
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral("SELECT 1 FROM streak_saves WHERE saved_date = ? LIMIT 1"));
    query.addBindValue(savedDate.toString(QStringLiteral("yyyy-MM-dd")));
    if (!query.exec()) return false;
    return query.first();
}

double sqliteDB::getWatchedSecondsOn(QDate date)
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "SELECT COALESCE(SUM(watched_time), 0) FROM watch_history "
        "WHERE watched_at >= ? AND watched_at < ?"));
    query.addBindValue(date.toString(QStringLiteral("yyyy-MM-dd")));
    query.addBindValue(date.addDays(1).toString(QStringLiteral("yyyy-MM-dd")));
    if (!query.exec()) return 0.0;
    return query.first() ? query.value(0).toDouble() : 0.0;
}

int sqliteDB::getCompletedVideosOn(QDate date)
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "SELECT COUNT(*) FROM watch_history WHERE completed = 1 "
        "AND watched_at >= ? AND watched_at < ?"));
    query.addBindValue(date.toString(QStringLiteral("yyyy-MM-dd")));
    query.addBindValue(date.addDays(1).toString(QStringLiteral("yyyy-MM-dd")));
    if (!query.exec()) return 0;
    return query.first() ? query.value(0).toInt() : 0;
}

QVector<StreakDayRow> sqliteDB::loadStreakDays()
{
    QVector<StreakDayRow> rows;
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "SELECT day, mode, target_seconds, target_videos, watched_seconds, completed_videos "
        "FROM streak_days ORDER BY day ASC"));
    if (!query.exec()) return rows;
    while (query.next()) {
        StreakDayRow row;
        row.day = QDate::fromString(query.value(0).toString(), QStringLiteral("yyyy-MM-dd"));
        if (!row.day.isValid()) continue;
        row.timeMode = query.value(1).toString() != QStringLiteral("videos");
        row.targetSeconds = query.value(2).toDouble();
        row.targetVideos = query.value(3).toInt();
        row.watchedSeconds = query.value(4).toDouble();
        row.completedVideos = query.value(5).toInt();
        rows.append(row);
    }
    return rows;
}

bool sqliteDB::isStreakDayQualified(const StreakDayRow& row, const QSet<QDate>& savedDates)
{
    if (savedDates.contains(row.day)) return true;
    return row.timeMode
        ? (row.watchedSeconds + 1e-6 >= row.targetSeconds)
        : (row.completedVideos >= row.targetVideos);
}

QSet<QDate> sqliteDB::qualifiedStreakDates(const StreakRule& todayRule, const QDate& today)
{
    const QSet<QDate> savedDates = this->getStreakSavedDates();

    QSet<QDate> qualified;
    for (const StreakDayRow& row : this->loadStreakDays()) {
        // Today has no row and a later day cannot qualify.
        if (row.day >= today) continue;
        if (isStreakDayQualified(row, savedDates)) qualified.insert(row.day);
    }
    // A saved day counts even when the log has no row for it: a save replaces the
    // requirement, it does not need one.
    for (const QDate& savedDate : savedDates) {
        if (savedDate < today) qualified.insert(savedDate);
    }
    if (savedDates.contains(today)
        || (todayRule.timeMode
            ? (this->getWatchedSecondsOn(today) + 1e-6 >= todayRule.targetSeconds)
            : (this->getCompletedVideosOn(today) >= todayRule.targetVideos))) {
        qualified.insert(today);
    }
    return qualified;
}

bool sqliteDB::upsertStreakDay(const QDate& day, const StreakRule& rule, double watchedSeconds,
    int completedVideos, QString* error)
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "INSERT INTO streak_days(day, mode, target_seconds, target_videos, watched_seconds, completed_videos) "
        "VALUES(?,?,?,?,?,?) "
        "ON CONFLICT(day) DO UPDATE SET "
        "watched_seconds = excluded.watched_seconds, "
        "completed_videos = excluded.completed_videos"));
    query.addBindValue(day.toString(QStringLiteral("yyyy-MM-dd")));
    query.addBindValue(rule.timeMode ? QStringLiteral("time") : QStringLiteral("videos"));
    query.addBindValue(rule.targetSeconds);
    query.addBindValue(qMax(1, rule.targetVideos));
    query.addBindValue(watchedSeconds);
    query.addBindValue(completedVideos);
    if (query.exec()) return true;
    if (error) *error = query.lastError().text();
    return false;
}

bool sqliteDB::stampStreakDays(const QDate& from, const QDate& to, const StreakRule& rule)
{
    if (!from.isValid() || !to.isValid()) return true;
    // Today is judged live against the current rule and must never be logged.
    const QDate last = qMin(to, QDate::currentDate().addDays(-1));
    if (from > last) return true;

    if (!this->db.transaction()) {
        if (qMainApp) {
            const QString error = this->db.lastError().text();
            qMainApp->logger->log(QStringLiteral("Database Error at stampStreakDays: %1").arg(error),
                "Database", error);
        }
        return false;
    }
    QString error;
    for (QDate day = from; day <= last; day = day.addDays(1)) {
        if (this->upsertStreakDay(day, rule, this->getWatchedSecondsOn(day),
                this->getCompletedVideosOn(day), &error)) {
            continue;
        }
        this->db.rollback();
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at stampStreakDays: %1").arg(error),
                "Database", error);
        }
        return false;
    }
    if (!this->db.commit()) {
        const QString commitError = this->db.lastError().text();
        this->db.rollback();
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at stampStreakDays commit: %1").arg(commitError),
                "Database", commitError);
        }
        return false;
    }
    return true;
}

bool sqliteDB::refreshStreakDayAggregates(const QDate& from, const QDate& to)
{
    if (!from.isValid() || !to.isValid()) return true;
    const QDate last = qMin(to, QDate::currentDate().addDays(-1));
    if (from > last) return true;

    // Collected before the write so the unchanged common case stays read-only.
    struct Mismatch {
        QDate day;
        StreakRule rule;
        double watchedSeconds;
        int completedVideos;
    };
    QVector<Mismatch> mismatches;
    for (const StreakDayRow& row : this->loadStreakDays()) {
        if (row.day < from || row.day > last) continue;
        const double watched = this->getWatchedSecondsOn(row.day);
        const int completed = this->getCompletedVideosOn(row.day);
        if (qAbs(row.watchedSeconds - watched) <= 1e-6 && row.completedVideos == completed)
            continue;
        StreakRule rule;
        rule.timeMode = row.timeMode;
        rule.targetSeconds = row.targetSeconds;
        rule.targetVideos = row.targetVideos;
        mismatches.append({ row.day, rule, watched, completed });
    }
    if (mismatches.isEmpty()) return true;

    if (!this->db.transaction()) {
        if (qMainApp) {
            const QString error = this->db.lastError().text();
            qMainApp->logger->log(QStringLiteral("Database Error at refreshStreakDayAggregates: %1").arg(error),
                "Database", error);
        }
        return false;
    }
    QString error;
    for (const Mismatch& mismatch : mismatches) {
        if (this->upsertStreakDay(mismatch.day, mismatch.rule, mismatch.watchedSeconds,
                mismatch.completedVideos, &error)) {
            continue;
        }
        this->db.rollback();
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at refreshStreakDayAggregates: %1").arg(error),
                "Database", error);
        }
        return false;
    }
    if (!this->db.commit()) {
        const QString commitError = this->db.lastError().text();
        this->db.rollback();
        if (qMainApp) {
            qMainApp->logger->log(
                QStringLiteral("Database Error at refreshStreakDayAggregates commit: %1").arg(commitError),
                "Database", commitError);
        }
        return false;
    }
    return true;
}

bool sqliteDB::backfillStreakDays(const StreakRule& currentRule)
{
    QSqlQuery countQuery = QSqlQuery(this->db);
    if (!countQuery.exec(QStringLiteral("SELECT COUNT(*) FROM streak_days")) || !countQuery.first()) {
        if (qMainApp) {
            const QString error = countQuery.lastError().text();
            qMainApp->logger->log(QStringLiteral("Database Error at backfillStreakDays: %1").arg(error),
                "Database", error);
        }
        return false;
    }
    if (countQuery.value(0).toInt() > 0) return true;

    const QDate yesterday = QDate::currentDate().addDays(-1);
    QSqlQuery startQuery = QSqlQuery(this->db);
    if (!startQuery.exec(QStringLiteral("SELECT MIN(date(watched_at)) FROM watch_history"))
        || !startQuery.first()) {
        if (qMainApp) {
            const QString error = startQuery.lastError().text();
            qMainApp->logger->log(QStringLiteral("Database Error at backfillStreakDays: %1").arg(error),
                "Database", error);
        }
        return false;
    }
    const QDate start = QDate::fromString(startQuery.value(0).toString(), QStringLiteral("yyyy-MM-dd"));
    if (!start.isValid() || start > yesterday) return true;

    // The rule a past day was judged by is only recoverable from the auto saves, which
    // carry the base requirement of the day they were created for. The first observation
    // is assumed to have been in force from the start of the history.
    QVector<QPair<QDate, StreakRule>> eras;
    QSqlQuery observations = QSqlQuery(this->db);
    observations.prepare(QStringLiteral(
        "SELECT saved_date, debt_unit, base_amount FROM streak_saves "
        "WHERE kind = 'auto' AND saved_date IS NOT NULL AND base_amount > 0 "
        "ORDER BY saved_date ASC, id ASC"));
    if (!observations.exec()) {
        if (qMainApp) {
            const QString error = observations.lastError().text();
            qMainApp->logger->log(QStringLiteral("Database Error at backfillStreakDays: %1").arg(error),
                "Database", error);
        }
        return false;
    }
    StreakRule previous;
    bool havePrevious = false;
    while (observations.next()) {
        const QDate day = QDate::fromString(observations.value(0).toString(), QStringLiteral("yyyy-MM-dd"));
        if (!day.isValid()) continue;
        StreakRule rule;
        if (observations.value(1).toString() == QStringLiteral("videos")) {
            rule.timeMode = false;
            rule.targetSeconds = 0.0;
            rule.targetVideos = qMax(1, static_cast<int>(std::lround(observations.value(2).toDouble())));
        } else {
            rule.timeMode = true;
            rule.targetSeconds = observations.value(2).toDouble();
            rule.targetVideos = 1;
        }
        if (!havePrevious) {
            eras.append({ start, rule });
            previous = rule;
            havePrevious = true;
            continue;
        }
        if (sameStreakRule(rule, previous)) continue;
        const QDate changeAt = qBound(start, day, yesterday);
        if (!eras.isEmpty() && eras.last().first == changeAt)
            eras.last().second = rule;
        else
            eras.append({ changeAt, rule });
        previous = rule;
    }
    if (eras.isEmpty())
        eras.append({ start, currentRule });

    if (!this->db.transaction()) {
        if (qMainApp) {
            const QString error = this->db.lastError().text();
            qMainApp->logger->log(QStringLiteral("Database Error at backfillStreakDays: %1").arg(error),
                "Database", error);
        }
        return false;
    }
    QString error;
    QStringList eraDescriptions;
    for (int i = 0; i < eras.size(); i++) {
        const QDate eraEnd = (i + 1 < eras.size()) ? eras[i + 1].first.addDays(-1) : yesterday;
        const QString range = (i + 1 < eras.size())
            ? QStringLiteral("%1..%2").arg(eras[i].first.toString(QStringLiteral("yyyy-MM-dd")),
                eraEnd.toString(QStringLiteral("yyyy-MM-dd")))
            : QStringLiteral("%1..").arg(eras[i].first.toString(QStringLiteral("yyyy-MM-dd")));
        const QString target = eras[i].second.timeMode
            ? QStringLiteral("%1 s").arg(eras[i].second.targetSeconds)
            : QStringLiteral("%1 %2").arg(eras[i].second.targetVideos)
                .arg(eras[i].second.targetVideos == 1 ? QStringLiteral("video") : QStringLiteral("videos"));
        eraDescriptions.append(QStringLiteral("%1 target %2").arg(range, target));

        for (QDate day = eras[i].first; day <= eraEnd; day = day.addDays(1)) {
            if (this->upsertStreakDay(day, eras[i].second, this->getWatchedSecondsOn(day),
                    this->getCompletedVideosOn(day), &error)) {
                continue;
            }
            this->db.rollback();
            if (qMainApp) {
                qMainApp->logger->log(QStringLiteral("Database Error at backfillStreakDays: %1").arg(error),
                    "Database", error);
            }
            return false;
        }
    }
    if (!this->db.commit()) {
        const QString commitError = this->db.lastError().text();
        this->db.rollback();
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at backfillStreakDays commit: %1").arg(commitError),
                "Database", commitError);
        }
        return false;
    }
    if (qMainApp) {
        qMainApp->logger->log(
            QStringLiteral("Streak log rebuilt from watch history: %1")
                .arg(eraDescriptions.join(QStringLiteral(", "))),
            "Stats");
    }
    return true;
}

StreakRepairReport sqliteDB::repairStreakDays(const StreakRule& currentRule)
{
    StreakRepairReport report;
    const QDate yesterday = QDate::currentDate().addDays(-1);

    QMap<QDate, StreakDayRow> logged;
    for (const StreakDayRow& row : this->loadStreakDays())
        logged.insert(row.day, row);

    QDate first = logged.isEmpty() ? QDate() : logged.firstKey();
    QSqlQuery startQuery = QSqlQuery(this->db);
    if (startQuery.exec(QStringLiteral("SELECT MIN(date(watched_at)) FROM watch_history"))
        && startQuery.first()) {
        const QDate watchedFirst = QDate::fromString(startQuery.value(0).toString(), QStringLiteral("yyyy-MM-dd"));
        if (watchedFirst.isValid())
            first = first.isValid() ? qMin(first, watchedFirst) : watchedFirst;
    }
    if (!first.isValid() || first > yesterday) {
        report.ok = true;
        return report;
    }

    if (!this->db.transaction()) {
        report.error = this->db.lastError().text();
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at repairStreakDays: %1").arg(report.error),
                "Database", report.error);
        }
        return report;
    }
    QString error;
    // A filled-in gap is judged by the rule of the day before it, so an old gap does not
    // inherit today's rule; days before the first logged row extend the earliest known rule.
    StreakRule carried = currentRule;
    if (!logged.isEmpty()) {
        const StreakDayRow& earliest = logged.first();
        carried.timeMode = earliest.timeMode;
        carried.targetSeconds = earliest.targetSeconds;
        carried.targetVideos = earliest.targetVideos;
    }
    for (QDate day = first; day <= yesterday; day = day.addDays(1)) {
        report.scanned++;
        const double watched = this->getWatchedSecondsOn(day);
        const int completed = this->getCompletedVideosOn(day);
        const auto it = logged.constFind(day);
        // A row that exists keeps its rule; only the aggregates follow the history.
        const bool missing = (it == logged.constEnd());
        if (!missing) {
            carried.timeMode = it->timeMode;
            carried.targetSeconds = it->targetSeconds;
            carried.targetVideos = it->targetVideos;
        }
        const bool differs = !missing
            && (qAbs(it->watchedSeconds - watched) > 1e-6 || it->completedVideos != completed);
        if (!missing && !differs) continue;
        if (!this->upsertStreakDay(day, carried, watched, completed, &error)) {
            this->db.rollback();
            report.error = error;
            if (qMainApp) {
                qMainApp->logger->log(QStringLiteral("Database Error at repairStreakDays: %1").arg(error),
                    "Database", error);
            }
            return report;
        }
        if (missing)
            report.inserted++;
        else
            report.corrected++;
    }
    if (!this->db.commit()) {
        report.error = this->db.lastError().text();
        this->db.rollback();
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at repairStreakDays commit: %1").arg(report.error),
                "Database", report.error);
        }
        return report;
    }
    report.ok = true;
    return report;
}

bool sqliteDB::checkStreakDaysDensity(QString* warning)
{
    QSqlQuery query = QSqlQuery(this->db);
    if (!query.exec(QStringLiteral("SELECT COUNT(*), MIN(day), MAX(day) FROM streak_days"))
        || !query.first()) {
        if (warning) {
            *warning = QStringLiteral("Could not read the streak log: %1").arg(query.lastError().text());
        }
        return false;
    }
    const int count = query.value(0).toInt();
    if (count == 0) {
        if (warning) warning->clear();
        return true;
    }
    const QDate first = QDate::fromString(query.value(1).toString(), QStringLiteral("yyyy-MM-dd"));
    const QDate last = QDate::fromString(query.value(2).toString(), QStringLiteral("yyyy-MM-dd"));
    if (!first.isValid() || !last.isValid()) {
        if (warning) *warning = QStringLiteral("The streak log has unreadable dates.");
        return false;
    }
    const int expected = first.daysTo(last) + 1;
    if (count == expected) {
        if (warning) warning->clear();
        return true;
    }
    if (warning) {
        *warning = QStringLiteral("The streak log has %1 day(s) between %2 and %3 but needs %4.")
            .arg(count)
            .arg(first.toString(QStringLiteral("yyyy-MM-dd")),
                last.toString(QStringLiteral("yyyy-MM-dd")))
            .arg(expected);
    }
    return false;
}

QVector<QPair<QString, int>> sqliteDB::getTopAuthors(int limit, const QString& category)
{
    QSqlQuery query = QSqlQuery(this->db);
    if (category == "ALL") {
        query.prepare(QStringLiteral(
            "SELECT author, SUM(views) as total_views FROM videodetails "
            "WHERE author != '' AND views > 0 "
            "GROUP BY author ORDER BY total_views DESC LIMIT ?"));
    } else {
        query.prepare(QStringLiteral(
            "SELECT author, SUM(views) as total_views FROM videodetails "
            "WHERE category = ? AND author != '' AND views > 0 "
            "GROUP BY author ORDER BY total_views DESC LIMIT ?"));
        query.addBindValue(category);
    }
    query.addBindValue(limit);
    QVector<QPair<QString, int>> results;
    if (!query.exec()) return results;
    while (query.next()) {
        results.append({query.value(0).toString(), query.value(1).toInt()});
    }
    return results;
}

QVector<QPair<QString, double>> sqliteDB::getTopAuthorsByRating(int limit, const QString& category)
{
    QSqlQuery query = QSqlQuery(this->db);
    if (category == "ALL") {
        query.prepare(QStringLiteral(
            "SELECT author, AVG(NULLIF(rating, 0)) as avg_rating FROM videodetails "
            "WHERE author != '' AND rating > 0 "
            "GROUP BY author HAVING COUNT(*) >= 3 "
            "ORDER BY avg_rating DESC LIMIT ?"));
    } else {
        query.prepare(QStringLiteral(
            "SELECT author, AVG(NULLIF(rating, 0)) as avg_rating FROM videodetails "
            "WHERE category = ? AND author != '' AND rating > 0 "
            "GROUP BY author HAVING COUNT(*) >= 3 "
            "ORDER BY avg_rating DESC LIMIT ?"));
        query.addBindValue(category);
    }
    query.addBindValue(limit);
    QVector<QPair<QString, double>> results;
    if (!query.exec()) return results;
    while (query.next()) {
        results.append({query.value(0).toString(), query.value(1).toDouble()});
    }
    return results;
}

QVector<QPair<QString, double>> sqliteDB::getAuthorCompletion(const QString& category)
{
    QSqlQuery query = QSqlQuery(this->db);
    if (category == "ALL") {
        query.prepare(QStringLiteral(
            "SELECT author, "
            "CAST(SUM(CASE WHEN views > 0 THEN 1 ELSE 0 END) AS REAL) / COUNT(*) * 100.0 as completion_pct "
            "FROM videodetails WHERE author != '' "
            "GROUP BY author HAVING COUNT(*) >= 3 "
            "ORDER BY completion_pct ASC"));
    } else {
        query.prepare(QStringLiteral(
            "SELECT author, "
            "CAST(SUM(CASE WHEN views > 0 THEN 1 ELSE 0 END) AS REAL) / COUNT(*) * 100.0 as completion_pct "
            "FROM videodetails WHERE category = ? AND author != '' "
            "GROUP BY author HAVING COUNT(*) >= 3 "
            "ORDER BY completion_pct ASC"));
        query.addBindValue(category);
    }
    QVector<QPair<QString, double>> results;
    if (!query.exec()) return results;
    while (query.next()) {
        results.append({query.value(0).toString(), query.value(1).toDouble()});
    }
    return results;
}

QVector<sqliteDB::TopRatedUnwatched> sqliteDB::getTopRatedUnwatched(int limit, const QString& category)
{
    QSqlQuery query = QSqlQuery(this->db);
    if (category == "ALL") {
        query.prepare(QStringLiteral(
            "SELECT author, COUNT(*) as cnt, AVG(rating) as avg_r "
            "FROM videodetails "
            "WHERE rating > 0 AND views = 0 AND author != '' "
            "GROUP BY author "
            "HAVING AVG(rating) >= 2.0 "
            "ORDER BY avg_r DESC LIMIT ?"));
    } else {
        query.prepare(QStringLiteral(
            "SELECT author, COUNT(*) as cnt, AVG(rating) as avg_r "
            "FROM videodetails "
            "WHERE category = ? AND rating > 0 AND views = 0 AND author != '' "
            "GROUP BY author "
            "HAVING AVG(rating) >= 2.0 "
            "ORDER BY avg_r DESC LIMIT ?"));
        query.addBindValue(category);
    }
    query.addBindValue(limit);
    QVector<TopRatedUnwatched> results;
    if (!query.exec()) return results;
    while (query.next()) {
        TopRatedUnwatched item;
        item.author = query.value(0).toString();
        item.count = query.value(1).toInt();
        item.avgRating = query.value(2).toDouble();
        results.append(item);
    }
    return results;
}


// ===========================================================================
// Personal Records
// ===========================================================================

DayRecord sqliteDB::getMostVideosInDay()
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "SELECT date(wh.watched_at) as day, COUNT(*) "
        "FROM watch_history wh "
        "WHERE wh.completed = 1 "
        "GROUP BY day ORDER BY COUNT(*) DESC LIMIT 1"));
    DayRecord result;
    if (!query.exec()) return result;
    if (query.first()) {
        result.date = QDate::fromString(query.value(0).toString(), "yyyy-MM-dd");
        result.count = query.value(1).toInt();
    }
    return result;
}

DayTimeRecord sqliteDB::getMostTimeInDay()
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "SELECT date(wh.watched_at) as day, SUM(wh.watched_time) "
        "FROM watch_history wh "
        "GROUP BY day ORDER BY SUM(wh.watched_time) DESC LIMIT 1"));
    DayTimeRecord result;
    if (!query.exec()) return result;
    if (query.first()) {
        result.date = QDate::fromString(query.value(0).toString(), "yyyy-MM-dd");
        result.seconds = query.value(1).toDouble();
    }
    return result;
}

SessionRecord sqliteDB::getLongestSession()
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "SELECT sh.session_time, date(sh.session_start) as day, "
        "(SELECT COUNT(*) FROM watch_history WHERE session_id = sh.id) "
        "FROM session_history sh ORDER BY sh.session_time DESC LIMIT 1"));
    SessionRecord result;
    if (!query.exec()) return result;
    if (query.first()) {
        result.sessionTime = query.value(0).toDouble();
        result.date = query.value(1).toString();
        result.videoCount = query.value(2).toInt();
    }
    return result;
}

VideoRecord sqliteDB::getMostViewedVideo()
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "SELECT name, author, views FROM videodetails ORDER BY views DESC LIMIT 1"));
    VideoRecord result;
    if (!query.exec()) return result;
    if (query.first()) {
        result.name = query.value(0).toString();
        result.author = query.value(1).toString();
        result.views = query.value(2).toInt();
    }
    return result;
}

VideoTimeRecord sqliteDB::getMostTimeSpentVideo()
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "SELECT v.name, v.author, COALESCE(SUM(wh.watched_time), 0) "
        "FROM videodetails v "
        "JOIN watch_history wh ON v.id = wh.video_id "
        "GROUP BY v.id ORDER BY SUM(wh.watched_time) DESC LIMIT 1"));
    VideoTimeRecord result;
    if (!query.exec()) return result;
    if (query.first()) {
        result.name = query.value(0).toString();
        result.author = query.value(1).toString();
        result.totalTime = query.value(2).toDouble();
    }
    return result;
}

DiverseDayRecord sqliteDB::getMostDiverseDay()
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "SELECT date(wh.watched_at) as day, COUNT(DISTINCT v.author) "
        "FROM watch_history wh "
        "JOIN videodetails v ON wh.video_id = v.id "
        "WHERE v.author != '' "
        "GROUP BY day ORDER BY COUNT(DISTINCT v.author) DESC LIMIT 1"));
    DiverseDayRecord result;
    if (!query.exec()) return result;
    if (query.first()) {
        result.date = QDate::fromString(query.value(0).toString(), "yyyy-MM-dd");
        result.authorCount = query.value(1).toInt();
    }
    return result;
}

// ===========================================================================
// Library Health
// ===========================================================================

int sqliteDB::getVideosAddedSince(int days)
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "SELECT COUNT(*) FROM videodetails "
        "WHERE date_created >= date('now', '-' || ? || ' days')"));
    query.addBindValue(days);
    if (!query.exec()) return 0;
    if (query.first())
        return query.value(0).toInt();
    return 0;
}

int sqliteDB::getRatedVideoCount()
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "SELECT COUNT(*) FROM videodetails WHERE rating > 0"));
    if (!query.exec()) return 0;
    if (query.first())
        return query.value(0).toInt();
    return 0;
}

int sqliteDB::getDistinctAuthorCount(const QString& category)
{
    QSqlQuery query = QSqlQuery(this->db);
    if (category == "ALL") {
        query.prepare(QStringLiteral(
            "SELECT COUNT(DISTINCT author) FROM videodetails WHERE author != ''"));
    } else {
        query.prepare(QStringLiteral(
            "SELECT COUNT(DISTINCT author) FROM videodetails WHERE author != '' AND category = ?"));
        query.addBindValue(category);
    }
    if (!query.exec()) return 0;
    if (query.first())
        return query.value(0).toInt();
    return 0;
}

int sqliteDB::getDistinctTypeCount(const QString& category)
{
    QSqlQuery query = QSqlQuery(this->db);
    if (category == "ALL") {
        query.prepare(QStringLiteral(
            "SELECT COUNT(DISTINCT type) FROM videodetails WHERE type != ''"));
    } else {
        query.prepare(QStringLiteral(
            "SELECT COUNT(DISTINCT type) FROM videodetails WHERE type != '' AND category = ?"));
        query.addBindValue(category);
    }
    if (!query.exec()) return 0;
    if (query.first())
        return query.value(0).toInt();
    return 0;
}

int sqliteDB::getDistinctTagCount()
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "SELECT COUNT(*) FROM (SELECT DISTINCT tag_id FROM tags_relations)"));
    if (!query.exec()) return 0;
    if (query.first())
        return query.value(0).toInt();
    return 0;
}

QVector<NeglectedVideo> sqliteDB::getMostNeglectedOldest(int limit, const QString& category)
{
    QSqlQuery query = QSqlQuery(this->db);
    if (category == "ALL") {
        query.prepare(QStringLiteral(
            "SELECT name, author, datetime(date_created, 'localtime') "
            "FROM videodetails WHERE views = 0 "
            "ORDER BY date_created ASC LIMIT ?"));
    } else {
        query.prepare(QStringLiteral(
            "SELECT name, author, datetime(date_created, 'localtime') "
            "FROM videodetails WHERE views = 0 AND category = ? "
            "ORDER BY date_created ASC LIMIT ?"));
        query.addBindValue(category);
    }
    query.addBindValue(limit);
    QVector<NeglectedVideo> results;
    if (!query.exec()) return results;
    while (query.next()) {
        NeglectedVideo item;
        item.name = query.value(0).toString();
        item.author = query.value(1).toString();
        item.dateCreated = QDateTime::fromString(query.value(2).toString(), "yyyy-MM-dd HH:mm:ss");
        item.views = 0;
        results.append(item);
    }
    return results;
}

// ===========================================================================
// Tags
// ===========================================================================

QVector<QPair<QString, int>> sqliteDB::getTopTagsByViews(int limit, const QString& category)
{
    QSqlQuery query = QSqlQuery(this->db);
    if (category == "ALL") {
        query.prepare(QStringLiteral(
            "SELECT t.name, SUM(v.views) "
            "FROM tags t "
            "JOIN tags_relations tr ON t.id = tr.tag_id "
            "JOIN videodetails v ON tr.video_id = v.id "
            "GROUP BY t.id ORDER BY SUM(v.views) DESC LIMIT ?"));
    } else {
        query.prepare(QStringLiteral(
            "SELECT t.name, SUM(v.views) "
            "FROM tags t "
            "JOIN tags_relations tr ON t.id = tr.tag_id "
            "JOIN videodetails v ON tr.video_id = v.id "
            "WHERE v.category = ? "
            "GROUP BY t.id ORDER BY SUM(v.views) DESC LIMIT ?"));
        query.addBindValue(category);
    }
    query.addBindValue(limit);
    QVector<QPair<QString, int>> results;
    if (!query.exec()) return results;
    while (query.next()) {
        results.append({query.value(0).toString(), query.value(1).toInt()});
    }
    return results;
}

QVector<QPair<QString, double>> sqliteDB::getTopTagsByWatchTime(int limit, const QString& category)
{
    QSqlQuery query = QSqlQuery(this->db);
    if (category == "ALL") {
        query.prepare(QStringLiteral(
            "SELECT t.name, COALESCE(SUM(wh.watched_time), 0) "
            "FROM tags t "
            "JOIN tags_relations tr ON t.id = tr.tag_id "
            "JOIN watch_history wh ON tr.video_id = wh.video_id "
            "GROUP BY t.id ORDER BY SUM(wh.watched_time) DESC LIMIT ?"));
    } else {
        query.prepare(QStringLiteral(
            "SELECT t.name, COALESCE(SUM(wh.watched_time), 0) "
            "FROM tags t "
            "JOIN tags_relations tr ON t.id = tr.tag_id "
            "JOIN videodetails v ON tr.video_id = v.id "
            "JOIN watch_history wh ON tr.video_id = wh.video_id "
            "WHERE v.category = ? "
            "GROUP BY t.id ORDER BY SUM(wh.watched_time) DESC LIMIT ?"));
        query.addBindValue(category);
    }
    query.addBindValue(limit);
    QVector<QPair<QString, double>> results;
    if (!query.exec()) return results;
    while (query.next()) {
        results.append({query.value(0).toString(), query.value(1).toDouble()});
    }
    return results;
}

QVector<QPair<QString, double>> sqliteDB::getTagCompletion(const QString& category)
{
    QSqlQuery query = QSqlQuery(this->db);
    if (category == "ALL") {
        query.prepare(QStringLiteral(
            "SELECT t.name, "
            "CAST(SUM(CASE WHEN v.views > 0 THEN 1 ELSE 0 END) AS REAL) / COUNT(*) * 100.0 "
            "FROM tags t "
            "JOIN tags_relations tr ON t.id = tr.tag_id "
            "JOIN videodetails v ON tr.video_id = v.id "
            "GROUP BY t.id HAVING COUNT(*) >= 1 "
            "ORDER BY CAST(SUM(CASE WHEN v.views > 0 THEN 1 ELSE 0 END) AS REAL) / COUNT(*) * 100.0 ASC"));
    } else {
        query.prepare(QStringLiteral(
            "SELECT t.name, "
            "CAST(SUM(CASE WHEN v.views > 0 THEN 1 ELSE 0 END) AS REAL) / COUNT(*) * 100.0 "
            "FROM tags t "
            "JOIN tags_relations tr ON t.id = tr.tag_id "
            "JOIN videodetails v ON tr.video_id = v.id "
            "WHERE v.category = ? "
            "GROUP BY t.id HAVING COUNT(*) >= 1 "
            "ORDER BY CAST(SUM(CASE WHEN v.views > 0 THEN 1 ELSE 0 END) AS REAL) / COUNT(*) * 100.0 ASC"));
        query.addBindValue(category);
    }
    QVector<QPair<QString, double>> results;
    if (!query.exec()) return results;
    while (query.next()) {
        results.append({query.value(0).toString(), query.value(1).toDouble()});
    }
    return results;
}

QVector<QPair<QString, double>> sqliteDB::getAverageRatingByTag(int limit, const QString& category)
{
    QSqlQuery query = QSqlQuery(this->db);
    if (category == "ALL") {
        query.prepare(QStringLiteral(
            "SELECT t.name, AVG(NULLIF(v.rating, 0)) "
            "FROM tags t "
            "JOIN tags_relations tr ON t.id = tr.tag_id "
            "JOIN videodetails v ON tr.video_id = v.id "
            "WHERE v.rating > 0 "
            "GROUP BY t.id ORDER BY AVG(v.rating) DESC LIMIT ?"));
    } else {
        query.prepare(QStringLiteral(
            "SELECT t.name, AVG(NULLIF(v.rating, 0)) "
            "FROM tags t "
            "JOIN tags_relations tr ON t.id = tr.tag_id "
            "JOIN videodetails v ON tr.video_id = v.id "
            "WHERE v.category = ? AND v.rating > 0 "
            "GROUP BY t.id ORDER BY AVG(v.rating) DESC LIMIT ?"));
        query.addBindValue(category);
    }
    query.addBindValue(limit);
    QVector<QPair<QString, double>> results;
    if (!query.exec()) return results;
    while (query.next()) {
        results.append({query.value(0).toString(), query.value(1).toDouble()});
    }
    return results;
}

QStringList sqliteDB::getUntappedTags(const QString& category)
{
    QSqlQuery query = QSqlQuery(this->db);
    if (category == "ALL") {
        query.prepare(QStringLiteral(
            "SELECT DISTINCT t.name FROM tags t "
            "WHERE t.id NOT IN ("
            "SELECT tr.tag_id FROM tags_relations tr "
            "JOIN videodetails v ON tr.video_id = v.id "
            "WHERE v.views > 0)"));
    } else {
        query.prepare(QStringLiteral(
            "SELECT DISTINCT t.name FROM tags t "
            "WHERE t.id NOT IN ("
            "SELECT tr.tag_id FROM tags_relations tr "
            "JOIN videodetails v ON tr.video_id = v.id "
            "WHERE v.category = ? AND v.views > 0)"));
        query.addBindValue(category);
    }
    QStringList results;
    if (!query.exec()) return results;
    while (query.next()) {
        results.append(query.value(0).toString());
    }
    return results;
}


// ===========================================================================
// Session History
// ===========================================================================

QVector<SessionSummary> sqliteDB::getRecentSessions(int limit)
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "SELECT sh.id, date(sh.session_start) as day, sh.session_time, "
        "COUNT(wh.id) as video_count, "
        "COALESCE(GROUP_CONCAT(DISTINCT wh.category), '') as categories "
        "FROM session_history sh "
        "JOIN watch_history wh ON sh.id = wh.session_id "
        "GROUP BY sh.id "
        "ORDER BY sh.session_start DESC LIMIT ?"));
    query.addBindValue(limit);
    QVector<SessionSummary> results;
    if (!query.exec()) return results;
    while (query.next()) {
        SessionSummary s;
        s.sessionId = query.value(0).toInt();
        s.date = QDate::fromString(query.value(1).toString(), "yyyy-MM-dd");
        s.sessionTime = query.value(2).toDouble();
        s.videoCount = query.value(3).toInt();
        s.categories = query.value(4).toString().split(", ", Qt::SkipEmptyParts);
        results.append(s);
    }
    return results;
}

QVector<SessionEntry> sqliteDB::getSessionVideos(int sessionId)
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "SELECT date(wh.watched_at) as day, "
        "COALESCE(v.name, wh.video_path), "
        "v.author, wh.watched_time, sh.session_time, wh.completed "
        "FROM watch_history wh "
        "JOIN session_history sh ON wh.session_id = sh.id "
        "LEFT JOIN videodetails v ON wh.video_id = v.id "
        "WHERE wh.session_id = ? "
        "ORDER BY wh.id"));
    query.addBindValue(sessionId);
    QVector<SessionEntry> results;
    if (!query.exec()) return results;
    while (query.next()) {
        SessionEntry entry;
        entry.date = QDate::fromString(query.value(0).toString(), "yyyy-MM-dd");
        entry.videoName = query.value(1).toString();
        entry.author = query.value(2).toString();
        entry.watchedTime = query.value(3).toDouble();
        entry.sessionTime = query.value(4).toDouble();
        entry.completed = query.value(5).toBool();
        results.append(entry);
    }
    return results;
}

double sqliteDB::getAverageSessionTime()
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "SELECT COALESCE(AVG(session_time), 0) FROM session_history"));
    if (!query.exec()) return 0.0;
    if (query.first())
        return query.value(0).toDouble();
    return 0.0;
}

double sqliteDB::getAverageSessionsPerDay()
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "SELECT CAST(COUNT(*) AS REAL) / NULLIF(COUNT(DISTINCT date(session_start)), 0) "
        "FROM session_history"));
    if (!query.exec()) return 0.0;
    if (query.first())
        return query.value(0).toDouble();
    return 0.0;
}

double sqliteDB::getAverageWatchedTime()
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "SELECT COALESCE(AVG(watched_time), 0) FROM watch_history"));
    if (!query.exec()) return 0.0;
    if (query.first())
        return query.value(0).toDouble();
    return 0.0;
}

double sqliteDB::getAverageWatchTimePerDay()
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "SELECT COALESCE(SUM(wh.watched_time), 0) / NULLIF(COUNT(DISTINCT date(wh.watched_at)), 0) "
        "FROM watch_history wh "
        "WHERE wh.completed = 1"));
    if (!query.exec()) return 0.0;
    if (query.first())
        return query.value(0).toDouble();
    return 0.0;
}

double sqliteDB::getAverageSessionTimePerDay()
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "SELECT COALESCE(SUM(session_time), 0) / NULLIF(COUNT(DISTINCT date(session_start)), 0) "
        "FROM session_history "
        "WHERE id IN (SELECT DISTINCT session_id FROM watch_history WHERE completed = 1)"));
    if (!query.exec()) return 0.0;
    if (query.first())
        return query.value(0).toDouble();
    return 0.0;
}

double sqliteDB::getAverageCompletedPerDay()
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "SELECT CAST(COUNT(*) AS REAL) / NULLIF(COUNT(DISTINCT date(wh.watched_at)), 0) "
        "FROM watch_history wh "
        "WHERE wh.completed = 1"));
    if (!query.exec()) return 0.0;
    if (query.first())
        return query.value(0).toDouble();
    return 0.0;
}

std::tuple<int, int, double, double> sqliteDB::getSessionSummaryStats(int sessionId, double minWatchSeconds)
{
    if (sessionId <= 0)
        return {0, 0, 0.0, 0.0};

    QSqlQuery query(this->db);
    if (minWatchSeconds > 0.0) {
        query.prepare(QStringLiteral(
            "SELECT COUNT(*), "
            "       COALESCE(SUM(CASE WHEN completed THEN 1 ELSE 0 END), 0), "
            "       COALESCE(SUM(watched_time), 0) "
            "FROM watch_history WHERE session_id = ? AND watched_time >= ?"));
        query.addBindValue(sessionId);
        query.addBindValue(minWatchSeconds);
    } else {
        query.prepare(QStringLiteral(
            "SELECT COUNT(*), "
            "       COALESCE(SUM(CASE WHEN completed THEN 1 ELSE 0 END), 0), "
            "       COALESCE(SUM(watched_time), 0) "
            "FROM watch_history WHERE session_id = ?"));
        query.addBindValue(sessionId);
    }

    if (query.exec() && query.next()) {
        return {
            query.value(0).toInt(),
            query.value(1).toInt(),
            query.value(2).toDouble(),
            0.0  // session_time comes from session_history, passed by caller
        };
    }
    return {0, 0, 0.0, 0.0};
}

QStringList sqliteDB::getSessionCategories(int sessionId)
{
    QSqlQuery query(this->db);
    query.prepare(QStringLiteral(
        "SELECT DISTINCT category FROM watch_history WHERE session_id = ? ORDER BY category"));
    query.addBindValue(sessionId);
    QStringList cats;
    if (query.exec()) {
        while (query.next())
            cats.append(query.value(0).toString());
    }
    return cats;
}

int sqliteDB::getTotalWatchDays()
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "SELECT COUNT(DISTINCT date(wh.watched_at)) "
        "FROM watch_history wh "
        "WHERE wh.completed = 1"));
    if (!query.exec()) return 0;
    if (query.first())
        return query.value(0).toInt();
    return 0;
}

QDateTime sqliteDB::getFirstWatchDate()
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "SELECT MIN(session_start) FROM session_history"));
    if (!query.exec()) return {};
    if (query.first()) {
        return QDateTime::fromString(query.value(0).toString(), "yyyy-MM-dd HH:mm:ss");
    }
    return {};
}

int sqliteDB::insertSession(const QString& sessionStart)
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "INSERT INTO session_history (session_start, session_end, session_time) "
        "VALUES (?, NULL, 0)"));
    query.addBindValue(sessionStart);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at insertSession: %1").arg(query.lastError().text()), "Database", query.lastError().text());
        }
        return -1;
    }
    return query.lastInsertId().toInt();
}

bool sqliteDB::updateSessionEnd(int sessionId, const QString& sessionEnd, double sessionTime)
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "UPDATE session_history SET session_end = ?, session_time = ? WHERE id = ?"));
    query.addBindValue(sessionEnd);
    query.addBindValue(sessionTime);
    query.addBindValue(sessionId);
    if (!query.exec()) {
        if (qMainApp) {
            qMainApp->logger->log(QStringLiteral("Database Error at updateSessionEnd: %1").arg(query.lastError().text()), "Database", query.lastError().text());
        }
        return false;
    }
    return true;
}

void sqliteDB::bumpSessionTime(int sessionId, double sessionTime)
{
    QSqlQuery query = QSqlQuery(this->db);
    query.prepare(QStringLiteral(
        "UPDATE session_history SET session_time = ? WHERE id = ?"));
    query.addBindValue(sessionTime);
    query.addBindValue(sessionId);
    query.exec();  // best-effort; don't spam logs on every tick
}

void sqliteDB::closeOrphanedSessions()
{
    // Sessions left open by an ungraceful exit: session_end is NULL but
    // session_time was kept current by checkpoints. Derive session_end from it.
    QSqlQuery query(this->db);
    query.prepare(QStringLiteral(
        "UPDATE session_history SET session_end = datetime(session_start, '+' || CAST(session_time AS INTEGER) || ' seconds') "
        "WHERE session_end IS NULL"));
    if (query.exec() && query.numRowsAffected() > 0 && qMainApp) {
        qMainApp->logger->log(
            QStringLiteral("Closed %1 orphaned session(s) from prior ungraceful exit")
                .arg(query.numRowsAffected()),
            "Database");
    }
}
void sqliteDB::createTables() {

    QString videodetails = " CREATE TABLE \"videodetails\" ("
        "\"id\"	INTEGER NOT NULL,"
        "\"path\"	TEXT NOT NULL,"
        "\"author\"	TEXT DEFAULT '',"
        "\"name\"	TEXT NOT NULL,"
        "\"type\"	TEXT DEFAULT '',"
        "\"category\"	TEXT NOT NULL,"
        "\"progress\"	REAL DEFAULT 0,"
        "\"watched\"	TEXT DEFAULT No,"
        "\"views\"	INT DEFAULT 0,"
        "\"rating\"	REAL DEFAULT 0,"
        "\"date_created\"	DATE DEFAULT CURRENT_TIMESTAMP,"
        "\"last_watched\"	DATE,"
        "\"last_skipped\"	TEXT,"
        "UNIQUE(\"path\", \"category\"),"
        "PRIMARY KEY(\"id\" AUTOINCREMENT));";

    QString maininfo = " CREATE TABLE IF NOT EXISTS maininfo ("
        "name TEXT NOT NULL,"
        "value TEXT,"
        "category TEXT NOT NULL,"
        "PRIMARY KEY(name, category));";

    QString path_category_index = " CREATE INDEX path_category_index ON videodetails (path, category);";
    QString category_index = " CREATE INDEX category_index ON videodetails (category);";

    QString tags = " CREATE TABLE \"tags\" ("
        "\"id\"	INTEGER NOT NULL,"
        "\"name\"	TEXT NOT NULL UNIQUE,"
        "\"display_priority\"	INTEGER NOT NULL DEFAULT 100,"
        "\"weight\"	REAL NOT NULL DEFAULT 0.0,"
        "PRIMARY KEY(\"id\" AUTOINCREMENT)),"
        "CHECK(weight BETWEEN 0 AND 1);";

    QString tags_relations = " CREATE TABLE \"tags_relations\" ("
        "\"id\"	INTEGER NOT NULL,"
        "\"video_id\"	INTEGER NOT NULL,"
        "\"tag_id\"	INTEGER NOT NULL,"
        "FOREIGN KEY(\"video_id\") REFERENCES \"videodetails\"(\"id\") ON DELETE CASCADE ON UPDATE CASCADE,"
        "FOREIGN KEY(\"tag_id\") REFERENCES \"tags\"(\"id\") ON DELETE CASCADE ON UPDATE CASCADE,"
        "UNIQUE(\"video_id\",\"tag_id\"),"
        "PRIMARY KEY(\"id\" AUTOINCREMENT));";

    QString tags_priority_index = "CREATE INDEX \"tags_priority_index\" ON \"tags\" (\"display_priority\"	ASC); ";

    QString session_history =
        "CREATE TABLE IF NOT EXISTS session_history ("
        "\"id\"              INTEGER NOT NULL,"
        "\"session_start\"   TEXT NOT NULL,"
        "\"session_end\"     TEXT,"
        "\"session_time\"    REAL NOT NULL DEFAULT 0,"
        "PRIMARY KEY(\"id\" AUTOINCREMENT));";
    QString idx_sh_date     = "CREATE INDEX IF NOT EXISTS idx_session_history_date ON session_history(session_start);";
    QString idx_sh_time     = "CREATE INDEX IF NOT EXISTS idx_session_history_time ON session_history(session_time);";

    QString watch_history =
        "CREATE TABLE IF NOT EXISTS watch_history ("
        "\"id\"              INTEGER NOT NULL,"
        "\"video_id\"        INTEGER,"
        "\"session_id\"      INTEGER,"
        "\"category\"        TEXT NOT NULL,"
        "\"video_path\"      TEXT,"
        "\"watched_start\"   REAL NOT NULL DEFAULT 0,"
        "\"watched_end\"     REAL NOT NULL DEFAULT 0,"
        "\"watched_time\"    REAL NOT NULL DEFAULT 0,"
        "\"completed\"       BOOLEAN NOT NULL DEFAULT 0,"
        "\"watched_at\"      TEXT NOT NULL DEFAULT (datetime('now', 'localtime')),"
        "FOREIGN KEY(\"video_id\") REFERENCES videodetails(\"id\") ON DELETE SET NULL,"
        "FOREIGN KEY(\"session_id\") REFERENCES session_history(\"id\") ON DELETE SET NULL,"
        "PRIMARY KEY(\"id\" AUTOINCREMENT));";
    QString idx_wh_video      = "CREATE INDEX IF NOT EXISTS idx_watch_history_video ON watch_history(video_id);";
    QString idx_wh_category   = "CREATE INDEX IF NOT EXISTS idx_watch_history_category ON watch_history(category);";
    QString idx_wh_session    = "CREATE INDEX IF NOT EXISTS idx_watch_history_session ON watch_history(session_id);";
    QString idx_wh_watched_at = "CREATE INDEX IF NOT EXISTS idx_watch_history_watched_at ON watch_history(watched_at);";

    // Streak saves: purchased freezes (saved_date NULL, status 'stock') and
    // auto saves (pending/paid/failed) whose requirement is stored in base_amount + debt_amount.
    QString streak_saves =
        "CREATE TABLE IF NOT EXISTS streak_saves ("
        "\"id\"            INTEGER NOT NULL,"
        "\"saved_date\"    TEXT,"
        "\"kind\"          TEXT NOT NULL CHECK(kind IN ('freeze','auto')),"
        "\"status\"        TEXT NOT NULL DEFAULT 'applied' "
        "CHECK(status IN ('stock','applied','pending','paid','failed')),"
        "\"debt_unit\"     TEXT NOT NULL DEFAULT 'seconds' CHECK(debt_unit IN ('seconds','videos')),"
        "\"base_amount\"   REAL NOT NULL DEFAULT 0,"
        "\"debt_amount\"   REAL NOT NULL DEFAULT 0,"
        "\"debt_target\"   REAL NOT NULL DEFAULT 0,"
        "\"price_paid\"    INTEGER NOT NULL DEFAULT 0,"
        "\"created_at\"    TEXT NOT NULL DEFAULT (datetime('now','localtime')),"
        "\"resolved_at\"   TEXT,"
        "PRIMARY KEY(\"id\" AUTOINCREMENT));";
    QString idx_ss_date       = "CREATE INDEX IF NOT EXISTS idx_streak_saves_date ON streak_saves(saved_date);";
    QString idx_ss_status     = "CREATE INDEX IF NOT EXISTS idx_streak_saves_status ON streak_saves(status);";
    QString idx_ss_unique_day = "CREATE UNIQUE INDEX IF NOT EXISTS idx_streak_saves_unique_day ON streak_saves(saved_date) WHERE saved_date IS NOT NULL;";

    // Per-day streak log. mode and the two targets are written once, when the day first
    // becomes past, and are never updated: they record the rule the day was judged by.
    QString streak_days =
        "CREATE TABLE IF NOT EXISTS streak_days ("
        "\"day\"              TEXT NOT NULL PRIMARY KEY,"
        "\"mode\"             TEXT NOT NULL CHECK(mode IN ('time','videos')),"
        "\"target_seconds\"   REAL NOT NULL DEFAULT 0,"
        "\"target_videos\"    INTEGER NOT NULL DEFAULT 1,"
        "\"watched_seconds\"  REAL NOT NULL DEFAULT 0,"
        "\"completed_videos\" INTEGER NOT NULL DEFAULT 0,"
        "\"decided_at\"       TEXT NOT NULL DEFAULT (datetime('now','localtime')));";

    this->db.transaction();
    QSqlQuery query = QSqlQuery(this->db);
    query.exec(videodetails);
    query.exec(maininfo);
    query.exec(path_category_index);
    query.exec(category_index);
    query.exec(tags);
    query.exec(tags_relations);
    query.exec(tags_priority_index);
    query.exec(session_history);
    query.exec(idx_sh_date);
    query.exec(idx_sh_time);
    query.exec(watch_history);
    query.exec(idx_wh_video);
    query.exec(idx_wh_category);
    query.exec(idx_wh_session);
    query.exec(idx_wh_watched_at);
    query.exec(streak_saves);
    query.exec(streak_days);
    // debt_target arrived after the first streak-save release; older databases get the
    // column added, and their rows keep 0 so the target falls back to the chain.
    {
        QSqlQuery columns(this->db);
        bool hasDebtTarget = false;
        if (columns.exec(QStringLiteral("PRAGMA table_info(streak_saves)"))) {
            while (columns.next()) {
                if (columns.value(1).toString() == QStringLiteral("debt_target")) {
                    hasDebtTarget = true;
                    break;
                }
            }
        }
        if (!hasDebtTarget) {
            if (!query.exec(QStringLiteral("ALTER TABLE streak_saves ADD COLUMN \"debt_target\" REAL NOT NULL DEFAULT 0"))) {
                if (qMainApp) {
                    qMainApp->logger->log(QStringLiteral("Database Error adding streak_saves.debt_target: %1")
                        .arg(query.lastError().text()), "Database", query.lastError().text());
                }
            }
            bool repaired = false;
            QSqlQuery recheck(this->db);
            if (recheck.exec(QStringLiteral("PRAGMA table_info(streak_saves)"))) {
                while (recheck.next()) {
                    if (recheck.value(1).toString() == QStringLiteral("debt_target")) {
                        repaired = true;
                        break;
                    }
                }
            }
            // Without the column every streak debt query fails, so this cannot stay silent.
            if (!repaired && qMainApp) {
                qMainApp->showErrorMessage(QStringLiteral("Could not add streak_saves.debt_target; streak debts may not load."));
            }
        }
    }
    // last_skipped arrived with the staleness bias; older databases get the column added.
    {
        QSqlQuery columns(this->db);
        bool hasLastSkipped = false;
        if (columns.exec(QStringLiteral("PRAGMA table_info(videodetails)"))) {
            while (columns.next()) {
                if (columns.value(1).toString() == QStringLiteral("last_skipped")) {
                    hasLastSkipped = true;
                    break;
                }
            }
        }
        if (!hasLastSkipped) {
            if (!query.exec(QStringLiteral("ALTER TABLE videodetails ADD COLUMN \"last_skipped\" TEXT"))) {
                if (qMainApp) {
                    qMainApp->logger->log(QStringLiteral("Database Error adding videodetails.last_skipped: %1")
                        .arg(query.lastError().text()), "Database", query.lastError().text());
                }
            }
            bool repaired = false;
            QSqlQuery recheck(this->db);
            if (recheck.exec(QStringLiteral("PRAGMA table_info(videodetails)"))) {
                while (recheck.next()) {
                    if (recheck.value(1).toString() == QStringLiteral("last_skipped")) {
                        repaired = true;
                        break;
                    }
                }
            }
            // Without the column every staleness pool query fails, so this cannot stay silent.
            if (!repaired && qMainApp) {
                qMainApp->showErrorMessage(QStringLiteral("Could not add videodetails.last_skipped; random selection may not load."));
            }
        }
    }
    query.exec(idx_ss_date);
    query.exec(idx_ss_status);
    query.exec(idx_ss_unique_day);
    query.exec("INSERT OR IGNORE INTO maininfo(name, category, value) VALUES('current', 'MINUS', '')");
    query.exec("INSERT OR IGNORE INTO maininfo(name, category, value) VALUES('current', 'PLUS', '')");
    query.exec("INSERT OR IGNORE INTO maininfo(name, category, value) VALUES('currentIconPath', 'MINUS', '')");
    query.exec("INSERT OR IGNORE INTO maininfo(name, category, value) VALUES('currentIconPath', 'PLUS', '')");
    query.exec("INSERT OR IGNORE INTO maininfo(name, category, value) VALUES('counterVar', 'ALL', '0')");
    query.exec("INSERT OR IGNORE INTO maininfo(name, category, value) VALUES('sv_target_count', 'ALL', '0')");
    query.exec("INSERT OR IGNORE INTO maininfo(name, category, value) VALUES('sv_count', 'ALL', '0')");
    query.exec("INSERT OR IGNORE INTO maininfo(name, category, value) VALUES('timeWatchedIncrement', 'ALL', '0')");
    query.exec("INSERT OR IGNORE INTO maininfo(name, category, value) VALUES('next_choice_refresh_counter', 'PLUS', '0')");
    query.exec("INSERT OR IGNORE INTO maininfo(name, category, value) VALUES('next_choice_refresh_counter', 'MINUS', '0')");
    query.exec("INSERT OR IGNORE INTO maininfo(name, category, value) VALUES('next_choice_roll_counter', 'PLUS', '0')");
    query.exec("INSERT OR IGNORE INTO maininfo(name, category, value) VALUES('next_choice_roll_counter', 'MINUS', '0')");
    query.exec("INSERT OR IGNORE INTO maininfo(name, category, value) VALUES('last_video_goal_notified_date', 'ALL', '')");
    query.exec("INSERT OR IGNORE INTO maininfo(name, category, value) VALUES('last_time_goal_notified_date', 'ALL', '')");
    query.exec("INSERT OR IGNORE INTO maininfo(name, category, value) VALUES('last_milestone_date', 'ALL', '')");
    query.exec("INSERT OR IGNORE INTO maininfo(name, category, value) VALUES('last_video_milestone', 'ALL', '0')");
    query.exec("INSERT OR IGNORE INTO maininfo(name, category, value) VALUES('last_time_milestone', 'ALL', '0')");
    query.exec("INSERT OR IGNORE INTO maininfo(name, category, value) VALUES('last_streak_risk_notified_date', 'ALL', '')");
    query.exec("INSERT OR IGNORE INTO maininfo(name, category, value) VALUES('last_streak_risk_notified_time', 'ALL', '')");
    query.exec("INSERT OR IGNORE INTO maininfo(name, category, value) VALUES('streak_last_processed_date', 'ALL', '')");
    query.exec("INSERT OR IGNORE INTO maininfo(name, category, value) VALUES('streak_auto_save_consecutive', 'ALL', '0')");
    query.exec("INSERT OR IGNORE INTO maininfo(name, category, value) VALUES('streak_freeze_consecutive', 'ALL', '0')");
    query.exec("INSERT OR IGNORE INTO maininfo(name, category, value) VALUES('streak_freeze_last_purchase_date', 'ALL', '')");
    this->db.commit();
}

void sqliteDB::resetDB(QString category) {
    if (category == "ALL") {
        this->db.transaction();
        QSqlQuery query = QSqlQuery("DROP TABLE videodetails", this->db);
        if (!query.exec()) {
            if (qMainApp) {
                qMainApp->logger->log(QStringLiteral("Database Error at resetDB (%1): %2").arg(category, query.lastError().text()), "Database", query.lastError().text());
                qMainApp->showErrorMessage("resetDB " + category + " " + query.lastError().text());
            }
            this->db.rollback();
            return;
        }
        query.exec("DROP TABLE IF EXISTS watch_history");
        query.exec("DROP TABLE IF EXISTS session_history");
        query.exec("DROP TABLE IF EXISTS streak_saves");
        query.exec("DROP TABLE IF EXISTS streak_days");
        this->createTables();
        this->setMainInfoValue("current", "MINUS", "");
        this->setMainInfoValue("current", "PLUS", "");
        this->setMainInfoValue("currentIconPath", "MINUS", "");
        this->setMainInfoValue("currentIconPath", "PLUS", "");
        this->setMainInfoValue("sv_target_count", "ALL", "0");
        this->setMainInfoValue("sv_count", "ALL", "0");
        this->setMainInfoValue("streak_last_processed_date", "ALL", "");
        this->setMainInfoValue("streak_auto_save_consecutive", "ALL", "0");
        this->setMainInfoValue("streak_freeze_consecutive", "ALL", "0");
        this->setMainInfoValue("streak_freeze_last_purchase_date", "ALL", "");
        this->db.commit();
    }
    else {
        this->db.transaction();
        QSqlQuery query = QSqlQuery(this->db);
        query.prepare(QStringLiteral("DELETE FROM videodetails where category = ?"));
        query.addBindValue(category);
        if (!query.exec()) {
            if (qMainApp) {
                qMainApp->logger->log(QStringLiteral("Database Error at resetDB (%1): %2").arg(category, query.lastError().text()), "Database", query.lastError().text());
                qMainApp->showErrorMessage("resetDB " + category + " " + query.lastError().text());
            }
            this->db.rollback();
            return;
        }
        this->setMainInfoValue("current", category, "");
        this->setMainInfoValue("currentIconPath", category, "");
        this->db.commit();
    }
}

int sqliteDB::loadOrSaveDb(QSqlDatabase db, const char* zFilename, bool backup) {
    QVariant v = db.driver()->handle();
    if (v.isValid() && (qstrcmp(v.typeName(), "sqlite3*") == 0)) {
        // v.data() returns a pointer to the handle
        sqlite3* handle = *static_cast<sqlite3**>(v.data());
        if (handle) {
            sqlite3* pInMemory = handle;
            int rc;                   /* Function return code */
            sqlite3* pFile;           /* Database connection opened on zFilename */
            sqlite3_backup* pBackup;  /* Backup object used to copy data */
            sqlite3* pTo;             /* Database to copy to (pFile or pInMemory) */
            sqlite3* pFrom;           /* Database to copy from (pFile or pInMemory) */

            /* Open the database file identified by zFilename. Exit early if this fails
            ** for any reason. */
            rc = sqlite3_open(zFilename, &pFile);
            if (rc == SQLITE_OK) {

                pFrom = (backup ? pInMemory : pFile);
                pTo = (backup ? pFile : pInMemory);

                pBackup = sqlite3_backup_init(pTo, "main", pFrom, "main");
                if (pBackup) {
                    (void)sqlite3_backup_step(pBackup, -1);
                    (void)sqlite3_backup_finish(pBackup);
                }
                rc = sqlite3_errcode(pTo);
            }

            (void)sqlite3_close(pFile);
            return rc;
        }
    }
    return -1;
}

sqliteDB::~sqliteDB() {
    this->db.close();
}

//DROP TRIGGER sv_target_count_update_trigger;
//
//CREATE TRIGGER sv_target_count_update_trigger
//AFTER UPDATE OF watched ON videodetails
//FOR EACH ROW
//WHEN OLD.watched <> NEW.watched
//BEGIN
//UPDATE maininfo SET value = IFNULL(CAST(round(nonfh.c / CAST(fh.c AS FLOAT), 0) AS INTEGER), nonfh.c) FROM(SELECT COUNT(*) as c FROM videodetails WHERE category = "MINUS" AND watched = "No" AND type < > "FH") as nonfh, (SELECT COUNT(*) as c FROM videodetails WHERE category = "MINUS" AND watched = "No" AND type = "FH") as fh WHERE name = "sv_target_count";
//END;
//
//DROP TRIGGER sv_target_count_insert_trigger;
//
//CREATE TRIGGER sv_target_count_insert_trigger
//AFTER INSERT ON videodetails
//FOR EACH ROW
//WHEN NEW.category = "MINUS"
//BEGIN
//UPDATE maininfo SET value = IFNULL(CAST(round(nonfh.c / CAST(fh.c AS FLOAT), 0) AS INTEGER), nonfh.c) FROM(SELECT COUNT(*) as c FROM videodetails WHERE category = "MINUS" AND watched = "No" AND type < > "FH") as nonfh, (SELECT COUNT(*) as c FROM videodetails WHERE category = "MINUS" AND watched = "No" AND type = "FH") as fh WHERE name = "sv_target_count";
//END;
//
//DROP TRIGGER sv_target_count_delete_trigger;
//
//CREATE TRIGGER sv_target_count_delete_trigger
//AFTER DELETE ON videodetails
//FOR EACH ROW
//WHEN OLD.category = "MINUS"
//BEGIN
//UPDATE maininfo SET value = IFNULL(CAST(round(nonfh.c / CAST(fh.c AS FLOAT), 0) AS INTEGER), nonfh.c) FROM(SELECT COUNT(*) as c FROM videodetails WHERE category = "MINUS" AND watched = "No" AND type < > "FH") as nonfh, (SELECT COUNT(*) as c FROM videodetails WHERE category = "MINUS" AND watched = "No" AND type = "FH") as fh WHERE name = "sv_target_count";
//END;

// ---------------------------------------------------------------------------
// vacuumDB
// Runs VACUUM on the current database and returns the number of bytes freed.
// Calculates freed space as: freelist_count * page_size (bytes before vacuum).
// Returns -1 on error, -2 if VACUUM succeeded but measurement failed.
// ---------------------------------------------------------------------------
qint64 sqliteDB::vacuumDB()
{
    QSqlQuery q(db);

    // Read page size
    qint64 pageSize = 0;
    bool measured = true;
    if (q.exec("PRAGMA page_size") && q.next()) {
        pageSize = q.value(0).toLongLong();
    } else {
        measured = false;
        if (qMainApp)
            qMainApp->logger->log(QStringLiteral("vacuumDB: PRAGMA page_size failed: %1")
                .arg(q.lastError().text()), "Database", q.lastError().text());
    }

    // Read free (unused) page count before vacuum
    qint64 freelistCount = 0;
    if (q.exec("PRAGMA freelist_count") && q.next()) {
        freelistCount = q.value(0).toLongLong();
    } else if (measured) {
        measured = false;
        if (qMainApp)
            qMainApp->logger->log(QStringLiteral("vacuumDB: PRAGMA freelist_count failed: %1")
                .arg(q.lastError().text()), "Database", q.lastError().text());
    }

    const qint64 bytesFreed = freelistCount * pageSize;

    // Run VACUUM
    if (!q.exec("VACUUM")) {
        if (qMainApp)
            qMainApp->logger->log(QStringLiteral("vacuumDB: VACUUM failed: %1")
                .arg(q.lastError().text()), "Database", q.lastError().text());
        return -1;
    }

    return measured ? bytesFreed : -2;
}
