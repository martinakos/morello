/*
 * ct_filesystem.h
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

#pragma once

#include <string>
#include <list>
#include <vector>
#include "ct_types.h"
#include "ct_logging.h"
#include <optional>
namespace fs {

class path;

// ---- the functions of std::filesystem and GLib that the code uses, with UTF-8 paths
std::string build_filename(const std::string& first, const std::string& second);
template<class ...Args>
std::string build_filename(const std::string& first, const std::string& second, const Args&... others) { return build_filename(build_filename(first, second), others...); }
std::string path_get_basename(const std::string& filepath);
std::string path_get_dirname(const std::string& filepath);
bool path_is_absolute(const std::string& filepath);
// Throws CtError
std::string file_get_contents(const std::string& filepath);
// The file is replaced only when all of it is written
bool file_set_contents(const std::string& filepath, const std::string& contents);
bool mkdir_with_parents(const std::string& dirpath);
std::string getenv(const std::string& name);
bool setenv(const std::string& name, const std::string& value);
std::string get_home_dir();
std::string get_user_config_dir();

void register_exe_path_detect_if_portable(const char* exe_path);
path get_exe_path();

#if defined(_WIN32)
bool alter_TEXMFROOT_env_var();
bool alter_PATH_env_var();
#endif /* _WIN32 */

// The folder of the copy of latex and dvipng that comes with the program, or empty
std::string get_latex_dvipng_bin_dir();

bool copy_file(const path& from, const path& to);

bool move_file(const path& from, const path& to);

// Who can read and write the file
void copy_permissions(const path& from, const path& to);
// The other users of the computer cannot read it
void make_private(const path& filepath);

// the path as people write it on this system, for menus, titles and messages
std::string to_show(const path& p);

// The name without what this system does not allow in the name of a file. Other systems allow more than Windows
std::string allowed_filename(std::string name);

bool exists(const path& filepath);

bool is_regular_file(const path& file);

bool is_directory(const path& p);

bool is_file_image(const path& file);

path absolute(const path& p);

path canonical(const path& p, const bool resolveSymlink = true);

path canonical(const path& p, const path& base);

path relative(const path& p, const path& base);

time_t getmtime(const path& p);

// What a file is at a moment, to notice that another program writes it
struct FileState {
    int64_t mtimeMs{0}; // milliseconds since 1970, or 0 without a file
    int64_t size{-1};
    bool operator==(const FileState& other) const { return mtimeMs == other.mtimeMs and size == other.size; }
    bool operator!=(const FileState& other) const { return not (*this == other); }
};
FileState file_state(const path& p);

// Also when the two paths are different, because of links. False when one is not there
bool is_same_file(const path& a, const path& b);

std::uintmax_t file_size(const path& p);

std::list<path> get_dir_entries(const path& dir);


// Throws CtError when the old files cannot be deleted
path prepare_export_folder(const path& dir_place, path new_folder, bool overwrite_existing);

CtDocType get_doc_type_from_file_ext(const path& fileName);
CtDocEncrypt get_doc_encrypt_from_file_ext(const path& fileName);

/**
* @brief Remove a directory and all its children
* Symbolic links are treated as leaf entries and are not followed.
* @param dir
* @return
*/
std::uintmax_t remove_all(const path& dir);
/**
* @brief Remove a file or an empty directory
* @param path
* @return
*/
bool remove(const path& p);

path get_cherrytree_datadir();
path get_cherrytree_localedir();
// Of a socket only for this user: a path, or the name of a pipe on Windows
std::string get_local_socket_path(const std::string& name);
path get_cherrytree_configdir();
// The settings of the original CherryTree, not used by DocModel
path get_original_cherrytree_configdir();
path get_cherrytree_print_page_setup_cfg_filepath();
path get_cherrytree_langcfg_filepath();
path get_cherrytree_logcfg_filepath();
std::optional<path> get_cherrytree_logdir();
path get_cherrytree_config_filepath();
// filepath is a url. Empty when it fails
std::string download_file(const std::string& filepath,
                          const std::string& referer = "",
                          bool use_image_origin_as_referer = false);

/**
* @class path
* @brief An object representing a filepath
*/
class path
{
public:
    friend void swap(path& lhs, path& rhs) {
        using std::swap;
        swap(lhs._path, rhs._path);
    }

    path() = default;
    path(std::string p) : _path{std::move(p)} {
#if !defined(_WIN32)
        _replaceStartingTilde();
#endif // !_WIN32
    }
    path(const char* cpath) : _path{cpath} {
#if !defined(_WIN32)
        _replaceStartingTilde();
#endif // !_WIN32
    }
    template<typename ITERATOR_T>
    path(ITERATOR_T begin, ITERATOR_T end) : _path{begin, end} {
#if !defined(_WIN32)
        _replaceStartingTilde();
#endif // !_WIN32
    }
    ~path() = default;

    void swap(path& other) {
        using std::swap;
        swap(*this, other);
    }

    path& operator=(std::string other) {
        _path = other;
#if !defined(_WIN32)
        _replaceStartingTilde();
#endif // !_WIN32
        return *this;
    }
    path& operator=(const char* other) { return operator=(std::string(other)); }

    friend path operator/(const path& lhs, const path& rhs) {
        return path(fs::build_filename(lhs._path, rhs._path));
    }

    friend path operator/(const path& lhs, const char* rhs) {
        return path(fs::build_filename(lhs._path, rhs));
    }

    friend path operator/(const path& lhs, const std::string& rhs) {
        return path(fs::build_filename(lhs._path, rhs));
    }

    friend bool operator==(const path& lhs, const path& rhs) { return lhs._path == rhs._path; }
    friend bool operator!=(const path& lhs, const path& rhs) { return !(lhs == rhs); }
    friend bool operator<(const path& lhs, const path& rhs) { return lhs._path < rhs._path; }
    friend bool operator>(const path& lhs, const path& rhs) { return lhs._path > rhs._path; }
    friend bool operator>=(const path& lhs, const path& rhs) { return lhs._path >= rhs._path; }
    friend bool operator<=(const path& lhs, const path& rhs) { return lhs._path <= rhs._path; }

    operator CtFormatArg() const { return CtFormatArg{_path}; }

    friend void operator+=(path& lhs, const path& rhs) { lhs._path += rhs._path; }
    friend void operator+=(path& lhs, const std::string& rhs) { lhs._path += rhs; }
    friend void operator+=(path& lhs, const char* rhs) { lhs._path += rhs; }

    const char* c_str() const { return _path.c_str(); }
    std::string string() const { return _path; }
    bool is_absolute() const { return fs::path_is_absolute(_path); }
    bool is_relative() const { return !is_absolute(); }
    void clear() { _path.clear(); }
    bool empty() const { return _path.empty(); }
    path filename() const { return fs::path_get_basename(_path); }
    path parent_path() const { return fs::path_get_dirname(_path); }
    std::string extension() const;
    std::string stem() const;
    std::string string_native() const;
    std::string string_unix() const;

private:
    std::string _path;
#if !defined(_WIN32)
    void _replaceStartingTilde();
#endif // !_WIN32
};

} // namespace fs

struct CtRecentDocsFilepaths : public CtMaxSizedList<fs::path>
{
    CtRecentDocsFilepaths() : CtMaxSizedList<fs::path>{10} {}
};
