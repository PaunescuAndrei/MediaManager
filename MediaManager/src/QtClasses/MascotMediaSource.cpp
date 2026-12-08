#include "stdafx.h"
#include "MascotMediaSource.h"
#include "MainApp.h"
#include "MainWindow.h"
#include "definitions.h"
#include "utils.h"
#include <QJsonArray>
#include <QJsonObject>
#include <QRandomGenerator>

namespace {
	QString drawVideoPath(const QList<VideoWeightedData>& pool, bool weighted,
		const WeightedBiasSettings& weightedSettings, QRandomGenerator& generator)
	{
		// bounded(0) never returns, so an empty pool is answered here.
		if (pool.isEmpty())
			return "";
		if (!weighted)
			return pool[generator.bounded(pool.size())].path;
		return utils::weightedRandomChoice(pool, generator,
			weightedSettings.bias_views, weightedSettings.bias_rating,
			weightedSettings.bias_tags, weightedSettings.bias_bpm,
			weightedSettings.bias_general, weightedSettings.bias_staleness,
			weightedSettings.no_views_weight,
			weightedSettings.no_rating_weight, weightedSettings.no_tags_weight,
			weightedSettings.staleness_skip_weight);
	}

	constexpr int VIDEO_DRAW_ATTEMPTS = 8;

	// One key per pool. Anything that is not an explicit Yes or No is All, which is also what the
	// query means by an empty watched array.
	QString normalizedWatched(const QString& watched)
	{
		if (watched.compare(QStringLiteral("Yes"), Qt::CaseInsensitive) == 0)
			return QStringLiteral("Yes");
		if (watched.compare(QStringLiteral("No"), Qt::CaseInsensitive) == 0)
			return QStringLiteral("No");
		return QStringLiteral("All");
	}
}

MascotMediaSource::MascotMediaSource(MainApp* App)
{
	this->App = App;
}

void MascotMediaSource::setAllFilesRandom(bool allFilesRandom)
{
	this->allFilesRandom = allFilesRandom;
}

void MascotMediaSource::setSeedSource(const QString& seedString, bool useSeed)
{
	this->seedString = seedString;
	this->seedEnabled = useSeed;
}

void MascotMediaSource::setWeightedChoice(bool weighted)
{
	this->weightedChoice = weighted;
}

void MascotMediaSource::initPaths()
{
	this->mascotsPaths = utils::getDirsQt(MASCOTS_PATH);
	this->mascotsAllPaths = utils::getFilesQt(MASCOTS_PATH, true);
}

void MascotMediaSource::refreshRng()
{
	// Seed 0 is bumped to 1: 0 would mean std::mt19937's default-constructed seed. The video generator is seeded once
	// per seed value and only advanced afterwards -- re-seeding per pick would return the same file every time.
	if (!this->App || !this->App->config) {
		if (!this->rngInitialized) {
			std::random_device rd;
			this->rng.seed(rd());
			this->rngInitialized = true;
		}
		if (!this->videoGenerator) {
			std::random_device rd;
			this->videoGenerator.emplace(rd());
		}
		return;
	}

	if (this->seedEnabled) {
		if (!this->rngInitialized || !this->lastUseSeed || this->seedString != this->lastSeedString) {
			QString salted = this->seedString;
			if (this->App->mainWindow)
				salted = this->App->mainWindow->saltSeed(this->seedString);
			quint32 seed = utils::stringToSeed(salted);
			if (seed == 0)
				seed = 1;
			this->rng.seed(seed);
			this->rngInitialized = true;
			this->videoGenerator.emplace(seed);
		}
	}
	else if (!this->rngInitialized || this->lastUseSeed) {
		std::random_device rd;
		this->rng.seed(rd());
		this->rngInitialized = true;
		this->videoGenerator.emplace(rd());
	}

	this->lastUseSeed = this->seedEnabled;
	this->lastSeedString = this->seedString;
}

QString MascotMediaSource::nextImagePath()
{
	// An empty directory list is deliberately not cached: a mascots folder created after startup has to be seen.
	if (!this->pathsInitialized || this->mascotsPaths.isEmpty()) {
		this->initPaths();
		this->pathsInitialized = true;
	}

	this->refreshRng();

	QString path;
	if (this->allFilesRandom) {
		if (!this->mascotsAllPaths.isEmpty())
			path = *utils::select_randomly(this->mascotsAllPaths.begin(), this->mascotsAllPaths.end(), this->rng);
	}
	else if (!this->mascotsPaths.isEmpty()) {
		const QString dirPath = *utils::select_randomly(this->mascotsPaths.begin(), this->mascotsPaths.end(), this->rng);
		const QStringList imageFiles = utils::getFilesQt(dirPath, true);
		if (!imageFiles.isEmpty())
			path = *utils::select_randomly(imageFiles.begin(), imageFiles.end(), this->rng);
	}
	return path;
}

QString MascotMediaSource::nextVideoPath(const QString& watched)
{
	const QString key = normalizedWatched(watched);
	this->ensureVideoPool(key);
	auto poolIt = this->videoPools.constFind(key);
	if (poolIt == this->videoPools.cend() || poolIt->isEmpty())
		return "";
	const QList<VideoWeightedData>& pool = *poolIt;

	this->refreshRng();
	if (!this->videoGenerator) {
		return "";
	}

	WeightedBiasSettings weightedSettings;
	if (this->weightedChoice) {
		if (this->App && this->App->mainWindow && this->App->config)
			weightedSettings = this->App->mainWindow->getWeightedBiasSettings();
		if (!weightedSettings.weighted_random_enabled) {
			weightedSettings.bias_general = 0;
			weightedSettings.bias_staleness = 0;
		}
	}

	// No exclusion: a pick may land on the file the main player has, which is the user's explicit call.
	// A known-failed path is re-drawn, and an exhausted draw answers "" -- the fallback to images.
	for (int attempt = 0; attempt < VIDEO_DRAW_ATTEMPTS; ++attempt) {
		const QString path = drawVideoPath(pool, this->weightedChoice, weightedSettings,
			*this->videoGenerator);
		if (path.isEmpty() || !this->failedVideoPaths.contains(path))
			return path;
	}
	return "";
}

void MascotMediaSource::noteVideoFailure(const QString& path)
{
	if (path.isEmpty())
		return;
	// Session-scoped: a file the backend cannot decode does not become decodable later, so
	// invalidateVideoPool() must not clear it -- the same file comes back after a reset or a db switch.
	this->failedVideoPaths.insert(path);
}

bool MascotMediaSource::isVideoFailed(const QString& path) const
{
	return !path.isEmpty() && this->failedVideoPaths.contains(path);
}

void MascotMediaSource::invalidateVideoPool()
{
	this->videoPoolsInitialized.clear();
	this->videoPools.clear();
}

int MascotMediaSource::videoPoolSize(const QString& watched) const
{
	const QString key = normalizedWatched(watched);
	this->ensureVideoPool(key);
	const auto poolIt = this->videoPools.constFind(key);
	return poolIt == this->videoPools.cend() ? 0 : static_cast<int>(poolIt->size());
}

void MascotMediaSource::ensureVideoPool(const QString& watched) const
{
	const QString key = normalizedWatched(watched);
	if (this->videoPoolsInitialized.contains(key))
		return;
	if (!this->App || !this->App->db || !this->App->mainWindow)
		return;

	// getRandomSettings with ignore_defaults forced on: the user's filters apply and the default
	// "watched only" does not. getVideos() never reads that key itself -- the `watched` array filters.
	QJsonObject settings = this->App->mainWindow->filterSettings.json;
	settings.insert("ignore_defaults", "True");
	// The layer's own watched switch replaces the list's: All is both statuses, not "whatever the
	// list filter says", or a hidden watched filter would quietly empty the pool.
	QJsonArray watchedValues;
	if (key != QStringLiteral("All"))
		watchedValues = QJsonArray{ key };
	settings.insert("watched", watchedValues);
	// A failed getVideos() comes back empty too, so videoPoolSize() == 0 means "no row passed" *or* "the query failed".
	this->videoPools[key] = this->App->db->getVideos(this->App->currentDB, settings);
	this->videoPoolsInitialized.insert(key);
}
