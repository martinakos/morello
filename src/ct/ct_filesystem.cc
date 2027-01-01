/*
  ct_filesystem.cc
 *
 * Copyright 2009-2026 Giuseppe Penone <giuspen@gmail.com>
 * Copyright 2009-2026 Evgenii Gurianov <https://github.com/txe>
 * Copyright 2026 Martin Tosas <https://github.com/martinakos>
 * Changed for CherryTree DocModel and Morello in 2026
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston,
 * MA 02110-1301, USA.
 */

#include "ct_filesystem.h"
#include "ct_misc_utils.h"
#include "ct_const.h"
#include "ct_logging.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QNetworkAccessManager>
#include <QNetworkProxyFactory>
#include <QNetworkReply>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <filesystem>
#include <utility>
#if defined(_WIN32)
#include <windows.h>
#endif // _WIN32

namespace fs {

static fs::path _exePath;
static fs::path _portableConfigDir;
#if defined(_WIN32)
static fs::path _mingw64Dir;
#else
static fs::path _packageUsrDir; // usr in a package, Contents/Resources in a macOS app, or empty
#endif // _WIN32

static QString qpath(const std::string& p) { return QString::fromUtf8(p.data(), static_cast<qsizetype>(p.size())); }
static QString qpath(const path& p) { return qpath(p.string()); }

static bool is_separator(const char c)
{
#if defined(_WIN32)
    return '/' == c or '\\' == c;
#else
    return '/' == c;
#endif // _WIN32
}

std::string build_filename(const std::string& first, const std::string& second)
{
    if (first.empty()) return second;
    if (second.empty()) return first;
    size_t end = first.size();
    while (end > 0 and is_separator(first[end - 1])) --end;
    size_t start{0};
    while (start < second.size() and is_separator(second[start])) ++start;
    return first.substr(0, end) + "/" + second.substr(start);
}

std::string path_get_basename(const std::string& filepath)
{
    if (filepath.empty()) return ".";
    size_t end = filepath.size();
    while (end > 0 and is_separator(filepath[end - 1])) --end;
    if (0 == end) return "/";
    size_t start = end;
    while (start > 0 and not is_separator(filepath[start - 1])) --start;
    return filepath.substr(start, end - start);
}

std::string path_get_dirname(const std::string& filepath)
{
    size_t end = filepath.size();
    while (end > 0 and not is_separator(filepath[end - 1])) --end;
    if (0 == end) return ".";
    while (end > 1 and is_separator(filepath[end - 1])) --end;
#if defined(_WIN32)
    if (2 == end and ':' == filepath[1]) return filepath.substr(0, 3);
#endif // _WIN32
    return filepath.substr(0, end);
}

bool path_is_absolute(const std::string& filepath) { return QDir::isAbsolutePath(qpath(filepath)); }

std::string file_get_contents(const std::string& filepath)
{
    QFile file{qpath(filepath)};
    if (not file.open(QIODevice::ReadOnly)) throw CtError{"Failed to open file '" + filepath + "': " + file.errorString().toStdString()};
    const QByteArray bytes = file.readAll();
    // without this, a part of the file would look like the file
    if (QFileDevice::NoError != file.error()) throw CtError{"Failed to read file '" + filepath + "': " + file.errorString().toStdString()};
    return std::string{bytes.constData(), static_cast<size_t>(bytes.size())};
}

bool file_set_contents(const std::string& filepath, const std::string& contents)
{
    // Without flush(), commit() of older Qt versions does not notice that there is no room for the last part
    QSaveFile file{qpath(filepath)};
    const bool ok = file.open(QIODevice::WriteOnly) and
                    static_cast<qint64>(contents.size()) == file.write(contents.data(), static_cast<qint64>(contents.size())) and
                    file.flush() and file.commit();
    if (not ok) ctlog::error("{} '{}': {}", __FUNCTION__, filepath, file.errorString());
    return ok;
}

bool mkdir_with_parents(const std::string& dirpath) { return QDir{}.mkpath(qpath(dirpath)); }

std::string getenv(const std::string& name) { return qEnvironmentVariable(name.c_str()).toStdString(); }
bool setenv(const std::string& name, const std::string& value) { return qputenv(name.c_str(), qpath(value).toLocal8Bit()); }
std::string get_home_dir() { return QDir::homePath().toStdString(); }
std::string get_user_config_dir()
{
#if defined(__APPLE__)
    // where cherrytree-docmodel has its settings too
    const std::string dir = fs::getenv("XDG_CONFIG_HOME");
    return dir.empty() ? QDir::homePath().toStdString() + "/.config" : dir;
#else
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation).toStdString();
#endif
}

#if defined(_WIN32)
bool alter_TEXMFROOT_env_var()
{
    if (not _mingw64Dir.empty()) {
        const fs::path TEXMFROOT = _mingw64Dir / "share";
        const bool retVal = fs::setenv("TEXMFROOT", TEXMFROOT.string_unix());
        return retVal;
    }
    return false;
}
bool alter_PATH_env_var()
{
    if (not _mingw64Dir.empty()) {
        const fs::path PATH = _mingw64Dir / "bin";
        const bool retVal = fs::setenv("PATH", fs::getenv("PATH") + ";" + PATH.string_native());
        return retVal;
    }
    return false;
}
#endif /* _WIN32 */

std::string get_latex_dvipng_bin_dir()
{
    static const std::string bin_dir = []()->std::string{
#if defined(_WIN32)
        if (_mingw64Dir.empty()) return "";
        const fs::path folder = _mingw64Dir / "bin";
        const char* const names[]{"latex.exe", "dvipng.exe"};
#else // !_WIN32
        const fs::path folder = _exePath.parent_path() / "x86_64-linux";
        const char* const names[]{"latex", "dvipng"};
#endif // !_WIN32
        for (const char* name : names) {
            if (not fs::is_regular_file(folder / name)) return "";
        }
        ctlog::debug("found latex and dvipng in {}", folder.string());
        return folder.string();
    }();
    return bin_dir;
}

fs::path get_exe_path()
{
    return _exePath;
}

void register_exe_path_detect_if_portable(const char* exe_path)
{
    _exePath = fs::canonical(exe_path);
#if defined(_WIN32)
    // e.g. cherrytree_1.5.0.0_win64_portable\ucrt64\bin\cherrytree.exe
    //      cherrytree_1.5.0.0_win64_portable\config.cfg
    _mingw64Dir = _exePath.parent_path().parent_path();
    const fs::path dirname = _mingw64Dir.filename();
    if (dirname != "ucrt64" and dirname != "mingw64") {
        _mingw64Dir.clear();
    }
    const fs::path portableConfigDir = _mingw64Dir.parent_path();
#else // !_WIN32
    const fs::path portableConfigDir = _exePath.parent_path() / "config";
    _packageUsrDir.clear();
    // e.g. /usr/bin/morello, /tmp/.mount_MorellUjoTO/usr/bin/morello, squashfs-root/usr/bin/morello
    const fs::path usrDir = _exePath.parent_path().parent_path();
    if (fs::is_directory(usrDir / "share" / CtConst::APP_BIN_NAME)) {
        _packageUsrDir = usrDir;
    }
#if defined(__APPLE__)
    // e.g. /Applications/Morello.app/Contents/MacOS/morello
    //      /Applications/Morello.app/Contents/Resources/share/morello
    const fs::path contentsDir = _exePath.parent_path().parent_path();
    if (_exePath.parent_path().filename() == "MacOS" and contentsDir.filename() == "Contents") {
        _packageUsrDir = contentsDir / "Resources";
        // the Finder starts programs without the folders where latex is installed
        (void)fs::setenv("PATH", fs::getenv("PATH") + ":/Library/TeX/texbin:/opt/homebrew/bin:/usr/local/bin");
    }
#endif /* __APPLE__ */
#endif // !_WIN32
    const fs::path portableConfigFile = portableConfigDir / CtConst::CONFIG_FILENAME;
    if (is_regular_file(portableConfigFile)) {
        _portableConfigDir = portableConfigDir;
    }
}

bool remove(const fs::path& path2rm)
{
    const QFileInfo info{qpath(path2rm)};
    if (info.isDir() and not info.isSymLink()) {
        if (not QDir{}.rmdir(info.filePath())) {
            ctlog::error("fs::remove: failed to remove folder {}", path2rm.string());
            return false;
        }
        return true;
    }
    if (not info.exists() and not info.isSymLink()) return false;
    QFile file{info.filePath()};
    if (not file.remove()) {
        ctlog::error("fs::remove: failed to remove {}: {}", path2rm.string(), file.errorString());
        return false;
    }
    return true;
}

bool exists(const path& filepath) { return not filepath.empty() and QFileInfo::exists(qpath(filepath)); }
bool is_regular_file(const path& file) { return not file.empty() and QFileInfo{qpath(file)}.isFile(); }
bool is_directory(const path& p) { return not p.empty() and QFileInfo{qpath(p)}.isDir(); }

bool is_file_image(const path& file_path)
{
    return QMimeDatabase{}.mimeTypeForFile(qpath(file_path), QMimeDatabase::MatchExtension).name().startsWith("image/");
}

bool copy_file(const path& from, const path& to)
{
    QFile source{qpath(from)};
    QSaveFile dest{qpath(to)};
    if (not source.open(QIODevice::ReadOnly) or not dest.open(QIODevice::WriteOnly)) {
        ctlog::debug("fs::copy_file, from: {}, to: {}, error: {} {}", from.string(), to.string(), source.errorString(), dest.errorString());
        return false;
    }
    while (not source.atEnd()) {
        const QByteArray chunk = source.read(4 * 1024 * 1024);
        if (chunk.isEmpty() or dest.write(chunk) != chunk.size()) {
            ctlog::debug("fs::copy_file, from: {}, to: {}, error: {} {}", from.string(), to.string(), source.errorString(), dest.errorString());
            return false;
        }
    }
    dest.setPermissions(source.permissions());
    return dest.flush() and dest.commit();
}

bool move_file(const path& from, const path& to)
{
    if (not fs::exists(from)) {
        ctlog::warn("{}, no file, from: {}, to: {}", __FUNCTION__, from.string(), to.string());
        return false;
    }
    // replaces the destination in one step, when both are in the same file system
#if defined(_WIN32)
    if (MoveFileExW(qUtf16Printable(QDir::toNativeSeparators(qpath(from))), qUtf16Printable(QDir::toNativeSeparators(qpath(to))),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
#else // !_WIN32
    if (0 == std::rename(from.c_str(), to.c_str())) return true;
#endif // !_WIN32
    return copy_file(from, to) and remove(from);
}

void copy_permissions(const path& from, const path& to) { (void)QFile::setPermissions(qpath(to), QFile::permissions(qpath(from))); }

void make_private(const path& filepath) { (void)QFile::setPermissions(qpath(filepath), QFile::ReadOwner | QFile::WriteOwner); }

std::string to_show(const path& p) { return QDir::toNativeSeparators(qpath(p)).toStdString(); }

std::string allowed_filename(std::string name)
{
#if defined(_WIN32)
    for (char& c : name) {
        if (static_cast<unsigned char>(c) < 0x20 or std::string::npos != std::string{"<>:\"/\\|?*"}.find(c)) c = '_';
    }
    // Windows removes these from the end, and the file would have another name
    for (size_t i = name.size(); i > 0 and ('.' == name[i - 1] or ' ' == name[i - 1]); --i) name[i - 1] = '_';
#endif // _WIN32
    return name;
}

path absolute(const path& p) { return QDir::cleanPath(QFileInfo{qpath(p)}.absoluteFilePath()).toStdString(); }

time_t getmtime(const path& p)
{
    const QFileInfo info{qpath(p)};
    return info.exists() ? static_cast<time_t>(info.lastModified().toSecsSinceEpoch()) : 0;
}

FileState file_state(const path& p)
{
    const QFileInfo info{qpath(p)};
    return info.exists() ? FileState{info.lastModified().toMSecsSinceEpoch(), info.size()} : FileState{};
}

bool is_same_file(const path& a, const path& b)
{
    std::error_code error;
    return std::filesystem::equivalent(std::filesystem::u8path(a.string()), std::filesystem::u8path(b.string()), error) and not error;
}

std::uintmax_t file_size(const path& p)
{
    const QFileInfo info{qpath(p)};
    if (not info.isFile()) {
        ctlog::error("fs::file_size: not a file, {}", p.string());
        return 0;
    }
    return static_cast<std::uintmax_t>(info.size());
}

std::list<fs::path> get_dir_entries(const path& dir)
{
    const QDir qdir{qpath(dir)};
    if (not qdir.exists()) throw CtError{"Error opening directory '" + dir.string() + "'"};
    std::list<fs::path> entries;
    for (const QString& name : qdir.entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot)) entries.push_back(dir / name.toStdString());
    return entries;
}

path prepare_export_folder(const path& dir_place, path new_folder, bool overwrite_existing)
{
    const fs::path dir_place_new_folder = dir_place / new_folder;
    if (fs::is_directory(dir_place_new_folder)) {
        // todo:
        if (overwrite_existing) {
            ctlog::debug("fs::prepare_export_folder: removing dir {}", dir_place_new_folder.string());
            remove_all(dir_place_new_folder);
            // The old files would be mixed with the new ones
            if (fs::is_directory(dir_place_new_folder) and not get_dir_entries(dir_place_new_folder).empty()) {
                throw CtError{"Could not delete the old files in '" + dir_place_new_folder.string() + "'"};
            }
        }
        else {
            int n = 2;
            while (fs::is_directory(dir_place / (new_folder.string() + ct_format("{:03d}", n))))
                n += 1;
            new_folder += ct_format("{:03d}", n);
        }
    }
    return new_folder;
}

std::uintmax_t remove_all(const path& dir)
{
    std::uintmax_t count{0u};
    const QFileInfo info{qpath(dir)};
    if (info.isDir() and not info.isSymLink()) {
        for (const auto& file : get_dir_entries(dir)) count += remove_all(file);
    }
    if (info.exists() or info.isSymLink()) {
        remove(dir);
        ++count;
    }
    return count;
}

// The program or a test, before being installed
static bool runs_from_build_tree()
{
    static const std::string buildDir = fs::exists(_CMAKE_BINARY_DIR) ? fs::canonical(_CMAKE_BINARY_DIR).string() + "/" : std::string{};
    return not buildDir.empty() and str::startswith(_exePath.string(), buildDir);
}

fs::path get_cherrytree_datadir()
{
    if (runs_from_build_tree()) {
        return _CMAKE_SOURCE_DIR;
    }
#ifdef _WIN32
    return _mingw64Dir / "share" / CtConst::APP_BIN_NAME;
#else
    if (not _packageUsrDir.empty()) {
        return _packageUsrDir / "share" / CtConst::APP_BIN_NAME;
    }
    return MORELLO_DATADIR;
#endif // _WIN32
}

std::string get_local_socket_path(const std::string& name)
{
#ifdef _WIN32
    // the names of the pipes are the same for all the users of the computer
    return std::string{CtConst::APP_ID} + "." + name + "." + qEnvironmentVariable("USERNAME").toStdString();
#else
    return fs::build_filename(QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation).toStdString(),
                              CtConst::APP_BIN_NAME, name + ".sock");
#endif
}

fs::path get_cherrytree_localedir()
{
    if (runs_from_build_tree()) {
        return fs::path{_CMAKE_BINARY_DIR} / "translations";
    }
    return get_cherrytree_datadir() / "translations";
}

fs::path get_cherrytree_configdir()
{
    if (not _portableConfigDir.empty()) {
        return _portableConfigDir;
    }
    return fs::build_filename(fs::get_user_config_dir(), CtConst::APP_BIN_NAME);
}

fs::path get_original_cherrytree_configdir()
{
    return fs::build_filename(fs::get_user_config_dir(), CtConst::APP_NAME);
}

std::optional<fs::path> get_cherrytree_logdir()
{
    const fs::path logcfgFilepath = fs::get_cherrytree_logcfg_filepath();
    if (not fs::is_regular_file(logcfgFilepath)) {
        return std::nullopt; // file missing => no log
    }
    const std::string logDirpath = str::trim(fs::file_get_contents(logcfgFilepath.string()));
    if (logDirpath.empty()) {
        return get_cherrytree_configdir(); // file empty => log in config dir
    }
    if (fs::is_directory(logDirpath)) {
        return fs::path{logDirpath}; // valid directory => OK return it
    }
    return std::nullopt; // invalid directory => no log
}

fs::path get_cherrytree_print_page_setup_cfg_filepath()
{
    return fs::canonical(get_cherrytree_configdir() / CtConst::PRINT_CFG_FILENAME);
}

fs::path get_cherrytree_langcfg_filepath()
{
    return fs::canonical(get_cherrytree_configdir() / CtConst::LANG_CFG_FILENAME);
}

fs::path get_cherrytree_logcfg_filepath()
{
    return fs::canonical(get_cherrytree_configdir() / CtConst::LOG_CFG_FILENAME);
}

fs::path get_cherrytree_config_filepath()
{
    return fs::canonical(get_cherrytree_configdir() / CtConst::CONFIG_FILENAME);
}

std::string download_file(const std::string& filepath,
                          const std::string& referer,
                          bool use_image_origin_as_referer)
{
    const auto get_http_origin = [](const std::string& url) {
        const auto scheme_end = url.find("://");
        if (scheme_end == std::string::npos) return std::string{};

        const auto scheme = CtString{url.substr(0, scheme_end)}.lowercase().raw();
        if (scheme != "http" && scheme != "https") return std::string{};

        const auto authority_start = scheme_end + 3;
        const auto authority_end = url.find_first_of("/?#", authority_start);
        const auto authority = url.substr(authority_start, authority_end - authority_start);
        if (authority.empty() || authority.find_first_of("@\\ \t\r\n") != std::string::npos)
            return std::string{};

        return scheme + "://" + CtString{authority}.lowercase().raw();
    };

    ctlog::debug("fs::download_file: start downloading");
    const std::string requested_origin = get_http_origin(filepath);
    if (requested_origin.empty()) {
        ctlog::error("fs::download_file: not an address of a web server");
        return "";
    }
    std::string effective_referer = referer;
    const bool source_referer_matches = not referer.empty() &&
        referer.find_first_of("\r\n") == std::string::npos &&
        requested_origin == get_http_origin(referer);
    // Clipboard formats without a source URL get only the image origin as referrer.
    if (not source_referer_matches && use_image_origin_as_referer)
        effective_referer = requested_origin + "/";
    const bool use_referer = source_referer_matches || use_image_origin_as_referer;

    QNetworkProxyFactory::setUseSystemConfiguration(true);
    QNetworkAccessManager manager;
    std::string current_url = filepath;
    // the redirects are followed here, so that the referrer goes only to the same server
    for (unsigned redirects_followed = 0; redirects_followed <= 5; ++redirects_followed) {
        QNetworkRequest request{QUrl{qpath(current_url)}};
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        request.setTransferTimeout(10000);
        request.setHeader(QNetworkRequest::UserAgentHeader, "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36");
        if (use_referer and get_http_origin(current_url) == requested_origin) request.setRawHeader("Referer", QByteArray::fromStdString(effective_referer));
        const std::unique_ptr<QNetworkReply> reply{manager.get(request)};
        QEventLoop loop;
        QObject::connect(reply.get(), &QNetworkReply::finished, &loop, &QEventLoop::quit);
        if (not reply->isFinished()) loop.exec(QEventLoop::ExcludeUserInputEvents);
        const int http_code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError) {
            ctlog::error("fs::download_file: {} (HTTP {})", reply->errorString(), http_code);
            return "";
        }
        if (http_code < 300 or http_code >= 400) {
            return reply->readAll().toStdString();
        }
        const QUrl target = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
        const std::string redirect_url = target.isEmpty() ? "" : request.url().resolved(target).toString(QUrl::FullyEncoded).toStdString();
        if (get_http_origin(redirect_url).empty()) {
            ctlog::error("fs::download_file: refusing redirect without a valid HTTP(S) Location (HTTP {})", http_code);
            return "";
        }
        current_url = redirect_url;
    }
    ctlog::error("fs::download_file: too many redirects");
    return "";
}

CtDocType get_doc_type_from_file_ext(const fs::path& filename)
{
    const std::string file_ext = filename.extension();
    if (CtConst::CTDOC_XML_NOENC == file_ext or
        CtConst::CTDOC_XML_ENC == file_ext or
        CtConst::CTDOC_XML_NOENC_LEGACY == file_ext or
        CtConst::CTDOC_XML_ENC_LEGACY == file_ext)
    {
        return CtDocType::XML;
    }
    if (CtConst::CTDOC_SQLITE_NOENC == file_ext or
        CtConst::CTDOC_SQLITE_ENC == file_ext or
        CtConst::CTDOC_SQLITE_NOENC_LEGACY == file_ext or
        CtConst::CTDOC_SQLITE_ENC_LEGACY == file_ext)
    {
        return CtDocType::SQLite;
    }
    return CtDocType::None;
}

CtDocEncrypt get_doc_encrypt_from_file_ext(const fs::path& filename)
{
    const std::string file_ext = filename.extension();
    if (CtConst::CTDOC_XML_NOENC == file_ext or
        CtConst::CTDOC_SQLITE_NOENC == file_ext or
        CtConst::CTDOC_XML_NOENC_LEGACY == file_ext or
        CtConst::CTDOC_SQLITE_NOENC_LEGACY == file_ext)
    {
        return CtDocEncrypt::False;
    }
    if (CtConst::CTDOC_XML_ENC == file_ext or
        CtConst::CTDOC_SQLITE_ENC == file_ext or
        CtConst::CTDOC_XML_ENC_LEGACY == file_ext or
        CtConst::CTDOC_SQLITE_ENC_LEGACY == file_ext)
    {
        return CtDocEncrypt::True;
    }
    return CtDocEncrypt::None;
}

static path canonicalize(const std::string& filename, const std::string& relative_to = "")
{
    if (filename.empty()) return "";
    const QDir base = relative_to.empty() ? QDir::current() : QDir{qpath(relative_to)};
    return QDir::cleanPath(base.absoluteFilePath(qpath(filename))).toStdString();
}

path canonical(const path& p, const bool resolveSymlink)
{
    if (resolveSymlink) {
        // a link can lead to another link
        QFileInfo info{qpath(p)};
        for (int i = 0; i < 40 and info.isSymLink(); ++i) info = QFileInfo{info.symLinkTarget()};
        return canonicalize(info.filePath().toStdString());
    }
    return canonicalize(p.string());
}

path canonical(const path& p, const path& base)
{
    return canonicalize(p.string(), base.string());
}

path relative(const path& p, const path& base)
{
    const QString ret = QDir{qpath(absolute(base))}.relativeFilePath(qpath(absolute(p)));
    return path{ret.toStdString()};
}

std::string path::extension() const
{
    std::string name = filename().string();
    auto last_pos = name.find_last_of('.');
    if (last_pos == std::string::npos || last_pos == name.size() - 1 || last_pos == 0) {
        return "";
    }
    return name.substr(last_pos);
}

std::string path::stem() const
{
    if (empty()) return "";
    std::string name = filename().string();
    size_t dot_pos = name.find_last_of('.');
    if (dot_pos == std::string::npos || dot_pos == 0)
        return name;
    return name.substr(0, dot_pos);
}

std::string path::string_native() const
{
#ifdef _WIN32
    return str::replace(_path, CtConst::CHAR_SLASH, CtConst::CHAR_BSLASH);
#else
    return str::replace(_path, CtConst::CHAR_BSLASH, CtConst::CHAR_SLASH);
#endif
}

std::string path::string_unix() const
{
    return str::replace(_path, CtConst::CHAR_BSLASH, CtConst::CHAR_SLASH);
}

#if !defined(_WIN32)
void path::_replaceStartingTilde()
{
    if (str::startswith(_path, "~/")) {
        _path = fs::get_home_dir() + _path.substr(1);
    }
}
#endif // !_WIN32

} // namespace fs
