#pragma once
#include <QNetworkAccessManager>

class shokoAPI
{
public:
	struct NextItem {
		QString itemId = "";
		QString title = "";
		QString episodeLabel = "";
		QStringList files = QStringList();
		bool exhausted = false;
		// Only meaningful when exhausted: "empty", "all-watched" or "no-files". "" means the server
		// is older and did not say why.
		QString reason = "";
		int itemCount = 0;
	};
	QNetworkAccessManager* mgr;
	QString host_ip;
	QString apikey = "";
	shokoAPI(QString host_ip);
	bool auth();
	bool is_auth();
	QJsonArray get_playlists();
	// scope "item" asks the plugin for one whole playlist entry with all of its files (watch state
	// ignored), which is what MediaManager always inserted. "episode" walks unwatched files instead.
	// An empty strategy follows the playlist's own order; "head" forces position order and "random"
	// shuffles for this call only.
	NextItem get_next(QString playlistId, QString scope = QStringLiteral("item"), QString strategy = QString());
	bool move_item(QString playlistId, QString itemId, QString toPlaylistId);
	~shokoAPI();
};
