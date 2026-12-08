#include "stdafx.h"
#include "utils.h"
#include <QString>
#include <QDebug>
#include <algorithm>
#include <cctype>
#include <QProcess>
#include <math.h>
#include <cmath>
#include <QDir>
#include "MainApp.h"
#include <chrono>
#include <QDirIterator>
#include <QDir>
#include "tlhelp32.h"
#include <QLocalSocket>
#include "realtimeapiset.h"
#include <limits>

// Qt Multimedia for audio decoding
#include <QAudioDecoder>
#include <QAudioBuffer>
#include <QEventLoop>
#include <QUrl>
#include <QTimer>
#include <QGuiApplication>
#include <QScreen>
#include <QCursor>
#include <QMessageBox>
#include <QWidget>
#include <QWindow>

#ifdef Q_OS_WIN
#include <dwmapi.h>
#pragma comment(lib, "dwmapi.lib")
#endif
#include <atomic>

// SIMD intrinsics
#if defined(__AVX2__)
#include <immintrin.h>
#define USE_AVX2
#elif defined(__SSE2__) || defined(_M_X64) || defined(_M_AMD64)
#include <emmintrin.h>
#define USE_SSE2
#endif

// SIMD-optimized conversion functions
namespace AudioConversion {

#ifdef USE_AVX2
    // AVX2: Process 8 samples at once
    inline void convertInt16ToFloat_AVX2(const qint16* src, float* dst, size_t count) {
        constexpr float scale = 1.0f / 32768.0f;
        const __m256 vscale = _mm256_set1_ps(scale);

        size_t i = 0;
        // Process 8 samples at a time
        for (; i + 8 <= count; i += 8) {
            // Load 8 int16 values (128 bits)
            __m128i vi16 = _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + i));
            // Convert to int32 (256 bits)
            __m256i vi32 = _mm256_cvtepi16_epi32(vi16);
            // Convert to float
            __m256 vf = _mm256_cvtepi32_ps(vi32);
            // Scale
            vf = _mm256_mul_ps(vf, vscale);
            // Store
            _mm256_storeu_ps(dst + i, vf);
        }

        // Handle remaining samples
        for (; i < count; ++i) {
            dst[i] = static_cast<float>(src[i]) * scale;
        }
    }

    inline void convertInt32ToFloat_AVX2(const qint32* src, float* dst, size_t count) {
        constexpr float scale = 1.0f / 2147483648.0f;
        const __m256 vscale = _mm256_set1_ps(scale);

        size_t i = 0;
        // Process 8 samples at a time
        for (; i + 8 <= count; i += 8) {
            // Load 8 int32 values
            __m256i vi32 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src + i));
            // Convert to float
            __m256 vf = _mm256_cvtepi32_ps(vi32);
            // Scale
            vf = _mm256_mul_ps(vf, vscale);
            // Store
            _mm256_storeu_ps(dst + i, vf);
        }

        // Handle remaining samples
        for (; i < count; ++i) {
            dst[i] = static_cast<float>(src[i]) * scale;
        }
    }

    inline void convertUInt8ToFloat_AVX2(const quint8* src, float* dst, size_t count) {
        constexpr float scale = 1.0f / 128.0f;
        const __m256 vscale = _mm256_set1_ps(scale);
        const __m256 voffset = _mm256_set1_ps(-128.0f);

        size_t i = 0;
        // Process 8 samples at a time
        for (; i + 8 <= count; i += 8) {
            // Load 8 uint8 values
            __m128i vi8 = _mm_loadl_epi64(reinterpret_cast<const __m128i*>(src + i));
            // Convert uint8 to int32
            __m256i vi32 = _mm256_cvtepu8_epi32(vi8);
            // Convert to float
            __m256 vf = _mm256_cvtepi32_ps(vi32);
            // Add offset and scale
            vf = _mm256_add_ps(vf, voffset);
            vf = _mm256_mul_ps(vf, vscale);
            // Store
            _mm256_storeu_ps(dst + i, vf);
        }

        // Handle remaining samples
        for (; i < count; ++i) {
            dst[i] = (static_cast<float>(src[i]) - 128.0f) * scale;
        }
    }

#elif defined(USE_SSE2)
    // SSE2: Process 4 samples at once
    inline void convertInt16ToFloat_SSE2(const qint16* src, float* dst, size_t count) {
        constexpr float scale = 1.0f / 32768.0f;
        const __m128 vscale = _mm_set1_ps(scale);

        size_t i = 0;
        // Process 4 samples at a time
        for (; i + 4 <= count; i += 4) {
            // Load 4 int16 values and convert to int32
            __m128i vi16 = _mm_loadl_epi64(reinterpret_cast<const __m128i*>(src + i));
            __m128i vi32 = _mm_cvtepi16_epi32(vi16); // SSE4.1, fallback below if needed
            // Convert to float
            __m128 vf = _mm_cvtepi32_ps(vi32);
            // Scale
            vf = _mm_mul_ps(vf, vscale);
            // Store
            _mm_storeu_ps(dst + i, vf);
        }

        // Handle remaining samples
        for (; i < count; ++i) {
            dst[i] = static_cast<float>(src[i]) * scale;
        }
    }

    inline void convertInt32ToFloat_SSE2(const qint32* src, float* dst, size_t count) {
        constexpr float scale = 1.0f / 2147483648.0f;
        const __m128 vscale = _mm_set1_ps(scale);

        size_t i = 0;
        for (; i + 4 <= count; i += 4) {
            __m128i vi32 = _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + i));
            __m128 vf = _mm_cvtepi32_ps(vi32);
            vf = _mm_mul_ps(vf, vscale);
            _mm_storeu_ps(dst + i, vf);
        }

        for (; i < count; ++i) {
            dst[i] = static_cast<float>(src[i]) * scale;
        }
    }

    inline void convertUInt8ToFloat_SSE2(const quint8* src, float* dst, size_t count) {
        constexpr float scale = 1.0f / 128.0f;
        const __m128 vscale = _mm_set1_ps(scale);
        const __m128 voffset = _mm_set1_ps(-128.0f);

        size_t i = 0;
        for (; i + 4 <= count; i += 4) {
            // Manual conversion for uint8 to int32
            __m128i vi8 = _mm_cvtsi32_si128(*reinterpret_cast<const int*>(src + i));
            __m128i zero = _mm_setzero_si128();
            __m128i vi16 = _mm_unpacklo_epi8(vi8, zero);
            __m128i vi32 = _mm_unpacklo_epi16(vi16, zero);

            __m128 vf = _mm_cvtepi32_ps(vi32);
            vf = _mm_add_ps(vf, voffset);
            vf = _mm_mul_ps(vf, vscale);
            _mm_storeu_ps(dst + i, vf);
        }

        for (; i < count; ++i) {
            dst[i] = (static_cast<float>(src[i]) - 128.0f) * scale;
        }
    }
#endif

    // Fallback scalar implementations
    inline void convertInt16ToFloat_Scalar(const qint16* src, float* dst, size_t count) {
        constexpr float scale = 1.0f / 32768.0f;
        for (size_t i = 0; i < count; ++i) {
            dst[i] = static_cast<float>(src[i]) * scale;
        }
    }

    inline void convertInt32ToFloat_Scalar(const qint32* src, float* dst, size_t count) {
        constexpr float scale = 1.0f / 2147483648.0f;
        for (size_t i = 0; i < count; ++i) {
            dst[i] = static_cast<float>(src[i]) * scale;
        }
    }

    inline void convertUInt8ToFloat_Scalar(const quint8* src, float* dst, size_t count) {
        constexpr float scale = 1.0f / 128.0f;
        for (size_t i = 0; i < count; ++i) {
            dst[i] = (static_cast<float>(src[i]) - 128.0f) * scale;
        }
    }

    // Unified interface that selects best implementation
    inline void convertInt16ToFloat(const qint16* src, float* dst, size_t count) {
#ifdef USE_AVX2
        convertInt16ToFloat_AVX2(src, dst, count);
#elif defined(USE_SSE2)
        convertInt16ToFloat_SSE2(src, dst, count);
#else
        convertInt16ToFloat_Scalar(src, dst, count);
#endif
    }

    inline void convertInt32ToFloat(const qint32* src, float* dst, size_t count) {
#ifdef USE_AVX2
        convertInt32ToFloat_AVX2(src, dst, count);
#elif defined(USE_SSE2)
        convertInt32ToFloat_SSE2(src, dst, count);
#else
        convertInt32ToFloat_Scalar(src, dst, count);
#endif
    }

    inline void convertUInt8ToFloat(const quint8* src, float* dst, size_t count) {
#ifdef USE_AVX2
        convertUInt8ToFloat_AVX2(src, dst, count);
#elif defined(USE_SSE2)
        convertUInt8ToFloat_SSE2(src, dst, count);
#else
        convertUInt8ToFloat_Scalar(src, dst, count);
#endif
    }
}

// Optimized helper to read audio file using QAudioDecoder with SIMD conversion
bool utils::readAudioFile(const QString& path, std::vector<float>& audioData, int& sampleRate, int& channels, const std::atomic<bool>* cancelFlag) {
    QAudioDecoder decoder;
    decoder.setSource(QUrl::fromLocalFile(path));

    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    bool success = true;
    bool cancelled = false;
    audioData.clear();
    sampleRate = 0;
    channels = 0;

    // Batch buffers for fewer allocations and faster processing
    std::vector<QAudioBuffer> buffers;
    buffers.reserve(100);

    // Check cancellation before starting
    if (cancelFlag && cancelFlag->load()) {
        return false;
    }

    // Collect all buffers first
    QObject::connect(&decoder, &QAudioDecoder::bufferReady, [&]() {
        if (cancelFlag && cancelFlag->load()) {
            decoder.stop();
            cancelled = true;
            timer.stop();
            loop.quit();
            return;
        }
        timer.start(15000);
        QAudioBuffer buffer = decoder.read();
        if (buffer.isValid()) {
            buffers.push_back(buffer);
        }
        });

    QObject::connect(&decoder, &QAudioDecoder::finished, [&]() {
        timer.stop();
        if (cancelled || buffers.empty()) {
            success = false;
            loop.quit();
            return;
        }

        // Get format from first buffer
        const auto& firstBuffer = buffers[0];
        sampleRate = firstBuffer.format().sampleRate();
        channels = firstBuffer.format().channelCount();
        QAudioFormat::SampleFormat format = firstBuffer.format().sampleFormat();

        // Calculate total size for single allocation
        size_t totalSamples = 0;
        for (const auto& buffer : buffers) {
            totalSamples += buffer.sampleCount();
        }
        audioData.reserve(totalSamples);

        // Process all buffers at once based on format with SIMD optimization
        if (format == QAudioFormat::Float) {
            // Fast path - direct copy
            for (const auto& buffer : buffers) {
                const float* data = buffer.constData<float>();
                int count = buffer.sampleCount();
                audioData.insert(audioData.end(), data, data + count);
            }
        }
        else if (format == QAudioFormat::Int16) {
            // SIMD-optimized Int16 conversion
            for (const auto& buffer : buffers) {
                const qint16* data = buffer.constData<qint16>();
                int count = buffer.sampleCount();
                size_t oldSize = audioData.size();
                audioData.resize(oldSize + count);
                float* dest = audioData.data() + oldSize;

                AudioConversion::convertInt16ToFloat(data, dest, count);
            }
        }
        else if (format == QAudioFormat::Int32) {
            // SIMD-optimized Int32 conversion
            for (const auto& buffer : buffers) {
                const qint32* data = buffer.constData<qint32>();
                int count = buffer.sampleCount();
                size_t oldSize = audioData.size();
                audioData.resize(oldSize + count);
                float* dest = audioData.data() + oldSize;

                AudioConversion::convertInt32ToFloat(data, dest, count);
            }
        }
        else if (format == QAudioFormat::UInt8) {
            // SIMD-optimized UInt8 conversion
            for (const auto& buffer : buffers) {
                const quint8* data = buffer.constData<quint8>();
                int count = buffer.sampleCount();
                size_t oldSize = audioData.size();
                audioData.resize(oldSize + count);
                float* dest = audioData.data() + oldSize;

                AudioConversion::convertUInt8ToFloat(data, dest, count);
            }
        }
        else {
            qWarning() << "Unsupported sample format:" << format;
            success = false;
        }

        loop.quit();
        });

    QObject::connect(&decoder, qOverload<QAudioDecoder::Error>(&QAudioDecoder::error),
        [&](QAudioDecoder::Error error) {
            timer.stop();
            qWarning() << "Audio decode error:" << decoder.errorString();
            decoder.stop();
            success = false;
            loop.quit();
        });

    
    QObject::connect(&timer, &QTimer::timeout, [&]() {
        qWarning() << "Audio decode timeout for:" << path;
        success = false;
        decoder.stop();
        loop.quit();
    });

    timer.start(15000); // 15 seconds timeout
    decoder.start();
    loop.exec();

    return success && !audioData.empty() && sampleRate > 0 && channels > 0;
}

static BOOL CALLBACK utils::enumWindowCallback(HWND hWnd, LPARAM lparam)
{
	QPair<qint64, QList<HWND>*>* pair = (QPair<qint64, QList<HWND>*>*)lparam;
	qint64 pid = pair->first;
	QList<HWND>* hwnds = pair->second;
	DWORD found_pid = 0;
	if (IsWindowVisible(hWnd) && IsWindowEnabled(hWnd)) {
		GetWindowThreadProcessId(hWnd, &found_pid);
		if (pid == found_pid) {
			hwnds->append(hWnd);
		}
	}
	return true;
}

DWORD utils::checkProcRunning(std::string procfilename) {
	bool found = false;
	DWORD id = 0;
	HANDLE hsnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	PROCESSENTRY32 p32;
	p32.dwSize = sizeof(p32);
	BOOL hres = Process32First(hsnap, &p32);
	while (hres) {
		if (strcmp(p32.szExeFile, procfilename.c_str()) == 0) {
			id = p32.th32ProcessID;
			return id;
		}
		hres = Process32Next(hsnap, &p32);
	}
	CloseHandle(hsnap);
	return id;
}

QString utils::pathAppend(const QString& path1, const QString& path2)
{
	return path1 % QDir::separator() % path2;
}

QString utils::getParentDirectoryName(QString path, int depth) {
	QDir mainpath = QDir(path);
	//std::filesystem::path mainpath = std::filesystem::path(path);
	for (int i = 0; i < depth; i++) {
		mainpath.cdUp();
		//mainpath = mainpath.parent_path();
	}
	return mainpath.dirName();
}

int utils::randint(int start, int stop, quint32 seed) {
	QRandomGenerator generator;
	if (seed == 0) {
		generator.seed(QRandomGenerator::global()->generate());
	}
	else {
		generator.seed(seed);
	}
	std::mt19937 gen{ generator.generate()};
	std::uniform_int_distribution<> distribution(start, stop);
	return distribution(gen);
}

double utils::randfloat(double start, double stop, quint32 seed)
{
	QRandomGenerator generator;
	if (seed == 0) {
		generator.seed(QRandomGenerator::global()->generate());
	}
	else {
		generator.seed(seed);
	}
	std::mt19937 gen{ generator.generate() };
	std::uniform_real_distribution<> distribution(start, stop);
	return distribution(gen);
}

QList<HWND> utils::get_hwnds_for_pid(qint64 pid) {
	QList<HWND> hwnds = QList<HWND>();
	QPair<qint64, QList<HWND>*> pair = QPair<qint64, QList<HWND>*>(pid,&hwnds);
	EnumWindows(enumWindowCallback, (LPARAM)&pair);
	return hwnds;
}

void utils::bring_hwnd_to_foreground_attach_method(HWND hwnd)
{
	if (!IsWindow(hwnd)) return;

	//relation time of SetForegroundWindow lock
	DWORD lockTimeOut = 0;
	HWND  hCurrWnd = GetForegroundWindow();
	DWORD dwThisTID = GetCurrentThreadId(),
		dwCurrTID = GetWindowThreadProcessId(hCurrWnd, 0);

	//we need to bypass some limitations from Microsoft :)
	if (dwThisTID != dwCurrTID)
	{
		AttachThreadInput(dwThisTID, dwCurrTID, TRUE);

		SystemParametersInfo(SPI_GETFOREGROUNDLOCKTIMEOUT, 0, &lockTimeOut, 0);
		SystemParametersInfo(SPI_SETFOREGROUNDLOCKTIMEOUT, 0, 0, SPIF_SENDWININICHANGE |
			SPIF_UPDATEINIFILE);

		AllowSetForegroundWindow(ASFW_ANY);
	}

	bring_hwnd_to_foreground(hwnd);

	if (dwThisTID != dwCurrTID)
	{
		SystemParametersInfo(SPI_SETFOREGROUNDLOCKTIMEOUT, 0,
			(PVOID)(size_t)lockTimeOut, SPIF_SENDWININICHANGE | SPIF_UPDATEINIFILE);
		AttachThreadInput(dwThisTID, dwCurrTID, FALSE);
	}
}

void utils::bring_hwnd_to_foreground_alt_method(HWND hwnd) {
	if (!IsWindow(hwnd)) return;

	INPUT input = { 0 };
	input.type = INPUT_KEYBOARD;
	input.ki.wVk = VK_MENU;

	//to unlock SetForegroundWindow we need to imitate Alt pressing
	if (!GetAsyncKeyState(VK_MENU))
	{
		input.ki.dwFlags = 0;
		SendInput(1, &input, sizeof(INPUT));
	}

	bring_hwnd_to_foreground(hwnd);

	if (GetAsyncKeyState(VK_MENU))
	{
		input.ki.dwFlags = KEYEVENTF_KEYUP;
		SendInput(1, &input, sizeof(INPUT));
	}
}

void utils::bring_hwnd_to_foreground_console_method(HWND hwnd) {
	AllocConsole();
	auto hWndConsole = GetConsoleWindow();
	SetWindowPos(hWndConsole, 0, 0, 0, 0, 0, SWP_NOACTIVATE);
	FreeConsole();
	SetForegroundWindow(hwnd);
}

void utils::bring_hwnd_to_foreground(HWND hwnd) {
	//We can just call ShowWindow & SetForegroundWindow to bring hwnd to front. 
	//But that would also take maximized window out of maximized state. 
	//Using GetWindowPlacement preserves maximized state
	WINDOWPLACEMENT place;
	memset(&place, 0, sizeof(WINDOWPLACEMENT));
	place.length = sizeof(WINDOWPLACEMENT);
	GetWindowPlacement(hwnd, &place);

	switch (place.showCmd)
	{
	case SW_SHOWMAXIMIZED:
		ShowWindow(hwnd, SW_SHOWMAXIMIZED);
		break;
	case SW_SHOWMINIMIZED:
		ShowWindow(hwnd, SW_RESTORE);
		break;
	default:
		ShowWindow(hwnd, SW_SHOW);
		break;
	}
	SetForegroundWindow(hwnd);
}

void utils::bring_hwnd_to_foreground_all(HWND hwnd, IUIAutomation* uiAutomation)
{
	// Two UI-Automation attempts (the only method that actually ran before,
	// because the old fallback arms were unreachable `else if`s), then the
	// least invasive fallback: ShowWindow + SetForegroundWindow. The riskier
	// methods below stay disabled unless a concrete reliability problem calls
	// for them.
	utils::bring_hwnd_to_foreground_uiautomation_method(hwnd, uiAutomation);
	if (GetForegroundWindow() != hwnd)
		utils::bring_hwnd_to_foreground_uiautomation_method(hwnd, uiAutomation);

	// Active fallback: preserves maximized/minimized state via GetWindowPlacement.
	if (GetForegroundWindow() != hwnd)
		utils::bring_hwnd_to_foreground(hwnd);

	// Disabled on purpose (see the comment above):
	// - bring_hwnd_to_foreground_console_method()  (allocates a console)
	// - bring_hwnd_to_foreground_alt_method()      (synthesizes an Alt keypress)
	// - bring_hwnd_to_foreground_attach_method()   (changes the global foreground lock timeout)
	//if (GetForegroundWindow() != this->old_foreground_window)
	//	bring_hwnd_to_foreground_attach_method(this->old_foreground_window);
}

bool utils::is_player_window_focused(HWND playerHwnd)
{
	if (!playerHwnd)
		return false;
	const HWND foreground = GetForegroundWindow();
	if (!foreground)
		return false;
	return foreground == playerHwnd || IsChild(playerHwnd, foreground);
}

void utils::keep_window_in_front_tick(QWidget* window, HWND playerHwnd, IUIAutomation* uiAutomation)
{
	if (!window)
		return;
	const HWND windowHwnd = (HWND)window->winId();
	const HWND foreground = GetForegroundWindow();
	DWORD foregroundPid = 0;
	if (foreground)
		GetWindowThreadProcessId(foreground, &foregroundPid);
	const bool playerFocused = utils::is_player_window_focused(playerHwnd);
	const bool appFocused = foreground && foregroundPid == GetCurrentProcessId();
	if (!playerFocused && !appFocused) {
		// An unrelated app has focus: stop floating above it. Merely dropping the topmost
		// flag leaves the window at its current z-order, still above the window that was
		// just activated, so explicitly send it to the bottom as well. It stays open and
		// comes back when this app or the player is activated.
		SetWindowPos(windowHwnd, HWND_NOTOPMOST, 0, 0, 0, 0,
			SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
		SetWindowPos(windowHwnd, HWND_BOTTOM, 0, 0, 0, 0,
			SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
		return;
	}
	// Do not fight an Alt+Tab in progress. This only gates bringing a window forward;
	// the lowering above still runs while Alt is held.
	if (QGuiApplication::queryKeyboardModifiers() & Qt::AltModifier)
		return;
	if (playerFocused) {
		// The player took focus; bring the window back and focus it.
		SetWindowPos(windowHwnd, HWND_TOPMOST, 0, 0, 0, 0,
			SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
		utils::bring_hwnd_to_foreground_uiautomation_method(windowHwnd, uiAutomation);
		window->raise();
		window->activateWindow();
		return;
	}
	// This app is active: keep the window above a topmost fullscreen player, but do not
	// activate it again when it is already the foreground window.
	SetWindowPos(windowHwnd, HWND_TOPMOST, 0, 0, 0, 0,
		SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
	if (foreground != windowHwnd) {
		utils::bring_hwnd_to_foreground_uiautomation_method(windowHwnd, uiAutomation);
		window->activateWindow();
	}
	window->raise();
}

QTimer* utils::start_keep_window_in_front(QWidget* window, HWND playerHwnd, IUIAutomation* uiAutomation, int intervalMs)
{
	if (!window)
		return nullptr;
	if (intervalMs <= 0)
		intervalMs = 50;
	QTimer* timer = new QTimer(window);
	timer->setInterval(intervalMs);
	QObject::connect(timer, &QTimer::timeout, window, [window, playerHwnd, uiAutomation] {
		utils::keep_window_in_front_tick(window, playerHwnd, uiAutomation);
	});
	timer->start();
	return timer;
}

void utils::set_window_cloaked(QWidget* window, bool cloaked)
{
#ifdef Q_OS_WIN
	if (!window)
		return;
	// DWMWA_CLOAK keeps the window mapped but stops DWM from composing it,
	// which is the only reliable way to suppress the origin ghost Windows
	// presents when a top-level window is first shown.
	BOOL value = cloaked ? TRUE : FALSE;
	DwmSetWindowAttribute(reinterpret_cast<HWND>(window->winId()), DWMWA_CLOAK, &value, sizeof(value));
#else
	Q_UNUSED(window);
	Q_UNUSED(cloaked);
#endif
}

void utils::set_window_cloaked(QWindow* window, bool cloaked)
{
#ifdef Q_OS_WIN
	if (!window)
		return;
	BOOL value = cloaked ? TRUE : FALSE;
	DwmSetWindowAttribute(reinterpret_cast<HWND>(window->winId()), DWMWA_CLOAK, &value, sizeof(value));
#else
	Q_UNUSED(window);
	Q_UNUSED(cloaked);
#endif
}

namespace {
class FirstPaintUncloakFilter : public QObject
{
public:
	explicit FirstPaintUncloakFilter(QWidget* window) : QObject(window), window(window) {}

protected:
	bool eventFilter(QObject* obj, QEvent* event) override
	{
		if (event->type() == QEvent::Paint) {
			utils::set_window_cloaked(this->window, false);
			this->deleteLater();
		}
		return QObject::eventFilter(obj, event);
	}

private:
	QWidget* window;
};
}

void utils::cloak_until_first_paint(QWidget* window)
{
#ifdef Q_OS_WIN
	if (!window)
		return;
	utils::set_window_cloaked(window, true);
	window->installEventFilter(new FirstPaintUncloakFilter(window));
	// Safety net: never leave the window cloaked if it somehow never paints.
	QTimer::singleShot(250, window, [window] { utils::set_window_cloaked(window, false); });
#else
	Q_UNUSED(window);
#endif
}

void utils::center_widget_on_active_screen(QWidget* widget)
{
	if (!widget)
		return;
	QScreen* screen = QGuiApplication::screenAt(QCursor::pos());
	if (!screen)
		screen = QGuiApplication::primaryScreen();
	if (!screen)
		return;
	widget->adjustSize();
	const QRect available = screen->availableGeometry();
	widget->move(available.center() - widget->rect().center());
}

void utils::exec_topmost_message_box(QMessageBox& box, IUIAutomation* uiAutomation, HWND playerHwnd, int intervalMs)
{
	// No parent/owner: activating an owned popup can restore the owner window, which
	// would drag the main window over the video. An unparented application-modal window
	// blocks the app without touching any other window. Tool keeps it out of the taskbar
	// and Alt+Tab, like the parented dialogs.
	box.setWindowFlag(Qt::Tool, true);
	box.setWindowModality(Qt::ApplicationModal);
	utils::center_widget_on_active_screen(&box);
	const HWND popupHwnd = (HWND)box.winId();
	SetWindowPos(popupHwnd, HWND_TOPMOST, 0, 0, 0, 0,
		SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
	QTimer* bringToFrontTimer = utils::start_keep_window_in_front(&box, playerHwnd, uiAutomation, intervalMs);
	box.exec();
	if (bringToFrontTimer)
		bringToFrontTimer->stop();
}

bool utils::is_hwnd_full_screen(HWND hwnd) {
	tagRECT full_screen_rect = { 0,0,GetSystemMetrics(0),GetSystemMetrics(1) };
	tagRECT lprect;
	GetWindowRect(hwnd, &lprect);
	if (lprect.right == full_screen_rect.right && lprect.bottom == full_screen_rect.bottom)
		return true;
	return false;
}

bool utils::is_pid_full_screen(qint64 pid, HWND hwnd) {
	try {
		tagRECT full_screen_rect = { 0,0,GetSystemMetrics(0),GetSystemMetrics(1) };
		tagRECT lprect;
		if (hwnd == nullptr) {
			QList<HWND> hwnds = get_hwnds_for_pid(pid);
			for (HWND &hw : hwnds) {
				GetWindowRect(hw, &lprect);
				if (lprect.right == full_screen_rect.right && lprect.bottom == full_screen_rect.bottom)
					return true;
			}
		}
		else {
			GetWindowRect(hwnd, &lprect);
			if (lprect.right == full_screen_rect.right && lprect.bottom == full_screen_rect.bottom)
				return true;
		}
		return false;
	}
	catch (...) {
		return false;
	}
	return false;
}

bool utils::bring_hwnd_to_foreground_uiautomation_method(HWND hwnd, IUIAutomation* uiAutomation)
{
	bool result = false;
	// First restore if window is minimized
	WINDOWPLACEMENT placement{};
	placement.length = sizeof(placement);

	if (!GetWindowPlacement(hwnd, &placement))
		return false;

	bool minimized = placement.showCmd == SW_SHOWMINIMIZED;
	if (minimized)
		ShowWindow(hwnd, SW_RESTORE);

	// Then bring it to front using UI automation
	// stupid microsoft exception, just ignore it, it works
	IUIAutomationElement* window = nullptr;
	if (SUCCEEDED(uiAutomation->ElementFromHandle(hwnd, &window)))
	{
		if (SUCCEEDED(window->SetFocus()))
		{
			result = true;
		}
		window->Release();
	}
	return result;
}

qreal utils::volume_convert(int volume)
{
	return QAudio::convertVolume(volume / qreal(100.0), QAudio::LogarithmicVolumeScale, QAudio::LinearVolumeScale);
}

void utils::bring_pid_to_foreground(qint64 pid, HWND hwnd) {
	if (hwnd == nullptr) {
		QList<HWND> hwnds = get_hwnds_for_pid(pid);
		for (HWND &hw : hwnds) {
			bring_hwnd_to_foreground(hw);
		}
	}
	else {
		bring_hwnd_to_foreground(hwnd);
	}
}


bool utils::text_to_bool(std::string str) {
	std::transform(str.begin(), str.end(), str.begin(), ::tolower);
	std::istringstream is(str);
	bool b;
	is >> std::boolalpha >> b;
	return b;
}

std::string utils::bool_to_text(bool b)
{
	std::stringstream converter;
	converter << std::boolalpha << b;   // flag boolalpha calls converter.setf(std::ios_base::boolalpha)
	std::string tmp = converter.str();
	tmp[0] = toupper(tmp[0]);
	return tmp;
}

QString utils::bool_to_text_qt(bool b)
{
	if (b)
		return "True";
	else
		return "False";
}

bool utils::pid_exists(qint64 pid) {
	//not implemented
	return false;
}

QList<std::string> utils::getFiles(std::string directory,bool recursive, bool relative_path)
{
	QList<std::string> files = QList<std::string>();
	QDir dir(QString::fromStdString(directory));
	if (recursive) {
		QDirIterator it(QString::fromStdString(directory), QDir::Files, QDirIterator::Subdirectories);
		while (it.hasNext()) {
			files.append(QDir::toNativeSeparators(relative_path ? dir.relativeFilePath(it.next()) : it.next()).toStdString());
		}
		//for (const auto& entry : std::filesystem::recursive_directory_iterator(directory, std::filesystem::directory_options::skip_permission_denied)) {
		//	files.append(entry.path().string());
		//}
	}
	else {
		QDirIterator it(QString::fromStdString(directory), QDir::Files, QDirIterator::NoIteratorFlags);
		while (it.hasNext()) {
			files.append(QDir::toNativeSeparators(relative_path ? dir.relativeFilePath(it.next()) : it.next()).toStdString());
		}
		//for (const auto& entry : std::filesystem::directory_iterator(directory, std::filesystem::directory_options::skip_permission_denied)) {
		//	files.append(entry.path().string());
		//}
	}
	return files;
}

QStringList utils::getFilesQt(QString directory,bool recursive, bool relative_path) {
	QStringList files = QStringList();
	QDir dir(directory);
	if (recursive) {
		QDirIterator it(directory, QDir::Files, QDirIterator::Subdirectories);
		while (it.hasNext()) {
			files.append(dir.toNativeSeparators(relative_path ? dir.relativeFilePath(it.next()) : it.next()));
		}
		//for (const auto& entry : std::filesystem::recursive_directory_iterator(directory, std::filesystem::directory_options::skip_permission_denied)) {
		//	files.append(QString::fromStdString(entry.path().string()));
		//}
	}
	else {
		QDirIterator it(directory, QDir::Files, QDirIterator::NoIteratorFlags);
		while (it.hasNext()) {
			files.append(dir.toNativeSeparators(relative_path ? dir.relativeFilePath(it.next()) : it.next()));
		}
		//for (const auto& entry : std::filesystem::directory_iterator(directory, std::filesystem::directory_options::skip_permission_denied)) {
		//	files.append(QString::fromStdString(entry.path().string()));
		//}
	}
	return files;
}

QList<std::string> utils::getDirs(std::string directory, bool recursive)
{
	QList<std::string> files = QList<std::string>();
	if (recursive) {
		QDirIterator it(QString::fromStdString(directory), QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
		while (it.hasNext()) {
			files.append(it.next().toStdString());
		}
		//for (const auto& entry : std::filesystem::recursive_directory_iterator(directory, std::filesystem::directory_options::skip_permission_denied)) {
		//	files.append(entry.path().string());
		//}
	}
	else {
		QDirIterator it(QString::fromStdString(directory), QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::NoIteratorFlags);
		while (it.hasNext()) {
			files.append(it.next().toStdString());
		}
		//for (const auto& entry : std::filesystem::directory_iterator(directory, std::filesystem::directory_options::skip_permission_denied)) {
		//	files.append(entry.path().string());
		//}
	}
	return files;
}

QStringList utils::getDirsQt(QString directory, bool recursive) {
	QStringList files = QStringList();
	if (recursive) {
		QDirIterator it(directory, QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
		while (it.hasNext()) {
			files.append(it.next());
		}
		//for (const auto& entry : std::filesystem::recursive_directory_iterator(directory, std::filesystem::directory_options::skip_permission_denied)) {
		//	files.append(QString::fromStdString(entry.path().string()));
		//}
	}
	else {
		QDirIterator it(directory, QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::NoIteratorFlags);
		while (it.hasNext()) {
			files.append(it.next());
		}
		//for (const auto& entry : std::filesystem::directory_iterator(directory, std::filesystem::directory_options::skip_permission_denied)) {
		//	files.append(QString::fromStdString(entry.path().string()));
		//}
	}
	return files;
}

QStringList utils::getDirNames(QString path) {
	QStringList files = QStringList();
	QFileInfo fileInfo1(path);
	if (fileInfo1.isDir())
		files.append(fileInfo1.baseName());
	while (!fileInfo1.dir().dirName().isEmpty()) {
		files.append(fileInfo1.dir().dirName());
		fileInfo1 = QFileInfo(fileInfo1.dir().absolutePath());
	}
	return files;
}

QString utils::getRootPath(const QString &pathStr) {
	#ifdef Q_OS_WIN
		std::filesystem::path path(pathStr.toStdWString());  // Convert QString to wide string on Windows
	#else
		std::filesystem::path path(pathStr.toStdString());   // Use UTF-8 on Unix-like systems
	#endif
	return QString::fromStdString(path.root_path().string());
}

std::string utils::linux_to_windows_path(std::string& path) {
	std::replace(path.begin(), path.end(), '/', '\\');
	return path;
}

QPixmap utils::openImage(QString path) {
	QPixmap img = QPixmap(path);
	return img;
}

QString utils::getVideoDuration(QString path) {
	QProcess pingProcess;
	pingProcess.setProgram("ffprobe");
	pingProcess.setArguments({ "-v", "quiet", "-select_streams", "v:0", "-show_entries", "format=duration", "-of", "default=noprint_wrappers=1:nokey=1", path});
	pingProcess.start();
	pingProcess.waitForFinished();
	QString output(pingProcess.readAllStandardOutput());
	return output.trimmed();
}

std::string utils::formatSeconds(double total_seconds, bool showHours) {
	int totalSec = static_cast<int>(std::round(total_seconds));
	int minutes = totalSec / 60;
	int seconds = totalSec % 60;
	int hours = minutes / 60;
	minutes = minutes % 60;
	if (showHours || hours > 0) {
		return std::format("{:02d}:{:02d}:{:02d}", hours, minutes, seconds);
	}
	return std::format("{:02d}:{:02d}", minutes + hours * 60, seconds);
}

QString utils::formatSecondsQt(double total_seconds, bool showHours) {
	return QString::fromStdString(formatSeconds(total_seconds, showHours));
}

std::string utils::formatSecondsCompact(double total_seconds)
{
	return formatSeconds(total_seconds, false);
}

QString utils::formatSecondsCompactQt(double total_seconds)
{
	return QString::fromStdString(formatSecondsCompact(total_seconds));
}

QString utils::formatDurationHuman(double total_seconds)
{
	int totalSec = qMax(0, static_cast<int>(std::round(total_seconds)));
	int hrs = totalSec / 3600;
	int mins = (totalSec % 3600) / 60;
	int secs = totalSec % 60;

	if (hrs > 0) {
		if (mins > 0)
			return QStringLiteral("%1h %2m").arg(hrs).arg(mins);
		return QStringLiteral("%1h").arg(hrs);
	}
	if (mins > 0)
		return QStringLiteral("%1 min").arg(mins);
	return QStringLiteral("%1s").arg(secs);
}

QString utils::formatStreakAmount(double amount, const QString& unit, bool shortForm)
{
	if (unit == QStringLiteral("videos")) {
		const int count = std::max(0, static_cast<int>(std::lround(amount)));
		if (shortForm)
			return QString::number(count);
		const QString suffix = (count == 1) ? QString() : QStringLiteral("s");
		return QStringLiteral("%1 completed video%2").arg(count).arg(suffix);
	}
	return formatDurationHuman(amount);
}

QString utils::formatStreakRequirement(double baseAmount, double debtAmount, const QString& unit)
{
	const QString total = formatStreakAmount(baseAmount + debtAmount, unit);
	if (debtAmount <= 0.0)
		return total;
	return QStringLiteral("%1 (base %2 + debt %3)")
		.arg(total)
		.arg(formatStreakAmount(baseAmount, unit, true))
		.arg(formatStreakAmount(debtAmount, unit, true));
}

QString utils::formatStreakProgress(double creditedAmount, double targetAmount, const QString& unit)
{
	if (unit == QStringLiteral("videos")) {
		return QStringLiteral("%1 / %2 videos")
			.arg(std::max(0, static_cast<int>(std::lround(creditedAmount))))
			.arg(std::max(0, static_cast<int>(std::lround(targetAmount))));
	}
	return QStringLiteral("%1 / %2")
		.arg(formatDurationHuman(std::max(0.0, creditedAmount)))
		.arg(formatDurationHuman(std::max(0.0, targetAmount)));
}

bool utils::hiddenCheck(QStringList &settings) {
	return settings.length() > 1;
}

double utils::take_closest(QList<double> const& vec, int value) {
	auto const it = std::lower_bound(vec.begin(), vec.end(), value);
	return std::distance(vec.begin(), it);
}

std::string utils::convert_time_to_text(unsigned long int seconds)
{
	static const std::pair<int, const char*> time_table[] = {
		{31540000, "years"},{2628000, "months"}, {24 * 60 * 60, "days"}, {60 * 60, "hours"}, {60, "minutes"}, {1, "seconds"}
	};
	std::string text_result = "";
	std::vector<std::pair<unsigned long int, std::string>> result;
	for (const auto& e : time_table) {
		unsigned long int time = seconds / e.first;
		if (time != 0) result.emplace_back(time, e.second);
		seconds %= e.first;
	}
	for (auto it = result.begin(); it != result.end(); ++it)
	{
		if (std::next(it) == result.end() && result.size() > 1) // last element
		{
			text_result += " and ";
		}
		else if(it != result.begin()){
			text_result += ", ";
		}
		std::string value = std::to_string((*it).first);
		std::string type_text = (*it).second;
		if (value == "1" && !type_text.empty()) type_text.pop_back();
		text_result += value + " " + type_text;
	}

	return text_result;
}

std::string utils::convert_time_to_text(double seconds) {
	return utils::convert_time_to_text(static_cast<unsigned long int>(seconds));
}

bool utils::IsMyWindowCovered(QWidget* MyWindow)
{
	RECT MyRect = { 0 };
	GetWindowRect((HWND)MyWindow->winId(), &MyRect); // screen coordinates
	HRGN MyRgn = CreateRectRgnIndirect(&MyRect); // MyWindow not overlapped region
	HWND hwnd = GetTopWindow(nullptr); // currently examined topwindow
	int RType = SIMPLEREGION; // MyRgn type

	// From topmost window down to MyWindow, build the not overlapped portion of MyWindow
	while (hwnd != nullptr && hwnd != (HWND)MyWindow->winId() && RType != NULLREGION)
	{
		// nothing to do if hidden window
		if (IsWindowVisible(hwnd))
		{
			RECT TempRect = { 0 };
			GetWindowRect(hwnd, &TempRect);
			HRGN TempRgn = CreateRectRgnIndirect(&TempRect); // currently examined window region
			RType = CombineRgn(MyRgn, MyRgn, TempRgn, RGN_DIFF); // diff intersect
			DeleteObject(TempRgn);
		}
		if (RType != NULLREGION) // there's a remaining portion
			hwnd = GetNextWindow(hwnd, GW_HWNDNEXT);
	}

	DeleteObject(MyRgn);
	return RType == NULLREGION;
}

bool utils::IsMyWindowVisible(QWidget* MyWindow)
{
	return !MyWindow->isMinimized() && MyWindow->isVisible() && IsWindowVisible((HWND)MyWindow->winId()) && !IsMyWindowCovered(MyWindow);
}

QColor utils::blendColors(const QColor& color1, const QColor& color2, double ratio)
{
	int r = color1.red() * (1 - ratio) + color2.red() * ratio;
	int g = color1.green() * (1 - ratio) + color2.green() * ratio;
	int b = color1.blue() * (1 - ratio) + color2.blue() * ratio;

	return QColor(r, g, b, color1.alpha());
}

QSize utils::adjustSizeForAspect(const QSize& baseSize, double contentWidthFraction, int nonContentHeight, std::initializer_list<double> aspectGuesses)
{
	if (baseSize.width() <= 0 || baseSize.height() <= 0)
		return baseSize;

	const double fraction = std::clamp(contentWidthFraction, 0.0, 1.0);
	const int previewWidth = static_cast<int>(std::round(baseSize.width() * (fraction > 0.0 ? fraction : 1.0)));
	const int nonPreviewHeight = std::max(0, nonContentHeight);

	int bestHeight = baseSize.height();
	int smallestDelta = std::numeric_limits<int>::max();
	for (double aspect : aspectGuesses) {
		if (aspect <= 0.0 || previewWidth <= 0)
			continue;
		const int previewHeight = static_cast<int>(std::ceil(previewWidth / aspect));
		const int candidate = nonPreviewHeight + previewHeight;
		const int delta = std::max(0, candidate - baseSize.height());
		if (delta < smallestDelta) {
			smallestDelta = delta;
			bestHeight = std::max(baseSize.height(), candidate);
		}
	}

	return QSize(baseSize.width(), bestHeight);
}

void utils::changeQImageHue(QImage& img, QColor &newcolor,double blend_ratio) {
	//for (int i = 0; i < img.width(); i++)
	//{
	//	for (int j = 0; j < img.height(); j++)
	//	{
	//		QColor color = img.pixelColor(i, j);
	//		if (color.alphaF() > 0) {
	//			QColor color_blend = blendColors(color, newcolor, 0.5);
	//			//color.setHsvF(newcolor.hueF(), color.saturationF(), color.valueF(), color.alphaF());
	//			img.setPixelColor(i, j, color_blend);
	//		}
	//	}
	//}
	for (int i = 0; i < img.height(); i++) {
		QRgb* pixel = reinterpret_cast<QRgb*>(img.scanLine(i));
		QRgb* end = pixel + img.width();
		for (; pixel != end; pixel++) {
			if (qAlpha(*pixel) > 0) {
				int gray = qGray(*pixel);
				QColor old_gray = QColor(gray, gray, gray, qAlpha(*pixel));
				QColor color_blend = blendColors(old_gray, newcolor, blend_ratio);
				*pixel = color_blend.rgba();
			}
		}
	}
}

std::string utils::getAppId(const char* VERSION)
{
	return std::format("mediamanager.qt.{}", VERSION);
}

QString utils::formatTimeAgo(qint64 seconds) {
	if (seconds < 1) {
		return "Just now";
	}
	if (seconds < 60) {
		return QStringLiteral("%1 second%2 ago").arg(seconds).arg(seconds == 1 ? "" : "s");
	}
	else if (seconds < 3600) {
		int minutes = seconds / 60;
		return QStringLiteral("%1 minute%2 ago").arg(minutes).arg(minutes == 1 ? "" : "s");
	}
	else if (seconds < 86400) {
		int hours = seconds / 3600;
		return QStringLiteral("%1 hour%2 ago").arg(hours).arg(hours == 1 ? "" : "s");
	}
	else if (seconds < 604800) {
		int days = seconds / 86400;
		return QStringLiteral("%1 day%2 ago").arg(days).arg(days == 1 ? "" : "s");
	}
	else if (seconds < 2592000) {
		int weeks = seconds / 604800;
		return QStringLiteral("%1 week%2 ago").arg(weeks).arg(weeks == 1 ? "" : "s");
	}
	else if (seconds < 31536000) {
		int months = seconds / 2592000;
		return QStringLiteral("%1 month%2 ago").arg(months).arg(months == 1 ? "" : "s");
	}
	else {
		int years = seconds / 31536000;
		return QStringLiteral("%1 year%2 ago").arg(years).arg(years == 1 ? "" : "s");
	}
}


bool utils::isSingleInstanceRunning(QString appid) {
	QLocalSocket socket;
	socket.connectToServer(appid);
	bool isRunning = socket.waitForConnected(500);
	socket.close();
	return isRunning;
}

void utils::openFileExplorer(QString path) {
	const QFileInfo fileInfo(path);
	if (fileInfo.exists()) {
		QStringList param;
		if (!fileInfo.isDir())
			param += QLatin1String("/select,");
		param += QDir::toNativeSeparators(fileInfo.canonicalFilePath());
		QProcess::startDetached("explorer", param);
	}
}

void utils::numlock_toggle_on() {
	if ((GetKeyState(VK_NUMLOCK) & 0x0001) != 0) {
		INPUT inputs[2] = {};
		ZeroMemory(inputs, sizeof(inputs));

		inputs[0].type = INPUT_KEYBOARD;
		inputs[0].ki.wVk = VK_NUMLOCK;
		inputs[1].ki.dwFlags = KEYEVENTF_EXTENDEDKEY;

		inputs[1].type = INPUT_KEYBOARD;
		inputs[1].ki.wVk = VK_NUMLOCK;
		inputs[1].ki.dwFlags = KEYEVENTF_EXTENDEDKEY | KEYEVENTF_KEYUP;

		UINT uSent = SendInput(ARRAYSIZE(inputs), inputs, sizeof(INPUT));
	}
}

std::chrono::microseconds utils::QueryUnbiasedInterruptTimeChrono()
{
	ULONGLONG interruptTime;
	if (!QueryUnbiasedInterruptTime(&interruptTime)) {
		interruptTime = -1;
	}
	interruptTime = interruptTime / 10;
	return std::chrono::microseconds(interruptTime);
}

double utils::get_luminance(const QColor& color) {
	int R, G, B;
	color.getRgb(&R, &G, &B);
	const double rg = R <= 10 ? R / 3294.0 : std::pow((R / 269.0) + 0.0513, 2.4);
	const double gg = G <= 10 ? G / 3294.0 : std::pow((G / 269.0) + 0.0513, 2.4);
	const double bg = B <= 10 ? B / 3294.0 : std::pow((B / 269.0) + 0.0513, 2.4);
	return (0.2126 * rg) + (0.7152 * gg) + (0.0722 * bg);
}

QColor utils::complementary_color(const QColor& color) {
	double Luminance = get_luminance(color);
	if(Luminance <= 0.35)
		return QColor(Qt::white);
	else
		return QColor(Qt::black);
}
QColor utils::get_vibrant_color(const QColor& color, int satIncrease, int lightAdjust) {
	float h, s, l, a;
	color.getHslF(&h, &s, &l, &a);

	s = qMin(1.0, s + s * (satIncrease / 100.0));
	l = qBound(0.0, l + l * (lightAdjust / 100.0), 1.0);

	return QColor::fromHslF(h, s, l, a);
}

QColor utils::get_vibrant_color_exponential(const QColor& color, float saturation_strength, float lightning_strength) {
	float h, s, l, a;
	color.getHslF(&h, &s, &l, &a);

	s = s + (1.0 - s) * saturation_strength;
	l = l + (1.0 - l) * lightning_strength;

	s = qMin(1.0, s);
	l = qMin(1.0, l);

	return QColor::fromHslF(h, s, l, a);
}

color_area& utils::get_weighted_random_color(QList<color_area>& colors) {
	double sum_of_weight = 0;
	for (auto& c : colors) {
		sum_of_weight += c.area_percent;
	}
	double rnd = randfloat(0, sum_of_weight);
	for (auto& c : colors) {
		if (rnd < c.area_percent)
			return c;
		rnd -= c.area_percent;
	}
	assert(!"should never get here");
	return colors.first();
}

long double utils::normalize(long double x, long double maxVal)
{
	return (maxVal > 0) ? x / maxVal : 0.0;
}

// Staleness score in [0,1]: 1 = oldest in the pool (or no date at all), reduced by a recent
// skip. Watch and skip timestamps are pool-normalised, so equal min/max (single-item or
// all-equal pool) leaves that half at 0 instead of dividing by zero. There is one formula so a
// video's score and an author's mean of video scores mean the same thing.
long double utils::stalenessScore(qint64 lastWatched, qint64 lastSkipped,
                                  qint64 minWatch, qint64 maxWatch,
                                  qint64 minSkip, qint64 maxSkip,
                                  long double skipWeight, long double biasStaleness)
{
	long double watchStaleness = 0.0L;
	if (lastWatched < 0) {
		watchStaleness = 1.0L; // no watch date and no added date at all
	} else if (maxWatch > minWatch) {
		watchStaleness = static_cast<long double>(maxWatch - lastWatched) / static_cast<long double>(maxWatch - minWatch);
	}
	// Clamped so the documented [0,1] contract holds even if a caller passes a range that does
	// not contain the timestamp; an author's mean of these must stay inside [0,1] too.
	watchStaleness = std::clamp(watchStaleness, 0.0L, 1.0L);

	long double skipPenalty = 0.0L;
	if (lastSkipped >= 0 && maxSkip > minSkip) {
		skipPenalty = static_cast<long double>(lastSkipped - minSkip) / static_cast<long double>(maxSkip - minSkip);
	}
	// Skip strength is measured in staleness-bias units: at a bias of 1.0 a full skip cancels
	// the whole bonus, at 0.5 it cancels half. Above 1.0 it stays at the full skip weight, so
	// raising the bias never makes a skip more aggressive than the knob says. The product is
	// clamped so a skip can cancel the bonus at most — never turn the component negative.
	const long double skipStrength = std::clamp(skipPenalty * skipWeight, 0.0L, 1.0L);
	const long double biasScale = std::clamp(biasStaleness, 0.0L, 1.0L);
	return watchStaleness * (1.0L - skipStrength * biasScale);
}

QList<long double> utils::calculateWeights(const QList<VideoWeightedData>& items, double biasViews, double biasRating, double biasTags, double biasBpm, double biasGeneral, double biasStaleness, long double maxViews, long double maxRating, long double maxTagsWeight, long double maxBpm, long double no_views_weight, long double no_rating_weight, long double no_tags_weight, double stalenessSkipWeight)
{
	const int size = items.size();
	QList<long double> weights;
	weights.reserve(size);

	// Pre-calculate scaled bias factors (combines bias with reciprocal)
	const long double scaledBiasViews = (maxViews > 0 && biasViews != 0.0) ? (biasViews / maxViews) : 0.0L;
	const long double scaledBiasRating = (maxRating > 0 && biasRating != 0.0) ? (biasRating / maxRating) : 0.0L;
	const long double scaledBiasTags = (maxTagsWeight > 0 && biasTags != 0.0) ? (biasTags / maxTagsWeight) : 0.0L;
	const long double scaledBiasBpm = (maxBpm > 0 && biasBpm != 0.0) ? (biasBpm / maxBpm) : 0.0L;

	// Pre-calculate fallback values scaled by bias
	const long double viewFallback = biasViews * no_views_weight;
	const long double ratingFallback = biasRating * no_rating_weight;
	const long double tagsFallback = biasTags * no_tags_weight;

	// Staleness contributes exactly 0 to every weight when its bias is 0, so the prepass and
	// the per-item divisions are skipped in the default configuration.
	const bool useStaleness = biasStaleness != 0.0;

	// Pool-relative staleness inputs: min/max of the valid watch/skip timestamps, a
	// pre-pass like the maxViews-style passes above. -1 marks "no date at all". Items that
	// arrive already scored (author pseudo-items) contribute nothing to the range.
	qint64 minWatch = -1, maxWatch = -1, minSkip = -1, maxSkip = -1;
	if (useStaleness) {
		for (const VideoWeightedData& item : items) {
			if (item.stalenessScore >= 0) continue;
			if (item.lastWatched >= 0) {
				if (minWatch < 0 || item.lastWatched < minWatch) minWatch = item.lastWatched;
				if (maxWatch < 0 || item.lastWatched > maxWatch) maxWatch = item.lastWatched;
			}
			if (item.lastSkipped >= 0) {
				if (minSkip < 0 || item.lastSkipped < minSkip) minSkip = item.lastSkipped;
				if (maxSkip < 0 || item.lastSkipped > maxSkip) maxSkip = item.lastSkipped;
			}
		}
	}

	for (const VideoWeightedData& item : items) {
		long double weight = 0.0L;

		// Combine normalization and bias multiplication in single operation
		weight += (item.views == 0) ? viewFallback : (item.views * scaledBiasViews);
		weight += (item.rating == 0) ? ratingFallback : (item.rating * scaledBiasRating);
		weight += (item.tagsWeight == 0) ? tagsFallback : (item.tagsWeight * scaledBiasTags);
		if (item.bpm > 0)
			weight += (item.bpm * scaledBiasBpm);

		if (useStaleness) {
			// Already normalised into [0, 1], so biasStaleness plays the role bias / maxViews
			// plays elsewhere.
			const long double score = item.stalenessScore >= 0
				? static_cast<long double>(item.stalenessScore)
				: utils::stalenessScore(item.lastWatched, item.lastSkipped,
				                        minWatch, maxWatch, minSkip, maxSkip,
				                        stalenessSkipWeight, biasStaleness);
			weight += score * biasStaleness;
		}

		// Apply general bias
		// biasGeneral Value:
		// 1.0   = No change to weight (neutral)
		// > 1.0 = Amplifies differences (larger values grow faster)
		// < 1.0 (but > 0) = Compresses differences (smaller values get closer together)
		// 0.0   = Makes all weights equal to 1.0
		weight = powl(1.0L + weight, biasGeneral);

		weights.append(weight);
	}

	return weights;
}

QString utils::weightedRandomChoice(const QList<VideoWeightedData>& items, QRandomGenerator& generator, double biasViews, double biasRating, double biasTags, double biasBpm, double biasGeneral, double biasStaleness, long double no_views_weight, long double no_rating_weight, long double no_tags_weight, double stalenessSkipWeight) {
	if (items.empty()) return "";

	// Fast path for uniform random (no bias)
	if (biasGeneral == 0 && biasStaleness == 0) {
		return items[generator.bounded(items.size())].path;
	}

	const int size = items.size();

	// Find max values in a single pass
	long double maxViews = 0, maxRating = 0, maxTagWeight = 0, maxBpm = 0;
	for (const VideoWeightedData& item : items) {
		if (item.views > maxViews) maxViews = item.views;
		if (item.rating > maxRating) maxRating = item.rating;
		if (item.tagsWeight > maxTagWeight) maxTagWeight = item.tagsWeight;
		if (item.bpm > maxBpm) maxBpm = item.bpm;
	}

	// Calculate weights
	QList<long double> weights = utils::calculateWeights(items, biasViews, biasRating, biasTags, biasBpm, biasGeneral, biasStaleness,
		maxViews, maxRating, maxTagWeight, maxBpm,
		no_views_weight, no_rating_weight, no_tags_weight, stalenessSkipWeight);

	// Build prefix sum array for binary search
	QList<long double> prefixSum;
	prefixSum.reserve(size);

	long double sum = 0;
	for (int i = 0; i < size; ++i) {
		sum += weights[i];
		prefixSum.append(sum);
	}

	long double totalWeight = sum;

	// Fallback to uniform random if all weights are zero
	if (totalWeight == 0) {
		return items[generator.bounded(size)].path;
	}

	// Generate random number and find index via binary search
	long double r = static_cast<long double>(generator.generateDouble()) * totalWeight;
	auto it = std::lower_bound(prefixSum.constBegin(), prefixSum.constEnd(), r);
	int index = std::distance(prefixSum.constBegin(), it);

	return items[index].path;
}

QMap<int, long double> utils::calculateProbabilities(const QList<VideoWeightedData>& items, double biasViews, double biasRating, double biasTags, double biasBpm, double biasGeneral, double biasStaleness, long double no_views_weight, long double no_rating_weight, long double no_tags_weight, double stalenessSkipWeight) {
	QMap<int, long double> probabilities;
	if (items.empty()) {
		return probabilities;
	}

	long double maxViews = 0, maxRating = 0, maxTagsWeight = 0, maxBpm = 0;
	for (const auto& item : items) {
		maxViews = std::max(maxViews, (long double)item.views);
		maxRating = std::max(maxRating, (long double)item.rating);
		maxTagsWeight = std::max(maxTagsWeight, (long double)item.tagsWeight);
		maxBpm = std::max(maxBpm, (long double)item.bpm);
	}

	QList<long double> weights = utils::calculateWeights(items, biasViews, biasRating, biasTags, biasBpm, biasGeneral, biasStaleness, maxViews, maxRating, maxTagsWeight, maxBpm, no_views_weight, no_rating_weight, no_tags_weight, stalenessSkipWeight);
	long double totalWeight = std::accumulate(weights.begin(), weights.end(), 0.0L);

	if (totalWeight == 0) {
		long double equalProbability = 100.0 / items.size();
		for (const auto& item : items) {
			probabilities.insert(item.id, equalProbability);
			//qDebug() << item.path << ":" << QString::number(equalProbability, 'f', 2) << "%";
		}
		return probabilities;
	}

	for (int i = 0; i < items.size(); ++i) {
		long double probability = (weights[i] / totalWeight) * 100.0;
		probabilities.insert(items[i].id, probability);
		//qDebug() << items[i].path << ":" << QString::number(probability, 'f', 2) << "%";
	}

	return probabilities;
}

void utils::computeRarities(QList<NextVideoChoice>& candidates,
                            const QMap<int, long double>& poolProbabilities,
                            int ssrPct, int srPct, int rPct)
{
	if (candidates.isEmpty() || poolProbabilities.isEmpty()) return;

	// Ensure ascending order: SSR is the most exclusive tier (smallest %).
	if (ssrPct > srPct) std::swap(ssrPct, srPct);
	if (srPct > rPct) std::swap(srPct, rPct);
	if (ssrPct > srPct) std::swap(ssrPct, srPct);

	// Extract all probability values from the full pool and sort descending.
	// This gives us the true percentile distribution, not just the picked subset.
	QVector<long double> allProbs;
	allProbs.reserve(poolProbabilities.size());
	for (auto it = poolProbabilities.constBegin(); it != poolProbabilities.constEnd(); ++it) {
		allProbs.append(it.value());
	}
	std::sort(allProbs.begin(), allProbs.end(), std::greater<long double>());

	const int total = allProbs.size();

	// Find the probability value at the given percentile cutoff.
	// Uses ceil(pct% * total) - 1 so that exactly pct% of the pool is at or above the threshold.
	// E.g. with 100 items and pct=10: index 9, meaning the top 10 items (0-9) qualify.
	auto thresholdAt = [&allProbs, total](int pct) -> long double {
		if (pct <= 0) return allProbs.first() + 1.0L; // nothing reaches this → disabled
		if (pct >= 100) return allProbs.last();         // everything qualifies
		int idx = static_cast<int>(std::ceil(static_cast<double>(pct) / 100.0 * total)) - 1;
		idx = std::clamp(idx, 0, total - 1);
		return allProbs[idx];
	};

	const long double ssrThreshold = thresholdAt(ssrPct);
	const long double srThreshold  = thresholdAt(srPct);
	const long double rThreshold   = thresholdAt(rPct);

	// If every video in the pool has the same probability (genuinely flat
	// distribution, e.g. biasGeneral=0), rarity is meaningless — mark all
	// candidates as N tier.
	const bool isFlat = (allProbs.first() == allProbs.last());

	for (auto& candidate : candidates) {
		// Look up the candidate's probability in the full pool by ID.
		// We use the pool map rather than candidate.probability so that
		// the display probability (from the filtered/weighted pool) and
		// the rarity tier (from the full category) are independent.
		const long double poolProb = poolProbabilities.value(candidate.id, -1.0L);
		if (poolProb < 0.0L) {
			candidate.rarity = -1;
			candidate.rarityScore = 0.0;
			continue;
		}

		candidate.rarityScore = static_cast<double>(poolProb);

		if (isFlat) {
			candidate.rarity = 0; // N
		} else if (poolProb >= ssrThreshold) {
			candidate.rarity = 3; // SSR
		} else if (ssrThreshold > srThreshold && poolProb >= srThreshold) {
			candidate.rarity = 2; // SR
		} else if (srThreshold > rThreshold && poolProb >= rThreshold) {
			candidate.rarity = 1; // R
		} else {
			candidate.rarity = 0; // N
		}
	}
}

quint32 utils::stringToSeed(const QString& textSeed) {
	QByteArray hash = QCryptographicHash::hash(textSeed.toUtf8(), QCryptographicHash::Md5);
	quint32 seed = 0;
	// Convert first 4 bytes of hash into a number
	for (int i = 0; i < 4; i++) {
		seed = (seed << 8) | (static_cast<quint32>(hash[i]) & 0xFF);
	}
	return seed;
}

BOOL utils::CallIsWindowArranged(HWND hwnd)
{
	static PFN_IsWindowArranged pIsWindowArranged = nullptr;
	static bool triedToLoad = false;

	if (!triedToLoad) {
		HMODULE hUser32 = GetModuleHandleW(L"user32.dll"); // Already loaded, no FreeLibrary needed
		if (hUser32) {
			pIsWindowArranged = (PFN_IsWindowArranged)GetProcAddress(hUser32, "IsWindowArranged");
		}
		triedToLoad = true;
	}

	if (pIsWindowArranged) {
		return pIsWindowArranged(hwnd);
	}
	else {
		qDebug() << "IsWindowArranged not available on this system.";
		if (qApp)
			qMainApp->logger->log("isWindowArranged not available on this system.","Warning");
		return FALSE;
	}
}
