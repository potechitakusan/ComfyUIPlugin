/**
 * @file ComfyUIPlugin.cpp
 * @author consomme hollywood
 * @brief クリスタ用の画像生成プラグイン：メインモジュール
 */
#include "pch.h"
#include <filesystem>
#include <iostream>
#include <fstream>
#include <string>
#include <cstdlib> // system関数のために必要
#include <sstream> // ファイル読み込みのために必要
#include <iomanip>
#include <array>
#include <algorithm>
#include <cctype>
#include "MaintenanceSafety.h"
#include <cmath>
#include <locale>
#include <wchar.h> // ワイド文字用（日本語フォルダ用を想定したがなくても良いかも）
#include <chrono>  // sleep_for
#include <thread>  // sleep_for
#include <vector>

#if defined(__APPLE__)
#include <codecvt>
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <locale>
#include <sys/wait.h>
#endif

#include "ComfyUIPlugin.h"
#include "ComvertImage.h"
#include "FilterPlugIn.h"

using namespace ComfyUIPlugin;

#if defined(__APPLE__)
#define COMFYUI_EXPORT extern "C" __attribute__((visibility("default")))
#else
#define COMFYUI_EXPORT extern "C" __declspec(dllexport)
#endif

#ifndef COMFYUI_INCLUDE_DEFAULT_ENTRYPOINT
#define COMFYUI_INCLUDE_DEFAULT_ENTRYPOINT 1
#endif


typedef uint8_t byte_t;
typedef byte_t* pbyte_t;


/// このプラグインのモジュールID（GUID）
/// @note プラグイン毎に違う値にしないと駄目
constexpr auto kModuleIDString = "cebe5795-0c3a-4ea5-81e4-e33c1372cd44";

// ComfyUIのサーバーアドレス（デフォルト）
const std::string SERVER_ADDRESS_DEFAULT = "http://127.0.0.1:8188";

// 置換対象のマーカー 入力画像
const std::string MARKER_INPUT_IMAGE = "temp_img_req_yyyyMMddhhmmss.png"; 

// constexpr size_t kSubImageDropdownCount = 3;
// const std::array<std::string, kSubImageDropdownCount> kSubImageMarkers = {
// 	"temp_subimg_req_yyyyMMddhhmmss.png",
// 	"temp_subimg2_req_yyyyMMddhhmmss.png",
// 	"temp_subimg3_req_yyyyMMddhhmmss.png"
// };
// const std::array<std::string, kSubImageDropdownCount> kSubImageUploadPrefixes = {
// 	"temp_subimg_req_",
// 	"temp_subimg2_req_",
// 	"temp_subimg3_req_"
// };

constexpr size_t kSubImageDropdownCount = 7;
const std::array<std::string, kSubImageDropdownCount> kSubImageMarkers = {
	"temp_subimg_req_yyyyMMddhhmmss.png",
	"temp_subimg2_req_yyyyMMddhhmmss.png",
	"temp_subimg3_req_yyyyMMddhhmmss.png",
	"temp_subimg4_req_yyyyMMddhhmmss.png",
	"temp_subimg5_req_yyyyMMddhhmmss.png",
	"temp_subimg6_req_yyyyMMddhhmmss.png",
	"temp_subimg7_req_yyyyMMddhhmmss.png"
};
const std::array<std::string, kSubImageDropdownCount> kSubImageUploadPrefixes = {
	"temp_subimg_req_",
	"temp_subimg2_req_",
	"temp_subimg3_req_",
	"temp_subimg4_req_",
	"temp_subimg5_req_",
	"temp_subimg6_req_",
	"temp_subimg7_req_"
};

// 置換対象のマーカー プロンプト
const std::string MARKER_PROMPT = "###input1###"; 
const std::string MARKER_NPROMPT = "###input2###"; 
const std::array<std::string, 3> kNumberMarkers = {
	"###num1###",
	"###num2###",
	"###num3###",
};

constexpr size_t kNumberParameterCount = kNumberMarkers.size();
constexpr std::array<double, kNumberParameterCount> kDefaultNumberMinimums = { 0.0, 0.0, 0.0 };
constexpr std::array<double, kNumberParameterCount> kDefaultNumberMaximums = { 10.0, 1.0, 1.0 };
constexpr std::array<double, kNumberParameterCount> kDefaultNumberValues = { 1.0, 0.75, 0.0 };

const std::string kNoImageDisplayName = "(no image)";

/// このDLLのベースパス
std::string g_BasePath;

/// デバッグログの書き出し先
std::string g_DebugPath;

/// server
std::string g_ServerAddress;

/// API Key
std::string g_APIKey;

/// Retry
int g_RetryMaxCount;
int g_RetryWaitSeconds;

/// trueの場合は従来のbat/Pythonによる画像変換を使用する。
bool g_UsePythonImageConversion = false;

/// temp_post.jsonの書き出し先
std::string g_TempPostJsonPath;

/// temp_xxx_res.jsonの書き出し先
std::string g_TempPromptResultJsonPath;
std::string g_TempHistoryResultJsonPath;

// パラメーター構造体
struct Params {
     std::string template_workflow_filename;
     std::array<std::string, kSubImageDropdownCount> input_subimage_filenames;
     std::string prompt;
     std::string negative_prompt;
	 std::array<double, kNumberParameterCount> numbers = kDefaultNumberValues;
	 std::array<double, kNumberParameterCount> number_minimums = kDefaultNumberMinimums;
	 std::array<double, kNumberParameterCount> number_maximums = kDefaultNumberMaximums;
	 std::array<double, kNumberParameterCount> number_defaults = kDefaultNumberValues;
     int sample_steps;
};

/// フィルター情報
struct FilterInfo {
	FilterPlugIn::Server const* server = nullptr;
	Params params;
	int setting = -1;
	std::array<int, kSubImageDropdownCount> subimage_indices{};
	bool use_selection_as_mask = false;
	bool load_preset_prompt = false;
	bool trim_to_multiple = false;
	bool use_32px = false;
	// bool outpaint_transparent_area = false; // Temporarily disabled.
};


class ImageBuffer {
private:
	int width_ = 0;
	int height_ = 0;
	
	// R, G, B の順で全てのピクセルデータを連続して保持
	std::unique_ptr<unsigned char[]> data_buffer_;
	const int CHANNELS = 3; // R, G, B

public:
	ImageBuffer() = default;

	FilterPlugIn::Rect rect;

	void allocate(int w, int h) {
		width_ = w;
		height_ = h;
		size_t total_bytes = static_cast<size_t>(width_) * height_ * CHANNELS;

		// 全ピクセル分のバイトを一度に割り当て
		data_buffer_ = std::make_unique<unsigned char[]>(total_bytes);
		std::fill_n(data_buffer_.get(), total_bytes, static_cast<unsigned char>(0));
	}

	int get_width()  const { return width_; }
	int get_height() const { return height_; }
	
	/**
	 * @brief 指定された座標 (x, y) のピクセル値を取得します。
	 * @param x 列インデックス (0 から width-1)
	 * @param y 行インデックス (0 から height-1)
	 * @param channel_offset 取得したいチャネル (R=0, G=1, B=2)
	 * @return unsigned char ピクセル値
	 */
	unsigned char get_pixel_value(int x, int y, int channel_offset) const {
		if (x < 0 || x >= width_ || y < 0 || y >= height_ || channel_offset < 0 || channel_offset >= CHANNELS) {
			// 範囲外のアクセスはエラーまたは0を返す
			return 0; 
		}

		// 1次元配列内のインデックスを計算
		// (y * 幅 + x) * チャンネル数 + チャンネルオフセット
		size_t index = (static_cast<size_t>(y) * width_ + x) * CHANNELS + channel_offset;
		
		return data_buffer_[index];
	}
	
	void set_pixel_value(int x, int y, int channel_offset, unsigned char value) const {
		if (x < 0 || x >= width_ || y < 0 || y >= height_ || channel_offset < 0 || channel_offset >= CHANNELS) {
			// 範囲外のアクセスはエラーまたは0を返す
			return; 
		}

		// 1次元配列内のインデックスを計算
		// (y * 幅 + x) * チャンネル数 + チャンネルオフセット
		size_t index = (static_cast<size_t>(y) * width_ + x) * CHANNELS + channel_offset;
		
		data_buffer_[index] = value;
	}
	
	// データポインタを取得する（データ格納関数内で使用）
	unsigned char* get_data_pointer() {
		return data_buffer_.get();
	}
};


void Transfer(const FilterPlugIn::Block& dst, const class ImageBuffer& src, const FilterPlugIn::Block& alpha);
// void TransferForOutpaint(const FilterPlugIn::Block& dst, const class ImageBuffer& src, const FilterPlugIn::Block& alpha); // Temporarily disabled.
void Transfer(const ImageBuffer& dst, const FilterPlugIn::Block& src, int offsetY, int offsetX);
void Transfer(const FilterPlugIn::Block& dst, const class ImageBuffer& src, const FilterPlugIn::Block& alpha, const FilterPlugIn::Block& select);
static bool GetFullLayerRect(FilterPlugIn::Offscreen& offscreen, FilterPlugIn::Rect& layerRect) {
	// Depending on the host context, one of these rectangles can be clipped to
	// the selection.  Use their union so that a canvas-sized rectangle returned
	// by either API is preserved for selection-mask uploads.
	const FilterPlugIn::Rect rect = offscreen.GetRect();
	const FilterPlugIn::Rect extentRect = offscreen.GetExtentRect();
	const bool hasRect = !FilterPlugIn::isRectEmpty(rect);
	const bool hasExtentRect = !FilterPlugIn::isRectEmpty(extentRect);
	if (hasRect && hasExtentRect) {
		layerRect = {
			std::min(rect.left, extentRect.left), std::min(rect.top, extentRect.top),
			std::max(rect.right, extentRect.right), std::max(rect.bottom, extentRect.bottom)
		};
		return true;
	}
	if (hasRect) { layerRect = rect; return true; }
	if (hasExtentRect) { layerRect = extentRect; return true; }

	// Keep the previous block-based path only as a compatibility fallback.
	constexpr int kCanvasQueryLimit = 1000000;
	const FilterPlugIn::Rect queryRect = { 0, 0, kCanvasQueryLimit, kCanvasQueryLimit };
	const auto blocks = offscreen.GetBlockRects(queryRect); if (blocks.empty()) return false;
	layerRect = blocks.front(); for (const auto& block : blocks) { layerRect.left = std::min(layerRect.left, block.left); layerRect.top = std::min(layerRect.top, block.top); layerRect.right = std::max(layerRect.right, block.right); layerRect.bottom = std::max(layerRect.bottom, block.bottom); }
	return !FilterPlugIn::isRectEmpty(layerRect);
}
static void CopyImageToRgba(const ImageBuffer& image, std::vector<unsigned char>& rgba, unsigned char initialAlpha = 255) {
	const auto width = image.get_width(); const auto height = image.get_height(); rgba.resize(static_cast<size_t>(width) * static_cast<size_t>(height) * 4);
	for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) { const auto offset = (static_cast<size_t>(y) * width + x) * 4; rgba[offset] = image.get_pixel_value(x, y, 2); rgba[offset + 1] = image.get_pixel_value(x, y, 1); rgba[offset + 2] = image.get_pixel_value(x, y, 0); rgba[offset + 3] = initialAlpha; }
}

// 非矩形の選択範囲では選択範囲オフスクリーン API を使わず、外接矩形をマスクとして扱う。
static void ApplyRectangleSelectionMask(const FilterPlugIn::Rect& selectionRect, const FilterPlugIn::Rect& imageRect, std::vector<unsigned char>& rgba) {
	const auto maskRect = FilterPlugIn::intersectRects(selectionRect, imageRect); if (FilterPlugIn::isRectEmpty(maskRect)) return;
	const int imageWidth = imageRect.right - imageRect.left;
	for (int y = maskRect.top; y < maskRect.bottom; ++y) for (int x = maskRect.left; x < maskRect.right; ++x) rgba[(static_cast<size_t>(y - imageRect.top) * imageWidth + (x - imageRect.left)) * 4 + 3] = 0;
}

// レイヤーのアルファを PNG にコピーする。ComfyUI の Load Image は透明部分をマスクとして扱う。
#if 0 // Temporarily disabled outpaint alpha-mask implementation.
static bool CopyLayerAlphaToRgba(FilterPlugIn::Offscreen& source, const FilterPlugIn::Rect& imageRect, std::vector<unsigned char>& rgba) {
	// ソースブロック外は透明（ComfyUI のマスク対象）として開始する。
	for (size_t offset = 3; offset < rgba.size(); offset += 4) rgba[offset] = 0;
	const int imageWidth = imageRect.right - imageRect.left;
	for (const auto& rect : source.GetBlockRects(imageRect)) {
		const auto block = source.GetBlockAlpha(rect); const auto copyRect = FilterPlugIn::intersectRects(imageRect, block.rect);
		if (FilterPlugIn::isRectEmpty(copyRect)) continue;
		if (!block.address || block.pixelBytes <= 0 || block.rowBytes <= 0) return false;
		pbyte_t row = static_cast<pbyte_t>(block.address) + FilterPlugIn::addressOffset(block, copyRect);
		for (int y = copyRect.top; y < copyRect.bottom; ++y) { pbyte_t pixel = row; for (int x = copyRect.left; x < copyRect.right; ++x) { rgba[(static_cast<size_t>(y - imageRect.top) * imageWidth + (x - imageRect.left)) * 4 + 3] = *pixel; pixel += block.pixelBytes; } row += block.rowBytes; }
	}
	return true;
}


// パラメーター実体
#endif

Params g_params;

/// 設定リスト（サブウィンドウの先頭のドロップダウン）
std::vector<std::string> g_Settings;

/// サブイメージリスト（サブウィンドウの次のドロップダウン）
std::vector<std::string> g_SubImages;

/// ユーザー設定ファイルの有無
bool g_HasUserSettingIni = false;

static FILE* OpenFile(const std::string& path, const char* mode) {
#if defined(_WIN32)
	FILE* file = nullptr; fopen_s(&file, path.c_str(), mode); return file;
#else
	return std::fopen(path.c_str(), mode);
#endif
}

/// デバッグ出力の開始
void InitDebugOutput(const std::string& basePath) {
	g_DebugPath = basePath + "debuglog.txt";
	if (FILE* fp = OpenFile(g_DebugPath, "w")) std::fclose(fp);
	if (FILE* fp = OpenFile(basePath + "debuglog_py.txt", "w")) std::fclose(fp);
}

/// デバッグ出力
/// @note ホストアプリがデバッガを嫌うから原始的なファイル出力で
void print(const char* format, ...) {
	if (g_DebugPath.empty()) return;
	if (FILE* fp = OpenFile(g_DebugPath, "a")) { va_list arg; va_start(arg, format); std::vfprintf(fp, format, arg); va_end(arg); std::fputs("\n", fp); std::fclose(fp); }
}

/// デバッグ出力（wstring用）
void print(const wchar_t* format, ...) {
	if (g_DebugPath.empty()) return;
	if (FILE* fp = OpenFile(g_DebugPath, "a")) { va_list arg; va_start(arg, format); std::vfwprintf(fp, format, arg); va_end(arg); std::fputws(L"\n", fp); std::fclose(fp); }
}

#if defined(__APPLE__)
// クリスタのローカル文字列は Shift_JIS 系で返される。テンプレートは UTF-8
// で配布するため、すでに UTF-8 の入力は維持し、それ以外だけ変換する。
static std::string EnsureUtf8ForMac(const std::string& value) {
	if (value.empty()) return value;
	CFStringRef utf8 = CFStringCreateWithBytes(kCFAllocatorDefault,
		reinterpret_cast<const UInt8*>(value.data()), static_cast<CFIndex>(value.size()),
		kCFStringEncodingUTF8, false);
	if (utf8) {
		CFRelease(utf8);
		return value;
	}
	CFStringRef shiftJis = CFStringCreateWithBytes(kCFAllocatorDefault,
		reinterpret_cast<const UInt8*>(value.data()), static_cast<CFIndex>(value.size()),
		kCFStringEncodingShiftJIS, false);
	if (!shiftJis) return value;
	const CFIndex length = CFStringGetLength(shiftJis);
	const CFIndex capacity = CFStringGetMaximumSizeForEncoding(length, kCFStringEncodingUTF8);
	std::string utf8Value(static_cast<size_t>(capacity), '\0');
	CFIndex usedBytes = 0;
	const Boolean converted = CFStringGetBytes(shiftJis, CFRangeMake(0, length),
		kCFStringEncodingUTF8, 0, false, reinterpret_cast<UInt8*>(utf8Value.data()),
		capacity, &usedBytes);
	CFRelease(shiftJis);
	if (!converted) return value;
	utf8Value.resize(static_cast<size_t>(usedBytes));
	return utf8Value;
}
#endif

// curlでPOSTするためにjsonをファイルに書き出し
void write_json_to_temp(const char* jsonstr, const std::string& tempPostJsonPath) {
	std::remove(tempPostJsonPath.c_str());
	std::string json = jsonstr ? jsonstr : "";
	if (FILE* fp = OpenFile(tempPostJsonPath, "w")) { std::fputs(json.c_str(), fp); std::fputs("\n", fp); std::fclose(fp); }
}
#if defined(_WIN32)
std::wstring ShiftJIS_to_UTF16(const std::string& str) {
	const int len = MultiByteToWideChar(CP_ACP, 0, str.c_str(), -1, nullptr, 0); if (len <= 0) return {};
	std::wstring result(static_cast<size_t>(len - 1), L'\0'); MultiByteToWideChar(CP_ACP, 0, str.c_str(), -1, result.data(), len); return result;
}
#else
std::u16string ShiftJIS_to_UTF16(const std::string& str) {
	try { return std::wstring_convert<std::codecvt_utf8_utf16<char16_t>, char16_t>{}.from_bytes(str); }
	catch (...) { return std::u16string(str.begin(), str.end()); }
}
#endif

static std::string shellQuote(const std::string& value) {
	std::string result = "'"; for (char ch : value) result += ch == '\'' ? "'\\''" : std::string(1, ch); return result + "'";
}

/// @brief コマンドを実行し、終了コードを返す。
int exe_command_silent(const std::string& command) {
#if defined(_WIN32)
	STARTUPINFOW si{}; PROCESS_INFORMATION pi{}; si.cb = sizeof(si); si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
	std::wstring cmdLine = L"cmd.exe /C " + ShiftJIS_to_UTF16(command);
	if (!CreateProcessW(nullptr, cmdLine.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT, nullptr, ShiftJIS_to_UTF16(g_BasePath).c_str(), &si, &pi)) { print("CreateProcessW failed: %lu", GetLastError()); return 1; }
	WaitForSingleObject(pi.hProcess, INFINITE); DWORD exitCode = 1; GetExitCodeProcess(pi.hProcess, &exitCode); CloseHandle(pi.hProcess); CloseHandle(pi.hThread); return static_cast<int>(exitCode);
#else
	const int status = std::system(("cd " + shellQuote(g_BasePath) + " && " + command).c_str());
	return status == -1 ? 1 : (WIFEXITED(status) ? WEXITSTATUS(status) : 1);
#endif
}
/**
 * @brief HTTP GETリクエストを実行し、レスポンスをファイルに保存
 * @param url リクエストURL
 * @param output_filename レスポンスを書き込むファイル名
 * @return true 成功, false 失敗
 */
bool http_get_to_file(const std::string& url, const std::string& output_filename) {
    std::string command = "curl -sS --fail --connect-timeout 5 --max-time 60 -o \"" + output_filename + "\"" + " \"" + url + "\"";
    print("%s", ("GET Command: " + command).c_str());
    std::remove(output_filename.c_str());
    int result = exe_command_silent(command);
    print("%s", ("curl GET command returns :" + std::to_string(result)).c_str());
    return result == 0;
}


/**
 * @brief HTTP POSTリクエストを実行し、レスポンスをファイルに保存
 * * @param url リクエストURL
 * @param data_filename POSTするデータファイル名
 * @param output_filename レスポンスを書き込むファイル名
 * @return true 成功, false 失敗
 */
bool http_post_file_to_file(const std::string& url, const std::string& data_filename, const std::string& output_filename) {
    // Windowsで実行する前提として、curlを利用し、JSONをPOST
    std::string command = "curl -sS --fail --connect-timeout 5 --max-time 60 -X POST -H \"Content-Type: application/json\" --data-binary @\"" + data_filename + "\" -o \"" + output_filename + "\"" + " \"" + url + "\"";
    print("%s", ("POST Command: " + command).c_str());
	std::remove(output_filename.c_str());
    int result = exe_command_silent(command);
    print("%s", ("curl POST command returns :" + std::to_string(result)).c_str());
    return result == 0;
}

/**
 * @brief HTTP POSTリクエストを実行し、レスポンスをファイルに保存
 * * @param url リクエストURL
 * @param image_filename POSTする画像ファイル名
 * @param output_filename レスポンスを書き込むファイル名
 * @return true 成功, false 失敗
 */
bool http_post_image_to_file(const std::string& url, const std::string& image_filepath, const std::string& image_filename, const std::string& output_filename) {
    // Windowsで実行する前提として、curlを利用し、JSONをPOST
    std::string command = "curl -sS --fail --connect-timeout 5 --max-time 60 -X POST -F \"image=@" + image_filepath + ";filename=" + image_filename + "\" -o \"" + output_filename + "\"" + " \"" + url + "\"";
    print("%s", ("POST Command: " + command).c_str());
	std::remove(output_filename.c_str());
    int result = exe_command_silent(command);
    print("%s", ("curl POST command returns :" + std::to_string(result)).c_str());
    return result == 0;
}

static void LogImageConversionFailure(const char* conversion, const std::string& errorMessage) {
	print("IMAGE_CONVERSION_FAILED: %s (%s)", conversion, errorMessage.c_str());
#if defined(_WIN32)
	print("Windows native image conversion failed. To use the Python conversion, set use_python_image_conversion = \"true\" in UserSetting.ini and configure Python PATH in the .bat files.");
#else
	print("macOS ImageIO/CoreGraphics image conversion failed.");
#endif
}
bool call_png_to_bmp() {
#if defined(_WIN32)
	if (g_UsePythonImageConversion) {
		if (exe_command_silent(g_BasePath + "png_to_bmp.bat") != 0) { print("Error: png_to_bmp command failed."); return false; }
		return true;
	}
#endif
	std::string errorMessage;
	const bool converted = ComvertImage::PngToBmp(g_BasePath + "temp_img_res.png", g_BasePath + "temp_img_res.bmp", &errorMessage);
	if (!converted) LogImageConversionFailure("PNG to BMP", errorMessage);
	return converted;
}

bool call_bmp_to_png(const std::string& imagePath) {
#if defined(_WIN32)
	if (g_UsePythonImageConversion) {
		if (exe_command_silent(g_BasePath + "bmp_to_png.bat " + imagePath) != 0) { print("Error: bmp_to_png command failed."); return false; }
		return true;
	}
#endif
	const std::filesystem::path inputPath = std::filesystem::path(g_BasePath) / imagePath;
	auto outputPath = inputPath; outputPath.replace_extension(".png");
	std::string errorMessage;
	const bool converted = ComvertImage::BmpToPng(inputPath.string(), outputPath.string(), &errorMessage);
	if (!converted) LogImageConversionFailure("BMP to PNG", errorMessage);
	return converted;
}
/**
 * @brief ワークフローをComfyUIに投げて実行する関数 (run_workflowの代替)
 * * @param workflow_json_path 変更後のワークフローJSONファイルパス
 * @param client_id クライアントID
 * @return std::string prompt_id, 失敗時は空文字列
 */
std::string run_workflow(const std::string& workflow_json_path, const std::string& client_id) {
    std::string temp_res_file = g_TempPromptResultJsonPath;
    std::string url = g_ServerAddress + "/prompt";
    
    // POSTリクエスト実行
    if (!http_post_file_to_file(url, workflow_json_path, temp_res_file)) {
        std::remove(temp_res_file.c_str());
        return "";
    }

    std::ifstream ifs(temp_res_file);
    if (!ifs.is_open()) {
        print("%s", ("Error: Could not open response file: " + temp_res_file).c_str());
        return "";
    }
    
    // JSONレスポンスからprompt_idを抽出 (簡易的な文字列検索)
    // C++標準機能のみの制約により、簡易的な実装になります。
    std::string line;
    std::string prompt_id = "";
    while (std::getline(ifs, line)) {
        size_t pos = line.find("\"prompt_id\"");
        if (pos != std::string::npos) {
            size_t start = line.find(':', pos) + 1;
            size_t end = line.find(',', start);
            if (end == std::string::npos) end = line.find('}', start); // 最後の要素の可能性
            
            if (start != std::string::npos && end != std::string::npos && start < end) {
                // "xxxx" を取り出すために、startとendを調整
                start = line.find('"', start) + 1;
                end = line.find('"', start);

                if (start != std::string::npos && end != std::string::npos && start < end) {
                    prompt_id = line.substr(start, end - start);
                    break;
                }
            }
        }
    }

    ifs.close();
    // std::remove(temp_res_file.c_str()); // 一時ファイルはデバッグ用に残す

    return prompt_id;
}

/**
 * @brief 実行履歴を取得する関数 (get_historyの代替)
 * @param prompt_id 
 * @return std::string history_json_content, 失敗時は空文字列
 */
std::string get_history(const std::string& prompt_id) {
    std::string temp_res_file = g_TempHistoryResultJsonPath;
    std::string url = g_ServerAddress + "/history/" + prompt_id;
    
    if (!http_get_to_file(url, temp_res_file)) {
        std::remove(temp_res_file.c_str());
        return "";
    }

    std::ifstream ifs(temp_res_file);
    std::string content((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    ifs.close();
    // std::remove(temp_res_file.c_str());

	print("content");
	print("%s", content.c_str());

    return content; // JSON全体を文字列として返す
}

/**
 * @brief 画像データを取得する関数 (get_imageの代替)
 * * @param filename ファイル名
 * @param type タイプ (image, outputなど)
 * @param subfolder サブフォルダ
 * @return std::string 一時ファイル名, 失敗時は空文字列
 */
std::string get_image(const std::string& filename, const std::string& type, const std::string& subfolder) {
    std::string temp_img_file = g_BasePath + "temp_img_res.png";
    
    std::string url = g_ServerAddress + "/view?filename=" + filename + "&type=" + type + "&subfolder=" + subfolder;
    
    if (!http_get_to_file(url, temp_img_file)) {
        std::remove(temp_img_file.c_str());
        return "";
    }

    // 画像データは一時ファイルに直接保存される
    return temp_img_file;
}

/**
 * ファイル全体を文字列として読み込む
 * @param path 読み込むファイルのパス
 * @return ファイルの内容を示す文字列
 */
std::string read_file_to_string(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        print("%s", ("Error: Could not open file: " + path).c_str());
        return "";
    }
    std::stringstream buffer;
    buffer << file.rdbuf();
	file.close();
	const auto contents = buffer.str();
#if defined(__APPLE__)
	return EnsureUtf8ForMac(contents);
#else
    return contents;
#endif
}
std::wstring read_file_to_wstring(const std::string& path) {
    std::wfstream file(path);
    if (!file.is_open()) {
        return L"";
    }
    std::wstringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

std::string ansi_to_utf8(const std::string& value) {
#if defined(_WIN32)
	const int wideLength = MultiByteToWideChar(CP_ACP, 0, value.c_str(), -1, nullptr, 0); if (wideLength <= 0) return value;
	std::vector<wchar_t> wide(static_cast<size_t>(wideLength)); MultiByteToWideChar(CP_ACP, 0, value.c_str(), -1, wide.data(), wideLength);
	const int utf8Length = WideCharToMultiByte(CP_UTF8, 0, wide.data(), -1, nullptr, 0, nullptr, nullptr); if (utf8Length <= 0) return value;
	std::string utf8(static_cast<size_t>(utf8Length), '\0'); WideCharToMultiByte(CP_UTF8, 0, wide.data(), -1, utf8.data(), utf8Length, nullptr, nullptr); utf8.resize(static_cast<size_t>(utf8Length - 1)); return utf8;
#else
	return EnsureUtf8ForMac(value);
#endif
}
/**
 * 文字列内の特定のマーカーを置換する
 * @param str 元の文字列
 * @param from 置換前のマーカー
 * @param to 置換後のテキスト
 * @return 置換後の文字列
 */
std::string replace_all(std::string str, const std::string& from, const std::string& to) {
	if (from.empty()) {
		return str;
	}
	const std::string utf8_string = ansi_to_utf8(to);
	const size_t replacementLength = utf8_string.length();
    size_t start_pos = 0;
    while((start_pos = str.find(from, start_pos)) != std::string::npos) {
        str.replace(start_pos, from.length(), utf8_string);
		if (replacementLength > 0) {
			start_pos += replacementLength;
		} else {
			start_pos += from.length();
		}
    }
    return str;
}

std::wstring replace_all(std::wstring str, const std::wstring& from, const std::wstring& to) {
	if (from.empty()) {
		return str;
	}
	const size_t replacementLength = to.length();
    size_t start_pos = 0;
    while((start_pos = str.find(from, start_pos)) != std::wstring::npos) {
        str.replace(start_pos, from.length(), to);
		if (replacementLength > 0) {
			start_pos += replacementLength;
		} else {
			start_pos += from.length();
		}
    }
    return str;
}

#if defined(__APPLE__)
// Windows 版で出力したテンプレートは filename_prefix 内の区切り文字を
// JSON エスケープした "\\\\" として保存している場合がある。ComfyUI を
// macOS で実行するときだけ、その値を POSIX 形式へ正規化する。
static std::string NormalizeFilenamePrefixSeparatorsForMac(std::string json) {
	const std::string filenamePrefix = "\"filename_prefix\"";
	size_t fieldPosition = 0;
	while ((fieldPosition = json.find(filenamePrefix, fieldPosition)) != std::string::npos) {
		auto valuePosition = json.find(':', fieldPosition + filenamePrefix.length());
		if (valuePosition == std::string::npos) break;
		valuePosition = json.find_first_not_of(" \t\r\n", valuePosition + 1);
		if (valuePosition == std::string::npos || json[valuePosition] != '"') {
			fieldPosition += filenamePrefix.length();
			continue;
		}

		++valuePosition;
		while (valuePosition < json.size() && json[valuePosition] != '"') {
			if (json[valuePosition] != '\\') {
				++valuePosition;
				continue;
			}
			if (valuePosition + 1 < json.size() && json[valuePosition + 1] == '\\') {
				json.replace(valuePosition, 2, "/");
				++valuePosition;
			} else {
				valuePosition += 2;
			}
		}
		fieldPosition = valuePosition;
	}
	return json;
}
#endif

/**
 * ワークフローをComfyUIサーバーのキューに送信する
 * @param prompt_json ワークフローのJSON文字列
 */
// Reason codes are safe to log; server responses and API keys are not shown in dialogs.
static std::string g_LastFailureCode;
static std::wstring g_LastFailureMessage;
static void SetFailure(const char* code, const wchar_t* message) {
    g_LastFailureCode = code;
    g_LastFailureMessage = message;
    print("ComfyUIPlugin error: %s", code);
}
static bool AbortFilter(const char* code = nullptr, const wchar_t* message = nullptr) {
    if (code) SetFailure(code, message);
    if (g_LastFailureMessage.empty()) SetFailure("GENERATION_FAILED", L"画像処理に失敗しました。ComfyUIの状態とワークフローを確認してください。");
#if !defined(COMFYUI_TEST_NO_DIALOG)
    const std::wstring detail = g_LastFailureMessage + L"\n\n詳細はプラグイン配置先の debuglog.txt を確認してください。";
#if defined(_WIN32)
    MessageBoxW(GetActiveWindow(), detail.c_str(), L"ComfyUIPlugin v0.6.0", MB_OK | MB_ICONERROR);
#elif defined(__APPLE__)
    CFStringRef body = CFStringCreateWithBytes(kCFAllocatorDefault,
        reinterpret_cast<const UInt8*>(detail.data()), detail.size() * sizeof(wchar_t), kCFStringEncodingUTF32LE, false);
    if (body) {
        CFOptionFlags response = 0;
        CFUserNotificationDisplayAlert(0, kCFUserNotificationStopAlertLevel, nullptr, nullptr, nullptr,
            CFSTR("ComfyUIPlugin v0.6.0"), body, CFSTR("OK"), nullptr, nullptr, &response);
        CFRelease(body);
    }
#endif
#endif
    return false;
}

std::string queue_prompt(const std::string prompt_json) {
	g_LastFailureCode.clear();
	g_LastFailureMessage.clear();

	std::string prompt_json_to = prompt_json;

	// print(prompt_json_to.c_str());
    std::string payload_data = "";
	payload_data += "{ \"prompt\": ";
	payload_data += prompt_json_to;
	if (!g_APIKey.empty()) {
		payload_data += " , \"extra_data\": { ";
		payload_data += " \"api_key_comfy_org\": ";
		payload_data += " \"" + MaintenanceSafety::EscapeJson(ansi_to_utf8(g_APIKey)) + "\" ";
		payload_data += " } ";
	}
	payload_data += " } ";

	// print(payload_data.c_str());

    print("%s", ("Write to json:" + g_TempPostJsonPath).c_str());
	// ペイロードをファイル出力し、-dオプションで渡す
	write_json_to_temp(payload_data.c_str(), g_TempPostJsonPath);
    print("Write Finished");

    print("Sending prompt to ComfyUI...");
	std::string client_id = "";

	std::string prompt_id = run_workflow(g_TempPostJsonPath, client_id);
	if (prompt_id.empty()) { SetFailure("SUBMIT_FAILED", L"ワークフローを送信できませんでした。ComfyUIの起動、接続先、API形式のJSON、必要なノードを確認してください。"); return ""; }

    std::string history_content;
	for (int i = 0; i < g_RetryMaxCount; i++) {
		history_content = get_history(prompt_id);
		if (history_content.empty()) { SetFailure("HISTORY_FAILED", L"ComfyUIの実行状況を取得できませんでした。接続先とComfyUIの状態を確認してください。"); return ""; }
        size_t error_pos = history_content.find("execution_error");
		if (error_pos != std::string::npos) {
			print("");
			SetFailure("EXECUTION_FAILED", L"ComfyUIでワークフローの実行に失敗しました。必要なノード・モデル・入力を確認し、ComfyUI側のエラーを確認してください。");
			print("");
			size_t message_pos = history_content.find("exception_message");
			if (message_pos != std::string::npos) {
                std::string message = history_content.substr(message_pos);
				message = replace_all(message, "\\\\n", "###back_to_n###");
				message = replace_all(message, "\\n", "\n");
				message = replace_all(message, "###back_to_n###", "\\\\n");
				message = replace_all(message, "\", \"", "");
				
				print("%s", message.c_str());
				print("");

			}			
			return "";
		}
        size_t image_pos = history_content.find("CCPImage_");
		if (image_pos == std::string::npos) {
            std::this_thread::sleep_for(std::chrono::seconds(g_RetryWaitSeconds)); 
			continue;
		}
		break;
	}

	std::string filename;
	std::string type = "output";
	std::string subfolder = "CLIPSTUDIO_ComfyUI_PLUGIN";
    size_t image_pos = history_content.find("CCPImage_");
    if (image_pos != std::string::npos) {
		// "filename" 抽出
		size_t fn_start = image_pos;
		const auto pngEnd = history_content.find(".png", fn_start);
		size_t fn_end = pngEnd == std::string::npos ? fn_start : pngEnd + 4;
		print("%s", std::to_string(fn_start).c_str());
		print("%s", std::to_string(fn_end).c_str());
		if (fn_start < fn_end) filename = history_content.substr(fn_start, fn_end - fn_start);

		// type / subfolder は、このファイル名を含む出力オブジェクト内だけから読む。
		// 空文字("subfolder": "")は出力ルートを表す明示値。フィールド欠落のときだけ既定値を使う。
		const size_t objStart = history_content.rfind('{', image_pos);
		const size_t objEnd = history_content.find('}', image_pos);
		auto readStringField = [&](const char* key, std::string& value) {
			if (objStart == std::string::npos || objEnd == std::string::npos) return;
			const size_t keyPos = history_content.find(std::string("\"") + key + "\"", objStart);
			if (keyPos == std::string::npos || keyPos >= objEnd) return;
			const size_t colon = history_content.find(':', keyPos);
			if (colon == std::string::npos || colon >= objEnd) return;
			const size_t open = history_content.find_first_not_of(" \t\r\n", colon + 1);
			if (open == std::string::npos || open >= objEnd || history_content[open] != '"') return;
			const size_t close = history_content.find('"', open + 1);
			if (close == std::string::npos || close > objEnd) return;
			value = history_content.substr(open + 1, close - open - 1);
		};
		readStringField("type", type);
		readStringField("subfolder", subfolder);
	}

	print("%s", filename.c_str());

    if (filename.empty()) { SetFailure("OUTPUT_NOT_FOUND", L"待機時間内に出力PNGを取得できませんでした。処理時間とリトライ設定、SaveImageのprefix（CCPImage_）を確認してください。"); return ""; }
	std::string temp_image_path = get_image(filename, type, subfolder);
    if (temp_image_path.empty()) {
        SetFailure("DOWNLOAD_FAILED", L"ComfyUIの出力画像を取得できませんでした。接続先と保存された画像を確認してください。");
    }

	print("%s", temp_image_path.c_str());

	return temp_image_path;

}

/// @brief 実行中プラグインの配置フォルダーを返す。
#if defined(_WIN32)
static std::string GetBasePath(HMODULE module) {
	std::vector<char> buffer(MAX_PATH); GetModuleFileNameA(module, buffer.data(), static_cast<DWORD>(buffer.size()));
	return std::filesystem::path(buffer.data()).parent_path().string() + "\\";
}
#else
static std::string GetBasePath() {
	Dl_info info{}; if (dladdr(reinterpret_cast<const void*>(&GetBasePath), &info) == 0 || !info.dli_fname) return "./";
	const auto path = std::filesystem::weakly_canonical(info.dli_fname);
	return path.parent_path().parent_path().parent_path().parent_path().string() + "/";
}
#endif

static void InitializeRuntimePaths() {
	if (!g_BasePath.empty()) return;
#if defined(__APPLE__)
	g_BasePath = GetBasePath();
#else
	return;
#endif
	InitDebugOutput(g_BasePath);
	g_TempPostJsonPath = g_BasePath + "temp_post.json";
	g_TempPromptResultJsonPath = g_BasePath + "temp_prompt_res.json";
	g_TempHistoryResultJsonPath = g_BasePath + "temp_history_res.json";
}

#if defined(_WIN32)
BOOL APIENTRY DllMain(HMODULE hModule, DWORD fdwReason, LPVOID) {
	if (fdwReason == DLL_PROCESS_ATTACH) {
		g_BasePath = GetBasePath(hModule);
		InitDebugOutput(g_BasePath);
		g_TempPostJsonPath = g_BasePath + "temp_post.json";
		g_TempPromptResultJsonPath = g_BasePath + "temp_prompt_res.json";
		g_TempHistoryResultJsonPath = g_BasePath + "temp_history_res.json";
	}
	return TRUE;
}
#endif
/// プロパティキー
enum PropertyKey {
	ITEM_SETTING = 1,
	ITEM_SUBIMAGE,
	ITEM_SUBIMAGE_PICTURE3,
	ITEM_SUBIMAGE_PICTURE4,
	ITEM_SUBIMAGE_PICTURE5,
	ITEM_SUBIMAGE_PICTURE6,
	ITEM_SUBIMAGE_PICTURE7,
	ITEM_SUBIMAGE_PICTURE8,
	ITEM_PROMPT,
	ITEM_NPROMPT,
	ITEM_NUM1,
	ITEM_NUM2,
	ITEM_NUM3,
	ITEM_USE_SELECTION_AS_MASK,
	ITEM_OUTPAINT_TRANSPARENT_AREA,
	ITEM_LOAD_PRESET_PROMPT,
	ITEM_TRIM_TO_32PX,
	ITEM_TRIM_TO_MULTIPLE,
};
constexpr std::array<PropertyKey, kNumberParameterCount> kNumberPropertyKeys = {
	ITEM_NUM1,
	ITEM_NUM2,
	ITEM_NUM3,
};
const std::array<std::string, kNumberParameterCount> kNumberPropertyNames = {
	"num1 (CFG)",
	"num2 (Denoise)",
	"num3 (General)",
};

/// プラグイン初期化
/// @return 正常終了ならtrue
/// @note ここでfalse返すとクリスタのバージョン上げろって言われる
bool InitializeModule(FilterPlugIn::Server* server, FilterPlugIn::Ptr* data, std::string id) {
	InitializeRuntimePaths();
	// 初期化
	FilterPlugIn::ModuleInitialize initialize(server);
    if (!initialize.Initialize(id)) return false;

	// 情報インスタンス
	auto info = new FilterInfo;
	info->server = server;
	info->subimage_indices.fill(0);
	*data = info;

	return true;
}

/// プラグイン終了
/// @return 正常終了ならtrue
bool TerminateModule(FilterPlugIn::Server* server, FilterPlugIn::Ptr* data) {
	// 情報インスタンス解放
	if (*data) {
		delete static_cast<FilterInfo*>(*data);
		*data = nullptr;
	}
	// StableDiffusionのDLL解放
	// StableDiffusion::Terminate();
	return true;
}


/// @brief 設定ファイルのパス
/// @return iniファイルのフルパスを返す
static std::string GetIniPath()
{
	return g_BasePath + "ComfyUIPlugin.ini";
}

/// @brief ユーザー設定ファイルのパス
/// @return ユーザーiniファイルのフルパスを返す（存在しない場合もそのまま）
static std::string GetUserIniPath()
{
	return g_BasePath + "UserSetting.ini";
}

/// @brief 設定ファイルのセクション
/// @return COMMON以外のセクションを返す
static std::vector<std::string> GetIniSectionsFromFile(const std::string& iniPath, std::string mode)
{
	if (iniPath.empty()) {
		return {};
	}
	std::vector<std::string> sectionNames;
#if defined(_WIN32)
		char sections[4096];
		GetPrivateProfileSectionNamesA(sections, sizeof(sections), iniPath.c_str());
		char *section = sections;
		while (*section != NULL)
		{
			sectionNames.emplace_back(section);
			section += strlen(section) + 1;
		}
#else
	std::ifstream file(iniPath);
	std::string line;
	while (std::getline(file, line)) {
		const auto first = line.find_first_not_of(" \t\r");
		if (first == std::string::npos || line[first] == ';' || line[first] == '#') continue;
		if (line[first] != '[') continue;
		const auto end = line.find(']', first + 1);
		if (end == std::string::npos) continue;
		const auto nameEnd = line.find_last_not_of(" \t\r", end - 1);
		if (nameEnd != std::string::npos && nameEnd >= first + 1) {
			sectionNames.push_back(line.substr(first + 1, nameEnd - first));
		}
	}
#endif
	std::vector<std::string> result;
	for (const auto& name : sectionNames) {
		if (name == "COMMON") continue;
		if (!mode.empty()) {
			print("%s", ("mode :" + mode + ", " + name).c_str());
			if (name.find(mode) != std::string::npos) result.push_back(name);
		} else {
			result.push_back(name);
		}
	}
	return result;
}

/// @brief 複数iniファイルのセクションを結合（ユーザー設定を優先）
/// @return COMMON以外のセクションを、ユーザー設定→デフォルトの順に返す
static std::vector<std::string> GetCombinedIniSections(const std::string& defaultIniPath, const std::string& userIniPath, std::string mode)
{
	std::vector<std::string> result;
	auto appendUnique = [&](const std::vector<std::string>& sections) {
		for (const auto& section : sections) {
			if (std::find(result.begin(), result.end(), section) == result.end()) {
				result.push_back(section);
			}
		}
	};
	if (!userIniPath.empty() && std::filesystem::exists(userIniPath)) {
		appendUnique(GetIniSectionsFromFile(userIniPath, mode));
	}
	appendUnique(GetIniSectionsFromFile(defaultIniPath, mode));
	return result;
}

// SubImageフォルダ内の.pngファイルのリストを返却する。
static std::vector<std::string> GetSubImages()
{
    std::vector<std::string> imageFiles;

    try {
		std::string folderPath = g_BasePath + "SubImage";
        if (!std::filesystem::exists(folderPath)) {
            print("%s", ("フォルダが存在しません: SubImage at " + g_BasePath).c_str());
            return imageFiles;
        }

        for (const auto& entry : std::filesystem::directory_iterator(folderPath)) {
            if (!entry.is_regular_file()) continue; // ファイルでないものはスキップ

            auto ext = entry.path().extension().string();
            // 小文字に変換して比較
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);

            if (ext == ".png") {
                imageFiles.push_back(entry.path().filename().string());
            }
        }
    } catch (const std::filesystem::filesystem_error& e) {
        print("ファイルシステムエラー ");
    }

    return imageFiles;
}

static int GetNoImageSelectionIndex() {
	return static_cast<int>(g_SubImages.size());
}

static bool IsNoImageSelection(int selection) {
	return selection < 0 || selection >= static_cast<int>(g_SubImages.size());
}

static std::string ResolveSubImageFilename(int selection) {
	if (selection >= 0 && selection < static_cast<int>(g_SubImages.size())) {
		return g_SubImages[selection];
	}
	return "";
}


/// プロパティの初期化
static void InitProperty(FilterPlugIn::Property& p, std::string mode) {
	auto setting = p.addEnumerationItem(ITEM_SETTING, L"Setting");
	for(int i = 0; i < g_Settings.size(); ++i) {
		setting.addValue(i, ShiftJIS_to_UTF16(g_Settings[i])); // UI側はUNICODEが良い
	}

	p.addBooleanItem(ITEM_LOAD_PRESET_PROMPT, L"Setting変更時に既定Promptを読み込む", false);
	p.setItemStoreValue(ITEM_LOAD_PRESET_PROMPT);
	p.addStringItem(ITEM_PROMPT, "Prompt", 800);
	p.setItemStoreValue(ITEM_PROMPT);
	if (mode != "Banana") {
		p.addStringItem(ITEM_NPROMPT, "Negative Prompt", 800);
		p.setItemStoreValue(ITEM_NPROMPT);
}
	for (size_t i = 0; i < kNumberParameterCount; ++i) {
		p.addDecimalItem(kNumberPropertyKeys[i], kNumberPropertyNames[i],
			kDefaultNumberValues[i], kDefaultNumberMinimums[i], kDefaultNumberMaximums[i]);
	}
	p.addBooleanItem(ITEM_USE_SELECTION_AS_MASK, L"選択範囲の外接矩形をマスクにしてレイヤー全体を送信", false);
	p.addBooleanItem(ITEM_TRIM_TO_MULTIPLE, L"16pxの倍数に合うように領域を減らす（右端・下端）", false);
	p.addBooleanItem(ITEM_TRIM_TO_32PX, L"上記の調整を32px単位にする", false);
	p.setItemStoreValue(ITEM_USE_SELECTION_AS_MASK);
	// p.addBooleanItem(ITEM_OUTPAINT_TRANSPARENT_AREA, L"外側の透明部分をアウトペイントする", false); // Temporarily disabled.
// p.setItemStoreValue(ITEM_OUTPAINT_TRANSPARENT_AREA); // Temporarily disabled.
	const int noImageIndex = static_cast<int>(g_SubImages.size());
	auto addSubImageValues = [&](const FilterPlugIn::Property::EnumerationItem& enumeration) {
		for(int i = 0; i < g_SubImages.size(); ++i) {
			enumeration.addValue(i, ShiftJIS_to_UTF16(g_SubImages[i])); // UI側はUNICODEが良い
		}
		enumeration.addValue(noImageIndex, ShiftJIS_to_UTF16(kNoImageDisplayName));
	};

	auto subimage = p.addEnumerationItem(ITEM_SUBIMAGE, "SubImage(Picture 2)");
	addSubImageValues(subimage);

	auto subimage3 = p.addEnumerationItem(ITEM_SUBIMAGE_PICTURE3, "SubImage(Picture 3)");
	addSubImageValues(subimage3);

	auto subimage4 = p.addEnumerationItem(ITEM_SUBIMAGE_PICTURE4, "SubImage(Picture 4)");
	addSubImageValues(subimage4);
	
	if (mode == "Banana") {
		auto subimage5 = p.addEnumerationItem(ITEM_SUBIMAGE_PICTURE5, "SubImage(Picture 5)");
		addSubImageValues(subimage5);
		auto subimage6 = p.addEnumerationItem(ITEM_SUBIMAGE_PICTURE6, "SubImage(Picture 6)");
		addSubImageValues(subimage6);
		auto subimage7 = p.addEnumerationItem(ITEM_SUBIMAGE_PICTURE7, "SubImage(Picture 7)");
		addSubImageValues(subimage7);
		auto subimage8 = p.addEnumerationItem(ITEM_SUBIMAGE_PICTURE8, "SubImage(Picture 8)");
		addSubImageValues(subimage8);
	}

	// p.addIntegerItem(ITEM_STEPS, "Steps", 20, 1, 60);
	// p.addDecimalItem(ITEM_STRENGTH, "Strength", 0.5, 0.0, 1.0);
	// p.addDecimalItem(ITEM_CONTROL_STRENGTH, "Control Strength", 8.0, 1.0, 20.0);

}

// iniファイルから文字列読み込み
std::string iniGetString(const std::string& filePath, const std::string& section, const std::string& key){
	if (filePath.empty()) {
		return "";
	}
#if defined(_WIN32)
	char buf[MAX_PATH] = {};
	GetPrivateProfileStringA(section.c_str(), key.c_str(), "", buf, MAX_PATH, filePath.c_str());
	auto text = std::string(buf);
#else
	auto trim = [](const std::string& value) {
		const auto first = value.find_first_not_of(" \t\r");
		if (first == std::string::npos) return std::string{};
		return value.substr(first, value.find_last_not_of(" \t\r") - first + 1);
	};
	auto equalsIgnoreCase = [](const std::string& left, const std::string& right) {
		if (left.size() != right.size()) return false;
		for (size_t i = 0; i < left.size(); ++i) {
			if (std::tolower(static_cast<unsigned char>(left[i])) != std::tolower(static_cast<unsigned char>(right[i]))) return false;
		}
		return true;
	};

	std::ifstream file(filePath);
	std::string text;
	std::string currentSection;
	std::string line;
	while (std::getline(file, line)) {
		const auto content = trim(line);
		if (content.empty() || content[0] == ';' || content[0] == '#') continue;
		if (content[0] == '[') {
			const auto end = content.find(']');
			currentSection = end == std::string::npos ? "" : trim(content.substr(1, end - 1));
			continue;
		}
		if (!equalsIgnoreCase(currentSection, section)) continue;
		const auto separator = content.find('=');
		if (separator == std::string::npos) continue;
		if (equalsIgnoreCase(trim(content.substr(0, separator)), key)) {
			text = trim(content.substr(separator + 1));
			break;
		}
	}
#endif

	// コメント削除
	auto commentPos = text.find_first_of("#;");
	if (commentPos != std::string::npos) {
		text.erase(commentPos);
	}
	while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) text.pop_back();
	if (text.size() >= 2 && text.front() == '"' && text.back() == '"') text = text.substr(1, text.size() - 2);

	return text;
}

// iniファイル読み込み：文字列
void ini(const std::string& filePath, const std::string& section, const std::string& key, std::string& val){
	auto s = iniGetString(filePath, section, key);
	if (!s.empty()) val = s;
}

// iniファイル読み込み：デフォルト→ユーザーの順で上書き
static void iniWithOverride(const std::string& defaultPath, const std::string& userPath, const std::string& section, const std::string& key, std::string& val) {
	auto defaultValue = iniGetString(defaultPath, section, key);
	if (!defaultValue.empty()) {
		val = defaultValue;
	}
	if (!userPath.empty()) {
		auto userValue = iniGetString(userPath, section, key);
		if (!userValue.empty()) {
			val = userValue;
		}
	}
}

static bool iniBoolean(const std::string& value) {
	std::string normalized = value;
	std::transform(normalized.begin(), normalized.end(), normalized.begin(), [](unsigned char c) {
		return static_cast<char>(std::tolower(c));
	});
	normalized.erase(std::remove_if(normalized.begin(), normalized.end(), [](unsigned char c) {
		return std::isspace(c) || c == '"';
	}), normalized.end());
	return normalized == "true" || normalized == "1" || normalized == "yes" || normalized == "on";
}
// iniファイル読み込み：ユーザー→デフォルトの順で取得
static void iniUserPreferred(const std::string& defaultPath, const std::string& userPath, const std::string& section, const std::string& key, std::string& val) {
	if (!userPath.empty()) {
		auto userValue = iniGetString(userPath, section, key);
		if (!userValue.empty()) {
			val = userValue;
			return;
		}
	}
	auto defaultValue = iniGetString(defaultPath, section, key);
	if (!defaultValue.empty()) {
		val = defaultValue;
	}
}

/// @brief 設定の切り替え
/// @param index スイッチ先の設定インデックス
/// @param data フィルター情報
/// @param propertyObject 反映先プロパティ
static std::string NumberToJson(double value) {
	std::ostringstream stream;
	stream.imbue(std::locale::classic());
	stream << std::setprecision(15) << value;
	return stream.str();
}

static void LoadNumberSetting(const std::string& defaultPath, const std::string& userPath,
	const std::string& section, const std::string& key, double& value) {
	std::string text;
	iniUserPreferred(defaultPath, userPath, section, key, text);
	if (text.empty()) return;
	try {
		value = std::stod(text);
	} catch (const std::exception&) {
		print("%s", ("Invalid numeric INI value: [" + section + "] " + key + " = " + text).c_str());
	}
}

// resetNumberValues が false の場合は、前回実行時の数値を UI に戻す。
static void SwitchToSetting(int index, FilterPlugIn::Property& property, bool resetNumberValues, bool resetPromptValues = false) {
	if (index < 0 || g_Settings.size() <= index) return;
	const auto setting = g_Settings[index];

	// コンフィグのロード
	auto iniPath = GetIniPath();
	const auto userIniPath = g_HasUserSettingIni ? GetUserIniPath() : "";

	g_params.template_workflow_filename.clear();
    iniUserPreferred(iniPath, userIniPath, setting, "template_workflow_filename", g_params.template_workflow_filename);
	if (resetPromptValues) {
		g_params.prompt.clear();
		g_params.negative_prompt.clear();
        iniUserPreferred(iniPath, userIniPath, setting, "prompt", g_params.prompt);
        iniUserPreferred(iniPath, userIniPath, setting, "negative_prompt", g_params.negative_prompt);
	}

	for (size_t i = 0; i < kNumberParameterCount; ++i) {
		const std::string numberName = "num" + std::to_string(i + 1);
		g_params.number_minimums[i] = kDefaultNumberMinimums[i];
		g_params.number_maximums[i] = kDefaultNumberMaximums[i];
		g_params.number_defaults[i] = kDefaultNumberValues[i];
		LoadNumberSetting(iniPath, userIniPath, setting, numberName + "_min", g_params.number_minimums[i]);
		LoadNumberSetting(iniPath, userIniPath, setting, numberName + "_max", g_params.number_maximums[i]);
		LoadNumberSetting(iniPath, userIniPath, setting, numberName + "_default", g_params.number_defaults[i]);
		if (g_params.number_minimums[i] > g_params.number_maximums[i]) {
			print("%s", ("Invalid numeric range: [" + setting + "] " + numberName).c_str());
			g_params.number_minimums[i] = kDefaultNumberMinimums[i];
			g_params.number_maximums[i] = kDefaultNumberMaximums[i];
		}
		g_params.number_defaults[i] = std::clamp(g_params.number_defaults[i],
			g_params.number_minimums[i], g_params.number_maximums[i]);
		if (resetNumberValues) g_params.numbers[i] = g_params.number_defaults[i];
		property.setDecimalMin(kNumberPropertyKeys[i], g_params.number_minimums[i]);
		property.setDecimalMax(kNumberPropertyKeys[i], g_params.number_maximums[i]);
		property.setDecimalDefault(kNumberPropertyKeys[i], g_params.number_defaults[i]);
		property.setDecimal(kNumberPropertyKeys[i], g_params.numbers[i]);
	}
	print("SwitchToSetting:");
	print("%s", setting.c_str());
	print("%s", g_params.template_workflow_filename.c_str());
	print("%s", g_params.prompt.c_str());
	print("%s", g_params.negative_prompt.c_str());

	// プロパティへの反映
	property.setEnumeration(ITEM_SETTING, index);
	if (resetPromptValues) {
		property.setStringDefault(ITEM_PROMPT, ShiftJIS_to_UTF16(g_params.prompt));
		property.setStringDefault(ITEM_NPROMPT, ShiftJIS_to_UTF16(g_params.negative_prompt));
        property.setString(ITEM_PROMPT, ShiftJIS_to_UTF16(g_params.prompt));
		property.setString(ITEM_NPROMPT, ShiftJIS_to_UTF16(g_params.negative_prompt));
	}
}

/// プロパティ同期
static bool SyncProperty(FilterPlugIn::Int itemKey, FilterPlugIn::PropertyObject propertyObject, FilterPlugIn::Ptr data) {
	auto& info = *static_cast<FilterInfo*>(data);
	// auto& params = info.params;
	FilterPlugIn::Property property(info.server, propertyObject);

	print("setting itemKey:");
	print("%s", std::to_string(itemKey).c_str());
	
	switch (itemKey) {
	case ITEM_SETTING:
	{
		// 設定変更を検出してコンフィグを切り替える
		auto setting = property.getEnumeration(ITEM_SETTING);
		print("setting:");
		print("%s", std::to_string(setting).c_str());
		if (info.setting != setting) {
			property.sync(ITEM_PROMPT, g_params.prompt);
			property.sync(ITEM_NPROMPT, g_params.negative_prompt);
			SwitchToSetting(setting, property, true, info.load_preset_prompt);
			info.setting = setting;
			return true;
		}
	}
	break;
	case ITEM_SUBIMAGE:
	{
		auto subimage = property.getEnumeration(ITEM_SUBIMAGE);
		if (info.subimage_indices[0] != subimage) {
			info.subimage_indices[0] = subimage;
			return true;
		}
		break;
	}
	case ITEM_SUBIMAGE_PICTURE3:
	{
		auto subimage = property.getEnumeration(ITEM_SUBIMAGE_PICTURE3);
		if (info.subimage_indices[1] != subimage) {
			info.subimage_indices[1] = subimage;
			return true;
		}
		break;
	}
	case ITEM_SUBIMAGE_PICTURE4:
	{
		auto subimage = property.getEnumeration(ITEM_SUBIMAGE_PICTURE4);
		if (info.subimage_indices[2] != subimage) {
			info.subimage_indices[2] = subimage;
			return true;
		}
		break;
	}
	case ITEM_SUBIMAGE_PICTURE5:
	{
		auto subimage = property.getEnumeration(ITEM_SUBIMAGE_PICTURE5);
		if (info.subimage_indices[3] != subimage) {
			info.subimage_indices[3] = subimage;
			return true;
		}
		break;
	}
	case ITEM_SUBIMAGE_PICTURE6:
	{
		auto subimage = property.getEnumeration(ITEM_SUBIMAGE_PICTURE6);
		if (info.subimage_indices[4] != subimage) {
			info.subimage_indices[4] = subimage;
			return true;
		}
		break;
	}
	case ITEM_SUBIMAGE_PICTURE7:
	{
		auto subimage = property.getEnumeration(ITEM_SUBIMAGE_PICTURE7);
		if (info.subimage_indices[5] != subimage) {
			info.subimage_indices[5] = subimage;
			return true;
		}
		break;
	}
	case ITEM_SUBIMAGE_PICTURE8:
	{
		auto subimage = property.getEnumeration(ITEM_SUBIMAGE_PICTURE8);
		if (info.subimage_indices[6] != subimage) {
			info.subimage_indices[6] = subimage;
			return true;
		}
		break;
	}
	case ITEM_LOAD_PRESET_PROMPT:
		if (property.sync(ITEM_LOAD_PRESET_PROMPT, info.load_preset_prompt)) {
			if (info.load_preset_prompt) SwitchToSetting(info.setting, property, false, true);
			return true;
		}
		return false;
	case ITEM_PROMPT:
		return property.sync(ITEM_PROMPT, g_params.prompt);
	case ITEM_NPROMPT:
	 	return property.sync(ITEM_NPROMPT, g_params.negative_prompt);
	case ITEM_NUM1:
		return property.sync(ITEM_NUM1, g_params.numbers[0]);
	case ITEM_NUM2:
		return property.sync(ITEM_NUM2, g_params.numbers[1]);
	case ITEM_NUM3:
		return property.sync(ITEM_NUM3, g_params.numbers[2]);
	case ITEM_USE_SELECTION_AS_MASK:
		return property.sync(ITEM_USE_SELECTION_AS_MASK, info.use_selection_as_mask);
	case ITEM_TRIM_TO_32PX:
		return property.sync(ITEM_TRIM_TO_32PX, info.use_32px);
	case ITEM_TRIM_TO_MULTIPLE:
		return property.sync(ITEM_TRIM_TO_MULTIPLE, info.trim_to_multiple);
	// 	case ITEM_OUTPAINT_TRANSPARENT_AREA:
		// 		return property.sync(ITEM_OUTPAINT_TRANSPARENT_AREA, info.outpaint_transparent_area);
	}
	return false;
}

/// プロパティコールバック
static void FilterPropertyCallBack(FilterPlugIn::PropertyCallBackResult* result, FilterPlugIn::PropertyObject propertyObject, const FilterPlugIn::Int itemKey, const FilterPlugIn::PropertyCallBackNotify notify, FilterPlugIn::Ptr data) {
	(*result) = FilterPlugIn::PropertyCallBackResult::NoModify;
	if (notify != FilterPlugIn::PropertyCallBackNotify::ValueChanged) return;
	if (SyncProperty(itemKey, propertyObject, data)) {
		(*result) = FilterPlugIn::PropertyCallBackResult::Modify;
	}
}


/// フィルタ初期化
/// @return 正常終了ならtrue
bool InitializeFilter(FilterPlugIn::Server* server, FilterPlugIn::Ptr* data, std::string mode) {
	FilterPlugIn::Initialize initialize(server);
	auto info = static_cast<FilterInfo*>(*data);
	info->server = server;

	// 初期設定の読み込み
	std::string iniPath = GetIniPath();
	const std::string userIniPath = GetUserIniPath();
	g_HasUserSettingIni = std::filesystem::exists(userIniPath);
	const std::string userIniOptionalPath = g_HasUserSettingIni ? userIniPath : "";

	iniWithOverride(iniPath, userIniOptionalPath, "COMMON", "server_address", g_ServerAddress);
	if (g_ServerAddress.empty()) {
		g_ServerAddress = SERVER_ADDRESS_DEFAULT;
	}
	iniWithOverride(iniPath, userIniOptionalPath, "COMMON", "api_key", g_APIKey);
	std::string retryMaxCount;
	iniWithOverride(iniPath, userIniOptionalPath, "COMMON", "getimage_retry_max_count", retryMaxCount);
	std::string retryWaitSeconds;
	iniWithOverride(iniPath, userIniOptionalPath, "COMMON", "getimage_retry_wait_seconds", retryWaitSeconds);
	std::string usePythonImageConversion = "false";
	iniWithOverride(iniPath, userIniOptionalPath, "COMMON", "use_python_image_conversion", usePythonImageConversion);

	g_RetryMaxCount = MaintenanceSafety::PositiveInteger(retryMaxCount, 30, 3600);
	g_RetryWaitSeconds = MaintenanceSafety::PositiveInteger(retryWaitSeconds, 3, 60);
	g_UsePythonImageConversion = iniBoolean(usePythonImageConversion);
	print(g_UsePythonImageConversion
		? "Image conversion: Python fallback"
		: "Image conversion: C++ / Windows WIC");

	// 設定リストの初期化
	g_Settings = GetCombinedIniSections(iniPath, userIniOptionalPath, mode);

	// SubImageの初期化
	g_SubImages = GetSubImages();
	const int noImageIndex = static_cast<int>(g_SubImages.size());

	info->subimage_indices[0] = noImageIndex;
	for (size_t i = 1; i < kSubImageDropdownCount; ++i) {
		info->subimage_indices[i] = noImageIndex;
	}

	// フィルタカテゴリ名とフィルタ名の設定
	initialize.SetCategoryName("ComfyUI API", 'x');
	if (mode == "Banana") {
		initialize.SetFilterName("Nano Banana Generate", 'n');
	} else{
		initialize.SetFilterName("Generate", 'x');
	}

	// プレビュー無し（LCMとかで高速化出来たらONにしてもいいか？）
	initialize.SetCanPreview(false);

	// ブランク画像はNG
	initialize.SetUseBlankImage(false);

	// ターゲット
	initialize.SetTargetKinds({ FilterPlugIn::Initialize::Target::RGBAlpha });

	// プロパティの作成
	auto property = FilterPlugIn::Property(server);
	InitProperty(property, mode);
	property.setEnumeration(ITEM_SUBIMAGE, info->subimage_indices[0]);
	property.setEnumeration(ITEM_SUBIMAGE_PICTURE3, info->subimage_indices[1]);
	property.setEnumeration(ITEM_SUBIMAGE_PICTURE4, info->subimage_indices[2]);
	property.setEnumeration(ITEM_SUBIMAGE_PICTURE5, info->subimage_indices[3]);
	property.setEnumeration(ITEM_SUBIMAGE_PICTURE6, info->subimage_indices[4]);
	property.setEnumeration(ITEM_SUBIMAGE_PICTURE7, info->subimage_indices[5]);
	property.setEnumeration(ITEM_SUBIMAGE_PICTURE8, info->subimage_indices[6]);
	property.setBoolean(ITEM_LOAD_PRESET_PROMPT, info->load_preset_prompt);
	property.setBoolean(ITEM_TRIM_TO_32PX, info->use_32px);
	property.setBoolean(ITEM_TRIM_TO_MULTIPLE, info->trim_to_multiple);
	property.setBoolean(ITEM_USE_SELECTION_AS_MASK, info->use_selection_as_mask);
	// property.setBoolean(ITEM_OUTPAINT_TRANSPARENT_AREA, info->outpaint_transparent_area); // Temporarily disabled.
	initialize.SetProperty(property);

	// 初回は0番設定に
	if (!g_Settings.empty()) {
		SwitchToSetting(0, property, true, true);
		info->setting = 0;
	} else {
		print("iniファイルに有効な設定セクションが見つかりませんでした。");
		info->setting = -1;
	}

	//	プロパティコールバック
	initialize.SetPropertyCallBack(FilterPropertyCallBack, *data);

	return true;
}

/// フィルタ終了
/// @return 正常終了ならtrue
bool TerminateFilter(FilterPlugIn::Server* server, FilterPlugIn::Ptr* data) {
	// 特に解放するリソースは無い
	return true;
}

// 画像ファイルの中身確認用（通常使わない）
std::string convert_address_to_hex_string(const void* address) {
    if (address == nullptr) {
        return "";
    }

    // void* を const char* にキャストして、バイト単位でアクセスできるようにする
    const char* char_ptr = static_cast<const char*>(address);
    std::stringstream ss;

    // ヌル終端文字 ('\0') に到達するまでループ
    for (const char* p = char_ptr; *p != '\0'; ++p) {
        // 各バイトを2桁の16進数としてフォーマット

        // 1. バイト値の取得: char* から dereference で char を取得
        // 2. 符号なしキャスト: 符号拡張を防ぐため unsigned char にキャスト
        // 3. 整数への昇格: ストリームで値として扱うため int にキャスト
        ss << std::hex << std::setw(2) << std::setfill('0') << std::uppercase
           << static_cast<int>(static_cast<unsigned char>(*p));
    }

    return ss.str();
}

// Windows BMPファイルヘッダの構造体
// 実際のファイルからの読み込み順序はリトルエンディアンに依存しますが、
// ここではバイト単位で読み込むため、簡略化しています。
#pragma pack(push, 1)
// 1. BMPファイルヘッダー (14 バイト)
struct BMPFileHeader {
    unsigned short signature = 0x4D42; // "BM"
    unsigned int file_size = 0;        // ファイル全体のサイズ
    unsigned short reserved1 = 0;      // 予約領域
    unsigned short reserved2 = 0;      // 予約領域
    unsigned int data_offset = 54;     // ピクセルデータまでのオフセット (54バイト)
};

// 2. DIBヘッダー (BITMAPINFOHEADER - 40 バイト)
struct BMPInfoHeader {
    unsigned int header_size = 40;     // ヘッダーサイズ (40)
    int width = 0;                     // 画像の幅 (ピクセル)
    int height = 0;                    // 画像の高さ (ピクセル)
    unsigned short planes = 1;         // プレーン数 (常に1)
    unsigned short bits_per_pixel = 24; // 1ピクセルあたりのビット数 (24)
    unsigned int compression = 0;      // 圧縮形式 (0: 無圧縮)
    unsigned int image_size = 0;       // ピクセルデータのサイズ
    int x_pixels_per_meter = 2835;     // 水平解像度 (適当な値 72dpi)
    int y_pixels_per_meter = 2835;     // 垂直解像度 (適当な値 72dpi)
    unsigned int colors_used = 0;      // 使用されている色数 (パレット未使用のため0)
    unsigned int colors_important = 0; // 重要な色数 (0: 全て重要)
};

#pragma pack(pop)

// --- 2. ピクセルデータ保持用構造体/クラス ---

bool load_bmp_rgb_to_buffer(const std::string& filename, ImageBuffer& img_data) {
    std::ifstream file(filename, std::ios::in | std::ios::binary);
    if (!file) {
        print("%s", ("エラー: ファイルを開けませんでした: " + filename).c_str());
        return false;
    }

    BMPFileHeader file_header;
    BMPInfoHeader info_header;

    if (!file.read(reinterpret_cast<char*>(&file_header), sizeof(file_header))) return false;
    if (!file.read(reinterpret_cast<char*>(&info_header), sizeof(info_header))) return false;

    if (file_header.signature != 0x4D42 || info_header.bits_per_pixel != 24 || info_header.compression != 0) {
        print("エラー: 24ビット非圧縮BMPのみをサポートしています。");
        return false;
    }

    long width = info_header.width;
    long height = std::abs(info_header.height);

    img_data.allocate(width, height);
    
    const long BYTES_PER_PIXEL = 3;
    long row_size = width * BYTES_PER_PIXEL;
    long padding = (4 - (row_size % 4)) % 4;

    file.seekg(file_header.data_offset, std::ios::beg);

    std::vector<unsigned char> row_data(row_size);
    unsigned char* dest_ptr = img_data.get_data_pointer();
    
    // BMPはボトムアップ形式 (下から上)
    // ImageBufferはトップダウン形式 (左上から順)で格納するため、行の順序を反転
    for (long y = height - 1; y >= 0; --y) {
        // 1. 1行分のピクセルデータを読み込み (BGR順)
        if (!file.read(reinterpret_cast<char*>(row_data.data()), row_size)) return false;
        
        // 2. パディングをスキップ
        file.seekg(padding, std::ios::cur);
        
        // 3. データ格納位置の計算: ImageBufferの y 行目の開始位置
        // (y * width * CHANNELS) を指すポインタ
        size_t row_start_index = static_cast<size_t>(y) * width * BYTES_PER_PIXEL;
        unsigned char* current_row_dest = dest_ptr + row_start_index;

        // 4. 1行内のピクセルを処理 (BGRをRGBに並べ替えて格納)
        for (long x = 0; x < width; ++x) {
            long src_index = x * BYTES_PER_PIXEL; // 読み込んだ row_data 内の B の位置
            long dest_index = x * BYTES_PER_PIXEL; // 格納先の R の位置

            // BMP (BGR) から ImageBuffer (RGB) へコピー
            current_row_dest[dest_index + 0] = row_data[src_index + 2]; // R = row_data[B+2]
            current_row_dest[dest_index + 1] = row_data[src_index + 1]; // G = row_data[B+1]
            current_row_dest[dest_index + 2] = row_data[src_index + 0]; // B = row_data[B]
        }
    }

	file.close();

    return true;
}

/**
 * @brief ImageBufferの内容を24bit BMPファイルとして出力します。
 * @param buffer 出力元のImageBufferオブジェクト
 * @param filename 出力ファイル名
 * @return bool 成功/失敗
 */
bool write_bmp_file(const ImageBuffer& buffer, const std::string& filename) {
    // 幅と高さを取得
    const int width = buffer.get_width();
    const int height = buffer.get_height();
    const int CHANNELS = 3; // R, G, B

    if (width <= 0 || height <= 0) {
        print("Error: Image dimensions are invalid.");
        return false;
    }

    // 各行に必要なパディングバイト数を計算 (行バイト長が4の倍数になるように)
    // 24bit (3バイト) * 幅
    const int row_byte_size = width * CHANNELS; 
    // row_byte_sizeを4で割った余りを計算し、4から引く。ただし余りが0の場合はパディングは0
    const int padding_size = (4 - (row_byte_size % 4)) % 4; 
    
    // パディングを含む1行の合計バイト数
    const int padded_row_size = row_byte_size + padding_size;
    
    // ピクセルデータ全体のサイズ
    const unsigned int image_size = padded_row_size * height;
    
    // ファイル全体のサイズ (ヘッダー54バイト + ピクセルデータサイズ)
    const unsigned int file_size = 54 + image_size;

    // ヘッダーを準備
    BMPFileHeader file_header;
    file_header.file_size = file_size;

    BMPInfoHeader info_header;
    info_header.width = width;
    info_header.height = height; // BMPは通常、正の値で左下から上へ
    info_header.image_size = image_size;

    // ファイルを開く (バイナリモードで出力)
    std::ofstream ofs(filename, std::ios::binary);
    if (!ofs) {
        print("%s", ("Error: Could not open file " + filename + " for writing.").c_str());
        return false;
    }

    // 1. ヘッダーを書き込み (合計54バイト)
    ofs.write(reinterpret_cast<const char*>(&file_header), sizeof(file_header));
    ofs.write(reinterpret_cast<const char*>(&info_header), sizeof(info_header));

    // 2. ピクセルデータを書き込み
    // BMPは通常、左下から上に向かって書き込むため、行を逆順に処理する (y = height - 1 から 0 へ)
    
    // パディング用のゼロデータ
    const unsigned char padding_byte = 0;

    for (int y = height - 1; y >= 0; --y) {
        for (int x = 0; x < width; ++x) {
            // ImageBufferは R, G, B の順。BMPは B, G, R の順で書き込む
            unsigned char R = buffer.get_pixel_value(x, y, 0); // R
            unsigned char G = buffer.get_pixel_value(x, y, 1); // G
            unsigned char B = buffer.get_pixel_value(x, y, 2); // B

            // B, G, R の順で書き込み
            ofs.write(reinterpret_cast<const char*>(&B), 1);
            ofs.write(reinterpret_cast<const char*>(&G), 1);
            ofs.write(reinterpret_cast<const char*>(&R), 1);
        }

        // 行の終わりにパディングを書き込み
        for (int p = 0; p < padding_size; ++p) {
            ofs.write(reinterpret_cast<const char*>(&padding_byte), 1);
        }
    }

    ofs.close();
	print("%s", ("Successfully wrote BMP file: " + filename).c_str());
	
    return true;
}

// 24ビットBMPファイルからBlock構造体を読み込む
FilterPlugIn::Block read24BitBmpBlock(const std::string& filename) {
    std::ifstream file(filename, std::ios::binary);
    if (!file) {
        print("%s", ("Error: ファイルが見つかりません: " + filename).c_str());
        return FilterPlugIn::Block{};
    }

    // --- 1. ヘッダー情報の読み込みと抽出 ---
    
    // 幅 (0x12) と 高さ (0x16) の位置にシーク
    FilterPlugIn::Int width = 0, height = 0;
    file.seekg(0x12, std::ios::beg);
    file.read(reinterpret_cast<char*>(&width), 4);
    file.read(reinterpret_cast<char*>(&height), 4);

    // データ開始オフセット (0x0A) の位置にシーク
    FilterPlugIn::Int dataOffset = 0;
    file.seekg(0x0A, std::ios::beg);
    file.read(reinterpret_cast<char*>(&dataOffset), 4);

    if (width <= 0 || height == 0) {
        print("Error: BMPサイズが不正です。");
        return FilterPlugIn::Block{};
    }

    // --- 2. パディングを含む物理的な行バイト数とデータサイズの計算 ---
    const FilterPlugIn::Int PIXEL_BYTES = 3; // 24bit = 3 bytes/pixel
    
    // 論理的な行バイト数 (パディングなし)
    FilterPlugIn::Int logicalRowBytes = width * PIXEL_BYTES;
    
    // BMPの物理的な行バイト数 (4の倍数に切り上げ)
    // actualRowBytes = ((3 * width) + 3) & (~3); 
    FilterPlugIn::Int actualRowBytes = ((logicalRowBytes + 3) / 4) * 4;
    
    FilterPlugIn::Int physicalDataSize = height * actualRowBytes;

	print("%s", ("physicalDataSize:" + std::to_string(physicalDataSize)).c_str());
	// print(("dataOffset:" + std::to_string(dataOffset)).c_str());

    // --- 3. ファイルからの物理データ読み込み ---
    auto rawData = std::make_unique<unsigned char[]>(physicalDataSize);
    file.seekg(dataOffset, std::ios::beg);
    file.read(reinterpret_cast<char*>(rawData.get()), physicalDataSize);

    // --- 4. 連続メモリへの再配置と上下反転処理 (ここが重要) ---
    
    // 最終的に Block に格納する、パディングなしの連続データ領域
    FilterPlugIn::Int finalDataSize = height * logicalRowBytes;
    auto finalData = std::make_unique<unsigned char[]>(finalDataSize);

    for (int y = 0; y < height; ++y) {
        // BMPは通常「下から上」に格納されている。
        // ファイルの (height - 1 - y) 行目を、メモリの (y) 行目にコピーする。
        
        // ファイルから読み込んだデータ配列内の対応する行ポインタ
        const unsigned char* srcRow = rawData.get() + (height - 1 - y) * actualRowBytes;
        
        // 最終的な連続データ配列内の対応する行ポインタ
        unsigned char* dstRow = finalData.get() + y * logicalRowBytes;
        
        // パディングを除いてコピーする (logicalRowBytes のみコピー)
        std::memcpy(dstRow, srcRow, logicalRowBytes);
    }
    
    // --- 5. Block構造体の設定 ---
    FilterPlugIn::Block block;
    block.rect = {0, 0, width, height};
    block.rowBytes = logicalRowBytes;   // パディングなし
    block.pixelBytes = PIXEL_BYTES;     // 3バイト
    
    // 24ビットBMPは通常 BGR 形式 (B=0, G=1, R=2)
    block.r = 2; block.g = 1; block.b = 0;
    block.needOffset = false;

    // メモリのアドレスを設定
    block.address = finalData.get();

	// print(convert_address_to_hex_string(finalData.get()).c_str());
    
    print(("read: " + filename + ", RowBytes: " + std::to_string( logicalRowBytes) 
	    + " (real file : " + std::to_string(actualRowBytes) + ")\n").c_str());
	
	file.close();
    return block;
}

// ファイル名で利用するため現在日時を取得
std::string getDateString() {
	// 現在日時を取得
	auto now = std::chrono::system_clock::now();
	auto t = std::chrono::system_clock::to_time_t(now);
	std::tm tm = *std::localtime(&t);

	// yyyyMMdd形式の文字列を生成
	std::ostringstream oss;
	oss << std::put_time(&tm, "%Y%m%d%H%M%S");
	return oss.str();
}

/// フィルタ実行f
/// @return 正常終了ならtrue
static bool LoadOutputImage(const std::string& path, int width, int height, ImageBuffer& image) {
	// Reject incompatible dimensions before allocating an image-sized buffer.
	std::ifstream file(path, std::ios::binary);
	BMPFileHeader fileHeader{};
	BMPInfoHeader infoHeader{};
	if (!file.read(reinterpret_cast<char*>(&fileHeader), sizeof(fileHeader)) ||
		!file.read(reinterpret_cast<char*>(&infoHeader), sizeof(infoHeader))) return false;
	const auto decodedHeight = std::abs(static_cast<long long>(infoHeader.height));
	if (width <= 0 || height <= 0 || fileHeader.signature != 0x4D42 ||
		infoHeader.width != width || decodedHeight != height ||
		infoHeader.bits_per_pixel != 24 || infoHeader.compression != 0) return false;
	return load_bmp_rgb_to_buffer(path, image) && image.get_width() == width && image.get_height() == height;
}

// Keep the origin fixed: omitted right/bottom pixels never enter the image buffer.
static int ProcessingAlignment(bool trim, bool use32px) {
	return trim ? (use32px ? 32 : 16) : 0;
}

static bool AdjustProcessingRects(FilterPlugIn::Rect& input, FilterPlugIn::Rect& output, int multiple) {
	if (multiple != 0 && multiple != 16 && multiple != 32) return false;
	if (multiple) {
		const auto width = input.right - input.left;
		const auto height = input.bottom - input.top;
		if (width < multiple || height < multiple) return false;
		input.right -= width % multiple;
		input.bottom -= height % multiple;
		output = FilterPlugIn::intersectRects(output, input);
	}
	return !FilterPlugIn::isRectEmpty(input) && !FilterPlugIn::isRectEmpty(output);
}

static bool RunFilterImpl(FilterPlugIn::Server* server, FilterPlugIn::Ptr* data, std::string mode) {
	print("RunFilter start");
	g_LastFailureCode.clear();
	g_LastFailureMessage.clear();
	FilterPlugIn::Run run(server);
	auto info = static_cast<FilterInfo*>(*data);
	info->server = server;

	// 前回の設定で開く
	FilterPlugIn::Property property(server, run.GetProperty());
	property.sync(ITEM_PROMPT, g_params.prompt);
	property.sync(ITEM_NPROMPT, g_params.negative_prompt);
	// チェック状態はFilterInfoが保持する。ホスト側の初期値で上書きせず、開く前にホストへ戻す。
	property.setBoolean(ITEM_LOAD_PRESET_PROMPT, info->load_preset_prompt);
	property.setBoolean(ITEM_TRIM_TO_32PX, info->use_32px);
	property.setBoolean(ITEM_TRIM_TO_MULTIPLE, info->trim_to_multiple);
	property.setBoolean(ITEM_USE_SELECTION_AS_MASK, info->use_selection_as_mask);
	// property.sync(ITEM_OUTPAINT_TRANSPARENT_AREA, info->outpaint_transparent_area); // Temporarily disabled.
	// API 実行後に変更された数値を保持したままフィルターを開く。
	SwitchToSetting(info->setting, property, false);
	auto refreshSelectedSubImages = [&]() {
		for (size_t i = 0; i < kSubImageDropdownCount; ++i) {
			const int selection = info->subimage_indices[i];
			if (IsNoImageSelection(selection)) {
				g_params.input_subimage_filenames[i].clear();
			} else {
				g_params.input_subimage_filenames[i] = g_SubImages[selection];
			}
			std::string logMessage = "subimage_selection[" + std::to_string(i) + "] : ";
			logMessage += g_params.input_subimage_filenames[i].empty() ? kNoImageDisplayName : g_params.input_subimage_filenames[i];

			print("%s", logMessage.c_str());
		}

		property.setEnumeration(ITEM_SUBIMAGE, info->subimage_indices[0]);
		property.setEnumeration(ITEM_SUBIMAGE_PICTURE3, info->subimage_indices[1]);
		property.setEnumeration(ITEM_SUBIMAGE_PICTURE4, info->subimage_indices[2]);

        if (mode == "Banana") {
			property.setEnumeration(ITEM_SUBIMAGE_PICTURE5, info->subimage_indices[3]);
			property.setEnumeration(ITEM_SUBIMAGE_PICTURE6, info->subimage_indices[4]);
			property.setEnumeration(ITEM_SUBIMAGE_PICTURE7, info->subimage_indices[5]);
			property.setEnumeration(ITEM_SUBIMAGE_PICTURE8, info->subimage_indices[6]);
			// property.setBoolean(ITEM_OUTPAINT_TRANSPARENT_AREA, info->outpaint_transparent_area); // Temporarily disabled.
		}
	};
	refreshSelectedSubImages();
	if (info->setting < 0 || static_cast<size_t>(info->setting) >= g_Settings.size() || g_params.template_workflow_filename.empty())
		return AbortFilter("SETTING_MISSING", L"有効なSettingがありません。INIの設定とtemplate_workflow_filenameを確認してください。");
	for (double value : g_params.numbers) if (!std::isfinite(value))
		return AbortFilter("NUMBER_INVALID", L"数値パラメーターが不正です。有限の数値を指定してください。");

	// 選択範囲は外接矩形だけを利用する。選択範囲オフスクリーン API は非矩形選択時に不安定なため呼び出さない。
	FilterPlugIn::Rect selectAreaRect = run.GetSelectArea();
	FilterPlugIn::Offscreen offscreenSource(server), offscreenDestination(server);
	offscreenSource.GetSource(); offscreenDestination.GetDestination();
	FilterPlugIn::Rect fullLayerRect{}; const bool hasFullLayerRect = GetFullLayerRect(offscreenSource, fullLayerRect);
	print("Selection rect: [%d, %d, %d, %d], full layer rect: [%d, %d, %d, %d]", selectAreaRect.left, selectAreaRect.top, selectAreaRect.right, selectAreaRect.bottom, fullLayerRect.left, fullLayerRect.top, fullLayerRect.right, fullLayerRect.bottom);
	if (FilterPlugIn::isRectEmpty(selectAreaRect) && hasFullLayerRect) { selectAreaRect = fullLayerRect; print("Selection rectangle is empty; using the full layer rectangle."); }
	if (FilterPlugIn::isRectEmpty(selectAreaRect)) return AbortFilter("INPUT_EMPTY", L"処理対象の画像範囲が空です。ラスターレイヤーと選択範囲を確認してください。");

	// メイン処理
	while (true) {
		if (run.Process(FilterPlugIn::Run::States::Start) == FilterPlugIn::Run::Results::Exit) break;
		// OKを押した時点のダイアログ値を取り込んでから、処理範囲・送信寸法・書き戻し範囲を確定する。
		property.sync(ITEM_PROMPT, g_params.prompt);
		property.sync(ITEM_NPROMPT, g_params.negative_prompt);
		property.sync(ITEM_LOAD_PRESET_PROMPT, info->load_preset_prompt);
		property.sync(ITEM_TRIM_TO_32PX, info->use_32px);
		property.sync(ITEM_TRIM_TO_MULTIPLE, info->trim_to_multiple);
		property.sync(ITEM_USE_SELECTION_AS_MASK, info->use_selection_as_mask);
		for (size_t i = 0; i < kNumberParameterCount; ++i) property.sync(kNumberPropertyKeys[i], g_params.numbers[i]);
		refreshSelectedSubImages();

		const bool useFullLayerInput = info->use_selection_as_mask;
		FilterPlugIn::Rect inputAreaRect = selectAreaRect;
		if (useFullLayerInput && hasFullLayerRect) inputAreaRect = fullLayerRect;
		else if (useFullLayerInput) print("Mask mode: failed to get full layer rect; using selection rectangle.");
		if (FilterPlugIn::isRectEmpty(inputAreaRect)) return AbortFilter("INPUT_EMPTY", L"処理対象の画像範囲が空です。ラスターレイヤーと選択範囲を確認してください。");
		FilterPlugIn::Rect outputAreaRect = selectAreaRect;
		const int alignment = ProcessingAlignment(info->trim_to_multiple, info->use_32px);
		if (!AdjustProcessingRects(inputAreaRect, outputAreaRect, alignment))
			return AbortFilter("INPUT_ALIGNMENT_EMPTY", alignment == 32
				? L"32px単位に調整すると処理対象がなくなります。送信範囲の幅・高さを32px以上にし、選択範囲が残る位置へ広げるか、サイズ調整のチェックを外してください。"
				: L"16px単位に調整すると処理対象がなくなります。送信範囲の幅・高さを16px以上にし、選択範囲が残る位置へ広げるか、サイズ調整のチェックを外してください。");
		if (alignment) print("%dpx alignment: input [%d, %d, %d, %d], output [%d, %d, %d, %d]", alignment, inputAreaRect.left, inputAreaRect.top, inputAreaRect.right, inputAreaRect.bottom, outputAreaRect.left, outputAreaRect.top, outputAreaRect.right, outputAreaRect.bottom);
		const auto width = inputAreaRect.right - inputAreaRect.left; const auto height = inputAreaRect.bottom - inputAreaRect.top;
		const auto offsetX = inputAreaRect.left; const auto offsetY = inputAreaRect.top;
		if (info->use_selection_as_mask) print("Input mode: full layer with rectangular selection mask");
		else print("Input mode: selection bounding rectangle");

		const auto prompt_original = read_file_to_string(g_BasePath + g_params.template_workflow_filename);
		if (prompt_original.empty()) return AbortFilter("TEMPLATE_MISSING", L"APIテンプレートを読み込めません。Settingのファイル名とプラグイン配置先のJSONを確認してください。");

		// パラメータの取得
		// 入力画像の取得
		ImageBuffer inputImageBuffer;
		inputImageBuffer.allocate(width, height);
		inputImageBuffer.rect.top = offsetY;
		inputImageBuffer.rect.left = offsetX;
		inputImageBuffer.rect.bottom = offsetY + inputImageBuffer.get_height();
		inputImageBuffer.rect.right = offsetX + inputImageBuffer.get_width();
		auto sourceRects = offscreenSource.GetBlockRects(inputAreaRect);
		print("Source block count: %d for input rect [%d, %d, %d, %d]", static_cast<int>(sourceRects.size()), inputAreaRect.left, inputAreaRect.top, inputAreaRect.right, inputAreaRect.bottom);
		for (const auto& rect : sourceRects) {
			if (run.Process(FilterPlugIn::Run::States::Continue) != FilterPlugIn::Run::Results::Continue) break;
			FilterPlugIn::Block srcBlock = offscreenSource.GetBlockImage(rect);
			// print("offscreenSource srcBlock:");
			// print(std::to_string(srcBlock.rect.top).c_str());
			// print(std::to_string(srcBlock.rect.left).c_str());
			// print(std::to_string(srcBlock.rect.bottom).c_str());
			// print(std::to_string(srcBlock.rect.right).c_str());
			Transfer(inputImageBuffer, srcBlock, offsetY, offsetX);
		}
		std::string datetimenow = getDateString();
		std::string inputImageFileName = "temp_img_req_" + datetimenow;
		std::array<std::string, kSubImageDropdownCount> subImageUploadFileNames{};
		std::string tempImageFileName = "temp_img_req";
		if (info->use_selection_as_mask) {
			std::vector<unsigned char> rgba; CopyImageToRgba(inputImageBuffer, rgba);
			// 			if (info->outpaint_transparent_area && !CopyLayerAlphaToRgba(offscreenSource, inputAreaRect, rgba)) { print("Aborting process because the layer alpha channel could not be read for outpaint mask."); return false; } // Temporarily disabled.
			if (info->use_selection_as_mask) ApplyRectangleSelectionMask(selectAreaRect, inputAreaRect, rgba);
			std::string errorMessage;
			if (!ComvertImage::WriteRgbaPng(g_BasePath + tempImageFileName + ".png", rgba.data(), width, height, &errorMessage)) { LogImageConversionFailure("RGBA PNG creation for ComfyUI mask", errorMessage); return AbortFilter("INPUT_CONVERSION_FAILED", L"送信用の画像を作成できませんでした。保存先の権限と画像形式を確認してください。"); }
		} else { if (!write_bmp_file(inputImageBuffer, g_BasePath + tempImageFileName +".bmp") || !call_bmp_to_png(tempImageFileName + ".bmp")) return AbortFilter("INPUT_CONVERSION_FAILED", L"送信用の画像を作成できませんでした。保存先の権限と画像変換設定を確認してください。"); }
		// 入力画像を事前にPOST
        std::string url = g_ServerAddress + "/upload/image";
		if (!http_post_image_to_file(url, g_BasePath + tempImageFileName + ".png", inputImageFileName + ".png", "temp_json_preimage_res.json")) {
			return AbortFilter("INPUT_UPLOAD_FAILED", L"対象画像を送信できませんでした。ComfyUIの起動、接続先、送信用画像を確認してください。");
		}

		for (size_t i = 0; i < kSubImageDropdownCount; ++i) {
			const auto& selectedSubImage = g_params.input_subimage_filenames[i];
			if (!selectedSubImage.empty()) {
				const std::string uploadFileName = kSubImageUploadPrefixes[i] + datetimenow + ".png";
				const std::string localPath = g_BasePath + "SubImage\\" + selectedSubImage;
				const std::string responseFile = "temp_json_presubimage_res_" + std::to_string(i) + ".json";
				print("%s", ("pre-post subimage[" + std::to_string(i) + "]: " + localPath).c_str());
				if (!http_post_image_to_file(url, localPath, uploadFileName, responseFile)) { return AbortFilter("REFERENCE_UPLOAD_FAILED", L"参照画像を送信できませんでした。SubImageのファイルとComfyUIへの接続を確認してください。"); }
				subImageUploadFileNames[i] = uploadFileName;
			} else {
				subImageUploadFileNames[i] = "empty.png";
				print("%s", ("skip pre-post subimage[" + std::to_string(i) + "]: " + kNoImageDisplayName).c_str());
			}
		}

		// 生成
		// JSONファイルを読み込む
// The template was checked before uploading any image.

		print("Replace prompt");

		// 2. 読み込んだJSON文字列内のマーカーを置換する
		std::string prompt_modified = MaintenanceSafety::ReplaceUtf8(prompt_original, MARKER_PROMPT, MaintenanceSafety::EscapeJson(ansi_to_utf8(g_params.prompt)));
		prompt_modified = MaintenanceSafety::ReplaceUtf8(prompt_modified, MARKER_NPROMPT, MaintenanceSafety::EscapeJson(ansi_to_utf8(g_params.negative_prompt)));
		for (size_t i = 0; i < kNumberParameterCount; ++i) {
			// Exporter emits quoted numeric markers; support both template forms.
			prompt_modified = replace_all(prompt_modified, "\"" + kNumberMarkers[i] + "\"", NumberToJson(g_params.numbers[i]));
			prompt_modified = replace_all(prompt_modified, kNumberMarkers[i], NumberToJson(g_params.numbers[i]));
		}
		print("Replace input image path");
		prompt_modified = replace_all(prompt_modified, MARKER_INPUT_IMAGE, inputImageFileName + ".png");
		for (size_t i = 0; i < kSubImageDropdownCount; ++i) {
			prompt_modified = replace_all(prompt_modified, kSubImageMarkers[i], subImageUploadFileNames[i]);
		}
		#if defined(__APPLE__)
		prompt_modified = NormalizeFilenamePrefixSeparatorsForMac(prompt_modified);
		#endif
		
		print("Replace finished.");

		// 3. 変更したワークフローをキューに送信
		std::string temp_image_path = queue_prompt(prompt_modified);

		if (temp_image_path == "") {
			return AbortFilter();
		} 

		if (!call_png_to_bmp()) {
			return AbortFilter("OUTPUT_CONVERSION_FAILED", L"応答画像を変換できませんでした。ComfyUIの出力がPNG画像であることと、画像変換設定を確認してください。");
		}

		print("Output to layer.");

		ImageBuffer outputImageBuffer;
		if (!LoadOutputImage(g_BasePath + "temp_img_res.bmp", width, height, outputImageBuffer)) {
			return AbortFilter("OUTPUT_DIMENSIONS_INVALID", L"応答画像の読込に失敗したか、入力と画像サイズが違います。ワークフローが入力と同じ幅・高さを出力するよう設定してください。");
		}

		outputImageBuffer.rect.top = offsetY;
		outputImageBuffer.rect.left = offsetX;
		outputImageBuffer.rect.bottom = offsetY + outputImageBuffer.get_height();
		outputImageBuffer.rect.right = offsetX + outputImageBuffer.get_width();

		print("start transfer");

		// ブロック転送は常に選択範囲の外接矩形へ反映する。アウトペイント時も入力だけはレイヤー全体である。
		auto destRects = offscreenDestination.GetBlockRects(outputAreaRect);
		for (const auto& rect : destRects) {
			if (run.Process(FilterPlugIn::Run::States::Continue) != FilterPlugIn::Run::Results::Continue) break;
			FilterPlugIn::Block imageBlock = offscreenDestination.GetBlockImage(rect);
			FilterPlugIn::Block alphaBlock = offscreenDestination.GetBlockAlpha(rect);
			// 			if (info->outpaint_transparent_area) TransferForOutpaint(imageBlock, outputImageBuffer, alphaBlock); // Temporarily disabled.
			Transfer(imageBlock, outputImageBuffer, alphaBlock);
			run.UpdateRect(rect);
		}
		print("end transfer");
		if (run.Result() == FilterPlugIn::Run::Results::Restart) continue;
		if (run.Result() == FilterPlugIn::Run::Results::Exit) break;

		// 継続確認
		if (run.Process(FilterPlugIn::Run::States::End) != FilterPlugIn::Run::Results::Restart) break;
	}

	return true;
}

bool RunFilter(FilterPlugIn::Server* server, FilterPlugIn::Ptr* data, std::string mode) {
	try { return RunFilterImpl(server, data, mode); }
	catch (const std::exception&) {
		return AbortFilter("PROCESSING_EXCEPTION", L"画像処理中にエラーが発生しました。入力画像のサイズ、保存先の空き容量・権限、設定を確認してください。");
	}
}

/// @brief ブロック転送
/// @param dst 転送先のブロック
/// @param src 転送元のブロック
void Transfer(const ImageBuffer& dst, const FilterPlugIn::Block& src, int offsetY, int offsetX) {
	FilterPlugIn::Rect dst_rect;
	dst_rect.top = offsetY;
	dst_rect.bottom = offsetY + dst.get_height();
	dst_rect.left = offsetX;
	dst_rect.right = offsetX + dst.get_width();
	const auto rect = FilterPlugIn::intersectRects(dst_rect, src.rect);
	if (FilterPlugIn::isRectEmpty(rect)) return;

	// const auto dstRowBytes = dst.rowBytes;
	// const auto dstPixelBytes = dst.pixelBytes;
	// const auto dstR = dst.r, dstG = dst.g, dstB = dst.b;

	const auto srcRowBytes = src.rowBytes;
	const auto srcPixelBytes = src.pixelBytes;
	const auto srcR = src.r, srcG = src.g, srcB = src.b;

	const auto cols = rect.right - rect.left;
	const auto rows = rect.bottom - rect.top;
	// pbyte_t pDstRow = static_cast<pbyte_t>(dst.address) + addressOffset(dst, rect);
	pbyte_t pSrcRow = static_cast<pbyte_t>(src.address) + FilterPlugIn::addressOffset(src, rect);
	for (int y = 0; y < rows; ++y) {
		pbyte_t pSrc = pSrcRow;
		// pbyte_t pDst = pDstRow;
		for (int x = 0; x < cols; ++x) {
			// pDst[dstR] = pSrc[srcR];
			// pDst[dstG] = pSrc[srcG];
			// pDst[dstB] = pSrc[srcB];
			// pSrc points at rect.left/top, which may differ from the source block's
			// origin when the requested layer extent intersects a block.
			const int destinationX = x + rect.left - offsetX;
			const int destinationY = y + rect.top - offsetY;
			dst.set_pixel_value(destinationX, destinationY, 0, pSrc[srcR]);
			dst.set_pixel_value(destinationX, destinationY, 1, pSrc[srcG]);
			dst.set_pixel_value(destinationX, destinationY, 2, pSrc[srcB]);
			pSrc += srcPixelBytes;
			// pDst += dstPixelBytes;
		}
		pSrcRow += srcRowBytes;
		// pDstRow += dstRowBytes;
	}
}


/// @brief ブロック転送（アルファ付き）
/// @param dst 転送先のブロック
/// @param src 転送元のブロック
/// @param alpha 転送先のアルファチャンネル
void Transfer(const FilterPlugIn::Block& dst, const ImageBuffer& src, const FilterPlugIn::Block& alpha) {
	const auto rect = FilterPlugIn::intersectRects(dst.rect, src.rect);
	if (FilterPlugIn::isRectEmpty(rect)) return;

	const auto dstRowBytes = dst.rowBytes;
	const auto dstPixelBytes = dst.pixelBytes;
	const auto dstR = dst.r, dstG = dst.g, dstB = dst.b;

	// const auto srcRowBytes = src.rowBytes;
	// const auto srcPixelBytes = src.pixelBytes;
	// const auto srcR = src.r, srcG = src.g, srcB = src.b;

	const auto alpRowBytes = alpha.rowBytes;
	const auto alpPixelBytes = alpha.pixelBytes;

	const auto cols = rect.right - rect.left;
	const auto rows = rect.bottom - rect.top;
	pbyte_t pDstRow = static_cast<pbyte_t>(dst.address) + FilterPlugIn::addressOffset(dst, rect);
	//pbyte_t pSrcRow = static_cast<pbyte_t>(src.address) + addressOffset(src, rect);
	pbyte_t pAlpRow = static_cast<pbyte_t>(alpha.address) + FilterPlugIn::addressOffset(alpha, rect);
	for (int y = 0; y < rows; ++y) {
		//pbyte_t pSrc = pSrcRow;
		pbyte_t pDst = pDstRow;
		pbyte_t pAlp = pAlpRow;
		for (int x = 0; x < cols; ++x) {
			//print(std::to_string(x).c_str());
			//print(std::to_string(y).c_str());
			if (*pAlp > 0) {
				//if (pDst[dstR] != NULL) print("pDst[dstR]");
				//if (pSrc[srcR] != NULL) print("pSrc[srcR]");
				//print("pAlp");
				// print((const char*)src.get_pixel_value(x, y, 2));
				// print((const char*)src.get_pixel_value(x, y, 1));
				// print((const char*)src.get_pixel_value(x, y, 0));
				const int sourceX = x + rect.left - src.rect.left;
				const int sourceY = y + rect.top - src.rect.top;
				pDst[dstR] = src.get_pixel_value(sourceX, sourceY, 0);
				pDst[dstG] = src.get_pixel_value(sourceX, sourceY, 1);
				pDst[dstB] = src.get_pixel_value(sourceX, sourceY, 2);
			}
			//pSrc += srcPixelBytes;
			pDst += dstPixelBytes;
			pAlp += alpPixelBytes;
		}
		//pSrcRow += srcRowBytes;
		pDstRow += dstRowBytes;
		pAlpRow += alpRowBytes;
	}
}


#if 0 // Temporarily disabled outpaint write-back implementation.
// アウトペイント結果は、元レイヤーで透明だったピクセルにも書き込み、アルファを不透明にする。
void TransferForOutpaint(const FilterPlugIn::Block& dst, const ImageBuffer& src, const FilterPlugIn::Block& alpha) {
	const auto rect = FilterPlugIn::intersectRects(dst.rect, src.rect); if (FilterPlugIn::isRectEmpty(rect)) return;
	pbyte_t pDstRow = static_cast<pbyte_t>(dst.address) + FilterPlugIn::addressOffset(dst, rect);
	pbyte_t pAlpRow = static_cast<pbyte_t>(alpha.address) + FilterPlugIn::addressOffset(alpha, rect);
	for (int y = 0; y < rect.bottom - rect.top; ++y) { pbyte_t pDst = pDstRow; pbyte_t pAlp = pAlpRow; for (int x = 0; x < rect.right - rect.left; ++x) { const int sourceX = x + rect.left - src.rect.left; const int sourceY = y + rect.top - src.rect.top; pDst[dst.r] = src.get_pixel_value(sourceX, sourceY, 0); pDst[dst.g] = src.get_pixel_value(sourceX, sourceY, 1); pDst[dst.b] = src.get_pixel_value(sourceX, sourceY, 2); *pAlp = 255; pDst += dst.pixelBytes; pAlp += alpha.pixelBytes; } pDstRow += dst.rowBytes; pAlpRow += alpha.rowBytes; }
}
#endif
/// @brief ブロック転送（アルファ＆選択マスク付き）
/// @param dst 転送先のブロック
/// @param src 転送元のブロック
/// @param alpha 転送先のアルファチャンネル
/// @param select 転送元のアルファチャンネル（選択領域用）
void Transfer(const FilterPlugIn::Block& dst, const ImageBuffer& src, const FilterPlugIn::Block& alpha, const FilterPlugIn::Block& select) {
	
	const auto rect = FilterPlugIn::intersectRects(dst.rect, src.rect);
	if (FilterPlugIn::isRectEmpty(rect)) return;

	const auto dstRowBytes = dst.rowBytes;
	const auto dstPixelBytes = dst.pixelBytes;
	const auto dstR = dst.r, dstG = dst.g, dstB = dst.b;

	// const auto srcRowBytes = src.rowBytes;
	// const auto srcPixelBytes = src.pixelBytes;
	// const auto srcR = src.r, srcG = src.g, srcB = src.b;

	const auto alpRowBytes = alpha.rowBytes;
	const auto alpPixelBytes = alpha.pixelBytes;

	const auto selRowBytes = select.rowBytes;
	const auto selPixelBytes = select.pixelBytes;

	const auto cols = rect.right - rect.left;
	const auto rows = rect.bottom - rect.top;
	pbyte_t pDstRow = static_cast<pbyte_t>(dst.address) + FilterPlugIn::addressOffset(dst, rect);
	// pbyte_t pSrcRow = static_cast<pbyte_t>(src.address) + addressOffset(src, rect);
	pbyte_t pAlpRow = static_cast<pbyte_t>(alpha.address) + FilterPlugIn::addressOffset(alpha, rect);
	pbyte_t pSelRow = static_cast<pbyte_t>(select.address) + FilterPlugIn::addressOffset(select, rect);
	for (int y = 0; y < rows; ++y) {
		// pbyte_t pSrc = pSrcRow;
		pbyte_t pDst = pDstRow;
		pbyte_t pAlp = pAlpRow;
		pbyte_t pSel = pSelRow;
		for (int x = 0; x < cols; ++x) {
			if (*pAlp > 0) {
				uint16_t alpha = *pSel;
				// pDst[dstR] = BlendFunction(pDst[dstR], pSrc[srcR], alpha);
				// pDst[dstG] = BlendFunction(pDst[dstG], pSrc[srcG], alpha);
				// pDst[dstB] = BlendFunction(pDst[dstB], pSrc[srcB], alpha);
				pDst[dstR] = FilterPlugIn::BlendFunction(pDst[dstR], src.get_pixel_value(x + rect.left - src.rect.left, y + rect.top - src.rect.top, 0), alpha);
				pDst[dstG] = FilterPlugIn::BlendFunction(pDst[dstG], src.get_pixel_value(x + rect.left - src.rect.left, y + rect.top - src.rect.top, 1), alpha);
				pDst[dstB] = FilterPlugIn::BlendFunction(pDst[dstB], src.get_pixel_value(x + rect.left - src.rect.left, y + rect.top - src.rect.top, 2), alpha);
			}
			// pSrc += srcPixelBytes;
			pDst += dstPixelBytes;
			pAlp += alpPixelBytes;
			pSel += selPixelBytes;
		}
		// pSrcRow += srcRowBytes;
		pDstRow += dstRowBytes;
		pAlpRow += alpRowBytes;
		pSelRow += selRowBytes;
	}
}

#if COMFYUI_INCLUDE_DEFAULT_ENTRYPOINT
/// @brief プラグインのエントリーポイント
/// @param result ここに成否の結果をつっこむ
/// @param data 共有データ
/// @param selector 処理のセレクタ（Run以外は初期化/解放１回ずつ来る）
/// @param server 処理サーバー（ホスト側アクセスが全部入ってる）
/// @param reserved 予約済みかな？
/// @return 無し
COMFYUI_EXPORT void TriglavPluginCall(FilterPlugIn::CallResult* result, FilterPlugIn::Ptr* data, FilterPlugIn::Selector selector, FilterPlugIn::Server* server, void* reserved) {
	*result = FilterPlugIn::CallResult::Failed;

	// 生きてないと困るものをチェック
	if (!server) return;
	if (!server->serviceSuite.stringService) return;
	if (!server->serviceSuite.propertyService) return;
	if (!server->serviceSuite.propertyService2) return;
	if (!server->serviceSuite.offscreenService) return;

	// 処理の振り分け
	switch (selector) {
	case FilterPlugIn::Selector::ModuleInitialize:
		if (!server->recordSuite.moduleInitializeRecord) return;
		if (!InitializeModule(server, data, kModuleIDString)) return;
		break;
	case FilterPlugIn::Selector::ModuleTerminate:
		if (!TerminateModule(server, data)) return;
		break;
	case FilterPlugIn::Selector::FilterInitialize:
		print("InitializeFilter {");
		if (!server->recordSuite.filterInitializeRecord) return;
		if (!InitializeFilter(server, data, "")) return;
		print("InitializeFilter }");
		break;
	case FilterPlugIn::Selector::FilterTerminate:
		if (!TerminateFilter(server, data)) return;
		break;
	case FilterPlugIn::Selector::FilterRun:
		print("RunFilter {");
		if (!server->recordSuite.filterRunRecord) return;
		if (!RunFilter(server, data, "")) return;
		print("RunFilter }");
		break;
	}
	*result = FilterPlugIn::CallResult::Success;
}

#endif // COMFYUI_INCLUDE_DEFAULT_ENTRYPOINT
