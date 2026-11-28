#include "stdafx.h"
#include "shokoAPI.h"
#include "utils.h"
#include <QFileInfo>
#include <QString>
#include <QJsonObject>
#include <QJsonDocument>
#include <QByteArray>
#include <QNetworkReply>
#include <QEventLoop>
#include <QUrlQuery>
#include "MainApp.h"

namespace {
	// Playlist and item ids are server-assigned ints. QJsonValue::toString() answers "" for a
	// number, so go through the variant to keep both the numeric and the string form readable.
	QString json_id(QJsonValue const& value) {
		return value.toVariant().toString();
	}
}

shokoAPI::shokoAPI(QString host_ip) {
    this->mgr = new QNetworkAccessManager();
    this->host_ip = host_ip;
}

bool shokoAPI::auth() {
    const QUrl url(this->host_ip + "/api/auth");
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    QJsonObject obj;
    QString user, password;
    if (qMainApp) {
        user = qMainApp->config->get("shoko_user");
        password = qMainApp->config->get("shoko_password");
    }
    obj["user"] = user;
    obj["pass"] = password;
    obj["device"] = "MediaManager";
    QJsonDocument doc(obj);
    QByteArray data = doc.toJson();
    // or
    // QByteArray data("{\"key1\":\"value1\",\"key2\":\"value2\"}");
    QNetworkReply* reply = this->mgr->post(request, data);
    QEventLoop loop;
    bool is_auth = false;
    QObject::connect(reply, &QNetworkReply::finished,&loop, &QEventLoop::quit);
    QObject::connect(reply, &QNetworkReply::finished, [&]() {
        if (reply->error() == QNetworkReply::NoError) {
            QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
            QJsonObject obj = doc.object();
            QJsonValue value = obj.value(QStringLiteral("apikey"));
            if (!value.isUndefined()) {
                this->apikey = value.toString();
                is_auth = true;
            }
        }
        else {
            QString err = reply->errorString();
            qDebug() << err;
            qMainApp->logger->log(QStringLiteral("Shoko API auth error:\n %1").arg(err), "ShokoAPI");
        }
        reply->deleteLater();
    });
    loop.exec();
    return is_auth;
}

bool shokoAPI::is_auth()
{
    if (!this->apikey.isEmpty())
        return true;
    return false;
}

QJsonArray shokoAPI::get_playlists() {
    QJsonArray output = QJsonArray();
    if (!this->is_auth())
        this->auth();
    if (!this->is_auth()) {
        qMainApp->logger->log(QStringLiteral("Shoko API get_playlists error:\n Missing API key."), "ShokoAPI");
        return output;
    }

    const QUrl url(this->host_ip + "/api/plugin/playlists");
    QNetworkRequest request(url);
    request.setRawHeader("apikey", this->apikey.toUtf8());

    QNetworkReply* reply = this->mgr->get(request);
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(reply, &QNetworkReply::finished, [&]() {
        if (reply->error() == QNetworkReply::NoError) {
            QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
            output = doc.array();
        }
        else {
            QString err = reply->errorString();
            qDebug() << err;
            qMainApp->logger->log(QStringLiteral("Shoko API get_playlists error:\n %1").arg(err), "ShokoAPI");
        }
        reply->deleteLater();
        });
    loop.exec();
    return output;
}

shokoAPI::NextItem shokoAPI::get_next(QString playlistId, QString scope, QString strategy) {
    NextItem output = NextItem();
    if (!this->is_auth())
        this->auth();
    if (!this->is_auth()) {
        qMainApp->logger->log(QStringLiteral("Shoko API get_next error:\n Missing API key."), "ShokoAPI");
        return output;
    }

    // The plugin resolves the item and its files server side; an exhausted playlist answers 200
    // with {"exhausted": true, "reason": ..., "itemCount": N} and nulls, an unknown id answers 404.
    //
    // scope=item returns one whole entry: every episode, every file, watch state ignored. That is
    // what the old client-side get_files() call produced, so the import no longer has to know how
    // the server models a series. scope=episode stays available for the old per-file walk.
    QUrl url(this->host_ip + "/api/plugin/playlists/" + playlistId + "/next");
    QUrlQuery query;
    if (!scope.isEmpty())
        query.addQueryItem(QStringLiteral("scope"), scope);
    // No strategy means "follow the playlist"; only send the override when the caller asked for one.
    if (!strategy.isEmpty())
        query.addQueryItem(QStringLiteral("strategy"), strategy);
    url.setQuery(query);
    QNetworkRequest request(url);
    request.setRawHeader("apikey", this->apikey.toUtf8());

    QNetworkReply* reply = this->mgr->get(request);
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(reply, &QNetworkReply::finished, [&]() {
        if (reply->error() == QNetworkReply::NoError) {
            QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
            QJsonObject json = doc.object();
            output.exhausted = json.value(QStringLiteral("exhausted")).toBool(false);
            // Absent on an older server: reason stays empty and itemCount 0, which the caller
            // already handles as "we do not know why".
            output.reason = json.value(QStringLiteral("reason")).toString();
            output.itemCount = json.value(QStringLiteral("itemCount")).toInt(0);
            output.itemId = json_id(json.value(QStringLiteral("itemId")));
            output.title = json.value(QStringLiteral("title")).toString();
            output.episodeLabel = json.value(QStringLiteral("episodeLabel")).toString();
            QJsonValue files = json.value(QStringLiteral("files"));
            if (files.isArray()) {
                for (const QJsonValue& file : files.toArray()) {
                    QString path = file.toObject().value(QStringLiteral("path")).toString();
                    if (!path.isEmpty())
                        output.files.append(path);
                }
            }
        }
        else {
            QString err = reply->errorString();
            qDebug() << err;
            qMainApp->logger->log(QStringLiteral("Shoko API get_next error:\n Playlist \"%1\" (scope %2, strategy %3): %4").arg(playlistId, scope, strategy.isEmpty() ? QStringLiteral("playlist") : strategy, err), "ShokoAPI");
            // A configured playlist whose id no longer exists answers 404. Report it as exhausted
            // with a reason the caller can tell apart from a playlist that simply has nothing left.
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (status == 404 || reply->error() == QNetworkReply::ContentNotFoundError) {
                output.exhausted = true;
                output.reason = QStringLiteral("not-found");
            }
        }
        reply->deleteLater();
        });
    loop.exec();
    return output;
}

bool shokoAPI::move_item(QString playlistId, QString itemId, QString toPlaylistId) {
    if (!this->is_auth())
        this->auth();
    if (!this->is_auth()) {
        qMainApp->logger->log(QStringLiteral("Shoko API move_item error:\n Missing API key."), "ShokoAPI");
        return false;
    }

    // toPlaylistId is an int in the request model; sending it as a string would not bind.
    bool parsed = false;
    int destination_id = toPlaylistId.toInt(&parsed);
    if (!parsed) {
        qMainApp->logger->log(QStringLiteral("Shoko API move_item error:\n Bad destination playlist id \"%1\".").arg(toPlaylistId), "ShokoAPI");
        return false;
    }

    const QUrl url(this->host_ip + "/api/plugin/playlists/" + playlistId + "/items/" + itemId + "/move");
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader("apikey", this->apikey.toUtf8());

    QJsonObject obj;
    obj["toPlaylistId"] = destination_id;
    QJsonDocument doc(obj);
    QByteArray data = doc.toJson();

    QNetworkReply* reply = this->mgr->post(request, data);
    QEventLoop loop;
    bool success = false;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(reply, &QNetworkReply::finished, [&]() {
        if (reply->error() == QNetworkReply::NoError) {
            success = true;
        }
        else {
            QString err = reply->errorString();
            qDebug() << err;
            qMainApp->logger->log(QStringLiteral("Shoko API move_item error:\n Item \"%1\" from playlist \"%2\" to \"%3\": %4").arg(itemId, playlistId, toPlaylistId, err), "ShokoAPI");
        }
        reply->deleteLater();
        });
    loop.exec();
    return success;
}

shokoAPI::~shokoAPI()
{
    delete this->mgr;
}
